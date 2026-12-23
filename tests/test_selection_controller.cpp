// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 选区控制器测试

#include <snapcove/SnapCoveCaptureServiceInterface.h>
#include <snapcove/SnapCoveHistoryService.h>
#include <snapcove/SnapCoveOverlayManager.h>
#include <snapcove/SnapCoveOverlayWindow.h>
#include <snapcove/SnapCovePlatformServiceInterface.h>
#include <snapcove/SnapCoveSelectionController.h>

#include "../plugins/screenshot/include/snapcove/SnapCoveScreenshotTranslateFlow.h"

#include <QApplication>
#include <QClipboard>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QKeyEvent>
#include <QLinearGradient>
#include <QPainter>
#include <QPixmap>
#include <QTemporaryDir>
#include <QWindow>
#include <QtTest>

using namespace snapcove;

namespace
{

QRect snapCoveMakeSelection(const QPoint& first, const QPoint& second)
{
    return QRect(first, second).normalized();
}

class SnapCoveFakePlatform final : public SnapCovePlatformServiceInterface
{
  public:
    QPoint cursor;
    SnapCoveWindowInfo window;
    QRect wholeWindowFrame;

    QString platformName() const override
    {
        return QStringLiteral("fake");
    }
    QVector<SnapCoveScreenInfo> screens() const override
    {
        return {};
    }
    QRect virtualDesktopPhysical() const override
    {
        return QRect(0, 0, 400, 300);
    }
    QPoint cursorPositionPhysical() const override
    {
        return cursor;
    }
    bool screenAtPhysical(const QPoint&, SnapCoveScreenInfo*) const override
    {
        return false;
    }
    bool windowAtPhysical(const QPoint& point, SnapCoveWindowInfo* info, bool detectElements,
                          bool uiAutomation) const override
    {
        Q_UNUSED(uiAutomation)
        if (!info || !window.valid || !window.framePhysical.contains(point))
        {
            return false;
        }
        if (!detectElements)
        {
            SnapCoveWindowInfo whole = window;
            whole.nativeHandle =
                window.topLevelHandle != 0 ? window.topLevelHandle : window.nativeHandle;
            whole.framePhysical =
                wholeWindowFrame.isValid() ? wholeWindowFrame : window.framePhysical;
            *info = whole;
            return true;
        }
        *info = window;
        return true;
    }
    bool registerGlobalShortcut(const QString&, const QKeySequence&, QString*) override
    {
        return true;
    }
    void unregisterGlobalShortcut(const QString&) override {}
    void setGlobalShortcutHandler(std::function<void(const QString&)>) override {}
};

class SnapCoveFakeCaptureService final : public SnapCoveCaptureServiceInterface
{
  public:
    quintptr requestedHandle = 0;
    QImage windowImage;
    QRect windowFrame;
    QVector<quintptr> preparedHandles;

    QVector<SnapCoveScreenInfo> screens() const override
    {
        return {};
    }
    bool refreshScreens(QString*) override
    {
        return true;
    }
    QVector<SnapCoveCaptureFrame> captureAll(const SnapCoveCaptureOptions&, QString*) override
    {
        return {};
    }
    SnapCoveWindowCaptureResult captureWindow(quintptr nativeHandle,
                                              const SnapCoveCaptureOptions&) override
    {
        requestedHandle = nativeHandle;
        SnapCoveWindowCaptureResult result;
        result.image = windowImage;
        result.framePhysical = windowFrame;
        result.backendId = QStringLiteral("fake.window");
        return result;
    }
    void prepareWindowCapture(quintptr nativeHandle, bool) override
    {
        preparedHandles.append(nativeHandle);
    }
    bool prewarm(QString*) override
    {
        return true;
    }
    void release() override {}
    QStringList backendDiagnostics() const override
    {
        return {};
    }
};

SnapCoveCaptureFrame snapCoveMakeFrame()
{
    SnapCoveCaptureFrame frame;
    frame.image = QImage(400, 300, QImage::Format_ARGB32_Premultiplied);
    frame.image.fill(QColor(30, 60, 90));
    frame.screen.name = QStringLiteral("fake-screen");
    frame.screen.geometryPx = QRect(0, 0, 400, 300);
    frame.screen.geometryDip = QRect(0, 0, 400, 300);
    frame.screen.dpr = 1.0;
    return frame;
}

SnapCoveCaptureFrame snapCoveMakeScaledFrame(const QString& name, const QRect& geometryPx,
                                             const QRect& geometryDip, qreal dpr,
                                             const QColor& color)
{
    SnapCoveCaptureFrame frame;
    frame.image = QImage(geometryPx.size(), QImage::Format_ARGB32_Premultiplied);
    frame.image.fill(color);
    frame.screen.name = name;
    frame.screen.geometryPx = geometryPx;
    frame.screen.geometryDip = geometryDip;
    frame.screen.dpr = dpr;
    return frame;
}

}

class TestSelectionController : public QObject
{
    Q_OBJECT

  private slots:
    void createSelectionAndClampToBounds();
    void hitTestClassifiesHandles();
    void moveExistingSelection();
    void resizeFromEdges();
    void minimumSizeDiscardsTinyCreate();
    void setSelectionClampsAndValidates();
    void pressOutsideStartsNewSelection();
    void nudgeMovesAndResizes();
    void overlayConfirmsOnSelectionRelease();
    void overlayDragSelectionAcrossScreens();
    void overlayWaitsForConfirmWhenOptionDisabled();
    void overlayBrowsesSelectionHistoryWithKeys();
    void overlayBrowsesShotHistoryWithBrackets();
    void overlayKeepsConfirmingAfterHistoryAccumulates();
    void overlayWaitsForConfirmWithInitialSelection();
    void overlayInitialSelectionDoesNotAutoCaptureWindow();
    void overlayDisabledHistoryIgnoresBrowseKeys();
    void overlayKeepsSelectionForInlineEditing();
    void overlayKeepsSelectionLiveOnMixedDpr();
    void overlayKeepsSelectionPhysicalAcrossMixedDpr();
    void overlaySelectsWindowOnClick();
    void overlayCapturesWindowOnSingleClick();
    void overlayPreparesWindowCaptureOnHover();
    void overlayCapturesChildControlWithTopLevelHandle();
    void overlayWindowOnlyModeSelectsWholeWindow();
    void overlayDetectNoneModeSkipsWindowSelection();
    void overlaySelectsAnotherWindowOutsideSelection();
    void overlayUsesWindowCaptureWhenSelected();
    void overlayFallsBackWhenWindowCaptureFails();
    void overlaySkipsWindowCaptureAfterMovingSelection();
    void overlayKeepsSelectionDraggableAfterRelease();
    void overlayConfirmsKeptSelectionWithEnter();
    void overlayStaysInteractiveWhenModalDialogOpens();
    void overlayStaysInteractiveWhenModalDialogAlreadyOpen();
    void overlayDoubleClickOpensInlineEditorOnKeptSelection();
    void overlaySamplesColorUnderCursor();
    void overlayTogglesColorFormatWithShift();
    void overlayCopiesColorWithCWithoutFinishing();
    void overlayRendersMagnifierPreview();
    void overlayKeepsMagnifierOverHoveredWindow();
    void overlayAppliesElementDetectionPadding();
    void overlayTabCollapsesHoverToTopLevel();
    void overlayTabSelectionUsesCollapsedWindow();
    void overlayShellElementUsesFrozenFrame();
    void overlayPaintPerformanceOnHiDpi();
    void overlayMoveInvalidatesOnlyChrome();
    void translateOverlayConfirmsImmediatelyWithoutRetainingSelection();
    void translateOverlayPreservesSelectionHistory();
    void translateSelectionStateRejectsReentryAndStaleCallbacks();
    void translateImagePayloadCarriesCaptureImageAndSource();
};

void TestSelectionController::createSelectionAndClampToBounds()
{
    SnapCoveSelectionController controller(2, 10);
    controller.setBounds(QRect(0, 0, 1920, 1080));

    QCOMPARE(controller.interaction(), SnapCoveSelectionController::Interaction::None);
    controller.press(QPoint(100, 100));
    QCOMPARE(controller.interaction(), SnapCoveSelectionController::Interaction::Creating);
    controller.move(QPoint(300, 200));
    QCOMPARE(controller.selection(), snapCoveMakeSelection(QPoint(100, 100), QPoint(300, 200)));
    controller.release(QPoint(300, 200));
    QCOMPARE(controller.interaction(), SnapCoveSelectionController::Interaction::None);
    QVERIFY(controller.hasSelection());
    QCOMPARE(controller.selection(), QRect(100, 100, 201, 101));

    controller.clear();
    controller.press(QPoint(800, 600));
    controller.move(QPoint(500, 400));
    controller.release(QPoint(500, 400));
    QCOMPARE(controller.selection(), QRect(500, 400, 301, 201));

    controller.clear();
    controller.press(QPoint(5000, 5000));
    controller.move(QPoint(-50, -50));
    controller.release(QPoint(-50, -50));
    QCOMPARE(controller.selection(), QRect(0, 0, 1920, 1080));
}

