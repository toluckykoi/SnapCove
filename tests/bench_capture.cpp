// @Author      ：幸运锦鲤
// @Time        : 2026-12-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 屏幕捕获性能基准测试

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <cstdio>

#include <snapcove/SnapCoveCaptureBackendInterface.h>
#include <snapcove/SnapCoveCaptureServiceInterface.h>
#include <snapcove/SnapCovePlatformCaptureService.h>
#include <snapcove/SnapCoveCoordinateMapper.h>

using namespace snapcove;

int main(int argc, char** argv)
{
    QGuiApplication app(argc, argv);
    SnapCovePlatformCaptureService service;
    QString error;
    if (!service.initialize(&error))
    {
        printf("initialize failed: %s\n", qPrintable(error));
        return 1;
    }
    const QVector<SnapCoveScreenInfo> screens = service.screens();
    if (screens.isEmpty())
    {
        printf("no screens\n");
        return 1;
    }
    const SnapCoveScreenInfo screen = screens.first();
    printf("screen: %s %dx%d\n", qPrintable(screen.name), screen.geometryPx.width(),
           screen.geometryPx.height());

    SnapCoveCaptureOptions options;
    options.includeCursor = false;
    options.requireFreshFrame = true;
    options.timeoutMs = 400;

    const QRect selection(screen.geometryPx.center().x() - 240,
                          screen.geometryPx.center().y() - 200, 480, 400);

    const int rounds = 20;
    QElapsedTimer timer;
    qint64 grabMs = 0;
    qint64 composeMs = 0;
    for (int i = 0; i < rounds; ++i)
    {
        timer.restart();
        const QVector<SnapCoveCaptureFrame> frames = service.captureAll(options, &error);
        grabMs += timer.elapsed();
        timer.restart();
        const QImage cropped =
            SnapCoveCoordinateMapper::composeSelection(frames, selection, nullptr, &error);
        composeMs += timer.elapsed();
        if (cropped.isNull())
        {
            printf("compose failed: %s\n", qPrintable(error));
            return 1;
        }
    }
    printf("captureAll(整屏 %dx%d) avg=%lld ms\n", screen.geometryPx.width(),
           screen.geometryPx.height(), grabMs / rounds);
    printf("composeSelection(裁 480x400)     avg=%lld ms\n", composeMs / rounds);

    for (const SnapCoveScreenInfo& one : screens)
    {
        qint64 singleMs = 0;
        for (int i = 0; i < rounds; ++i)
        {
            timer.restart();
            const QVector<SnapCoveCaptureFrame> frames =
                service.captureScreens({one}, options, &error);
            singleMs += timer.elapsed();
            if (frames.isEmpty())
            {
                printf("单屏 %s 抓取失败: %s\n", qPrintable(one.name), qPrintable(error));
                break;
            }
        }
        printf("单屏 %-8s %dx%d+%d+%d avg=%lld ms\n", qPrintable(one.name),
               one.geometryPx.width(), one.geometryPx.height(), one.geometryPx.x(),
               one.geometryPx.y(), singleMs / rounds);
    }
    return 0;
}
