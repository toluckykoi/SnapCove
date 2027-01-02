// @Author      ：幸运锦鲤
// @Time        : 2026-11-16
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图服务实现

#include <snapcove/SnapCoveLongShotService.h>

#include <snapcove/SnapCoveCaptureServiceInterface.h>
#include <snapcove/SnapCoveCoordinateMapper.h>
#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCoveLongShotEncoder.h>
#include <snapcove/SnapCoveLongShotPreview.h>
#include <snapcove/SnapCoveLongShotStitcher.h>
#include <snapcove/SnapCoveLongShotTrim.h>
#include <snapcove/SnapCoveLongShotWindow.h>
#include <snapcove/SnapCoveMemory.h>
#include <snapcove/SnapCovePlatformServiceInterface.h>
#include <snapcove/SnapCoveTranslationInterface.h>

#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QScreen>
#include <QTimer>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <utility>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_LINUX)
#include <snapcove/SnapCoveLinuxSession.h>
#include <snapcove/SnapCoveX11Support.h>
#elif defined(Q_OS_MACOS)
#include <snapcove/SnapCoveMacSupport.h>
#endif

namespace snapcove
{

QString snapCoveLongShotCancelActionId()
{
    return QStringLiteral("snapcove.longshot.cancel");
}

namespace
{

constexpr int snapCoveTickIntervalMs = 120;
constexpr int snapCoveScrollSettleMs = 60;
constexpr int snapCoveMaxConsecutiveFailures = 8;
constexpr int snapCoveMaxConsecutiveIdle = 12;

constexpr int snapCoveWheelSettleMs = 90;
constexpr int snapCoveWheelMinCaptureGapMs = 110;

constexpr int snapCoveMinAdaptiveStepDip = 20;

constexpr int snapCoveSelectionTrimTolerancePx = 8;

constexpr int snapCoveStablePollMs = 8;
constexpr int snapCoveStableInitialDelayMs = 20;
constexpr int snapCoveStablePollCapMs = 32;
constexpr int snapCoveStableMaxWaitMs = 1000;
constexpr int snapCoveStableMaxWaitManualMs = 320;
constexpr int snapCoveManualCaptureDelayMs = 80;
constexpr int snapCoveFirstFrameWarmupMs = 120;
constexpr int snapCoveStableSampleWidth = 64;
constexpr double snapCoveStableDiffRatio = 0.004;

#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
// 仅隐藏会压住选区的工具条；选区边框是位于选区外侧的空心环，不会进入裁剪后的
// 采集区域，采集期间不再反复隐藏/恢复，避免边框持续闪烁。
class SnapCoveLongShotWorkerWindowHider
{
  public:
    SnapCoveLongShotWorkerWindowHider(quintptr barHandle)
    {
#if defined(Q_OS_LINUX)
        if (barHandle != 0)
        {
            snapCoveHidden_.append(barHandle);
            x11::setWindowMapped(barHandle, false);
            x11::flush();
            QThread::msleep(20);
        }
#elif defined(Q_OS_MACOS)
        if (barHandle != 0)
        {
            snapCoveHidden_.append(barHandle);
            mac::setWindowMapped(barHandle, false);
        }
#endif
    }

    ~SnapCoveLongShotWorkerWindowHider()
    {
        restore();
    }

    SnapCoveLongShotWorkerWindowHider(const SnapCoveLongShotWorkerWindowHider&) = delete;
    SnapCoveLongShotWorkerWindowHider& operator=(const SnapCoveLongShotWorkerWindowHider&) =
        delete;

  private:
    void restore()
    {
        if (snapCoveHidden_.isEmpty())
        {
            return;
        }
#if defined(Q_OS_LINUX)
        for (const quintptr handle : snapCoveHidden_)
        {
            x11::setWindowMapped(handle, true);
        }
        x11::flush();
#elif defined(Q_OS_MACOS)
        for (const quintptr handle : snapCoveHidden_)
        {
            mac::setWindowMapped(handle, true);
        }
#endif
        snapCoveHidden_.clear();
    }

    QVector<quintptr> snapCoveHidden_;
};
#endif

#if defined(Q_OS_WIN)
bool snapCoveIsShellOrDesktopWindow(quintptr handle)
{
    HWND window = reinterpret_cast<HWND>(handle);
    if (!window || window == GetDesktopWindow() || window == GetShellWindow())
    {
        return true;
    }
    HWND root = GetAncestor(window, GA_ROOT);
    if (root)
    {
        window = root;
    }
    wchar_t className[64]{};
    if (GetClassNameW(window, className, 64) <= 0)
    {
        return false;
    }
    return wcscmp(className, L"Progman") == 0 || wcscmp(className, L"WorkerW") == 0 ||
           wcscmp(className, L"Shell_TrayWnd") == 0 ||
           wcscmp(className, L"Shell_SecondaryTrayWnd") == 0;
}

bool snapCoveWindowUsableForLongShot(quintptr handle, const QRect& selection, QRect* windowRect)
{
    HWND window = reinterpret_cast<HWND>(handle);
    if (!window || !IsWindow(window) || !IsWindowVisible(window) || IsIconic(window) ||
        snapCoveIsShellOrDesktopWindow(handle))
    {
        return false;
    }
    RECT rect{};
    if (!GetWindowRect(window, &rect))
    {
        return false;
    }
    QRect bounds(rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top);
    HWND root = GetAncestor(window, GA_ROOT);
    if (root && root != window)
    {
        RECT rootRect{};
        if (GetWindowRect(root, &rootRect))
        {
            const QRect rootBounds(rootRect.left, rootRect.top, rootRect.right - rootRect.left,
                                   rootRect.bottom - rootRect.top);
            if (rootBounds.contains(bounds))
            {
                bounds = rootBounds;
            }
        }
    }
    if (windowRect)
    {
        *windowRect = bounds;
    }
    const QRect intersection = bounds.intersected(selection);
    if (intersection.isEmpty() || selection.isEmpty())
    {
        return false;
    }
    const qint64 selectionArea = qint64(selection.width()) * selection.height();
    const qint64 intersectionArea = qint64(intersection.width()) * intersection.height();
    return selectionArea > 0 && intersectionArea * 100 >= selectionArea * 60;
}
#endif

bool snapCoveIsTerminalTarget(quintptr handle)
{
#if defined(Q_OS_WIN)
    HWND window = reinterpret_cast<HWND>(handle);
    if (!window)
    {
        return false;
    }
    HWND root = GetAncestor(window, GA_ROOT);
    if (root)
    {
        window = root;
    }
    wchar_t className[64]{};
    if (GetClassNameW(window, className, 64) <= 0)
    {
        return false;
    }
    return wcscmp(className, L"ConsoleWindowClass") == 0 ||
           wcscmp(className, L"CASCADIA_HOSTING_WINDOW_CLASS") == 0 ||
           wcscmp(className, L"mintty") == 0 || wcscmp(className, L"PuTTY") == 0;
#elif defined(Q_OS_LINUX)
    const QString className = snapcove::x11::windowClassName(handle).toLower();
    return className.contains(QStringLiteral("terminal")) || className == QStringLiteral("xterm") ||
           className == QStringLiteral("konsole") || className == QStringLiteral("alacritty") ||
           className == QStringLiteral("kitty") || className == QStringLiteral("urxvt") ||
           className == QStringLiteral("terminator");
#else
    Q_UNUSED(handle)
    return false;
#endif
}

constexpr int snapCovePreviewRefreshMs = 250;

QVector<SnapCoveCaptureFrame> snapCoveCaptureForSelection(SnapCoveCaptureServiceInterface* capture,
                                                          const QRect& selectionPhysical,
                                                          const SnapCoveCaptureOptions& options,
                                                          QString* error)
{
    if (!capture)
    {
        if (error)
        {
            *error = QStringLiteral("采集服务不可用");
        }
        return {};
    }
    QVector<SnapCoveScreenInfo> screens;
    for (const SnapCoveScreenInfo& screen : capture->screens())
    {
        if (screen.geometryPx.intersects(selectionPhysical))
        {
            screens.append(screen);
        }
    }
    if (screens.isEmpty())
    {
        return capture->captureAll(options, error);
    }
    return capture->captureScreens(screens, options, error);
}

QImage snapCoveBuildExclusionMask(const QSize& frameSize, const QVector<QRect>& staticRects,
                                  const QVector<QRect>& dynamicRects,
                                  const QRect& selectionPhysical)
{
    if (frameSize.isEmpty() || selectionPhysical.isEmpty())
    {
        return QImage();
    }
    if (staticRects.isEmpty() && dynamicRects.isEmpty())
    {
        return QImage();
    }

    QImage mask(frameSize, QImage::Format_Grayscale8);
    mask.fill(255);

    const int frameLeft = selectionPhysical.x();
    const int frameTop = selectionPhysical.y();

    auto markRects = [&](const QVector<QRect>& rects)
    {
        for (const QRect& rect : rects)
        {
            if (rect.isEmpty())
            {
                continue;
            }
            const QRect clipped = rect.intersected(selectionPhysical);
            if (clipped.isEmpty())
            {
                continue;
            }
            const int x0 = std::max(0, clipped.x() - frameLeft);
            const int y0 = std::max(0, clipped.y() - frameTop);
            const int x1 = std::min(frameSize.width() - 1, clipped.right() - frameLeft);
            const int y1 = std::min(frameSize.height() - 1, clipped.bottom() - frameTop);
            if (x1 < x0 || y1 < y0)
            {
                continue;
            }
            for (int y = y0; y <= y1; ++y)
            {
                uchar* line = mask.scanLine(y);
                std::memset(line + x0, 0, size_t(x1 - x0 + 1));
            }
        }
    };
    markRects(staticRects);
    markRects(dynamicRects);
    return mask;
}

QImage snapCoveGrayFrame(const QImage& image)
{
    if (image.isNull())
    {
        return {};
    }
    if (image.format() == QImage::Format_Grayscale8)
    {
        return image;
    }
    return image.convertToFormat(QImage::Format_Grayscale8);
}

bool snapCoveApplyStaticRegionMask(QImage& mask, const QImage& previousGray, const QImage& current,
                                   QImage* currentGray, QVector<qreal>& rowActivity,
                                   QVector<qreal>& columnActivity)
{
    const QImage currGray = snapCoveGrayFrame(current);
    if (currentGray)
    {
        *currentGray = currGray;
    }
    if (mask.isNull() || mask.format() != QImage::Format_Grayscale8 || previousGray.isNull() ||
        previousGray.format() != QImage::Format_Grayscale8 || currGray.isNull() ||
        previousGray.size() != current.size() || previousGray.size() != mask.size())
    {
        return false;
    }
    const int width = current.width();
    const int height = current.height();
    if (width < 8 || height < 8)
    {
        return false;
    }

    const qreal alpha = 0.6;
    std::vector<int> rowChanged(size_t(height), 0);
    std::vector<int> colChanged(size_t(width), 0);
    int activeRows = 0;
    for (int y = 0; y < height; ++y)
    {
        const uchar* a = previousGray.constScanLine(y);
        const uchar* b = currGray.constScanLine(y);
        int changed = 0;
        for (int x = 0; x < width; ++x)
        {
            if (std::abs(int(a[x]) - int(b[x])) > 10)
            {
                ++changed;
                ++colChanged[size_t(x)];
            }
        }
        rowChanged[size_t(y)] = changed;
        if (qreal(changed) / qreal(width) >= 0.5)
        {
            ++activeRows;
        }
    }
    if (qreal(activeRows) > qreal(height) * 0.6)
    {
        return false;
    }

    if (rowActivity.isEmpty())
    {
        rowActivity.resize(height);
        rowActivity.fill(0.0);
    }
    if (columnActivity.isEmpty())
    {
        columnActivity.resize(width);
        columnActivity.fill(0.0);
    }
    for (int y = 0; y < height; ++y)
    {
        rowActivity[y] =
            alpha * (qreal(rowChanged[size_t(y)]) / width) + (1.0 - alpha) * rowActivity[y];
    }
    for (int x = 0; x < width; ++x)
    {
        columnActivity[x] =
            alpha * (qreal(colChanged[size_t(x)]) / height) + (1.0 - alpha) * columnActivity[x];
    }

    constexpr qreal kStaticThreshold = 0.02;
    constexpr qreal kMinRemainRatio = 0.30;
    std::vector<uchar> columnActive(size_t(width), 0);
    for (int x = 0; x < width; ++x)
    {
        columnActive[size_t(x)] = columnActivity[x] >= kStaticThreshold ? 1 : 0;
    }
    size_t remain = 0;
    for (int y = 0; y < height; ++y)
    {
        if (rowActivity[y] < kStaticThreshold)
        {
            continue;
        }
        const uchar* line = mask.constScanLine(y);
        for (int x = 0; x < width; ++x)
        {
            if (columnActive[size_t(x)] != 0 && line[x] != 0)
            {
                ++remain;
            }
        }
    }
    if (qreal(remain) < qreal(width) * qreal(height) * kMinRemainRatio)
    {
        return false;
    }
    for (int y = 0; y < height; ++y)
    {
        if (rowActivity[y] < kStaticThreshold)
        {
            uchar* line = mask.scanLine(y);
            std::memset(line, 0, size_t(width));
        }
    }
    for (int x = 0; x < width; ++x)
    {
        if (columnActive[size_t(x)] == 0)
        {
            for (int y = 0; y < height; ++y)
            {
                if (rowActivity[y] < kStaticThreshold)
                {
                    continue;
                }
                mask.scanLine(y)[x] = 0;
            }
        }
    }
    return true;
}

int snapCoveStaticTopBand(const QImage& a, const QImage& b, int maxRows)
{
    if (a.isNull() || b.isNull() || a.size() != b.size() || a.format() != b.format() ||
        a.depth() != 32)
    {
        return 0;
    }
    const int limit = std::min({a.height(), b.height(), maxRows});
    const size_t bytes = size_t(a.width()) * 4;
    int rows = 0;
    for (; rows < limit; ++rows)
    {
        if (std::memcmp(a.constScanLine(rows), b.constScanLine(rows), bytes) != 0)
        {
            break;
        }
    }

    if (rows >= limit)
    {
        return 0;
    }
    return rows;
}

bool snapCoveRowsDifferBelow(const QImage& a, const QImage& b, int fromRow)
{
    if (a.isNull() || b.isNull() || a.size() != b.size() || a.format() != b.format() ||
        a.depth() != 32)
    {
        return false;
    }
    const size_t bytes = size_t(a.width()) * 4;
    const int end = std::min(a.height(), fromRow + 64);
    for (int row = std::max(0, fromRow); row < end; ++row)
    {
        if (std::memcmp(a.constScanLine(row), b.constScanLine(row), bytes) != 0)
        {
            return true;
        }
    }
    return false;
}

void snapCoveApplyTrimmedSelection(SnapCoveLongShotRequest* request, QPoint* scrollPoint,
                                   const QRect& before, const QRect& trimmed,
                                   const QString& detail)
{
    if (!request || trimmed.isEmpty() || trimmed == before)
    {
        return;
    }
    const qreal dpr = request->screenDpr > 0.0 ? request->screenDpr : 1.0;
    const auto toDip = [dpr](int pixels) { return qRound(qreal(pixels) / dpr); };
    QRect dip = request->selectionDip;
    if (!dip.isEmpty())
    {
        dip.adjust(toDip(trimmed.left() - before.left()), toDip(trimmed.top() - before.top()),
                   -toDip(before.right() - trimmed.right()),
                   -toDip(before.bottom() - trimmed.bottom()));
    }
    if (!dip.isEmpty() && dip.width() >= 8 && dip.height() >= 8)
    {
        request->selectionDip = dip;
    }
    request->selectionPhysical = trimmed;
    if (scrollPoint)
    {
        *scrollPoint = trimmed.center();
    }
    SNAPCOVE_LOG_INFO(logcategory::Capture,
                      QStringLiteral("长截图已裁掉窗口边框/标题栏: 选区 %1,%2 %3x%4 -> "
                                     "%5,%6 %7x%8 (%9)")
                          .arg(before.x())
                          .arg(before.y())
                          .arg(before.width())
                          .arg(before.height())
                          .arg(trimmed.x())
                          .arg(trimmed.y())
                          .arg(trimmed.width())
                          .arg(trimmed.height())
                          .arg(detail));
}

QRect snapCoveTrimSelectionToWindowContent(SnapCovePlatformServiceInterface* platform,
                                           quintptr hitWindow, const QRect& selection,
                                           int tolerancePx, QString* detail)
{
    if (!platform || hitWindow == 0 || selection.isEmpty() || tolerancePx <= 0)
    {
        return {};
    }
    QRect content;
    quintptr current = hitWindow;
    for (int level = 0; level < 8 && current != 0; ++level)
    {
        const QRect candidate = platform->windowContentRectPhysical(current);
        if (!candidate.isEmpty() && candidate.contains(selection.center()) &&
            candidate.width() * 5 >= selection.width() * 4 &&
            candidate.height() * 5 >= selection.height() * 4)
        {
            content = candidate;
            break;
        }
#if defined(Q_OS_LINUX)
        const quintptr parent = snapcove::x11::parentWindow(current);
        if (parent == 0 || parent == current)
        {
            break;
        }
        current = parent;
#elif defined(Q_OS_WIN)
        const HWND parent = GetAncestor(reinterpret_cast<HWND>(current), GA_PARENT);
        const quintptr parentHandle = quintptr(parent);
        if (parentHandle == 0 || parentHandle == current)
        {
            break;
        }
        current = parentHandle;
#elif defined(Q_OS_MACOS)
        break;
#else
        break;
#endif
    }
    if (content.isEmpty() || !content.intersects(selection))
    {
        return {};
    }
    const QRect trimmed = snapCoveTrimSelectionToContent(selection, content, tolerancePx);
    if (trimmed.isEmpty())
    {
        return {};
    }
    if (detail)
    {
        *detail = QStringLiteral("内容区=%1,%2 %3x%4")
                      .arg(content.x())
                      .arg(content.y())
                      .arg(content.width())
                      .arg(content.height());
    }
    return trimmed;
}

void snapCoveSyncSelectionControls(const QRect& selectionDip, SnapCoveLongShotFrame* frame,
                                   SnapCoveLongShotBar* bar, SnapCoveLongShotPreview* preview)
{
    if (selectionDip.isEmpty())
    {
        return;
    }
    if (frame)
    {
        frame->snapCoveSetSelectionDip(selectionDip);
    }
    if (bar)
    {
        bar->snapCoveAttachTo(selectionDip, QRect());
    }
    if (preview)
    {
        preview->snapCoveAttachTo(selectionDip, QRect());
    }
}

#if defined(Q_OS_LINUX)

QRect snapCoveTrimWholeWindowSelection(SnapCovePlatformServiceInterface* platform, quintptr target,
                                       const QRect& selection, bool* wholeWindow, QString* detail)
{
    if (wholeWindow)
    {
        *wholeWindow = false;
    }
    if (!platform || target == 0 || selection.isEmpty())
    {
        return {};
    }
    const QRect frame = snapcove::x11::frameRect(target);
    const QRect content = snapcove::x11::contentRect(target);
    const QRect client = snapcove::x11::clientRect(target);
    if (content.isEmpty())
    {
        return {};
    }
    QRect outer = content;
    if (!frame.isEmpty())
    {
        outer = outer.united(frame);
    }
    if (!client.isEmpty())
    {
        outer = outer.united(client);
    }
    constexpr int kFrameSlopPx = 8;
    if (!outer.adjusted(-kFrameSlopPx, -kFrameSlopPx, kFrameSlopPx, kFrameSlopPx)
             .contains(selection))
    {
        return {};
    }

    if (selection.width() * 10 < outer.width() * 9 || selection.height() * 10 < outer.height() * 9)
    {
        return {};
    }
    if (wholeWindow)
    {
        *wholeWindow = true;
    }

    QRect trimmed = selection.intersected(content);
    if (trimmed.width() < 8 || trimmed.height() < 8)
    {
        return {};
    }

    if (trimmed == selection)
    {
        return {};
    }
    if (detail && detail->isEmpty())
    {
        *detail = QStringLiteral("窗口外框=%1,%2 %3x%4 内容区=%5,%6 %7x%8")
                      .arg(outer.x())
                      .arg(outer.y())
                      .arg(outer.width())
                      .arg(outer.height())
                      .arg(content.x())
                      .arg(content.y())
                      .arg(content.width())
                      .arg(content.height());
    }
    return trimmed;
}

#endif

}

bool snapCoveFramesDiffer(const QImage& a, const QImage& b)
{
    if (a.isNull() || b.isNull() || a.size() != b.size())
    {
        return true;
    }
    const int width = std::min(snapCoveStableSampleWidth, a.width());
    if (width <= 0)
    {
        return true;
    }
    const QImage left =
        a.scaledToWidth(width, Qt::FastTransformation).convertToFormat(QImage::Format_Grayscale8);
    const QImage right =
        b.scaledToWidth(width, Qt::FastTransformation).convertToFormat(QImage::Format_Grayscale8);
    if (left.size() != right.size())
    {
        return true;
    }
    const int rows = left.height();
    const int bytes = left.bytesPerLine();
    qint64 diff = 0;
    for (int y = 0; y < rows; ++y)
    {
        const uchar* l = left.constScanLine(y);
        const uchar* r = right.constScanLine(y);
        for (int x = 0; x < width; ++x)
        {
            diff += std::abs(int(l[x]) - int(r[x]));
        }
    }
    const qint64 compared = qint64(rows) * qint64(width);
    Q_UNUSED(bytes)
    if (compared <= 0)
    {
        return true;
    }
    return double(diff) / double(compared) / 255.0 > snapCoveStableDiffRatio;
}

SnapCoveLongShotCaptureWorker::SnapCoveLongShotCaptureWorker(
    std::shared_ptr<SnapCoveCaptureServiceInterface> capture,
    std::shared_ptr<SnapCoveLongShotWorkerState> state, QObject* parent)
    : QObject(parent), snapCoveCapture_(std::move(capture)), snapCoveState_(std::move(state))
{
    snapCovePreviewClock_.start();
}

bool SnapCoveLongShotCaptureWorker::snapCoveOwnerAlive() const
{
    return snapCoveState_ && snapCoveState_->alive.load(std::memory_order_acquire);
}

bool SnapCoveLongShotCaptureWorker::snapCoveMayCapture(quint64 generation) const
{
    if (!snapCoveOwnerAlive())
    {
        return false;
    }
    return snapCoveState_->running.load(std::memory_order_acquire) &&
           generation > snapCoveState_->stopGeneration.load(std::memory_order_acquire);
}

bool SnapCoveLongShotCaptureWorker::snapCoveSleepUnlessStopped(quint64 generation,
                                                               int delayMs) const
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < delayMs)
    {
        if (!snapCoveMayCapture(generation))
        {
            return false;
        }
        const int remaining = delayMs - int(timer.elapsed());
        QThread::msleep(unsigned(std::clamp(remaining, 1, 5)));
    }
    return snapCoveMayCapture(generation);
}

