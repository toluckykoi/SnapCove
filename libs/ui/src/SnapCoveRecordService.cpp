// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 录屏服务实现

#include <snapcove/SnapCoveRecordService.h>

#include <snapcove/SnapCoveCaptureServiceInterface.h>
#include <snapcove/SnapCoveConfigServiceInterface.h>
#include <snapcove/SnapCoveConfigTypes.h>
#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCoveMemory.h>
#include <snapcove/SnapCoveMultiTrackRecorder.h>
#include <snapcove/SnapCoveOutputSettings.h>
#include <snapcove/SnapCovePlatformServiceInterface.h>
#include <snapcove/SnapCoveRecordExportDialog.h>
#include <snapcove/SnapCoveRecordWindow.h>
#include <snapcove/SnapCoveTranslationInterface.h>

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <algorithm>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_MACOS)
#include <snapcove/SnapCoveMacSupport.h>
#endif

namespace snapcove
{

namespace
{

constexpr int snapCoveRecordFrameBorder = 8;

#if defined(Q_OS_WIN)
#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif
#ifndef WDA_MONITOR
#define WDA_MONITOR 0x00000001
#endif

void snapCoveExcludeFromCapture(QWidget* widget)
{
    if (!widget)
    {
        return;
    }
    const HWND hwnd = reinterpret_cast<HWND>(widget->winId());
    if (!hwnd)
    {
        return;
    }
    if (!SetWindowDisplayAffinity(hwnd, WDA_EXCLUDEFROMCAPTURE))
    {
        SetWindowDisplayAffinity(hwnd, WDA_MONITOR);
    }
}
#elif defined(Q_OS_MACOS)
void snapCoveExcludeFromCapture(QWidget* widget)
{
    if (!widget)
    {
        return;
    }

    const quintptr windowNumber = mac::windowNumberForNativeView(quintptr(widget->winId()));
    if (windowNumber == 0)
    {
        return;
    }
    if (!mac::setWindowSharingNone(windowNumber, true))
    {
        SNAPCOVE_LOG_WARN(
            logcategory::Platform,
            QStringLiteral("设置窗口排除采集失败: windowNumber=%1").arg(windowNumber));
    }
}
#endif

QString snapCoveUniqueExportPath(const QDir& directory, const QString& stem,
                                 const QString& extension)
{
    QString candidate = directory.filePath(QStringLiteral("%1.%2").arg(stem, extension));
    if (!QFileInfo::exists(candidate))
    {
        return candidate;
    }
    for (int attempt = 1; attempt <= 9999; ++attempt)
    {
        candidate =
            directory.filePath(QStringLiteral("%1_%2.%3").arg(stem).arg(attempt).arg(extension));
        if (!QFileInfo::exists(candidate))
        {
            return candidate;
        }
    }
    return {};
}

QString snapCoveResolveExportDirectory(const QString& configured)
{
    QString path = configured.trimmed();
    if (path.isEmpty())
    {
        const QString pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        path = pictures.isEmpty() ? QDir::homePath() : pictures;
    }
    QDir directory(path);
    if (!directory.exists() && !QDir().mkpath(directory.path()))
    {
        return QDir::tempPath();
    }
    return directory.path();
}

class SnapCoveRecordFrame final : public QWidget
{
  public:
    explicit SnapCoveRecordFrame(const QRect& selectionDip, std::function<void()> onMoveStarted,
                                 std::function<void(const QRect&)> onMoved,
                                 std::function<void(const QRect&)> onMoveFinished,
                                 QWidget* parent = nullptr)
        : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                              Qt::WindowDoesNotAcceptFocus),
          snapCoveOnMoveStarted_(std::move(onMoveStarted)), snapCoveOnMoved_(std::move(onMoved)),
          snapCoveOnMoveFinished_(std::move(onMoveFinished))
    {
        setObjectName(QStringLiteral("snapCoveRecordFrame"));
        setAttribute(Qt::WA_ShowWithoutActivating, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::SizeAllCursor);
        snapCoveSetSelection(selectionDip);
    }

    void snapCoveSetDraggable(bool draggable)
    {
        snapCoveDraggable_ = draggable;
        setCursor(draggable ? Qt::SizeAllCursor : Qt::ArrowCursor);
    }

