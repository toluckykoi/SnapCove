// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 坐标映射测试

#include <snapcove/SnapCoveCoordinateMapper.h>

#include <QColor>
#include <QImage>
#include <QPainter>
#include <QtTest>

using namespace snapcove;

namespace
{

SnapCoveScreenInfo snapCoveScreen(const QString& name, const QRect& physical, qreal dpr,
                                  bool primary = false)
{
    SnapCoveScreenInfo screen;
    screen.id = name;
    screen.name = name;
    screen.geometryPx = physical;
    screen.geometryDip = QRect(physical.topLeft() / dpr, physical.size() / dpr);
    screen.dpr = dpr;
    screen.isPrimary = primary;
    return screen;
}

SnapCoveCaptureFrame snapCoveSolidFrame(const SnapCoveScreenInfo& screen, const QColor& color,
                                        const QString& backend, const QSize& imageSize = {})
{
    const QSize size = imageSize.isValid() ? imageSize : screen.geometryPx.size();
    QImage image(size, QImage::Format_RGB32);
    image.fill(color);
    SnapCoveCaptureFrame frame;
    frame.image = image;
    frame.screen = screen;
    frame.backendId = backend;
    return frame;
}

}

class TestCoordinateMapper : public QObject
{
    Q_OBJECT

  private slots:
    void screenIntersectionBoundaries();
    void screenIndexAndClamp();
    void clampHandlesEmptyScreenGeometry();
    void composeAcrossMixedDpiScreens();
    void composeLeavesUncoveredGapTransparent();
    void composeScalesWhenImageSizeDiffers();
    void composeRejectsEmptyOrUncoveredSelection();
    void cropWindowCaptureExactFrame();
    void cropWindowCaptureScalesAndRejectsOutside();
};

void TestCoordinateMapper::screenIntersectionBoundaries()
{
    const SnapCoveScreenInfo screen =
        snapCoveScreen(QStringLiteral("\\\\.\\DISPLAY1"), QRect(0, 0, 1920, 1080), 1.0, true);

    QCOMPARE(SnapCoveCoordinateMapper::screenIntersection(QRect(), screen), QRect());
    QCOMPARE(SnapCoveCoordinateMapper::screenIntersection(QRect(-50, -50, 100, 100), screen),
             QRect(0, 0, 50, 50));
    QCOMPARE(SnapCoveCoordinateMapper::screenIntersection(QRect(1900, 1000, 100, 100), screen),
             QRect(1900, 1000, 20, 80));
    QCOMPARE(SnapCoveCoordinateMapper::screenIntersection(QRect(1920, 0, 10, 10), screen), QRect());
    QCOMPARE(SnapCoveCoordinateMapper::screenIntersection(QRect(10, 20, 30, 40), screen),
             QRect(10, 20, 30, 40));
}

void TestCoordinateMapper::screenIndexAndClamp()
{
    const QVector<SnapCoveScreenInfo> screens{
        snapCoveScreen(QStringLiteral("left"), QRect(-2560, 286, 2560, 1440), 1.25),
        snapCoveScreen(QStringLiteral("primary"), QRect(0, 0, 3840, 2160), 1.5, true),
    };

    QCOMPARE(SnapCoveCoordinateMapper::screenIndexAt(screens, QPoint(-2560, 286)), 0);
    QCOMPARE(SnapCoveCoordinateMapper::screenIndexAt(screens, QPoint(-1, 500)), 0);
    QCOMPARE(SnapCoveCoordinateMapper::screenIndexAt(screens, QPoint(-1, 285)), -1);
    QCOMPARE(SnapCoveCoordinateMapper::screenIndexAt(screens, QPoint(0, 0)), 1);
    QCOMPARE(SnapCoveCoordinateMapper::screenIndexAt(screens, QPoint(3839, 2159)), 1);
    QCOMPARE(SnapCoveCoordinateMapper::screenIndexAt(screens, QPoint(3840, 2159)), -1);
    QCOMPARE(SnapCoveCoordinateMapper::screenIndexAt(screens, QPoint(-2561, 0)), -1);

    QCOMPARE(SnapCoveCoordinateMapper::clampToVirtualDesktop(screens, QPoint(-9999, -9999)),
             QPoint(-2560, 0));
    QCOMPARE(SnapCoveCoordinateMapper::clampToVirtualDesktop(screens, QPoint(9999, 9999)),
             QPoint(3839, 2159));
    QCOMPARE(SnapCoveCoordinateMapper::clampToVirtualDesktop({}, QPoint(7, 8)), QPoint(7, 8));
}

