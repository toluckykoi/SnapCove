// @Author      ：幸运锦鲤
// @Time        : 2026-11-19
// @version     : C++
// @Update time : 2026-12-23
// @Description : 窗口检测测试

#include <snapcove/SnapCovePlatformService.h>
#include <snapcove/SnapCoveUiAutomationDetector.h>
#include <snapcove/SnapCoveWindowDetector.h>

#include <QApplication>
#include <QPoint>
#include <QPushButton>
#include <QRect>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>
#include <QtTest>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_LINUX)
#include <snapcove/SnapCoveX11CaptureBackend.h>
#include <snapcove/SnapCoveX11Support.h>

#include <X11/Xlib.h>
#endif

using namespace snapcove;

class TestWindowDetector : public QObject
{
    Q_OBJECT

  private slots:
    void controlTypeNames();
    void asyncResultRequiresRequest();
    void asyncProbeCompletes();
    void offscreenWindowIsRejected();
    void invalidWindowElementIsRejected();
    void invalidWindowX11QueriesAreNonFatal();
    void elementProbeFailurePathDoesNotExit();
    void invalidWindowCaptureIsNonFatal();
    void ownWindowDetectionIncludesNonOverlayWindows();
};

void TestWindowDetector::controlTypeNames()
{
    QCOMPARE(SnapCoveUiAutomationDetector::controlTypeName(50000), QStringLiteral("Button"));
    QCOMPARE(SnapCoveUiAutomationDetector::controlTypeName(50004), QStringLiteral("Edit"));
    QCOMPARE(SnapCoveUiAutomationDetector::controlTypeName(50029), QStringLiteral("DataItem"));
    QCOMPARE(SnapCoveUiAutomationDetector::controlTypeName(50033), QStringLiteral("Pane"));
    QVERIFY(SnapCoveUiAutomationDetector::controlTypeName(0).isEmpty());
    QVERIFY(SnapCoveUiAutomationDetector::controlTypeName(12345).isEmpty());
}

void TestWindowDetector::asyncResultRequiresRequest()
{
    SnapCoveUiAutomationElement element;
    QVERIFY(!SnapCoveUiAutomationDetector::takeAsyncResult(QPoint(120, 240), 3, 600, &element));
    QVERIFY(!element.valid);
    QVERIFY(element.framePhysical.isEmpty());
}

void TestWindowDetector::asyncProbeCompletes()
{
#if defined(Q_OS_MACOS)

    if (!SnapCoveUiAutomationDetector::isSupported())
    {
        QSKIP("当前进程未获得辅助功能权限，跳过 macOS 无障碍探测用例");
    }
#else
    QVERIFY(SnapCoveUiAutomationDetector::isSupported());
#endif

    const QPoint point(10, 10);
    SnapCoveUiAutomationDetector::requestAsync(point);
    QTRY_VERIFY_WITH_TIMEOUT(!SnapCoveUiAutomationDetector::asyncPending(), 5000);

    SnapCoveUiAutomationElement element;
    const bool hit = SnapCoveUiAutomationDetector::takeAsyncResult(point, 3, 5000, &element);
    qInfo("UIA 异步探测: hit=%d frame=%d,%d %dx%d type=%s root=%llu pid=%u", int(hit),
          element.framePhysical.x(), element.framePhysical.y(), element.framePhysical.width(),
          element.framePhysical.height(),
          qPrintable(SnapCoveUiAutomationDetector::controlTypeName(element.controlType)),
          static_cast<unsigned long long>(element.rootHandle), element.processId);
}

void TestWindowDetector::offscreenWindowIsRejected()
{
    SnapCoveWindowInfo info;
    QVERIFY(!SnapCoveWindowDetector::windowAtPhysical(QPoint(-100000, -100000), &info, false, true,
                                                      false));
    QVERIFY(!info.valid);
}

void TestWindowDetector::invalidWindowElementIsRejected()
{
    SnapCoveUiAutomationElement element;
    QVERIFY(!SnapCoveUiAutomationDetector::elementInWindowAtPhysical(quintptr(0x1), QPoint(10, 10),
                                                                     &element, 100));
    QVERIFY(!element.valid);
}

void TestWindowDetector::invalidWindowX11QueriesAreNonFatal()
{
#if defined(Q_OS_LINUX)
    QVERIFY(snapcove::x11::available());

    const quintptr dead = 0xdeadbeefULL;

    XSetErrorHandler(nullptr);
    QVERIFY(!snapcove::x11::isMapped(dead));
    QVERIFY(!snapcove::x11::isHidden(dead));
    QVERIFY(!snapcove::x11::isOverrideRedirect(dead));
    QVERIFY(snapcove::x11::frameRect(dead).isEmpty());
    QCOMPARE(snapcove::x11::lastErrorCode(), int(BadWindow));
    QVERIFY(true);
#else
    QSKIP("X11-specific test");
#endif
}