    void snapCoveRaiseTopmost()
    {
#if defined(Q_OS_WIN)
        const HWND hwnd = reinterpret_cast<HWND>(winId());
        if (hwnd)
        {
            SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
#endif
        raise();
    }

    void snapCoveSetSelection(const QRect& selectionDip)
    {
        if (selectionDip.isEmpty())
        {
            return;
        }
        snapCoveSelectionDip_ = selectionDip;
        const QRect outer =
            selectionDip.adjusted(-snapCoveRecordFrameBorder, -snapCoveRecordFrameBorder,
                                  snapCoveRecordFrameBorder, snapCoveRecordFrameBorder);
        setGeometry(outer);
        snapCoveApplyHollowRegion();
        update();
    }

  protected:
    bool event(QEvent* event) override
    {
        if (event->type() == QEvent::ScreenChangeInternal)
        {
            snapCoveApplyHollowRegion();
        }
        return QWidget::event(event);
    }

    void showEvent(QShowEvent* event) override
    {
        QWidget::showEvent(event);
        snapCoveApplyHollowRegion();
#if defined(Q_OS_WIN)
        const HWND hwnd = reinterpret_cast<HWND>(winId());
        if (hwnd)
        {
            SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
#endif
    }

    void resizeEvent(QResizeEvent* event) override
    {
        QWidget::resizeEvent(event);
        snapCoveApplyHollowRegion();
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && snapCoveDraggable_)
        {
            if (snapCoveOnMoveStarted_)
            {
                snapCoveOnMoveStarted_();
            }
            snapCoveDragging_ = true;
            snapCoveDragOffset_ = event->globalPosition().toPoint() - pos();
            snapCoveDragStartDip_ = snapCoveSelectionDip_;
            setCursor(Qt::ClosedHandCursor);
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if (snapCoveDragging_)
        {
            const QPoint topLeft = event->globalPosition().toPoint() - snapCoveDragOffset_;
            const QRect selection(topLeft +
                                      QPoint(snapCoveRecordFrameBorder, snapCoveRecordFrameBorder),
                                  snapCoveSelectionDip_.size());
            snapCoveSetSelection(selection);
            if (snapCoveOnMoved_)
            {
                snapCoveOnMoved_(selection);
            }
            event->accept();
            return;
        }
        QWidget::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && snapCoveDragging_)
        {
            snapCoveDragging_ = false;
            setCursor(snapCoveDraggable_ ? Qt::SizeAllCursor : Qt::ArrowCursor);
            if (snapCoveOnMoveFinished_)
            {
                snapCoveOnMoveFinished_(snapCoveSelectionDip_);
            }
            event->accept();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, false);
        const QRectF box(rect());
        painter.setPen(QPen(QColor(0xe5, 0x48, 0x4d), 4.5));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(box.adjusted(2.5, 2.5, -2.5, -2.5));
        painter.setPen(QPen(QColor(0, 0, 0, 120), 1.0));
        painter.drawRect(box.adjusted(5.5, 5.5, -5.5, -5.5));
    }

  private:
    void snapCoveApplyHollowRegion()
    {
#if defined(Q_OS_WIN)
        const HWND hwnd = reinterpret_cast<HWND>(winId());
        if (!hwnd)
        {
            return;
        }
        RECT client{};
        if (!GetClientRect(hwnd, &client))
        {
            return;
        }
        const int outerWidth = int(client.right - client.left);
        const int outerHeight = int(client.bottom - client.top);
        if (outerWidth <= 0 || outerHeight <= 0)
        {
            return;
        }
        const qreal dpr = devicePixelRatioF() > 0.0 ? devicePixelRatioF() : 1.0;
        const int inset = std::clamp(qRound(snapCoveRecordFrameBorder * dpr), 2,
                                     std::min(outerWidth, outerHeight) / 2);
        const int innerWidth = outerWidth - inset * 2;
        const int innerHeight = outerHeight - inset * 2;
        if (innerWidth <= 0 || innerHeight <= 0)
        {
            SetWindowRgn(hwnd, nullptr, TRUE);
            return;
        }
        HRGN outer = CreateRectRgn(0, 0, outerWidth, outerHeight);
        HRGN inner = CreateRectRgn(inset, inset, inset + innerWidth, inset + innerHeight);
        if (!outer || !inner)
        {
            if (outer)
            {
                DeleteObject(outer);
            }
            if (inner)
            {
                DeleteObject(inner);
            }
            return;
        }
        CombineRgn(outer, outer, inner, RGN_DIFF);
        DeleteObject(inner);
        if (!SetWindowRgn(hwnd, outer, TRUE))
        {
            DeleteObject(outer);
        }
#else
        const int outerWidth = width();
        const int outerHeight = height();
        if (outerWidth <= 0 || outerHeight <= 0)
        {
            return;
        }
        const int inset =
            std::clamp(snapCoveRecordFrameBorder, 2, std::min(outerWidth, outerHeight) / 2);
        const int innerWidth = outerWidth - inset * 2;
        const int innerHeight = outerHeight - inset * 2;
        if (innerWidth <= 0 || innerHeight <= 0)
        {
            clearMask();
            return;
        }
        QRegion region(0, 0, outerWidth, outerHeight);
        region -= QRegion(inset, inset, innerWidth, innerHeight);
        setMask(region);
#endif
    }

    std::function<void()> snapCoveOnMoveStarted_;
    std::function<void(const QRect&)> snapCoveOnMoved_;
    std::function<void(const QRect&)> snapCoveOnMoveFinished_;
    QRect snapCoveSelectionDip_;
    QRect snapCoveDragStartDip_;
    QPoint snapCoveDragOffset_;
    bool snapCoveDraggable_ = true;
    bool snapCoveDragging_ = false;
};

class SnapCoveRecordCameraPreview final : public QWidget
{
  public:
    explicit SnapCoveRecordCameraPreview(QWidget* parent = nullptr)
        : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                              Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput)
    {
        setObjectName(QStringLiteral("snapCoveRecordCameraPreview"));
        setAttribute(Qt::WA_TranslucentBackground, true);
        setAttribute(Qt::WA_ShowWithoutActivating, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setFocusPolicy(Qt::NoFocus);
    }

    void snapCoveSetConfig(const SnapCoveRecordConfig& config)
    {
        snapCoveConfig_ = config;
        if (snapCoveSourceSize_.isNull())
        {
            snapCoveSourceSize_ = QSize(4, 3);
        }
        update();
    }

    void snapCoveSetFrame(const QImage& frame)
    {
        snapCoveFrame_ = frame;
        if (!frame.isNull())
        {
            snapCoveSourceSize_ = frame.size();
        }
        update();
    }

    QSize snapCoveSourceSize() const
    {
        return snapCoveSourceSize_;
    }

    void snapCoveSetPlaceholder(const QString& text)
    {
        snapCovePlaceholder_ = text;
        update();
    }

    void snapCoveRaiseTopmost()
    {
#if defined(Q_OS_WIN)
        const HWND hwnd = reinterpret_cast<HWND>(winId());
        if (hwnd)
        {
            SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
#endif
        raise();
    }

  protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.fillRect(rect(), Qt::transparent);
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        const bool circular = snapCoveConfig_.cameraShape == QStringLiteral("circle");
        QPainterPath clip;
        if (circular)
        {
            clip.addEllipse(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
        }
        else
        {
            clip.addRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
        }

        painter.fillPath(clip, QColor(10, 12, 16, 210));
        if (!snapCoveFrame_.isNull())
        {
            painter.save();
            painter.setClipPath(clip);
            QImage content = snapCoveFrame_.scaled(size(), Qt::KeepAspectRatioByExpanding,
                                                   Qt::SmoothTransformation);
            if (snapCoveConfig_.cameraMirrored)
            {
                content = content.mirrored(true, false);
            }
            if (snapCoveConfig_.cameraRotation == 90)
            {
                content = content.transformed(QTransform().rotate(90));
            }
            else if (snapCoveConfig_.cameraRotation == 180)
            {
                content = content.transformed(QTransform().rotate(180));
            }
            else if (snapCoveConfig_.cameraRotation == 270)
            {
                content = content.transformed(QTransform().rotate(270));
            }
            painter.drawImage(rect(), content);
            painter.restore();
        }
        else if (!snapCovePlaceholder_.isEmpty())
        {
            painter.setPen(QColor(220, 224, 232));
            QFont font = this->font();
            font.setPixelSize(std::max(11, std::min(14, width() / 12)));
            painter.setFont(font);
            painter.drawText(rect().adjusted(8, 8, -8, -8), Qt::AlignCenter | Qt::TextWordWrap,
                             snapCovePlaceholder_);
        }

        const int borderWidth = std::clamp(snapCoveConfig_.cameraBorderWidth, 0, 10);
        if (borderWidth > 0)
        {
            painter.setPen(QPen(QColor(snapCoveConfig_.cameraBorderColor), borderWidth));
            painter.setBrush(Qt::NoBrush);
            if (circular)
            {
                painter.drawEllipse(QRectF(rect()).adjusted(
                    borderWidth / 2.0, borderWidth / 2.0, -borderWidth / 2.0, -borderWidth / 2.0));
            }
            else
            {
                painter.drawRect(QRectF(rect()).adjusted(borderWidth / 2.0, borderWidth / 2.0,
                                                         -borderWidth / 2.0, -borderWidth / 2.0));
            }
        }
    }

  private:
    SnapCoveRecordConfig snapCoveConfig_;
    QImage snapCoveFrame_;
    QSize snapCoveSourceSize_{4, 3};
    QString snapCovePlaceholder_;
};

}

SnapCoveRecordService::SnapCoveRecordService(SnapCovePlatformServiceInterface* platform,
                                             SnapCoveCaptureServiceInterface* capture,
                                             SnapCoveTranslationInterface* translation,
                                             SnapCoveConfigServiceInterface* config,
                                             QObject* parent)
    : QObject(parent), snapCovePlatform_(platform), snapCoveCapture_(capture),
      snapCoveTranslation_(translation), snapCoveConfig_(config),
      snapCoveRecorder_(new SnapCoveMultiTrackRecorder(capture))
{
    snapCoveRegisterConfigSchema();
    connect(snapCoveRecorder_.get(), &SnapCoveMultiTrackRecorder::recordingStarted, this,
            [this]
            {
                snapCoveRecording_ = true;
                if (snapCoveWindow_)
                {
                    snapCoveWindow_->setRecording(true);
                    snapCoveWindow_->setPaused(false);
                }
            });
    connect(snapCoveRecorder_.get(), &SnapCoveMultiTrackRecorder::trackStatusesChanged, this,
            [this](const QVector<SnapCoveRecordTrackStatus>& statuses)
            {
                QStringList failedDetails;
                snapCoveCameraTrackKnown_ = false;
                snapCoveCameraTrackActive_ = false;
                for (const SnapCoveRecordTrackStatus& status : statuses)
                {
                    if (status.track == SnapCoveRecordTrack::Camera)
                    {
                        snapCoveCameraTrackKnown_ = true;
                        snapCoveCameraTrackActive_ = status.active;
                    }
                    if (!status.requested || status.active)
                    {
                        continue;
                    }
                    failedDetails.append(status.detail.isEmpty()
                                             ? QStringLiteral("轨道 %1").arg(int(status.track))
                                             : status.detail);
                }
                if (failedDetails.isEmpty())
                {
                    SNAPCOVE_LOG_INFO(logcategory::Capture, QStringLiteral("录制轨道均已启动"));
                }
                else
                {
                    SNAPCOVE_LOG_WARN(logcategory::Capture,
                                      QStringLiteral("部分录制轨道不可用，录制将继续: %1")
                                          .arg(failedDetails.join(QStringLiteral("; "))));
                }
                if (snapCoveWindow_)
                {
                    snapCoveWindow_->setTrackStatuses(statuses);
                }
                snapCoveUpdateCameraPreview();
            });
    connect(snapCoveRecorder_.get(), &SnapCoveMultiTrackRecorder::recordingPaused, this,
            [this]
            {
                if (snapCoveWindow_)
                {
                    snapCoveWindow_->setPaused(true);
                }
            });
    connect(snapCoveRecorder_.get(), &SnapCoveMultiTrackRecorder::recordingResumed, this,
            [this]
            {
                if (snapCoveWindow_)
                {
                    snapCoveWindow_->setPaused(false);
                }
            });
    connect(snapCoveRecorder_.get(), &SnapCoveMultiTrackRecorder::recordingTick, this,
            [this]
            {
                if (snapCoveWindow_ && snapCoveRecorder_->isRecording())
                {
                    snapCoveWindow_->setRecordingTime(snapCoveRecorder_->elapsedMs());
                    snapCoveWindow_->setActualFps(snapCoveRecorder_->actualFps());
                }
            });
    connect(snapCoveRecorder_.get(), &SnapCoveMultiTrackRecorder::recordingError, this,
            [this](const QString& message)
            {
                SNAPCOVE_LOG_WARN(logcategory::Capture,
                                  QStringLiteral("录屏错误: %1").arg(message));
                snapCoveRecordingFailed_ = true;
                snapCoveRecordingFailure_ = message;
                if (snapCoveRecorder_->isRecording())
                {
                    snapCoveRecorder_->stopRecording();
                }
                else
                {
                    snapCoveHandleStopped();
                }
            });
    connect(snapCoveRecorder_.get(), &SnapCoveMultiTrackRecorder::recordingStopped, this,
            &SnapCoveRecordService::snapCoveHandleStopped);

    connect(snapCoveRecorder_.get(), &SnapCoveMultiTrackRecorder::exportProgress, this,
            [this](int percent, int stage)
            {
                if (snapCoveExportDialog_)
                {
                    snapCoveExportDialog_->setProgress(percent, stage);
                }
            });
    connect(snapCoveRecorder_.get(), &SnapCoveMultiTrackRecorder::exportFinished, this,
            [this](bool ok, const QString& error)
            {
                SNAPCOVE_LOG_INFO(logcategory::Capture,
                                  QStringLiteral("录屏导出完成: ok=%1 error=%2 path=%3")
                                      .arg(ok)
                                      .arg(error.isEmpty() ? QStringLiteral("-") : error)
                                      .arg(snapCoveLastExportPath_));
                if (snapCoveQuickExport_)
                {
                    snapCoveQuickExport_ = false;
                    if (!ok)
                    {
                        snapCoveShowExportError(
                            error.isEmpty() ? snapCoveText(QStringLiteral("record.export.failed"),
                                                           QStringLiteral("导出失败"))
                                            : error);
                        return;
                    }
                    snapCoveCloseWindows();
                    snapCoveActive_ = false;
                    return;
                }
                if (!snapCoveExportDialog_)
                {
                    snapCoveCloseWindows();
                    snapCoveActive_ = false;
                    return;
                }
                if (ok)
                {
                    snapCoveExportDialog_->showComplete(snapCoveLastExportPath_);
                }
                else
                {
                    snapCoveExportDialog_->showError(error);
                }
            });

    snapCoveTopmostTimer_.setInterval(400);
    connect(
        &snapCoveTopmostTimer_, &QTimer::timeout, this,
        [this]
        {
            if (!snapCoveActive_)
            {
                return;
            }
            if (snapCoveFrame_ && snapCoveFrame_->isVisible())
            {
                static_cast<SnapCoveRecordFrame*>(snapCoveFrame_.data())->snapCoveRaiseTopmost();
            }
            if (snapCoveWindow_ && snapCoveWindow_->isVisible())
            {
                snapCoveWindow_->snapCoveRaiseTopmost();
            }
            if (snapCoveCameraPreview_ && snapCoveCameraPreview_->isVisible())
            {
                static_cast<SnapCoveRecordCameraPreview*>(snapCoveCameraPreview_.data())
                    ->snapCoveRaiseTopmost();
            }
        });

    snapCoveCameraPreviewTimer_.setInterval(100);
    connect(&snapCoveCameraPreviewTimer_, &QTimer::timeout, this,
            [this] { snapCoveUpdateCameraPreview(); });
    snapCoveCameraPreviewMoveTimer_.setSingleShot(true);
    snapCoveCameraPreviewMoveTimer_.setInterval(200);
    connect(&snapCoveCameraPreviewMoveTimer_, &QTimer::timeout, this,
            [this]
            {
                const bool wasSuppressed = snapCoveCameraPreviewSuppressed_;
                snapCoveCameraPreviewSuppressed_ = false;
                snapCoveUpdateCameraPreview();
                if (wasSuppressed && snapCoveCameraPreview_ && snapCoveCameraPreview_->isVisible())
                {
                    SNAPCOVE_LOG_INFO(logcategory::Capture,
                                      QStringLiteral("摄像头预览已在新位置恢复: %1,%2 %3x%4")
                                          .arg(snapCoveCameraPreview_->x())
                                          .arg(snapCoveCameraPreview_->y())
                                          .arg(snapCoveCameraPreview_->width())
                                          .arg(snapCoveCameraPreview_->height()));
                }
            });
}

SnapCoveRecordService::~SnapCoveRecordService()
{
    if (snapCoveRecorder_)
    {
        snapCoveCancelPending_ = true;
        if (snapCoveRecorder_->isRecording())
        {
            snapCoveRecorder_->stopRecording();
        }
        if (snapCoveRecorder_->isExporting())
        {
            snapCoveRecorder_->cancelExport();
        }
    }
    snapCoveCloseWindows();
}

bool SnapCoveRecordService::isActive() const
{
    return snapCoveActive_;
}

QString SnapCoveRecordService::snapCoveText(const QString& key, const QString& fallback) const
{
    return snapCoveTranslate(snapCoveTranslation_, key, fallback);
}

void SnapCoveRecordService::snapCoveRegisterConfigSchema()
{
    if (!snapCoveConfig_)
    {
        return;
    }

    QVector<SnapCoveConfigItemSchema> items;
    const auto add = [&items](const char* key, SnapCoveConfigType type,
                              const QVariant& defaultValue, const QVariantMap& constraints = {})
    {
        SnapCoveConfigItemSchema item;
        item.key = QString::fromLatin1(key);
        item.type = type;
        item.defaultValue = defaultValue;
        item.page = QStringLiteral("record");
        item.group = QStringLiteral("record");
        item.labelKey = item.key;
        item.widget = QStringLiteral("hidden");
        item.constraints = constraints;
        items.append(item);
    };
    const auto range = [](int minimum, int maximum)
    {
        QVariantMap constraints;
        constraints.insert(QStringLiteral("min"), minimum);
        constraints.insert(QStringLiteral("max"), maximum);
        return constraints;
    };
    const auto doubleRange = [](double minimum, double maximum)
    {
        QVariantMap constraints;
        constraints.insert(QStringLiteral("min"), minimum);
        constraints.insert(QStringLiteral("max"), maximum);
        return constraints;
    };

    add("snapcove.record.fps", SnapCoveConfigType::Int, 30, range(5, 60));
    add("snapcove.record.delay", SnapCoveConfigType::Int, 0, range(0, 10));
    add("snapcove.record.mouse", SnapCoveConfigType::Bool, true);
    add("snapcove.record.keyboard", SnapCoveConfigType::Bool, false);
    add("snapcove.record.recordSystemAudio", SnapCoveConfigType::Bool, false);
    add("snapcove.record.recordMicrophone", SnapCoveConfigType::Bool, false);
    add("snapcove.record.enableHardwareAcceleration", SnapCoveConfigType::Bool, false);
    add("snapcove.record.quickDirectory", SnapCoveConfigType::String, QString());
    add("snapcove.record.camera.enabled", SnapCoveConfigType::Bool, false);
    add("snapcove.record.camera.deviceIndex", SnapCoveConfigType::Int, 0, range(0, 1));
    {
        QVariantMap constraints;
        constraints.insert(QStringLiteral("options"),
                           QStringList{QStringLiteral("circle"), QStringLiteral("rect")});
        add("snapcove.record.camera.shape", SnapCoveConfigType::Enum, QStringLiteral("rect"),
            constraints);
    }
    add("snapcove.record.camera.borderColor", SnapCoveConfigType::Int, 0, range(0, 0xFFFFFF));
    add("snapcove.record.camera.borderWidth", SnapCoveConfigType::Int, 2, range(0, 10));
    add("snapcove.record.camera.rotation", SnapCoveConfigType::Int, 0, range(0, 270));
    add("snapcove.record.camera.mirrored", SnapCoveConfigType::Bool, false);

    add("snapcove.encode.qualityLevel", SnapCoveConfigType::Int, 3, range(1, 5));
    add("snapcove.encode.gif.playLoop", SnapCoveConfigType::Bool, true);
    add("snapcove.encode.exitRecordAfterEncode", SnapCoveConfigType::Bool, false);
    {
        QVariantMap constraints;
        constraints.insert(QStringLiteral("options"),
                           QStringList{QStringLiteral("gif"), QStringLiteral("mp4")});
        add("snapcove.playback.encodeFormat", SnapCoveConfigType::Enum, QStringLiteral("mp4"),
            constraints);
    }

    add("snapcove.playback.mouse.smoothTrack", SnapCoveConfigType::Bool, true);
    add("snapcove.playback.mouse.showWheel", SnapCoveConfigType::Bool, true);
    add("snapcove.playback.mouse.showActionButton", SnapCoveConfigType::Bool, true);
    add("snapcove.playback.keyboard.showKeyType", SnapCoveConfigType::Bool, true);
    add("snapcove.playback.keyboard.keepTime", SnapCoveConfigType::Int, 1500, range(0, 10000));
    add("snapcove.playback.audio.system.gain", SnapCoveConfigType::Double, 1.0,
        doubleRange(0.0, 2.0));
    add("snapcove.playback.audio.microphone.gain", SnapCoveConfigType::Double, 1.0,
        doubleRange(0.0, 2.0));

    QString error;
    if (!snapCoveConfig_->registerSchema(items, &error))
    {
        SNAPCOVE_LOG_WARN(logcategory::Capture,
                          QStringLiteral("录屏配置 Schema 注册失败: %1").arg(error));
        return;
    }

    const QString cameraShapeKey = QStringLiteral("snapcove.record.camera.shape");
    if (snapCoveConfig_->value(cameraShapeKey).toString() == QStringLiteral("circle"))
    {
        QString migrateError;
        if (!snapCoveConfig_->setValue(cameraShapeKey, QStringLiteral("rect"), &migrateError))
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("迁移录屏摄像头形状失败: %1").arg(migrateError));
        }
    }

