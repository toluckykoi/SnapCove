// @Author      ：幸运锦鲤
// @Time        : 2026-12-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图匹配与拼接步骤性能基准测试

#include <snapcove/SnapCoveLongShotMatcher.h>
#include <snapcove/SnapCoveLongShotStitcher.h>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QRandomGenerator>
#include <cstdio>
#include <algorithm>

using namespace snapcove;

static QImage makePage(int width, int totalHeight, quint32 seed)
{
    QImage page(width, totalHeight, QImage::Format_ARGB32_Premultiplied);
    QRandomGenerator rng(seed);
    for (int y = 0; y < totalHeight; ++y)
    {
        QRgb* line = reinterpret_cast<QRgb*>(page.scanLine(y));
        for (int x = 0; x < width; ++x)
        {
            const int r = 200 + int(rng.bounded(56));
            const int g = 200 + int(rng.bounded(56));
            const int b = 200 + int(rng.bounded(56));
            line[x] = qRgb(r, g, b);
        }
    }
    return page;
}

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    const int sizes[][2] = {{900,560},{1280,720},{1920,1080},{2560,1440}};
    for (const auto& s : sizes)
    {
        const int width = s[0], height = s[1];
        const QImage page = makePage(width, height * 12, 0x1234u);
        SnapCoveLongShotMatcher matcher;
        QImage prev = page.copy(0, 0, width, height);
        QImage cur = page.copy(0, height / 3, width, height);
        QElapsedTimer t; t.start();
        for (int i = 0; i < 10; ++i) { matcher.reset(); matcher.detect(prev, cur, INT_MAX, 64, 1); }
        const double detectMs = double(t.nsecsElapsed()) / 1e7;

        SnapCoveLongShotStitcher stitcher;
        stitcher.reset(30000);
        stitcher.setFirstFrame(page.copy(0, 0, width, height));
        t.restart();
        int top = 0;
        for (int i = 0; i < 8; ++i) { top += height / 3; stitcher.appendFrame(page.copy(0, top, width, height), 1, INT_MAX, 64); }
        const double frameMs = double(t.nsecsElapsed()) / 8e6;

        QImage dup = page.copy(0, top, width, height);
        t.restart();
        for (int i = 0; i < 10; ++i) { stitcher.appendFrame(dup, 1, INT_MAX, 64); }
        const double dupMs = double(t.nsecsElapsed()) / 1e7;

        std::printf("%4dx%-4d detect=%5.2fms  全帧=%5.2fms  重复帧=%5.2fms\n", width, height, detectMs, frameMs, dupMs);
    }
    return 0;
}
