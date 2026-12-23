// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 摄像头采集实现

#include <snapcove/SnapCoveCameraCapture.h>

#include <QDateTime>
#include <QDebug>
#include <QImage>
#include <QMutex>
#include <QVector>

#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <mutex>
#include <thread>
#include <vector>

#if defined(Q_OS_WIN)
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <windows.h>
#elif defined(Q_OS_LINUX)
#include <QCamera>
#include <QCameraDevice>
#include <QCameraFormat>
#include <QDateTime>
#include <QEventLoop>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QMetaObject>
#include <QVideoFrame>
#include <QVideoSink>
#elif defined(Q_OS_MACOS)
#include <snapcove/SnapCoveMacSupport.h>
#endif

namespace snapcove
{

#if defined(Q_OS_WIN)

namespace
{

void snapCoveMfSafeRelease(IUnknown** pointer)
{
    if (*pointer)
    {
        (*pointer)->Release();
        *pointer = nullptr;
    }
}

void snapCoveForceOpaque(QImage* image)
{
    for (int y = 0; y < image->height(); ++y)
    {
        auto* pixels = reinterpret_cast<quint32*>(image->scanLine(y));
        for (int x = 0; x < image->width(); ++x)
        {
            pixels[x] |= 0xFF000000u;
        }
    }
}

}

class SnapCoveCameraCapture::Impl
{
  public:
    static bool enumDevices(QStringList* names, QString* error)
    {
        if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_NOSOCKET)))
        {
            if (error)
            {
                *error = QStringLiteral("Media Foundation 初始化失败");
            }
            return false;
        }
        IMFAttributes* attributes = nullptr;
        QStringList result;
        if (SUCCEEDED(MFCreateAttributes(&attributes, 1)) &&
            SUCCEEDED(attributes->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
                                          MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID)))
        {
            IMFActivate** devices = nullptr;
            UINT32 count = 0;
            if (SUCCEEDED(MFEnumDeviceSources(attributes, &devices, &count)))
            {
                const UINT32 limit = count > 2 ? 2 : count;
                for (UINT32 i = 0; i < count; ++i)
                {
                    if (devices[i] && i < limit)
                    {
                        WCHAR* name = nullptr;
                        UINT32 nameLength = 0;
                        if (SUCCEEDED(devices[i]->GetAllocatedString(
                                MF_DEVSOURCE_ATTRIBUTE_FRIENDLY_NAME, &name, &nameLength)))
                        {
                            result.append(QString::fromWCharArray(name, int(nameLength)));
                            CoTaskMemFree(name);
                        }
                        else
                        {
                            result.append(QStringLiteral("Camera %1").arg(i + 1));
                        }
                    }
                    if (devices[i])
                    {
                        devices[i]->Release();
                    }
                }
                CoTaskMemFree(devices);
            }
        }
        snapCoveMfSafeRelease(reinterpret_cast<IUnknown**>(&attributes));
        MFShutdown();
        if (result.isEmpty() && error)
        {
            *error = QStringLiteral("No camera device detected");
        }
        *names = result;
        return true;
    }

    bool start(int deviceIndex, const QSize& frameSize, QSize* actualSize, QString* error)
    {
        stop();
        {
            QMutexLocker locker(&snapCoveFrameMutex_);
            snapCoveLatestFrame_ = QImage();
            snapCoveLatestTimestampMs_ = 0;
        }
        {
            std::lock_guard<std::mutex> lock(snapCoveStartMutex_);
            snapCoveStartDone_ = false;
            snapCoveStartOk_ = false;
            snapCoveStartError_.clear();
            snapCoveStartSize_ = QSize();
        }
        snapCoveRequestedDeviceIndex_ = deviceIndex;
        snapCoveRequestedFrameSize_ = frameSize;
        snapCoveConsecutiveReadFailures_ = 0;
        snapCoveStopping_.store(false);
        snapCoveThread_ = std::thread(&Impl::captureLoop, this);

        std::unique_lock<std::mutex> lock(snapCoveStartMutex_);
        const bool ready = snapCoveStartCv_.wait_for(lock, std::chrono::seconds(8),
                                                     [this] { return snapCoveStartDone_; });
        if (!ready)
        {
            lock.unlock();
            snapCoveStopping_.store(true);
            if (snapCoveThread_.joinable())
            {
                snapCoveThread_.join();
            }
            if (error)
            {
                *error = QStringLiteral("摄像头初始化超时");
            }
            return false;
        }
        const bool ok = snapCoveStartOk_;
        const QString startError = snapCoveStartError_;
        const QSize startSize = snapCoveStartSize_;
        lock.unlock();
        if (!ok)
        {
            snapCoveStopping_.store(true);
            if (snapCoveThread_.joinable())
            {
                snapCoveThread_.join();
            }
            if (error)
            {
                *error = startError.isEmpty() ? QStringLiteral("摄像头不可用") : startError;
            }
            return false;
        }
        if (actualSize)
        {
            *actualSize = startSize;
        }
        return true;
    }

    bool initialize(int deviceIndex, const QSize& frameSize, QString* error)
    {
        snapCoveFrameSize_ = QSize();
        snapCoveStride_ = 0;
        if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_NOSOCKET)))
        {
            if (error)
            {
                *error = QStringLiteral("Media Foundation 初始化失败");
            }
            return false;
        }
        snapCoveMfStarted_ = true;

        IMFAttributes* attributes = nullptr;
        if (FAILED(MFCreateAttributes(&attributes, 1)) ||
            FAILED(attributes->SetGUID(MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE,
                                       MF_DEVSOURCE_ATTRIBUTE_SOURCE_TYPE_VIDCAP_GUID)) ||
            FAILED(MFEnumDeviceSources(attributes, &snapCoveDevices_, &snapCoveDeviceCount_)) ||
            snapCoveDeviceCount_ == 0)
        {
            snapCoveMfSafeRelease(reinterpret_cast<IUnknown**>(&attributes));
            shutdownReader();
            if (error)
            {
                *error = QStringLiteral("No camera device detected");
            }
            return false;
        }
        snapCoveMfSafeRelease(reinterpret_cast<IUnknown**>(&attributes));

        QString lastError;
        const auto openDevice = [&](int index) -> bool
        {
            lastError.clear();
            snapCoveFrameSize_ = QSize();
            snapCoveStride_ = 0;

            IMFMediaSource* source = nullptr;
            if (FAILED(snapCoveDevices_[UINT(index)]->ActivateObject(
                    IID_IMFMediaSource, reinterpret_cast<void**>(&source))))
            {
                lastError = QStringLiteral("摄像头设备激活失败");
                return false;
            }

            IMFAttributes* readerAttributes = nullptr;
            if (SUCCEEDED(MFCreateAttributes(&readerAttributes, 1)) &&
                FAILED(readerAttributes->SetUINT32(MF_SOURCE_READER_ENABLE_VIDEO_PROCESSING, TRUE)))
            {
                snapCoveMfSafeRelease(reinterpret_cast<IUnknown**>(&readerAttributes));
            }
            HRESULT readerResult =
                MFCreateSourceReaderFromMediaSource(source, readerAttributes, &snapCoveReader_);
            snapCoveMfSafeRelease(reinterpret_cast<IUnknown**>(&readerAttributes));
            snapCoveMfSafeRelease(reinterpret_cast<IUnknown**>(&source));
            if (FAILED(readerResult) || !snapCoveReader_)
            {
                lastError = QStringLiteral("Source Reader 创建失败 (0x%1)")
                                .arg(quint32(readerResult), 8, 16, QLatin1Char('0'));
                return false;
            }

            QSize nativeSize;
            IMFMediaType* nativeType = nullptr;
            if (SUCCEEDED(snapCoveReader_->GetNativeMediaType(
                    DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), 0, &nativeType)) &&
                nativeType)
            {
                UINT32 width = 0;
                UINT32 height = 0;
                if (SUCCEEDED(MFGetAttributeSize(nativeType, MF_MT_FRAME_SIZE, &width, &height)))
                {
                    nativeSize = QSize(int(width), int(height));
                }
                snapCoveMfSafeRelease(reinterpret_cast<IUnknown**>(&nativeType));
            }

            const auto tryFormat = [&](const QSize& size) -> HRESULT
            {
                IMFMediaType* type = nullptr;
                HRESULT result = E_FAIL;
                if (SUCCEEDED(MFCreateMediaType(&type)) &&
                    SUCCEEDED(type->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video)) &&
                    SUCCEEDED(type->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_RGB32)))
                {
                    type->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
                    if (size.isValid() && !size.isEmpty())
                    {
                        MFSetAttributeSize(type, MF_MT_FRAME_SIZE, UINT32(size.width()),
                                           UINT32(size.height()));
                    }
                    result = snapCoveReader_->SetCurrentMediaType(
                        DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), nullptr, type);
                }
                snapCoveMfSafeRelease(reinterpret_cast<IUnknown**>(&type));
                return result;
            };

            HRESULT mediaTypeResult = E_FAIL;
            if (frameSize.isValid() && !frameSize.isEmpty())
            {
                mediaTypeResult = tryFormat(frameSize);
            }
            if (FAILED(mediaTypeResult) && nativeSize.isValid() && !nativeSize.isEmpty())
            {
                mediaTypeResult = tryFormat(nativeSize);
            }
            if (FAILED(mediaTypeResult))
            {
                mediaTypeResult = tryFormat(QSize());
            }
            if (FAILED(mediaTypeResult))
            {
                lastError = QStringLiteral("摄像头媒体类型设置失败 (0x%1)")
                                .arg(quint32(mediaTypeResult), 8, 16, QLatin1Char('0'));
                releaseReader();
                return false;
            }

            IMFMediaType* current = nullptr;
            if (SUCCEEDED(snapCoveReader_->GetCurrentMediaType(
                    DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), &current)))
            {
                UINT32 width = 0;
                UINT32 height = 0;
                if (SUCCEEDED(MFGetAttributeSize(current, MF_MT_FRAME_SIZE, &width, &height)))
                {
                    snapCoveFrameSize_ = QSize(int(width), int(height));
                }
                UINT32 stride = 0;
                if (SUCCEEDED(current->GetUINT32(MF_MT_DEFAULT_STRIDE, &stride)))
                {
                    snapCoveStride_ = int(static_cast<qint32>(stride));
                }
                snapCoveMfSafeRelease(reinterpret_cast<IUnknown**>(&current));
            }
            if (snapCoveFrameSize_.isEmpty())
            {
                lastError = QStringLiteral("无法读取摄像头帧尺寸");
                releaseReader();
                return false;
            }
            return true;
        };

        QVector<int> candidates;
        if (deviceIndex >= 0 && deviceIndex < int(snapCoveDeviceCount_))
        {
            candidates.append(deviceIndex);
        }
        for (UINT32 index = 0; index < snapCoveDeviceCount_; ++index)
        {
            if (int(index) != deviceIndex)
            {
                candidates.append(int(index));
            }
        }
        for (int candidate : candidates)
        {
            if (openDevice(candidate))
            {
                return true;
            }
        }
        releaseReader();
        shutdownReader();
        if (error)
        {
            *error = lastError.isEmpty() ? QStringLiteral("摄像头不可用") : lastError;
        }
        return false;
    }

    void stop()
    {
        snapCoveStopping_.store(true);
        if (snapCoveReader_)
        {
            snapCoveReader_->Flush(DWORD(MF_SOURCE_READER_ALL_STREAMS));
        }
        if (snapCoveThread_.joinable())
        {
            snapCoveThread_.join();
        }
        shutdownReader();
    }

    void captureLoop()
    {
        HRESULT comResult = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (comResult == RPC_E_CHANGED_MODE)
        {
            comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        }
        const bool comInitialized = SUCCEEDED(comResult);
        bool setupOk = false;
        QString setupError;
        if (comInitialized)
        {
            setupOk =
                initialize(snapCoveRequestedDeviceIndex_, snapCoveRequestedFrameSize_, &setupError);
        }
        else
        {
            setupError = QStringLiteral("COM 初始化失败");
        }
        {
            std::lock_guard<std::mutex> lock(snapCoveStartMutex_);
            snapCoveStartDone_ = true;
            snapCoveStartOk_ = setupOk;
            snapCoveStartError_ = setupError;
            snapCoveStartSize_ = setupOk ? snapCoveFrameSize_ : QSize();
        }
        snapCoveStartCv_.notify_all();
        if (!setupOk)
        {
            if (comInitialized)
            {
                CoUninitialize();
            }
            return;
        }

        qint64 lastFrameMs = 0;
        while (!snapCoveStopping_.load())
        {
            if (!snapCoveReader_)
            {
                break;
            }
            IMFSample* sample = nullptr;
            DWORD streamFlags = 0;
            HRESULT hr = snapCoveReader_->ReadSample(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), 0,
                                                     nullptr, &streamFlags, nullptr, &sample);
            if (FAILED(hr))
            {
                ++snapCoveConsecutiveReadFailures_;
                if (snapCoveConsecutiveReadFailures_ >= snapCoveMaxConsecutiveReadFailures_)
                {
                    qWarning() << "SnapCoveCameraCapture: ReadSample 连续失败"
                               << snapCoveConsecutiveReadFailures_ << "次，退出采集循环";
                    snapCoveStopping_.store(true);
                    break;
                }
                Sleep(30);
                continue;
            }
            snapCoveConsecutiveReadFailures_ = 0;
            bool producedFrame = false;
            if (sample)
            {
                IMFMediaBuffer* buffer = nullptr;
                if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer)))
                {
                    BYTE* data = nullptr;
                    DWORD length = 0;
                    if (SUCCEEDED(buffer->Lock(&data, nullptr, &length)))
                    {
                        const int bytesPerRow = snapCoveFrameSize_.width() * 4;
                        QImage frame(snapCoveFrameSize_, QImage::Format_ARGB32_Premultiplied);
                        const qint64 stride64 = snapCoveStride_;
                        const qint64 absStride64 = stride64 < 0 ? -stride64 : stride64;
                        const bool strideUsable = absStride64 >= bytesPerRow &&
                                                  absStride64 <= std::numeric_limits<int>::max();
                        const int rowStride = strideUsable ? int(absStride64) : bytesPerRow;
                        const bool bottomUp = strideUsable && snapCoveStride_ < 0;
                        const size_t expected =
                            size_t(rowStride) * size_t(snapCoveFrameSize_.height());
                        if (!frame.isNull() && bytesPerRow > 0 && length >= expected)
                        {
                            for (int y = 0; y < snapCoveFrameSize_.height(); ++y)
                            {
                                const int sourceY =
                                    bottomUp ? snapCoveFrameSize_.height() - 1 - y : y;
                                std::memcpy(frame.scanLine(y),
                                            data + size_t(sourceY) * size_t(rowStride),
                                            size_t(bytesPerRow));
                            }
                            snapCoveForceOpaque(&frame);
                            QMutexLocker locker(&snapCoveFrameMutex_);
                            snapCoveLatestFrame_ = frame;
                            snapCoveLatestTimestampMs_ = QDateTime::currentMSecsSinceEpoch();
                            producedFrame = true;
                        }
                        buffer->Unlock();
                    }
                    snapCoveMfSafeRelease(reinterpret_cast<IUnknown**>(&buffer));
                }
                snapCoveMfSafeRelease(reinterpret_cast<IUnknown**>(&sample));
            }
            if (producedFrame)
            {
                const qint64 now = QDateTime::currentMSecsSinceEpoch();
                if (lastFrameMs != 0 && now - lastFrameMs < 33)
                {
                    Sleep(DWORD(33 - (now - lastFrameMs)));
                }
                lastFrameMs = QDateTime::currentMSecsSinceEpoch();
            }
            else
            {
                Sleep(33);
            }
        }
        shutdownReader();
        if (comInitialized)
        {
            CoUninitialize();
        }
    }

    bool isRunning() const
    {
        return snapCoveThread_.joinable() && !snapCoveStopping_.load();
    }

    bool latestFrame(QImage* frame, qint64* timestampMs) const
    {
        QMutexLocker locker(&snapCoveFrameMutex_);
        if (snapCoveLatestFrame_.isNull())
        {
            return false;
        }
        if (frame)
        {
            *frame = snapCoveLatestFrame_;
        }
        if (timestampMs)
        {
            *timestampMs = snapCoveLatestTimestampMs_;
        }
        return true;
    }

    void releaseReader()
    {
        if (snapCoveReader_)
        {
            snapCoveReader_->Flush(DWORD(MF_SOURCE_READER_ALL_STREAMS));
        }
        snapCoveMfSafeRelease(reinterpret_cast<IUnknown**>(&snapCoveReader_));
    }

    void shutdownReader()
    {
        releaseReader();
        freeDevices();
        if (snapCoveMfStarted_)
        {
            MFShutdown();
            snapCoveMfStarted_ = false;
        }
    }

    void freeDevices()
    {
        for (UINT32 i = 0; i < snapCoveDeviceCount_; ++i)
        {
            snapCoveDevices_[i]->Release();
        }
        if (snapCoveDevices_)
        {
            CoTaskMemFree(snapCoveDevices_);
            snapCoveDevices_ = nullptr;
        }
        snapCoveDeviceCount_ = 0;
    }

    IMFSourceReader* snapCoveReader_ = nullptr;
    IMFActivate** snapCoveDevices_ = nullptr;
    UINT32 snapCoveDeviceCount_ = 0;
    bool snapCoveMfStarted_ = false;
    QSize snapCoveFrameSize_;
    int snapCoveStride_ = 0;
    std::thread snapCoveThread_;
    std::atomic_bool snapCoveStopping_{false};
    std::mutex snapCoveStartMutex_;
    std::condition_variable snapCoveStartCv_;
    bool snapCoveStartDone_ = false;
    bool snapCoveStartOk_ = false;
    QString snapCoveStartError_;
    QSize snapCoveStartSize_;
    int snapCoveRequestedDeviceIndex_ = 0;
    QSize snapCoveRequestedFrameSize_;
    mutable QMutex snapCoveFrameMutex_;
    QImage snapCoveLatestFrame_;
    qint64 snapCoveLatestTimestampMs_ = 0;
    static constexpr int snapCoveMaxConsecutiveReadFailures_ = 100;
    int snapCoveConsecutiveReadFailures_ = 0;
};

