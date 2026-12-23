// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : Windows WGC 屏幕捕获后端实现

#include <snapcove/SnapCoveWgcCaptureBackend.h>

#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCoveWindowDetector.h>

#include <QElapsedTimer>
#include <QImage>
#include <QString>

#if defined(Q_OS_WIN)

#include <d3d11.h>
#include <dxgi.h>
#include <windows.h>
#include <winternl.h>
#include <wrl/client.h>

#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.h>
#include <winrt/base.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#endif

namespace snapcove
{

#if defined(Q_OS_WIN)

namespace
{

using Microsoft::WRL::ComPtr;
using namespace winrt::Windows::Graphics::Capture;
using namespace winrt::Windows::Graphics::DirectX;
using namespace winrt::Windows::Graphics::DirectX::Direct3D11;

constexpr int snapCoveWorkerInitTimeoutMs = 3000;
constexpr int snapCoveSessionCloseTimeoutMs = 1000;
constexpr int snapCoveJobTimeoutMs = 8000;
constexpr qint64 snapCoveJobTimeoutCooldownMs = 8000;
constexpr qint64 snapCoveIdleCopyIntervalMs = 2000;
constexpr int snapCoveFreshFrameGraceMs = 48;
constexpr qsizetype snapCoveDetachedQueueLimit = 16;
constexpr int snapCoveWindowCaptureBudgetMs = 2400;
constexpr int snapCoveWorkerJoinTimeoutMs = 2000;

QString snapCoveHresultText(const winrt::hresult_error& error)
{
    return QStringLiteral("HRESULT 0x%1: %2")
        .arg(quint32(error.code()), 8, 16, QLatin1Char('0'))
        .arg(QString::fromStdString(winrt::to_string(error.message())));
}

qint64 snapCoveSteadyMs()
{
    return qint64(std::chrono::duration_cast<std::chrono::milliseconds>(
                      std::chrono::steady_clock::now().time_since_epoch())
                      .count());
}

#if defined(Q_OS_WIN)
DWORD snapCoveWindowsBuildNumber()
{
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (!ntdll)
    {
        return 0;
    }
    using RtlGetVersionFn = LONG(WINAPI*)(PRTL_OSVERSIONINFOW);
    const auto rtlGetVersion =
        reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion"));
    if (!rtlGetVersion)
    {
        return 0;
    }
    RTL_OSVERSIONINFOW version{};
    version.dwOSVersionInfoSize = sizeof(version);
    if (rtlGetVersion(&version) != 0)
    {
        return 0;
    }
    return version.dwBuildNumber;
}
#endif

struct SnapCoveWgcDevice
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    IDirect3DDevice winrtDevice{nullptr};
    std::mutex d3dMutex;
};

struct SnapCoveWgcSession
{
    quintptr key = 0;
    GraphicsCaptureItem item{nullptr};
    Direct3D11CaptureFramePool pool{nullptr};
    GraphicsCaptureSession captureSession{nullptr};
    winrt::event_token frameToken{};
    bool hasFrameToken = false;
    ComPtr<ID3D11Texture2D> staging;

    std::mutex mutex;
    std::condition_variable frameCv;
    QImage latest;
    qint64 latestTimestampMs = 0;
    qint64 frameCount = 0;
    int handlersInFlight = 0;
    bool closing = false;
    bool failed = false;
    QString error;
    bool cursorEnabled = false;
    bool waiterPending = false;
    qint64 lastCopySteadyMs = 0;
    qint64 keepCopyUntilMs = 0;
};

struct SnapCoveWgcJob
{
    std::function<void()> run;
    std::shared_ptr<std::promise<void>> done;
};

struct SnapCoveMonitorSearch
{
    QString deviceName;
    HMONITOR handle = nullptr;
};

BOOL CALLBACK snapCoveFindMonitorProc(HMONITOR monitor, HDC, LPRECT, LPARAM userData)
{
    auto* search = reinterpret_cast<SnapCoveMonitorSearch*>(userData);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info))
    {
        return TRUE;
    }
    if (QString::compare(QString::fromWCharArray(info.szDevice), search->deviceName,
                         Qt::CaseInsensitive) == 0)
    {
        search->handle = monitor;
        return FALSE;
    }
    return TRUE;
}

HMONITOR snapCoveResolveMonitor(const SnapCoveScreenInfo& screen)
{
    if (screen.nativeHandle != 0)
    {
        return reinterpret_cast<HMONITOR>(screen.nativeHandle);
    }
    SnapCoveMonitorSearch search;
    search.deviceName = screen.name;
    EnumDisplayMonitors(nullptr, nullptr, snapCoveFindMonitorProc,
                        reinterpret_cast<LPARAM>(&search));
    return search.handle;
}

void snapCoveForceOpaque(QImage* image)
{
    for (int y = 0; y < image->height(); ++y)
    {
        auto* pixels = reinterpret_cast<quint32*>(image->scanLine(y));
        const quint32* end = pixels + image->width();
        for (; pixels < end; ++pixels)
        {
            *pixels |= 0xFF000000u;
        }
    }
}