void SnapCoveLongShotCaptureWorker::snapCoveStart(
    quint64 generation, const SnapCoveLongShotRequest& request,
    const QVector<QRect>& sessionExclusions, std::shared_ptr<std::atomic<int>> directionHint,
    std::shared_ptr<SnapCoveLongShotStitcher> stitcher)
{
    if (!snapCoveState_ || !snapCoveOwnerAlive())
    {
        return;
    }
    if (generation <= snapCoveState_->stopGeneration.load(std::memory_order_acquire))
    {
        return;
    }
    bool expected = false;
    if (!snapCoveState_->running.compare_exchange_strong(expected, true, std::memory_order_acq_rel))
    {
        emit snapCoveStartRejected(generation, QStringLiteral("抓帧线程已在运行"));
        return;
    }
    if (!stitcher || stitcher->frameCount() <= 0)
    {
        snapCoveState_->running.store(false, std::memory_order_release);
        emit snapCoveStartRejected(generation, QStringLiteral("拼接器未初始化首帧"));
        return;
    }
    snapCoveRequest_ = request;
    snapCoveSessionExclusions_ = sessionExclusions;
    snapCoveDirectionHint_ = std::move(directionHint);
    snapCoveStitcher_ = std::move(stitcher);
    snapCoveLastFrame_ = QImage();
    snapCoveLastGrayFrame_ = QImage();
    snapCoveRowActivity_.clear();
    snapCoveColumnActivity_.clear();
    snapCoveStaticMaskStreak_ = 0;
    snapCoveFailureStreak_ = 0;
    snapCoveCaptureFailureStreak_ = 0;
    snapCoveSearchNarrowed_ = false;
    snapCoveLastShiftStable_ = false;
    snapCovePreviewClock_.restart();
    snapCoveState_->paused.store(false, std::memory_order_relaxed);
    emit snapCoveReady(generation);

    while (snapCoveMayCapture(generation))
    {
        if (snapCoveState_->paused.load(std::memory_order_acquire))
        {
            if (!snapCoveSleepUnlessStopped(generation, 30))
            {
                break;
            }
            continue;
        }
        if (!snapCoveMayCapture(generation))
        {
            break;
        }
        QString grabError;
        QImage grabbed;
        if (snapCoveCapture_)
        {
            SnapCoveCaptureOptions options;
            options.includeCursor = false;
            options.requireFreshFrame = false;
            options.keepLatest = false;
            options.timeoutMs = 120;
            QVector<SnapCoveCaptureFrame> frames;
#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
            {
                SnapCoveLongShotWorkerWindowHider hider(snapCoveRequest_.captureBarHandle);
                frames = snapCoveCaptureForSelection(snapCoveCapture_.get(),
                                                     snapCoveRequest_.selectionPhysical, options,
                                                     &grabError);
            }
#else
            frames = snapCoveCaptureForSelection(snapCoveCapture_.get(),
                                                 snapCoveRequest_.selectionPhysical, options,
                                                 &grabError);
#endif
            if (!frames.isEmpty() && snapCoveMayCapture(generation))
            {
                QString composeError;
                grabbed = SnapCoveCoordinateMapper::composeSelection(
                    frames, snapCoveRequest_.selectionPhysical, nullptr, &composeError);
                if (grabbed.isNull() && !composeError.isEmpty())
                {
                    grabError = composeError;
                }
            }
        }
        else
        {
            grabError = QStringLiteral("采集服务不可用");
        }

        if (!snapCoveMayCapture(generation))
        {
            break;
        }
        if (grabbed.isNull())
        {
            ++snapCoveCaptureFailureStreak_;
            if (snapCoveOwnerAlive() &&
                (snapCoveCaptureFailureStreak_ == 1 || snapCoveCaptureFailureStreak_ % 20 == 0))
            {
                emit snapCoveCaptureError(grabError.isEmpty() ? QStringLiteral("屏幕采集失败")
                                                              : grabError);
            }
            if (!snapCoveSleepUnlessStopped(generation, 200))
            {
                break;
            }
            continue;
        }
        snapCoveCaptureFailureStreak_ = 0;
        if (!snapCoveLastFrame_.isNull() && !snapCoveFramesDiffer(snapCoveLastFrame_, grabbed))
        {
            if (!snapCoveSleepUnlessStopped(generation, 30))
            {
                break;
            }
            continue;
        }
        snapCoveProcessFrame(grabbed);
        if (!snapCoveSleepUnlessStopped(generation, 10))
        {
            break;
        }
    }
    snapCoveState_->running.store(false, std::memory_order_release);
    snapCoveStitcher_.reset();
    if (snapCoveOwnerAlive())
    {
        emit snapCoveLoopExited(false, generation);
    }
}

void SnapCoveLongShotCaptureWorker::snapCoveStop(quint64 generation)
{
    if (!snapCoveState_)
    {
        return;
    }
    snapCoveState_->stopGeneration.store(generation, std::memory_order_release);
    snapCoveState_->running.store(false, std::memory_order_release);
}

void SnapCoveLongShotCaptureWorker::snapCoveSetPaused(bool paused)
{
    if (snapCoveState_)
    {
        snapCoveState_->paused.store(paused, std::memory_order_release);
    }
}

void SnapCoveLongShotCaptureWorker::snapCoveProcessFrame(const QImage& grabbed)
{
    if (!snapCoveOwnerAlive())
    {
        return;
    }
    int searchDownMax = 2147483647;
    int searchUpMax = 2147483647;
    int directionHint = 0;
    if (snapCoveDirectionHint_)
    {
        directionHint = snapCoveDirectionHint_->load(std::memory_order_relaxed);
    }
    if (directionHint != 0 && snapCoveSearchNarrowed_)
    {
        if (directionHint > 0)
        {
            searchDownMax = 256;
            searchUpMax = 64;
        }
        else
        {
            searchUpMax = 256;
            searchDownMax = 64;
        }
    }

    QImage mask =
        snapCoveBuildExclusionMask(grabbed.size(), snapCoveRequest_.exclusionRects,
                                   snapCoveSessionExclusions_, snapCoveRequest_.selectionPhysical);
    if (mask.isNull())
    {
        mask = QImage(grabbed.size(), QImage::Format_Grayscale8);
        mask.fill(255);
    }
    QImage currentGray;
    if (snapCoveApplyStaticRegionMask(mask, snapCoveLastGrayFrame_, grabbed, &currentGray,
                                      snapCoveRowActivity_, snapCoveColumnActivity_))
    {
        ++snapCoveStaticMaskStreak_;
    }
    else
    {
        snapCoveStaticMaskStreak_ = 0;
    }
    snapCoveLastGrayFrame_ = currentGray;
    if (snapCoveStaticMaskStreak_ > 2 && !snapCoveLastShiftStable_)
    {
        mask = snapCoveBuildExclusionMask(grabbed.size(), snapCoveRequest_.exclusionRects,
                                          snapCoveSessionExclusions_,
                                          snapCoveRequest_.selectionPhysical);
        if (mask.isNull())
        {
            mask = QImage(grabbed.size(), QImage::Format_Grayscale8);
            mask.fill(255);
        }
    }
    snapCoveLastFrame_ = grabbed;

    if (!snapCoveStitcher_)
    {
        return;
    }
    const SnapCoveLongShotAppendResult result =
        snapCoveStitcher_->appendFrame(grabbed, directionHint, searchDownMax, searchUpMax, mask);
    if (result.status == SnapCoveLongShotAppendResult::Status::Appended)
    {
        snapCoveFailureStreak_ = 0;
        snapCoveSearchNarrowed_ = false;
        snapCoveLastShiftStable_ = result.displacement != 0;
    }
    else if (result.status == SnapCoveLongShotAppendResult::Status::MatchFailed)
    {
        ++snapCoveFailureStreak_;
        if (snapCoveFailureStreak_ >= 2 && !snapCoveSearchNarrowed_)
        {
            snapCoveSearchNarrowed_ = true;
        }
    }
    else if (result.status == SnapCoveLongShotAppendResult::Status::LimitReached)
    {
        if (snapCoveOwnerAlive())
        {
            emit snapCoveLimitReached(snapCoveStitcher_->width(), snapCoveStitcher_->height());
        }
        snapCoveState_->running.store(false, std::memory_order_release);
    }
    else if (result.status != SnapCoveLongShotAppendResult::Status::NoChange)
    {
        snapCoveFailureStreak_ = 0;
    }

    if (!snapCoveOwnerAlive())
    {
        return;
    }
    emit snapCoveFrameProcessed(int(result.status), result.displacement, result.score,
                                snapCoveStitcher_->width(), snapCoveStitcher_->height(),
                                snapCoveStitcher_->frameCount(), result.detail);
    if (snapCoveOwnerAlive() && snapCovePreviewClock_.elapsed() >= snapCovePreviewRefreshMs)
    {
        snapCovePreviewClock_.restart();
        emit snapCovePreviewReady(snapCoveStitcher_->previewImage(
            QSize(180, std::max(1, std::min(420, snapCoveStitcher_->height())))));
    }
}

void SnapCoveLongShotService::snapCoveRequestManualRestart()
{
    if (snapCoveManualRestartPending_.exchange(false, std::memory_order_acq_rel))
    {
        if (snapCoveActive_ && !snapCoveFinishing_)
        {
            snapCoveRestartManualWorker();
            snapCoveUpdateProgress();
        }
    }
}

SnapCoveLongShotService::SnapCoveLongShotService(
    SnapCovePlatformServiceInterface* platform,
    std::shared_ptr<SnapCoveCaptureServiceInterface> capture,
    SnapCoveTranslationInterface* translation, QObject* parent)
    : QObject(parent), snapCovePlatform_(platform), snapCoveCaptureOwner_(std::move(capture)),
      snapCoveCapture_(snapCoveCaptureOwner_.get()), snapCoveTranslation_(translation),
      snapCoveStitcher_(std::make_shared<SnapCoveLongShotStitcher>())
{
    snapCoveTickTimer_.setSingleShot(true);
    snapCoveTickTimer_.setInterval(snapCoveTickIntervalMs);
    connect(&snapCoveTickTimer_, &QTimer::timeout, this, [this] { snapCoveTick(); });

    snapCoveWheelTimer_.setSingleShot(true);
    snapCoveWheelTimer_.setInterval(snapCoveWheelSettleMs);
    connect(&snapCoveWheelTimer_, &QTimer::timeout, this, [this] { snapCoveFlushPendingWheel(); });

    snapCoveStableTimer_.setSingleShot(true);
    snapCoveStableTimer_.setInterval(snapCoveStablePollMs);
    connect(&snapCoveStableTimer_, &QTimer::timeout, this, [this] { snapCoveStablePoll(); });

    snapCoveSettleWatchTimer_.setSingleShot(true);
    snapCoveSettleWatchTimer_.setInterval(snapCoveManualCaptureDelayMs);
    connect(&snapCoveSettleWatchTimer_, &QTimer::timeout, this,
            [this] { snapCoveSettleWatchPoll(); });
    snapCoveUiGuardTimer_.setInterval(400);
    connect(&snapCoveUiGuardTimer_, &QTimer::timeout, this,
            [this]
            {
                snapCoveEnsureControlsVisible(false);
                if (snapCoveActive_ && snapCoveRunning_ && !snapCoveRequest_.autoScroll)
                {
                    const bool workerActive =
                        snapCoveManualWorkerActive_.load(std::memory_order_relaxed);
                    const bool readyTimedOut = workerActive && !snapCoveManualWorkerReady_ &&
                                               snapCoveManualWorkerReadyClock_.isValid() &&
                                               snapCoveManualWorkerReadyClock_.elapsed() > 1500;
                    if (!workerActive || readyTimedOut)
                    {
                        SNAPCOVE_LOG_WARN(logcategory::Capture,
                                          QStringLiteral("长截图手动抓帧线程%1，正在重启")
                                              .arg(workerActive ? QStringLiteral("启动超时")
                                                                : QStringLiteral("已退出")));
                        if (!snapCoveRestartManualWorker() && snapCoveRunning_ &&
                            !snapCoveManualWorkerActive_.load(std::memory_order_relaxed))
                        {
                            snapCoveRunning_ = false;
                            snapCoveStopLoop();
                            snapCoveSetHint(
                                snapCoveText(QStringLiteral("longshot.hint.captureFailed"),
                                             QStringLiteral("抓帧线程无法启动，已停止")));
                        }
                    }
                }
            });
    snapCoveLastCaptureClock_.start();
    snapCoveWorkerUiClock_.start();
}

