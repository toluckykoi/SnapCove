// @Author      ：幸运锦鲤
// @Time        : 2026-11-22
// @version     : C++
// @Update time : 2026-12-23
// @Description : 选区历史测试

#include <snapcove/SnapCoveSelectionHistory.h>

#include <snapcove/SnapCoveHistoryDialog.h>
#include <snapcove/SnapCoveHistoryService.h>
#include <snapcove/SnapCoveOverlayManager.h>
#include <snapcove/SnapCoveOverlayWindow.h>
#include <snapcove/SnapCovePlatformServiceInterface.h>

#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QKeyEvent>
#include <QListWidget>
#include <QPixmapCache>
#include <QTemporaryDir>
#include <QtTest>

using namespace snapcove;

namespace
{

class SnapCoveHistoryTestPlatform final : public SnapCovePlatformServiceInterface
{
  public:
    QPoint cursor;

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
    bool registerGlobalShortcut(const QString&, const QKeySequence&, QString*) override
    {
        return true;
    }
    void unregisterGlobalShortcut(const QString&) override {}
    void setGlobalShortcutHandler(std::function<void(const QString&)>) override {}
};

SnapCoveCaptureFrame snapCoveHistoryTestFrame()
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

void snapCovePressOverlayKey(SnapCoveOverlayManager& manager, int key, const QString& text)
{
    QKeyEvent event(QEvent::KeyPress, key, Qt::NoModifier, text);
    manager.handleKeyPress(0, &event);
}

}

class TestSelectionHistory : public QObject
{
    Q_OBJECT

  private slots:
    void emptyHistoryCannotStep();
    void pushDedupesAdjacentDuplicates();
    void capacityTrimsOldestEntries();
    void zeroCapacityDisablesHistory();
    void stepUsesNegativeIndexWithoutWrap();
    void pushResetsToCurrent();
    void setIndexClampsToHistoryBounds();
    void capacityShrinkKeepsIndexedElement();
    void persistsAcrossInstances();
    void zeroCapacityClearsPersistedHistory();
    void clearRemovesPersistedAreas();
    void existingThumbnailIsReadBackAfterCacheEviction();
    void multipleThumbnailsLoadSeriallyAfterCacheEviction();
    void overlayShotHistoryHonorsConfiguredCount();
    void overlayShotHistoryInlineKeepsHistoricalDesktop();
    void overlayShotHistoryRendersFullChrome();
    void overlayShotHistoryStartsAtRequestedRecord();
    void overlayShotHistoryInitialEditFinishesAutomatically();
    void overlayKeptShotHistorySwitchesWithoutRebegin();
    void overlayReleaseWithoutPressIsIgnored();
    void overlaySelectionHistoryRestoresDesktopRecord();
    void overlayRegionHistoryDragAdjustsSelectionWithoutConfirming();
    void selectionHistoryNavigationSkipsInvalidRects();
};

void TestSelectionHistory::emptyHistoryCannotStep()
{
    SnapCoveSelectionHistory history;
    QVERIFY(history.isEmpty());
    QCOMPARE(history.size(), 0);
    QCOMPARE(history.index(), 0);

    int index = 7;
    QVERIFY(!history.step(1, &index));
    QCOMPARE(index, 0);
    QVERIFY(!history.step(-1, nullptr));
    QVERIFY(history.at(0).isNull());
    QVERIFY(history.at(-1).isNull());
}

void TestSelectionHistory::pushDedupesAdjacentDuplicates()
{
    SnapCoveSelectionHistory history;
    const QRect area(10, 20, 100, 80);
    history.push(area);
    history.push(area);
    QCOMPARE(history.size(), 1);

    history.push(QRect(30, 40, 50, 60));
    QCOMPARE(history.size(), 2);

    history.push(QRect());
    QCOMPARE(history.size(), 2);
}

void TestSelectionHistory::capacityTrimsOldestEntries()
{
    SnapCoveSelectionHistory history;
    history.setCapacity(3);
    QCOMPARE(history.capacity(), 3);

    history.push(QRect(0, 0, 10, 10));
    history.push(QRect(1, 1, 10, 10));
    history.push(QRect(2, 2, 10, 10));
    history.push(QRect(3, 3, 10, 10));
    QCOMPARE(history.size(), 3);
    QCOMPARE(history.at(-1), QRect(3, 3, 10, 10));
    QCOMPARE(history.at(-3), QRect(1, 1, 10, 10));

    history.setCapacity(1);
    QCOMPARE(history.size(), 1);
    QCOMPARE(history.at(-1), QRect(3, 3, 10, 10));
}

