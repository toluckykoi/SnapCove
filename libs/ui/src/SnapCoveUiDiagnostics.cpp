// @Author      ：幸运锦鲤
// @Time        : 2026-11-22
// @version     : C++
// @Update time : 2026-12-23
// @Description : UI 事件跟踪诊断实现

#include <snapcove/SnapCoveUiDiagnostics.h>

#include <snapcove/SnapCoveCrashHandler.h>

#include <QCoreApplication>
#include <QEvent>
#include <QObject>
#include <QWidget>

#include <cstdio>

namespace snapcove
{

namespace
{

const char* snapCoveEventName(QEvent::Type type)
{
    switch (type)
    {
    case QEvent::Destroy:
        return "Destroy";
    case QEvent::Hide:
        return "Hide";
    case QEvent::Show:
        return "Show";
    case QEvent::Close:
        return "Close";
    case QEvent::Polish:
        return "Polish";
    case QEvent::PolishRequest:
        return "PolishRequest";
    case QEvent::StyleChange:
        return "StyleChange";
    case QEvent::PaletteChange:
        return "PaletteChange";
    case QEvent::ApplicationPaletteChange:
        return "ApplicationPaletteChange";
    case QEvent::ChildPolished:
        return "ChildPolished";
    case QEvent::ChildAdded:
        return "ChildAdded";
    case QEvent::ChildRemoved:
        return "ChildRemoved";
    case QEvent::DeferredDelete:
        return "DeferredDelete";
    default:
        return "Event";
    }
}

bool snapCoveTraced(QEvent::Type type)
{
    switch (type)
    {
    case QEvent::Destroy:
    case QEvent::Hide:
    case QEvent::Show:
    case QEvent::Close:
    case QEvent::Polish:
    case QEvent::PolishRequest:
    case QEvent::StyleChange:
    case QEvent::PaletteChange:
    case QEvent::ApplicationPaletteChange:
    case QEvent::ChildPolished:
    case QEvent::ChildAdded:
    case QEvent::ChildRemoved:
    case QEvent::DeferredDelete:
        return true;
    default:
        return false;
    }
}

class SnapCoveUiEventTrace final : public QObject
{
  public:
    explicit SnapCoveUiEventTrace(QObject* parent) : QObject(parent) {}

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        const QEvent::Type type = event->type();
        if (!snapCoveTraced(type))
        {
            return false;
        }
        const char* className = watched ? watched->metaObject()->className() : "null";
        char line[192];
        auto* widget = qobject_cast<QWidget*>(watched);
        auto* parent = widget ? widget->parentWidget() : nullptr;
        std::snprintf(line, sizeof(line), "%s %s(0x%p) parent=%s(0x%p)", snapCoveEventName(type),
                      className, static_cast<void*>(watched),
                      parent ? parent->metaObject()->className() : "-", static_cast<void*>(parent));
        SnapCoveCrashHandler::recordTrace(line);
        return false;
    }
};

}

void snapCoveInstallUiEventTrace()
{
    if (auto* application = QCoreApplication::instance())
    {
        application->installEventFilter(new SnapCoveUiEventTrace(application));
    }
}

}
