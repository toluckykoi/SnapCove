// @Author      ：幸运锦鲤
// @Time        : 2026-11-22
// @version     : C++
// @Update time : 2026-12-23
// @Description : 自定义工具提示实现

#include <snapcove/SnapCoveToolTip.h>

#include <snapcove/SnapCoveWindowLevel.h>

#include <QApplication>
#include <QColor>
#include <QCursor>
#include <QEvent>
#include <QFont>
#include <QFontMetrics>
#include <QHelpEvent>
#include <QLabel>
#include <QMargins>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QScreen>
#include <QTimer>
#include <QToolTip>

namespace snapcove
{

namespace
{

constexpr int snapCoveTipPaddingH = 10;
constexpr int snapCoveTipPaddingV = 6;
constexpr int snapCoveTipRadius = 8;
constexpr int snapCoveTipGap = 8;
constexpr qreal snapCoveTipBorderAlpha = 0.14;

bool snapCoveTipDarkTheme = false;

QColor snapCoveTipBackgroundColor()
{
    return snapCoveTipDarkTheme ? QColor(0x1e, 0x21, 0x27) : QColor(0xff, 0xff, 0xff);
}

QColor snapCoveTipBorderColor()
{
    return snapCoveTipDarkTheme ? QColor(0x2f, 0x33, 0x3b) : QColor(0xe5, 0xe8, 0xee);
}

QColor snapCoveTipTextColor()
{
    return snapCoveTipDarkTheme ? QColor(0xe8, 0xea, 0xef) : QColor(0x17, 0x1d, 0x28);
}

class SnapCoveTipLabel final : public QWidget
{
  public:
    explicit SnapCoveTipLabel(const QString& text) : QWidget(nullptr, Qt::ToolTip)
    {
        setObjectName(QStringLiteral("snapCoveTipLabel"));
        setProperty("snapCovePromotePopup", true);
        setWindowFlag(Qt::FramelessWindowHint, true);
        setWindowFlag(Qt::WindowStaysOnTopHint, true);
        setWindowFlag(Qt::NoDropShadowWindowHint, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setAttribute(Qt::WA_ShowWithoutActivating, true);
        setAttribute(Qt::WA_DeleteOnClose, true);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        snapCoveText_ = text;
        snapCoveUpdateGeometry();
    }

    void snapCoveUpdateGeometry()
    {
        QFont font = QGuiApplication::font();
        font.setPointSizeF(10.5);
        setFont(font);
        QFontMetrics metrics(font);
        const QSize textSize = metrics.size(0, snapCoveText_);
        const QSize content = textSize + QSize(snapCoveTipPaddingH * 2, snapCoveTipPaddingV * 2);
        setFixedSize(content + QSize(2, 2));
        update();
    }

  protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        QPainterPath path;
        path.addRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), snapCoveTipRadius,
                            snapCoveTipRadius);
        painter.fillPath(path, snapCoveTipBackgroundColor());
        QPen pen(snapCoveTipBorderColor());
        pen.setCosmetic(true);
        painter.setPen(pen);
        painter.drawPath(path);

        painter.setPen(QPen(snapCoveTipTextColor()));
        painter.setFont(font());
        painter.drawText(rect(), Qt::AlignCenter, snapCoveText_);
    }

  private:
    QString snapCoveText_;
};

QPointer<QWidget> snapCoveActiveTip;
QPointer<QWidget> snapCoveActiveTipHost;

void snapCoveHideTip()
{
    if (snapCoveActiveTip)
    {
        snapCoveActiveTip->close();
    }
    snapCoveActiveTip.clear();
    snapCoveActiveTipHost.clear();
}

void snapCoveRevalidateTip()
{
    if (!snapCoveActiveTip)
    {
        snapCoveActiveTipHost.clear();
        return;
    }
    QWidget* host = snapCoveActiveTipHost.data();
    if (!host)
    {
        snapCoveHideTip();
        return;
    }
    const QPoint cursor = QCursor::pos();
    QWidget* hostWindow = host->window();
    if (hostWindow && hostWindow->isVisible() && hostWindow->frameGeometry().contains(cursor))
    {
        return;
    }
    if (host->isVisible() && host->rect().contains(host->mapFromGlobal(cursor)))
    {
        return;
    }
    snapCoveHideTip();
}

void snapCoveShowTip(const QHelpEvent* helpEvent, QWidget* widget, const QString& text)
{
    if (text.isEmpty() || !widget)
    {
        return;
    }

    if (snapCoveActiveTip && snapCoveActiveTip->property("snapCoveTipHost").value<quintptr>() ==
                                 reinterpret_cast<quintptr>(widget))
    {
        snapcove::setWindowTopmost(quintptr(snapCoveActiveTip->winId()), true);
        snapCoveActiveTip->raise();
        return;
    }
    snapCoveHideTip();

    auto* tip = new SnapCoveTipLabel(text);
    tip->setProperty("snapCoveTipHost",
                     QVariant::fromValue<quintptr>(reinterpret_cast<quintptr>(widget)));
    snapCoveActiveTipHost = widget;
    tip->snapCoveUpdateGeometry();

    QPoint pos = helpEvent->globalPos();
    pos += QPoint(snapCoveTipGap, snapCoveTipGap);
    if (QScreen* screen = widget->screen())
    {
        const QRect available = screen->availableGeometry();
        const QSize size = tip->size();
        if (pos.x() + size.width() > available.right())
        {
            pos.setX(helpEvent->globalPos().x() - size.width() - snapCoveTipGap);
        }
        if (pos.y() + size.height() > available.bottom())
        {
            pos.setY(helpEvent->globalPos().y() - size.height() - snapCoveTipGap);
        }
        pos.setX(qBound(available.left(), pos.x(), available.right() - size.width()));
        pos.setY(qBound(available.top(), pos.y(), available.bottom() - size.height()));
    }
    tip->move(pos);
    tip->show();
    snapcove::setWindowTopmost(quintptr(tip->winId()), true);
    tip->raise();
    snapCoveActiveTip = tip;
}

}

void SnapCoveToolTip::install()
{
    static bool installed = false;
    if (!installed)
    {
        snapCoveTipDarkTheme = QGuiApplication::palette().color(QPalette::Window).lightness() < 128;

        static SnapCoveToolTip filter;
        qApp->installEventFilter(&filter);
        installed = true;
    }
}

void SnapCoveToolTip::applyTheme(bool dark)
{
    snapCoveTipDarkTheme = dark;
    snapCoveHideTip();
}

bool SnapCoveToolTip::eventFilter(QObject* watched, QEvent* event)
{
    const QEvent::Type type = event->type();
    if (type == QEvent::HoverLeave || type == QEvent::Leave)
    {
        QTimer::singleShot(0, qApp, []() { snapCoveRevalidateTip(); });
        return false;
    }
    if (type == QEvent::MouseButtonPress)
    {
        snapCoveHideTip();
        return false;
    }
    if (type != QEvent::ToolTip)
    {
        return false;
    }
    auto* helpEvent = static_cast<QHelpEvent*>(event);
    auto* widget = qobject_cast<QWidget*>(watched);
    if (!helpEvent || !widget)
    {
        return false;
    }
    const QString text = widget->toolTip();
    if (text.isEmpty())
    {
        snapCoveHideTip();
        return true;
    }
    snapCoveShowTip(helpEvent, widget, text);
    return true;
}

}