QStringList SnapCoveCameraCapture::listDevices(QString* error)
{
    QStringList names;
    Impl::enumDevices(&names, error);
    return names;
}

SnapCoveCameraCapture::SnapCoveCameraCapture() : snapCoveImpl_(new Impl) {}

SnapCoveCameraCapture::~SnapCoveCameraCapture()
{
    stop();
}

bool SnapCoveCameraCapture::start(int deviceIndex, const QSize& frameSize, QSize* actualSize,
                                  QString* error)
{
    return snapCoveImpl_->start(deviceIndex, frameSize, actualSize, error);
}

void SnapCoveCameraCapture::stop()
{
    snapCoveImpl_->stop();
}

bool SnapCoveCameraCapture::isRunning() const
{
    return snapCoveImpl_->isRunning();
}

bool SnapCoveCameraCapture::latestFrame(QImage* frame, qint64* timestampMs) const
{
    return snapCoveImpl_->latestFrame(frame, timestampMs);
}

#elif defined(Q_OS_LINUX)

class SnapCoveCameraCapture::Impl
{
  public:
    ~Impl()
    {
        stop();
    }

    static bool enumDevices(QStringList* names, QString* error)
    {
        const QList<QCameraDevice> devices = QMediaDevices::videoInputs();
        QStringList result;
        const int limit = devices.size() > 2 ? 2 : devices.size();
        for (int i = 0; i < limit; ++i)
        {
            const QString name = devices.at(i).description().trimmed();
            result.append(name.isEmpty() ? QStringLiteral("Camera %1").arg(i + 1) : name);
        }
        if (names)
        {
            *names = result;
        }
        if (result.isEmpty())
        {
            if (error)
            {
                *error = QStringLiteral("No camera device detected");
            }
            return false;
        }
        return true;
    }