QImage snapCoveCopyTexture(const std::shared_ptr<SnapCoveWgcDevice>& resources,
                           SnapCoveWgcSession* session, const Direct3D11CaptureFrame& frame,
                           QString* error)
{
    const IDirect3DSurface surface = frame.Surface();
    if (!surface)
    {
        if (error)
        {
            *error = QStringLiteral("WGC 帧缺少有效的 D3D 表面");
        }
        return {};
    }
    ComPtr<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess> access;
    winrt::check_hresult(
        winrt::get_unknown(surface)->QueryInterface(IID_PPV_ARGS(access.GetAddressOf())));

    ComPtr<ID3D11Texture2D> texture;
    winrt::check_hresult(access->GetInterface(IID_PPV_ARGS(texture.GetAddressOf())));

    D3D11_TEXTURE2D_DESC description{};
    texture->GetDesc(&description);
    if (description.Format != DXGI_FORMAT_B8G8R8A8_UNORM &&
        description.Format != DXGI_FORMAT_B8G8R8A8_UNORM_SRGB)
    {
        if (error)
        {
            *error = QStringLiteral("WGC 纹理格式不支持: %1").arg(int(description.Format));
        }
        return {};
    }

    std::lock_guard<std::mutex> d3dLock(resources->d3dMutex);

    ComPtr<ID3D11Texture2D> staging;
    if (session->staging)
    {
        D3D11_TEXTURE2D_DESC stagingDescription{};
        session->staging->GetDesc(&stagingDescription);
        if (stagingDescription.Width != description.Width ||
            stagingDescription.Height != description.Height)
        {
            session->staging.Reset();
        }
    }
    if (!session->staging)
    {
        D3D11_TEXTURE2D_DESC stagingDescription = description;
        stagingDescription.Usage = D3D11_USAGE_STAGING;
        stagingDescription.BindFlags = 0;
        stagingDescription.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        stagingDescription.MiscFlags = 0;
        stagingDescription.MipLevels = 1;
        stagingDescription.ArraySize = 1;
        const HRESULT hr = resources->device->CreateTexture2D(&stagingDescription, nullptr,
                                                              session->staging.GetAddressOf());
        if (FAILED(hr))
        {
            if (error)
            {
                *error = QStringLiteral("创建 WGC 暂存纹理失败: 0x%1")
                             .arg(quint32(hr), 8, 16, QLatin1Char('0'));
            }
            return {};
        }
    }
    staging = session->staging;

    resources->context->CopyResource(staging.Get(), texture.Get());

    D3D11_MAPPED_SUBRESOURCE mapped{};
    const HRESULT hr = resources->context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(hr))
    {
        if (error)
        {
            *error = QStringLiteral("映射 WGC 暂存纹理失败: 0x%1")
                         .arg(quint32(hr), 8, 16, QLatin1Char('0'));
        }
        return {};
    }

    QImage image(int(description.Width), int(description.Height), QImage::Format_ARGB32);
    if (image.isNull())
    {
        resources->context->Unmap(staging.Get(), 0);
        if (error)
        {
            *error = QStringLiteral("分配 WGC 帧内存失败");
        }
        return {};
    }

    const size_t sourceLineBytes = size_t(description.Width) * 4;
    if (mapped.RowPitch == sourceLineBytes)
    {
        std::memcpy(image.bits(), mapped.pData, sourceLineBytes * size_t(description.Height));
    }
    else
    {
        for (UINT y = 0; y < description.Height; ++y)
        {
            std::memcpy(image.scanLine(int(y)),
                        static_cast<const BYTE*>(mapped.pData) + size_t(y) * mapped.RowPitch,
                        sourceLineBytes);
        }
    }
    resources->context->Unmap(staging.Get(), 0);

    snapCoveForceOpaque(&image);
    image.setDevicePixelRatio(1.0);
    return image;
}

void snapCoveHandleFrame(const std::shared_ptr<SnapCoveWgcDevice>& resources,
                         const std::shared_ptr<SnapCoveWgcSession>& session,
                         const Direct3D11CaptureFramePool& sender)
{
    bool shouldCopy = false;
    {
        std::lock_guard<std::mutex> lock(session->mutex);
        if (session->closing)
        {
            return;
        }
        ++session->handlersInFlight;
        const qint64 nowMs = snapCoveSteadyMs();
        shouldCopy = session->waiterPending || nowMs < session->keepCopyUntilMs ||
                     nowMs - session->lastCopySteadyMs >= snapCoveIdleCopyIntervalMs;
    }

    Direct3D11CaptureFrame frame{nullptr};
    QString copyError;
    try
    {
        frame = sender.TryGetNextFrame();
        if (frame && shouldCopy)
        {
            QImage image = snapCoveCopyTexture(resources, session.get(), frame, &copyError);
            if (!image.isNull())
            {
                std::lock_guard<std::mutex> lock(session->mutex);
                session->latest = std::move(image);
                session->latestTimestampMs = snapCoveSteadyMs();
                session->lastCopySteadyMs = session->latestTimestampMs;
                ++session->frameCount;
                session->frameCv.notify_all();
            }
            else if (!copyError.isEmpty())
            {
                std::lock_guard<std::mutex> lock(session->mutex);
                session->error = copyError;
                session->failed = true;
                session->frameCv.notify_all();
            }
        }
    }
    catch (const winrt::hresult_error& error)
    {
        std::lock_guard<std::mutex> lock(session->mutex);
        session->error = snapCoveHresultText(error);
        session->failed = true;
        session->frameCv.notify_all();
    }
    catch (const std::exception& error)
    {
        std::lock_guard<std::mutex> lock(session->mutex);
        session->error = QString::fromUtf8(error.what());
        session->failed = true;
        session->frameCv.notify_all();
    }
    catch (...)
    {
        std::lock_guard<std::mutex> lock(session->mutex);
        session->error = QStringLiteral("WGC 帧回调未知异常");
        session->failed = true;
        session->frameCv.notify_all();
    }

    if (frame)
    {
        frame.Close();
    }

    {
        std::lock_guard<std::mutex> lock(session->mutex);
        --session->handlersInFlight;
        session->frameCv.notify_all();
    }
}

}

class SnapCoveWgcCaptureBackend::Impl
{
  public:
    Impl() = default;
    ~Impl()
    {
        shutdown();
    }

    bool shutdown(int timeoutMs = snapCoveWorkerJoinTimeoutMs)
    {
        {
            std::lock_guard<std::mutex> lock(snapCoveQueueMutex_);
            snapCoveStopping_ = true;
        }
        snapCoveQueueCv_.notify_all();
        snapCoveReadyCv_.notify_all();

        if (!snapCoveWorker_.joinable())
        {
            return true;
        }
        if (snapCoveWorker_.get_id() == std::this_thread::get_id())
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("WGC 工作线程尝试自停止，已分离线程"));
            snapCoveWorker_.detach();
            return false;
        }

#if defined(Q_OS_WIN)
        HANDLE nativeHandle = snapCoveWorker_.native_handle();
        if (nativeHandle &&
            WaitForSingleObject(nativeHandle, DWORD(std::max(1, timeoutMs))) == WAIT_OBJECT_0)
        {
            snapCoveWorker_.join();
            return true;
        }
        SNAPCOVE_LOG_WARN(logcategory::Capture, QStringLiteral("WGC 工作线程未能在 %1 ms 内退出，"
                                                               "分离线程并由后端对象保活")
                                                    .arg(timeoutMs));
        snapCoveWorker_.detach();
        return false;
#else
        Q_UNUSED(timeoutMs)
        snapCoveWorker_.join();
        return true;
