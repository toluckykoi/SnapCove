// @Author      ：幸运锦鲤
// @Time        : 2027-01-01
// @version     : C++
// @Update time : 2027-01-01
// @Description : 内联标注宿主窗口实现

#include <snapcove/SnapCoveInlineHost.h>

#include <QApplication>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMoveEvent>
#include <QResizeEvent>
#include <QScreen>
#include <QShowEvent>
#include <QWindow>

namespace snapcove
{

SnapCoveInlineHost::SnapCoveInlineHost(QScreen* target, QWidget* parent)
    : QWidget(parent, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint), snapCoveTarget_(target)
{
    setObjectName(QStringLiteral("snapCoveInlineHost"));
    setWindowTitle(QStringLiteral("SnapCove Inline Host"));
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_ShowWithoutActivating, false);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setProperty("snapCoveCaptureChrome", true);
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(1, 1);
}

QScreen* SnapCoveInlineHost::snapCoveTargetScreen() const
{
    return snapCoveTarget_;
}

QPoint SnapCoveInlineHost::snapCoveGlobalOrigin() const
{
    if (!snapCoveTarget_)
    {
        return QPoint(0, 0);
    }
    const QRect screenRect = snapCoveTarget_->geometry();
    return screenRect.topLeft() +
           QPoint(qMax(0, screenRect.width() - width()), qMax(0, screenRect.height() - height()));
}

QPoint SnapCoveInlineHost::snapCoveMapFromGlobal(const QPoint& global) const
{
    return global - snapCoveGlobalOrigin();
}

QRect SnapCoveInlineHost::snapCoveMapFromGlobal(const QRect& global) const
{
    return global.translated(-snapCoveGlobalOrigin());
}

void SnapCoveInlineHost::showEvent(QShowEvent* event)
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
}

void SnapCoveInlineHost::moveEvent(QMoveEvent* event)
{
    QWidget::moveEvent(event);
    Q_EMIT snapCoveHostGeometryChanged();
}

void SnapCoveInlineHost::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    Q_EMIT snapCoveHostGeometryChanged();
}

void SnapCoveInlineHost::snapCoveApplyHostGeometry()
{
    QScreen* screen = snapCoveTarget_ ? snapCoveTarget_ : QGuiApplication::primaryScreen();
    if (!screen)
    {
        return;
    }
    const QRect area = screen->geometry();
    if (!(windowState() & Qt::WindowMaximized) || size() != area.size())
    {
        setWindowState((windowState() & ~Qt::WindowMinimized) | Qt::WindowMaximized);
        setGeometry(area);
    }
}

void SnapCoveInlineHost::setSnapCoveKeyTarget(QWidget* target)
{
    snapCoveKeyTarget_ = target;
}

void SnapCoveInlineHost::keyPressEvent(QKeyEvent* event)
{
    if (!snapCoveForwardingKey_ && snapCoveKeyTarget_ && snapCoveKeyTarget_->isVisible())
    {
        snapCoveForwardingKey_ = true;
        QApplication::sendEvent(snapCoveKeyTarget_, event);
        snapCoveForwardingKey_ = false;
        if (event->isAccepted())
        {
            return;
        }
    }
    QWidget::keyPressEvent(event);
}

void SnapCoveInlineHost::keyReleaseEvent(QKeyEvent* event)
{
    if (!snapCoveForwardingKey_ && snapCoveKeyTarget_ && snapCoveKeyTarget_->isVisible())
    {
        snapCoveForwardingKey_ = true;
        QApplication::sendEvent(snapCoveKeyTarget_, event);
        snapCoveForwardingKey_ = false;
        if (event->isAccepted())
        {
            return;
        }
    }
    QWidget::keyReleaseEvent(event);
}

}