    const QString quickDirectoryKey = QStringLiteral("snapcove.record.quickDirectory");
    if (snapCoveIsLegacyDefaultOutputDirectory(
            snapCoveConfig_->value(quickDirectoryKey).toString()))
    {
        QString migrateError;
        if (!snapCoveConfig_->setValue(quickDirectoryKey, QString(), &migrateError))
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("迁移录屏保存目录失败: %1").arg(migrateError));
        }
    }
}

SnapCoveRecordConfig SnapCoveRecordService::snapCoveLoadConfig() const
{
    SnapCoveRecordConfig config;
    if (!snapCoveConfig_)
    {
        return config;
    }
    const auto read = [this](const char* key, const QVariant& fallback)
    { return snapCoveConfigValue(snapCoveConfig_, QString::fromLatin1(key), fallback); };
    config.fps = read("snapcove.record.fps", {}).toInt();
    config.delaySeconds = read("snapcove.record.delay", {}).toInt();
    config.recordMouse = read("snapcove.record.mouse", {}).toBool();
    config.recordKeyboard = read("snapcove.record.keyboard", {}).toBool();
    config.recordSystemAudio = read("snapcove.record.recordSystemAudio", {}).toBool();
    config.recordMicrophone = read("snapcove.record.recordMicrophone", {}).toBool();
    config.hardwareAcceleration = read("snapcove.record.enableHardwareAcceleration", {}).toBool();
    config.qualityLevel = read("snapcove.encode.qualityLevel", {}).toInt();
    config.gifPlayLoop = read("snapcove.encode.gif.playLoop", {}).toBool();
    config.encodeFormat =
        read("snapcove.playback.encodeFormat", {}).toString() == QStringLiteral("gif")
            ? SnapCoveRecordEncodeFormat::Gif
            : SnapCoveRecordEncodeFormat::Mp4;

    config.mouseSmoothTrack =
        read("snapcove.playback.mouse.smoothTrack", config.mouseSmoothTrack).toBool();
    config.mouseShowWheel =
        read("snapcove.playback.mouse.showWheel", config.mouseShowWheel).toBool();
    config.mouseShowActionButton =
        read("snapcove.playback.mouse.showActionButton", config.mouseShowActionButton).toBool();
    config.keyboardShowKeyType =
        read("snapcove.playback.keyboard.showKeyType", config.keyboardShowKeyType).toBool();
    config.keyboardKeepTimeMs =
        read("snapcove.playback.keyboard.keepTime", config.keyboardKeepTimeMs).toInt();
    config.systemAudioGain =
        read("snapcove.playback.audio.system.gain", config.systemAudioGain).toDouble();
    config.microphoneGain =
        read("snapcove.playback.audio.microphone.gain", config.microphoneGain).toDouble();
    config.cameraEnabled = read("snapcove.record.camera.enabled", config.cameraEnabled).toBool();
    config.cameraDeviceIndex =
        read("snapcove.record.camera.deviceIndex", config.cameraDeviceIndex).toInt();
    const QString cameraShape = read("snapcove.record.camera.shape", QString()).toString();
    if (!cameraShape.isEmpty())
    {
        config.cameraShape = cameraShape;
    }
    config.cameraBorderColor =
        read("snapcove.record.camera.borderColor", config.cameraBorderColor).toInt();
    config.cameraBorderWidth =
        read("snapcove.record.camera.borderWidth", config.cameraBorderWidth).toInt();
    config.cameraRotation = read("snapcove.record.camera.rotation", config.cameraRotation).toInt();
    config.cameraMirrored = read("snapcove.record.camera.mirrored", config.cameraMirrored).toBool();
    if (config.fps < 1)
    {
        config.fps = 30;
    }
    if (config.qualityLevel < 1 || config.qualityLevel > 5)
    {
        config.qualityLevel = 3;
    }
    if (config.encodeFormat == SnapCoveRecordEncodeFormat::Gif)
    {
        config.recordSystemAudio = false;
        config.recordMicrophone = false;
        config.cameraEnabled = false;
    }
    return config;
}