void TestSelectionHistory::zeroCapacityDisablesHistory()
{
    SnapCoveSelectionHistory history;
    history.setCapacity(0);
    history.push(QRect(0, 0, 10, 10));
    QVERIFY(history.isEmpty());

    history.setCapacity(-5);
    QCOMPARE(history.capacity(), 0);
    QVERIFY(history.isEmpty());
}

void TestSelectionHistory::stepUsesNegativeIndexWithoutWrap()
{
    SnapCoveSelectionHistory history;
    const QRect oldest(0, 0, 10, 10);
    const QRect middle(1, 1, 10, 10);
    const QRect newest(2, 2, 10, 10);
    history.push(oldest);
    history.push(middle);
    history.push(newest);
    QCOMPARE(history.index(), 0);

    int index = 0;
    QVERIFY(history.step(-1, &index));
    QCOMPARE(index, -1);
    QCOMPARE(history.at(-1), newest);
    QVERIFY(history.step(-1, &index));
    QCOMPARE(index, -2);
    QCOMPARE(history.at(-2), middle);
    QVERIFY(history.step(-1, &index));
    QCOMPARE(index, -3);
    QCOMPARE(history.at(-3), oldest);

    QVERIFY(!history.step(-1, &index));
    QCOMPARE(index, -3);
    QCOMPARE(history.at(-1), newest);

    QVERIFY(history.step(1, &index));
    QCOMPARE(index, -2);
    QVERIFY(history.step(1, &index));
    QCOMPARE(index, -1);
    QVERIFY(history.step(1, &index));
    QCOMPARE(index, 0);

    QVERIFY(!history.step(1, &index));
    QCOMPARE(index, 0);
    QVERIFY(!history.step(0, &index));
    QCOMPARE(index, 0);
}

void TestSelectionHistory::pushResetsToCurrent()
{
    SnapCoveSelectionHistory history;
    history.push(QRect(0, 0, 10, 10));
    history.push(QRect(1, 1, 10, 10));

    int index = 0;
    QVERIFY(history.step(-1, &index));
    QCOMPARE(index, -1);

    history.push(QRect(2, 2, 10, 10));
    QCOMPARE(history.index(), 0);
    QCOMPARE(history.at(-1), QRect(2, 2, 10, 10));
}

void TestSelectionHistory::setIndexClampsToHistoryBounds()
{
    SnapCoveSelectionHistory history;
    history.push(QRect(0, 0, 10, 10));
    history.push(QRect(1, 1, 10, 10));

    history.setIndex(-1);
    QCOMPARE(history.index(), -1);
    history.setIndex(-99);
    QCOMPARE(history.index(), -2);
    history.setIndex(99);
    QCOMPARE(history.index(), 0);
}

void TestSelectionHistory::capacityShrinkKeepsIndexedElement()
{
    SnapCoveSelectionHistory history;
    history.push(QRect(0, 0, 10, 10));
    history.push(QRect(1, 1, 10, 10));
    history.push(QRect(2, 2, 10, 10));

    history.setIndex(-2);
    QCOMPARE(history.at(history.index()), QRect(1, 1, 10, 10));

    history.setCapacity(2);
    QCOMPARE(history.size(), 2);
    QCOMPARE(history.index(), -2);
    QCOMPARE(history.at(history.index()), QRect(1, 1, 10, 10));
}

void TestSelectionHistory::persistsAcrossInstances()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = QDir(directory.path()).filePath(QStringLiteral("selection-history.json"));

    SnapCoveSelectionHistory history;
    history.setStorePath(path);
    history.setCapacity(4);
    history.push(QRect(10, 20, 30, 40));
    history.push(QRect(50, 60, 70, 80));
    QVERIFY(QFileInfo::exists(path));

    SnapCoveSelectionHistory reopened;
    reopened.setCapacity(4);
    reopened.setStorePath(path);
    QCOMPARE(reopened.size(), 2);
    QCOMPARE(reopened.at(-1), QRect(50, 60, 70, 80));
    QCOMPARE(reopened.at(-2), QRect(10, 20, 30, 40));
}

void TestSelectionHistory::zeroCapacityClearsPersistedHistory()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = QDir(directory.path()).filePath(QStringLiteral("selection-history.json"));

    SnapCoveSelectionHistory history;
    history.setStorePath(path);
    history.setCapacity(4);
    history.push(QRect(10, 20, 30, 40));
    history.push(QRect(50, 60, 70, 80));
    QVERIFY(QFileInfo::exists(path));

    history.setCapacity(0);
    QVERIFY(history.isEmpty());
    QVERIFY(QFileInfo::exists(path));

    SnapCoveSelectionHistory reopened;
    reopened.setCapacity(4);
    reopened.setStorePath(path);
    QVERIFY(reopened.isEmpty());
}