#endif
    }

    bool isSupported(QString* reason) const
    {
        try
        {
            if (!GraphicsCaptureSession::IsSupported())
            {
                if (reason)
                {
                    *reason = QStringLiteral("当前系统不支持 Windows Graphics Capture");
                }
                return false;
            }
#if defined(Q_OS_WIN)
            if (snapCoveWindowsBuildNumber() < 22000)
            {
                if (reason)
                {
                    *reason =
                        QStringLiteral("Windows 10 的 WGC 会绘制系统黄色捕获边框，改用 GDI 截图");
                }
                return false;
            }
#endif
            return true;
        }
        catch (const winrt::hresult_error& error)
        {
            if (reason)
            {
                *reason = snapCoveHresultText(error);
            }
            return false;
        }
        catch (...)
        {
            if (reason)
            {
                *reason = QStringLiteral("检查 WGC 支持时发生未知异常");
            }
            return false;
        }
    }

    bool prewarm(const QVector<SnapCoveScreenInfo>& screens, QString* error)
    {
        if (!ensureWorker(error))
        {
            return false;
        }
        const QVector<SnapCoveScreenInfo> copy = screens;
        postJobDetached(
            [this, copy]
            {
                QStringList failures;
                for (const SnapCoveScreenInfo& screen : copy)
                {
                    QString sessionError;
                    if (!ensureSession(screen, false, &sessionError))
                    {
                        failures.append(QStringLiteral("%1: %2").arg(screen.name, sessionError));
                    }
                }
                if (!failures.isEmpty())
                {
                    SNAPCOVE_LOG_WARN(logcategory::Capture,
                                      QStringLiteral("WGC 预热部分失败: %1")
                                          .arg(failures.join(QStringLiteral("; "))));
                }
            });
        return true;
    }

    void release()
    {
        if (!isWorkerRunning())
        {
            return;
        }
        {
            std::lock_guard<std::mutex> lock(snapCoveQueueMutex_);
            const qint64 nowMs = snapCoveSteadyMs();
            if (snapCoveLastJobTimeoutMs_ != 0 &&
                nowMs - snapCoveLastJobTimeoutMs_ < snapCoveJobTimeoutCooldownMs)
            {
                SNAPCOVE_LOG_WARN(logcategory::Capture,
                                  QStringLiteral("WGC 工作线程不健康，release 跳过会话清理"));
                return;
            }
        }
        postJob([this] { closeAllSessions(); }, snapCoveJobTimeoutMs, nullptr);
    }

    void invalidate()
    {
        if (!isWorkerRunning())
        {
            return;
        }
        postJob(
            [this]
            {
                closeAllSessions();
                {
                    std::lock_guard<std::mutex> lock(snapCoveSessionsMutex_);
                    snapCoveDevice_.reset();
                }
                try
                {
                    initializeDevice();
                    setInitializationResult(true, QString());
                }
                catch (const winrt::hresult_error& error)
                {
                    setInitializationResult(false, snapCoveHresultText(error));
                }
                catch (const std::exception& error)
                {
                    setInitializationResult(false, QString::fromUtf8(error.what()));
                }
                catch (...)
                {
                    setInitializationResult(false, QStringLiteral("重建 WGC 设备时发生未知异常"));
                }
            },
            snapCoveJobTimeoutMs, nullptr);
    }

    QVector<SnapCoveScreenCaptureResult> capture(const QVector<SnapCoveScreenInfo>& screens,
                                                 const SnapCoveCaptureOptions& options)
    {
        QVector<SnapCoveScreenCaptureResult> results;
        results.reserve(screens.size());

        QString startError;
        if (!ensureWorker(&startError))
        {
            for (const SnapCoveScreenInfo& screen : screens)
            {
                SnapCoveScreenCaptureResult result;
                result.screen = screen;
                result.backendId = QStringLiteral("WGC");
                result.error = startError;
                results.append(std::move(result));
            }
            return results;
        }

        for (const SnapCoveScreenInfo& screen : screens)
        {
            QElapsedTimer timer;
            timer.start();

            SnapCoveScreenCaptureResult result;
            result.screen = screen;
            result.backendId = QStringLiteral("WGC");

            auto shared = std::make_shared<SnapCoveScreenCaptureResult>();
            shared->screen = screen;
            shared->backendId = QStringLiteral("WGC");

            QString jobError;
            const bool finished = postJob(
                [this, screen, options, shared]
                {
                    QString sessionError;
                    std::shared_ptr<SnapCoveWgcSession> session =
                        ensureSession(screen, options.includeCursor, &sessionError);
                    if (!session)
                    {
                        shared->error = sessionError;
                        return;
                    }

                    QImage image;
                    {
                        std::unique_lock<std::mutex> lock(session->mutex);
                        if (options.requireFreshFrame || options.keepLatest)
                        {
                            session->keepCopyUntilMs = std::max(
                                session->keepCopyUntilMs,
                                snapCoveSteadyMs() + std::max(1, options.timeoutMs) + 1000);
                        }
                        session->waiterPending = true;
                        const qint64 firstCount = session->frameCount;
                        const qint64 nowMs = snapCoveSteadyMs();
                        bool fresh =
                            !options.requireFreshFrame && !session->latest.isNull() &&
                            (options.keepLatest || (nowMs - session->latestTimestampMs) < 200);
                        if (!fresh)
                        {
                            const int waitMs = options.requireFreshFrame
                                                   ? std::max(1, options.timeoutMs)
                                                   : std::min(std::max(1, options.timeoutMs),
                                                              snapCoveFreshFrameGraceMs);
                            fresh = session->frameCv.wait_for(
                                lock, std::chrono::milliseconds(waitMs),
                                [&session, firstCount]
                                {
                                    return session->closing || session->failed ||
                                           !session->error.isEmpty() ||
                                           session->frameCount > firstCount;
                                });
                            if (!fresh && !options.requireFreshFrame && session->latest.isNull())
                            {
                                session->frameCv.wait_for(
                                    lock, std::chrono::milliseconds(std::max(1, options.timeoutMs)),
                                    [&session, firstCount]
                                    {
                                        return session->closing || session->failed ||
                                               !session->error.isEmpty() ||
                                               session->frameCount > firstCount;
                                    });
                            }
                        }
                        session->waiterPending = false;
                        if (session->failed || !session->error.isEmpty())
                        {
                            shared->error = session->error;
                        }
                        else if (options.requireFreshFrame && !fresh)
                        {
                            shared->error =
                                QStringLiteral("等待 WGC 新帧超时 (%1 ms)").arg(options.timeoutMs);
                        }
                        else if (!session->latest.isNull())
                        {
                            image = session->latest;
                        }
                        else
                        {
                            shared->error =
                                QStringLiteral("等待 WGC 首帧超时 (%1 ms)").arg(options.timeoutMs);
                        }
                    }

                    if (!image.isNull())
                    {
                        const QSize expected = screen.geometryPx.size();
                        if (image.size() != expected && !expected.isEmpty())
                        {
                            shared->error = QStringLiteral("WGC 帧尺寸 %1x%2 与屏幕 %3x%4 不一致")
                                                .arg(image.width())
                                                .arg(image.height())
                                                .arg(expected.width())
                                                .arg(expected.height());
                            return;
                        }
                        shared->image = std::move(image);
                    }
                },
                snapCoveJobTimeoutMs, &jobError);

            if (finished)
            {
                result = std::move(*shared);
            }
            else
            {
                result.error = jobError.isEmpty() ? QStringLiteral("WGC 采集任务失败") : jobError;
            }
            result.elapsedMs = timer.elapsed();
            results.append(std::move(result));
        }

        return results;
    }

    SnapCoveWindowCaptureResult captureWindow(quintptr nativeHandle,
                                              const SnapCoveCaptureOptions& options)
    {
        SnapCoveWindowCaptureResult result;
        result.backendId = QStringLiteral("WGC-Window");

        QElapsedTimer timer;
        timer.start();

        QString startError;
        if (!ensureWorker(&startError))
        {
            result.error = startError;
            result.elapsedMs = timer.elapsed();
            return result;
        }

        auto shared = std::make_shared<SnapCoveWindowCaptureResult>();
        QString jobError;
        const bool finished = postJob([this, nativeHandle, options, shared]
                                      { *shared = captureWindowOnWorker(nativeHandle, options); },
                                      snapCoveWindowCaptureBudgetMs + 1000, &jobError);
        if (finished)
        {
            result = std::move(*shared);
        }
        else
        {
            result.error = jobError.isEmpty() ? QStringLiteral("WGC 窗口采集任务失败") : jobError;
        }
        result.elapsedMs = timer.elapsed();
        return result;
    }

    void prepareWindowCapture(quintptr nativeHandle, bool includeCursor)
    {
        QString startError;
        if (!ensureWorker(&startError))
        {
            return;
        }
        const quint64 generation = snapCovePrepareGeneration_.fetch_add(1) + 1;
        postJobDetached([this, nativeHandle, includeCursor, generation]
                        { prepareWindowCaptureOnWorker(nativeHandle, includeCursor, generation); });
    }

  private:
    std::shared_ptr<SnapCoveWgcSession>
    createWindowSession(HWND hwnd, bool includeCursor,
                        const std::shared_ptr<SnapCoveWgcDevice>& resources, QString* error)
    {
        auto session = std::make_shared<SnapCoveWgcSession>();
        try
        {
            auto interop =
                winrt::get_activation_factory<GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
            winrt::check_hresult(interop->CreateForWindow(
                hwnd, winrt::guid_of<GraphicsCaptureItem>(), winrt::put_abi(session->item)));

            const winrt::Windows::Graphics::SizeInt32 itemSize = session->item.Size();
            if (itemSize.Width < 2 || itemSize.Height < 2)
            {
                if (error)
                {
                    *error = QStringLiteral("窗口采集尺寸无效: %1x%2")
                                 .arg(itemSize.Width)
                                 .arg(itemSize.Height);
                }
                closeDetachedSession(session);
                return nullptr;
            }

            session->cursorEnabled = includeCursor;
            session->pool = Direct3D11CaptureFramePool::CreateFreeThreaded(
                resources->winrtDevice, DirectXPixelFormat::B8G8R8A8UIntNormalized, 3, itemSize);
            session->captureSession = session->pool.CreateCaptureSession(session->item);

            try
            {
                session->captureSession.IsCursorCaptureEnabled(includeCursor);
            }
            catch (...)
            {
            }
            try
            {
                session->captureSession.IsBorderRequired(false);
            }
            catch (...)
            {
            }

            std::shared_ptr<SnapCoveWgcDevice> capturedResources = resources;
            session->frameToken = session->pool.FrameArrived(
                [capturedResources, session](const Direct3D11CaptureFramePool& sender,
                                             const winrt::Windows::Foundation::IInspectable&)
                { snapCoveHandleFrame(capturedResources, session, sender); });
            session->hasFrameToken = true;

            session->captureSession.StartCapture();
            return session;
        }
        catch (const winrt::hresult_error& caught)
        {
            if (error)
            {
                *error = snapCoveHresultText(caught);
            }
        }
        catch (const std::exception& caught)
        {
            if (error)
            {
                *error = QString::fromUtf8(caught.what());
            }
        }
        catch (...)
        {
            if (error)
            {
                *error = QStringLiteral("未知异常");
            }
        }
        closeDetachedSession(session);
        return nullptr;
    }

    SnapCoveWindowCaptureResult captureWindowOnWorker(quintptr nativeHandle,
                                                      const SnapCoveCaptureOptions& options,
                                                      bool allowPrepared = true,
                                                      int budgetMs = snapCoveWindowCaptureBudgetMs)
    {
        SnapCoveWindowCaptureResult result;
        result.backendId = QStringLiteral("WGC-Window");

        const qint64 startedMs = snapCoveSteadyMs();
        const auto remainingBudget = [&startedMs, budgetMs]() -> int
        { return std::max(1, budgetMs - int(snapCoveSteadyMs() - startedMs)); };

        HWND hwnd = reinterpret_cast<HWND>(nativeHandle);
        if (!hwnd || !IsWindow(hwnd))
        {
            result.error = QStringLiteral("窗口句柄无效");
            return result;
        }
        if (!IsWindowVisible(hwnd) || IsIconic(hwnd))
        {
            result.error = QStringLiteral("窗口不可见或已最小化");
            return result;
        }
        if (IsHungAppWindow(hwnd))
        {
            result.error = QStringLiteral("窗口无响应");
            return result;
        }

        result.framePhysical = SnapCoveWindowDetector::framePhysical(nativeHandle);
        if (result.framePhysical.width() < 2 || result.framePhysical.height() < 2)
        {
            result.error = QStringLiteral("窗口物理矩形无效");
            return result;
        }

        std::shared_ptr<SnapCoveWgcDevice> resources;
        {
            std::lock_guard<std::mutex> lock(snapCoveSessionsMutex_);
            resources = snapCoveDevice_;
        }
        if (!resources)
        {
            result.error = QStringLiteral("WGC 设备不可用");
            return result;
        }

        std::shared_ptr<SnapCoveWgcSession> session;
        bool reusedPrepared = false;
        if (allowPrepared && snapCovePreparedWindow_)
        {
            session = std::move(snapCovePreparedWindow_);
            snapCovePreparedWindow_.reset();
            const bool handleMatches = snapCovePreparedHandle_ == nativeHandle;
            const bool cursorMatches = snapCovePreparedCursor_ == options.includeCursor;
            snapCovePreparedHandle_ = 0;
            snapCovePreparedCursor_ = false;

            bool usable = handleMatches && cursorMatches && !session->failed;
            if (usable)
            {
                const winrt::Windows::Graphics::SizeInt32 itemSize = session->item.Size();
                usable = itemSize.Width == result.framePhysical.width() &&
                         itemSize.Height == result.framePhysical.height();
            }
            if (usable)
            {
                reusedPrepared = true;
            }
            else
            {
                closeDetachedSession(session);
                session.reset();
            }
        }

        if (!session)
        {
            QString createError;
            session = createWindowSession(hwnd, options.includeCursor, resources, &createError);
            if (!session)
            {
                result.error = QStringLiteral("窗口采集失败: %1")
                                   .arg(createError.isEmpty() ? QStringLiteral("无法创建采集会话")
                                                              : createError);
                return result;
            }
        }

        QImage image;
        QString waitError;
        {
            std::unique_lock<std::mutex> lock(session->mutex);
            if (options.requireFreshFrame || options.keepLatest)
            {
                session->keepCopyUntilMs =
                    std::max(session->keepCopyUntilMs,
                             snapCoveSteadyMs() + std::max(1, options.timeoutMs) + 1000);
            }
            session->waiterPending = true;
            const qint64 firstCount = session->frameCount;
            if (session->latest.isNull() || firstCount == 0)
            {
                const int firstWaitMs = std::min(std::max(1, options.timeoutMs), remainingBudget());
                session->frameCv.wait_for(lock, std::chrono::milliseconds(firstWaitMs),
                                          [&session]
                                          {
                                              return session->closing || session->failed ||
                                                     !session->error.isEmpty() ||
                                                     !session->latest.isNull();
                                          });
            }
            if (!session->latest.isNull())
            {
                const qint64 afterFirstCount = session->frameCount;
                const int graceWaitMs = std::min<int>(snapCoveFreshFrameGraceMs, remainingBudget());
                session->frameCv.wait_for(lock, std::chrono::milliseconds(std::max(1, graceWaitMs)),
                                          [&session, afterFirstCount]
                                          {
                                              return session->closing || session->failed ||
                                                     session->frameCount > afterFirstCount;
                                          });
            }
            session->waiterPending = false;
            if (session->failed || !session->error.isEmpty())
            {
                waitError = session->error;
            }
            else if (options.requireFreshFrame && session->frameCount <= firstCount)
            {
                waitError = QStringLiteral("等待窗口新帧超时 (%1 ms)").arg(options.timeoutMs);
            }
            else if (!session->latest.isNull())
            {
                image = session->latest;
            }
            else
            {
                waitError = QStringLiteral("等待窗口首帧超时 (%1 ms)").arg(options.timeoutMs);
            }
        }

        if (!image.isNull())
        {
            result.image = std::move(image);
        }
        else
        {
            result.error = waitError;
        }

        closeDetachedSession(session);

        if (!result.isOk() && reusedPrepared && remainingBudget() > 600)
        {
            SNAPCOVE_LOG_WARN(
                logcategory::Capture,
                QStringLiteral("预热窗口会话取帧失败，回退一次性采集: %1").arg(result.error));
            return captureWindowOnWorker(nativeHandle, options, false, remainingBudget());
        }

        if (result.isOk() && result.image.size() != result.framePhysical.size())
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("WGC 窗口帧尺寸 %1x%2 与 DWM 帧 %3x%4 不一致，"
                                             "将由调用方缩放或回退")
                                  .arg(result.image.width())
                                  .arg(result.image.height())
                                  .arg(result.framePhysical.width())
                                  .arg(result.framePhysical.height()));
        }
        return result;
    }

    void prepareWindowCaptureOnWorker(quintptr nativeHandle, bool includeCursor, quint64 generation)
    {
        if (generation != snapCovePrepareGeneration_.load())
        {
            return;
        }
        if (nativeHandle == snapCovePreparedHandle_ && snapCovePreparedWindow_ &&
            !snapCovePreparedWindow_->failed && snapCovePreparedCursor_ == includeCursor)
        {
            return;
        }

        closePreparedWindow();
        if (nativeHandle == 0)
        {
            return;
        }

        HWND hwnd = reinterpret_cast<HWND>(nativeHandle);
        if (!hwnd || !IsWindow(hwnd) || !IsWindowVisible(hwnd) || IsIconic(hwnd) ||
            IsHungAppWindow(hwnd))
        {
            return;
        }
        const QRect frame = SnapCoveWindowDetector::framePhysical(nativeHandle);
        if (frame.width() < 2 || frame.height() < 2)
        {
            return;
        }

        std::shared_ptr<SnapCoveWgcDevice> resources;
        {
            std::lock_guard<std::mutex> lock(snapCoveSessionsMutex_);
            resources = snapCoveDevice_;
        }
        if (!resources)
        {
            return;
        }

        QString createError;
        std::shared_ptr<SnapCoveWgcSession> session =
            createWindowSession(hwnd, includeCursor, resources, &createError);
        if (!session)
        {
            SNAPCOVE_LOG_DEBUG(logcategory::Capture,
                               QStringLiteral("预热窗口采集失败: %1").arg(createError));
            return;
        }
        if (generation != snapCovePrepareGeneration_.load())
        {
            closeDetachedSession(session);
            return;
        }
        snapCovePreparedWindow_ = std::move(session);
        snapCovePreparedHandle_ = nativeHandle;
        snapCovePreparedCursor_ = includeCursor;
    }

    void closePreparedWindow()
    {
        if (snapCovePreparedWindow_)
        {
            closeDetachedSession(snapCovePreparedWindow_);
            snapCovePreparedWindow_.reset();
        }
        snapCovePreparedHandle_ = 0;
        snapCovePreparedCursor_ = false;
    }

    bool ensureWorker(QString* error)
    {
        QString initError;
        {
            std::lock_guard<std::mutex> lock(snapCoveQueueMutex_);
            if (snapCoveStopping_)
            {
                if (error)
                {
                    *error = QStringLiteral("WGC 工作线程已停止");
                }
                return false;
            }
            if (!snapCoveWorker_.joinable())
            {
                snapCoveWorker_ = std::thread([this] { workerMain(); });
            }
        }

        std::unique_lock<std::mutex> lock(snapCoveQueueMutex_);
        const bool ready = snapCoveReadyCv_.wait_for(
            lock, std::chrono::milliseconds(snapCoveWorkerInitTimeoutMs),
            [this] { return snapCoveInitializationDone_ || snapCoveStopping_; });
        if (!ready)
        {
            lock.unlock();
            if (error)
            {
                *error = QStringLiteral("WGC 工作线程初始化超时 (%1 ms)")
                             .arg(snapCoveWorkerInitTimeoutMs);
            }
            SNAPCOVE_LOG_WARN(
                logcategory::Capture,
                QStringLiteral("WGC 工作线程初始化超时 (%1 ms)").arg(snapCoveWorkerInitTimeoutMs));
            return false;
        }
        if (!snapCoveInitialized_)
        {
            initError = snapCoveInitError_.isEmpty() ? QStringLiteral("WGC 工作线程初始化失败")
                                                     : snapCoveInitError_;
        }
        lock.unlock();

        if (!initError.isEmpty())
        {
            if (error)
            {
                *error = initError;
            }
            return false;
        }
        return true;
    }

    bool isWorkerRunning() const
    {
        std::lock_guard<std::mutex> lock(snapCoveQueueMutex_);
        if (!snapCoveWorker_.joinable() || snapCoveStopping_)
        {
            return false;
        }
        return !(snapCoveInitializationDone_ && !snapCoveInitialized_);
    }

    bool postJob(std::function<void()> run, int timeoutMs, QString* error)
    {
        auto done = std::make_shared<std::promise<void>>();
        std::future<void> future = done->get_future();
        {
            std::lock_guard<std::mutex> lock(snapCoveQueueMutex_);
            if (snapCoveStopping_)
            {
                if (error)
                {
                    *error = QStringLiteral("WGC 工作线程正在停止");
                }
                return false;
            }
            const qint64 nowMs = snapCoveSteadyMs();
            if (snapCoveLastJobTimeoutMs_ != 0 &&
                nowMs - snapCoveLastJobTimeoutMs_ < snapCoveJobTimeoutCooldownMs &&
                !snapCoveStopping_)
            {
                SNAPCOVE_LOG_WARN(logcategory::Capture,
                                  QStringLiteral("WGC 工作线程不健康，任务快速失败"));
                if (error)
                {
                    *error = QStringLiteral("WGC 工作线程不健康（最近一次任务超时）");
                }
                return false;
            }
            snapCoveJobs_.push_back({std::move(run), done});
        }
        snapCoveQueueCv_.notify_one();
        if (future.wait_for(std::chrono::milliseconds(std::max(1, timeoutMs))) ==
            std::future_status::ready)
        {
            return true;
        }
        {
            std::lock_guard<std::mutex> lock(snapCoveQueueMutex_);
            snapCoveLastJobTimeoutMs_ = snapCoveSteadyMs();
        }
        SNAPCOVE_LOG_WARN(logcategory::Capture,
                          QStringLiteral("WGC 任务等待超时 (%1 ms)，已放弃等待").arg(timeoutMs));
        if (error)
        {
            *error = QStringLiteral("WGC 任务等待超时 (%1 ms)").arg(timeoutMs);
        }
        return false;
    }

    void postJobDetached(std::function<void()> run)
    {
        {
            std::lock_guard<std::mutex> lock(snapCoveQueueMutex_);
            if (snapCoveJobs_.size() >= snapCoveDetachedQueueLimit)
            {
                SNAPCOVE_LOG_DEBUG(logcategory::Capture,
                                   QStringLiteral("WGC 任务队列积压，丢弃预热任务"));
                return;
            }
            snapCoveJobs_.push_back({std::move(run), nullptr});
        }
        snapCoveQueueCv_.notify_one();
    }

    void workerMain()
    {
        bool apartmentInitialized = false;
        try
        {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
            apartmentInitialized = true;
        }
        catch (const winrt::hresult_error& error)
        {
            if (error.code() != RPC_E_CHANGED_MODE)
            {
                setInitializationResult(false, snapCoveHresultText(error));
                return;
            }
        }

        QString initError;
        try
        {
            if (!GraphicsCaptureSession::IsSupported())
            {
                initError = QStringLiteral("当前系统不支持 Windows Graphics Capture");
            }
            else
            {
                initializeDevice();
            }
        }
        catch (const winrt::hresult_error& error)
        {
            initError = snapCoveHresultText(error);
        }
        catch (const std::exception& error)
        {
            initError = QString::fromUtf8(error.what());
        }
        catch (...)
        {
            initError = QStringLiteral("初始化 WGC 设备时发生未知异常");
        }

        if (!initError.isEmpty())
        {
            setInitializationResult(false, initError);
        }
        else
        {
            setInitializationResult(true, QString());
        }

        for (;;)
        {
            std::function<void()> job;
            std::shared_ptr<std::promise<void>> done;
            {
                std::unique_lock<std::mutex> lock(snapCoveQueueMutex_);
                snapCoveQueueCv_.wait(lock, [this]
                                      { return snapCoveStopping_ || !snapCoveJobs_.empty(); });
                if (snapCoveJobs_.empty())
                {
                    if (snapCoveStopping_)
                    {
                        break;
                    }
                    continue;
                }
                SnapCoveWgcJob next = std::move(snapCoveJobs_.front());
                snapCoveJobs_.pop_front();
                job = std::move(next.run);
                done = std::move(next.done);
            }

            try
            {
                if (job)
                {
                    job();
                }
            }
            catch (const winrt::hresult_error& error)
            {
                SNAPCOVE_LOG_ERROR(
                    logcategory::Capture,
                    QStringLiteral("WGC 任务异常: %1").arg(snapCoveHresultText(error)));
            }
            catch (const std::exception& error)
            {
                SNAPCOVE_LOG_ERROR(
                    logcategory::Capture,
                    QStringLiteral("WGC 任务异常: %1").arg(QString::fromUtf8(error.what())));
            }
            catch (...)
            {
                SNAPCOVE_LOG_ERROR(logcategory::Capture, QStringLiteral("WGC 任务未知异常"));
            }
            if (done)
            {
                done->set_value();
            }
        }

        closeAllSessions();
        snapCoveDevice_.reset();
        if (apartmentInitialized)
        {
            winrt::uninit_apartment();
        }
    }

    void setInitializationResult(bool ok, const QString& error)
    {
        {
            std::lock_guard<std::mutex> lock(snapCoveQueueMutex_);
            snapCoveInitialized_ = ok;
            snapCoveInitError_ = error;
            snapCoveInitializationDone_ = true;
        }
        snapCoveReadyCv_.notify_all();
    }

    void initializeDevice()
    {
        auto resources = std::make_shared<SnapCoveWgcDevice>();

        const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1};
        D3D_FEATURE_LEVEL selected = D3D_FEATURE_LEVEL_11_0;
        HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                       D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, ARRAYSIZE(levels),
                                       D3D11_SDK_VERSION, resources->device.GetAddressOf(),
                                       &selected, resources->context.GetAddressOf());
        if (FAILED(hr))
        {
            hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr,
                                   D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, ARRAYSIZE(levels),
                                   D3D11_SDK_VERSION, resources->device.GetAddressOf(), &selected,
                                   resources->context.GetAddressOf());
        }
        if (FAILED(hr))
        {
            throw winrt::hresult_error(hr, L"D3D11CreateDevice failed");
        }

        ComPtr<IDXGIDevice> dxgiDevice;
        hr = resources->device.As(&dxgiDevice);
        if (FAILED(hr))
        {
            throw winrt::hresult_error(hr, L"ID3D11Device as IDXGIDevice failed");
        }

        winrt::com_ptr<IInspectable> inspectable;
        hr = CreateDirect3D11DeviceFromDXGIDevice(dxgiDevice.Get(), inspectable.put());
        if (FAILED(hr))
        {
            throw winrt::hresult_error(hr, L"CreateDirect3D11DeviceFromDXGIDevice failed");
        }
        resources->winrtDevice = inspectable.as<IDirect3DDevice>();

        std::lock_guard<std::mutex> lock(snapCoveSessionsMutex_);
        snapCoveDevice_ = std::move(resources);
    }

    std::shared_ptr<SnapCoveWgcSession> ensureSession(const SnapCoveScreenInfo& screen,
                                                      bool includeCursor, QString* error)
    {
        std::shared_ptr<SnapCoveWgcDevice> resources;
        {
            std::lock_guard<std::mutex> lock(snapCoveSessionsMutex_);
            resources = snapCoveDevice_;
        }
        if (!resources)
        {
            if (error)
            {
                *error = QStringLiteral("WGC 设备不可用");
            }
            return nullptr;
        }

        const HMONITOR monitor = snapCoveResolveMonitor(screen);
        if (!monitor)
        {
            if (error)
            {
                *error = QStringLiteral("无法解析屏幕 %1 的 HMONITOR").arg(screen.name);
            }
            return nullptr;
        }
        const quintptr key = reinterpret_cast<quintptr>(monitor);

        std::shared_ptr<SnapCoveWgcSession> session;
        {
            std::lock_guard<std::mutex> lock(snapCoveSessionsMutex_);
            const auto it = snapCoveSessions_.find(key);
            if (it != snapCoveSessions_.end())
            {
                session = it->second;
                if (session->failed ||
                    (session->item &&
                     (int(session->item.Size().Width) != screen.geometryPx.width() ||
                      int(session->item.Size().Height) != screen.geometryPx.height())))
                {
                    closeSessionLocked(session);
                    session.reset();
                }
            }
        }

        if (session)
        {
            bool cursorMatches = false;
            {
                std::lock_guard<std::mutex> lock(session->mutex);
                cursorMatches = session->cursorEnabled == includeCursor;
            }
            if (cursorMatches)
            {
                return session;
            }

            {
                std::lock_guard<std::mutex> lock(snapCoveSessionsMutex_);
                closeSessionLocked(session);
            }
            session.reset();
        }

        session = std::make_shared<SnapCoveWgcSession>();
        session->key = key;
        session->cursorEnabled = includeCursor;

        try
        {
            auto interop =
                winrt::get_activation_factory<GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
            winrt::check_hresult(interop->CreateForMonitor(
                monitor, winrt::guid_of<GraphicsCaptureItem>(), winrt::put_abi(session->item)));

            session->pool = Direct3D11CaptureFramePool::CreateFreeThreaded(
                resources->winrtDevice, DirectXPixelFormat::B8G8R8A8UIntNormalized, 3,
                session->item.Size());
            session->captureSession = session->pool.CreateCaptureSession(session->item);

            try
            {
                session->captureSession.IsCursorCaptureEnabled(includeCursor);
            }
            catch (...)
            {
            }
            try
            {
                session->captureSession.IsBorderRequired(false);
            }
            catch (...)
            {
            }

            std::shared_ptr<SnapCoveWgcDevice> capturedResources = resources;
            session->frameToken = session->pool.FrameArrived(
                [capturedResources, session](const Direct3D11CaptureFramePool& sender,
                                             const winrt::Windows::Foundation::IInspectable&)
                { snapCoveHandleFrame(capturedResources, session, sender); });
            session->hasFrameToken = true;

            session->captureSession.StartCapture();
        }
        catch (const winrt::hresult_error& exception)
        {
            const QString message = snapCoveHresultText(exception);
            if (error)
            {
                *error = QStringLiteral("创建 WGC 会话失败 (%1): %2").arg(screen.name, message);
            }
            closeDetachedSession(session);
            return nullptr;
        }
        catch (const std::exception& exception)
        {
            if (error)
            {
                *error = QStringLiteral("创建 WGC 会话失败 (%1): %2")
                             .arg(screen.name, QString::fromUtf8(exception.what()));
            }
            closeDetachedSession(session);
            return nullptr;
        }
        catch (...)
        {
            if (error)
            {
                *error = QStringLiteral("创建 WGC 会话失败 (%1): 未知异常").arg(screen.name);
            }
            closeDetachedSession(session);
            return nullptr;
        }

        {
            std::lock_guard<std::mutex> lock(snapCoveSessionsMutex_);
            snapCoveSessions_.insert_or_assign(key, session);
        }
        SNAPCOVE_LOG_INFO(logcategory::Capture, QStringLiteral("WGC 会话已创建 %1 (%2x%3)")
                                                    .arg(screen.name)
                                                    .arg(screen.geometryPx.width())
                                                    .arg(screen.geometryPx.height()));
        return session;
    }

    void closeDetachedSession(const std::shared_ptr<SnapCoveWgcSession>& session)
    {
        if (!session)
        {
            return;
        }
        {
            std::lock_guard<std::mutex> lock(session->mutex);
            session->closing = true;
        }
        if (session->pool && session->hasFrameToken)
        {
            try
            {
                session->pool.FrameArrived(session->frameToken);
            }
            catch (...)
            {
            }
            session->hasFrameToken = false;
        }
        {
            std::unique_lock<std::mutex> lock(session->mutex);
            const bool handlerQuiesced = session->frameCv.wait_for(
                lock, std::chrono::milliseconds(snapCoveSessionCloseTimeoutMs),
                [&session] { return session->handlersInFlight == 0; });
            if (!handlerQuiesced)
            {
                SNAPCOVE_LOG_WARN(logcategory::Capture,
                                  QStringLiteral("WGC 会话关闭时帧回调未结束，延迟释放采集资源"));
                return;
            }
            session->staging.Reset();
        }
        if (session->captureSession)
        {
            try
            {
                session->captureSession.Close();
            }
            catch (...)
            {
            }
            session->captureSession = nullptr;
        }
        if (session->pool)
        {
            try
            {
                session->pool.Close();
            }
            catch (...)
            {
            }
            session->pool = nullptr;
        }
        session->item = nullptr;
        std::lock_guard<std::mutex> lock(session->mutex);
        session->latest = QImage();
    }

    void closeSessionLocked(const std::shared_ptr<SnapCoveWgcSession>& session)
    {
        if (!session)
        {
            return;
        }
        snapCoveSessions_.erase(session->key);
        closeDetachedSession(session);
    }

    void closeAllSessions()
    {
        std::vector<std::shared_ptr<SnapCoveWgcSession>> sessions;
        {
            std::lock_guard<std::mutex> lock(snapCoveSessionsMutex_);
            sessions.reserve(snapCoveSessions_.size());
            for (const auto& entry : snapCoveSessions_)
            {
                sessions.push_back(entry.second);
            }
            snapCoveSessions_.clear();
        }
        for (const auto& session : sessions)
        {
            closeDetachedSession(session);
        }
        closePreparedWindow();
    }

    std::thread snapCoveWorker_;
    mutable std::mutex snapCoveQueueMutex_;
    std::condition_variable snapCoveQueueCv_;
    std::condition_variable snapCoveReadyCv_;
    std::deque<SnapCoveWgcJob> snapCoveJobs_;
    bool snapCoveStopping_ = false;
    bool snapCoveInitializationDone_ = false;
    bool snapCoveInitialized_ = false;
    qint64 snapCoveLastJobTimeoutMs_ = 0;
    QString snapCoveInitError_;

    std::mutex snapCoveSessionsMutex_;
    std::map<quintptr, std::shared_ptr<SnapCoveWgcSession>> snapCoveSessions_;
    std::shared_ptr<SnapCoveWgcDevice> snapCoveDevice_;

    std::atomic<quint64> snapCovePrepareGeneration_{0};
    std::shared_ptr<SnapCoveWgcSession> snapCovePreparedWindow_;
    quintptr snapCovePreparedHandle_ = 0;
    bool snapCovePreparedCursor_ = false;
};