    bool start(int deviceIndex, const QSize& frameSize, QSize* actualSize, QString* error)
    {
        stop();
        snapCoveStopping_.store(false);
        snapCoveRequestedDeviceIndex_ = deviceIndex;
        snapCoveRequestedFrameSize_ = frameSize;
        {
            std::lock_guard<std::mutex> lock(snapCoveStartMutex_);
            snapCoveStartDone_ = false;
            snapCoveStartOk_ = false;
            snapCoveStartError_.clear();
            snapCoveStartSize_ = QSize();
        }
        {
            QMutexLocker locker(&snapCoveFrameMutex_);
            snapCoveLatestFrame_ = QImage();
            snapCoveLatestTimestampMs_ = 0;
        }
        snapCoveThread_ = std::thread([this] { captureLoop(); });

        std::unique_lock<std::mutex> lock(snapCoveStartMutex_);
        const bool ready = snapCoveStartCv_.wait_for(lock, std::chrono::seconds(8),
                                                     [this] { return snapCoveStartDone_; });
        if (!ready)
        {
            lock.unlock();
            snapCoveFail(QStringLiteral("摄像头初始化超时"));
            if (error)
            {
                *error = QStringLiteral("摄像头初始化超时");
            }
            return false;
        }
        if (!snapCoveStartOk_)
        {
            const QString message = snapCoveStartError_.isEmpty() ? QStringLiteral("摄像头不可用")
                                                                  : snapCoveStartError_;
            lock.unlock();
            if (snapCoveThread_.joinable())
            {
                snapCoveThread_.join();
            }
            if (error)
            {
                *error = message;
            }
            return false;
        }
        if (actualSize)
        {
            *actualSize = snapCoveStartSize_;
        }
        return true;
    }