void TestSelectionHistory::clearRemovesPersistedAreas()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = QDir(directory.path()).filePath(QStringLiteral("selection-history.json"));

    SnapCoveSelectionHistory history;
    history.setStorePath(path);
    history.setCapacity(4);
    history.push(QRect(10, 20, 30, 40));
    QVERIFY(!history.isEmpty());

    QString error;
    history.clear(&error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(history.isEmpty());
    QVERIFY(QFileInfo::exists(path));

    SnapCoveSelectionHistory reopened;
    reopened.setCapacity(4);
    reopened.setStorePath(path);
    QVERIFY(reopened.isEmpty());
}

void TestSelectionHistory::existingThumbnailIsReadBackAfterCacheEviction()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));

    QImage image(64, 48, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(200, 80, 40));
    const qint64 id = history.addRecord(image, QStringLiteral("region"), QString(), &error);
    QVERIFY2(id > 0, qPrintable(error));
    const QVector<SnapCoveHistoryRecord> records = history.records(QString(), 1, 0, &error);
    QCOMPARE(records.size(), 1);
    QVERIFY(QFileInfo::exists(records.first().thumbnailPath));

    QPixmapCache::clear();
    SnapCoveHistoryDialog dialog(&history, nullptr, nullptr, nullptr);
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("historyList"));
    QVERIFY(list);
    QCOMPARE(list->count(), 1);
    QTRY_VERIFY_WITH_TIMEOUT(!list->item(0)->icon().isNull(), 3000);
}

void TestSelectionHistory::multipleThumbnailsLoadSeriallyAfterCacheEviction()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));

    for (int index = 0; index < 3; ++index)
    {
        QImage image(64 + index, 48 + index, QImage::Format_ARGB32_Premultiplied);
        image.fill(QColor(60 + index * 40, 80, 120));
        QVERIFY2(history.addRecord(image, QStringLiteral("region"), QString(), &error) > 0,
                 qPrintable(error));
    }
    const QVector<SnapCoveHistoryRecord> records = history.records(QString(), 10, 0, &error);
    QCOMPARE(records.size(), 3);
    for (const SnapCoveHistoryRecord& record : records)
    {
        QVERIFY(QFileInfo::exists(record.thumbnailPath));
    }

    QPixmapCache::clear();
    SnapCoveHistoryDialog dialog(&history, nullptr, nullptr, nullptr);
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("historyList"));
    QVERIFY(list);
    QCOMPARE(list->count(), 3);
    QTRY_VERIFY_WITH_TIMEOUT(!list->item(0)->icon().isNull() && !list->item(1)->icon().isNull() &&
                                 !list->item(2)->icon().isNull(),
                             5000);
}

void TestSelectionHistory::overlayShotHistoryHonorsConfiguredCount()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));

    const QRect newestSelection(40, 20, 80, 60);
    const QRect middleSelection(120, 60, 80, 60);
    const QRect oldestSelection(200, 100, 80, 60);
    const auto addDesktopRecord = [&](const QRect& selection)
    {
        QImage desktop(400, 300, QImage::Format_ARGB32_Premultiplied);
        desktop.fill(QColor(20, 40, 60));
        SnapCoveHistorySnapshot snapshot;
        snapshot.desktopImage = desktop;
        snapshot.selectionRect = selection;
        return history.addRecord(desktop.copy(selection), QStringLiteral("region"), QString(),
                                 snapshot, &error);
    };
    QVERIFY2(addDesktopRecord(oldestSelection) > 0, qPrintable(error));
    QVERIFY2(addDesktopRecord(middleSelection) > 0, qPrintable(error));
    QVERIFY2(addDesktopRecord(newestSelection) > 0, qPrintable(error));

    SnapCoveHistoryTestPlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);
    SnapCoveOverlayOptions options;
    options.allowSelectionHistoryBrowse = false;
    options.allowShotHistoryBrowse = true;
    options.historyService = &history;
    options.shotHistoryCount = 1;

    QVERIFY2(
        manager.begin(
            {snapCoveHistoryTestFrame()}, options, [](const SnapCoveOverlayResult&) {}, &error),
        qPrintable(error));

    snapCovePressOverlayKey(manager, Qt::Key_BracketLeft, QStringLiteral("["));
    QTRY_COMPARE_WITH_TIMEOUT(manager.controller().selection(), newestSelection, 5000);

    snapCovePressOverlayKey(manager, Qt::Key_BracketLeft, QStringLiteral("["));
    QCOMPARE(manager.controller().selection(), newestSelection);
}