void TestSelectionController::hitTestClassifiesHandles()
{
    const QRect selection(100, 100, 200, 100);
    using Handle = SnapCoveSelectionController::Handle;

    QCOMPARE(SnapCoveSelectionController::hitTest(selection, QPoint(100, 100), 10),
             Handle::TopLeft);
    QCOMPARE(SnapCoveSelectionController::hitTest(selection, QPoint(299, 100), 10),
             Handle::TopRight);
    QCOMPARE(SnapCoveSelectionController::hitTest(selection, QPoint(100, 199), 10),
             Handle::BottomLeft);
    QCOMPARE(SnapCoveSelectionController::hitTest(selection, QPoint(299, 199), 10),
             Handle::BottomRight);
    QCOMPARE(SnapCoveSelectionController::hitTest(selection, QPoint(200, 100), 10), Handle::Top);
    QCOMPARE(SnapCoveSelectionController::hitTest(selection, QPoint(200, 199), 10), Handle::Bottom);
    QCOMPARE(SnapCoveSelectionController::hitTest(selection, QPoint(100, 150), 10), Handle::Left);
    QCOMPARE(SnapCoveSelectionController::hitTest(selection, QPoint(299, 150), 10), Handle::Right);
    QCOMPARE(SnapCoveSelectionController::hitTest(selection, QPoint(200, 150), 10), Handle::Body);
    QCOMPARE(SnapCoveSelectionController::hitTest(selection, QPoint(95, 150), 10), Handle::Left);
    QCOMPARE(SnapCoveSelectionController::hitTest(selection, QPoint(50, 150), 10), Handle::None);
    QCOMPARE(SnapCoveSelectionController::hitTest(QRect(), QPoint(0, 0), 10), Handle::None);
}

void TestSelectionController::moveExistingSelection()
{
    SnapCoveSelectionController controller(2, 10);
    controller.setBounds(QRect(0, 0, 1920, 1080));
    controller.setSelection(QRect(100, 100, 200, 100));

    controller.press(QPoint(200, 150));
    QCOMPARE(controller.interaction(), SnapCoveSelectionController::Interaction::Moving);
    controller.move(QPoint(250, 180));
    QCOMPARE(controller.selection(), QRect(150, 130, 200, 100));
    controller.release(QPoint(250, 180));
    QCOMPARE(controller.interaction(), SnapCoveSelectionController::Interaction::None);

    controller.press(QPoint(200, 150));
    controller.move(QPoint(5000, 5000));
    controller.release(QPoint(5000, 5000));
    QCOMPARE(controller.selection(), QRect(1720, 980, 200, 100));
}

void TestSelectionController::resizeFromEdges()
{
    SnapCoveSelectionController controller(2, 10);
    controller.setBounds(QRect(0, 0, 1920, 1080));
    controller.setSelection(QRect(100, 100, 200, 100));

    controller.press(QPoint(299, 150));
    QCOMPARE(controller.interaction(), SnapCoveSelectionController::Interaction::Resizing);
    controller.move(QPoint(350, 150));
    QCOMPARE(controller.selection(), QRect(100, 100, 251, 100));
    controller.release(QPoint(350, 150));

    controller.press(QPoint(100, 199));
    controller.move(QPoint(80, 230));
    controller.release(QPoint(80, 230));
    QCOMPARE(controller.selection(), QRect(80, 100, 271, 131));
}

void TestSelectionController::minimumSizeDiscardsTinyCreate()
{
    SnapCoveSelectionController controller(5, 10);
    controller.setBounds(QRect(0, 0, 1920, 1080));

    controller.press(QPoint(10, 10));
    controller.move(QPoint(12, 12));
    controller.release(QPoint(12, 12));
    QVERIFY(!controller.hasSelection());

    controller.press(QPoint(10, 10));
    controller.move(QPoint(14, 14));
    controller.release(QPoint(14, 14));
    QVERIFY(controller.hasSelection());
    QCOMPARE(controller.selection(), QRect(10, 10, 5, 5));

    controller.setSelection(QRect(10, 10, 4, 4));
    QVERIFY(!controller.hasSelection());
}

void TestSelectionController::setSelectionClampsAndValidates()
{
    SnapCoveSelectionController controller(2, 10);
    controller.setBounds(QRect(0, 0, 100, 100));

    controller.setSelection(QRect(-20, -20, 200, 200));
    QCOMPARE(controller.selection(), QRect(0, 0, 100, 100));

    controller.setSelection(QRect(50, 50, 20, 20));
    QCOMPARE(controller.selection(), QRect(50, 50, 20, 20));

    controller.clear();
    QVERIFY(!controller.hasSelection());
    QCOMPARE(controller.selection(), QRect());
}

void TestSelectionController::pressOutsideStartsNewSelection()
{
    SnapCoveSelectionController controller(2, 10);
    controller.setBounds(QRect(0, 0, 1920, 1080));
    controller.setSelection(QRect(100, 100, 100, 100));

    controller.press(QPoint(500, 500));
    QCOMPARE(controller.interaction(), SnapCoveSelectionController::Interaction::Creating);
    controller.move(QPoint(400, 400));
    controller.release(QPoint(400, 400));
    QCOMPARE(controller.selection(), QRect(400, 400, 101, 101));
}

void TestSelectionController::nudgeMovesAndResizes()
{
    SnapCoveSelectionController controller(2, 10);
    controller.setBounds(QRect(0, 0, 1920, 1080));
    controller.setSelection(QRect(100, 100, 200, 100));

    controller.nudge(1, 0, false, false);
    QCOMPARE(controller.selection(), QRect(101, 100, 200, 100));
    controller.nudge(1, 1, false, true);
    QCOMPARE(controller.selection(), QRect(111, 110, 200, 100));

    controller.setSelection(QRect(0, 0, 100, 100));
    controller.nudge(-1, -1, false, false);
    QCOMPARE(controller.selection(), QRect(0, 0, 100, 100));

    controller.setSelection(QRect(100, 100, 100, 100));
    controller.nudge(1, 1, true, false);
    QCOMPARE(controller.selection(), QRect(100, 100, 101, 101));
    controller.nudge(-1, -1, true, false);
    QCOMPARE(controller.selection(), QRect(99, 99, 102, 102));

    controller.setSelection(QRect(0, 0, 100, 100));
    controller.nudge(1, 1, true, true);
    QCOMPARE(controller.selection(), QRect(0, 0, 110, 110));
}

void TestSelectionController::overlayConfirmsOnSelectionRelease()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = true;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));
    QVERIFY(manager.isActive());

    platform.cursor = QPoint(60, 50);
    manager.handlePress(0);
    platform.cursor = QPoint(260, 190);
    manager.handleMove(0);
    manager.handleRelease(0);

    QVERIFY(finished);
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::CopyRequested);
    QCOMPARE(result.selectionPhysical, QRect(60, 50, 201, 141));
    QCOMPARE(result.image.size(), QSize(201, 141));
    QVERIFY(!manager.isActive());
}

void TestSelectionController::overlayWaitsForConfirmWhenOptionDisabled()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    SnapCoveOverlayOptions options;

    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&finished](const SnapCoveOverlayResult&) { finished = true; }, &error),
             qPrintable(error));

    platform.cursor = QPoint(20, 20);
    manager.handlePress(0);
    platform.cursor = QPoint(120, 100);
    manager.handleMove(0);
    manager.handleRelease(0);

    QVERIFY(!finished);
    QVERIFY(manager.isActive());
    QCOMPARE(manager.controller().selection(), QRect(20, 20, 101, 81));

    manager.cancel();
    QVERIFY(finished);
    QVERIFY(!manager.isActive());
}

void TestSelectionController::overlayBrowsesSelectionHistoryWithKeys()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = false;
    options.historyPrevKey = QKeySequence(Qt::Key_Comma);
    options.historyNextKey = QKeySequence(Qt::Key_Period);

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    const auto beginSession = [&]()
    {
        finished = false;
        return manager.begin(
            {snapCoveMakeFrame()}, options,
            [&result, &finished](const SnapCoveOverlayResult& value)
            {
                result = value;
                finished = true;
            },
            &error);
    };
    const auto dragSelection = [&](const QPoint& from, const QPoint& to)
    {
        platform.cursor = from;
        manager.handlePress(0);
        platform.cursor = to;
        manager.handleMove(0);
        manager.handleRelease(0);
    };
    const auto pressKey = [&](int key, const QString& text)
    {
        QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier, text);
        manager.handleKeyPress(0, &event);
    };

    QVERIFY2(beginSession(), qPrintable(error));

    dragSelection(QPoint(100, 100), QPoint(180, 160));
    const QRect untouched = manager.controller().selection();
    QVERIFY(!untouched.isEmpty());
    pressKey(Qt::Key_Comma, QStringLiteral(","));
    QCOMPARE(manager.controller().selection(), untouched);
    pressKey(Qt::Key_Period, QStringLiteral("."));
    QCOMPARE(manager.controller().selection(), untouched);
    manager.cancel();
    QVERIFY(finished);

    QVERIFY2(beginSession(), qPrintable(error));
    dragSelection(QPoint(20, 20), QPoint(120, 100));
    const QRect first = manager.controller().selection();
    QCOMPARE(first, QRect(20, 20, 101, 81));
    manager.finishCopy();
    QVERIFY(finished);
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::CopyRequested);

    QVERIFY2(beginSession(), qPrintable(error));
    dragSelection(QPoint(200, 150), QPoint(300, 220));
    const QRect second = manager.controller().selection();
    QCOMPARE(second, QRect(200, 150, 101, 71));
    manager.finishCopy();
    QVERIFY(finished);

    QVERIFY2(beginSession(), qPrintable(error));
    dragSelection(QPoint(50, 250), QPoint(150, 280));
    const QRect third = manager.controller().selection();
    QVERIFY(third != second);

    pressKey(Qt::Key_Comma, QStringLiteral(","));
    QCOMPARE(manager.controller().selection(), second);
    pressKey(Qt::Key_Comma, QStringLiteral(","));
    QCOMPARE(manager.controller().selection(), first);
    pressKey(Qt::Key_Comma, QStringLiteral(","));
    QCOMPARE(manager.controller().selection(), first);
    pressKey(Qt::Key_Period, QStringLiteral("."));
    QCOMPARE(manager.controller().selection(), second);
    pressKey(Qt::Key_Period, QStringLiteral("."));
    QCOMPARE(manager.controller().selection(), third);
    pressKey(Qt::Key_Period, QStringLiteral("."));
    QCOMPARE(manager.controller().selection(), third);
    QVERIFY(!finished);

    pressKey(Qt::Key_Return, QString());
    QVERIFY(finished);
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::CopyRequested);
    QCOMPARE(result.selectionPhysical, third);
    QVERIFY(!manager.isActive());
}