    void stop()
    {
        snapCoveStopping_.store(true);
        {
            QMutexLocker locker(&snapCoveLoopMutex_);
            if (snapCoveLoop_)
            {
                QEventLoop* loop = snapCoveLoop_;
                QMetaObject::invokeMethod(loop, [loop] { loop->quit(); }, Qt::QueuedConnection);
            }
        }
        if (snapCoveThread_.joinable())
        {
            snapCoveThread_.join();
        }
    }

    bool isRunning() const
    {
        return snapCoveThread_.joinable() && !snapCoveStopping_.load();
    }

    bool latestFrame(QImage* frame, qint64* timestampMs) const
    {
        QMutexLocker locker(&snapCoveFrameMutex_);
        if (snapCoveLatestFrame_.isNull())
        {
            return false;
        }
        if (frame)
        {
            *frame = snapCoveLatestFrame_;
        }
        if (timestampMs)
        {
            *timestampMs = snapCoveLatestTimestampMs_;
        }
        return true;
    }

  private:
    void snapCoveFail(const QString& message)
    {
        std::lock_guard<std::mutex> lock(snapCoveStartMutex_);
        snapCoveStartDone_ = true;
        snapCoveStartOk_ = false;
        snapCoveStartError_ = message;
        snapCoveStartCv_.notify_all();
    }