#else

class SnapCoveWgcCaptureBackend::Impl
{
  public:
    bool shutdown(int = 0)
    {
        return true;
    }
    bool isSupported(QString* reason) const
    {
        if (reason)
        {
            *reason = QStringLiteral("WGC 仅支持 Windows");
        }
        return false;
    }
    bool prewarm(const QVector<SnapCoveScreenInfo>&, QString* error)
    {
        if (error)
        {
            *error = QStringLiteral("WGC 仅支持 Windows");
        }
        return false;
    }
    void release() {}
    void invalidate() {}
    QVector<SnapCoveScreenCaptureResult> capture(const QVector<SnapCoveScreenInfo>& screens,
                                                 const SnapCoveCaptureOptions&)
    {
        QVector<SnapCoveScreenCaptureResult> results;
        for (const SnapCoveScreenInfo& screen : screens)
        {
            SnapCoveScreenCaptureResult result;
            result.screen = screen;
            result.backendId = QStringLiteral("WGC");
            result.error = QStringLiteral("WGC 仅支持 Windows");
            results.append(std::move(result));
        }
        return results;
    }
    SnapCoveWindowCaptureResult captureWindow(quintptr, const SnapCoveCaptureOptions&)
    {
        SnapCoveWindowCaptureResult result;
        result.backendId = QStringLiteral("WGC-Window");
        result.error = QStringLiteral("WGC 仅支持 Windows");
        return result;
    }
    void prepareWindowCapture(quintptr, bool) {}
};