void TestSelectionController::overlayBrowsesShotHistoryWithBrackets()
{
    QTemporaryDir historyDir;
    QVERIFY(historyDir.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(historyDir.path(), &error), qPrintable(error));

    QImage desktop(400, 300, QImage::Format_ARGB32_Premultiplied);
    desktop.fill(QColor(20, 40, 60));
    SnapCoveHistorySnapshot snapshot;
    snapshot.desktopImage = desktop;
    snapshot.selectionRect = QRect(20, 20, 100, 80);
    const QString annotationJson =
        QStringLiteral("{\"version\":1,\"canvas\":{\"width\":100,\"height\":80},"
                       "\"items\":[]}");
    const qint64 olderId =
        history.addRecord(desktop.copy(snapshot.selectionRect), QStringLiteral("region"),
                          annotationJson, snapshot, &error);
    QVERIFY2(olderId > 0, qPrintable(error));

    QImage newer(64, 48, QImage::Format_ARGB32_Premultiplied);
    newer.fill(Qt::red);
    QVERIFY2(history.addRecord(newer, QStringLiteral("region"), QString(), &error) > 0,
             qPrintable(error));

    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    SnapCoveOverlayOptions defaults;
    QCOMPARE(defaults.historyPrevKey, QKeySequence(QStringLiteral(",")));
    QCOMPARE(defaults.historyNextKey, QKeySequence(QStringLiteral(".")));
    QCOMPARE(defaults.shotHistoryPrevKey, QKeySequence(QStringLiteral("[")));
    QCOMPARE(defaults.shotHistoryNextKey, QKeySequence(QStringLiteral("]")));

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = false;
    options.allowSelectionHistoryBrowse = false;
    options.allowShotHistoryBrowse = true;
    options.historyService = &history;
    options.shotHistoryCount = 1;
    options.shotHistoryPrevKey = QKeySequence(QStringLiteral("["));
    options.shotHistoryNextKey = QKeySequence(QStringLiteral("]"));

    SnapCoveOverlayResult result;
    bool finished = false;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    const auto pressKey = [&manager](int key, const QString& text)
    {
        QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier, text);
        manager.handleKeyPress(0, &event);
    };

    pressKey(Qt::Key_BracketLeft, QStringLiteral("["));
    QTRY_COMPARE_WITH_TIMEOUT(manager.controller().selection(), snapshot.selectionRect, 5000);
    QCOMPARE(manager.controller().selection(), snapshot.selectionRect);
    QVERIFY(manager.isShowingShotHistory());

    const auto historyFrameVisible = []
    {
        for (QWidget* widget : QApplication::topLevelWidgets())
        {
            if (widget->objectName() != QStringLiteral("snapCoveOverlayWindow"))
            {
                continue;
            }
            if (auto* overlay = qobject_cast<SnapCoveOverlayWindow*>(widget))
            {
                if (overlay->snapCoveHasHistoryFrame())
                {
                    return true;
                }
            }
        }
        return false;
    };
    QTRY_VERIFY_WITH_TIMEOUT(historyFrameVisible(), 5000);

    pressKey(Qt::Key_BracketLeft, QStringLiteral("["));
    QCOMPARE(manager.controller().selection(), snapshot.selectionRect);

    pressKey(Qt::Key_BracketRight, QStringLiteral("]"));
    QVERIFY(!manager.isShowingShotHistory());
    QVERIFY(manager.controller().selection().isEmpty());

    pressKey(Qt::Key_BracketLeft, QStringLiteral("["));
    QTRY_COMPARE_WITH_TIMEOUT(manager.controller().selection(), snapshot.selectionRect, 5000);
    pressKey(Qt::Key_Return, QString());
    QVERIFY(finished);
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::CopyRequested);
    QCOMPARE(result.selectionPhysical, snapshot.selectionRect);
    QCOMPARE(result.image.size(), snapshot.selectionRect.size());
    QCOMPARE(result.desktopImage.size(), desktop.size());
    QCOMPARE(result.historyRecordId, olderId);
    QCOMPARE(result.historyAnnotationJson, annotationJson);
    QCOMPARE(result.image.pixelColor(50, 40), QColor(20, 40, 60));
}

void TestSelectionController::overlayKeepsConfirmingAfterHistoryAccumulates()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = true;
    QVERIFY(options.allowSelectionHistoryBrowse);
    QVERIFY(!options.hasInitialSelection);

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    const auto beginSession = [&]()
    {
        finished = false;
        return manager.begin(
            {snapCoveMakeFrame()}, options,
            [&result, &finished](const SnapCoveOverlayResult& value)
            {
                result = value;
                finished = true;
            },
            &error);
    };
    const auto dragSelection = [&](const QPoint& from, const QPoint& to)
    {
        platform.cursor = from;
        manager.handlePress(0);
        platform.cursor = to;
        manager.handleMove(0);
        manager.handleRelease(0);
    };

    QVERIFY2(beginSession(), qPrintable(error));
    dragSelection(QPoint(20, 20), QPoint(120, 100));
    QVERIFY(finished);
    QCOMPARE(result.selectionPhysical, QRect(20, 20, 101, 81));

    QVERIFY2(beginSession(), qPrintable(error));
    dragSelection(QPoint(200, 150), QPoint(300, 220));
    QVERIFY(finished);
    QCOMPARE(result.selectionPhysical, QRect(200, 150, 101, 71));

    QVERIFY2(beginSession(), qPrintable(error));
    dragSelection(QPoint(50, 250), QPoint(150, 280));
    QVERIFY(finished);
    QCOMPARE(result.selectionPhysical, QRect(50, 250, 101, 31));
    QVERIFY(!manager.isActive());
}

void TestSelectionController::overlayWaitsForConfirmWithInitialSelection()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = true;
    options.hasInitialSelection = true;
    options.initialSelectionPhysical = QRect(300, 220, 60, 50);

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));
    QCOMPARE(manager.controller().selection(), QRect(300, 220, 60, 50));

    platform.cursor = QPoint(20, 20);
    manager.handlePress(0);
    platform.cursor = QPoint(120, 100);
    manager.handleMove(0);
    manager.handleRelease(0);

    QVERIFY(!finished);
    QVERIFY(manager.isActive());
    QCOMPARE(manager.controller().selection(), QRect(20, 20, 101, 81));

    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QString());
    manager.handleKeyPress(0, &enter);
    QVERIFY(finished);
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::CopyRequested);
    QCOMPARE(result.selectionPhysical, QRect(20, 20, 101, 81));
}

void TestSelectionController::overlayInitialSelectionDoesNotAutoCaptureWindow()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);
    platform.window.valid = true;
    platform.window.framePhysical = QRect(50, 40, 200, 150);
    platform.window.title = QStringLiteral("Window A");

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = true;
    options.hasInitialSelection = true;
    options.initialSelectionPhysical = QRect(300, 220, 60, 50);

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    platform.cursor = QPoint(100, 100);
    manager.handlePress(0);
    manager.handleRelease(0);
    QVERIFY(!finished);
    QVERIFY(manager.isActive());
    QCOMPARE(manager.controller().selection(), QRect(50, 40, 200, 150));

    QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QString());
    manager.handleKeyPress(0, &enter);
    QVERIFY(finished);
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::CopyRequested);
    QCOMPARE(result.selectionPhysical, QRect(50, 40, 200, 150));
}

void TestSelectionController::overlayDisabledHistoryIgnoresBrowseKeys()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = false;
    options.allowSelectionHistoryBrowse = false;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    const auto beginSession = [&]()
    {
        finished = false;
        return manager.begin(
            {snapCoveMakeFrame()}, options,
            [&result, &finished](const SnapCoveOverlayResult& value)
            {
                result = value;
                finished = true;
            },
            &error);
    };
    const auto dragSelection = [&](const QPoint& from, const QPoint& to)
    {
        platform.cursor = from;
        manager.handlePress(0);
        platform.cursor = to;
        manager.handleMove(0);
        manager.handleRelease(0);
    };
    const auto pressKey = [&](int key, const QString& text)
    {
        QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier, text);
        manager.handleKeyPress(0, &event);
    };

    QVERIFY2(beginSession(), qPrintable(error));
    dragSelection(QPoint(20, 20), QPoint(120, 100));
    manager.finishCopy();
    QVERIFY(finished);

    QVERIFY2(beginSession(), qPrintable(error));
    dragSelection(QPoint(200, 150), QPoint(300, 220));
    const QRect current = manager.controller().selection();
    QCOMPARE(current, QRect(200, 150, 101, 71));

    pressKey(Qt::Key_Comma, QStringLiteral(","));
    QCOMPARE(manager.controller().selection(), current);
    pressKey(Qt::Key_Period, QStringLiteral("."));
    QCOMPARE(manager.controller().selection(), current);
    QVERIFY(!finished);
}

