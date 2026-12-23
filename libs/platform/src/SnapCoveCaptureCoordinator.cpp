// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 屏幕捕获协调与捕获后端选择实现

#include <snapcove/SnapCoveCaptureCoordinator.h>

#include <snapcove/SnapCoveLog.h>

#include <algorithm>
#include <vector>

namespace snapcove
{

SnapCoveCaptureCoordinator::SnapCoveCaptureCoordinator() = default;

SnapCoveCaptureCoordinator::~SnapCoveCaptureCoordinator() = default;

void SnapCoveCaptureCoordinator::addBackend(
    std::unique_ptr<SnapCoveCaptureBackendInterface> backend)
{
    if (!backend)
    {
        return;
    }
    BackendState state;
    state.backend = std::move(backend);
    std::lock_guard<std::mutex> lock(snapCoveMutex_);
    snapCoveBackends_.push_back(std::move(state));
}

int SnapCoveCaptureCoordinator::initialize(QString* error)
{
    std::lock_guard<std::mutex> lock(snapCoveMutex_);
    std::sort(snapCoveBackends_.begin(), snapCoveBackends_.end(),
              [](const BackendState& left, const BackendState& right)
              { return left.backend->priority() > right.backend->priority(); });

    int availableCount = 0;
    QStringList failures;
    for (BackendState& state : snapCoveBackends_)
    {
        QString reason;
        state.available = state.backend->isAvailable(&reason);
        state.reason = reason;
        if (state.available)
        {
            ++availableCount;
            SNAPCOVE_LOG_INFO(logcategory::Capture, QStringLiteral("采集后端可用: %1 (priority=%2)")
                                                        .arg(state.backend->id())
                                                        .arg(state.backend->priority()));
        }
        else
        {
            failures.append(QStringLiteral("%1: %2").arg(state.backend->id(), reason));
            SNAPCOVE_LOG_WARN(
                logcategory::Capture,
                QStringLiteral("采集后端不可用: %1 (%2)").arg(state.backend->id(), reason));
        }
    }

    snapCoveInitialized_ = availableCount > 0;
    if (!snapCoveInitialized_ && error)
    {
        *error = QStringLiteral("没有可用的采集后端: %1").arg(failures.join(QStringLiteral("; ")));
    }
    return snapCoveInitialized_;
}

QVector<SnapCoveScreenCaptureResult>
SnapCoveCaptureCoordinator::captureScreens(const QVector<SnapCoveScreenInfo>& screens,
                                           const SnapCoveCaptureOptions& options, QString* error)
{
    std::vector<SnapCoveCaptureBackendInterface*> backends;
    bool initialized = false;
    {
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        backends.reserve(snapCoveBackends_.size());
        for (BackendState& state : snapCoveBackends_)
        {
            if (state.available)
            {
                backends.push_back(state.backend.get());
            }
        }
        initialized = snapCoveInitialized_;
    }

    QVector<SnapCoveScreenCaptureResult> results;
    results.reserve(screens.size());

    QStringList failures;
    for (const SnapCoveScreenInfo& screen : screens)
    {
        SnapCoveScreenCaptureResult selected;
        QStringList screenErrors;

        for (SnapCoveCaptureBackendInterface* backend : backends)
        {
            const QVector<SnapCoveScreenInfo> single{screen};
            const QVector<SnapCoveScreenCaptureResult> backendResults =
                backend->captureScreens(single, options);
            if (backendResults.isEmpty())
            {
                screenErrors.append(QStringLiteral("%1 返回空结果").arg(backend->id()));
                continue;
            }
            const SnapCoveScreenCaptureResult& candidate = backendResults.first();
            if (candidate.isOk())
            {
                selected = candidate;
                break;
            }
            screenErrors.append(QStringLiteral("%1: %2").arg(backend->id(), candidate.error));
        }

        if (selected.isOk())
        {
            results.append(std::move(selected));
        }
        else
        {
            SnapCoveScreenCaptureResult failed;
            failed.screen = screen;
            failed.error = QStringLiteral("屏幕 %1 采集失败: %2")
                               .arg(screen.name, screenErrors.join(QStringLiteral("; ")));
            failures.append(failed.error);
            results.append(std::move(failed));
        }
    }

    if (!failures.isEmpty())
    {
        if (error)
        {
            *error = failures.join(QStringLiteral(" | "));
        }
        return results;
    }

    if (!initialized && error)
    {
        *error = QStringLiteral("采集协调器未初始化");
    }
    return results;
}

SnapCoveWindowCaptureResult
SnapCoveCaptureCoordinator::captureWindow(quintptr nativeHandle,
                                          const SnapCoveCaptureOptions& options)
{
    std::vector<SnapCoveCaptureBackendInterface*> backends;
    {
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        for (BackendState& state : snapCoveBackends_)
        {
            if (state.available && state.backend->supportsWindowCapture())
            {
                backends.push_back(state.backend.get());
            }
        }
    }

    QStringList errors;
    for (SnapCoveCaptureBackendInterface* backend : backends)
    {
        SnapCoveWindowCaptureResult result = backend->captureWindow(nativeHandle, options);
        if (result.isOk())
        {
            return result;
        }
        errors.append(QStringLiteral("%1: %2").arg(
            backend->id(),
            result.error.isEmpty() ? QStringLiteral("窗口采集返回空结果") : result.error));
    }

    SnapCoveWindowCaptureResult failed;
    failed.error = errors.isEmpty()
                       ? QStringLiteral("没有支持窗口采集的采集后端")
                       : QStringLiteral("窗口采集失败: %1").arg(errors.join(QStringLiteral("; ")));
    return failed;
}

void SnapCoveCaptureCoordinator::prepareWindowCapture(quintptr nativeHandle, bool includeCursor)
{
    SnapCoveCaptureBackendInterface* backend = nullptr;
    {
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        for (BackendState& state : snapCoveBackends_)
        {
            if (state.available && state.backend->supportsWindowCapture())
            {
                backend = state.backend.get();
                break;
            }
        }
    }
    if (backend)
    {
        backend->prepareWindowCapture(nativeHandle, includeCursor);
    }
}

bool SnapCoveCaptureCoordinator::prewarm(const QVector<SnapCoveScreenInfo>& screens, QString* error)
{
    std::vector<SnapCoveCaptureBackendInterface*> backends;
    {
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        for (BackendState& state : snapCoveBackends_)
        {
            if (state.available)
            {
                backends.push_back(state.backend.get());
            }
        }
    }

    bool any = false;
    QStringList failures;
    for (SnapCoveCaptureBackendInterface* backend : backends)
    {
        QString backendError;
        if (backend->prewarm(screens, &backendError))
        {
            any = true;
        }
        else
        {
            failures.append(QStringLiteral("%1: %2").arg(backend->id(), backendError));
        }
    }
    if (!any && error)
    {
        *error = failures.join(QStringLiteral("; "));
    }
    return any;
}

void SnapCoveCaptureCoordinator::release()
{
    std::vector<SnapCoveCaptureBackendInterface*> backends;
    {
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        backends.reserve(snapCoveBackends_.size());
        for (BackendState& state : snapCoveBackends_)
        {
            backends.push_back(state.backend.get());
        }
    }
    for (SnapCoveCaptureBackendInterface* backend : backends)
    {
        backend->release();
    }
}

void SnapCoveCaptureCoordinator::invalidate()
{
    std::vector<SnapCoveCaptureBackendInterface*> backends;
    {
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        backends.reserve(snapCoveBackends_.size());
        for (BackendState& state : snapCoveBackends_)
        {
            backends.push_back(state.backend.get());
        }
    }
    for (SnapCoveCaptureBackendInterface* backend : backends)
    {
        backend->invalidate();
    }
}

QStringList SnapCoveCaptureCoordinator::diagnostics() const
{
    std::lock_guard<std::mutex> lock(snapCoveMutex_);
    QStringList lines;
    for (const BackendState& state : snapCoveBackends_)
    {
        lines.append(QStringLiteral("%1 priority=%2 available=%3%4")
                         .arg(state.backend->id())
                         .arg(state.backend->priority())
                         .arg(state.available ? QStringLiteral("true") : QStringLiteral("false"))
                         .arg(state.reason.isEmpty()
                                  ? QString()
                                  : QStringLiteral(" reason=%1").arg(state.reason)));
    }
    return lines;
}

}
