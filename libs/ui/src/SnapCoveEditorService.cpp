// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 编辑器服务实现

#include <snapcove/SnapCoveEditorService.h>

#include <snapcove/SnapCoveAnnotationDocument.h>
#include <snapcove/SnapCoveConfigServiceInterface.h>
#include <snapcove/SnapCoveCrashHandler.h>
#include <snapcove/SnapCoveEditorWindow.h>
#include <snapcove/SnapCoveEventBusInterface.h>
#include <snapcove/SnapCoveHistoryServiceInterface.h>
#include <snapcove/SnapCoveInlineHost.h>
#if defined(Q_OS_LINUX)
#include <snapcove/SnapCoveLinuxSession.h>
#endif
#include <snapcove/SnapCoveLog.h>

#include <QCoreApplication>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScreen>
#include <QWindow>

#include <algorithm>

namespace snapcove
{

SnapCoveEditorService::SnapCoveEditorService(SnapCoveAnnotationRegistryInterface* registry,
                                             SnapCoveOutputServiceInterface* output,
                                             SnapCoveConfigServiceInterface* config,
                                             SnapCoveTranslationInterface* translation,
                                             SnapCoveHistoryServiceInterface* history,
                                             SnapCoveEventBusInterface* events, QObject* parent)
    : QObject(parent), snapCoveRegistry_(registry), snapCoveOutput_(output),
      snapCoveConfig_(config), snapCoveTranslation_(translation), snapCoveHistory_(history),
      snapCoveEvents_(events)
{
}

SnapCoveEditorService::~SnapCoveEditorService()
{
    closeAll();
}

bool SnapCoveEditorService::openEditor(const SnapCoveEditorRequest& request, QString* error)
{
    if (request.image.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("编辑器图像为空");
        }
        return false;
    }
    if (!snapCoveRegistry_)
    {
        if (error)
        {
            *error = QStringLiteral("标注工具注册表不可用");
        }
        return false;
    }

    const QByteArray traceLine = QStringLiteral("app: openEditor %1 inline=%2")
                                     .arg(request.sourceId)
                                     .arg(request.inlineMode)
                                     .toUtf8();
    SnapCoveCrashHandler::recordTrace(traceLine.constData());

    QWidget* host = nullptr;
#if defined(Q_OS_LINUX)
    if (request.inlineMode && !request.inlineGeometryDip.isEmpty() && snapCoveIsWaylandSession())
    {
        const QRect inlineRect = request.inlineGeometryDip.normalized();
        QScreen* screen = QGuiApplication::screenAt(inlineRect.center());
        if (!screen)
        {
            screen = QGuiApplication::primaryScreen();
        }
        if (screen && screen->geometry().contains(inlineRect))
        {
            auto* inlineHost = new SnapCoveInlineHost(screen);
            inlineHost->createWinId();
            if (QWindow* handle = inlineHost->windowHandle())
            {
                handle->setScreen(screen);
            }
            inlineHost->setGeometry(screen->geometry());
            inlineHost->show();
            host = inlineHost;
            SNAPCOVE_LOG_INFO(logcategory::Ui,
                              QStringLiteral("内联标注使用 Wayland 宿主窗口: %1x%2")
                                  .arg(screen->geometry().width())
                                  .arg(screen->geometry().height()));
        }
        else
        {
            SNAPCOVE_LOG_WARN(logcategory::Ui,
                              QStringLiteral("选区跨越多个屏幕，无法使用 Wayland 内联宿主窗口"));
        }
    }
#endif

    auto* window = new SnapCoveEditorWindow(snapCoveRegistry_, snapCoveOutput_, snapCoveConfig_,
                                            snapCoveTranslation_, snapCoveHistory_, request, host,
                                            snapCoveEvents_);
    snapCoveWindows_.append(QPointer<SnapCoveEditorWindow>(window));
    connect(window, &QObject::destroyed, this, [this] { snapCovePrune(); });
    if (request.onClosed)
    {
        const std::function<void()> onClosed = request.onClosed;
        connect(window, &SnapCoveEditorWindow::closed, this, [onClosed] { onClosed(); });
    }
    window->show();
    window->raise();
    if (!request.inlineMode)
    {
        window->activateWindow();
    }

    SNAPCOVE_LOG_INFO(logcategory::Ui, QStringLiteral("打开标注编辑器: %1x%2 source=%3 inline=%4")
                                           .arg(request.image.width())
                                           .arg(request.image.height())
                                           .arg(request.sourceId)
                                           .arg(request.inlineMode));
    return true;
}

bool SnapCoveEditorService::openEditorForFile(const QString& imagePath, QString* error)
{
    if (imagePath.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("图片路径为空");
        }
        return false;
    }
    const QFileInfo info(imagePath);
    if (!info.exists() || !info.isFile())
    {
        if (error)
        {
            *error = QStringLiteral("图片不存在: %1").arg(imagePath);
        }
        return false;
    }

    QImage image(imagePath);
    if (image.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("无法读取图片: %1").arg(imagePath);
        }
        return false;
    }

    SnapCoveEditorRequest request;
    request.image = image;
    request.sourceId = QStringLiteral("file");
    request.imagePath = info.absoluteFilePath();

    QJsonObject document;
    bool found = false;
    QString sidecarError;
    if (snapCoveReadAnnotationSidecar(request.imagePath, &document, &found, &sidecarError))
    {
        if (found)
        {
            request.annotationJson =
                QString::fromUtf8(QJsonDocument(document).toJson(QJsonDocument::Compact));
        }
    }
    else
    {
        SNAPCOVE_LOG_WARN(logcategory::Ui,
                          QStringLiteral("读取标注 sidecar 失败: %1").arg(sidecarError));
    }

    return openEditor(request, error);
}