void TestSelectionController::overlayDragSelectionAcrossScreens()
{
    SnapCoveScreenInfo left;
    left.name = QStringLiteral("left");
    left.geometryPx = QRect(0, 0, 1920, 1080);
    left.geometryDip = QRect(0, 0, 1920, 1080);
    left.dpr = 1.0;
    left.isPrimary = true;
    SnapCoveScreenInfo right;
    right.name = QStringLiteral("right");
    right.geometryPx = QRect(1920, 0, 1920, 1080);
    right.geometryDip = QRect(1920, 0, 1920, 1080);
    right.dpr = 1.0;

    SnapCoveCaptureFrame leftFrame;
    leftFrame.image = QImage(left.geometryPx.size(), QImage::Format_ARGB32_Premultiplied);
    leftFrame.image.fill(QColor(200, 10, 10));
    leftFrame.screen = left;
    leftFrame.backendId = QStringLiteral("fake.left");
    SnapCoveCaptureFrame rightFrame;
    rightFrame.image = QImage(right.geometryPx.size(), QImage::Format_ARGB32_Premultiplied);
    rightFrame.image.fill(QColor(10, 60, 200));
    rightFrame.screen = right;
    rightFrame.backendId = QStringLiteral("fake.right");

    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = true;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {leftFrame, rightFrame}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    platform.cursor = QPoint(1500, 400);
    manager.handlePress(0);
    platform.cursor = QPoint(2000, 500);
    manager.handleMove(0);
    platform.cursor = QPoint(2600, 700);
    manager.handleMove(1);
    manager.handleRelease(0);

    QVERIFY(finished);
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::CopyRequested);
    const QRect expectedSelection(1500, 400, 1101, 301);
    QCOMPARE(result.selectionPhysical, expectedSelection);
    QCOMPARE(result.screenDpr, 1.0);
    QCOMPARE(result.selectionDip, expectedSelection);

    QCOMPARE(result.image.size(), QSize(1101, 301));
    QCOMPARE(result.image.pixelColor(10, 10), QColor(200, 10, 10));
    QCOMPARE(result.image.pixelColor(419, 300), QColor(200, 10, 10));
    QCOMPARE(result.image.pixelColor(420, 10), QColor(10, 60, 200));
    QCOMPARE(result.image.pixelColor(1099, 300), QColor(10, 60, 200));

    QVERIFY(!manager.isActive());
}

void TestSelectionController::overlayKeepsSelectionForInlineEditing()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = true;
    options.keepSelectionVisible = true;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    platform.cursor = QPoint(60, 50);
    manager.handlePress(0);
    platform.cursor = QPoint(260, 190);
    manager.handleMove(0);
    manager.handleRelease(0);

    QVERIFY(finished);
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::CopyRequested);
    QCOMPARE(result.selectionDip, QRect(60, 50, 201, 141));
    QCOMPARE(result.screenDpr, 1.0);
    QVERIFY(manager.isActive());
    QVERIFY(manager.isKeptVisible());

    QVERIFY(result.liveSelectionSupported);
    QCOMPARE(result.desktopImage.size(), QSize(400, 300));
    QCOMPARE(result.desktopGeometryPhysical, QRect(0, 0, 400, 300));
    QCOMPARE(result.selectionBoundsDip, QRect(0, 0, 400, 300));

    QRect appliedDip;
    QRect appliedPhysical;
    QVERIFY2(manager.updateKeptSelectionDip(QRect(100, 80, 120, 90), &appliedDip, &appliedPhysical,
                                            &error),
             qPrintable(error));
    QCOMPARE(appliedDip, QRect(100, 80, 120, 90));
    QCOMPARE(appliedPhysical, QRect(100, 80, 120, 90));
    QCOMPARE(manager.controller().selection(), QRect(100, 80, 120, 90));

    QVERIFY2(manager.updateKeptSelectionDip(QRect(350, 250, 200, 200), &appliedDip,
                                            &appliedPhysical, &error),
             qPrintable(error));
    QCOMPARE(appliedPhysical, QRect(350, 250, 50, 50));
    QCOMPARE(manager.controller().selection(), QRect(350, 250, 50, 50));

    manager.dismissKeptOverlay();
    QVERIFY(!manager.isActive());
    QVERIFY(!manager.isKeptVisible());
}

void TestSelectionController::overlayKeepsSelectionLiveOnMixedDpr()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    const SnapCoveCaptureFrame primary =
        snapCoveMakeScaledFrame(QStringLiteral("primary"), QRect(0, 0, 800, 600),
                                QRect(0, 0, 533, 400), 1.5, QColor(30, 60, 90));
    const SnapCoveCaptureFrame secondary =
        snapCoveMakeScaledFrame(QStringLiteral("secondary"), QRect(800, 0, 500, 600),
                                QRect(533, 0, 400, 480), 1.25, QColor(90, 60, 30));

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = true;
    options.keepSelectionVisible = true;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {primary, secondary}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    platform.cursor = QPoint(100, 100);
    manager.handlePress(0);
    platform.cursor = QPoint(400, 350);
    manager.handleMove(0);
    manager.handleRelease(0);

    QVERIFY(finished);
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::CopyRequested);
    QVERIFY(manager.isKeptVisible());
    QCOMPARE(result.screenDpr, 1.5);
    QVERIFY(result.liveSelectionSupported);
    QCOMPARE(result.desktopGeometryPhysical, QRect(0, 0, 1300, 600));
    QCOMPARE(result.desktopImage.size(), QSize(1300, 600));
    QCOMPARE(result.selectionBoundsDip, QRect(0, 0, 933, 480));

    QRect appliedDip;
    QRect appliedPhysical;
    QVERIFY2(manager.updateKeptSelectionDip(QRect(20, 20, 100, 80), &appliedDip, &appliedPhysical,
                                            &error),
             qPrintable(error));
    QCOMPARE(appliedDip, QRect(20, 20, 100, 80));
    QCOMPARE(appliedPhysical, QRect(30, 30, 150, 120));
    QCOMPARE(manager.controller().selection(), QRect(30, 30, 150, 120));

    QVERIFY2(manager.updateKeptSelectionDip(QRect(573, 20, 100, 80), &appliedDip, &appliedPhysical,
                                            &error),
             qPrintable(error));
    QCOMPARE(appliedDip, QRect(573, 20, 100, 80));
    QCOMPARE(appliedPhysical, QRect(850, 25, 125, 100));
    QCOMPARE(manager.controller().selection(), QRect(850, 25, 125, 100));

    QVERIFY2(manager.updateKeptSelectionDip(QRect(400, 20, 400, 80), &appliedDip, &appliedPhysical,
                                            &error),
             qPrintable(error));
    QCOMPARE(appliedPhysical, QRect(600, 30, 600, 120));
    QCOMPARE(appliedDip, QRect(400, 20, 400, 80));
    QCOMPARE(manager.controller().selection(), QRect(600, 30, 600, 120));

    manager.dismissKeptOverlay();
    QVERIFY(!manager.isKeptVisible());
}

void TestSelectionController::overlayKeepsSelectionPhysicalAcrossMixedDpr()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    const SnapCoveCaptureFrame primary =
        snapCoveMakeScaledFrame(QStringLiteral("primary"), QRect(0, 0, 960, 540),
                                QRect(0, 0, 640, 360), 1.5, QColor(30, 60, 90));
    const SnapCoveCaptureFrame secondary =
        snapCoveMakeScaledFrame(QStringLiteral("secondary"), QRect(-640, 72, 640, 360),
                                QRect(-640, 72, 512, 288), 1.25, QColor(90, 60, 30));

    SnapCoveOverlayOptions options;
    options.keepSelectionVisible = true;
    options.hasInitialSelection = true;
    options.initialSelectionPhysical = QRect(100, 200, 200, 120);

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {primary, secondary}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));
    QVERIFY(!finished);

    manager.finishCopy();
    QVERIFY(finished);
    QVERIFY(manager.isKeptVisible());
    QCOMPARE(result.selectionBoundsPhysical, QRect(-640, 0, 1600, 540));
    QCOMPARE(result.screens.size(), 2);

    QRect appliedPhysical;
    QRect appliedDip;
    QVERIFY2(manager.updateKeptSelectionPhysical(QRect(-100, 200, 150, 100), &appliedPhysical,
                                                 &appliedDip, &error),
             qPrintable(error));
    QCOMPARE(appliedPhysical, QRect(-100, 200, 150, 100));
    QCOMPARE(appliedDip, QRect(-208, 174, 120, 80));
    QCOMPARE(manager.controller().selection(), QRect(-100, 200, 150, 100));

    manager.dismissKeptOverlay();
    QVERIFY(!manager.isKeptVisible());
}

void TestSelectionController::overlaySelectsWindowOnClick()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);
    platform.window.valid = true;
    platform.window.nativeHandle = 42;
    platform.window.framePhysical = QRect(50, 40, 200, 150);
    platform.window.title = QStringLiteral("Window A");

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = false;

    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&finished](const SnapCoveOverlayResult&) { finished = true; }, &error),
             qPrintable(error));

    platform.cursor = QPoint(100, 100);
    manager.handlePress(0);
    manager.handleRelease(0);

    QVERIFY(!finished);
    QVERIFY(manager.isActive());
    QCOMPARE(manager.controller().selection(), QRect(50, 40, 200, 150));
    QCOMPARE(manager.hoverWindow().nativeHandle, quintptr(42));
}

void TestSelectionController::overlayCapturesWindowOnSingleClick()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);
    platform.window.valid = true;
    platform.window.framePhysical = QRect(50, 40, 200, 150);
    platform.window.title = QStringLiteral("Window A");

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = true;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    platform.cursor = QPoint(100, 100);
    manager.handlePress(0);
    manager.handleRelease(0);

    QVERIFY(finished);
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::CopyRequested);
    QCOMPARE(result.selectionPhysical, QRect(50, 40, 200, 150));
    QCOMPARE(result.image.size(), QSize(200, 150));
}

void TestSelectionController::overlayPreparesWindowCaptureOnHover()
{
    SnapCoveFakePlatform platform;
    SnapCoveFakeCaptureService capture;
    SnapCoveOverlayManager manager(&platform, nullptr);
    manager.setCaptureService(&capture);

    platform.window.valid = true;
    platform.window.nativeHandle = 42;
    platform.window.framePhysical = QRect(50, 40, 200, 150);
    platform.cursor = QPoint(100, 100);

    SnapCoveOverlayOptions options;
    options.uiDetectMode = SnapCoveUiDetectMode::Element;

    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options, [](const SnapCoveOverlayResult&) {}, &error),
             qPrintable(error));

    QVERIFY(!capture.preparedHandles.isEmpty());
    QCOMPARE(capture.preparedHandles.last(), quintptr(42));

    platform.cursor = QPoint(10, 290);
    manager.handleMove(0);
    QCOMPARE(capture.preparedHandles.last(), quintptr(0));
}

