// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : 弹出层管理与圆角菜单实现

#include <snapcove/SnapCovePopupLayer.h>

#include <snapcove/SnapCoveWindowLevel.h>

#include <QApplication>
#include <QChildEvent>
#include <QEvent>
#include <QAction>
#include <QMenu>
#include <QPointer>
#include <QSet>
#include <QTimer>
#include <QWidget>

namespace snapcove
{

namespace
{

bool snapCoveIsTopmostChrome(QWidget* widget)
{
    if (!widget)
    {
        return false;
    }
    return widget->property("snapCoveCaptureChrome").toBool() ||
           widget->objectName().startsWith(QLatin1String("snapCoveInline"));
}

bool snapCoveHasTopmostHost(QWidget* widget)
{
    for (QWidget* host = widget ? widget->parentWidget() : nullptr; host;
         host = host->parentWidget())
    {
        if (snapCoveIsTopmostChrome(host))
        {
            return true;
        }
    }
    return false;
}

bool snapCoveHasVisibleCaptureChrome()
{
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (widget && widget->isVisible() && snapCoveIsTopmostChrome(widget))
        {
            return true;
        }
    }
    return false;
}

bool snapCoveIsTransientPopup(QWidget* widget)
{
    if (!widget || !widget->isWindow())
    {
        return false;
    }
    if (qobject_cast<QMenu*>(widget))
    {
        return true;
    }
    if (widget->property("snapCoveTransientPopup").toBool() ||
        widget->property("snapCovePromotePopup").toBool())
    {
        return true;
    }
    const Qt::WindowType type = widget->windowType();
    return type == Qt::Popup || type == Qt::ToolTip;
}

bool snapCoveShouldPromote(QWidget* widget)
{
    if (!snapCoveIsTransientPopup(widget) || widget->property("snapCoveKeepNormalLayer").toBool())
    {
        return false;
    }
    const bool marked = widget->property("snapCovePromotePopup").toBool();
    if (marked || snapCoveHasTopmostHost(widget))
    {
        return true;
    }
    if (!snapCoveHasVisibleCaptureChrome())
    {
        return false;
    }
    return true;
}

void snapCovePromotePopup(QWidget* widget)
{
    if (!widget || !widget->isVisible() || !widget->testAttribute(Qt::WA_WState_Created))
    {
        return;
    }
    snapcove::setWindowTopmost(quintptr(widget->winId()), true);
    widget->raise();
}

void snapCoveSchedulePromote(QWidget* widget)
{
    QPointer<QWidget> guard(widget);
    QTimer::singleShot(0, qApp,
                       [guard]()
                       {
                           if (!guard || !guard->isVisible() || !snapCoveShouldPromote(guard))
                           {
                               return;
                           }
                           snapCovePromotePopup(guard);
                       });
    QTimer::singleShot(40, qApp,
                       [guard]()
                       {
                           if (!guard || !guard->isVisible() || !snapCoveShouldPromote(guard))
                           {
                               return;
                           }
                           snapCovePromotePopup(guard);
                       });
}

}

void SnapCovePopupLayer::install()
{
    static bool installed = false;
    if (installed || !qApp)
    {
        return;
    }
    static SnapCovePopupLayer layer;
    qApp->installEventFilter(&layer);
    installed = true;
}

void SnapCovePopupLayer::promoteVisiblePopups()
{
    if (!qApp)
    {
        return;
    }
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (!widget || !widget->isVisible() || !snapCoveShouldPromote(widget))
        {
            continue;
        }
        snapCovePromotePopup(widget);
    }
}


namespace
{

void snapCoveApplyRoundedMenuRecursive(QMenu* current, QSet<QMenu*>& visited)
{
    if (!current || visited.contains(current))
    {
        return;
    }
    visited.insert(current);
    current->setProperty("snapCoveRoundedMenu", true);
    current->setAttribute(Qt::WA_TranslucentBackground, true);
    if (!current->isVisible())
    {
        const Qt::WindowFlags flags = current->windowFlags();
        if (!(flags & Qt::FramelessWindowHint) || !(flags & Qt::NoDropShadowWindowHint))
        {
            current->setWindowFlags(flags | Qt::FramelessWindowHint |
                                    Qt::NoDropShadowWindowHint);
        }
    }
    const QPalette pal = current->palette();
    const bool dark = pal.color(QPalette::Window).lightness() < 128;
    const QString background = dark ? QStringLiteral("#1e2127") : QStringLiteral("#ffffff");
    const QString border = dark ? QStringLiteral("#2f333b") : QStringLiteral("#e5e8ee");
    const QString text = dark ? QStringLiteral("#e8eaef") : QStringLiteral("#171d28");
    const QString selected = QStringLiteral("#3b82f6");
    const QString qss =
        QStringLiteral("QMenu { background-color: %1; border: 1px solid %2;"
                       " border-radius: 8px; padding: 4px; }"
                       "QMenu::item { background: transparent; color: %3;"
                       " padding: 6px 22px 6px 12px; border-radius: 5px; }"
                       "QMenu::item:selected { background-color: %4; color: #ffffff; }"
                       "QMenu::item:disabled { color: #8b93a1; }"
                       "QMenu::separator { height: 1px; background: %2;"
                       " margin: 4px 8px; }")
            .arg(background, border, text, selected);
    if (current->styleSheet() != qss)
    {
        current->setStyleSheet(qss);
    }
    if (!current->property("snapCoveRoundedMenuHooked").toBool())
    {
        current->setProperty("snapCoveRoundedMenuHooked", true);
        QObject::connect(current, &QMenu::aboutToShow, current,
                         [current]() { snapCoveApplyRoundedMenu(current); });
    }
    for (QAction* action : current->actions())
    {
        if (QMenu* submenu = action ? action->menu() : nullptr)
        {
            snapCoveApplyRoundedMenuRecursive(submenu, visited);
        }
    }
}

}

void snapCoveApplyRoundedMenu(QMenu* menu)
{
    if (!menu)
    {
        return;
    }
    QSet<QMenu*> visited;
    snapCoveApplyRoundedMenuRecursive(menu, visited);
}

bool SnapCovePopupLayer::eventFilter(QObject* watched, QEvent* event)
{
    if (!qApp || !event)
    {
        return QObject::eventFilter(watched, event);
    }
    const QEvent::Type type = event->type();
    if (type == QEvent::Polish || type == QEvent::PolishRequest ||
        type == QEvent::ChildAdded || type == QEvent::ShowToParent)
    {
        if (auto* menu = qobject_cast<QMenu*>(watched))
        {
            snapCoveApplyRoundedMenu(menu);
        }
        if (type == QEvent::ChildAdded)
        {
            if (auto* childEvent = static_cast<QChildEvent*>(event))
            {
                QObject* child = childEvent->child();
                if (auto* childMenu = qobject_cast<QMenu*>(child))
                {
                    snapCoveApplyRoundedMenu(childMenu);
                }
                else if (auto* action = qobject_cast<QAction*>(child))
                {
                    if (QMenu* actionMenu = action->menu())
                    {
                        snapCoveApplyRoundedMenu(actionMenu);
                    }
                }
            }
        }
    }
    if (type != QEvent::Show)
    {
        return QObject::eventFilter(watched, event);
    }
    auto* widget = qobject_cast<QWidget*>(watched);
    if (!widget || !snapCoveIsTransientPopup(widget))
    {
        return QObject::eventFilter(watched, event);
    }

    if (snapCoveShouldPromote(widget))
    {
        snapCoveSchedulePromote(widget);
    }
    return QObject::eventFilter(watched, event);
}

}