SnapCoveLongShotService::~SnapCoveLongShotService()
{
    snapCoveManualWorkerActive_.store(false, std::memory_order_release);
    if (snapCoveWorkerState_)
    {
        snapCoveWorkerState_->alive.store(false, std::memory_order_release);
        snapCoveWorkerState_->running.store(false, std::memory_order_release);
        snapCoveWorkerState_->stopGeneration.store(
            snapCoveManualWorkerGeneration_.load(std::memory_order_acquire),
            std::memory_order_release);
    }
    snapCoveStopManualWorker();
    snapCoveTickTimer_.stop();
    snapCoveWheelTimer_.stop();
    snapCoveStableTimer_.stop();
    snapCoveSettleWatchTimer_.stop();
    snapCoveUiGuardTimer_.stop();
    snapCoveUninstallWheelHook();
    snapCoveCloseWindows();
}

bool SnapCoveLongShotService::isActive() const
{
    return snapCoveActive_;
}

QString SnapCoveLongShotService::snapCoveText(const QString& key, const QString& fallback) const
{
    return snapCoveTranslate(snapCoveTranslation_, key, fallback);
}

bool SnapCoveLongShotService::begin(const SnapCoveLongShotRequest& request,
                                    SnapCoveLongShotCallback onFinished, QString* error)
{
    if (snapCoveActive_)
    {
        if (error)
        {
            *error = QStringLiteral("长截图已在进行中");
        }
        return false;
    }
    if (!snapCovePlatform_ || !snapCoveCapture_)
    {
        if (error)
        {
            *error = QStringLiteral("采集或平台服务不可用");
        }
        return false;
    }
    if (request.selectionPhysical.width() < 8 || request.selectionPhysical.height() < 8)
    {
        if (error)
        {
            *error = QStringLiteral("长截图选区太小（至少 8×8）");
        }
        return false;
    }
    if (!onFinished)
    {
        if (error)
        {
            *error = QStringLiteral("缺少长截图完成回调");
        }
        return false;
    }
#if defined(Q_OS_LINUX)
    if (snapCoveIsWaylandSession())
    {
        if (error)
        {
            *error = QStringLiteral("Wayland 会话暂不支持长截图（需要窗口枚举与滚轮注入）");
        }
        return false;
    }
#endif

    snapCoveScrollPoint_ = request.selectionPhysical.center();
    snapCoveScrollTarget_ = 0;

    snapCoveRequest_ = request;
    snapCoveCallback_ = std::move(onFinished);
    snapCoveScrollStrategy_ = 0;
    snapCoveHideDuringCapture_ = true;
    snapCoveBackendConfirmed_ = false;
    snapCoveConsecutiveFailures_ = 0;
    snapCoveSameViewRetries_ = 0;
    snapCoveRetryCurrentView_ = false;
    snapCoveConsecutiveIdle_ = 0;
    snapCoveDuplicateStreak_ = 0;
    snapCoveConsecutiveAppends_ = 0;
    snapCoveAdaptiveStepDip_ = request.scrollStepDip;
    snapCovePixelsPerNotch_ = 0;
    snapCoveNotchesSinceAppend_ = 0;
    snapCoveManualFailureStreak_ = 0;
    snapCoveManualSearchNarrowed_ = false;
    snapCoveManualWorkerReady_ = false;
    snapCoveManualWorkerDetached_ = false;
    snapCoveManualWorkerRestartCount_ = 0;
    snapCoveWorkerWidth_ = 0;
    snapCoveWorkerHeight_ = 0;
    snapCoveWorkerFrameCount_ = 0;
    snapCoveLastShiftStable_ = false;
    snapCoveStaticMaskStreak_ = 0;
    snapCoveTrimWindowChrome_ = false;
    snapCoveWindowChromeTrimmed_ = false;
    snapCoveChromeBandRows_ = 0;
    snapCoveLastRawFrame_ = QImage();
    snapCoveSettleBoostMs_ = 0;
    snapCoveAutoDirection_ = request.autoDirection < 0 ? -1 : 1;
    snapCoveWheelPending_ = false;
    snapCoveManualDirectionHint_ = 0;
    snapCoveStablePollMs_ = snapCoveStablePollMs;
    snapCoveWorkerUiClock_.restart();
    snapCoveLastFrame_ = QImage();
    snapCoveLastGrayFrame_ = QImage();
    snapCoveRowActivity_.clear();
    snapCoveColumnActivity_.clear();
    snapCoveFinishing_ = false;
    snapCoveRunning_ = false;
    snapCoveStableSample_ = QImage();
    snapCoveStableClock_.invalidate();
    snapCoveStitcher_ = std::make_shared<SnapCoveLongShotStitcher>();
    snapCoveStitcher_->reset(request.maxHeight);
    snapCoveStitcher_->setHorizontal(request.horizontal);
    snapCoveStitcher_->setAutoCrop(request.autoCrop);

    snapCoveActive_ = true;
    snapCoveShowWindows();

    // 先让事件循环完成关闭遮罩/内联编辑器和显示长截图控件的窗口系统提交，
    // 并等待合成器刷新一帧，避免首帧抓到刚关闭的选区蓝框残影。
    QTimer::singleShot(
        snapCoveFirstFrameWarmupMs, this,
        [this]
        {
            if (!snapCoveActive_ || snapCoveFinishing_)
            {
                return;
            }
            snapCoveResolveScrollTarget();
            QString grabError;
            const QImage first = snapCoveGrabSelection(&grabError);
            if (first.isNull())
            {
                snapCoveFinishWithError(grabError.isEmpty() ? QStringLiteral("无法采集长截图首帧")
                                                            : grabError);
                return;
            }
            QString stitchError;
            if (!snapCoveStitcher_->setFirstFrame(first, &stitchError))
            {
                snapCoveFinishWithError(stitchError);
                return;
            }

            SNAPCOVE_LOG_INFO(logcategory::Capture,
                              QStringLiteral("长截图已开始: 选区 %1x%2 首帧 %3x%4 目标窗口=%5")
                                  .arg(snapCoveRequest_.selectionPhysical.width())
                                  .arg(snapCoveRequest_.selectionPhysical.height())
                                  .arg(first.width())
                                  .arg(first.height())
                                  .arg(snapCoveScrollTarget_));

            snapCoveStartLoop();
        });
    return true;
}

void SnapCoveLongShotService::snapCoveResolveScrollTarget()
{
    if (!snapCovePlatform_)
    {
        return;
    }
    const QRect originalSelection = snapCoveRequest_.selectionPhysical;
    snapCoveScrollPoint_ = snapCoveRequest_.selectionPhysical.center();
    quintptr target = snapCovePlatform_->windowHandleAtPhysical(snapCoveScrollPoint_);
    const quintptr hitWindow = target;
#if defined(Q_OS_LINUX)
    const quintptr topLevel = snapcove::x11::topLevelAncestor(target);
    if (topLevel != 0)
    {
        target = topLevel;
    }
    if (target != 0)
    {

        quintptr geometryTarget = target;
        {
            const QPoint probePoint = snapCoveRequest_.selectionPhysical.center();
            const quintptr child = snapcove::x11::childAt(target, probePoint, 1);
            const QRect childRect = child != 0 ? snapcove::x11::clientRect(child) : QRect();
            const QRect selection = snapCoveRequest_.selectionPhysical;
            if (!childRect.isEmpty() && childRect.contains(probePoint) &&
                childRect.width() * 100 >= selection.width() * 85 &&
                childRect.height() * 100 >= selection.height() * 85)
            {
                geometryTarget = child;
            }
        }
        QString trimDetail;
        bool wholeWindow = false;
        const QRect before = snapCoveRequest_.selectionPhysical;
        const QRect trimmed = snapCoveTrimWholeWindowSelection(snapCovePlatform_, geometryTarget,
                                                               before, &wholeWindow, &trimDetail);
        if (wholeWindow)
        {

            snapCoveTrimWindowChrome_ = true;
        }
        if (!trimmed.isEmpty() && trimmed != before)
        {
            snapCoveApplyTrimmedSelection(&snapCoveRequest_, &snapCoveScrollPoint_, before, trimmed,
                                          trimDetail);
        }
        const QRect frame = snapcove::x11::frameRect(target);
        if (!frame.isEmpty() && !frame.contains(snapCoveRequest_.selectionPhysical.center()))
        {
            const QRect selection = snapCoveRequest_.selectionPhysical;
            const QPoint candidates[] = {
                QPoint(selection.left() + selection.width() / 4,
                       selection.top() + selection.height() / 4),
                QPoint(selection.right() - selection.width() / 4,
                       selection.top() + selection.height() / 4),
                QPoint(selection.left() + selection.width() / 4,
                       selection.bottom() - selection.height() / 4),
                QPoint(selection.right() - selection.width() / 4,
                       selection.bottom() - selection.height() / 4),
            };
            for (const QPoint& candidate : candidates)
            {
                const quintptr hit = snapCovePlatform_->windowHandleAtPhysical(candidate);
                const quintptr candidateTop = snapcove::x11::topLevelAncestor(hit);
                if (candidateTop == target)
                {
                    snapCoveScrollPoint_ = candidate;
                    break;
                }
            }
        }
    }
#endif
#if defined(Q_OS_WIN)
    {
        QRect targetRect;
        if (!snapCoveWindowUsableForLongShot(target, snapCoveRequest_.selectionPhysical,
                                             &targetRect))
        {
            const QRect selection = snapCoveRequest_.selectionPhysical;
            const QPoint candidates[] = {
                QPoint(selection.left() + selection.width() / 4,
                       selection.top() + selection.height() / 4),
                QPoint(selection.right() - selection.width() / 4,
                       selection.top() + selection.height() / 4),
                QPoint(selection.left() + selection.width() / 4,
                       selection.bottom() - selection.height() / 4),
                QPoint(selection.right() - selection.width() / 4,
                       selection.bottom() - selection.height() / 4),
            };
            quintptr fallback = 0;
            QRect fallbackRect;
            for (const QPoint& candidate : candidates)
            {
                const quintptr hit = snapCovePlatform_->windowHandleAtPhysical(candidate);
                QRect hitRect;
                if (snapCoveWindowUsableForLongShot(hit, selection, &hitRect))
                {
                    fallback = hit;
                    fallbackRect = hitRect;
                    snapCoveScrollPoint_ = candidate;
                    break;
                }
            }
            if (!fallback)
            {
                SNAPCOVE_LOG_WARN(logcategory::Capture,
                                  QStringLiteral("长截图目标窗口无效: 选区 %1,%2 %3x%4 命中=%5")
                                      .arg(selection.x())
                                      .arg(selection.y())
                                      .arg(selection.width())
                                      .arg(selection.height())
                                      .arg(target));
                snapCoveFinishWithError(
                    QStringLiteral("未找到可滚动的目标窗口（选区可能落在桌面/任务栏）"));
                return;
            }
            target = fallback;
            targetRect = fallbackRect;
        }
        wchar_t className[64]{};
        HWND targetWindow = reinterpret_cast<HWND>(target);
        if (targetWindow)
        {
            GetClassNameW(GetAncestor(targetWindow, GA_ROOT), className, 64);
        }
        SNAPCOVE_LOG_INFO(logcategory::Capture,
                          QStringLiteral("长截图目标校验通过: 窗口=%1 类名=%2 矩形=%3,%4 %5x%6 "
                                         "选区=%7,%8 %9x%10 注入点=(%11,%12)")
                              .arg(target)
                              .arg(QString::fromWCharArray(className))
                              .arg(targetRect.x())
                              .arg(targetRect.y())
                              .arg(targetRect.width())
                              .arg(targetRect.height())
                              .arg(snapCoveRequest_.selectionPhysical.x())
                              .arg(snapCoveRequest_.selectionPhysical.y())
                              .arg(snapCoveRequest_.selectionPhysical.width())
                              .arg(snapCoveRequest_.selectionPhysical.height())
                              .arg(snapCoveScrollPoint_.x())
                              .arg(snapCoveScrollPoint_.y()));
    }
#endif
    if (target != 0)
    {
        const QRect partialBefore = snapCoveRequest_.selectionPhysical;
        QString partialDetail;
        const QRect partialTrimmed = snapCoveTrimSelectionToWindowContent(
            snapCovePlatform_, hitWindow != 0 ? hitWindow : target, partialBefore,
            snapCoveSelectionTrimTolerancePx, &partialDetail);
        if (!partialTrimmed.isEmpty())
        {
            snapCoveApplyTrimmedSelection(&snapCoveRequest_, &snapCoveScrollPoint_, partialBefore,
                                          partialTrimmed, partialDetail);
        }
    }
    if (target != snapCoveScrollTarget_)
    {
        snapCoveScrollTarget_ = target;
        SNAPCOVE_LOG_INFO(logcategory::Capture,
                          QStringLiteral("长截图滚动目标已解析: 窗口=%1 注入点=(%2,%3)")
                              .arg(target)
                              .arg(snapCoveScrollPoint_.x())
                              .arg(snapCoveScrollPoint_.y()));
    }
    if (snapCoveRequest_.autoScroll && target != 0 && snapCoveIsTerminalTarget(target) &&
        snapCoveAutoDirection_ != -1)
    {
        snapCoveAutoDirection_ = -1;
        SNAPCOVE_LOG_INFO(
            logcategory::Capture,
            QStringLiteral("长截图目标为终端（内容输出在底部），自动改为向上截取历史"));
    }
    if (snapCoveScrollTarget_ != 0)
    {
        snapCovePlatform_->ensureWindowForeground(snapCoveScrollTarget_);
    }
    if (snapCoveRequest_.selectionPhysical != originalSelection)
    {
        snapCoveSyncSelectionControls(snapCoveRequest_.selectionDip, snapCoveFrame_, snapCoveBar_,
                                      snapCovePreview_);
    }
}

void SnapCoveLongShotService::snapCoveFinishWithError(const QString& error)
{
    if (!snapCoveActive_ || snapCoveFinishing_)
    {
        return;
    }
    snapCoveFinishing_ = true;
    snapCoveRunning_ = false;
    snapCoveStopManualWorker();
    snapCoveTeardownLoop();

    SnapCoveLongShotResult result;
    result.action = SnapCoveLongShotAction::Cancel;
    result.error = error;
    SNAPCOVE_LOG_WARN(logcategory::Capture, QStringLiteral("长截图中止: %1").arg(error));

    snapCoveCloseWindows();
    snapCoveActive_ = false;
    snapCoveFinishing_ = false;
    snapCoveScrollTarget_ = 0;

    SnapCoveLongShotCallback callback = std::move(snapCoveCallback_);
    snapCoveCallback_ = nullptr;
    if (callback)
    {
        callback(result);
    }
}

void SnapCoveLongShotService::cancelActive()
{
    snapCoveFinish(SnapCoveLongShotAction::Cancel);
}

void SnapCoveLongShotService::finishWithAction(SnapCoveLongShotAction action)
{
    snapCoveFinish(action);
}