void TestSelectionController::overlayCapturesChildControlWithTopLevelHandle()
{
    SnapCoveFakePlatform platform;
    SnapCoveFakeCaptureService capture;
    SnapCoveOverlayManager manager(&platform, nullptr);
    manager.setCaptureService(&capture);

    platform.window.valid = true;
    platform.window.nativeHandle = 42;
    platform.window.topLevelHandle = 99;
    platform.window.framePhysical = QRect(70, 60, 80, 40);

    capture.windowFrame = QRect(40, 30, 200, 150);
    capture.windowImage = QImage(200, 150, QImage::Format_RGB32);
    capture.windowImage.fill(QColor(200, 0, 200));

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = true;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    platform.cursor = QPoint(100, 80);
    manager.handlePress(0);
    manager.handleRelease(0);

    QVERIFY(finished);
    QCOMPARE(capture.requestedHandle, quintptr(99));
    QCOMPARE(result.selectionPhysical, QRect(70, 60, 80, 40));
    QCOMPARE(result.image.size(), QSize(80, 40));
    QCOMPARE(result.image.pixelColor(5, 5), QColor(200, 0, 200));
}

void TestSelectionController::overlayWindowOnlyModeSelectsWholeWindow()
{
    SnapCoveFakePlatform platform;
    SnapCoveFakeCaptureService capture;
    SnapCoveOverlayManager manager(&platform, nullptr);
    manager.setCaptureService(&capture);

    platform.window.valid = true;
    platform.window.nativeHandle = 42;
    platform.window.topLevelHandle = 99;
    platform.window.framePhysical = QRect(70, 60, 80, 40);
    platform.wholeWindowFrame = QRect(40, 30, 200, 150);

    capture.windowFrame = QRect(40, 30, 200, 150);
    capture.windowImage = QImage(200, 150, QImage::Format_RGB32);
    capture.windowImage.fill(QColor(10, 20, 30));

    SnapCoveOverlayOptions options;
    options.uiDetectMode = SnapCoveUiDetectMode::Window;
    options.confirmOnSelectionRelease = true;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    platform.cursor = QPoint(100, 80);
    manager.handlePress(0);
    manager.handleRelease(0);

    QVERIFY(finished);
    QCOMPARE(result.selectionPhysical, QRect(40, 30, 200, 150));
    QCOMPARE(result.image.size(), QSize(200, 150));
    QCOMPARE(capture.requestedHandle, quintptr(99));
}

void TestSelectionController::overlayDetectNoneModeSkipsWindowSelection()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    platform.window.valid = true;
    platform.window.nativeHandle = 42;
    platform.window.framePhysical = QRect(50, 40, 200, 150);

    SnapCoveOverlayOptions options;
    options.uiDetectMode = SnapCoveUiDetectMode::None;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    platform.cursor = QPoint(100, 100);
    manager.handleMove(0);
    QVERIFY(!manager.hasHoverWindow());

    manager.handlePress(0);
    manager.handleRelease(0);
    QVERIFY(finished);
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::Cancelled);
}

void TestSelectionController::overlaySelectsAnotherWindowOutsideSelection()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);
    platform.window.valid = true;
    platform.window.nativeHandle = 42;
    platform.window.framePhysical = QRect(50, 40, 200, 150);

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = false;

    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&finished](const SnapCoveOverlayResult&) { finished = true; }, &error),
             qPrintable(error));

    platform.cursor = QPoint(100, 100);
    manager.handlePress(0);
    manager.handleRelease(0);
    QCOMPARE(manager.controller().selection(), QRect(50, 40, 200, 150));

    platform.window.nativeHandle = 43;
    platform.window.framePhysical = QRect(260, 210, 100, 80);
    platform.cursor = QPoint(300, 250);
    manager.handlePress(0);
    manager.handleRelease(0);

    QVERIFY(!finished);
    QVERIFY(manager.isActive());
    QCOMPARE(manager.controller().selection(), QRect(260, 210, 100, 80));
    QCOMPARE(manager.hoverWindow().nativeHandle, quintptr(43));
}

void TestSelectionController::overlayUsesWindowCaptureWhenSelected()
{
    SnapCoveFakePlatform platform;
    SnapCoveFakeCaptureService capture;
    SnapCoveOverlayManager manager(&platform, nullptr);
    manager.setCaptureService(&capture);

    platform.window.valid = true;
    platform.window.nativeHandle = 42;
    platform.window.framePhysical = QRect(50, 40, 200, 150);
    capture.windowFrame = QRect(50, 40, 200, 150);
    capture.windowImage = QImage(200, 150, QImage::Format_RGB32);
    capture.windowImage.fill(QColor(200, 0, 200));

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = true;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    platform.cursor = QPoint(100, 100);
    manager.handlePress(0);
    manager.handleRelease(0);

    QVERIFY(finished);
    QCOMPARE(capture.requestedHandle, quintptr(42));
    QCOMPARE(result.selectionPhysical, QRect(50, 40, 200, 150));
    QCOMPARE(result.image.size(), QSize(200, 150));
    QCOMPARE(result.image.pixelColor(10, 10), QColor(200, 0, 200));
    QCOMPARE(result.backends, QStringList{QStringLiteral("fake.window")});
}

void TestSelectionController::overlayFallsBackWhenWindowCaptureFails()
{
    SnapCoveFakePlatform platform;
    SnapCoveFakeCaptureService capture;
    SnapCoveOverlayManager manager(&platform, nullptr);
    manager.setCaptureService(&capture);

    platform.window.valid = true;
    platform.window.nativeHandle = 42;
    platform.window.framePhysical = QRect(50, 40, 200, 150);
    capture.windowFrame = QRect(50, 40, 200, 150);

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = true;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    platform.cursor = QPoint(100, 100);
    manager.handlePress(0);
    manager.handleRelease(0);

    QVERIFY(finished);
    QCOMPARE(capture.requestedHandle, quintptr(42));
    QCOMPARE(result.image.size(), QSize(200, 150));
    QCOMPARE(result.image.pixelColor(10, 10), QColor(30, 60, 90));
    QVERIFY(result.backends.isEmpty());
}

void TestSelectionController::overlaySkipsWindowCaptureAfterMovingSelection()
{
    SnapCoveFakePlatform platform;
    SnapCoveFakeCaptureService capture;
    SnapCoveOverlayManager manager(&platform, nullptr);
    manager.setCaptureService(&capture);

    platform.window.valid = true;
    platform.window.nativeHandle = 42;
    platform.window.framePhysical = QRect(50, 40, 200, 150);
    capture.windowFrame = QRect(50, 40, 200, 150);
    capture.windowImage = QImage(200, 150, QImage::Format_RGB32);
    capture.windowImage.fill(QColor(200, 0, 200));

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = false;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    platform.cursor = QPoint(100, 100);
    manager.handlePress(0);
    manager.handleRelease(0);
    QCOMPARE(manager.controller().selection(), QRect(50, 40, 200, 150));

    manager.handlePress(0);
    platform.cursor = QPoint(140, 140);
    manager.handleMove(0);
    manager.handleRelease(0);
    QVERIFY(manager.isActive());
    manager.finishCopy();

    QVERIFY(finished);
    QCOMPARE(capture.requestedHandle, quintptr(0));
    QCOMPARE(result.selectionPhysical, QRect(90, 80, 200, 150));
    QCOMPARE(result.image.pixelColor(10, 10), QColor(30, 60, 90));
    QVERIFY(result.backends.isEmpty());
}

void TestSelectionController::overlayKeepsSelectionDraggableAfterRelease()
{
    SnapCoveFakePlatform platform;
    SnapCoveFakeCaptureService capture;
    SnapCoveOverlayManager manager(&platform, nullptr);
    manager.setCaptureService(&capture);

    SnapCoveOverlayOptions options;
    options.editOnConfirm = true;
    options.keepSelectionVisible = true;
    options.confirmOnSelectionRelease = false;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    platform.cursor = QPoint(50, 40);
    manager.handlePress(0);
    platform.cursor = QPoint(250, 190);
    manager.handleMove(0);
    manager.handleRelease(0);

    QVERIFY(!finished);
    QVERIFY(manager.isActive());
    QCOMPARE(manager.controller().selection(), QRect(50, 40, 201, 151));

    platform.cursor = QPoint(150, 120);
    manager.handlePress(0);
    QCOMPARE(manager.controller().interaction(), SnapCoveSelectionController::Interaction::Moving);
    platform.cursor = QPoint(190, 150);
    manager.handleMove(0);
    QCOMPARE(manager.controller().selection(), QRect(90, 70, 201, 151));
    manager.handleRelease(0);
    QVERIFY(!finished);
    QCOMPARE(manager.controller().selection(), QRect(90, 70, 201, 151));

    platform.cursor = QPoint(290, 220);
    manager.handlePress(0);
    QCOMPARE(manager.controller().interaction(),
             SnapCoveSelectionController::Interaction::Resizing);
    platform.cursor = QPoint(320, 250);
    manager.handleMove(0);
    manager.handleRelease(0);
    QVERIFY(!finished);
    QCOMPARE(manager.controller().selection(), QRect(90, 70, 231, 181));

    QKeyEvent enterEvent(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    manager.handleKeyPress(0, &enterEvent);
    QVERIFY(finished);
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::CopyRequested);
    QCOMPARE(result.selectionPhysical, QRect(90, 70, 231, 181));
}