    void snapCoveCompleteStart(const QSize& size)
    {
        std::lock_guard<std::mutex> lock(snapCoveStartMutex_);
        snapCoveStartDone_ = true;
        snapCoveStartOk_ = true;
        snapCoveStartSize_ = size;
        snapCoveStartCv_.notify_all();
    }

    static QImage snapCoveFrameToImage(const QVideoFrame& frame)
    {
        QImage image = frame.toImage();
        if (image.isNull())
        {
            return {};
        }
        if (image.format() != QImage::Format_ARGB32_Premultiplied)
        {
            image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        }
        if (image.isNull())
        {
            return {};
        }
        for (int y = 0; y < image.height(); ++y)
        {
            auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x)
            {
                line[x] |= 0xFF000000u;
            }
        }
        return image;
    }

    void captureLoop()
    {
        const QList<QCameraDevice> devices = QMediaDevices::videoInputs();
        if (devices.isEmpty())
        {
            snapCoveFail(QStringLiteral("No camera device detected"));
            return;
        }
        int index = snapCoveRequestedDeviceIndex_;
        if (index < 0 || index >= devices.size())
        {
            index = 0;
        }
        const QCameraDevice device = devices.at(index);

        QCamera camera(device);
        QMediaCaptureSession session;
        QVideoSink sink;
        session.setCamera(&camera);
        session.setVideoSink(&sink);

        if (snapCoveRequestedFrameSize_.isValid())
        {
            QCameraFormat best;
            qint64 bestScore = std::numeric_limits<qint64>::max();
            const QList<QCameraFormat> formats = device.videoFormats();
            for (const QCameraFormat& format : formats)
            {
                const QSize resolution = format.resolution();
                if (!resolution.isValid())
                {
                    continue;
                }
                const qint64 dx = resolution.width() - snapCoveRequestedFrameSize_.width();
                const qint64 dy = resolution.height() - snapCoveRequestedFrameSize_.height();
                const qint64 score = dx * dx + dy * dy;
                if (score < bestScore)
                {
                    bestScore = score;
                    best = format;
                }
            }
            if (best.resolution().isValid())
            {
                camera.setCameraFormat(best);
            }
        }

        QEventLoop loop;
        {
            QMutexLocker locker(&snapCoveLoopMutex_);
            snapCoveLoop_ = &loop;
        }

        qint64 lastFrameMs = 0;
        QObject::connect(&sink, &QVideoSink::videoFrameChanged, &sink,
                         [this, &lastFrameMs](const QVideoFrame& videoFrame)
                         {
                             if (snapCoveStopping_.load())
                             {
                                 return;
                             }
                             const qint64 now = QDateTime::currentMSecsSinceEpoch();
                             if (lastFrameMs != 0 && now - lastFrameMs < 33)
                             {
                                 return;
                             }
                             QImage image = snapCoveFrameToImage(videoFrame);
                             if (image.isNull())
                             {
                                 return;
                             }
                             lastFrameMs = now;
                             const QSize size = image.size();
                             {
                                 QMutexLocker locker(&snapCoveFrameMutex_);
                                 snapCoveLatestFrame_ = std::move(image);
                                 snapCoveLatestTimestampMs_ = now;
                             }
                             snapCoveCompleteStart(size);
                         });
        QObject::connect(&camera, &QCamera::errorOccurred, &camera,
                         [this](QCamera::Error, const QString& errorString)
                         {
                             snapCoveFail(errorString.isEmpty() ? QStringLiteral("摄像头不可用")
                                                                : errorString);
                             snapCoveStopping_.store(true);
                             QMutexLocker locker(&snapCoveLoopMutex_);
                             if (snapCoveLoop_)
                             {
                                 snapCoveLoop_->quit();
                             }
                         });

        camera.start();
        if (!camera.isActive())
        {
            snapCoveFail(QStringLiteral("摄像头不可用"));
        }
        else
        {
            loop.exec();
        }
        camera.stop();
        {
            QMutexLocker locker(&snapCoveLoopMutex_);
            snapCoveLoop_ = nullptr;
        }
        snapCoveFail(QStringLiteral("摄像头不可用"));
    }

    std::thread snapCoveThread_;
    std::atomic_bool snapCoveStopping_{false};
    std::mutex snapCoveStartMutex_;
    std::condition_variable snapCoveStartCv_;
    bool snapCoveStartDone_ = false;
    bool snapCoveStartOk_ = false;
    QString snapCoveStartError_;
    QSize snapCoveStartSize_;
    int snapCoveRequestedDeviceIndex_ = 0;
    QSize snapCoveRequestedFrameSize_;
    mutable QMutex snapCoveFrameMutex_;
    QImage snapCoveLatestFrame_;
    qint64 snapCoveLatestTimestampMs_ = 0;
    QMutex snapCoveLoopMutex_;
    QEventLoop* snapCoveLoop_ = nullptr;
    bool snapCoveStartNotified_ = false;
};