QImage SnapCoveLongShotService::snapCoveGrabSelection(QString* error)
{
    if (!snapCoveCapture_)
    {
        if (error)
        {
            *error = QStringLiteral("采集服务不可用");
        }
        return {};
    }

    SnapCoveCaptureOptions options;
    options.includeCursor = false;
    options.requireFreshFrame = true;
    options.timeoutMs = 400;

    bool barExcluded = false;
#if defined(Q_OS_WIN)
    barExcluded = snapCoveBar_ && snapCoveBar_->snapCoveCaptureExclusionActive();
    const bool hideBar = snapCoveHideDuringCapture_ || !barExcluded;
    const quintptr frameHandle = snapCoveFrame_ ? quintptr(snapCoveFrame_->winId()) : 0;

    const QRect& selectionRect = snapCoveRequest_.selectionPhysical;
    const auto overlapsSelection = [&selectionRect](HWND window)
    {
        RECT rect{};
        if (!window || !GetWindowRect(window, &rect))
        {
            return false;
        }
        return rect.left < selectionRect.right() && rect.right > selectionRect.left() &&
               rect.top < selectionRect.bottom() && rect.bottom > selectionRect.top();
    };

    QVector<quintptr> hiddenWindows;
    if (snapCovePlatform_)
    {
        const QVector<quintptr> ownWindows =
            snapCovePlatform_->ownTopLevelHandlesIntersecting(selectionRect);
        for (const quintptr handle : ownWindows)
        {
            if (frameHandle != 0 && handle == frameHandle)
            {
                continue;
            }
            if (snapCoveBar_ && handle == quintptr(snapCoveBar_->winId()) && !hideBar)
            {
                continue;
            }
            hiddenWindows.append(handle);
        }
    }
    if (hideBar && snapCoveBar_ && !snapCoveManualBarHidden_ && snapCoveBar_->isVisible())
    {
        const quintptr handle = quintptr(snapCoveBar_->winId());
        if (overlapsSelection(reinterpret_cast<HWND>(handle)) && !hiddenWindows.contains(handle))
        {
            hiddenWindows.append(handle);
        }
    }
    for (const quintptr handle : hiddenWindows)
    {
        ShowWindow(reinterpret_cast<HWND>(handle), SW_HIDE);
    }
#elif defined(Q_OS_LINUX)
    const bool hideBar = snapCoveHideDuringCapture_ || !barExcluded;
    const quintptr frameHandle = snapCoveFrame_ ? quintptr(snapCoveFrame_->winId()) : 0;

    QVector<quintptr> hiddenWindows;
    if (snapCovePlatform_)
    {
        const QVector<quintptr> ownWindows =
            snapCovePlatform_->ownTopLevelHandlesIntersecting(snapCoveRequest_.selectionPhysical);
        for (const quintptr handle : ownWindows)
        {
            if (frameHandle != 0 && handle == frameHandle)
            {
                continue;
            }
            if (snapCoveBar_ && handle == quintptr(snapCoveBar_->winId()) && !hideBar)
            {
                continue;
            }
            hiddenWindows.append(handle);
        }
    }
    if (hideBar && snapCoveBar_ && !snapCoveManualBarHidden_ && snapCoveBar_->isVisible())
    {
        const quintptr handle = quintptr(snapCoveBar_->winId());
        const QRect barRect = x11::clientRect(handle);
        if (!barRect.isEmpty() && barRect.intersects(snapCoveRequest_.selectionPhysical) &&
            !hiddenWindows.contains(handle))
        {
            hiddenWindows.append(handle);
        }
    }
    for (const quintptr handle : hiddenWindows)
    {
        x11::setWindowMapped(handle, false);
    }
    x11::flush();
    if (!hiddenWindows.isEmpty())
    {

        QThread::msleep(20);
    }
#elif defined(Q_OS_MACOS)

    const bool hideBar = snapCoveHideDuringCapture_ || !barExcluded;
    const quintptr frameHandle =
        snapCoveFrame_ ? mac::windowNumberForNativeView(quintptr(snapCoveFrame_->winId())) : 0;
    const quintptr barHandle =
        snapCoveBar_ ? mac::windowNumberForNativeView(quintptr(snapCoveBar_->winId())) : 0;

    QVector<quintptr> hiddenWindows;
    if (snapCovePlatform_)
    {
        const QVector<quintptr> ownWindows =
            snapCovePlatform_->ownTopLevelHandlesIntersecting(snapCoveRequest_.selectionPhysical);
        for (const quintptr handle : ownWindows)
        {
            if (frameHandle != 0 && handle == frameHandle)
            {
                continue;
            }
            if (barHandle != 0 && handle == barHandle && !hideBar)
            {
                continue;
            }
            hiddenWindows.append(handle);
        }
    }
    if (hideBar && barHandle != 0 && !snapCoveManualBarHidden_ && snapCoveBar_->isVisible())
    {
        const QRect barRect = mac::clientRect(barHandle);
        if (!barRect.isEmpty() && barRect.intersects(snapCoveRequest_.selectionPhysical) &&
            !hiddenWindows.contains(barHandle))
        {
            hiddenWindows.append(barHandle);
        }
    }
    for (const quintptr handle : hiddenWindows)
    {
        mac::setWindowMapped(handle, false);
    }
#endif

    QString captureError;
    QVector<SnapCoveCaptureFrame> frames = snapCoveCaptureForSelection(
        snapCoveCapture_, snapCoveRequest_.selectionPhysical, options, &captureError);

#if defined(Q_OS_WIN)
    for (const quintptr handle : hiddenWindows)
    {
        ShowWindow(reinterpret_cast<HWND>(handle), SW_SHOWNOACTIVATE);
    }
    if (!hiddenWindows.isEmpty() && snapCoveBar_ && !snapCoveManualBarHidden_)
    {
        if (!snapCoveBar_->isVisible())
        {
            snapCoveBar_->show();
        }
        snapCoveBar_->update();
    }
    snapCoveRaiseControls();
#elif defined(Q_OS_LINUX)
    for (const quintptr handle : hiddenWindows)
    {
        x11::setWindowMapped(handle, true);
    }
    x11::flush();
    if (!hiddenWindows.isEmpty() && snapCoveBar_ && !snapCoveManualBarHidden_)
    {
        if (!snapCoveBar_->isVisible())
        {
            snapCoveBar_->show();
        }
        snapCoveBar_->update();
    }
    snapCoveRaiseControls();
#elif defined(Q_OS_MACOS)
    for (const quintptr handle : hiddenWindows)
    {
        mac::setWindowMapped(handle, true);
    }
    if (!hiddenWindows.isEmpty() && snapCoveBar_ && !snapCoveManualBarHidden_)
    {
        if (!snapCoveBar_->isVisible())
        {
            snapCoveBar_->show();
        }
        snapCoveBar_->update();
    }
    snapCoveRaiseControls();
#endif

    if (snapCoveHideDuringCapture_ && !frames.isEmpty() && !snapCoveBackendConfirmed_)
    {
        snapCoveBackendConfirmed_ = true;
        bool backendIsWgc = false;
        for (const SnapCoveCaptureFrame& frame : frames)
        {
            if (frame.backendId.contains(QStringLiteral("WGC")))
            {
                backendIsWgc = true;
                break;
            }
        }
        if (backendIsWgc && barExcluded)
        {
            snapCoveHideDuringCapture_ = false;
            SNAPCOVE_LOG_INFO(logcategory::Capture,
                              QStringLiteral("长截图 WGC 捕获排除生效，工具条不再随采集隐藏"
                                             "（边框为空心环，始终不隐藏）"));
        }
        else
        {
            QString backendId;
            for (const SnapCoveCaptureFrame& frame : frames)
            {
                if (!frame.backendId.isEmpty())
                {
                    backendId = frame.backendId;
                    break;
                }
            }
            SNAPCOVE_LOG_INFO(
                logcategory::Capture,
                QStringLiteral("长截图使用 %1 后端（工具条捕获排除%2），"
                               "采集期间隐藏工具条")
                    .arg(backendId.isEmpty() ? QStringLiteral("未知") : backendId)
                    .arg(barExcluded ? QStringLiteral("可用") : QStringLiteral("不可用")));
        }
    }

    if (frames.isEmpty())
    {
        if (error)
        {
            *error = captureError.isEmpty() ? QStringLiteral("屏幕采集失败") : captureError;
        }
        return {};
    }

    QString composeError;
    QImage grabbed = SnapCoveCoordinateMapper::composeSelection(
        frames, snapCoveRequest_.selectionPhysical, nullptr, &composeError);
    if (grabbed.isNull())
    {
        if (error)
        {
            *error = composeError.isEmpty() ? QStringLiteral("选区不在任何已采集的屏幕内")
                                            : composeError;
        }
        return {};
    }
    return grabbed;
}

void SnapCoveLongShotService::snapCoveShowWindows()
{
    const QRect& selectionDip = snapCoveRequest_.selectionDip;
    const QRect fallback = QRect(snapCoveRequest_.selectionPhysical.topLeft(),
                                 snapCoveRequest_.selectionPhysical.size());

    if (snapCovePlatform_)
    {
        QString shortcutError;
        if (snapCovePlatform_->registerGlobalShortcut(snapCoveLongShotCancelActionId(),
                                                      QKeySequence(Qt::Key_Escape), &shortcutError))
        {
            snapCoveCancelShortcutBound_ = true;
        }
        else
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("长截图注册全局 Esc 失败: %1").arg(shortcutError));
        }
    }

    snapCoveFrame_ = new SnapCoveLongShotFrame(selectionDip.isEmpty() ? fallback : selectionDip);
    snapCoveFrame_->show();

    snapCoveBar_ = new SnapCoveLongShotBar(snapCoveTranslation_);

    {
        QSignalBlocker blocker(snapCoveBar_);
        snapCoveBar_->setAutoScroll(snapCoveRequest_.autoScroll);
        snapCoveBar_->setHorizontal(snapCoveRequest_.horizontal);
    }
    const QRect barAnchor = selectionDip.isEmpty() ? fallback : selectionDip;
    snapCoveBar_->snapCoveAttachTo(barAnchor, QRect());
    snapCoveBar_->setProgress(0, 0, 0);
    snapCoveBar_->show();
    snapCoveBar_->raise();

    snapCovePreview_ = new SnapCoveLongShotPreview(snapCoveTranslation_);
    snapCovePreview_->snapCoveAttachTo(barAnchor, QRect());
    snapCovePreview_->show();
    snapCovePreview_->raise();

    snapCovePreviewClock_.start();

    snapCoveRefreshSessionExclusions();
    snapCoveRaiseControls();

    connect(snapCoveBar_, &SnapCoveLongShotBar::startStopRequested, this,
            [this]
            {
                if (snapCoveRunning_)
                {
                    snapCoveStopLoop();
                }
                else
                {
                    snapCoveStartLoop();
                }
            });
    connect(snapCoveBar_, &SnapCoveLongShotBar::autoScrollToggled, this,
            [this](bool enabled)
            {
                const bool previousAuto = snapCoveRequest_.autoScroll;
                snapCoveRequest_.autoScroll = enabled;
                snapCoveConsecutiveFailures_ = 0;
                snapCoveConsecutiveIdle_ = 0;
                snapCoveConsecutiveAppends_ = 0;
                snapCoveAdaptiveStepDip_ = snapCoveRequest_.scrollStepDip;
                if (!snapCoveRunning_)
                {
                    return;
                }
                snapCoveStableTimer_.stop();
                snapCoveStableInFlight_ = false;
                snapCoveStableSample_ = QImage();
                snapCoveStablePollMs_ = snapCoveStablePollMs;
                if (enabled)
                {
                    if (!snapCoveStopManualWorker())
                    {
                        snapCoveRequest_.autoScroll = previousAuto;
                        snapCoveSetHint(
                            snapCoveText(QStringLiteral("longshot.hint.stopping"),
                                         QStringLiteral("正在停止手动采集线程，请稍后再切换")));
                        return;
                    }
                    snapCoveUninstallWheelHook();
                    snapCoveWheelTimer_.stop();
                    snapCoveWheelPending_ = false;
                    snapCoveSendScroll(snapCoveAutoDirection_);
                    snapCoveTickTimer_.start(snapCoveScrollSettleMs + snapCoveSettleBoostMs_ +
                                             snapCoveTickIntervalMs);
                }
                else
                {
                    snapCoveTickTimer_.stop();
                    snapCoveWheelPending_ = false;
                    snapCoveInstallWheelHook();
                    snapCoveSetHint(
                        snapCoveRequest_.horizontal
                            ? snapCoveText(
                                  QStringLiteral("longshot.hint.manualHorizontal"),
                                  QStringLiteral("请 Shift+滚轮或横向滚轮，每一格都会自动拼接"))
                            : snapCoveText(
                                  QStringLiteral("longshot.hint.manual"),
                                  QStringLiteral("请滚动鼠标滚轮或触控板，每一格都会自动拼接")));
                }
            });
    connect(
        snapCoveBar_, &SnapCoveLongShotBar::horizontalToggled, this,
        [this](bool horizontal)
        {
            if (!snapCoveActive_ || snapCoveFinishing_)
            {
                return;
            }
            if (snapCoveRunning_ || snapCoveStitcher_->frameCount() > 1)
            {
                if (snapCoveBar_)
                {
                    snapCoveBar_->setHorizontal(snapCoveRequest_.horizontal);
                }
                snapCoveSetHint(
                    snapCoveText(QStringLiteral("longshot.hint.orientationLocked"),
                                 QStringLiteral("已开始拼接，无法切换方向（请取消后重新选择）")));
                return;
            }
            snapCoveRequest_.horizontal = horizontal;
            QString grabError;
            const QImage first = snapCoveGrabSelection(&grabError);
            if (first.isNull())
            {
                snapCoveRequest_.horizontal = !horizontal;
                if (snapCoveBar_)
                {
                    snapCoveBar_->setHorizontal(!horizontal);
                }
                snapCoveSetHint(grabError.isEmpty()
                                    ? snapCoveText(QStringLiteral("longshot.hint.captureFailed"),
                                                   QStringLiteral("采集失败，已停止"))
                                    : grabError);
                return;
            }
            snapCoveStitcher_->reset(snapCoveRequest_.maxHeight);
            snapCoveStitcher_->setHorizontal(horizontal);
            snapCoveStitcher_->setAutoCrop(snapCoveRequest_.autoCrop);
            QString stitchError;
            if (!snapCoveStitcher_->setFirstFrame(first, &stitchError))
            {
                snapCoveSetHint(stitchError);
                return;
            }
            SNAPCOVE_LOG_INFO(logcategory::Capture,
                              QStringLiteral("长截图方向切换: %1，首帧 %2x%3")
                                  .arg(horizontal ? QStringLiteral("横向") : QStringLiteral("纵向"))
                                  .arg(first.width())
                                  .arg(first.height()));
            snapCoveUpdateProgress();
        });
    connect(snapCoveBar_, &SnapCoveLongShotBar::simulateScrollRequested, this,
            [this](int direction)
            {
                if (!snapCoveActive_ || snapCoveFinishing_)
                {
                    return;
                }
                if (snapCoveRequest_.autoScroll)
                {
                    snapCoveAutoDirection_ = direction;
                    if (!snapCoveRunning_)
                    {
                        snapCoveStartLoop();
                        return;
                    }
                    snapCoveConsecutiveFailures_ = 0;
                    snapCoveConsecutiveIdle_ = 0;
                    snapCoveConsecutiveAppends_ = 0;
                    snapCoveSendScroll(direction);
                    snapCoveTickTimer_.start(snapCoveScrollSettleMs + snapCoveSettleBoostMs_ +
                                             snapCoveTickIntervalMs);
                    return;
                }
                if (!snapCoveRunning_)
                {
                    snapCoveStartLoop();
                }
                const int hint = direction > 0 ? 1 : -1;
                snapCoveManualDirectionHint_ = hint;
                if (snapCoveManualWorkerActive_.load(std::memory_order_relaxed))
                {
                    snapCoveWheelDirectionHint_->store(hint, std::memory_order_relaxed);
                    snapCoveSendScroll(direction);
                    return;
                }
                snapCoveSendScroll(direction);
                snapCoveTickTimer_.stop();
                snapCoveStableTimer_.stop();
                snapCoveStableInFlight_ = false;
                snapCoveStableSample_ = QImage();
                snapCoveWheelPoint_ = snapCoveScrollPoint_;
                snapCoveWheelPending_ = true;
                snapCoveWheelTimer_.start(snapCoveWheelSettleMs);
            });
    connect(snapCoveBar_, &SnapCoveLongShotBar::copyRequested, this,
            [this] { snapCoveFinish(SnapCoveLongShotAction::Copy); });
    connect(snapCoveBar_, &SnapCoveLongShotBar::saveRequested, this,
            [this] { snapCoveFinish(SnapCoveLongShotAction::Save); });
    connect(snapCoveBar_, &SnapCoveLongShotBar::editRequested, this,
            [this] { snapCoveFinish(SnapCoveLongShotAction::Edit); });
    connect(snapCoveBar_, &SnapCoveLongShotBar::cancelRequested, this,
            [this] { snapCoveFinish(SnapCoveLongShotAction::Cancel); });
    connect(snapCoveFrame_, &SnapCoveLongShotFrame::cancelRequested, this,
            [this] { snapCoveFinish(SnapCoveLongShotAction::Cancel); });

    snapCoveEnsureControlsVisible(true);
    snapCoveUiGuardTimer_.start();
    QTimer::singleShot(120, this,
                       [this]
                       {
                           if (snapCoveActive_ && !snapCoveFinishing_)
                           {
                               snapCoveEnsureControlsVisible(false);
                               snapCoveRaiseControls();
                           }
                       });
    SNAPCOVE_LOG_INFO(logcategory::Capture,
                      QStringLiteral("长截图控制条已显示: 选区 DIP=%1,%2 %3x%4 工具条=%5,%6 "
                                     "%7x%8 可见=%9")
                          .arg(barAnchor.x())
                          .arg(barAnchor.y())
                          .arg(barAnchor.width())
                          .arg(barAnchor.height())
                          .arg(snapCoveBar_ ? snapCoveBar_->x() : -1)
                          .arg(snapCoveBar_ ? snapCoveBar_->y() : -1)
                          .arg(snapCoveBar_ ? snapCoveBar_->width() : 0)
                          .arg(snapCoveBar_ ? snapCoveBar_->height() : 0)
                          .arg(snapCoveBar_ && snapCoveBar_->isVisible()));
}