void TestCoordinateMapper::clampHandlesEmptyScreenGeometry()
{
    SnapCoveScreenInfo empty;
    empty.id = QStringLiteral("empty");
    empty.name = empty.id;
    const QVector<SnapCoveScreenInfo> screens{empty};

    QCOMPARE(SnapCoveCoordinateMapper::clampToVirtualDesktop(screens, QPoint(42, -7)),
             QPoint(42, -7));
}

void TestCoordinateMapper::composeAcrossMixedDpiScreens()
{
    const SnapCoveScreenInfo left =
        snapCoveScreen(QStringLiteral("left"), QRect(-2560, 286, 2560, 1440), 1.25);
    const SnapCoveScreenInfo primary =
        snapCoveScreen(QStringLiteral("primary"), QRect(0, 0, 3840, 2160), 1.5, true);
    const QColor leftColor(200, 30, 40);
    const QColor primaryColor(30, 200, 40);

    const QVector<SnapCoveCaptureFrame> frames{
        snapCoveSolidFrame(left, leftColor, QStringLiteral("test.gdi")),
        snapCoveSolidFrame(primary, primaryColor, QStringLiteral("test.wgc")),
    };

    QString error;
    QStringList backends;
    const QImage composed = SnapCoveCoordinateMapper::composeSelection(
        frames, QRect(-100, 500, 200, 200), &backends, &error);
    QVERIFY2(!composed.isNull(), qPrintable(error));
    QCOMPARE(composed.size(), QSize(200, 200));
    QCOMPARE(composed.devicePixelRatio(), 1.0);
    QCOMPARE(backends, (QStringList{QStringLiteral("test.gdi"), QStringLiteral("test.wgc")}));

    for (int y : {0, 99, 199})
    {
        QCOMPARE(composed.pixelColor(50, y), leftColor);
        QCOMPARE(composed.pixelColor(150, y), primaryColor);
    }
}

void TestCoordinateMapper::composeLeavesUncoveredGapTransparent()
{
    const SnapCoveScreenInfo left =
        snapCoveScreen(QStringLiteral("left"), QRect(0, 0, 100, 100), 1.0);
    const SnapCoveScreenInfo right =
        snapCoveScreen(QStringLiteral("right"), QRect(200, 0, 100, 100), 1.0);
    const QColor leftColor(10, 20, 200);
    const QColor rightColor(200, 100, 10);

    const QVector<SnapCoveCaptureFrame> frames{
        snapCoveSolidFrame(left, leftColor, QStringLiteral("test.a")),
        snapCoveSolidFrame(right, rightColor, QStringLiteral("test.b")),
    };

    QString error;
    const QImage composed =
        SnapCoveCoordinateMapper::composeSelection(frames, QRect(50, 0, 200, 100), nullptr, &error);
    QVERIFY2(!composed.isNull(), qPrintable(error));
    QCOMPARE(composed.size(), QSize(200, 100));
    QCOMPARE(composed.pixelColor(25, 50), leftColor);
    QCOMPARE(composed.pixelColor(100, 50).alpha(), 0);
    QCOMPARE(composed.pixelColor(175, 50), rightColor);
}

void TestCoordinateMapper::composeScalesWhenImageSizeDiffers()
{
    const SnapCoveScreenInfo screen =
        snapCoveScreen(QStringLiteral("scaled"), QRect(0, 0, 200, 100), 1.0);
    const QColor color(12, 34, 56);
    const QVector<SnapCoveCaptureFrame> frames{
        snapCoveSolidFrame(screen, color, QStringLiteral("test.scaled"), QSize(100, 50)),
    };

    QString error;
    const QImage composed =
        SnapCoveCoordinateMapper::composeSelection(frames, QRect(0, 0, 200, 100), nullptr, &error);
    QVERIFY2(!composed.isNull(), qPrintable(error));
    QCOMPARE(composed.size(), QSize(200, 100));
    QCOMPARE(composed.pixelColor(0, 0), color);
    QCOMPARE(composed.pixelColor(199, 99), color);
}

