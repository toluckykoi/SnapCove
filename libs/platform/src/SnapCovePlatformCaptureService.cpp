// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 平台捕获服务实现

#include <snapcove/SnapCovePlatformCaptureService.h>

#include <snapcove/SnapCoveCaptureCoordinator.h>
#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCoveScreenTopology.h>
#if defined(Q_OS_LINUX)
#include <snapcove/SnapCoveLinuxSession.h>
#include <snapcove/SnapCoveWaylandCaptureBackend.h>
#include <snapcove/SnapCoveX11CaptureBackend.h>
#elif defined(Q_OS_MACOS)
#include <snapcove/SnapCoveMacCaptureBackend.h>
#else
#include <snapcove/SnapCoveGdiCaptureBackend.h>
#include <snapcove/SnapCoveWgcCaptureBackend.h>
#endif

#include <QDateTime>
#include <QElapsedTimer>

#include <utility>

namespace snapcove
{

namespace
{

QString snapCoveCaptureBackendName()
{
#if defined(Q_OS_LINUX)
    return snapCoveIsWaylandSession() ? QStringLiteral("Wayland") : QStringLiteral("X11");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("ScreenCaptureKit");
#else
    return QStringLiteral("WGC");
#endif
}

}

SnapCovePlatformCaptureService::SnapCovePlatformCaptureService()
    : snapCoveCoordinator_(std::make_unique<SnapCoveCaptureCoordinator>())
{
#if defined(Q_OS_LINUX)
    snapCoveCoordinator_->addBackend(std::make_unique<SnapCoveWaylandCaptureBackend>());
    snapCoveCoordinator_->addBackend(std::make_unique<SnapCoveX11CaptureBackend>());
#elif defined(Q_OS_MACOS)

    snapCoveCoordinator_->addBackend(std::make_unique<SnapCoveMacCaptureBackend>());
#else
    snapCoveCoordinator_->addBackend(std::make_unique<SnapCoveWgcCaptureBackend>());
    snapCoveCoordinator_->addBackend(std::make_unique<SnapCoveGdiCaptureBackend>());
#endif
}

SnapCovePlatformCaptureService::~SnapCovePlatformCaptureService()
{
    if (snapCoveCoordinator_)
    {
        snapCoveCoordinator_->release();
    }
}

bool SnapCovePlatformCaptureService::initialize(QString* error)
{
    if (!snapCoveCoordinator_)
    {
        if (error)
        {
            *error = QStringLiteral("采集协调器不存在");
        }
        return false;
    }
    if (!snapCoveCoordinator_->initialize(error))
    {
        return false;
    }
    return refreshScreens(error);
}

QVector<SnapCoveScreenInfo> SnapCovePlatformCaptureService::screens() const
{
    QMutexLocker lock(&snapCoveScreensMutex_);
    return snapCoveScreens_;
}

bool SnapCovePlatformCaptureService::refreshScreens(QString* error)
{
    const QVector<SnapCoveScreenInfo> current = SnapCoveScreenTopology::currentScreens();
    if (current.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("没有检测到可用屏幕");
        }
        return false;
    }

    QVector<SnapCoveScreenInfo> previousScreens;
    {
        QMutexLocker lock(&snapCoveScreensMutex_);
        previousScreens = snapCoveScreens_;
    }
    bool topologyChanged = current.size() != previousScreens.size();
    if (!topologyChanged)
    {
        for (const SnapCoveScreenInfo& screen : current)
        {
            bool matched = false;
            for (const SnapCoveScreenInfo& previous : previousScreens)
            {
                if (previous.nativeHandle == screen.nativeHandle &&
                    previous.geometryPx == screen.geometryPx)
                {
                    matched = true;
                    break;
                }
            }
            if (!matched)
            {
                topologyChanged = true;
                break;
            }
        }
    }

    {
        QMutexLocker lock(&snapCoveScreensMutex_);
        snapCoveScreens_ = current;
    }
    if (topologyChanged && !previousScreens.isEmpty())
    {
        snapCoveCoordinator_->invalidate();
        SNAPCOVE_LOG_INFO(
            logcategory::Capture,
            QStringLiteral("屏幕拓扑变化，已重建 %1 会话").arg(snapCoveCaptureBackendName()));
    }
    SNAPCOVE_LOG_INFO(logcategory::Capture,
                      QStringLiteral("屏幕拓扑刷新: %1 个屏幕").arg(current.size()));
    return true;
}