void SnapCoveLongShotService::snapCoveCloseWindows()
{
    snapCoveRestoreManualCaptureControls();
    snapCoveUiGuardTimer_.stop();
    snapCoveUiGuardLogged_ = false;
    if (snapCoveCancelShortcutBound_ && snapCovePlatform_)
    {
        snapCovePlatform_->unregisterGlobalShortcut(snapCoveLongShotCancelActionId());
        snapCoveCancelShortcutBound_ = false;
    }
    if (snapCoveBar_)
    {
        snapCoveBar_->hide();
        snapCoveBar_->deleteLater();
        snapCoveBar_ = nullptr;
    }
    if (snapCoveFrame_)
    {
        snapCoveFrame_->hide();
        snapCoveFrame_->deleteLater();
        snapCoveFrame_ = nullptr;
    }
    if (snapCovePreview_)
    {
        snapCovePreview_->hide();
        snapCovePreview_->deleteLater();
        snapCovePreview_ = nullptr;
    }

    snapCoveStableSample_ = QImage();
    snapCoveLastFrame_ = QImage();
    snapCoveLastGrayFrame_ = QImage();
    snapCoveLastRawFrame_ = QImage();
    snapCoveRowActivity_.clear();
    snapCoveColumnActivity_.clear();
    snapCoveTrimProcessMemory();
}

void SnapCoveLongShotService::snapCoveRaiseControls()
{
    const bool barShouldShow =
        snapCoveBar_ && (!snapCoveManualCaptureControlsPrepared_ ||
                         (snapCoveManualBarWasVisible_ && !snapCoveManualBarHidden_));
    const bool previewShouldShow = snapCovePreview_ && !snapCoveManualPreviewHidden_;
    if (barShouldShow)
    {
        snapCoveBar_->raise();
    }
    if (previewShouldShow)
    {
        snapCovePreview_->raise();
    }
#if defined(Q_OS_WIN)
    const HWND handles[] = {barShouldShow ? reinterpret_cast<HWND>(snapCoveBar_->winId()) : nullptr,
                            previewShouldShow ? reinterpret_cast<HWND>(snapCovePreview_->winId())
                                              : nullptr};
    for (HWND hwnd : handles)
    {
        if (!hwnd)
        {
            continue;
        }
        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
#elif defined(Q_OS_MACOS)

    const quintptr handles[] = {
        barShouldShow ? mac::windowNumberForNativeView(quintptr(snapCoveBar_->winId())) : 0,
        previewShouldShow ? mac::windowNumberForNativeView(quintptr(snapCovePreview_->winId()))
                          : 0};
    for (quintptr windowNumber : handles)
    {
        if (windowNumber == 0)
        {
            continue;
        }
        mac::setTopmostWindowLevel(windowNumber);
    }
#endif
}

bool SnapCoveLongShotService::snapCovePrepareManualCaptureControls()
{
    if (snapCoveManualCaptureControlsPrepared_)
    {
        return snapCoveManualBarHidden_;
    }
    snapCoveManualCaptureControlsPrepared_ = true;

    const QRect selectionDip = snapCoveRequest_.selectionDip.isEmpty()
                                   ? QRect(snapCoveRequest_.selectionPhysical.topLeft(),
                                           snapCoveRequest_.selectionPhysical.size())
                                   : snapCoveRequest_.selectionDip;

    if (snapCovePreview_)
    {
        snapCoveManualPreviewWasVisible_ = snapCovePreview_->isVisible();
        const QRect previewRect = snapCovePreview_->geometry();
        snapCoveManualPreviewHidden_ =
            !selectionDip.isEmpty() && previewRect.intersects(selectionDip);
        if (snapCoveManualPreviewHidden_ && snapCoveManualPreviewWasVisible_)
        {
            snapCovePreview_->hide();
        }
    }

    if (snapCoveBar_)
    {
        snapCoveManualBarWasVisible_ = snapCoveBar_->isVisible();
        snapCoveManualBarSavedPos_ = snapCoveBar_->pos();
        if (snapCoveManualBarWasVisible_ && !selectionDip.isEmpty() &&
            snapCoveBar_->geometry().intersects(selectionDip))
        {
            snapCoveBar_->snapCoveAttachTo(selectionDip, QRect());
            snapCoveManualBarMoved_ = snapCoveBar_->pos() != snapCoveManualBarSavedPos_;
            if (snapCoveBar_->geometry().intersects(selectionDip))
            {
                snapCoveBar_->hide();
                snapCoveManualBarHidden_ = true;
            }
        }
    }

    snapCoveRefreshSessionExclusions();
    SNAPCOVE_LOG_INFO(logcategory::Capture,
                      QStringLiteral("长截图手动采集控制条: 工具条隐藏=%1 已移位=%2 预览隐藏=%3")
                          .arg(snapCoveManualBarHidden_)
                          .arg(snapCoveManualBarMoved_)
                          .arg(snapCoveManualPreviewHidden_));
    return snapCoveManualBarHidden_;
}

void SnapCoveLongShotService::snapCoveRestoreManualCaptureControls()
{
    if (!snapCoveManualCaptureControlsPrepared_)
    {
        return;
    }
    if (snapCoveBar_)
    {
        if (snapCoveManualBarMoved_)
        {
            snapCoveBar_->move(snapCoveManualBarSavedPos_);
        }
        if (snapCoveManualBarHidden_ && snapCoveManualBarWasVisible_)
        {
            snapCoveBar_->show();
            snapCoveBar_->raise();
        }
    }
    if (snapCovePreview_ && snapCoveManualPreviewHidden_ && snapCoveManualPreviewWasVisible_)
    {
        snapCovePreview_->show();
        snapCovePreview_->raise();
    }
    snapCoveManualCaptureControlsPrepared_ = false;
    snapCoveManualBarHidden_ = false;
    snapCoveManualBarMoved_ = false;
    snapCoveManualBarWasVisible_ = false;
    snapCoveManualBarSavedPos_ = QPoint();
    snapCoveManualPreviewHidden_ = false;
    snapCoveManualPreviewWasVisible_ = false;
    snapCoveRefreshSessionExclusions();
}

void SnapCoveLongShotService::snapCoveRefreshSessionExclusions()
{
    snapCoveSessionExclusionRects_.clear();
    const auto collectWindow = [this](QWidget* widget)
    {
        if (!widget || !widget->isVisible())
        {
            return;
        }
#if defined(Q_OS_WIN)
        RECT rect{};
        if (GetWindowRect(reinterpret_cast<HWND>(widget->winId()), &rect))
        {
            snapCoveSessionExclusionRects_.append(
                QRect(QPoint(rect.left, rect.top),
                      QSize(rect.right - rect.left, rect.bottom - rect.top)));
            return;
        }
#elif defined(Q_OS_MACOS)

        const quintptr windowNumber = mac::windowNumberForNativeView(quintptr(widget->winId()));
        if (windowNumber != 0)
        {
            const QRect framePhysical = mac::frameRect(windowNumber);
            if (framePhysical.isValid() && !framePhysical.isEmpty())
            {
                snapCoveSessionExclusionRects_.append(framePhysical);
                return;
            }
        }
#endif
        const qreal dpr = widget->devicePixelRatioF() > 0.0 ? widget->devicePixelRatioF() : 1.0;
        const QRect logical = widget->geometry();
        snapCoveSessionExclusionRects_.append(
            QRect(qRound(qreal(logical.x()) * dpr), qRound(qreal(logical.y()) * dpr),
                  qRound(qreal(logical.width()) * dpr), qRound(qreal(logical.height()) * dpr)));
    };
    collectWindow(snapCoveBar_);
    collectWindow(snapCovePreview_);

    if (snapCoveFrame_)
    {
        const qreal dpr =
            snapCoveFrame_->devicePixelRatioF() > 0.0 ? snapCoveFrame_->devicePixelRatioF() : 1.0;
        const QRect selection = snapCoveRequest_.selectionPhysical;
        const int band = std::max(2, qRound(8.0 * dpr));
        snapCoveSessionExclusionRects_.append(QRect(selection.left() - band, selection.top() - band,
                                                    selection.width() + band * 2, band));
        snapCoveSessionExclusionRects_.append(QRect(selection.left() - band, selection.bottom() + 1,
                                                    selection.width() + band * 2, band));
        snapCoveSessionExclusionRects_.append(
            QRect(selection.left() - band, selection.top(), band, selection.height()));
        snapCoveSessionExclusionRects_.append(
            QRect(selection.right() + 1, selection.top(), band, selection.height()));
    }
}

void SnapCoveLongShotService::snapCoveEnsureControlsVisible(bool reposition)
{
    Q_UNUSED(reposition)
    if (!snapCoveActive_ || snapCoveFinishing_)
    {
        return;
    }
    const QRect anchor = snapCoveRequest_.selectionDip.isEmpty()
                             ? QRect(snapCoveRequest_.selectionPhysical.topLeft(),
                                     snapCoveRequest_.selectionPhysical.size())
                             : snapCoveRequest_.selectionDip;

    QVector<QWidget*> repaired;
    const auto ensure = [&](QWidget* widget, bool allowReattach)
    {
        if (!widget)
        {
            return;
        }
        if (widget == snapCoveBar_ && snapCoveManualCaptureControlsPrepared_ &&
            (snapCoveManualBarHidden_ || !snapCoveManualBarWasVisible_))
        {
            return;
        }
        if (widget == snapCovePreview_ && snapCoveManualPreviewHidden_)
        {
            return;
        }
        const QRect geometry = widget->geometry();
        QScreen* screen = QGuiApplication::screenAt(geometry.center());
        const bool offScreen = !screen || !screen->availableGeometry().intersects(geometry);
        if (!widget->isVisible() || (offScreen && allowReattach))
        {
            repaired.append(widget);
            if (allowReattach)
            {
                if (widget == snapCoveBar_)
                {
                    snapCoveBar_->snapCoveAttachTo(anchor, QRect());
                }
                else if (widget == snapCovePreview_)
                {
                    snapCovePreview_->snapCoveAttachTo(anchor, QRect());
                }
                else
                {
                    widget->move(anchor.topLeft());
                }
            }
            widget->show();
        }
    };

    ensure(snapCoveBar_, true);
    ensure(snapCovePreview_, true);
    snapCoveRaiseControls();

    if (!repaired.isEmpty() && !snapCoveUiGuardLogged_)
    {
        snapCoveUiGuardLogged_ = true;
        SNAPCOVE_LOG_WARN(logcategory::Capture,
                          QStringLiteral("长截图控制条已恢复显示: 工具条=%1,%2 %3x%4 可见=%5 "
                                         "屏幕=%6")
                              .arg(snapCoveBar_ ? snapCoveBar_->x() : -1)
                              .arg(snapCoveBar_ ? snapCoveBar_->y() : -1)
                              .arg(snapCoveBar_ ? snapCoveBar_->width() : 0)
                              .arg(snapCoveBar_ ? snapCoveBar_->height() : 0)
                              .arg(snapCoveBar_ && snapCoveBar_->isVisible())
                              .arg(QGuiApplication::screenAt(anchor.center())
                                       ? QGuiApplication::screenAt(anchor.center())->name()
                                       : QStringLiteral("-")));
    }
}

void SnapCoveLongShotService::snapCoveStartLoop()
{
    if (!snapCoveActive_ || snapCoveRunning_)
    {
        return;
    }
    snapCoveRunning_ = true;
    snapCoveConsecutiveFailures_ = 0;
    snapCoveSameViewRetries_ = 0;
    snapCoveRetryCurrentView_ = false;
    snapCoveConsecutiveIdle_ = 0;
    snapCoveDuplicateStreak_ = 0;
    snapCoveConsecutiveAppends_ = 0;
    snapCoveAdaptiveStepDip_ = snapCoveRequest_.scrollStepDip;
    snapCovePixelsPerNotch_ = 0;
    snapCoveNotchesSinceAppend_ = 0;
    snapCoveManualDirectionHint_ = 0;
    snapCoveStablePollMs_ = snapCoveStablePollMs;
    snapCoveLastFrame_ = QImage();
    snapCoveLastGrayFrame_ = QImage();
    snapCoveRowActivity_.clear();
    snapCoveColumnActivity_.clear();
    snapCoveManualFailureStreak_ = 0;
    snapCoveManualSearchNarrowed_ = false;
    snapCoveLastShiftStable_ = false;
    snapCoveStaticMaskStreak_ = 0;
    if (snapCoveBar_)
    {
        snapCoveBar_->setRunning(true);
    }
    snapCoveUpdateProgress();

    if (snapCoveRequest_.autoScroll)
    {
        if (!snapCoveStopManualWorker())
        {
            snapCoveRunning_ = false;
            if (snapCoveBar_)
            {
                snapCoveBar_->setRunning(false);
            }
            snapCoveSetHint(snapCoveText(QStringLiteral("longshot.hint.stopping"),
                                         QStringLiteral("正在停止手动采集线程，请稍后再开始")));
            return;
        }
        snapCoveStableTimer_.stop();
        snapCoveStableInFlight_ = false;
        snapCoveStableSample_ = QImage();
        snapCoveStablePollMs_ = snapCoveStablePollMs;
        snapCoveUninstallWheelHook();
        snapCoveSendScroll(snapCoveAutoDirection_);
        snapCoveTickTimer_.start();
        return;
    }

    snapCoveStableTimer_.stop();
    snapCoveStableInFlight_ = false;
    snapCoveStableSample_ = QImage();
    snapCoveStablePollMs_ = snapCoveStablePollMs;
    snapCoveWheelPending_ = false;
    snapCoveLastCaptureClock_.invalidate();
    snapCoveInstallWheelHook();
    if (snapCoveWheelHookInstalled_)
    {
        snapCoveSetHint(
            snapCoveRequest_.horizontal
                ? snapCoveText(QStringLiteral("longshot.hint.manualHorizontal"),
                               QStringLiteral("请 Shift+滚轮或横向滚轮，每一格都会自动拼接"))
                : snapCoveText(QStringLiteral("longshot.hint.manual"),
                               QStringLiteral("请滚动鼠标滚轮或触控板，每一格都会自动拼接")));
        snapCoveStartManualWorker();
        return;
    }
    snapCoveManualRestartPending_.store(false, std::memory_order_relaxed);
    snapCoveSetHint(snapCoveText(QStringLiteral("longshot.hint.manualFallback"),
                                 QStringLiteral("无法监听滚轮，已改为定时采集：请手动滚动页面")));
    snapCoveTickTimer_.start();
}

void SnapCoveLongShotService::snapCoveTeardownLoop()
{
    snapCoveTickTimer_.stop();
    snapCoveWheelTimer_.stop();
    snapCoveStableTimer_.stop();
    snapCoveSettleWatchTimer_.stop();
    snapCoveStableInFlight_ = false;
    snapCoveStableSample_ = QImage();
    snapCoveWheelPending_ = false;
    snapCoveUninstallWheelHook();
#if defined(Q_OS_WIN)
    snapCoveRestoreCursor();
#endif
}

void SnapCoveLongShotService::snapCoveStopLoop()
{
    snapCoveRunning_ = false;
    const bool workerStopped = snapCoveStopManualWorker();
    snapCoveTeardownLoop();
    if (snapCoveBar_)
    {
        snapCoveBar_->setRunning(false);
    }
    if (!workerStopped)
    {
        snapCoveSetHint(QStringLiteral("正在停止采集线程…"));
        return;
    }
    else
    {
        snapCoveSetHint(snapCoveStitcher_ && snapCoveStitcher_->height() > 0
                            ? snapCoveText(QStringLiteral("longshot.hint.stopped"),
                                           QStringLiteral("已停止：可继续滚动拼接，或复制/保存"))
                            : QString());
    }
    snapCoveUpdateProgress();
}

void SnapCoveLongShotService::snapCoveInstallWheelHook()
{
    if (snapCoveWheelHookInstalled_ || !snapCovePlatform_)
    {
        return;
    }
    QString hookError;
    const bool installed = snapCovePlatform_->installWheelHook(
        [this](int delta, const QPoint& point, SnapCoveScrollAxis axis)
        {
            QMetaObject::invokeMethod(
                this, [this, delta, point, axis] { snapCoveOnWheel(delta, point, axis); },
                Qt::QueuedConnection);
        },
        &hookError);
    if (installed)
    {
        snapCoveWheelHookInstalled_ = true;
        SNAPCOVE_LOG_INFO(logcategory::Capture, QStringLiteral("长截图手动模式已启用全局滚轮监听"));
        return;
    }
    SNAPCOVE_LOG_WARN(
        logcategory::Capture,
        QStringLiteral("长截图安装全局滚轮钩子失败，回退定时采集: %1").arg(hookError));
}

void SnapCoveLongShotService::snapCoveUninstallWheelHook()
{
    if (!snapCoveWheelHookInstalled_)
    {
        return;
    }
    if (snapCovePlatform_)
    {
        snapCovePlatform_->uninstallWheelHook();
    }
    snapCoveWheelHookInstalled_ = false;
}

void SnapCoveLongShotService::simulateManualWheel(int delta, const QPoint& physicalPoint)
{
    snapCoveOnWheel(delta, physicalPoint, SnapCoveScrollAxis::Vertical);
}

void SnapCoveLongShotService::snapCoveOnWheel(int delta, const QPoint& point,
                                              SnapCoveScrollAxis axis)
{
    if (!snapCoveActive_ || snapCoveFinishing_ || snapCoveRequest_.autoScroll)
    {
        return;
    }
    const bool workerActive = snapCoveManualWorkerActive_.load(std::memory_order_relaxed);
    if (!snapCoveRunning_ || !workerActive)
    {
        if (!workerActive)
        {
            snapCoveStartManualWorker();
            if (!snapCoveManualWorkerActive_.load(std::memory_order_relaxed))
            {
                return;
            }
        }
        snapCoveRunning_ = true;
        if (snapCoveBar_)
        {
            snapCoveBar_->setRunning(true);
        }
        snapCoveUpdateProgress();
    }
    const bool wantHorizontal = snapCoveRequest_.horizontal;
    if ((axis == SnapCoveScrollAxis::Horizontal) != wantHorizontal)
    {
        return;
    }
    if (delta != 0)
    {
        const bool scrollingDown = delta < 0;
        const int hint = wantHorizontal ? (delta < 0 ? -1 : +1) : (scrollingDown ? +1 : -1);
        snapCoveManualDirectionHint_ = hint;
        if (snapCoveManualWorkerActive_.load(std::memory_order_relaxed))
        {
            snapCoveWheelDirectionHint_->store(hint, std::memory_order_relaxed);
            return;
        }
    }
    snapCoveWheelPending_ = true;
    snapCoveWheelPoint_ = point;
    if (!snapCoveWheelTimer_.isActive())
    {
        snapCoveWheelTimer_.start(snapCoveWheelSettleMs);
    }
}

void SnapCoveLongShotService::snapCoveFlushPendingWheel()
{
    if (!snapCoveActive_ || snapCoveFinishing_)
    {
        return;
    }
    if (!snapCoveWheelPending_)
    {
        return;
    }
    snapCoveWheelPending_ = false;

    if (!snapCoveRequest_.selectionPhysical.contains(snapCoveWheelPoint_) &&
        snapCoveScrollTarget_ != 0 && snapCovePlatform_)
    {
        const quintptr hit = snapCovePlatform_->windowHandleAtPhysical(snapCoveWheelPoint_);
        bool sameTarget = hit != 0 && hit == snapCoveScrollTarget_;
#if defined(Q_OS_WIN)
        if (!sameTarget && hit != 0)
        {
            const HWND hitRoot = GetAncestor(reinterpret_cast<HWND>(hit), GA_ROOT);
            const HWND targetRoot =
                GetAncestor(reinterpret_cast<HWND>(snapCoveScrollTarget_), GA_ROOT);
            sameTarget = hitRoot != nullptr && hitRoot == targetRoot;
        }
#elif defined(Q_OS_LINUX)
        if (!sameTarget && hit != 0)
        {
            sameTarget = snapcove::x11::topLevelAncestor(hit) ==
                         snapcove::x11::topLevelAncestor(snapCoveScrollTarget_);
        }
#elif defined(Q_OS_MACOS)

        if (!sameTarget && hit != 0)
        {
            sameTarget = mac::topLevelAncestor(hit) == mac::topLevelAncestor(snapCoveScrollTarget_);
        }
#endif
        if (!sameTarget)
        {
            return;
        }
    }

    if (snapCoveLastCaptureClock_.isValid() &&
        snapCoveLastCaptureClock_.elapsed() < snapCoveWheelMinCaptureGapMs)
    {
        snapCoveWheelPending_ = true;
        snapCoveWheelTimer_.start(snapCoveWheelMinCaptureGapMs -
                                  int(snapCoveLastCaptureClock_.elapsed()));
        return;
    }

    if (!snapCoveRunning_)
    {
        return;
    }
    snapCoveBeginSettleWatch();
}

void SnapCoveLongShotService::snapCoveBeginSettleWatch()
{
    snapCoveSettleWatchTimer_.start(snapCoveManualCaptureDelayMs);
}

void SnapCoveLongShotService::snapCoveSettleWatchPoll()
{
    if (!snapCoveActive_ || snapCoveFinishing_ || !snapCoveRunning_)
    {
        return;
    }

    QString grabError;
    const QImage frame = snapCoveGrabSelection(&grabError);
    if (frame.isNull())
    {
        SNAPCOVE_LOG_WARN(logcategory::Capture,
                          QStringLiteral("长截图采集失败: %1").arg(grabError));
        return;
    }

    snapCoveLastCaptureClock_.restart();
    if (!snapCoveStitchFrame(frame))
    {
        return;
    }
    snapCoveContinueAfterStitch();
}

#if defined(Q_OS_WIN)
void SnapCoveLongShotService::snapCoveRestoreCursor()
{
    if (snapCoveCursorParked_)
    {
        SetCursorPos(snapCoveSavedCursor_.x(), snapCoveSavedCursor_.y());
        snapCoveCursorParked_ = false;
    }
}
#endif

void SnapCoveLongShotService::snapCoveSendScroll(int direction)
{
    if (!snapCovePlatform_)
    {
        return;
    }
#if defined(Q_OS_WIN)
    if (snapCoveScrollTarget_ != 0)
    {
        HWND target = reinterpret_cast<HWND>(snapCoveScrollTarget_);
        HWND root = GetAncestor(target, GA_ROOT);
        if (root && GetForegroundWindow() != root)
        {
            SetForegroundWindow(root);
        }
    }
#endif
    qreal dpr = snapCoveRequest_.screenDpr > 0.0 ? snapCoveRequest_.screenDpr : 1.0;
    if (dpr <= 0.0)
    {
        dpr = 1.0;
    }
    const int stepDip =
        snapCoveAdaptiveStepDip_ > 0 ? snapCoveAdaptiveStepDip_ : snapCoveRequest_.scrollStepDip;
    const int stepPx = std::max(1, qRound(stepDip * dpr));
    const int viewportExtent = snapCoveRequest_.horizontal
                                   ? std::max(1, snapCoveRequest_.selectionPhysical.width())
                                   : std::max(1, snapCoveRequest_.selectionPhysical.height());
    int notches = 1;
    if (snapCovePixelsPerNotch_ > 0)
    {
        const int wanted =
            std::max(1, int(std::lround(double(stepPx) / double(snapCovePixelsPerNotch_))));
        const int maxByViewport =
            std::max(1, int(double(viewportExtent) * 0.55 / double(snapCovePixelsPerNotch_)));
        notches = std::clamp(wanted, 1, maxByViewport);
    }
    snapCoveNotchesSinceAppend_ += notches;
    const int signedNotches = direction < 0 ? -notches : notches;
    const SnapCoveScrollAxis axis =
        snapCoveRequest_.horizontal ? SnapCoveScrollAxis::Horizontal : SnapCoveScrollAxis::Vertical;

    QString scrollError;
    bool sent = false;
    if (snapCoveScrollTarget_ != 0)
    {
        quintptr focusTarget = snapCoveScrollTarget_;
#if defined(Q_OS_LINUX)
        const quintptr topLevel = snapcove::x11::topLevelAncestor(focusTarget);
        if (topLevel != 0)
        {
            focusTarget = topLevel;
        }
        if (!snapCovePlatform_->ensureWindowForeground(focusTarget))
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("长截图滚动前前台切换失败: 目标=%1").arg(focusTarget));
        }
        snapcove::x11::warpCursor(snapCoveScrollPoint_);
#else
        snapCovePlatform_->ensureWindowForeground(focusTarget);
#endif
    }