void SnapCoveRecordService::snapCoveSaveConfig(const SnapCoveRecordConfig& config)
{
    if (!snapCoveConfig_)
    {
        return;
    }
    auto setValue = [this](const QString& key, const QVariant& value)
    {
        QString ignored;
        snapCoveConfig_->setValue(key, value, &ignored);
    };
    setValue(QStringLiteral("snapcove.record.fps"), config.fps);
    setValue(QStringLiteral("snapcove.record.delay"), config.delaySeconds);
    setValue(QStringLiteral("snapcove.record.mouse"), config.recordMouse);
    setValue(QStringLiteral("snapcove.record.keyboard"), config.recordKeyboard);
    setValue(QStringLiteral("snapcove.record.recordSystemAudio"), config.recordSystemAudio);
    setValue(QStringLiteral("snapcove.record.recordMicrophone"), config.recordMicrophone);
    setValue(QStringLiteral("snapcove.record.enableHardwareAcceleration"),
             config.hardwareAcceleration);
    setValue(QStringLiteral("snapcove.encode.qualityLevel"), config.qualityLevel);
    setValue(QStringLiteral("snapcove.encode.gif.playLoop"), config.gifPlayLoop);
    setValue(QStringLiteral("snapcove.playback.encodeFormat"),
             config.encodeFormat == SnapCoveRecordEncodeFormat::Gif ? QStringLiteral("gif")
                                                                    : QStringLiteral("mp4"));
    setValue(QStringLiteral("snapcove.record.camera.enabled"), config.cameraEnabled);
}

