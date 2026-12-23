// @Author      ：幸运锦鲤
// @Time        : 2026-11-16
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图拼接器性能基准测试

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <cstdio>
#include <snapcove/SnapCoveLongShotStitcher.h>

using namespace snapcove;

static QImage makeTextPage(int width, int totalLines, int lineHeight)
{
    QImage page(width, totalLines * lineHeight + 60, QImage::Format_ARGB32_Premultiplied);
    page.fill(QColor(245, 245, 245));
    QPainter painter(&page);
    QFont font(QStringLiteral("Consolas"));
    font.setPixelSize(lineHeight - 5);
    painter.setFont(font);
    painter.setPen(QColor(0, 0, 0));
    for (int line = 0; line < totalLines; ++line)
    {
        painter.drawText(QPoint(4, line * lineHeight + lineHeight - 5),
                         QStringLiteral("L%1 The quick brown fox jumps over the lazy dog %2")
                             .arg(line, 4, 10, QLatin1Char('0'))
                             .arg(line * 13 % 997));
        const int barX = 60 + (line * 37) % (width - 80);
        painter.fillRect(barX, line * lineHeight + 2, 3, lineHeight - 4,
                         QColor(200 - (line * 61) % 160, 30, 30));
    }
    painter.end();
    return page;
}

static void bench(const char* name, int width, int height, int shifts)
{
    const int lineHeight = 20;
    const QImage page = makeTextPage(width, (height * 3) / lineHeight, lineHeight);
    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(30000);
    int top = 0;
    QString error;
    if (!stitcher.setFirstFrame(page.copy(0, top, width, height), &error))
    {
        printf("%s: setFirstFrame failed\n", name);
        return;
    }
    QElapsedTimer timer;
    qint64 totalMs = 0;
    qint64 maxMs = 0;
    const int rounds = 8;
    int appended = 0;
    for (int i = 0; i < rounds; ++i)
    {
        top += shifts;
        QElapsedTimer frameTimer;
        frameTimer.start();
        const SnapCoveLongShotAppendResult r =
            stitcher.appendFrame(page.copy(0, top, width, height), +1, 2147483647, 64);
        const qint64 elapsed = frameTimer.elapsed();
        totalMs += elapsed;
        if (elapsed > maxMs)
            maxMs = elapsed;
        if (r.status == SnapCoveLongShotAppendResult::Status::Appended)
            ++appended;
    }
    printf("%-28s %dx%d shift=%4d: avg=%5lld ms  max=%5lld ms  appended=%d/%d\n", name, width,
           height, shifts, totalMs / rounds, maxMs, appended, rounds);
}

static void benchMatcher(const char* name, int width, int height, int shifts)
{
    const int lineHeight = 20;
    const QImage page = makeTextPage(width, (height * 3) / lineHeight, lineHeight);
    SnapCoveLongShotMatcher matcher;
    QImage previous = page.copy(0, 0, width, height);
    QElapsedTimer timer;
    qint64 totalMs = 0;
    const int rounds = 8;
    int okCount = 0;
    for (int i = 0; i < rounds; ++i)
    {
        const QImage current = page.copy(0, shifts * (i + 1), width, height);
        timer.restart();
        const SnapCoveOffsetMatch match = matcher.detect(previous, current, 2147483647, 64, +1);
        totalMs += timer.elapsed();
        if (match.ok && match.bestOffset == shifts)
            ++okCount;
        previous = current;
    }
    printf("%-28s %dx%d shift=%4d: detect avg=%5lld ms  hit=%d/%d\n", name, width, height, shifts,
           totalMs / rounds, okCount, rounds);
}

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    bench("小选区(笔记本)", 900, 560, 126);
    bench("中选区(半屏)", 1280, 720, 168);
    bench("全屏 1080p", 1920, 1080, 252);
    bench("全屏 1440p", 2560, 1440, 336);
    benchMatcher("小选区(笔记本)", 900, 560, 126);
    benchMatcher("中选区(半屏)", 1280, 720, 168);
    benchMatcher("全屏 1080p", 1920, 1080, 252);
    benchMatcher("全屏 1440p", 2560, 1440, 336);
    return 0;
}