#if defined(Q_OS_LINUX)
    if (snapCoveScrollStrategy_ == 3)
    {
        const bool keySent = snapcove::x11::sendScrollKey(direction, &scrollError);
        if (!keySent)
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("长截图备用按键滚动失败: %1").arg(scrollError));
        }
        return;
    }
#endif
    if (snapCoveScrollStrategy_ == 2 && snapCoveScrollTarget_ != 0)
    {
        sent = snapCovePlatform_->sendScrollLines(snapCoveScrollTarget_, signedNotches * 3,
                                                  &scrollError, axis);
        if (sent)
        {
            return;
        }
        SNAPCOVE_LOG_WARN(logcategory::Capture,
                          QStringLiteral("长截图发送滚动消息失败: %1").arg(scrollError));
    }
    if (snapCoveScrollStrategy_ == 0 && snapCoveScrollTarget_ != 0)
    {
        sent = snapCovePlatform_->sendScrollWheelToWindow(
            snapCoveScrollTarget_, snapCoveScrollPoint_, signedNotches, &scrollError, axis);
    }
    if (!sent)
    {
#if defined(Q_OS_WIN)
        if (!snapCoveCursorParked_)
        {
            POINT saved{};
            snapCoveCursorParked_ = GetCursorPos(&saved) != 0;
            snapCoveSavedCursor_ = QPoint(saved.x, saved.y);
        }
        SetCursorPos(snapCoveScrollPoint_.x(), snapCoveScrollPoint_.y());
#endif
        sent = snapCovePlatform_->sendScrollWheelInput(snapCoveScrollPoint_, signedNotches,
                                                       &scrollError, axis);
        if (!sent)
        {
            SNAPCOVE_LOG_WARN(
                logcategory::Capture,
                QStringLiteral("长截图发送滚轮失败（消息与注入均失败）: %1").arg(scrollError));
        }
    }
}

void SnapCoveLongShotService::snapCoveTick()
{
    if (!snapCoveActive_ || snapCoveFinishing_ || !snapCoveRunning_)
    {
        return;
    }
    snapCoveRequestStableCapture();
}

void SnapCoveLongShotService::snapCoveRequestStableCapture()
{
    if (!snapCoveActive_ || snapCoveFinishing_ || snapCoveStableInFlight_)
    {
        return;
    }
    snapCoveStableInFlight_ = true;
    snapCoveStableSample_ = QImage();
    snapCoveStableClock_.start();
    snapCoveScheduleStablePoll(snapCoveStableInitialDelayMs);
}

void SnapCoveLongShotService::snapCoveScheduleStablePoll(int delayMs)
{
    snapCoveStableTimer_.start(std::max(1, delayMs));
}

void SnapCoveLongShotService::snapCoveStablePoll()
{
    if (!snapCoveActive_ || snapCoveFinishing_)
    {
        snapCoveStableInFlight_ = false;
        return;
    }

    QString grabError;
    const QImage frame = snapCoveGrabSelection(&grabError);
    if (frame.isNull())
    {
        ++snapCoveConsecutiveFailures_;
        SNAPCOVE_LOG_WARN(logcategory::Capture,
                          QStringLiteral("长截图采集失败: %1").arg(grabError));
        snapCoveStableInFlight_ = false;
        snapCoveStablePollMs_ = snapCoveStablePollMs;
        if (snapCoveConsecutiveFailures_ >= snapCoveMaxConsecutiveFailures)
        {
            snapCoveStopLoop();
            snapCoveSetHint(snapCoveText(QStringLiteral("longshot.hint.captureFailed"),
                                         QStringLiteral("采集失败，已停止")));
        }
        else if (snapCoveRunning_)
        {
            snapCoveTickTimer_.start(snapCoveTickIntervalMs);
        }
        return;
    }

    const bool settled =
        !snapCoveStableSample_.isNull() && !snapCoveFramesDiffer(snapCoveStableSample_, frame);
    const int maxWaitMs =
        snapCoveRequest_.autoScroll ? snapCoveStableMaxWaitMs : snapCoveStableMaxWaitManualMs;
    const bool timedOut = snapCoveStableClock_.elapsed() >= maxWaitMs;
    if (!settled && !timedOut)
    {
        snapCoveStableSample_ = frame;
        snapCoveStablePollMs_ = std::min(snapCoveStablePollMs_ * 2, snapCoveStablePollCapMs);
        snapCoveScheduleStablePoll(snapCoveStablePollMs_);
        return;
    }
    if (timedOut && !settled)
    {
        SNAPCOVE_LOG_INFO(logcategory::Capture,
                          QStringLiteral("长截图画面持续变化（%1ms 未稳定），按当前帧继续拼接")
                              .arg(snapCoveStableClock_.elapsed()));
    }

    snapCoveStableSample_ = QImage();
    snapCoveStableInFlight_ = false;
    snapCoveStablePollMs_ = snapCoveStablePollMs;
    snapCoveLastCaptureClock_.restart();
    if (!snapCoveStitchFrame(frame))
    {
        return;
    }
    snapCoveContinueAfterStitch();
}

void SnapCoveLongShotService::snapCoveContinueAfterStitch()
{
    if (!snapCoveActive_ || snapCoveFinishing_ || !snapCoveRunning_)
    {
        return;
    }
    if (snapCoveRetryCurrentView_)
    {
        snapCoveRetryCurrentView_ = false;
        snapCoveTickTimer_.start(200);
        return;
    }
    if (snapCoveRequest_.autoScroll)
    {
        snapCoveSendScroll(snapCoveAutoDirection_);
        snapCoveTickTimer_.start(snapCoveScrollSettleMs + snapCoveSettleBoostMs_);
        return;
    }
    if (!snapCoveWheelHookInstalled_)
    {
        snapCoveTickTimer_.start(snapCoveTickIntervalMs);
        return;
    }
    if (snapCoveWheelPending_)
    {
        snapCoveWheelTimer_.start(snapCoveWheelSettleMs);
    }
}