bool SnapCoveRecordService::begin(const QRect& selectionPhysical, const QRect& selectionDip,
                                  qreal screenDpr, QString* error)
{
    if (snapCoveActive_)
    {
        const bool hasVisibleUi = (snapCoveWindow_ && snapCoveWindow_->isVisible()) ||
                                  (snapCoveExportDialog_ && snapCoveExportDialog_->isVisible());
        const bool busy = snapCoveRecorder_->isRecording() || snapCoveRecorder_->isExporting();
        if (!hasVisibleUi && !busy)
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("录屏服务残留活动状态，已自动重置后重新开始"));
            snapCoveCloseWindows();
            snapCoveActive_ = false;
        }
        else
        {
            if (error)
            {
                *error = QStringLiteral("录屏已在进行中");
            }
            return false;
        }
    }
    if (selectionPhysical.width() < 8 || selectionPhysical.height() < 8)
    {
        if (error)
        {
            *error = QStringLiteral("录屏选区太小");
        }
        return false;
    }

    snapCoveSelectionPhysical_ = selectionPhysical;
    snapCoveSelectionDip_ = selectionDip;
    snapCoveScreenDpr_ = screenDpr > 0.0 ? screenDpr : 1.0;
    snapCoveActive_ = true;
    snapCoveRecording_ = false;
    snapCoveCountingDown_ = false;
    snapCoveCancelPending_ = false;
    snapCoveRecordingFailed_ = false;
    snapCoveRecordingFailure_.clear();
    snapCoveCameraTrackKnown_ = false;
    snapCoveCameraTrackActive_ = false;
    snapCoveCameraPreviewLogged_ = false;
    snapCoveCameraPreviewSuppressed_ = false;

    snapCoveRecorder_->setRecordArea(selectionPhysical);
    snapCoveRecorder_->setRecordConfig(snapCoveLoadConfig());

    snapCoveCloseWindows();
    snapCoveWindow_ = new SnapCoveRecordWindow(snapCoveTranslation_);
    snapCoveWindow_->setConfig(snapCoveRecorder_->config());
    connect(snapCoveWindow_, &SnapCoveRecordWindow::configChanged, this,
            [this](const SnapCoveRecordConfig& config)
            {
                snapCoveSaveConfig(config);
                snapCoveRecorder_->setRecordConfig(config);
                snapCoveUpdateCameraPreview();
                snapCovePositionCameraPreview();
            });
    connect(snapCoveWindow_, &SnapCoveRecordWindow::toolbarMoved, this,
            [this](const QPoint& deltaDip)
            {
                if (deltaDip.isNull())
                {
                    return;
                }
                snapCoveSuppressCameraPreview();
                const QPoint deltaPhysical(qRound(deltaDip.x() * snapCoveScreenDpr_),
                                           qRound(deltaDip.y() * snapCoveScreenDpr_));
                snapCoveSelectionDip_.translate(deltaDip);
                snapCoveSelectionPhysical_.translate(deltaPhysical);
                if (snapCoveFrame_)
                {
                    static_cast<SnapCoveRecordFrame*>(snapCoveFrame_.data())
                        ->snapCoveSetSelection(snapCoveSelectionDip_);
                }
                snapCoveRecorder_->setRecordArea(snapCoveSelectionPhysical_);
            });
    connect(snapCoveWindow_, &SnapCoveRecordWindow::recordStartRequested, this,
            [this] { snapCoveStartCountdown(); });
    connect(snapCoveWindow_, &SnapCoveRecordWindow::pauseToggled, this,
            [this](bool paused)
            {
                if (paused)
                {
                    snapCoveRecorder_->pauseRecording();
                }
                else
                {
                    snapCoveRecorder_->resumeRecording();
                }
            });
    connect(snapCoveWindow_, &SnapCoveRecordWindow::stopRequested, this,
            [this]
            {
                snapCoveRecording_ = false;
                snapCoveRecorder_->stopRecording();
            });
    connect(snapCoveWindow_, &SnapCoveRecordWindow::cancelRequested, this,
            [this] { cancelActive(); });
    snapCoveWindow_->attachTo(selectionDip, QRect());
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    snapCoveExcludeFromCapture(snapCoveWindow_);
#endif

    snapCoveFrame_ = new SnapCoveRecordFrame(
        selectionDip, [this] { snapCoveSuppressCameraPreview(); },
        [this](const QRect& dip)
        {
            if (dip.isEmpty())
            {
                return;
            }
            const QPoint delta = dip.topLeft() - snapCoveSelectionDip_.topLeft();
            snapCoveSelectionDip_ = dip;
            snapCoveSelectionPhysical_ = snapCoveSelectionPhysical_.translated(QPoint(
                qRound(delta.x() * snapCoveScreenDpr_), qRound(delta.y() * snapCoveScreenDpr_)));
            snapCoveRecorder_->setRecordArea(snapCoveSelectionPhysical_);
            if (snapCoveWindow_)
            {
                snapCoveWindow_->snapCoveFollowSelection(dip);
            }
            snapCoveSuppressCameraPreview();
        },
        [this](const QRect& dip)
        {
            if (dip.isEmpty())
            {
                return;
            }
            snapCoveSelectionDip_ = dip;
            if (snapCoveWindow_)
            {
                snapCoveWindow_->snapCoveEnsureVisible();
                snapCoveWindow_->snapCoveRaiseTopmost();
            }
            snapCoveRecorder_->setRecordArea(snapCoveSelectionPhysical_);
            snapCoveSuppressCameraPreview();
        });
    snapCoveFrame_->show();
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    snapCoveExcludeFromCapture(snapCoveFrame_);
#endif

    snapCoveCameraPreview_ = new SnapCoveRecordCameraPreview();
    auto* cameraPreview = static_cast<SnapCoveRecordCameraPreview*>(snapCoveCameraPreview_.data());
    cameraPreview->snapCoveSetConfig(snapCoveRecorder_->config());
    cameraPreview->snapCoveSetPlaceholder(snapCoveText(
        QStringLiteral("record.cameraPreview.waiting"), QStringLiteral("摄像头准备中…")));
    snapCovePositionCameraPreview();
    cameraPreview->hide();

    snapCoveWindow_->snapCoveRaiseTopmost();
    snapCoveTopmostTimer_.start();
    QTimer::singleShot(
        90, this,
        [this]
        {
            if (!snapCoveActive_)
            {
                return;
            }
            if (snapCoveFrame_ && snapCoveFrame_->isVisible())
            {
                static_cast<SnapCoveRecordFrame*>(snapCoveFrame_.data())->snapCoveRaiseTopmost();
            }
            if (snapCoveWindow_ && snapCoveWindow_->isVisible())
            {
                snapCoveWindow_->snapCoveRaiseTopmost();
            }
        });

    SNAPCOVE_LOG_INFO(logcategory::Capture, QStringLiteral("录屏已进入准备: 选区 %1x%2")
                                                .arg(selectionPhysical.width())
                                                .arg(selectionPhysical.height()));
    return true;
}