#endif

SnapCoveWgcCaptureBackend::SnapCoveWgcCaptureBackend() : snapCoveImpl_(std::make_unique<Impl>()) {}

SnapCoveWgcCaptureBackend::~SnapCoveWgcCaptureBackend()
{
    if (!snapCoveImpl_)
    {
        return;
    }
    if (!snapCoveImpl_->shutdown())
    {
        SNAPCOVE_LOG_WARN(logcategory::Capture,
                          QStringLiteral("WGC 工作线程未能退出，保留后端对象以避免释放后使用"));
        snapCoveImpl_.release();
    }
}

QString SnapCoveWgcCaptureBackend::id() const
{
    return QStringLiteral("WGC");
}

int SnapCoveWgcCaptureBackend::priority() const
{
    return 100;
}

bool SnapCoveWgcCaptureBackend::isAvailable(QString* reason) const
{
    return snapCoveImpl_->isSupported(reason);
}

bool SnapCoveWgcCaptureBackend::prewarm(const QVector<SnapCoveScreenInfo>& screens, QString* error)
{
    return snapCoveImpl_->prewarm(screens, error);
}

void SnapCoveWgcCaptureBackend::release()
{
    snapCoveImpl_->release();
}

void SnapCoveWgcCaptureBackend::invalidate()
{
    snapCoveImpl_->invalidate();
}

QVector<SnapCoveScreenCaptureResult>
SnapCoveWgcCaptureBackend::captureScreens(const QVector<SnapCoveScreenInfo>& screens,
                                          const SnapCoveCaptureOptions& options)
{
    return snapCoveImpl_->capture(screens, options);
}

bool SnapCoveWgcCaptureBackend::supportsWindowCapture() const
{
#if defined(Q_OS_WIN)
    return true;
#else
    return false;
#endif
}

SnapCoveWindowCaptureResult
SnapCoveWgcCaptureBackend::captureWindow(quintptr nativeHandle,
                                         const SnapCoveCaptureOptions& options)
{
    return snapCoveImpl_->captureWindow(nativeHandle, options);
}

void SnapCoveWgcCaptureBackend::prepareWindowCapture(quintptr nativeHandle, bool includeCursor)
{
    snapCoveImpl_->prepareWindowCapture(nativeHandle, includeCursor);
}

}