bool SnapCoveLongShotService::snapCoveStitchFrame(const QImage& frame)
{
    snapCoveRefreshSessionExclusions();
    int searchDownMax = 2147483647;
    int searchUpMax = 2147483647;
    int directionHint = 0;
    if (snapCoveRequest_.autoScroll)
    {
        directionHint = snapCoveAutoDirection_;
        if (snapCoveAutoDirection_ > 0)
        {
            searchUpMax = 64;
        }
        else
        {
            searchDownMax = 64;
        }
    }
    else if (snapCoveManualDirectionHint_ != 0)
    {
        directionHint = snapCoveManualDirectionHint_;
        if (snapCoveManualSearchNarrowed_)
        {
            if (directionHint > 0)
            {
                searchDownMax = 256;
                searchUpMax = 64;
            }
            else
            {
                searchUpMax = 256;
                searchDownMax = 64;
            }
        }
    }
    QImage mask = snapCoveBuildExclusionMask(frame.size(), snapCoveRequest_.exclusionRects,
                                             snapCoveSessionExclusionRects_,
                                             snapCoveRequest_.selectionPhysical);
    if (mask.isNull())
    {
        mask = QImage(frame.size(), QImage::Format_Grayscale8);
        mask.fill(255);
    }
    QImage currentGray;
    if (snapCoveApplyStaticRegionMask(mask, snapCoveLastGrayFrame_, frame, &currentGray,
                                      snapCoveRowActivity_, snapCoveColumnActivity_))
    {
        ++snapCoveStaticMaskStreak_;
    }
    else
    {
        snapCoveStaticMaskStreak_ = 0;
    }
    snapCoveLastGrayFrame_ = currentGray;
    const bool staticMaskTrusted = snapCoveStaticMaskStreak_ <= 2 || snapCoveLastShiftStable_;
    if (!staticMaskTrusted)
    {
        mask = snapCoveBuildExclusionMask(frame.size(), snapCoveRequest_.exclusionRects,
                                          snapCoveSessionExclusionRects_,
                                          snapCoveRequest_.selectionPhysical);
        if (mask.isNull())
        {
            mask = QImage(frame.size(), QImage::Format_Grayscale8);
            mask.fill(255);
        }
    }
    QImage stitchFrame = frame;
    if (snapCoveChromeBandRows_ == 0 && snapCoveStitcher_->frameCount() >= 1 &&
        snapCoveStitcher_->frameCount() <= 3 && !snapCoveLastRawFrame_.isNull() &&
        snapCoveLastRawFrame_.size() == stitchFrame.size())
    {
        constexpr int kMaxChromeRows = 160;
        constexpr int kMinChromeRows = 16;
        const int band = snapCoveStaticTopBand(snapCoveLastRawFrame_, stitchFrame, kMaxChromeRows);
        if (band >= kMinChromeRows && band < stitchFrame.height() / 2 &&
            snapCoveRowsDifferBelow(snapCoveLastRawFrame_, stitchFrame, band) &&
            snapCoveStitcher_->trimHeadRows(band))
        {
            snapCoveChromeBandRows_ = band;
            snapCoveWindowChromeTrimmed_ = true;
            SNAPCOVE_LOG_INFO(
                logcategory::Capture,
                QStringLiteral("长截图检测到固定窗口装饰带: 顶部 %1 行，后续帧将裁掉").arg(band));
        }
    }
    if (snapCoveChromeBandRows_ > 0 && stitchFrame.height() > snapCoveChromeBandRows_ + 8)
    {
        stitchFrame = stitchFrame.copy(0, snapCoveChromeBandRows_, stitchFrame.width(),
                                       stitchFrame.height() - snapCoveChromeBandRows_);
        if (!mask.isNull() && mask.size() != stitchFrame.size())
        {
            mask = mask.copy(0, snapCoveChromeBandRows_, mask.width(),
                             mask.height() - snapCoveChromeBandRows_);
        }
    }
    snapCoveLastRawFrame_ = frame;
    const QImage previousFrame = snapCoveLastFrame_;
    snapCoveLastFrame_ = stitchFrame;
    const SnapCoveLongShotAppendResult result = snapCoveStitcher_->appendFrame(
        stitchFrame, directionHint, searchDownMax, searchUpMax, mask);

    using Status = SnapCoveLongShotAppendResult::Status;
    if (snapCoveTrimWindowChrome_ && !snapCoveWindowChromeTrimmed_ &&
        result.status == Status::Appended && result.displacement > 0 &&
        snapCoveStitcher_->frameCount() <= 4 && !previousFrame.isNull() &&
        previousFrame.size() == frame.size())
    {

        constexpr int kMaxChromeRows = 160;
        constexpr int kMinChromeRows = 16;
        const int band = snapCoveStaticTopBand(previousFrame, frame, kMaxChromeRows);
        if (band >= kMinChromeRows && snapCoveStitcher_->trimHeadRows(band))
        {
            snapCoveWindowChromeTrimmed_ = true;
            SNAPCOVE_LOG_INFO(logcategory::Capture,
                              QStringLiteral("长截图已裁掉首帧窗口装饰带: 顶部 %1 行").arg(band));
        }
    }
    switch (result.status)
    {
    case Status::Appended:
    {
        const bool recoveredFromFallback = snapCoveDuplicateStreak_ > 0;
        if (snapCoveSettleBoostMs_ > 0)
        {
            snapCoveSettleBoostMs_ = std::max(0, snapCoveSettleBoostMs_ - 20);
        }
        const bool fallbackWasKeyScroll = snapCoveScrollStrategy_ == 3;
        snapCoveConsecutiveFailures_ = 0;
        snapCoveSameViewRetries_ = 0;
        snapCoveRetryCurrentView_ = false;
        snapCoveConsecutiveIdle_ = 0;
        snapCoveDuplicateStreak_ = 0;
        if (recoveredFromFallback)
        {
            snapCoveScrollStrategy_ = 0;
        }
        snapCoveManualFailureStreak_ = 0;
        snapCoveManualSearchNarrowed_ = false;
        snapCoveLastShiftStable_ = result.displacement != 0;
        if (snapCoveRequest_.autoScroll && snapCoveNotchesSinceAppend_ > 0 &&
            !fallbackWasKeyScroll && result.displacement != 0)
        {
            const int measured =
                std::max(1, std::abs(result.displacement) / snapCoveNotchesSinceAppend_);
            snapCovePixelsPerNotch_ = snapCovePixelsPerNotch_ > 0
                                          ? (snapCovePixelsPerNotch_ * 3 + measured) / 4
                                          : measured;
        }
        snapCoveNotchesSinceAppend_ = 0;
        ++snapCoveConsecutiveAppends_;
        if (snapCoveRequest_.autoScroll &&
            snapCoveAdaptiveStepDip_ < snapCoveRequest_.scrollStepDip &&
            snapCoveConsecutiveAppends_ >= 4)
        {
            snapCoveConsecutiveAppends_ = 0;
            snapCoveAdaptiveStepDip_ =
                std::min(snapCoveRequest_.scrollStepDip,
                         snapCoveAdaptiveStepDip_ + snapCoveMinAdaptiveStepDip);
            SNAPCOVE_LOG_INFO(
                logcategory::Capture,
                QStringLiteral("长截图滚动步长回升至 %1 DIP").arg(snapCoveAdaptiveStepDip_));
        }
        break;
    }
    case Status::NoNewContent:
        snapCoveConsecutiveFailures_ = 0;
        snapCoveSameViewRetries_ = 0;
        snapCoveRetryCurrentView_ = false;
        snapCoveConsecutiveIdle_ = 0;
        snapCoveNotchesSinceAppend_ = 0;
        snapCoveManualFailureStreak_ = 0;
        snapCoveManualSearchNarrowed_ = false;
        break;
    case Status::NoChange:
        snapCoveSameViewRetries_ = 0;
        snapCoveRetryCurrentView_ = false;
        if (result.duplicate)
        {
            snapCoveConsecutiveFailures_ = 0;
            snapCoveConsecutiveIdle_ = 0;
            snapCoveNotchesSinceAppend_ = 0;
            snapCoveManualFailureStreak_ = 0;
            snapCoveManualSearchNarrowed_ = false;
            ++snapCoveDuplicateStreak_;
            if (!snapCoveRequest_.autoScroll)
            {
                if (snapCoveDuplicateStreak_ == 1)
                {
                    snapCoveSetHint(snapCoveText(
                        QStringLiteral("longshot.hint.notScrolled"),
                        QStringLiteral("未检测到页面滚动，请继续滚动或确认页面可滚动")));
                }
                break;
            }
            if (snapCoveDuplicateStreak_ >= 2)
            {
                snapCoveStopLoop();
                snapCoveSetHint(snapCoveText(
                    QStringLiteral("longshot.hint.notScrolledStop"),
                    QStringLiteral("页面未滚动，已停止（可能已滚动到底或目标窗口未响应滚轮）")));
                SNAPCOVE_LOG_INFO(logcategory::Capture,
                                  QStringLiteral("长截图连续两帧内容未变化，判定页面未滚动并停止: "
                                                 "帧数=%1 已拼接=%2x%3")
                                      .arg(snapCoveStitcher_->frameCount())
                                      .arg(snapCoveStitcher_->width())
                                      .arg(snapCoveStitcher_->height()));
                return false;
            }
            snapCoveResolveScrollTarget();
#if defined(Q_OS_LINUX)
            snapCoveScrollStrategy_ = 3;
#else
            snapCoveScrollStrategy_ = 1;
#endif
            snapCoveSetHint(snapCoveText(QStringLiteral("longshot.hint.scrollFallback"),
                                         QStringLiteral("页面未滚动，正在尝试备用滚动方式…")));
            SNAPCOVE_LOG_INFO(logcategory::Capture,
                              QStringLiteral("长截图画面未变化，切换备用滚动方式: 策略=%1")
                                  .arg(snapCoveScrollStrategy_));
            break;
        }
        if (!snapCoveRequest_.autoScroll)
        {
            break;
        }
        ++snapCoveConsecutiveIdle_;
        if (snapCoveConsecutiveIdle_ == 1)
        {
            snapCoveResolveScrollTarget();
            snapCoveScrollStrategy_ = 1;
            SNAPCOVE_LOG_INFO(logcategory::Capture,
                              QStringLiteral("画面未滚动，已重解析滚动目标并改用 "
                                             "SendInput 注入"));
        }
        else if (snapCoveConsecutiveIdle_ == 3)
        {
            snapCoveScrollStrategy_ = 2;
            SNAPCOVE_LOG_INFO(logcategory::Capture,
                              QStringLiteral("SendInput 未生效，长截图改用滚动消息 "
                                             "WM_VSCROLL"));
        }
        else if (snapCoveConsecutiveIdle_ == 5)
        {
            snapCoveScrollStrategy_ = 1;
            SNAPCOVE_LOG_INFO(logcategory::Capture,
                              QStringLiteral("滚动消息仍未生效，长截图再次改用 SendInput"));
        }
        else if (snapCoveConsecutiveIdle_ == 7)
        {
            snapCoveScrollStrategy_ = 2;
            SNAPCOVE_LOG_INFO(logcategory::Capture,
                              QStringLiteral("画面仍静止，长截图再次尝试 WM_VSCROLL"));
        }
        else if (snapCoveConsecutiveIdle_ == 9)
        {
            snapCoveScrollStrategy_ = 1;
            SNAPCOVE_LOG_INFO(logcategory::Capture,
                              QStringLiteral("画面仍静止，长截图最后一次尝试 SendInput"));
        }
        break;
    case Status::LimitReached:
        snapCoveLastFrame_ = frame;
        snapCoveStopLoop();
        SNAPCOVE_LOG_INFO(logcategory::Capture,
                          QStringLiteral("长截图达到最大拼接高度: 帧数=%1 已拼接=%2x%3 上限=%4")
                              .arg(snapCoveStitcher_->frameCount())
                              .arg(snapCoveStitcher_->width())
                              .arg(snapCoveStitcher_->height())
                              .arg(snapCoveRequest_.maxHeight));
        snapCoveSetHint(snapCoveText(QStringLiteral("longshot.hint.limit"),
                                     QStringLiteral("已达到最大拼接高度，请复制或保存")));
        return false;
    case Status::MatchFailed:
        SNAPCOVE_LOG_WARN(logcategory::Capture,
                          QStringLiteral("长截图拼接失败: %1").arg(result.detail));
        if (snapCoveSettleBoostMs_ < 240)
        {
            snapCoveSettleBoostMs_ = std::min(240, snapCoveSettleBoostMs_ + 60);
        }
        SNAPCOVE_LOG_INFO(logcategory::Capture,
                          QStringLiteral("长截图匹配失败，放慢滚动: settle=%1ms 步长=%2DIP")
                              .arg(snapCoveScrollSettleMs + snapCoveSettleBoostMs_)
                              .arg(snapCoveAdaptiveStepDip_ > 0 ? snapCoveAdaptiveStepDip_
                                                                : snapCoveRequest_.scrollStepDip));
        ++snapCoveManualFailureStreak_;
        if (snapCoveRequest_.autoScroll)
        {
            if (snapCoveSameViewRetries_ < 2)
            {
                ++snapCoveSameViewRetries_;
                snapCoveRetryCurrentView_ = true;
                snapCoveSetHint(snapCoveText(QStringLiteral("longshot.hint.retrying"),
                                             QStringLiteral("画面匹配失败，正在重试当前画面…")));
            }
            else
            {
                snapCoveSameViewRetries_ = 0;
                snapCoveRetryCurrentView_ = false;
            }
        }
        if (snapCoveManualFailureStreak_ >= 2 && snapCoveManualSearchNarrowed_ == false)
        {
            snapCoveManualSearchNarrowed_ = true;
            SNAPCOVE_LOG_INFO(logcategory::Capture,
                              QStringLiteral("长截图连续匹配失败，已按滚动方向收窄搜索窗"));
        }
        if (!snapCoveRequest_.autoScroll)
        {
            break;
        }
        ++snapCoveConsecutiveFailures_;
        if (!snapCoveTargetStillValid())
        {
            snapCoveStopLoop();
            snapCoveSetHint(snapCoveText(QStringLiteral("longshot.hint.targetLost"),
                                         QStringLiteral("目标窗口已关闭或失去焦点，已停止")));
            return false;
        }
        if (snapCoveAdaptiveStepDip_ > snapCoveMinAdaptiveStepDip)
        {
            snapCoveAdaptiveStepDip_ =
                std::max(snapCoveMinAdaptiveStepDip, snapCoveAdaptiveStepDip_ / 2);
            snapCoveConsecutiveAppends_ = 0;
            SNAPCOVE_LOG_INFO(logcategory::Capture,
                              QStringLiteral("长截图匹配失败，滚动步长折半至 %1 DIP 重试")
                                  .arg(snapCoveAdaptiveStepDip_));
        }
        break;
    }

    snapCoveUpdateProgress();

    if (snapCoveConsecutiveFailures_ >= snapCoveMaxConsecutiveFailures)
    {
        snapCoveStopLoop();
        snapCoveSetHint(snapCoveText(QStringLiteral("longshot.hint.matchFailed"),
                                     QStringLiteral("连续匹配失败（滚动过快或已到底），已停止")));
        SNAPCOVE_LOG_INFO(logcategory::Capture,
                          QStringLiteral("长截图连续匹配失败自动停止: 帧数=%1 已拼接=%2x%3")
                              .arg(snapCoveStitcher_->frameCount())
                              .arg(snapCoveStitcher_->width())
                              .arg(snapCoveStitcher_->height()));
        return false;
    }
    if (snapCoveConsecutiveIdle_ >= snapCoveMaxConsecutiveIdle)
    {
        snapCoveStopLoop();
        snapCoveSetHint(snapCoveRequest_.autoScroll && snapCoveAutoDirection_ < 0
                            ? snapCoveText(QStringLiteral("longshot.hint.reachedTop"),
                                           QStringLiteral("页面已滚动到顶，已停止"))
                            : snapCoveText(QStringLiteral("longshot.hint.reachedEnd"),
                                           QStringLiteral("页面已滚动到底，已停止")));
        SNAPCOVE_LOG_INFO(logcategory::Capture,
                          QStringLiteral("长截图判定页面到边界自动停止: 目标窗口=%1 帧数=%2 "
                                         "已拼接=%3x%4")
                              .arg(snapCoveScrollTarget_)
                              .arg(snapCoveStitcher_->frameCount())
                              .arg(snapCoveStitcher_->width())
                              .arg(snapCoveStitcher_->height()));
        return false;
    }
    return true;
}

void SnapCoveLongShotService::snapCoveUpdateProgress(const QString& status)
{
    if (!snapCoveBar_)
    {
        return;
    }
    if (!status.isEmpty())
    {
        snapCoveBar_->setStatusText(status);
        return;
    }
    const bool workerOwnsStitcher =
        !snapCoveRequest_.autoScroll && snapCoveManualWorkerActive_.load(std::memory_order_acquire);
    if (workerOwnsStitcher)
    {
        if (snapCoveWorkerHeight_ > 0)
        {
            snapCoveBar_->setProgress(snapCoveWorkerWidth_, snapCoveWorkerHeight_,
                                      snapCoveWorkerFrameCount_);
        }
        return;
    }
    if (!snapCoveStitcher_)
    {
        return;
    }
    const bool horizontal = snapCoveStitcher_->isHorizontal();
    const QSize output =
        SnapCoveLongShotEncoder::snapCoveOutputSize(*snapCoveStitcher_, horizontal);
    snapCoveBar_->setProgress(output.width(), output.height(), snapCoveStitcher_->frameCount());
    snapCoveUpdatePreview();
}

void SnapCoveLongShotService::snapCoveUpdatePreview()
{
    if (!snapCovePreview_)
    {
        return;
    }
    if (!snapCoveRequest_.autoScroll && snapCoveManualWorkerActive_.load(std::memory_order_acquire))
    {
        return;
    }
    if (snapCovePreviewClock_.isValid() &&
        snapCovePreviewClock_.elapsed() < snapCovePreviewRefreshMs)
    {
        snapCovePreviewDirty_ = true;
        QTimer::singleShot(snapCovePreviewRefreshMs, this,
                           [this]
                           {
                               if (snapCovePreviewDirty_)
                               {
                                   snapCovePreviewDirty_ = false;
                                   snapCoveUpdatePreview();
                               }
                           });
        return;
    }
    snapCovePreviewClock_.restart();
    snapCovePreviewDirty_ = false;
    if (!snapCoveStitcher_)
    {
        return;
    }
    const bool horizontal = snapCoveStitcher_->isHorizontal();
    const QSize output =
        SnapCoveLongShotEncoder::snapCoveOutputSize(*snapCoveStitcher_, horizontal);
    if (output.width() <= 0 || output.height() <= 0)
    {
        return;
    }
    const QImage preview =
        snapCoveStitcher_->previewImage(QSize(180, std::max(1, std::min(420, output.height()))));
    if (!preview.isNull())
    {
        snapCovePreview_->snapCoveSetImage(preview);
    }
}

void SnapCoveLongShotService::snapCoveSetHint(const QString& hint)
{
    if (!snapCoveBar_)
    {
        return;
    }
    if (hint.isEmpty())
    {
        snapCoveUpdateProgress();
        return;
    }
    snapCoveBar_->setStatusText(hint);
}

bool SnapCoveLongShotService::snapCoveTargetStillValid() const
{
#if defined(Q_OS_WIN)
    if (snapCoveScrollTarget_ == 0)
    {
        return true;
    }
    HWND target = reinterpret_cast<HWND>(snapCoveScrollTarget_);
    return IsWindow(target) != 0;
#elif defined(Q_OS_LINUX)
    if (snapCoveScrollTarget_ == 0)
    {
        return true;
    }
    return snapcove::x11::isMapped(snapCoveScrollTarget_) &&
           !snapcove::x11::frameRect(snapCoveScrollTarget_).isEmpty();
#elif defined(Q_OS_MACOS)
    if (snapCoveScrollTarget_ == 0)
    {
        return true;
    }
    return mac::isMapped(snapCoveScrollTarget_) && !mac::frameRect(snapCoveScrollTarget_).isEmpty();
#else
    return true;
#endif
}