QStringList SnapCoveCameraCapture::listDevices(QString* error)
{
    QStringList names;
    Impl::enumDevices(&names, error);
    return names;
}

SnapCoveCameraCapture::SnapCoveCameraCapture() : snapCoveImpl_(new Impl) {}

SnapCoveCameraCapture::~SnapCoveCameraCapture()
{
    stop();
}

bool SnapCoveCameraCapture::start(int deviceIndex, const QSize& frameSize, QSize* actualSize,
                                  QString* error)
{
    return snapCoveImpl_->start(deviceIndex, frameSize, actualSize, error);
}

void SnapCoveCameraCapture::stop()
{
    snapCoveImpl_->stop();
}

bool SnapCoveCameraCapture::isRunning() const
{
    return snapCoveImpl_->isRunning();
}

bool SnapCoveCameraCapture::latestFrame(QImage* frame, qint64* timestampMs) const
{
    return snapCoveImpl_->latestFrame(frame, timestampMs);
}

#elif defined(Q_OS_MACOS)

namespace
{

struct SnapCoveMacCameraBridge
{
    mutable QMutex mutex;
    QImage latestFrame;
    qint64 latestTimestampMs = 0;
    bool running = false;
    void (*frameHandler)(void*) = nullptr;

    void onFrame()
    {
        void (*handler)(void*) = nullptr;
        {
            QMutexLocker lock(&mutex);
            handler = frameHandler;
        }
        if (handler)
        {
            handler(this);
        }
    }
};

void snapCoveMacCameraTrampoline(void* context)
{
    if (!context)
    {
        return;
    }
    static_cast<SnapCoveMacCameraBridge*>(context)->onFrame();
}

}