void TestSelectionController::overlayConfirmsKeptSelectionWithEnter()
{
    SnapCoveFakePlatform platform;
    SnapCoveFakeCaptureService capture;
    SnapCoveOverlayManager manager(&platform, nullptr);
    manager.setCaptureService(&capture);

    SnapCoveOverlayOptions options;
    options.editOnConfirm = true;
    options.confirmOnSelectionRelease = false;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    platform.cursor = QPoint(20, 20);
    manager.handlePress(0);
    platform.cursor = QPoint(120, 100);
    manager.handleMove(0);
    manager.handleRelease(0);
    QVERIFY(!finished);

    platform.cursor = QPoint(70, 60);
    manager.handleDoubleClick(0);
    QVERIFY(finished);
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::CopyRequested);
    QCOMPARE(result.selectionPhysical, QRect(20, 20, 101, 81));
}

void TestSelectionController::overlayStaysInteractiveWhenModalDialogOpens()
{
    SnapCoveFakePlatform platform;
    SnapCoveFakeCaptureService capture;
    SnapCoveOverlayManager manager(&platform, nullptr);
    manager.setCaptureService(&capture);

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = false;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    SnapCoveOverlayWindow* overlay = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveOverlayWindow*>(widget))
        {
            overlay = candidate;
            break;
        }
    }
    QVERIFY(overlay);
    QVERIFY(overlay->windowHandle());

    QDialog modal;
    modal.setWindowModality(Qt::ApplicationModal);
    modal.show();
    QVERIFY(QApplication::activeModalWidget() != nullptr);
    QCoreApplication::processEvents();

    QTest::keyClick(overlay->windowHandle(), Qt::Key_Escape);
    QVERIFY2(finished, "模态窗口打开后遮罩收不到按键，截图流程会卡死");
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::Cancelled);

    modal.close();
    QCoreApplication::processEvents();
}

void TestSelectionController::overlayStaysInteractiveWhenModalDialogAlreadyOpen()
{
    QDialog modal;
    modal.setWindowModality(Qt::ApplicationModal);
    modal.show();
    QVERIFY(QApplication::activeModalWidget() != nullptr);

    SnapCoveFakePlatform platform;
    SnapCoveFakeCaptureService capture;
    SnapCoveOverlayManager manager(&platform, nullptr);
    manager.setCaptureService(&capture);

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = false;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    SnapCoveOverlayWindow* overlay = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveOverlayWindow*>(widget))
        {
            overlay = candidate;
            break;
        }
    }
    QVERIFY(overlay);
    QVERIFY(overlay->windowHandle());
    QCoreApplication::processEvents();

    QTest::keyClick(overlay->windowHandle(), Qt::Key_Escape);
    QVERIFY2(finished, "模态窗口已存在时新建的遮罩收不到按键");
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::Cancelled);

    modal.close();
    QCoreApplication::processEvents();
}

void TestSelectionController::overlayDoubleClickOpensInlineEditorOnKeptSelection()
{
    SnapCoveFakePlatform platform;
    SnapCoveFakeCaptureService capture;
    SnapCoveOverlayManager manager(&platform, nullptr);
    manager.setCaptureService(&capture);

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = false;
    options.keepSelectionVisible = true;
    options.editOnConfirm = true;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    platform.cursor = QPoint(60, 50);
    manager.handlePress(0);
    platform.cursor = QPoint(260, 190);
    manager.handleMove(0);
    manager.handleRelease(0);
    QVERIFY(!finished);
    QVERIFY(manager.isActive());
    QVERIFY(!manager.isKeptVisible());

    platform.cursor = QPoint(120, 100);
    manager.handleDoubleClick(0);
    QVERIFY(finished);
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::CopyRequested);
    QCOMPARE(result.selectionPhysical, QRect(60, 50, 201, 141));
    QVERIFY(!result.image.isNull());

    manager.handleDoubleClick(0);
    QCoreApplication::processEvents();

    manager.dismissKeptOverlay();
    QCoreApplication::processEvents();
}

void TestSelectionController::overlaySamplesColorUnderCursor()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    SnapCoveCaptureFrame frame = snapCoveMakeFrame();
    for (int y = 0; y < 4; ++y)
    {
        for (int x = 0; x < 4; ++x)
        {
            frame.image.setPixelColor(x, y, QColor(255, 0, 0));
        }
    }

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = false;

    QString error;
    QVERIFY2(manager.begin(
                 {frame}, options, [](const SnapCoveOverlayResult&) {}, &error),
             qPrintable(error));

    QCOMPARE(manager.colorAt(QPoint(1, 1)), QColor(255, 0, 0));
    QCOMPARE(manager.colorAt(QPoint(200, 200)), QColor(30, 60, 90));
    QCOMPARE(manager.colorAt(QPoint(9999, 9999)), QColor(0, 0, 0));

    manager.cancel();
}

void TestSelectionController::overlayTogglesColorFormatWithShift()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    QCOMPARE(SnapCoveOverlayOptions{}.colorFormat, SnapCoveColorFormat::Rgb);
    QCOMPARE(snapCoveColorFormatFromKey(QStringLiteral("rgb")), SnapCoveColorFormat::Rgb);

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = false;
    options.colorFormat = SnapCoveColorFormat::Hex;

    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options, [](const SnapCoveOverlayResult&) {}, &error),
             qPrintable(error));
    QCOMPARE(manager.colorFormat(), SnapCoveColorFormat::Hex);

    SnapCoveOverlayWindow* overlay = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveOverlayWindow*>(widget))
        {
            overlay = candidate;
            break;
        }
    }
    QVERIFY(overlay);
    QVERIFY(overlay->windowHandle());
    QCoreApplication::processEvents();

    QTest::keyClick(overlay->windowHandle(), Qt::Key_Shift);
    QCOMPARE(manager.colorFormat(), SnapCoveColorFormat::Rgb);
    QTest::keyClick(overlay->windowHandle(), Qt::Key_Shift);
    QCOMPARE(manager.colorFormat(), SnapCoveColorFormat::Hex);

    QCOMPARE(snapCoveColorValue(QColor(18, 19, 20), SnapCoveColorFormat::Hex),
             QStringLiteral("#121314"));
    QCOMPARE(snapCoveColorValue(QColor(18, 19, 20), SnapCoveColorFormat::Rgb),
             QStringLiteral("18, 19, 20"));

    manager.cancel();
}

void TestSelectionController::overlayCopiesColorWithCWithoutFinishing()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    SnapCoveCaptureFrame frame = snapCoveMakeFrame();
    frame.image.setPixelColor(10, 10, QColor(18, 19, 20));

    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = false;
    options.colorFormat = SnapCoveColorFormat::Rgb;

    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {frame}, options, [&finished](const SnapCoveOverlayResult&) { finished = true; },
                 &error),
             qPrintable(error));

    platform.cursor = QPoint(10, 10);

    SnapCoveOverlayWindow* overlay = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveOverlayWindow*>(widget))
        {
            overlay = candidate;
            break;
        }
    }
    QVERIFY(overlay);
    QVERIFY(overlay->windowHandle());
    QCoreApplication::processEvents();

    QTest::keyClick(overlay->windowHandle(), Qt::Key_C);
    QVERIFY(!finished);
    QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("18, 19, 20"));

    manager.cancel();
}

void TestSelectionController::overlayRendersMagnifierPreview()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    SnapCoveCaptureFrame frame = snapCoveMakeFrame();
    frame.image.fill(QColor(24, 26, 30));
    for (int y = 60; y < 140; ++y)
    {
        for (int x = 60; x < 240; ++x)
        {
            frame.image.setPixelColor(x, y, QColor((x * 255) / 240, (y * 255) / 140, 200));
        }
    }

    SnapCoveOverlayOptions options;
    options.showMagnifier = true;
    options.showCrosshair = true;
    options.showSizeInfo = true;
    options.showMagnifierGrid = true;
    options.colorFormat = SnapCoveColorFormat::Rgb;
    options.magnifierZoom = 10;
    options.confirmOnSelectionRelease = false;

    platform.cursor = QPoint(200, 150);
    QString error;
    QVERIFY2(manager.begin(
                 {frame}, options, [](const SnapCoveOverlayResult&) {}, &error),
             qPrintable(error));

    SnapCoveOverlayWindow* overlay = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveOverlayWindow*>(widget))
        {
            overlay = candidate;
            break;
        }
    }
    QVERIFY(overlay);
    QCoreApplication::processEvents();

    const QPixmap shot = overlay->grab();
    QVERIFY(!shot.isNull());
    const QString path =
        QDir(QDir::currentPath()).filePath(QStringLiteral("snapcove_magnifier_preview.png"));
    QVERIFY(shot.save(path));
    qInfo("放大镜预览已保存: %s", qPrintable(path));

    manager.cancel();
}