void TestCoordinateMapper::composeRejectsEmptyOrUncoveredSelection()
{
    const SnapCoveScreenInfo screen =
        snapCoveScreen(QStringLiteral("only"), QRect(0, 0, 100, 100), 1.0);
    const QVector<SnapCoveCaptureFrame> frames{
        snapCoveSolidFrame(screen, Qt::red, QStringLiteral("test.a")),
    };

    QString error;
    QVERIFY(SnapCoveCoordinateMapper::composeSelection(frames, QRect(), nullptr, &error).isNull());
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(
        SnapCoveCoordinateMapper::composeSelection(frames, QRect(500, 500, 10, 10), nullptr, &error)
            .isNull());
    QVERIFY(!error.isEmpty());

    error.clear();
    QStringList backends;
    QVERIFY(SnapCoveCoordinateMapper::composeSelection({}, QRect(0, 0, 10, 10), &backends, &error)
                .isNull());
    QVERIFY(!error.isEmpty());
    QVERIFY(backends.isEmpty());
}

void TestCoordinateMapper::cropWindowCaptureExactFrame()
{
    QImage frame(200, 100, QImage::Format_RGB32);
    frame.fill(Qt::red);
    {
        QPainter painter(&frame);
        painter.fillRect(QRect(100, 0, 100, 50), Qt::blue);
        painter.fillRect(QRect(0, 50, 100, 50), Qt::green);
        painter.fillRect(QRect(100, 50, 100, 50), Qt::yellow);
    }

    SnapCoveWindowCaptureResult capture;
    capture.image = frame;
    capture.framePhysical = QRect(1000, 200, 200, 100);
    capture.backendId = QStringLiteral("wgc.window");
    QVERIFY(capture.isOk());

    QString error;
    const QImage cropped =
        SnapCoveCoordinateMapper::cropWindowCapture(capture, QRect(1050, 230, 50, 40), &error);
    QVERIFY2(!cropped.isNull(), qPrintable(error));
    QCOMPARE(cropped.size(), QSize(50, 40));
    QCOMPARE(cropped.devicePixelRatio(), 1.0);
    QCOMPARE(cropped.pixelColor(0, 0), QColor(Qt::red));
    QCOMPARE(cropped.pixelColor(49, 19), QColor(Qt::red));

    const QImage topRight =
        SnapCoveCoordinateMapper::cropWindowCapture(capture, QRect(1150, 210, 40, 30), nullptr);
    QVERIFY(!topRight.isNull());
    QCOMPARE(topRight.pixelColor(0, 0), QColor(Qt::blue));

    const QImage bottomRight =
        SnapCoveCoordinateMapper::cropWindowCapture(capture, QRect(1150, 260, 40, 30), nullptr);
    QVERIFY(!bottomRight.isNull());
    QCOMPARE(bottomRight.pixelColor(0, 0), QColor(Qt::yellow));
}

void TestCoordinateMapper::cropWindowCaptureScalesAndRejectsOutside()
{
    QImage half(100, 50, QImage::Format_RGB32);
    half.fill(QColor(10, 20, 30));
    SnapCoveWindowCaptureResult capture;
    capture.image = half;
    capture.framePhysical = QRect(0, 0, 200, 100);
    capture.backendId = QStringLiteral("wgc.window");

    QString error;
    const QImage cropped =
        SnapCoveCoordinateMapper::cropWindowCapture(capture, QRect(50, 25, 100, 50), &error);
    QVERIFY2(!cropped.isNull(), qPrintable(error));
    QCOMPARE(cropped.size(), QSize(100, 50));
    QCOMPARE(cropped.pixelColor(0, 0), QColor(10, 20, 30));
    QCOMPARE(cropped.pixelColor(99, 49), QColor(10, 20, 30));

    error.clear();
    QVERIFY(SnapCoveCoordinateMapper::cropWindowCapture(capture, QRect(150, 50, 100, 60), &error)
                .isNull());
    QVERIFY(!error.isEmpty());

    error.clear();
    SnapCoveWindowCaptureResult failed;
    failed.error = QStringLiteral("采集失败");
    QVERIFY(
        SnapCoveCoordinateMapper::cropWindowCapture(failed, QRect(0, 0, 10, 10), &error).isNull());
    QCOMPARE(error, QStringLiteral("采集失败"));

    error.clear();
    QVERIFY(SnapCoveCoordinateMapper::cropWindowCapture(capture, QRect(), &error).isNull());
    QVERIFY(!error.isEmpty());
}

QTEST_GUILESS_MAIN(TestCoordinateMapper)

#include "test_coordinate_mapper.moc"