class SnapCoveCameraCapture::Impl
{
  public:
    ~Impl()
    {
        stop();
    }

    bool start(int deviceIndex, const QSize& frameSize, QSize* actualSize, QString* error)
    {
        stop();
        {
            QMutexLocker lock(&snapCoveBridge_.mutex);
            snapCoveBridge_.latestFrame = QImage();
            snapCoveBridge_.latestTimestampMs = 0;
            snapCoveBridge_.frameHandler = &Impl::pullLatestFrame;
        }

        QSize actual;
        QString startError;
        if (!mac::cameraStart(deviceIndex, frameSize, &actual, &snapCoveBridge_,
                              &snapCoveMacCameraTrampoline, &startError))
        {
            QMutexLocker lock(&snapCoveBridge_.mutex);
            snapCoveBridge_.frameHandler = nullptr;
            if (error)
            {
                *error = startError.isEmpty() ? QStringLiteral("摄像头启动失败") : startError;
            }
            return false;
        }

        {
            QMutexLocker lock(&snapCoveBridge_.mutex);
            snapCoveBridge_.running = true;
        }
        if (actualSize)
        {
            *actualSize = actual;
        }
        if (error)
        {
            error->clear();
        }
        return true;
    }

    void stop()
    {
        bool wasRunning = false;
        {
            QMutexLocker lock(&snapCoveBridge_.mutex);
            wasRunning = snapCoveBridge_.running;
            snapCoveBridge_.running = false;
        }
        if (!wasRunning)
        {
            return;
        }
        mac::cameraStop(&snapCoveBridge_);
        QMutexLocker lock(&snapCoveBridge_.mutex);
        snapCoveBridge_.frameHandler = nullptr;
    }