void TestSelectionController::overlayKeepsMagnifierOverHoveredWindow()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    SnapCoveCaptureFrame frame = snapCoveMakeFrame();
    frame.image.fill(QColor(24, 26, 30));
    for (int y = 60; y < 140; ++y)
    {
        for (int x = 60; x < 240; ++x)
        {
            frame.image.setPixelColor(x, y, QColor((x * 255) / 240, (y * 255) / 140, 200));
        }
    }

    platform.window.valid = true;
    platform.window.nativeHandle = 42;
    platform.window.framePhysical = QRect(60, 60, 180, 100);
    platform.window.title = QStringLiteral("Window A");

    SnapCoveOverlayOptions options;
    options.showMagnifier = true;
    options.showCrosshair = true;
    options.showSizeInfo = true;
    options.showMagnifierGrid = true;
    options.colorFormat = SnapCoveColorFormat::Rgb;
    options.magnifierZoom = 10;
    options.confirmOnSelectionRelease = false;

    platform.cursor = QPoint(200, 150);
    QString error;
    QVERIFY2(manager.begin(
                 {frame}, options, [](const SnapCoveOverlayResult&) {}, &error),
             qPrintable(error));
    manager.handleMove(0);
    QVERIFY(manager.hasHoverWindow());

    SnapCoveOverlayWindow* overlay = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveOverlayWindow*>(widget))
        {
            overlay = candidate;
            break;
        }
    }
    QVERIFY(overlay);
    QCoreApplication::processEvents();

    QCOMPARE(overlay->cursor().shape(), Qt::BlankCursor);

    const QPixmap shot = overlay->grab();
    QVERIFY(!shot.isNull());
    const QImage image = shot.toImage();
    const QPoint center = QPoint(qRound(200.0 / overlay->width() * image.width()),
                                 qRound(150.0 / overlay->height() * image.height()));
    bool foundWhite = false;
    for (int dy = -6; dy <= 6 && !foundWhite; ++dy)
    {
        for (int dx = -6; dx <= 6; ++dx)
        {
            const QPoint p = center + QPoint(dx, dy);
            if (!image.rect().contains(p))
            {
                continue;
            }
            const QColor c = image.pixelColor(p);
            if (c.red() > 240 && c.green() > 240 && c.blue() > 240)
            {
                foundWhite = true;
                break;
            }
        }
    }
    QVERIFY2(foundWhite, "悬停窗口时应在光标处绘制自绘十字");

    const QString path =
        QDir(QDir::currentPath()).filePath(QStringLiteral("snapcove_magnifier_hover_preview.png"));
    QVERIFY(shot.save(path));
    qInfo("悬停窗口取色预览已保存: %s", qPrintable(path));

    platform.cursor = QPoint(150, 100);
    manager.handlePress(0);
    manager.handleRelease(0);
    QVERIFY(manager.controller().hasSelection());
    QCoreApplication::processEvents();
    QCOMPARE(overlay->cursor().shape(), Qt::SizeAllCursor);

    const QPixmap selectedShot = overlay->grab();
    QVERIFY(!selectedShot.isNull());
    const QImage selectedImage = selectedShot.toImage();
    const QPoint selectedCenter =
        QPoint(qRound(150.0 / overlay->width() * selectedImage.width()),
               qRound(100.0 / overlay->height() * selectedImage.height()));
    const QString selectedPath =
        QDir(QDir::currentPath()).filePath(QStringLiteral("snapcove_selection_cursor_preview.png"));
    QVERIFY(selectedShot.save(selectedPath));
    qInfo("选区内光标预览已保存: %s", qPrintable(selectedPath));

    bool foundWhiteInside = false;
    for (int dy = -6; dy <= 6 && !foundWhiteInside; ++dy)
    {
        for (int dx = -6; dx <= 6; ++dx)
        {
            const QPoint p = selectedCenter + QPoint(dx, dy);
            if (!selectedImage.rect().contains(p))
            {
                continue;
            }
            const QColor c = selectedImage.pixelColor(p);
            if (c.red() > 240 && c.green() > 240 && c.blue() > 240)
            {
                foundWhiteInside = true;
                break;
            }
        }
    }
    QVERIFY2(!foundWhiteInside, "光标在选区内时不应再画自绘十字");

    platform.cursor = QPoint(300, 240);
    manager.handleMove(0);
    QCoreApplication::processEvents();
    QCOMPARE(overlay->cursor().shape(), Qt::BlankCursor);

    const QImage outsideImage = overlay->grab().toImage();
    const QPoint outsideCenter = QPoint(qRound(300.0 / overlay->width() * outsideImage.width()),
                                        qRound(240.0 / overlay->height() * outsideImage.height()));
    bool foundWhiteOutside = false;
    for (int dy = -8; dy <= 8 && !foundWhiteOutside; ++dy)
    {
        for (int dx = -8; dx <= 8; ++dx)
        {
            const QPoint p = outsideCenter + QPoint(dx, dy);
            if (!outsideImage.rect().contains(p))
            {
                continue;
            }
            const QColor c = outsideImage.pixelColor(p);
            if (c.red() > 240 && c.green() > 240 && c.blue() > 240)
            {
                foundWhiteOutside = true;
                break;
            }
        }
    }
    QVERIFY2(foundWhiteOutside, "光标移出选区后应重新绘制自绘十字");
    const QString outsidePath =
        QDir(QDir::currentPath())
            .filePath(QStringLiteral("snapcove_magnifier_outside_preview.png"));
    QVERIFY(overlay->grab().save(outsidePath));
    qInfo("选区外取色预览已保存: %s", qPrintable(outsidePath));

    manager.cancel();
}

void TestSelectionController::overlayAppliesElementDetectionPadding()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    platform.window.valid = true;
    platform.window.nativeHandle = 42;
    platform.window.framePhysical = QRect(70, 60, 80, 40);
    platform.cursor = QPoint(100, 80);

    SnapCoveOverlayOptions options;
    options.uiDetectMode = SnapCoveUiDetectMode::Element;
    options.elementDetectionPadding = 4;
    options.confirmOnSelectionRelease = true;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    QVERIFY(manager.hasHoverWindow());
    QCOMPARE(manager.hoverWindow().framePhysical, QRect(66, 56, 88, 48));

    manager.handlePress(0);
    manager.handleRelease(0);
    QVERIFY(finished);
    QCOMPARE(result.selectionPhysical, QRect(66, 56, 88, 48));
}

void TestSelectionController::overlayTabCollapsesHoverToTopLevel()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    platform.window.valid = true;
    platform.window.nativeHandle = 42;
    platform.window.topLevelHandle = 99;
    platform.window.framePhysical = QRect(70, 60, 80, 40);
    platform.window.topLevelFramePhysical = QRect(40, 30, 200, 150);
    platform.window.topLevelTitle = QStringLiteral("顶层窗口");
    platform.cursor = QPoint(100, 80);

    SnapCoveOverlayOptions options;
    options.uiDetectMode = SnapCoveUiDetectMode::Element;

    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options, [](const SnapCoveOverlayResult&) {}, &error),
             qPrintable(error));

    SnapCoveOverlayWindow* overlay = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveOverlayWindow*>(widget))
        {
            overlay = candidate;
            break;
        }
    }
    QVERIFY(overlay);
    QVERIFY(overlay->windowHandle());
    QCoreApplication::processEvents();

    QCOMPARE(manager.hoverWindow().framePhysical, QRect(70, 60, 80, 40));
    QCOMPARE(manager.hoverWindow().nativeHandle, quintptr(42));

    QTest::keyClick(overlay->windowHandle(), Qt::Key_Tab);
    QCOMPARE(manager.hoverWindow().framePhysical, QRect(40, 30, 200, 150));
    QCOMPARE(manager.hoverWindow().nativeHandle, quintptr(99));

    QTest::keyClick(overlay->windowHandle(), Qt::Key_Tab);
    QCOMPARE(manager.hoverWindow().framePhysical, QRect(70, 60, 80, 40));
    QCOMPARE(manager.hoverWindow().nativeHandle, quintptr(42));
}

void TestSelectionController::overlayTabSelectionUsesCollapsedWindow()
{
    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    platform.window.valid = true;
    platform.window.nativeHandle = 42;
    platform.window.topLevelHandle = 99;
    platform.window.framePhysical = QRect(70, 60, 80, 40);
    platform.window.topLevelFramePhysical = QRect(40, 30, 200, 150);
    platform.cursor = QPoint(100, 80);

    SnapCoveOverlayOptions options;
    options.uiDetectMode = SnapCoveUiDetectMode::Element;
    options.confirmOnSelectionRelease = true;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    SnapCoveOverlayWindow* overlay = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveOverlayWindow*>(widget))
        {
            overlay = candidate;
            break;
        }
    }
    QVERIFY(overlay);
    QVERIFY(overlay->windowHandle());
    QCoreApplication::processEvents();

    QTest::keyClick(overlay->windowHandle(), Qt::Key_Tab);
    QCOMPARE(manager.hoverWindow().framePhysical, QRect(40, 30, 200, 150));

    manager.handlePress(0);
    manager.handleRelease(0);
    QVERIFY(finished);
    QCOMPARE(result.selectionPhysical, QRect(40, 30, 200, 150));
}

void TestSelectionController::overlayShellElementUsesFrozenFrame()
{
    SnapCoveFakePlatform platform;
    SnapCoveFakeCaptureService capture;
    SnapCoveOverlayManager manager(&platform, nullptr);
    manager.setCaptureService(&capture);

    platform.window.valid = true;
    platform.window.nativeHandle = 42;
    platform.window.topLevelHandle = 99;
    platform.window.shellHost = true;
    platform.window.topLevelClassName = QStringLiteral("Shell_TrayWnd");
    platform.window.uiElementName = QStringLiteral("开始");
    platform.window.uiControlType = 50000;
    platform.window.uiAutomationHit = true;
    platform.window.framePhysical = QRect(120, 228, 68, 72);
    platform.cursor = QPoint(140, 250);

    capture.windowFrame = QRect(0, 0, 400, 300);
    capture.windowImage = QImage(400, 300, QImage::Format_RGB32);
    capture.windowImage.fill(QColor(0, 0, 0));

    SnapCoveOverlayOptions options;
    options.uiDetectMode = SnapCoveUiDetectMode::Element;
    options.confirmOnSelectionRelease = true;

    SnapCoveOverlayResult result;
    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveMakeFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    manager.handlePress(0);
    manager.handleRelease(0);

    QVERIFY(finished);
    QCOMPARE(capture.requestedHandle, quintptr(0));
    QCOMPARE(result.selectionPhysical, QRect(120, 228, 68, 72));
    QCOMPARE(result.image.size(), QSize(68, 72));
    QCOMPARE(result.image.pixelColor(5, 5), QColor(30, 60, 90));
}