int SnapCoveEditorService::editorCount() const
{
    int count = 0;
    for (const QPointer<SnapCoveEditorWindow>& window : snapCoveWindows_)
    {
        if (!window.isNull())
        {
            ++count;
        }
    }
    return count;
}

void SnapCoveEditorService::closeAll()
{
    const QVector<QPointer<SnapCoveEditorWindow>> windows = snapCoveWindows_;
    snapCoveWindows_.clear();
    SnapCoveCrashHandler::recordTrace("app: closeAll");
    for (const QPointer<SnapCoveEditorWindow>& window : windows)
    {
        if (!window.isNull())
        {
            window->closeWithoutPrompt();
        }
        if (!window.isNull())
        {
            delete window.data();
        }
    }
}

bool SnapCoveEditorService::navigateShotHistory(int delta, QString* error)
{
    if (error)
    {
        error->clear();
    }
    if (delta == 0)
    {
        return false;
    }
    for (int index = snapCoveWindows_.size() - 1; index >= 0; --index)
    {
        SnapCoveEditorWindow* window = snapCoveWindows_.at(index).data();
        if (!window || window->isClosing() || !window->isVisible())
        {
            continue;
        }
        return window->navigateShotHistory(delta, error);
    }

    if (delta < 0 && snapCoveHistory_ && snapCoveHistory_->isEnabled())
    {
        QString historyError;
        const QVector<SnapCoveHistoryRecord> records =
            snapCoveHistory_->records(QString(), 1, 0, &historyError);
        if (records.isEmpty())
        {
            if (error)
            {
                *error =
                    historyError.isEmpty() ? QStringLiteral("没有可用的截图记录") : historyError;
            }
            return false;
        }
        const SnapCoveHistoryRecord record = records.first();
        QImage desktop;
        if (!record.desktopPath.isEmpty() && !record.selectionRect.isEmpty())
        {
            desktop = QImage(record.desktopPath);
        }
        QImage image;
        if (!desktop.isNull() && !record.selectionRect.isEmpty())
        {
            const QRect selection = record.selectionRect.normalized().intersected(desktop.rect());
            if (!selection.isEmpty())
            {
                image = desktop.copy(selection);
            }
        }
        if (image.isNull())
        {
            image = QImage(record.imagePath);
        }
        if (image.isNull())
        {
            if (error)
            {
                *error = QStringLiteral("无法读取历史截图: %1").arg(record.imagePath);
            }
            return false;
        }

        SnapCoveEditorRequest request;
        request.image = image;
        request.imagePath = record.imagePath;
        request.sourceId = QStringLiteral("history");
        request.historyRecordId = record.id;
        if (!desktop.isNull() && !record.selectionRect.isEmpty())
        {
            request.desktopImage = desktop;
            request.desktopGeometryPhysical = QRect(record.desktopOrigin, desktop.size());
            request.selectionPhysical = record.selectionRect.translated(record.desktopOrigin);
            request.historySnapshot.desktopImage = desktop;
            request.historySnapshot.desktopOrigin = record.desktopOrigin;
            request.historySnapshot.selectionRect = record.selectionRect;
        }
        if (snapCoveHistory_)
        {
            request.annotationJson = snapCoveHistory_->annotationJson(record.id);
        }
        const QString prefix = QStringLiteral("snapcove.plugins.com.snapcove.screenshot.");
        request.allowShotHistoryBrowse =
            snapCoveConfigValue(snapCoveConfig_, prefix + QStringLiteral("allowShotHistoryBrowse"),
                                true)
                .toBool();
        request.shotHistoryCount = std::clamp(
            snapCoveConfigValue(snapCoveConfig_, prefix + QStringLiteral("historyShotsCount"), 100)
                .toInt(),
            0, 1000);
        const QKeySequence prevKey = QKeySequence::fromString(
            snapCoveConfigValue(snapCoveConfig_, prefix + QStringLiteral("historyShotPrevKey"),
                                QStringLiteral("["))
                .toString(),
            QKeySequence::PortableText);
        if (!prevKey.isEmpty())
        {
            request.shotHistoryPrevKey = prevKey;
        }
        const QKeySequence nextKey = QKeySequence::fromString(
            snapCoveConfigValue(snapCoveConfig_, prefix + QStringLiteral("historyShotNextKey"),
                                QStringLiteral("]"))
                .toString(),
            QKeySequence::PortableText);
        if (!nextKey.isEmpty())
        {
            request.shotHistoryNextKey = nextKey;
        }
        return openEditor(request, error);
    }
    if (error)
    {
        *error = QStringLiteral("没有可用的标注编辑器");
    }
    return false;
}

void SnapCoveEditorService::closeForSource(const QString& sourceId)
{
    if (sourceId.isEmpty())
    {
        return;
    }
    const QVector<QPointer<SnapCoveEditorWindow>> windows = snapCoveWindows_;
    const QByteArray traceLine = QStringLiteral("app: closeForSource %1 count=%2")
                                     .arg(sourceId)
                                     .arg(static_cast<int>(windows.size()))
                                     .toUtf8();
    SnapCoveCrashHandler::recordTrace(traceLine.constData());
    for (const QPointer<SnapCoveEditorWindow>& window : windows)
    {
        if (!window.isNull() && window->sourceId() == sourceId && !window->isClosing())
        {
            window->closeWithoutPrompt();
        }
    }
}

void SnapCoveEditorService::snapCovePrune()
{
    for (int index = snapCoveWindows_.size() - 1; index >= 0; --index)
    {
        if (snapCoveWindows_.at(index).isNull())
        {
            snapCoveWindows_.removeAt(index);
        }
    }
}

}