    bool isRunning() const
    {
        QMutexLocker lock(&snapCoveBridge_.mutex);
        return snapCoveBridge_.running;
    }

    bool latestFrame(QImage* frame, qint64* timestampMs) const
    {
        QMutexLocker lock(&snapCoveBridge_.mutex);
        if (snapCoveBridge_.latestFrame.isNull())
        {
            return false;
        }
        if (frame)
        {
            *frame = snapCoveBridge_.latestFrame;
        }
        if (timestampMs)
        {
            *timestampMs = snapCoveBridge_.latestTimestampMs;
        }
        return true;
    }

    static void pullLatestFrame(void* context)
    {
        auto* bridge = static_cast<SnapCoveMacCameraBridge*>(context);
        if (!bridge)
        {
            return;
        }
        QImage frame;
        qint64 timestampMs = 0;
        if (!mac::cameraLatestFrame(bridge, &frame, &timestampMs))
        {
            return;
        }
        QMutexLocker lock(&bridge->mutex);
        bridge->latestFrame = frame;
        bridge->latestTimestampMs = timestampMs;
    }

  private:
    SnapCoveMacCameraBridge snapCoveBridge_;
};

QStringList SnapCoveCameraCapture::listDevices(QString* error)
{
    return mac::cameraDevices(error);
}

SnapCoveCameraCapture::SnapCoveCameraCapture() : snapCoveImpl_(new Impl) {}
SnapCoveCameraCapture::~SnapCoveCameraCapture()
{
    stop();
}

bool SnapCoveCameraCapture::start(int deviceIndex, const QSize& frameSize, QSize* actualSize,
                                  QString* error)
{
    return snapCoveImpl_->start(deviceIndex, frameSize, actualSize, error);
}

void SnapCoveCameraCapture::stop()
{
    snapCoveImpl_->stop();
}

bool SnapCoveCameraCapture::isRunning() const
{
    return snapCoveImpl_->isRunning();
}

bool SnapCoveCameraCapture::latestFrame(QImage* frame, qint64* timestampMs) const
{
    return snapCoveImpl_->latestFrame(frame, timestampMs);
}

#else

class SnapCoveCameraCapture::Impl
{
  public:
    bool isRunning() const
    {
        return false;
    }
};

QStringList SnapCoveCameraCapture::listDevices(QString*)
{
    return {};
}

SnapCoveCameraCapture::SnapCoveCameraCapture() = default;
SnapCoveCameraCapture::~SnapCoveCameraCapture() = default;

bool SnapCoveCameraCapture::start(int, const QSize&, QSize*, QString*)
{
    return false;
}

void SnapCoveCameraCapture::stop() {}
bool SnapCoveCameraCapture::isRunning() const
{
    return snapCoveImpl_->isRunning();
}
bool SnapCoveCameraCapture::latestFrame(QImage*, qint64*) const
{
    return false;
}

#endif

}