void TestSelectionController::overlayPaintPerformanceOnHiDpi()
{
    SnapCoveFakePlatform platform;
    SnapCoveFakeCaptureService capture;
    SnapCoveOverlayManager manager(&platform, nullptr);
    manager.setCaptureService(&capture);

    SnapCoveCaptureFrame frame =
        snapCoveMakeScaledFrame(QStringLiteral("perf"), QRect(0, 0, 2560, 1440),
                                QRect(0, 0, 1707, 960), 1.5, QColor(30, 60, 90));
    {
        QPainter painter(&frame.image);
        QLinearGradient gradient(0, 0, frame.image.width(), frame.image.height());
        gradient.setColorAt(0.0, QColor(20, 40, 80));
        gradient.setColorAt(1.0, QColor(220, 160, 60));
        painter.fillRect(frame.image.rect(), gradient);
        painter.setPen(QColor(245, 245, 245));
        for (int y = 20; y < frame.image.height(); y += 48)
        {
            painter.drawText(24, y,
                             QStringLiteral("SnapCove overlay paint benchmark row %1").arg(y));
        }
    }

    platform.cursor = QPoint(760, 420);
    SnapCoveOverlayOptions options;
    options.showMagnifier = true;
    options.showCrosshair = true;
    options.showSizeInfo = true;
    options.magnifierZoom = 10;
    options.uiDetectMode = SnapCoveUiDetectMode::None;

    QString error;
    QVERIFY2(manager.begin(
                 {frame}, options, [](const SnapCoveOverlayResult&) {}, &error),
             qPrintable(error));

    SnapCoveOverlayWindow* window = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveOverlayWindow*>(widget))
        {
            window = candidate;
            break;
        }
    }
    QVERIFY(window);

    manager.handleMove(0);
    QImage paintTarget(2560, 1440, QImage::Format_ARGB32_Premultiplied);
    paintTarget.setDevicePixelRatio(1.5);
    window->render(&paintTarget);
    constexpr int iterations = 24;
    QElapsedTimer clock;
    clock.start();
    for (int index = 0; index < iterations; ++index)
    {
        platform.cursor = QPoint(400 + index * 24, 260 + (index % 7) * 18);
        manager.handleMove(0);
        window->render(&paintTarget);
    }
    const double averageMs = double(clock.elapsed()) / double(iterations);
    qInfo("overlay paint average %.2f ms on 2560x1440 @1.5x", averageMs);
    QVERIFY2(averageMs < 40.0,
             qPrintable(QStringLiteral("overlay paint too slow: %1 ms").arg(averageMs, 0, 'f', 2)));

    clock.restart();
    qint64 chromeArea = 0;
    for (int index = 0; index < iterations; ++index)
    {
        platform.cursor = QPoint(400 + index * 24, 260 + (index % 7) * 18);
        manager.handleMove(0);
        const QRect chrome = window->snapCovePredictChrome(platform.cursor, QRect());
        chromeArea += qint64(chrome.width()) * qint64(chrome.height());
        window->render(&paintTarget, QPoint(), QRegion(chrome));
    }
    const double moveMs = double(clock.elapsed()) / double(iterations);
    qInfo("overlay move repaint average %.2f ms (chrome %lld px avg)", moveMs,
          chromeArea / iterations);
    QVERIFY2(moveMs < 40.0,
             qPrintable(
                 QStringLiteral("overlay chrome repaint too slow: %1 ms").arg(moveMs, 0, 'f', 2)));
    manager.cancel();
}

void TestSelectionController::overlayMoveInvalidatesOnlyChrome()
{

    SnapCoveFakePlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);

    SnapCoveCaptureFrame frame =
        snapCoveMakeScaledFrame(QStringLiteral("chrome"), QRect(0, 0, 2560, 1440),
                                QRect(0, 0, 1707, 960), 1.5, QColor(30, 60, 90));

    platform.cursor = QPoint(760, 420);
    SnapCoveOverlayOptions options;
    options.showMagnifier = true;
    options.showCrosshair = true;
    options.showSizeInfo = true;
    options.uiDetectMode = SnapCoveUiDetectMode::None;

    QString error;
    QVERIFY2(manager.begin(
                 {frame}, options, [](const SnapCoveOverlayResult&) {}, &error),
             qPrintable(error));

    SnapCoveOverlayWindow* window = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveOverlayWindow*>(widget))
        {
            window = candidate;
            break;
        }
    }
    QVERIFY(window);

    QImage target(window->size(), QImage::Format_ARGB32_Premultiplied);
    window->render(&target);

    const qint64 windowArea = qint64(window->width()) * window->height();
    QVERIFY(windowArea > 0);
    const QRect paintedChrome = window->snapCoveChromeBounds();
    QVERIFY(!paintedChrome.isEmpty());
    QVERIFY2(qint64(paintedChrome.width()) * paintedChrome.height() * 10 < windowArea * 3,
             "上次绘制记录的装饰区过大");

    platform.cursor = QPoint(780, 430);
    manager.handleMove(0);
    const QRect predicted = window->snapCovePredictChrome(platform.cursor, QRect());
    QVERIFY(!predicted.isEmpty());
    QVERIFY2(qint64(predicted.width()) * predicted.height() * 10 < windowArea * 3,
             "移动时的预测脏区过大");

    manager.cancel();
}

void TestSelectionController::translateOverlayConfirmsImmediatelyWithoutRetainingSelection()
{
    SnapCoveOverlayOptions options;
    options.includeCursor = true;
    options.saveOnConfirm = true;
    options.editOnConfirm = true;
    options.confirmOnSelectionRelease = false;
    options.keepSelectionVisible = true;
    options.hasInitialSelection = true;
    options.initialSelectionPhysical = QRect(10, 20, 300, 200);
    options.initialShotHistoryRecordId = 42;
    options.captureHistorySnapshot = true;
    options.autoConfirmCopyAfterMs = 500;

    const SnapCoveOverlayOptions translated = snapCoveScreenshotTranslateOverlayOptions(options);
    QVERIFY(translated.confirmOnSelectionRelease);
    QVERIFY(!translated.includeCursor);
    QVERIFY(!translated.saveOnConfirm);
    QVERIFY(!translated.editOnConfirm);
    QVERIFY(!translated.keepSelectionVisible);
    QVERIFY(!translated.hasInitialSelection);
    QVERIFY(translated.initialSelectionPhysical.isEmpty());
    QCOMPARE(translated.initialShotHistoryRecordId, 0);
    QVERIFY(!translated.captureHistorySnapshot);
    QCOMPARE(translated.autoConfirmCopyAfterMs, 0);
}

void TestSelectionController::translateOverlayPreservesSelectionHistory()
{
    SnapCoveOverlayOptions options;
    options.showMagnifier = false;
    options.showCrosshair = false;
    options.showSizeInfo = false;
    options.magnifierZoom = 18;
    options.uiDetectMode = SnapCoveUiDetectMode::Window;
    options.allowSelectionHistoryBrowse = true;
    options.historyAreasCount = 77;
    options.historyStorePath = QStringLiteral("selection-history.json");
    options.historyPrevKey = QKeySequence(QStringLiteral("Left"));
    options.historyNextKey = QKeySequence(QStringLiteral("Right"));
    options.allowShotHistoryBrowse = true;
    options.shotHistoryCount = 55;
    options.shotHistoryPrevKey = QKeySequence(QStringLiteral("Up"));
    options.shotHistoryNextKey = QKeySequence(QStringLiteral("Down"));

    const SnapCoveOverlayOptions translated = snapCoveScreenshotTranslateOverlayOptions(options);
    QCOMPARE(translated.showMagnifier, options.showMagnifier);
    QCOMPARE(translated.showCrosshair, options.showCrosshair);
    QCOMPARE(translated.showSizeInfo, options.showSizeInfo);
    QCOMPARE(translated.magnifierZoom, options.magnifierZoom);
    QCOMPARE(translated.uiDetectMode, options.uiDetectMode);
    QCOMPARE(translated.allowSelectionHistoryBrowse, options.allowSelectionHistoryBrowse);
    QCOMPARE(translated.historyAreasCount, options.historyAreasCount);
    QCOMPARE(translated.historyStorePath, options.historyStorePath);
    QCOMPARE(translated.historyPrevKey, options.historyPrevKey);
    QCOMPARE(translated.historyNextKey, options.historyNextKey);
    QCOMPARE(translated.allowShotHistoryBrowse, options.allowShotHistoryBrowse);
    QCOMPARE(translated.shotHistoryCount, options.shotHistoryCount);
    QCOMPARE(translated.shotHistoryPrevKey, options.shotHistoryPrevKey);
    QCOMPARE(translated.shotHistoryNextKey, options.shotHistoryNextKey);
}

void TestSelectionController::translateSelectionStateRejectsReentryAndStaleCallbacks()
{
    SnapCoveTranslateSelectionState state;
    QVERIFY(!state.active());
    const quint64 first = state.begin();
    QVERIFY(first != 0);
    QVERIFY(state.active());
    QVERIFY(state.matches(first));
    QCOMPARE(state.begin(), quint64(0));
    QVERIFY(state.active());

    state.cancel();
    QVERIFY(!state.active());
    QVERIFY(!state.matches(first));
    QVERIFY(!state.finish(first));

    const quint64 second = state.begin();
    QVERIFY(second > first);
    QVERIFY(state.finish(second));
    QVERIFY(!state.active());
    QVERIFY(!state.finish(second));
    QVERIFY(!state.matches(second));
}

void TestSelectionController::translateImagePayloadCarriesCaptureImageAndSource()
{
    QImage image(12, 8, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(12, 34, 56, 255));

    const QVariantMap payload = snapCoveScreenshotTranslateImagePayload(image);
    QCOMPARE(payload.value(QStringLiteral("source")).toString(), QStringLiteral("capture"));
    QCOMPARE(payload.value(QStringLiteral("image")).value<QImage>(), image);
    QCOMPARE(snapCoveTranslateImageRequestTopic(),
             QStringLiteral("snapcove.translate.image.requested"));
    QVERIFY(snapCoveScreenshotTranslateImagePayload(QImage()).isEmpty());
}

QTEST_MAIN(TestSelectionController)

#include "test_selection_controller.moc"
