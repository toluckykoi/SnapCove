// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图测试目标程序 Qt 界面

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QTimer>
#include <QWheelEvent>
#include <QWidget>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace
{

constexpr int kPageWidth = 480;
constexpr int kViewportHeight = 400;
constexpr int kLineHeight = 20;
constexpr int kNotchPx = 100;

struct Options
{
    QString pageOut;
    int rows = 3000;
    int x = 100;
    int y = 100;
    bool startBottom = false;
    bool animate = false;
};

int argumentValue(int argc, char** argv, const QString& name, int fallback)
{
    for (int i = 1; i + 1 < argc; ++i)
    {
        if (QString::fromLocal8Bit(argv[i]) == name)
        {
            bool ok = false;
            const int value = QString::fromLocal8Bit(argv[i + 1]).toInt(&ok);
            if (ok)
            {
                return value;
            }
        }
    }
    return fallback;
}

QString argumentString(int argc, char** argv, const QString& name)
{
    for (int i = 1; i + 1 < argc; ++i)
    {
        if (QString::fromLocal8Bit(argv[i]) == name)
        {
            return QString::fromLocal8Bit(argv[i + 1]);
        }
    }
    return {};
}

QImage renderPage(int rows)
{
    QImage page(kPageWidth, rows, QImage::Format_RGB32);
    page.fill(QColor(245, 245, 245));
    QPainter painter(&page);
    QFont font(QStringLiteral("monospace"));
    font.setPixelSize(14);
    font.setStyleHint(QFont::Monospace);
    font.setFixedPitch(true);
    painter.setFont(font);
    painter.setPen(QColor(10, 10, 10));
    for (int line = 0; line * kLineHeight < rows; ++line)
    {
        const int y = line * kLineHeight;
        const QString text = QStringLiteral("Row %1 The quick brown fox jumps over the lazy dog %2")
                                 .arg(line, 4, 10, QLatin1Char('0'))
                                 .arg((line * 13) % 997);
        painter.drawText(8, y + kLineHeight - 6, text);
        const int barX = 300 + (line * 37) % 150;
        painter.fillRect(QRect(barX, y + 2, 3, kLineHeight - 4),
                         QColor(200 - (line * 61) % 160, 30, 30));
    }
    painter.end();
    const int markerX = kPageWidth - 6;
    for (int row = 0; row < rows; ++row)
    {
        auto* line = reinterpret_cast<QRgb*>(page.scanLine(row));
        line[markerX] = qRgb(row % 256, (row * 7) % 256, (row * 13) % 256);
    }
    return page;
}

bool writePageRaw(const QImage& page, const QString& path)
{
    if (path.isEmpty() || page.isNull())
    {
        return false;
    }
    const QImage image = page.convertToFormat(QImage::Format_RGB32);
    const QString tempPath = path + QStringLiteral(".tmp");
    QFile file(tempPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    const qint32 width = image.width();
    const qint32 rows = image.height();
    const qint32 stride = width * 4;
    char header[16] = {'S', 'C', 'L', 'T'};
    std::memcpy(header + 4, &width, 4);
    std::memcpy(header + 8, &rows, 4);
    std::memcpy(header + 12, &stride, 4);
    bool ok = file.write(header, sizeof(header)) == qint64(sizeof(header));
    for (int y = 0; y < rows && ok; ++y)
    {
        ok = file.write(reinterpret_cast<const char*>(image.constScanLine(y)), stride) == stride;
    }
    file.close();
    if (!ok)
    {
        QFile::remove(tempPath);
        return false;
    }
    QFile::remove(path);
    return file.rename(tempPath, path);
}

class TargetWindow final : public QWidget
{
  public:
    TargetWindow(QImage page, const QString& pageOut, bool startBottom, bool animate)
        : snapCovePage_(std::move(page))
    {
        Q_UNUSED(pageOut)
        setWindowTitle(QStringLiteral("SnapCoveLongShotTarget"));
        resize(kPageWidth, kViewportHeight);
        setFocusPolicy(Qt::StrongFocus);
        setAttribute(Qt::WA_OpaquePaintEvent, true);
        snapCoveMaxTop_ = std::max(0, snapCovePage_.height() - height());
        snapCoveTop_ = startBottom ? snapCoveMaxTop_ : 0;
        snapCoveUpdateTitle();
        if (animate)
        {
            auto* timer = new QTimer(this);
            timer->setInterval(50);
            QObject::connect(timer, &QTimer::timeout, this,
                             [this]
                             {
                                 snapCoveAnimationStep_ = (snapCoveAnimationStep_ + 12) % 360;
                                 update();
                             });
            timer->start();
        }
    }

    void showAt(const QPoint& point)
    {
        move(point);
        show();
        raise();
        activateWindow();
        setFocus(Qt::OtherFocusReason);
    }

  protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.fillRect(rect(), QColor(245, 245, 245));
        painter.drawImage(QPoint(0, -snapCoveTop_), snapCovePage_);
        if (snapCoveAnimationStep_ >= 0)
        {
            const int x = 20 + (snapCoveAnimationStep_ * 3) % std::max(1, width() - 60);
            painter.fillRect(QRect(x, height() / 2 - 12, 40, 24), QColor(20, 90, 220));
            painter.setPen(QColor(255, 255, 255));
            painter.drawText(QRect(x, height() / 2 - 12, 40, 24), Qt::AlignCenter,
                             QString::number(snapCoveAnimationStep_));
        }
    }

    void wheelEvent(QWheelEvent* event) override
    {
        const int delta = event->angleDelta().y();
        if (delta == 0)
        {
            event->ignore();
            return;
        }
        const int steps = delta / 120;
        snapCoveSetTop(snapCoveTop_ - steps * kNotchPx);
        event->accept();
    }

  private:
    void snapCoveSetTop(int top)
    {
        const int clamped = std::clamp(top, 0, snapCoveMaxTop_);
        if (clamped == snapCoveTop_)
        {
            return;
        }
        snapCoveTop_ = clamped;
        snapCoveUpdateTitle();
        update();
    }

    void snapCoveUpdateTitle()
    {
        setWindowTitle(QStringLiteral("SnapCoveLongShotTarget top=%1 max=%2")
                           .arg(snapCoveTop_)
                           .arg(snapCoveMaxTop_));
    }

    QImage snapCovePage_;
    int snapCoveTop_ = 0;
    int snapCoveMaxTop_ = 0;
    int snapCoveAnimationStep_ = -1;
};

}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    Options options;
    options.pageOut = argumentString(argc, argv, QStringLiteral("--page-out"));
    options.rows = argumentValue(argc, argv, QStringLiteral("--rows"), options.rows);
    options.x = argumentValue(argc, argv, QStringLiteral("--x"), options.x);
    options.y = argumentValue(argc, argv, QStringLiteral("--y"), options.y);
    for (int i = 1; i < argc; ++i)
    {
        if (QString::fromLocal8Bit(argv[i]) == QStringLiteral("--start-bottom"))
        {
            options.startBottom = true;
        }
        if (QString::fromLocal8Bit(argv[i]) == QStringLiteral("--animate"))
        {
            options.animate = true;
        }
    }
    options.rows = std::clamp(options.rows, kViewportHeight, 100000);
    const QImage page = renderPage(options.rows);
    if (!options.pageOut.isEmpty() && !writePageRaw(page, options.pageOut))
    {
        std::fprintf(stderr, "SnapCoveLongShotTarget: 无法写出页面基准图\n");
        return 1;
    }
    TargetWindow window(page, options.pageOut, options.startBottom, options.animate);
    window.showAt(QPoint(options.x, options.y));
    return app.exec();
}