void TestSelectionHistory::overlayShotHistoryInlineKeepsHistoricalDesktop()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));

    QImage desktop(400, 300, QImage::Format_ARGB32_Premultiplied);
    desktop.fill(QColor(20, 40, 60));
    const QRect selection(20, 20, 100, 80);
    SnapCoveHistorySnapshot snapshot;
    snapshot.desktopImage = desktop;
    snapshot.selectionRect = selection;
    const qint64 recordId = history.addRecord(desktop.copy(selection), QStringLiteral("region"),
                                              QString(), snapshot, &error);
    QVERIFY2(recordId > 0, qPrintable(error));

    SnapCoveHistoryTestPlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);
    SnapCoveOverlayOptions options;
    options.allowSelectionHistoryBrowse = false;
    options.allowShotHistoryBrowse = true;
    options.historyService = &history;
    options.shotHistoryCount = 10;
    options.keepSelectionVisible = true;
    options.confirmOnSelectionRelease = false;

    SnapCoveOverlayResult result;
    bool finished = false;
    QVERIFY2(manager.begin(
                 {snapCoveHistoryTestFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    snapCovePressOverlayKey(manager, Qt::Key_BracketLeft, QStringLiteral("["));
    QTRY_VERIFY_WITH_TIMEOUT(manager.isShowingShotHistory(), 5000);
    QCOMPARE(manager.controller().selection(), selection);
    snapCovePressOverlayKey(manager, Qt::Key_Return, QString());
    QVERIFY(finished);
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::CopyRequested);
    QVERIFY(manager.isKeptVisible());
    QVERIFY(result.liveSelectionSupported);
    QCOMPARE(result.desktopImage.pixelColor(0, 0), QColor(20, 40, 60));
    QCOMPARE(result.desktopGeometryPhysical, QRect(QPoint(0, 0), desktop.size()));
    QCOMPARE(result.historyRecordId, recordId);
    QVERIFY(!result.screens.isEmpty());
    QVERIFY(!result.selectionBoundsDip.isEmpty());
    QVERIFY(!result.selectionBoundsPhysical.isEmpty());
    QCOMPARE(result.image.size(), selection.size());
    QCOMPARE(result.image.pixelColor(10, 10), QColor(20, 40, 60));

    SnapCoveOverlayWindow* overlayWindow = nullptr;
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
                overlayWindow = overlay;
                break;
            }
        }
    }
    QVERIFY(overlayWindow);

    QCoreApplication::processEvents();
    const auto grabPixel = [overlayWindow](const QPoint& physical)
    {
        const QImage image = overlayWindow->grab().toImage();
        const qreal sx = qreal(image.width()) / qreal(overlayWindow->width());
        const qreal sy = qreal(image.height()) / qreal(overlayWindow->height());
        return image.pixelColor(qRound(physical.x() * sx), qRound(physical.y() * sy));
    };
    const auto isDimmed = [](const QColor& color)
    {
        return color.red() > 0 && color.red() < 20 && color.green() < 40 &&
               color.blue() < 60;
    };
    QCOMPARE(grabPixel(QPoint(80, 80)), QColor(20, 40, 60));
    QVERIFY2(isDimmed(grabPixel(QPoint(350, 280))), "历史底图选区外应被暗化覆盖");
    QCOMPARE(grabPixel(QPoint(17, 20)), QColor(59, 130, 246));
    QVERIFY2(grabPixel(QPoint(30, 30)) != QColor(30, 60, 90), "保留遮罩不应显示实时帧");

    const QRect movedSelection(60, 50, 100, 80);
    QRect appliedPhysical;
    QRect appliedDip;
    QString moveError;
    QVERIFY2(manager.updateKeptSelectionPhysical(movedSelection, &appliedPhysical, &appliedDip,
                                                 &moveError),
             qPrintable(moveError));
    QCOMPARE(appliedPhysical, movedSelection);
    QCoreApplication::processEvents();
    QCOMPARE(grabPixel(QPoint(110, 90)), QColor(20, 40, 60));
    QVERIFY2(isDimmed(grabPixel(QPoint(30, 30))), "选区移动后原位置应恢复暗化");

    manager.beginReselection(overlayWindow->screenIndex());
    QVERIFY(!manager.isShowingShotHistory());
    QVERIFY(!manager.controller().hasSelection());
    QVERIFY(!overlayWindow->snapCoveHasHistoryFrame());
}