void SnapCoveRecordService::snapCoveStartCountdown()
{
    if (snapCoveCountingDown_ || snapCoveRecording_)
    {
        return;
    }
    if (!snapCoveWindow_)
    {
        return;
    }
    snapCoveCountingDown_ = true;
    snapCoveCountdownRemaining_ = std::max(0, snapCoveRecorder_->config().delaySeconds);
    if (snapCoveCountdownRemaining_ == 0)
    {
        snapCoveCountingDown_ = false;
        snapCoveStartRecording();
        return;
    }
    snapCoveWindow_->setCountdown(snapCoveCountdownRemaining_);
    disconnect(&snapCoveCountdownTimer_, nullptr, this, nullptr);
    snapCoveCountdownTimer_.start(1000);
    connect(&snapCoveCountdownTimer_, &QTimer::timeout, this,
            [this]
            {
                --snapCoveCountdownRemaining_;
                if (snapCoveCountdownRemaining_ <= 0)
                {
                    snapCoveCountdownTimer_.stop();
                    snapCoveCountingDown_ = false;
                    snapCoveWindow_->setCountdown(0);
                    snapCoveStartRecording();
                }
                else
                {
                    snapCoveWindow_->setCountdown(snapCoveCountdownRemaining_);
                }
            });
}

void SnapCoveRecordService::snapCoveStartRecording()
{
    QString error;
    if (!snapCoveRecorder_->startRecording(&error))
    {
        SNAPCOVE_LOG_WARN(logcategory::Capture, QStringLiteral("录屏启动失败: %1").arg(error));
        cancelActive();
        return;
    }
    snapCoveRecording_ = true;
    snapCoveRecordingFailed_ = false;
    snapCoveRecordingFailure_.clear();
    snapCoveCameraPreviewTimer_.start();
    snapCoveUpdateCameraPreview();
}

