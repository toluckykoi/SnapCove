// @Author      ：幸运锦鲤
// @Time        : 2027-01-02
// @version     : C++
// @Update time : 2027-01-02
// @Description : 设置对话框承载宿主窗口实现

#include <snapcove/SnapCoveSettingsHost.h>

#include <QChildEvent>
#include <QEvent>
#include <QGuiApplication>
#include <QRegion>
#include <QResizeEvent>
#include <QScreen>
#include <QShowEvent>
#include <QWindow>

#include <snapcove/SnapCoveSettingsDialog.h>

namespace snapcove
{

SnapCoveSettingsHost::SnapCoveSettingsHost(QScreen* target, QWidget* parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint),
      snapCoveTarget_(target)
{
    setObjectName(QStringLiteral("snapCoveSettingsHost"));
    setWindowTitle(QStringLiteral("SnapCove Settings Host"));
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setMinimumSize(1, 1);
}

QScreen* SnapCoveSettingsHost::snapCoveTargetScreen() const
{
    return snapCoveTarget_;
}

QPoint SnapCoveSettingsHost::snapCoveGlobalOrigin() const
{
    if (!snapCoveTarget_)
    {
        return QPoint(0, 0);
    }
    const QRect screenRect = snapCoveTarget_->geometry();
    return screenRect.topLeft()
        + QPoint(qMax(0, screenRect.width() - width()), qMax(0, screenRect.height() - height()));
}

QPoint SnapCoveSettingsHost::snapCoveMapFromGlobal(const QPoint& globalPos) const
{
    return globalPos - snapCoveGlobalOrigin();
}

QPoint SnapCoveSettingsHost::snapCoveMapToGlobal(const QPoint& hostPos) const
{
    return snapCoveGlobalOrigin() + hostPos;
}

void SnapCoveSettingsHost::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (QWindow* handle = windowHandle())
    {
        if (snapCoveTarget_)
        {
            handle->setScreen(snapCoveTarget_);
        }
    }
    snapCoveApplyHostGeometry();
    const QRegion dirty = snapCoveStaleRegion_.united(snapCoveMaskRegion_);
    update(dirty.isEmpty() ? rect() : dirty);
}

void SnapCoveSettingsHost::moveEvent(QMoveEvent* event)
{
    QWidget::moveEvent(event);
    snapCoveSyncChildren();
    snapCoveRefreshMask();
}

void SnapCoveSettingsHost::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    snapCoveSyncChildren();
    snapCoveRefreshMask();
}

void SnapCoveSettingsHost::snapCoveApplyHostGeometry()
{
    QScreen* screen =
        snapCoveTarget_.data() ? snapCoveTarget_.data() : QGuiApplication::primaryScreen();
    if (!screen)
    {
        return;
    }
    if (windowState() & Qt::WindowMaximized)
    {
        return;
    }
    const QRect area = screen->geometry();
    setWindowState((windowState() & ~Qt::WindowMinimized) | Qt::WindowMaximized);
    setGeometry(area);
}

void SnapCoveSettingsHost::snapCoveSyncChildren()
{
    const auto children = findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly);
    for (QWidget* child : children)
    {
        if (auto* dialog = qobject_cast<SnapCoveSettingsDialog*>(child))
        {
            dialog->snapCoveApplyGlobalGeometry();
        }
    }
}

void SnapCoveSettingsHost::snapCoveRefreshMask()
{
    QRegion region;
    int visibleCount = 0;
    const auto children = findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly);
    for (QWidget* child : children)
    {
        if (!child || child->isHidden())
        {
            continue;
        }
        ++visibleCount;
        if (child->testAttribute(Qt::WA_TransparentForMouseEvents))
        {
            continue;
        }
        region = region.united(child->geometry());
    }

    if (visibleCount == 0)
    {
        snapCoveStaleRegion_ = snapCoveStaleRegion_.united(snapCoveMaskRegion_);
        snapCoveMaskRegion_ = QRegion();
        if (!isHidden())
        {
            hide();
        }
        return;
    }

    const QRegion newRegion = region.isEmpty() ? QRegion(QRect(-1, -1, 1, 1)) : region;
    const bool wasHidden = isHidden();
    const QRegion dirty = snapCoveMaskRegion_.united(newRegion).united(snapCoveStaleRegion_);
    if (wasHidden)
    {
        show();
    }
    if (QWindow* handle = windowHandle())
    {
        handle->setMask(newRegion);
    }
    if (wasHidden || dirty != snapCoveMaskRegion_)
    {
        update(dirty);
    }
    snapCoveStaleRegion_ = QRegion();
    snapCoveMaskRegion_ = newRegion;
    raise();
}

void SnapCoveSettingsHost::childEvent(QChildEvent* event)
{
    QWidget::childEvent(event);
    if (!event->child() || !event->child()->isWidgetType())
    {
        return;
    }
    if (event->added())
    {
        event->child()->installEventFilter(this);
    }
    else if (event->removed())
    {
        event->child()->removeEventFilter(this);
    }
}

bool SnapCoveSettingsHost::eventFilter(QObject* watched, QEvent* event)
{
    switch (event->type())
    {
    case QEvent::Move:
    case QEvent::Resize:
    case QEvent::Show:
    case QEvent::Hide:
    case QEvent::ShowToParent:
    case QEvent::HideToParent:
        snapCoveRefreshMask();
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

}