void TestSelectionHistory::overlayShotHistoryRendersFullChrome()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));

    QImage desktop(400, 300, QImage::Format_ARGB32_Premultiplied);
    desktop.fill(QColor(20, 40, 60));
    const QRect selection(20, 20, 100, 80);
    SnapCoveHistorySnapshot snapshot;
    snapshot.desktopImage = desktop;
    snapshot.selectionRect = selection;
    QVERIFY2(history.addRecord(desktop.copy(selection), QStringLiteral("region"), QString(),
                               snapshot, &error) > 0,
             qPrintable(error));

    SnapCoveHistoryTestPlatform platform;
    platform.cursor = QPoint(200, 150);
    SnapCoveOverlayManager manager(&platform, nullptr);
    SnapCoveOverlayOptions options;
    options.allowSelectionHistoryBrowse = false;
    options.allowShotHistoryBrowse = true;
    options.historyService = &history;
    options.shotHistoryCount = 10;
    options.keepSelectionVisible = false;
    options.confirmOnSelectionRelease = false;
    options.showMagnifier = true;
    options.showCrosshair = true;
    options.showSizeInfo = true;

    QVERIFY2(
        manager.begin(
            {snapCoveHistoryTestFrame()}, options, [](const SnapCoveOverlayResult&) {}, &error),
        qPrintable(error));

    snapCovePressOverlayKey(manager, Qt::Key_BracketLeft, QStringLiteral("["));
    QTRY_VERIFY_WITH_TIMEOUT(manager.isShowingShotHistory(), 5000);

    SnapCoveOverlayWindow* overlayWindow = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* overlay = qobject_cast<SnapCoveOverlayWindow*>(widget))
        {
            if (overlay->snapCoveHasHistoryFrame())
            {
                overlayWindow = overlay;
                break;
            }
        }
    }
    QVERIFY(overlayWindow);
    QCoreApplication::processEvents();

    const QPixmap shot = overlayWindow->grab();
    QVERIFY(!shot.isNull());
    const QImage image = shot.toImage();
    const auto pixelAt = [&image, overlayWindow](const QPoint& physical)
    {
        const qreal sx = qreal(image.width()) / qreal(overlayWindow->width());
        const qreal sy = qreal(image.height()) / qreal(overlayWindow->height());
        return image.pixelColor(qRound(physical.x() * sx), qRound(physical.y() * sy));
    };

    QCOMPARE(pixelAt(QPoint(80, 80)), QColor(20, 40, 60));

    const QColor dimmed = pixelAt(QPoint(30, 280));
    QVERIFY2(dimmed.red() > 0 && dimmed.red() < 20 && dimmed.green() < 40 && dimmed.blue() < 60,
             qPrintable(QStringLiteral("选区外应叠暗化遮罩，实际 %1,%2,%3")
                            .arg(dimmed.red())
                            .arg(dimmed.green())
                            .arg(dimmed.blue())));

    bool liveFrameDrawn = false;
    bool magnifierShowsHistory = false;
    const QColor liveFrameColor(30, 60, 90);
    for (int y = 0; y < image.height(); ++y)
    {
        for (int x = 0; x < image.width(); ++x)
        {
            const QColor color = image.pixelColor(x, y);
            if (color == liveFrameColor)
            {
                liveFrameDrawn = true;
            }
            else if (color == QColor(20, 40, 60) && !selection.contains(QPoint(x, y)))
            {
                magnifierShowsHistory = true;
            }
        }
    }
    QVERIFY2(!liveFrameDrawn, "历史视图不应再绘制实时截图帧");
    QVERIFY2(magnifierShowsHistory, "放大镜应采样历史底图");

    const QRect chrome = overlayWindow->snapCoveChromeBounds();
    QVERIFY2(!chrome.isEmpty(), "历史视图必须绘制提示与快捷键面板等 chrome");
    const auto anyNonBlack = [&image](const QRect& region)
    {
        for (int y = region.top(); y <= region.bottom(); y += 2)
        {
            for (int x = region.left(); x <= region.right(); x += 2)
            {
                if (image.pixelColor(x, y) != QColor(0, 0, 0))
                {
                    return true;
                }
            }
        }
        return false;
    };
    const int w = image.width();
    const int h = image.height();
    QVERIFY2(anyNonBlack(QRect(w / 2 - 260, h - 90, 520, 80)), "历史视图应显示底部操作提示条");
    QVERIFY2(anyNonBlack(QRect(0, h - 200, 320, 190)), "历史视图应显示左下角快捷键面板");
    QVERIFY2(!overlayWindow->snapCovePredictChrome(platform.cursor, QRect()).isEmpty(),
             "历史视图必须参与脏区预测，否则放大镜与提示会留残影");

    platform.cursor = QPoint(70, 60);
    manager.handlePress(0);
    QVERIFY(!manager.isShowingShotHistory());
    QVERIFY(!overlayWindow->snapCoveHasHistoryFrame());
    manager.handleRelease(0);
}