void SnapCoveRecordService::snapCoveUpdateCameraPreview()
{
    if (!snapCoveCameraPreview_)
    {
        return;
    }
    auto* preview = static_cast<SnapCoveRecordCameraPreview*>(snapCoveCameraPreview_.data());
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (widget != preview &&
            widget->objectName() == QStringLiteral("snapCoveRecordCameraPreview"))
        {
            widget->hide();
            widget->deleteLater();
        }
    }
    if (snapCoveCameraPreviewSuppressed_)
    {
        preview->hide();
        snapCovePositionCameraPreview();
        return;
    }
    const SnapCoveRecordConfig config = snapCoveRecorder_->config();
    if (!snapCoveActive_ || !snapCoveRecording_ || !config.cameraEnabled ||
        (snapCoveCameraTrackKnown_ && !snapCoveCameraTrackActive_))
    {
        preview->hide();
        snapCoveRecorder_->setOverlayMask(QRect(), false);
        return;
    }

    preview->snapCoveSetConfig(config);
    const QImage cameraFrame = snapCoveRecorder_->latestCameraFrame();
    preview->snapCoveSetFrame(cameraFrame);
    if (cameraFrame.isNull())
    {
        preview->hide();
        snapCoveRecorder_->setOverlayMask(QRect(), false);
        return;
    }
    snapCovePositionCameraPreview();
    if (!preview->isVisible())
    {
        preview->show();
        snapCovePositionCameraPreview();
        if (!snapCoveCameraPreviewLogged_)
        {
            snapCoveCameraPreviewLogged_ = true;
            SNAPCOVE_LOG_INFO(logcategory::Capture,
                              QStringLiteral("摄像头预览已显示: 选区=%1,%2 %3x%4 预览=%5,%6 "
                                             "%7x%8 摄像头=%9x%10 形状=%11")
                                  .arg(snapCoveSelectionPhysical_.x())
                                  .arg(snapCoveSelectionPhysical_.y())
                                  .arg(snapCoveSelectionPhysical_.width())
                                  .arg(snapCoveSelectionPhysical_.height())
                                  .arg(preview->x())
                                  .arg(preview->y())
                                  .arg(preview->width())
                                  .arg(preview->height())
                                  .arg(cameraFrame.width())
                                  .arg(cameraFrame.height())
                                  .arg(config.cameraShape));
        }
    }
    preview->snapCoveRaiseTopmost();
}

void SnapCoveRecordService::snapCoveSuppressCameraPreview()
{
    if (!snapCoveCameraPreviewSuppressed_)
    {
        SNAPCOVE_LOG_INFO(logcategory::Capture, QStringLiteral("移动录制区域，摄像头预览暂时隐藏"));
    }
    snapCoveCameraPreviewSuppressed_ = true;
    snapCoveCameraPreviewMoveTimer_.start();
    if (snapCoveCameraPreview_)
    {
        snapCoveCameraPreview_->hide();
    }
    snapCovePositionCameraPreview();
}

void SnapCoveRecordService::snapCovePositionCameraPreview()
{
    if (!snapCoveCameraPreview_ || snapCoveSelectionPhysical_.isEmpty() ||
        snapCoveSelectionDip_.isEmpty())
    {
        return;
    }
    auto* preview = static_cast<SnapCoveRecordCameraPreview*>(snapCoveCameraPreview_.data());
    const SnapCoveRecordConfig config = snapCoveRecorder_->config();
    const QSize source = preview->snapCoveSourceSize();
    constexpr int margin = 16;
    int pipHeight = std::max(80, snapCoveSelectionPhysical_.height() / 4);
    int pipWidth = config.cameraShape == QStringLiteral("circle")
                       ? pipHeight
                       : pipHeight * source.width() / std::max(1, source.height());
    pipWidth = std::min(pipWidth, std::max(1, snapCoveSelectionPhysical_.width() - 2 * margin));
    pipHeight = std::min(pipHeight, std::max(1, snapCoveSelectionPhysical_.height() - 2 * margin));
    if (pipWidth <= 0 || pipHeight <= 0)
    {
        return;
    }

    const QPoint physicalTopLeft(
        std::max(snapCoveSelectionPhysical_.left() + margin,
                 snapCoveSelectionPhysical_.right() - margin - pipWidth + 1),
        std::max(snapCoveSelectionPhysical_.top() + margin,
                 snapCoveSelectionPhysical_.bottom() - margin - pipHeight + 1));
    const qreal dpr = snapCoveScreenDpr_ > 0.0 ? snapCoveScreenDpr_ : 1.0;
    const QRect previewDip(snapCoveSelectionDip_.x() +
                               qRound((physicalTopLeft.x() - snapCoveSelectionPhysical_.x()) / dpr),
                           snapCoveSelectionDip_.y() +
                               qRound((physicalTopLeft.y() - snapCoveSelectionPhysical_.y()) / dpr),
                           std::max(1, qRound(pipWidth / dpr)),
                           std::max(1, qRound(pipHeight / dpr)));
    if (preview->geometry() != previewDip)
    {
        preview->setGeometry(previewDip);
    }
    preview->update();
    if (snapCoveRecording_ && config.cameraEnabled)
    {
        snapCoveRecorder_->setOverlayMask(
            QRect(physicalTopLeft - snapCoveSelectionPhysical_.topLeft(),
                  QSize(pipWidth, pipHeight)),
            config.cameraShape == QStringLiteral("circle"));
    }
    else
    {
        snapCoveRecorder_->setOverlayMask(QRect(), false);
    }
}