void TestWindowDetector::elementProbeFailurePathDoesNotExit()
{
    const quintptr handles[] = {1, 0xdeadbeefULL, 0xffffffffULL, quintptr(-1)};
    for (const quintptr handle : handles)
    {
        SnapCoveUiAutomationElement element;
        QVERIFY(!SnapCoveUiAutomationDetector::elementInWindowAtPhysical(handle, QPoint(7, 9),
                                                                         &element, 100));
        QVERIFY(!element.valid);
    }

    SnapCoveUiAutomationDetector::requestAsync(QPoint(11, 13), 0xdeadbeefULL);
    QTRY_VERIFY_WITH_TIMEOUT(!SnapCoveUiAutomationDetector::asyncPending(), 5000);
    SnapCoveUiAutomationElement asyncElement;
    QVERIFY(!SnapCoveUiAutomationDetector::takeAsyncResult(QPoint(11, 13), 0xdeadbeefULL, 64, 5000,
                                                           &asyncElement));

    QVERIFY(true);
}

void TestWindowDetector::invalidWindowCaptureIsNonFatal()
{
#if defined(Q_OS_LINUX)
    SnapCoveX11CaptureBackend backend;
    QString reason;
    QVERIFY2(backend.isAvailable(&reason), qPrintable(reason));

    SnapCoveCaptureOptions options;
    options.timeoutMs = 500;
    const SnapCoveWindowCaptureResult result = backend.captureWindow(0xdeadbeefULL, options);
    QVERIFY(result.image.isNull());
    QVERIFY(!result.error.isEmpty());
#else
    QSKIP("X11-specific test");
#endif
}

void TestWindowDetector::ownWindowDetectionIncludesNonOverlayWindows()
{
#if defined(Q_OS_WIN)
    SnapCovePlatformService platform;
    QString error;
    QVERIFY2(platform.initialize(&error), qPrintable(error));

    QWidget content;
    content.setWindowTitle(QStringLiteral("SnapCove Own Window Detection"));
    auto* layout = new QVBoxLayout(&content);
    auto* button = new QPushButton(QStringLiteral("SnapCove Own Element"), &content);
    button->setObjectName(QStringLiteral("snapCoveOwnDetectionButton"));
    button->setAccessibleName(QStringLiteral("SnapCove Own Element"));
    button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    layout->addWidget(button);
    content.resize(360, 180);
    content.move(120, 120);
    content.show();
    QVERIFY(QTest::qWaitForWindowExposed(&content));
    SetWindowPos(reinterpret_cast<HWND>(content.winId()), HWND_TOPMOST, 120, 120, 360, 180,
                 SWP_SHOWWINDOW);
    QTest::qWait(150);

    QWidget overlay;
    overlay.setWindowTitle(QStringLiteral("SnapCove Overlay"));
    overlay.setWindowFlags(Qt::FramelessWindowHint | Qt::Tool | Qt::WindowStaysOnTopHint);
    overlay.setGeometry(content.geometry());
    overlay.show();
    overlay.raise();
    SetWindowPos(reinterpret_cast<HWND>(overlay.winId()), HWND_TOPMOST, content.x(), content.y(),
                 content.width(), content.height(), SWP_SHOWWINDOW);
    QTest::qWait(150);

    RECT nativeRect{};
    QVERIFY(GetWindowRect(reinterpret_cast<HWND>(content.winId()), &nativeRect));
    const QPoint point((nativeRect.left + nativeRect.right) / 2,
                       (nativeRect.top + nativeRect.bottom) / 2);

    SnapCoveWindowInfo info;
    QVERIFY2(platform.windowAtPhysical(point, &info, false, false),
             "own non-overlay window was not detected");
    QCOMPARE(info.title, content.windowTitle());
    QCOMPARE(info.processId, quint32(GetCurrentProcessId()));

    overlay.hide();
    QTest::qWait(100);
    bool elementDetected = false;
    QTRY_VERIFY_WITH_TIMEOUT(
        (elementDetected = platform.windowAtPhysical(point, &info, true, true) &&
                           info.uiAutomationHit &&
                           info.processId == quint32(GetCurrentProcessId())),
        3000);
    QVERIFY(elementDetected);
    content.hide();
    platform.shutdown();
#endif
}

#if defined(Q_OS_MACOS)
int main(int argc, char** argv)
{
    QApplication application(argc, argv);
    TestWindowDetector test;
    int status = 0;
    QTimer::singleShot(0, &application,
                       [&]
                       {
                           status = QTest::qExec(&test, argc, argv);
                           QCoreApplication::quit();
                       });
    QCoreApplication::exec();
    return status;
}
#else
QTEST_MAIN(TestWindowDetector)
#endif

#include "test_window_detector.moc"