void TestSelectionHistory::overlayShotHistoryStartsAtRequestedRecord()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));

    QImage desktop(400, 300, QImage::Format_ARGB32_Premultiplied);
    desktop.fill(QColor(20, 40, 60));
    const QRect olderSelection(20, 20, 100, 80);
    const QRect newerSelection(120, 60, 90, 70);

    SnapCoveHistorySnapshot snapshot;
    snapshot.desktopImage = desktop;
    snapshot.selectionRect = olderSelection;
    const qint64 olderId = history.addRecord(desktop.copy(olderSelection),
                                            QStringLiteral("region"), QString(), snapshot, &error);
    QVERIFY2(olderId > 0, qPrintable(error));

    snapshot.selectionRect = newerSelection;
    const qint64 newerId = history.addRecord(desktop.copy(newerSelection),
                                            QStringLiteral("region"), QString(), snapshot, &error);
    QVERIFY2(newerId > 0, qPrintable(error));

    SnapCoveHistoryTestPlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);
    SnapCoveOverlayOptions options;
    options.allowSelectionHistoryBrowse = false;
    options.allowShotHistoryBrowse = true;
    options.historyService = &history;
    options.shotHistoryCount = 10;
    options.confirmOnSelectionRelease = false;
    options.initialShotHistoryRecordId = olderId;

    QVERIFY2(
        manager.begin(
            {snapCoveHistoryTestFrame()}, options, [](const SnapCoveOverlayResult&) {}, &error),
        qPrintable(error));

    QTRY_VERIFY_WITH_TIMEOUT(manager.isShowingShotHistory(), 5000);
    QCOMPARE(manager.controller().selection(), olderSelection);
}

void TestSelectionHistory::overlayShotHistoryInitialEditFinishesAutomatically()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));

    QImage desktop(400, 300, QImage::Format_ARGB32_Premultiplied);
    desktop.fill(QColor(20, 40, 60));
    const QRect selection(40, 50, 120, 90);
    SnapCoveHistorySnapshot snapshot;
    snapshot.desktopImage = desktop;
    snapshot.selectionRect = selection;
    const qint64 recordId = history.addRecord(desktop.copy(selection), QStringLiteral("region"),
                                              QString::fromLatin1("{\"version\":1,\"items\":[]}"),
                                              snapshot, &error);
    QVERIFY2(recordId > 0, qPrintable(error));

    SnapCoveHistoryTestPlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);
    SnapCoveOverlayOptions options;
    options.allowSelectionHistoryBrowse = false;
    options.allowShotHistoryBrowse = true;
    options.historyService = &history;
    options.shotHistoryCount = 10;
    options.confirmOnSelectionRelease = true;
    options.initialShotHistoryRecordId = recordId;
    options.editOnInitialShotHistory = true;

    SnapCoveOverlayResult result;
    bool finished = false;
    QVERIFY2(manager.begin(
                 {snapCoveHistoryTestFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    QTRY_VERIFY_WITH_TIMEOUT(finished, 5000);
    QCOMPARE(result.selectionPhysical, selection);
    QCOMPARE(result.historyRecordId, recordId);
    QVERIFY(!result.image.isNull());
    QCOMPARE(result.image.size(), selection.size());
}

void TestSelectionHistory::overlayKeptShotHistorySwitchesWithoutRebegin()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));

    QImage desktop(400, 300, QImage::Format_ARGB32_Premultiplied);
    desktop.fill(QColor(20, 40, 60));
    const QRect olderSelection(20, 20, 100, 80);
    const QRect targetSelection(120, 60, 90, 70);
    SnapCoveHistorySnapshot snapshot;
    snapshot.desktopImage = desktop;
    snapshot.selectionRect = olderSelection;
    QVERIFY2(history.addRecord(desktop.copy(olderSelection), QStringLiteral("region"), QString(),
                               snapshot, &error) > 0,
             qPrintable(error));
    snapshot.selectionRect = targetSelection;
    const qint64 targetId = history.addRecord(desktop.copy(targetSelection),
                                              QStringLiteral("region"), QString(), snapshot,
                                              &error);
    QVERIFY2(targetId > 0, qPrintable(error));

    SnapCoveHistoryTestPlatform platform;
    platform.cursor = QPoint(30, 30);
    SnapCoveOverlayManager manager(&platform, nullptr);
    SnapCoveOverlayOptions options;
    options.allowSelectionHistoryBrowse = false;
    options.allowShotHistoryBrowse = true;
    options.historyService = &history;
    options.shotHistoryCount = 10;
    options.keepSelectionVisible = true;
    options.confirmOnSelectionRelease = true;
    options.editOnConfirm = true;

    QVector<SnapCoveOverlayResult> results;
    QVERIFY2(manager.begin(
                 {snapCoveHistoryTestFrame()}, options,
                 [&results](const SnapCoveOverlayResult& value) { results.append(value); },
                 &error),
             qPrintable(error));

    manager.handlePress(0);
    platform.cursor = QPoint(90, 70);
    manager.handleMove(0);
    manager.handleRelease(0);
    QCOMPARE(results.size(), 1);
    QVERIFY(manager.isKeptVisible());
    QVERIFY(!results.at(0).selectionPhysical.isEmpty());

    QString switchError;
    QVERIFY2(manager.showShotHistoryFromKept(targetId, &switchError), qPrintable(switchError));
    QTRY_COMPARE_WITH_TIMEOUT(results.size(), 2, 5000);
    const SnapCoveOverlayResult& shot = results.at(1);
    QCOMPARE(shot.outcome, SnapCoveOverlayOutcome::CopyRequested);
    QCOMPARE(shot.historyRecordId, targetId);
    QCOMPARE(shot.selectionPhysical, targetSelection);
    QCOMPARE(shot.image.size(), targetSelection.size());
    QCOMPARE(shot.image.pixelColor(10, 10), QColor(20, 40, 60));
    QCOMPARE(shot.desktopImage.size(), desktop.size());
    QCOMPARE(shot.desktopGeometryPhysical, QRect(QPoint(0, 0), desktop.size()));
    QVERIFY(shot.liveSelectionSupported);
    QVERIFY(manager.isKeptVisible());
    QVERIFY(manager.isShowingShotHistory());

    SnapCoveOverlayWindow* overlayWindow = nullptr;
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
                overlayWindow = overlay;
                break;
            }
        }
    }
    QVERIFY(overlayWindow);
    QCoreApplication::processEvents();
    const QImage grabbed = overlayWindow->grab().toImage();
    const qreal sx = qreal(grabbed.width()) / qreal(overlayWindow->width());
    const qreal sy = qreal(grabbed.height()) / qreal(overlayWindow->height());
    QCOMPARE(grabbed.pixelColor(qRound(150 * sx), qRound(90 * sy)), QColor(20, 40, 60));
    const QColor outside = grabbed.pixelColor(qRound(380 * sx), qRound(280 * sy));
    QVERIFY2(outside.red() < 20 && outside.green() < 40 && outside.blue() < 60,
             "选区外应显示暗化的历史桌面而不是实时桌面");

    QString liveError;
    QVERIFY2(manager.showShotHistoryFromKept(0, &liveError), qPrintable(liveError));
    QVERIFY(!manager.isShowingShotHistory());
    QVERIFY(!manager.isKeptVisible());
    manager.cancel();
}