void SnapCoveRecordService::snapCoveHandleStopped()
{
    if (!snapCoveActive_)
    {
        return;
    }
    snapCoveRecording_ = false;
    snapCoveCameraTrackKnown_ = false;
    snapCoveCameraTrackActive_ = false;
    snapCoveCameraPreviewTimer_.stop();
    snapCoveCameraPreviewMoveTimer_.stop();
    snapCoveCameraPreviewSuppressed_ = false;
    snapCoveRecorder_->setOverlayMask(QRect(), false);
    if (snapCoveCameraPreview_)
    {
        snapCoveCameraPreview_->hide();
    }
    if (snapCoveWindow_)
    {
        snapCoveWindow_->setTrackStatuses({});
    }
    if (snapCoveFrame_)
    {
        snapCoveFrame_->hide();
    }
    if (snapCoveCancelPending_)
    {
        snapCoveCancelPending_ = false;
        snapCoveRecordingFailed_ = false;
        snapCoveRecordingFailure_.clear();
        snapCoveCloseWindows();
        snapCoveActive_ = false;
        return;
    }
    if (snapCoveRecordingFailed_)
    {
        const QString message = snapCoveRecordingFailure_;
        snapCoveRecordingFailed_ = false;
        snapCoveRecordingFailure_.clear();
        if (snapCoveWindow_)
        {
            snapCoveWindow_->hide();
        }
        snapCoveShowExportError(
            message.isEmpty() ? snapCoveText(QStringLiteral("record.error.captureStopped"),
                                             QStringLiteral("录制过程中采集失败，未能生成视频"))
                              : message);
        return;
    }
    const SnapCoveRecordSession& session = snapCoveRecorder_->session();
    SNAPCOVE_LOG_INFO(
        logcategory::Capture,
        QStringLiteral("录屏停止: 逻辑帧=%1 物理帧=%2 时长=%3ms 去重率=%4%")
            .arg(session.logicalFrames)
            .arg(session.physicalFrames)
            .arg(session.durationMs)
            .arg(session.logicalFrames > 0
                     ? int(100.0 - 100.0 * session.physicalFrames / session.logicalFrames)
                     : 0));

    const SnapCoveRecordConfig config = snapCoveRecorder_->config();
    const bool quickMode = snapCoveWindow_ && snapCoveWindow_->isQuickMode();

    if (quickMode)
    {
        const bool gif = config.encodeFormat == SnapCoveRecordEncodeFormat::Gif;
        snapCoveLastExportPath_ =
            snapCoveQuickExportPath(gif ? QStringLiteral("gif") : QStringLiteral("mp4"));
        snapCoveQuickExport_ = true;
        snapCoveWindow_->hide();
        bool started = false;
        if (gif)
        {
            started = snapCoveRecorder_->exportToGif(snapCoveLastExportPath_, config.qualityLevel);
        }
        else
        {
            started =
                snapCoveRecorder_->exportToVideo(snapCoveLastExportPath_, config.qualityLevel);
        }
        if (!started)
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture, QStringLiteral("快速导出启动失败"));
            snapCoveQuickExport_ = false;
            snapCoveShowExportError(
                snapCoveText(QStringLiteral("record.export.startFailed"),
                             QStringLiteral("无法启动导出，请检查录制文件或磁盘空间")));
        }
        return;
    }

    if (!snapCoveWindow_)
    {
        snapCoveActive_ = false;
        return;
    }
    snapCoveWindow_->hide();
    if (snapCoveExportDialog_)
    {
        snapCoveExportDialog_->hide();
        snapCoveExportDialog_->deleteLater();
        snapCoveExportDialog_ = nullptr;
    }
    snapCoveExportDialog_ = new SnapCoveRecordExportDialog(snapCoveTranslation_);
    connect(snapCoveExportDialog_, &SnapCoveRecordExportDialog::cancelRequested, this,
            [this]
            {
                if (snapCoveRecorder_->isExporting())
                {
                    snapCoveRecorder_->cancelExport();
                }
                else
                {
                    snapCoveCloseWindows();
                    snapCoveActive_ = false;
                }
            });
    connect(snapCoveExportDialog_, &SnapCoveRecordExportDialog::completeDismissed, this,
            [this]
            {
                snapCoveCloseWindows();
                snapCoveActive_ = false;
            });
    snapCoveExportDialog_->attachToScreen();
    snapCoveExportDialog_->setProgress(0, int(SnapCoveRecordExportStage::VideoTrack));

    const bool gif = config.encodeFormat == SnapCoveRecordEncodeFormat::Gif;
    const QString exportDirectory = snapCoveResolveExportDirectory(
        snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.record.quickDirectory"),
                            QString())
            .toString());
    snapCoveLastExportPath_ = snapCoveUniqueExportPath(
        QDir(exportDirectory),
        QStringLiteral("SnapCove-record-%1").arg(QDateTime::currentMSecsSinceEpoch()),
        gif ? QStringLiteral("gif") : QStringLiteral("mp4"));
    const bool started =
        gif ? snapCoveRecorder_->exportToGif(snapCoveLastExportPath_, config.qualityLevel)
            : snapCoveRecorder_->exportToVideo(snapCoveLastExportPath_, config.qualityLevel);
    if (!started)
    {
        snapCoveExportDialog_->showError(
            snapCoveText(QStringLiteral("record.export.startFailed"),
                         QStringLiteral("无法启动导出，请检查录制文件或磁盘空间")));
    }
}

void SnapCoveRecordService::snapCoveShowExportError(const QString& message)
{
    if (snapCoveExportDialog_)
    {
        snapCoveExportDialog_->hide();
        snapCoveExportDialog_->deleteLater();
        snapCoveExportDialog_ = nullptr;
    }
    auto* dialog = new SnapCoveRecordExportDialog(snapCoveTranslation_);
    snapCoveExportDialog_ = dialog;
    connect(dialog, &SnapCoveRecordExportDialog::cancelRequested, this,
            [this]
            {
                snapCoveCloseWindows();
                snapCoveActive_ = false;
            });
    connect(dialog, &SnapCoveRecordExportDialog::completeDismissed, this,
            [this]
            {
                snapCoveCloseWindows();
                snapCoveActive_ = false;
            });
    dialog->showError(message.isEmpty() ? snapCoveText(QStringLiteral("record.export.failed"),
                                                       QStringLiteral("导出失败"))
                                        : message);
    dialog->attachToScreen();
}

QString SnapCoveRecordService::snapCoveQuickExportPath(const QString& extension) const
{
    const QString directory =
        snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.record.quickDirectory"),
                            QString())
            .toString();
    QDir dir(snapCoveResolveExportDirectory(directory));
    return snapCoveUniqueExportPath(
        dir, QStringLiteral("SnapCove-%1").arg(QDateTime::currentMSecsSinceEpoch()), extension);
}

void SnapCoveRecordService::cancelActive()
{
    if (snapCoveRecorder_->isRecording())
    {
        snapCoveCancelPending_ = true;
        snapCoveRecording_ = false;
        snapCoveRecorder_->stopRecording();
    }
    else if (snapCoveRecorder_->isExporting())
    {
        snapCoveRecorder_->cancelExport();
    }
    snapCoveCountdownTimer_.stop();
    snapCoveCountingDown_ = false;
    snapCoveCloseWindows();
    snapCoveActive_ = false;
}

void SnapCoveRecordService::snapCoveCloseWindows()
{
    snapCoveTopmostTimer_.stop();
    snapCoveCameraPreviewTimer_.stop();
    snapCoveCameraPreviewMoveTimer_.stop();
    snapCoveCameraPreviewSuppressed_ = false;
    snapCoveRecorder_->setOverlayMask(QRect(), false);
    if (snapCoveWindow_)
    {
        snapCoveWindow_->hide();
        snapCoveWindow_->deleteLater();
        snapCoveWindow_ = nullptr;
    }
    if (snapCoveExportDialog_)
    {
        snapCoveExportDialog_->hide();
        snapCoveExportDialog_->deleteLater();
        snapCoveExportDialog_ = nullptr;
    }
    if (snapCoveFrame_)
    {
        snapCoveFrame_->hide();
        snapCoveFrame_->deleteLater();
        snapCoveFrame_ = nullptr;
    }
    if (snapCoveCameraPreview_)
    {
        QWidget* preview = snapCoveCameraPreview_.data();
        snapCoveCameraPreview_ = nullptr;
        preview->hide();
        delete preview;
    }

    snapCoveTrimProcessMemory();
}

}