QVector<SnapCoveCaptureFrame>
SnapCovePlatformCaptureService::captureAll(const SnapCoveCaptureOptions& options, QString* error)
{
    QVector<SnapCoveScreenInfo> screens;
    {
        QMutexLocker lock(&snapCoveScreensMutex_);
        screens = snapCoveScreens_;
    }
    if (screens.isEmpty())
    {
        QString refreshError;
        if (!refreshScreens(&refreshError))
        {
            if (error)
            {
                *error = refreshError;
            }
            return {};
        }
        {
            QMutexLocker lock(&snapCoveScreensMutex_);
            screens = snapCoveScreens_;
        }
    }
    QString captureError;
    const QVector<SnapCoveScreenCaptureResult> results =
        snapCoveCoordinator_->captureScreens(screens, options, &captureError);
    return snapCoveBuildFrames(results, captureError, error);
}

QVector<SnapCoveCaptureFrame>
SnapCovePlatformCaptureService::captureScreens(const QVector<SnapCoveScreenInfo>& screens,
                                               const SnapCoveCaptureOptions& options,
                                               QString* error)
{
    if (screens.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("没有需要采集的屏幕");
        }
        return {};
    }
    QString captureError;
    const QVector<SnapCoveScreenCaptureResult> results =
        snapCoveCoordinator_->captureScreens(screens, options, &captureError);
    return snapCoveBuildFrames(results, captureError, error);
}

QVector<SnapCoveCaptureFrame> SnapCovePlatformCaptureService::snapCoveBuildFrames(
    const QVector<SnapCoveScreenCaptureResult>& results, const QString& captureError,
    QString* error)
{
    const qint64 timestamp = QDateTime::currentDateTimeUtc().toMSecsSinceEpoch();
    QVector<SnapCoveCaptureFrame> frames;
    frames.reserve(results.size());
    QStringList failedScreens;
    for (const SnapCoveScreenCaptureResult& result : results)
    {
        if (!result.isOk())
        {
            failedScreens.append(QStringLiteral("%1: %2").arg(result.screen.name, result.error));
            continue;
        }
        SnapCoveCaptureFrame frame;
        frame.image = result.image;
        frame.screen = result.screen;
        frame.backendId = result.backendId;
        frame.timestampMs = timestamp;
        frames.append(std::move(frame));
    }

    if (frames.isEmpty())
    {
        if (error)
        {
            *error = failedScreens.isEmpty()
                         ? (captureError.isEmpty() ? QStringLiteral("采集结果为空") : captureError)
                         : failedScreens.join(QStringLiteral("; "));
        }
        return {};
    }
    if (!failedScreens.isEmpty())
    {
        if (error)
        {
            *error = failedScreens.join(QStringLiteral("; "));
        }
        SNAPCOVE_LOG_WARN(
            logcategory::Capture,
            QStringLiteral("部分屏幕采集失败: %1").arg(failedScreens.join(QStringLiteral("; "))));
    }
    return frames;
}

SnapCoveWindowCaptureResult
SnapCovePlatformCaptureService::captureWindow(quintptr nativeHandle,
                                              const SnapCoveCaptureOptions& options)
{
    return snapCoveCoordinator_->captureWindow(nativeHandle, options);
}

void SnapCovePlatformCaptureService::prepareWindowCapture(quintptr nativeHandle, bool includeCursor)
{
    QElapsedTimer timer;
    timer.start();
    SNAPCOVE_LOG_INFO(logcategory::Capture,
                      QStringLiteral("prepareWindowCapture 开始: handle=0x%1 cursor=%2")
                          .arg(nativeHandle, 0, 16)
                          .arg(includeCursor));
    snapCoveCoordinator_->prepareWindowCapture(nativeHandle, includeCursor);
    SNAPCOVE_LOG_INFO(logcategory::Capture,
                      QStringLiteral("prepareWindowCapture 结束: handle=0x%1 elapsed=%2ms")
                          .arg(nativeHandle, 0, 16)
                          .arg(timer.elapsed()));
}

bool SnapCovePlatformCaptureService::prewarm(QString* error)
{
    QVector<SnapCoveScreenInfo> screens;
    {
        QMutexLocker lock(&snapCoveScreensMutex_);
        screens = snapCoveScreens_;
    }
    if (screens.isEmpty())
    {
        QString refreshError;
        if (!refreshScreens(&refreshError))
        {
            if (error)
            {
                *error = refreshError;
            }
            return false;
        }
        {
            QMutexLocker lock(&snapCoveScreensMutex_);
            screens = snapCoveScreens_;
        }
    }
    return snapCoveCoordinator_->prewarm(screens, error);
}

void SnapCovePlatformCaptureService::release()
{
    snapCoveCoordinator_->release();
}

QStringList SnapCovePlatformCaptureService::backendDiagnostics() const
{
    return snapCoveCoordinator_->diagnostics();
}

}