void TestSelectionHistory::overlayReleaseWithoutPressIsIgnored()
{
    SnapCoveHistoryTestPlatform platform;
    platform.cursor = QPoint(20, 20);
    SnapCoveOverlayManager manager(&platform, nullptr);
    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = true;
    options.captureHistorySnapshot = false;

    bool finished = false;
    QString error;
    QVERIFY2(manager.begin(
                 {snapCoveHistoryTestFrame()}, options,
                 [&finished](const SnapCoveOverlayResult&) { finished = true; }, &error),
             qPrintable(error));
    manager.handleRelease(0);
    QVERIFY(!finished);
    QVERIFY(manager.isActive());
    QVERIFY(manager.controller().selection().isEmpty());
}

void TestSelectionHistory::overlaySelectionHistoryRestoresDesktopRecord()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));

    QImage desktop(400, 300, QImage::Format_ARGB32_Premultiplied);
    desktop.fill(QColor(180, 90, 30));
    const QRect selection(100, 80, 120, 90);
    SnapCoveHistorySnapshot snapshot;
    snapshot.desktopImage = desktop;
    snapshot.selectionRect = selection;
    const qint64 recordId =
        history.addRecord(desktop.copy(selection), QStringLiteral("region"),
                          QStringLiteral("{\"version\":1,\"items\":[]}"), snapshot, &error);
    QVERIFY2(recordId > 0, qPrintable(error));

    const QString storePath =
        QDir(directory.path()).filePath(QStringLiteral("selection-history.json"));
    SnapCoveSelectionHistory stored;
    stored.setStorePath(storePath);
    stored.setCapacity(10);
    stored.push(selection);

    SnapCoveHistoryTestPlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);
    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = false;
    options.allowSelectionHistoryBrowse = true;
    options.allowShotHistoryBrowse = false;
    options.historyStorePath = storePath;
    options.historyService = &history;
    options.historyAreasCount = 10;

    SnapCoveOverlayResult result;
    bool finished = false;
    QVERIFY2(manager.begin(
                 {snapCoveHistoryTestFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    snapCovePressOverlayKey(manager, Qt::Key_Comma, QStringLiteral(","));
    QCOMPARE(manager.controller().selection(), selection);
    QVERIFY(!manager.isShowingShotHistory());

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

    snapCovePressOverlayKey(manager, Qt::Key_Return, QString());
    QVERIFY(finished);
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::CopyRequested);
    QCOMPARE(result.historyRecordId, recordId);
    QCOMPARE(result.image.size(), selection.size());
    QCOMPARE(result.image.pixelColor(10, 10), QColor(180, 90, 30));
    QCOMPARE(result.desktopImage.size(), desktop.size());
    QCOMPARE(result.desktopGeometryPhysical, QRect(QPoint(0, 0), desktop.size()));
}

void TestSelectionHistory::overlayRegionHistoryDragAdjustsSelectionWithoutConfirming()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));

    QImage desktop(400, 300, QImage::Format_ARGB32_Premultiplied);
    desktop.fill(QColor(180, 90, 30));
    const QRect selection(100, 80, 120, 90);
    SnapCoveHistorySnapshot snapshot;
    snapshot.desktopImage = desktop;
    snapshot.selectionRect = selection;
    const qint64 recordId =
        history.addRecord(desktop.copy(selection), QStringLiteral("region"),
                          QStringLiteral("{\"version\":1,\"items\":[]}"), snapshot, &error);
    QVERIFY2(recordId > 0, qPrintable(error));

    const QString storePath =
        QDir(directory.path()).filePath(QStringLiteral("selection-history.json"));
    SnapCoveSelectionHistory stored;
    stored.setStorePath(storePath);
    stored.setCapacity(10);
    stored.push(selection);

    SnapCoveHistoryTestPlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);
    SnapCoveOverlayOptions options;
    options.confirmOnSelectionRelease = true;
    options.editOnConfirm = true;
    options.keepSelectionVisible = true;
    options.allowSelectionHistoryBrowse = true;
    options.allowShotHistoryBrowse = false;
    options.historyStorePath = storePath;
    options.historyService = &history;
    options.historyAreasCount = 10;

    SnapCoveOverlayResult result;
    bool finished = false;
    QVERIFY2(manager.begin(
                 {snapCoveHistoryTestFrame()}, options,
                 [&result, &finished](const SnapCoveOverlayResult& value)
                 {
                     result = value;
                     finished = true;
                 },
                 &error),
             qPrintable(error));

    snapCovePressOverlayKey(manager, Qt::Key_Comma, QStringLiteral(","));
    QCOMPARE(manager.controller().selection(), selection);
    QVERIFY(!manager.isShowingShotHistory());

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

    platform.cursor = selection.center();
    manager.handlePress(0);
    platform.cursor = selection.center() + QPoint(30, 20);
    manager.handleMove(0);
    manager.handleRelease(0);

    const QRect moved = selection.translated(30, 20);
    QVERIFY2(!finished, "区域历史视图里拖动选框不应自动确认进入标注编辑器");
    QCOMPARE(manager.controller().selection(), moved);
    QVERIFY(!manager.isShowingShotHistory());
    QVERIFY2(historyFrameVisible(), "拖动选框后仍应停留在历史底图视图");

    snapCovePressOverlayKey(manager, Qt::Key_Return, QString());
    QVERIFY(finished);
    QCOMPARE(result.outcome, SnapCoveOverlayOutcome::CopyRequested);
    QCOMPARE(result.historyRecordId, qint64(0));
    QCOMPARE(result.image.size(), moved.size());
    QCOMPARE(result.image.pixelColor(10, 10), QColor(180, 90, 30));
    QCOMPARE(result.desktopImage.size(), desktop.size());
    QCOMPARE(result.desktopGeometryPhysical, QRect(QPoint(0, 0), desktop.size()));
}