void SnapCoveLongShotService::snapCoveStartManualWorker()
{
    if (snapCoveManualWorkerActive_.load() || !snapCoveCapture_)
    {
        return;
    }
    if (snapCoveManualWorkerDetached_)
    {
        SNAPCOVE_LOG_WARN(logcategory::Capture,
                          QStringLiteral("上一轮长截图抓帧线程仍未退出，拒绝启动新的抓帧线程"));
        return;
    }
    if (!snapCoveStitcher_ || snapCoveStitcher_->frameCount() <= 0)
    {
        return;
    }
    if (snapCoveWorkerThread_)
    {
        if (!snapCoveStopManualWorker())
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("旧长截图抓帧线程未能退出，放弃重启本轮采集"));
            snapCoveSetHint(snapCoveText(QStringLiteral("longshot.hint.stopping"),
                                         QStringLiteral("正在停止上一轮采集，请稍后再试")));
            return;
        }
    }
    if (!snapCoveWorkerThread_)
    {
        snapCoveWorkerState_ = std::make_shared<SnapCoveLongShotWorkerState>();
        snapCoveWorkerThread_ = new QThread(this);
        snapCoveWorkerThread_->setObjectName(QStringLiteral("snapcove-longshot-capture"));
        snapCoveWorker_ =
            new SnapCoveLongShotCaptureWorker(snapCoveCaptureOwner_, snapCoveWorkerState_);
        snapCoveWorker_->moveToThread(snapCoveWorkerThread_);
        const std::shared_ptr<SnapCoveLongShotWorkerState> workerState = snapCoveWorkerState_;
        connect(
            snapCoveWorker_, &SnapCoveLongShotCaptureWorker::snapCoveFrameProcessed, this,
            [this, workerState](int status, int displacement, double score, int width, int height,
                                int frameCount, const QString& detail)
            {
                if (!workerState || !workerState->alive.load(std::memory_order_acquire))
                {
                    return;
                }
                snapCoveHandleWorkerResult(status, displacement, score, width, height, frameCount,
                                           detail);
            },
            Qt::QueuedConnection);
        connect(
            snapCoveWorker_, &SnapCoveLongShotCaptureWorker::snapCoveCaptureError, this,
            [this, workerState](const QString& error)
            {
                if (!workerState || !workerState->alive.load(std::memory_order_acquire))
                {
                    return;
                }
                snapCoveHandleWorkerCaptureError(error);
            },
            Qt::QueuedConnection);
        connect(
            snapCoveWorker_, &SnapCoveLongShotCaptureWorker::snapCovePreviewReady, this,
            [this, workerState](const QImage& image)
            {
                if (!workerState || !workerState->alive.load(std::memory_order_acquire))
                {
                    return;
                }
                if (snapCovePreview_)
                {
                    snapCovePreview_->snapCoveSetImage(image);
                }
            },
            Qt::QueuedConnection);
        connect(
            snapCoveWorker_, &SnapCoveLongShotCaptureWorker::snapCoveLimitReached, this,
            [this, workerState](int width, int height)
            {
                if (!workerState || !workerState->alive.load(std::memory_order_acquire))
                {
                    return;
                }
                if (!snapCoveActive_ || snapCoveFinishing_)
                {
                    return;
                }
                snapCoveStopLoop();
                snapCoveSetHint(snapCoveText(QStringLiteral("longshot.hint.limit"),
                                             QStringLiteral("已达到最大拼接高度，请复制或保存")));
                SNAPCOVE_LOG_INFO(
                    logcategory::Capture,
                    QStringLiteral("长截图手动模式达到最大高度: %1x%2").arg(width).arg(height));
            },
            Qt::QueuedConnection);
        connect(
            snapCoveWorker_, &SnapCoveLongShotCaptureWorker::snapCoveLoopExited, this,
            [this, workerState](bool captureFailed, quint64 generation)
            {
                if (!workerState || !workerState->alive.load(std::memory_order_acquire))
                {
                    return;
                }
                if (generation != snapCoveManualWorkerGeneration_.load(std::memory_order_acquire))
                {
                    return;
                }
                if (!snapCoveActive_ || snapCoveFinishing_)
                {
                    return;
                }
                snapCoveManualWorkerActive_.store(false, std::memory_order_release);
                snapCoveManualWorkerReady_ = false;
                if (captureFailed && snapCoveRunning_)
                {
                    snapCoveStopLoop();
                    snapCoveSetHint(snapCoveText(QStringLiteral("longshot.hint.captureFailed"),
                                                 QStringLiteral("采集失败，已停止")));
                    return;
                }
                if (snapCoveRunning_)
                {
                    snapCoveManualRestartPending_.store(true, std::memory_order_release);
                    snapCoveRequestManualRestart();
                }
            },
            Qt::QueuedConnection);
        connect(
            snapCoveWorker_, &SnapCoveLongShotCaptureWorker::snapCoveReady, this,
            [this, workerState](quint64 generation)
            {
                if (!workerState || !workerState->alive.load(std::memory_order_acquire))
                {
                    return;
                }
                if (generation != snapCoveManualWorkerGeneration_.load(std::memory_order_acquire))
                {
                    return;
                }
                snapCoveManualWorkerReady_ = true;
                SNAPCOVE_LOG_INFO(
                    logcategory::Capture,
                    QStringLiteral("长截图手动抓帧线程已就绪: generation=%1").arg(generation));
            },
            Qt::QueuedConnection);
        connect(
            snapCoveWorker_, &SnapCoveLongShotCaptureWorker::snapCoveStartRejected, this,
            [this, workerState](quint64 generation, const QString& reason)
            {
                if (!workerState || !workerState->alive.load(std::memory_order_acquire))
                {
                    return;
                }
                if (generation != snapCoveManualWorkerGeneration_.load(std::memory_order_acquire))
                {
                    return;
                }
                snapCoveManualWorkerReady_ = false;
                snapCoveManualWorkerActive_.store(false, std::memory_order_release);
                SNAPCOVE_LOG_WARN(logcategory::Capture,
                                  QStringLiteral("长截图手动抓帧线程启动失败: %1").arg(reason));
            },
            Qt::QueuedConnection);
        connect(snapCoveWorkerThread_, &QThread::finished, snapCoveWorker_, &QObject::deleteLater);
        snapCoveWorkerThread_->start();
    }
    snapCoveWheelDirectionHint_->store(0, std::memory_order_relaxed);
    snapCoveManualRestartPending_.store(false, std::memory_order_relaxed);
    const quint64 generation =
        snapCoveManualWorkerGeneration_.fetch_add(1, std::memory_order_acq_rel) + 1;
    snapCoveManualWorkerReady_ = false;
    snapCoveManualWorkerReadyClock_.restart();
    snapCoveManualWorkerResults_ = 0;
    snapCoveWorkerWidth_ = snapCoveStitcher_->width();
    snapCoveWorkerHeight_ = snapCoveStitcher_->height();
    snapCoveWorkerFrameCount_ = snapCoveStitcher_->frameCount();
    snapCoveManualWorkerActive_.store(true, std::memory_order_release);
    const bool toolbarHidden = snapCovePrepareManualCaptureControls();
    if (toolbarHidden)
    {
        snapCoveSetHint(snapCoveText(QStringLiteral("longshot.hint.manualToolbarHidden"),
                                     QStringLiteral("采集期间已隐藏工具条，按 Esc 全局停止")));
    }
    if (snapCoveWorker_)
    {
        if (snapCoveWorkerState_)
        {
            snapCoveWorkerState_->paused.store(false, std::memory_order_release);
        }
        SnapCoveLongShotRequest request = snapCoveRequest_;
#if defined(Q_OS_LINUX)
        if (snapCoveBar_ && snapCoveBar_->isVisible())
        {
            const quintptr barHandle = quintptr(snapCoveBar_->winId());
            const QRect barRect = x11::clientRect(barHandle);
            if (!barRect.isEmpty() && barRect.intersects(request.selectionPhysical))
            {
                request.captureBarHandle = barHandle;
            }
        }
#elif defined(Q_OS_MACOS)
        if (snapCoveBar_ && snapCoveBar_->isVisible())
        {
            const quintptr barHandle =
                mac::windowNumberForNativeView(quintptr(snapCoveBar_->winId()));
            const QRect barRect = mac::clientRect(barHandle);
            if (!barRect.isEmpty() && barRect.intersects(request.selectionPhysical))
            {
                request.captureBarHandle = barHandle;
            }
        }
#endif
        const QVector<QRect> exclusions = snapCoveSessionExclusionRects_;
        const std::shared_ptr<std::atomic<int>> directionHint = snapCoveWheelDirectionHint_;
        const std::shared_ptr<SnapCoveLongShotStitcher> stitcher = snapCoveStitcher_;
        SnapCoveLongShotCaptureWorker* worker = snapCoveWorker_;
        QMetaObject::invokeMethod(
            worker, [worker, generation, request, exclusions, directionHint, stitcher]
            { worker->snapCoveStart(generation, request, exclusions, directionHint, stitcher); },
            Qt::QueuedConnection);
    }
    else
    {
        snapCoveManualWorkerActive_.store(false, std::memory_order_release);
        snapCoveManualWorkerReady_ = false;
    }
    SNAPCOVE_LOG_INFO(logcategory::Capture,
                      QStringLiteral("长截图手动模式已切换为后台连续抓帧管线"));
}

bool SnapCoveLongShotService::snapCoveStopManualWorker()
{
    snapCoveManualWorkerActive_.store(false, std::memory_order_release);
    snapCoveManualWorkerReady_ = false;
    snapCoveManualWorkerReadyClock_.invalidate();
    const quint64 generation = snapCoveManualWorkerGeneration_.load(std::memory_order_acquire);
    std::shared_ptr<SnapCoveLongShotWorkerState> state = std::move(snapCoveWorkerState_);
    if (state)
    {
        state->stopGeneration.store(generation, std::memory_order_release);
        state->running.store(false, std::memory_order_release);
        state->paused.store(false, std::memory_order_release);
        state->alive.store(false, std::memory_order_release);
    }
    QThread* thread = snapCoveWorkerThread_;
    snapCoveWorkerThread_ = nullptr;
    snapCoveWorker_ = nullptr;

    bool stoppedCleanly = true;
    if (thread)
    {
        thread->quit();
        if (!thread->wait(2000))
        {
            stoppedCleanly = false;
            snapCoveManualWorkerDetached_ = true;
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("长截图 worker 线程未在 2 秒内退出，已脱离并"
                                             "延迟释放（不会再访问服务状态）"));
            thread->setParent(nullptr);
            QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
        }
        else
        {
            thread->deleteLater();
        }
    }
    snapCoveWheelDirectionHint_->store(0, std::memory_order_relaxed);
    snapCoveRestoreManualCaptureControls();
    return stoppedCleanly;
}

bool SnapCoveLongShotService::snapCoveRestartManualWorker()
{
    if (!snapCoveActive_ || snapCoveFinishing_ || snapCoveRequest_.autoScroll)
    {
        return false;
    }
    if (snapCoveManualWorkerDetached_)
    {
        SNAPCOVE_LOG_WARN(logcategory::Capture,
                          QStringLiteral("上一轮长截图抓帧线程未能退出，停止本轮采集"));
        snapCoveSetHint(snapCoveText(QStringLiteral("longshot.hint.captureFailed"),
                                     QStringLiteral("上一轮采集线程未退出，已停止")));
        snapCoveRunning_ = false;
        snapCoveStopLoop();
        return false;
    }
    if (++snapCoveManualWorkerRestartCount_ > 5)
    {
        SNAPCOVE_LOG_WARN(logcategory::Capture,
                          QStringLiteral("长截图手动抓帧线程连续重启失败，停止本轮采集"));
        snapCoveSetHint(snapCoveText(QStringLiteral("longshot.hint.captureFailed"),
                                     QStringLiteral("采集线程反复中断，已停止")));
        snapCoveStopLoop();
        return false;
    }
    if (!snapCoveStopManualWorker())
    {
        SNAPCOVE_LOG_WARN(logcategory::Capture,
                          QStringLiteral("长截图抓帧线程无法在超时内停止，放弃重启"));
        snapCoveRunning_ = false;
        snapCoveStopLoop();
        return false;
    }
    snapCoveStartManualWorker();
    if (!snapCoveManualWorkerActive_.load(std::memory_order_acquire))
    {
        return false;
    }
    snapCoveRunning_ = true;
    if (snapCoveBar_)
    {
        snapCoveBar_->setRunning(true);
    }
    return true;
}

void SnapCoveLongShotService::snapCoveHandleWorkerResult(int status, int displacement, double score,
                                                         int width, int height, int frameCount,
                                                         const QString& detail)
{
    Q_UNUSED(displacement)
    Q_UNUSED(score)
    Q_UNUSED(detail)
    if (!snapCoveActive_ || snapCoveFinishing_)
    {
        return;
    }
    snapCoveWorkerWidth_ = width;
    snapCoveWorkerHeight_ = height;
    snapCoveWorkerFrameCount_ = frameCount;
    snapCoveManualWorkerReady_ = true;
    if (++snapCoveManualWorkerResults_ >= 3)
    {
        snapCoveManualWorkerRestartCount_ = 0;
    }
    if (snapCoveBar_)
    {
        const int appendedStatus = int(SnapCoveLongShotAppendResult::Status::Appended);
        const bool urgent = status != appendedStatus;
        if (urgent || !snapCoveWorkerUiClock_.isValid() || snapCoveWorkerUiClock_.elapsed() >= 100)
        {
            snapCoveWorkerUiClock_.restart();
            snapCoveBar_->setProgress(width, height, frameCount);
        }
    }
    const int appendedStatus = int(SnapCoveLongShotAppendResult::Status::Appended);
    if (status == appendedStatus && frameCount > 0)
    {
        snapCoveConsecutiveFailures_ = 0;
        snapCoveConsecutiveIdle_ = 0;
    }
}

void SnapCoveLongShotService::snapCoveHandleWorkerCaptureError(const QString& error)
{
    if (!snapCoveActive_ || snapCoveFinishing_)
    {
        return;
    }
    SNAPCOVE_LOG_WARN(logcategory::Capture, QStringLiteral("长截图后台采集失败: %1").arg(error));
}

void SnapCoveLongShotService::snapCoveFinish(SnapCoveLongShotAction action)
{
    if (!snapCoveActive_ || snapCoveFinishing_)
    {
        return;
    }
    snapCoveFinishing_ = true;
    snapCoveRunning_ = false;
    const bool workerStopped = snapCoveStopManualWorker();
    snapCoveTeardownLoop();

    SnapCoveLongShotResult result;
    result.action = action;
    result.frameCount = workerStopped && snapCoveStitcher_ ? snapCoveStitcher_->frameCount() : 0;

    if (!workerStopped)
    {
        result.action = SnapCoveLongShotAction::Cancel;
        result.error = QStringLiteral("长截图采集线程未能在超时内停止");
        SNAPCOVE_LOG_WARN(logcategory::Capture, result.error);
        action = SnapCoveLongShotAction::Cancel;
    }

    if (action != SnapCoveLongShotAction::Cancel)
    {
        const bool horizontal = snapCoveStitcher_->isHorizontal();
        result.pixelSize =
            SnapCoveLongShotEncoder::snapCoveOutputSize(*snapCoveStitcher_, horizontal);
        result.superLong = SnapCoveLongShotEncoder::snapCoveIsSuperLong(result.pixelSize.width(),
                                                                        result.pixelSize.height());

        if (!snapCoveStitcher_->isEmpty())
        {
            std::shared_ptr<SnapCoveLongShotStitcher> stitcher = snapCoveStitcher_;
            result.exportToFile = [stitcher, horizontal](const QString& path, QString* error)
            {
                SnapCoveLongShotEncoder::Format format = SnapCoveLongShotEncoder::Format::Png;
                if (!SnapCoveLongShotEncoder::snapCoveFormatForPath(path, &format))
                {
                    if (error)
                    {
                        *error = QStringLiteral("无法从文件名判断图片格式：%1").arg(path);
                    }
                    return false;
                }
                return SnapCoveLongShotEncoder::snapCoveEncodeToFile(*stitcher, path, format, 92,
                                                                     horizontal, error);
            };
        }

        if (result.superLong)
        {
            SNAPCOVE_LOG_INFO(logcategory::Capture,
                              QStringLiteral("长截图进入超长模式: 尺寸=%1x%2，仅支持保存文件")
                                  .arg(result.pixelSize.width())
                                  .arg(result.pixelSize.height()));
            if (action == SnapCoveLongShotAction::Copy || action == SnapCoveLongShotAction::Edit)
            {
                result.error = snapCoveText(QStringLiteral("longshot.error.superLong"),
                                            QStringLiteral("长图超过 29000 像素，只能保存为文件"));
                result.action = SnapCoveLongShotAction::Save;
            }
        }
        else
        {
            QString stitchError;
            result.image = snapCoveStitcher_->image(&stitchError);
            if (result.image.isNull())
            {
                result.error = stitchError;
                result.action = SnapCoveLongShotAction::Cancel;
                SNAPCOVE_LOG_WARN(logcategory::Capture,
                                  QStringLiteral("长截图导出失败: %1").arg(stitchError));
            }
        }
    }

    SNAPCOVE_LOG_INFO(logcategory::Capture,
                      QStringLiteral("长截图结束: action=%1 尺寸=%2x%3 帧=%4 超长=%5 error=%6")
                          .arg(int(result.action))
                          .arg(result.pixelSize.width())
                          .arg(result.pixelSize.height())
                          .arg(result.frameCount)
                          .arg(result.superLong)
                          .arg(result.error));

    snapCoveStitcher_ = std::make_shared<SnapCoveLongShotStitcher>();

    snapCoveCloseWindows();
    snapCoveActive_ = false;
    snapCoveFinishing_ = false;
    snapCoveScrollTarget_ = 0;

    SnapCoveLongShotCallback callback = std::move(snapCoveCallback_);
    snapCoveCallback_ = nullptr;
    if (callback)
    {
        callback(result);
    }
}

}