void TestSelectionHistory::selectionHistoryNavigationSkipsInvalidRects()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString path = QDir(directory.path()).filePath(QStringLiteral("selection-history.json"));

    SnapCoveSelectionHistory stored;
    stored.setStorePath(path);
    stored.setCapacity(10);
    const QRect valid(20, 30, 120, 90);
    const QRect invalid(900, 900, 80, 60);
    stored.push(valid);
    stored.push(invalid);

    SnapCoveHistoryTestPlatform platform;
    SnapCoveOverlayManager manager(&platform, nullptr);
    SnapCoveOverlayOptions options;
    options.allowSelectionHistoryBrowse = true;
    options.historyAreasCount = 10;
    options.historyStorePath = path;
    options.historyPrevKey = QKeySequence(Qt::Key_PageUp);
    options.historyNextKey = QKeySequence(Qt::Key_PageDown);

    QString error;
    QVERIFY2(
        manager.begin(
            {snapCoveHistoryTestFrame()}, options, [](const SnapCoveOverlayResult&) {}, &error),
        qPrintable(error));

    QKeyEvent previous(QEvent::KeyPress, Qt::Key_PageUp, Qt::NoModifier);
    manager.handleKeyPress(0, &previous);
    QCOMPARE(manager.controller().selection(), valid);

    QKeyEvent next(QEvent::KeyPress, Qt::Key_PageDown, Qt::NoModifier);
    manager.handleKeyPress(0, &next);
    QVERIFY(manager.controller().selection().isEmpty());
}

QTEST_MAIN(TestSelectionHistory)

#include "test_selection_history.moc"
