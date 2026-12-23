// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注功能测试

#include <snapcove/SnapCoveActionsBarGeometry.h>
#include <snapcove/SnapCoveAnnotationCommands.h>
#include <snapcove/SnapCoveAnnotationDocument.h>
#include <snapcove/SnapCoveAnnotationItem.h>
#include <snapcove/SnapCoveAnnotationPropertyPanel.h>
#include <snapcove/SnapCoveAnnotationRegistry.h>
#include <snapcove/SnapCoveAnnotationScene.h>
#include <snapcove/SnapCoveAnnotationToolBar.h>
#include <snapcove/SnapCoveAnnotationToolInterface.h>
#include <snapcove/SnapCoveAnnotationTools.h>
#include <snapcove/SnapCoveAnnotationView.h>
#include <snapcove/SnapCoveEditorService.h>
#include <snapcove/SnapCoveEditorWindow.h>
#include <snapcove/SnapCoveEventBus.h>
#include <snapcove/SnapCoveHistoryService.h>
#include <snapcove/SnapCoveOutputServiceInterface.h>
#include <snapcove/SnapCoveOverlayManager.h>
#include <snapcove/SnapCoveShotHistoryKeys.h>
#include <snapcove/SnapCoveToolTip.h>
#include <snapcove/SnapCoveTranslateTypes.h>

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontComboBox>
#include <QFontDatabase>
#include <QGraphicsPixmapItem>
#include <QGraphicsTextItem>
#include <QHelpEvent>
#include <QImage>
#include <QInputMethodEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QScreen>
#include <QSet>
#include <QShortcut>
#include <QTemporaryDir>

#include <QToolButton>
#include <QToolTip>
#include <QUndoStack>
#include <QWheelEvent>
#include <QtTest>

#include <algorithm>
#include <cstdlib>

using namespace snapcove;

namespace
{

class SnapCoveFakeOutputService final : public SnapCoveOutputServiceInterface
{
  public:
    QImage copied;
    QString lastToast;

    bool copyImage(const QImage& image, QString* error) override
    {
        Q_UNUSED(error)
        copied = image;
        return !image.isNull();
    }

    bool saveImageWithDialog(const QImage& image, QWidget* parent, const QString& suggestedPath,
                             QString* savedPath, QString* error) override
    {
        Q_UNUSED(image)
        Q_UNUSED(parent)
        Q_UNUSED(suggestedPath)
        Q_UNUSED(savedPath)
        Q_UNUSED(error)
        return false;
    }

    bool saveImage(const QImage& image, const QString& path, const QString& format, int quality,
                   QString* error) override
    {
        Q_UNUSED(image)
        Q_UNUSED(path)
        Q_UNUSED(format)
        Q_UNUSED(quality)
        Q_UNUSED(error)
        return false;
    }

    void showToast(const QString& message, int durationMs = 2500) override
    {
        Q_UNUSED(durationMs)
        lastToast = message;
    }

    void showError(const QString& title, const QString& message) override
    {
        Q_UNUSED(title)
        Q_UNUSED(message)
    }
};

QImage snapCoveTestBackground(int width = 360, int height = 240)
{
    QImage image(width, height, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < height; ++y)
    {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < width; ++x)
        {
            const int checker = ((x / 24) + (y / 24)) % 2 == 0 ? 28 : 0;
            line[x] = qRgba(40 + x * 160 / width + checker, 60 + y * 120 / height + checker,
                            90 + (x + y) * 80 / (width + height) + checker, 255);
        }
    }
    return image;
}

bool snapCoveAddDemoItems(SnapCoveAnnotationScene& scene, SnapCoveAnnotationRegistry& registry,
                          QString* error)
{
    auto fail = [error](const QString& message)
    {
        if (error)
        {
            *error = message;
        }
        return false;
    };
    auto tool = [&registry](const char* suffix)
    { return registry.createTool(QStringLiteral("snapcove.annotation.") + QLatin1String(suffix)); };

    {
        auto strategy = tool("rect");
        if (!strategy)
        {
            return fail(QStringLiteral("矩形工具未注册"));
        }
        auto item = strategy->createItem(strategy->defaultStyle());
        if (!item)
        {
            return fail(QStringLiteral("矩形图元创建失败"));
        }
        item->setGeometryRect(QRectF(20.0, 20.0, 120.0, 70.0));
        item->setZValue(1.0);
        scene.addAnnotationItem(item.release());
    }
    {
        auto strategy = tool("ellipse");
        if (!strategy)
        {
            return fail(QStringLiteral("椭圆工具未注册"));
        }
        SnapCoveAnnotationStyle style = strategy->defaultStyle();
        style.fillEnabled = true;
        auto item = strategy->createItem(style);
        if (!item)
        {
            return fail(QStringLiteral("椭圆图元创建失败"));
        }
        item->setGeometryRect(QRectF(70.0, 60.0, 110.0, 60.0));
        item->setZValue(2.0);
        scene.addAnnotationItem(item.release());
    }
    {
        auto strategy = tool("arrow");
        if (!strategy)
        {
            return fail(QStringLiteral("箭头工具未注册"));
        }
        auto item = strategy->createItem(strategy->defaultStyle());
        if (!item)
        {
            return fail(QStringLiteral("箭头图元创建失败"));
        }
        strategy->updateItemGeometry(*item, QPointF(40.0, 170.0), QPointF(210.0, 90.0));
        item->setZValue(3.0);
        scene.addAnnotationItem(item.release());
    }
    {
        auto strategy = tool("pen");
        if (!strategy)
        {
            return fail(QStringLiteral("画笔工具未注册"));
        }
        auto item = strategy->createItem(strategy->defaultStyle());
        if (!item)
        {
            return fail(QStringLiteral("画笔图元创建失败"));
        }
        const QVector<QPointF> points{QPointF(240.0, 40.0), QPointF(260.0, 70.0),
                                      QPointF(290.0, 55.0), QPointF(320.0, 95.0)};
        for (const QPointF& point : points)
        {
            strategy->appendPoint(*item, point);
        }
        item->setZValue(4.0);
        scene.addAnnotationItem(item.release());
    }
    {
        auto strategy = tool("text");
        if (!strategy)
        {
            return fail(QStringLiteral("文字工具未注册"));
        }
        SnapCoveAnnotationStyle style = strategy->defaultStyle();
        style.fontSize = 18;
        style.bold = true;
        style.textOutlineWidth = 2.0;
        auto item = strategy->createItem(style);
        if (!item)
        {
            return fail(QStringLiteral("文字图元创建失败"));
        }
        item->setTextContent(QStringLiteral("SnapCove 标注"));
        item->setGeometryRect(QRectF(150.0, 150.0, 190.0, 28.0));
        item->setZValue(5.0);
        scene.addAnnotationItem(item.release());
    }
    {
        auto strategy = tool("number");
        if (!strategy)
        {
            return fail(QStringLiteral("序号工具未注册"));
        }
        auto item = strategy->createItem(strategy->defaultStyle());
        if (!item)
        {
            return fail(QStringLiteral("序号图元创建失败"));
        }
        strategy->setItemSequence(*item, 3);
        item->setGeometryRect(QRectF(300.0, 160.0, 40.0, 40.0));
        item->setZValue(6.0);
        scene.addAnnotationItem(item.release());
    }
    {
        auto strategy = tool("mosaic");
        if (!strategy)
        {
            return fail(QStringLiteral("马赛克工具未注册"));
        }
        SnapCoveAnnotationStyle style = strategy->defaultStyle();
        style.mosaicBlockSize = 12;
        auto item = strategy->createItem(style);
        if (!item)
        {
            return fail(QStringLiteral("马赛克图元创建失败"));
        }
        item->setGeometryRect(QRectF(200.0, 180.0, 120.0, 45.0));
        item->setZValue(7.0);
        scene.addAnnotationItem(item.release());
    }
    return true;
}

QString snapCoveGoldenDirectory()
{
    return QFileInfo(QString::fromUtf8(__FILE__)).absoluteDir().filePath(QStringLiteral("golden"));
}

}

class TestAnnotation : public QObject
{
    Q_OBJECT

  private slots:
    void styleJsonRoundTrip();
    void registryRegistersBuiltins();
    void extendedToolsRoundTrip();
    void extendedToolsRender();
    void arrowStylesRender();
    void magnifierZoomAndVertexSnapshotUndo();
    void wheelAdjustsToolAndMagnifier();
    void polylineInteractionCommits();
    void textEditorAcceptsKeyboardAndInputMethod();
    void dragAnnotationsUseStablePixelGeometry();
    void documentRoundTrip();
    void annotationDocumentShiftMovesGeometryAndPoints();
    void freehandShiftConstraint();
    void sidecarRoundTrip();
    void undoRedoAtLeastFifty();
    void editorServiceOpenClose();
    void inlineEditorOpensOverSelection();
    void moreMenuProvidesTranslation();
    void fullToolbarProvidesTranslationButton();
    void editorMoreTranslatePublishesImageRequest();
    void editorTranslateInlineDisplaysResultOnCanvas();
    void editorTranslateInlineFailureRestoresToolbar();
    void editorTranslateWithoutEventBusShowsToast();
    void shotHistoryNavigatesWithConfiguredKeys();
    void inlineToolbarShotHistoryShortcutsWork();
    void shotHistoryShowsWholeDesktopRecord();
    void shotHistoryDesktopRecordKeepsAnnotationsAndExportsSelection();
    void shotHistoryOpenLatestWithoutEditorShowsDesktop();
    void shotHistoryTargetRecordIdFollowsGlobalOrderWithBoundaries();
    void shotHistoryKeyHintUsesConfiguredKeys();
    void shotHistorySwitchCallbackUsesGlobalRecordOrder();
    void shotHistoryBrowseRecordsFiltersAndCaps();
    void shotHistorySwitchUnknownCurrentShowsNoFallback();
    void editorHistoryStoresRawBackgroundWithAnnotationSidecar();
    void inlineEditorOpensWholeDesktopHistoryRecord();
    void inlineLiveSelectionMovesAndWheels();
    void inlineLiveSelectionDragsAcrossMixedDprScreens();
    void inlineEditorClosesWithAnnotations();
    void toolCursorMatchesSelectedTool();
    void pinEditCommitsInPlace();
    void subRectSerializationShiftsItems();
    void actionsBarPlacesBelowSelection();
    void actionsBarFlipsWhenNoRoomBelow();
    void actionsBarAvoidsLimitRect();
    void actionsBarClampsIntoScreen();
    void actionsBarFollowsPrimaryRefRect();
    void actionsBarHideReasonsPreventFlicker();
    void actionsBarDragDetachesAutoFollow();
    void actionsBarDoesNotStealKeyboardFocus();
    void captureChromeLayeringKeepsToolbarOnTop();
    void inlineToolTipSurvivesHoverInsideToolBar();
    void annotationPropertyPanelKeepsDynamicToolTips();
    void compactShapeButtonsStayUnique();
    void comboPopupAnchorsBelowAndLimitsRows();
    void brushPixelateToolsPaintAlongPath();
    void goldenRender();
};

void TestAnnotation::styleJsonRoundTrip()
{
    SnapCoveAnnotationStyle style;
    style.strokeColor = QColor(12, 34, 56, 200);
    style.fillColor = QColor(90, 80, 70, 40);
    style.fillEnabled = true;
    style.strokeWidth = 7.5;
    style.opacity = 0.42;
    style.strokeStyle = 1;
    style.cornerRadius = 12.5;
    style.fontFamily = QStringLiteral("Consolas");
    style.fontSize = 31;
    style.bold = true;
    style.italic = true;
    style.textOutlineColor = QColor(1, 2, 3, 210);
    style.textOutlineWidth = 4.5;
    style.mosaicBlockSize = 9;
    style.blurRadius = 6;
    style.magnifierScale = 4.5;
    style.arrowStart = true;
    style.arrowEnd = false;
    style.arrowStartStyle = SnapCoveAnnotationArrowCircle;
    style.arrowEndStyle = SnapCoveAnnotationArrowStealth;
    style.numberSquare = true;

    const SnapCoveAnnotationStyle restored = SnapCoveAnnotationStyle::fromJson(style.toJson());
    QCOMPARE(restored.strokeColor, style.strokeColor);
    QCOMPARE(restored.fillColor, style.fillColor);
    QCOMPARE(restored.fillEnabled, style.fillEnabled);
    QCOMPARE(restored.strokeWidth, style.strokeWidth);
    QCOMPARE(restored.opacity, style.opacity);
    QCOMPARE(restored.strokeStyle, style.strokeStyle);
    QCOMPARE(restored.cornerRadius, style.cornerRadius);
    QCOMPARE(restored.fontFamily, style.fontFamily);
    QCOMPARE(restored.fontSize, style.fontSize);
    QCOMPARE(restored.bold, style.bold);
    QCOMPARE(restored.italic, style.italic);
    QCOMPARE(restored.textOutlineColor, style.textOutlineColor);
    QCOMPARE(restored.textOutlineWidth, style.textOutlineWidth);
    QCOMPARE(restored.mosaicBlockSize, style.mosaicBlockSize);
    QCOMPARE(restored.blurRadius, style.blurRadius);
    QCOMPARE(restored.magnifierScale, style.magnifierScale);
    QCOMPARE(restored.arrowStart, style.arrowStart);
    QCOMPARE(restored.arrowEnd, style.arrowEnd);
    QCOMPARE(restored.arrowStartStyle, style.arrowStartStyle);
    QCOMPARE(restored.arrowEndStyle, style.arrowEndStyle);
    QCOMPARE(restored.numberSquare, style.numberSquare);

    const SnapCoveAnnotationStyle base;
    const SnapCoveAnnotationStyle partial = SnapCoveAnnotationStyle::fromJson(QJsonObject(), base);
    QCOMPARE(partial.strokeColor, base.strokeColor);
    QCOMPARE(partial.strokeWidth, base.strokeWidth);
    QCOMPARE(partial.fontFamily, base.fontFamily);
}

void TestAnnotation::registryRegistersBuiltins()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    const QVector<SnapCoveAnnotationToolDescriptor> tools = registry.tools();
    QCOMPARE(tools.size(), 20);

    const QStringList expectedIds{
        QStringLiteral("snapcove.annotation.rect"),
        QStringLiteral("snapcove.annotation.ellipse"),
        QStringLiteral("snapcove.annotation.line"),
        QStringLiteral("snapcove.annotation.arrow"),
        QStringLiteral("snapcove.annotation.polyline"),
        QStringLiteral("snapcove.annotation.pen"),
        QStringLiteral("snapcove.annotation.marker"),
        QStringLiteral("snapcove.annotation.highlight"),
        QStringLiteral("snapcove.annotation.text"),
        QStringLiteral("snapcove.annotation.watermark"),
        QStringLiteral("snapcove.annotation.number"),
        QStringLiteral("snapcove.annotation.magnifier"),
        QStringLiteral("snapcove.annotation.mosaic"),
        QStringLiteral("snapcove.annotation.autoMosaic"),
        QStringLiteral("snapcove.annotation.pathMosaic"),
        QStringLiteral("snapcove.annotation.blur"),
        QStringLiteral("snapcove.annotation.brushBlur"),
        QStringLiteral("snapcove.annotation.eraser"),
        QStringLiteral("snapcove.annotation.pixelEraser"),
        QStringLiteral("snapcove.annotation.rectEraser"),
    };
    for (const QString& id : expectedIds)
    {
        QVERIFY2(registry.createTool(id) != nullptr, qPrintable(id));
    }
    QVERIFY(registry.createTool(QStringLiteral("snapcove.annotation.unknown")) == nullptr);

    for (const SnapCoveAnnotationToolDescriptor& descriptor : tools)
    {
        const bool eraser = descriptor.id == QStringLiteral("snapcove.annotation.eraser");
        QCOMPARE(descriptor.styleConfigKey.isEmpty(), eraser);
    }

    auto arrowTool = registry.createTool(QStringLiteral("snapcove.annotation.arrow"));
    QVERIFY(arrowTool);
    QCOMPARE(arrowTool->descriptor().capabilities & SnapCoveAnnotationStyleStrokeStyle, 0u);
    auto lineTool = registry.createTool(QStringLiteral("snapcove.annotation.line"));
    QVERIFY(lineTool);
    QVERIFY(lineTool->descriptor().capabilities & SnapCoveAnnotationStyleStrokeStyle);

    SnapCoveAnnotationToolDescriptor duplicate = tools.first();
    SnapCoveAnnotationToolFactory factory = []
    { return std::unique_ptr<SnapCoveAnnotationToolInterface>(); };
    QVERIFY(!registry.registerTool(duplicate, factory, &error));
    QVERIFY(!error.isEmpty());

    SnapCoveAnnotationToolDescriptor invalid;
    invalid.id = QStringLiteral("snapcove.annotation.invalid");
    QVERIFY(!registry.registerTool(invalid, factory, &error));
}

void TestAnnotation::extendedToolsRoundTrip()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveAnnotationScene scene;
    scene.setBackgroundImage(snapCoveTestBackground());

    const QStringList suffixes{
        QStringLiteral("line"),      QStringLiteral("polyline"),    QStringLiteral("marker"),
        QStringLiteral("magnifier"), QStringLiteral("autoMosaic"),  QStringLiteral("pathMosaic"),
        QStringLiteral("brushBlur"), QStringLiteral("pixelEraser"), QStringLiteral("rectEraser"),
    };
    int z = 1;
    for (const QString& suffix : suffixes)
    {
        auto tool = registry.createTool(QStringLiteral("snapcove.annotation.") + suffix);
        QVERIFY2(tool != nullptr, qPrintable(suffix));
        auto item = tool->createItem(tool->defaultStyle());
        QVERIFY2(item != nullptr, qPrintable(suffix));
        if (suffix == QStringLiteral("line"))
        {
            tool->updateItemGeometry(*item, QPointF(20.0, 30.0), QPointF(160.0, 90.0));
        }
        else if (suffix == QStringLiteral("polyline"))
        {
            tool->appendPoint(*item, QPointF(30.0, 40.0));
            tool->appendPoint(*item, QPointF(80.0, 20.0));
            tool->appendPoint(*item, QPointF(130.0, 70.0));
        }
        else if (suffix == QStringLiteral("marker") || suffix == QStringLiteral("pathMosaic") ||
                 suffix == QStringLiteral("brushBlur") || suffix == QStringLiteral("pixelEraser"))
        {
            tool->appendPoint(*item, QPointF(60.0, 140.0));
            tool->appendPoint(*item, QPointF(120.0, 160.0));
        }
        else
        {
            item->setGeometryRect(QRectF(180.0, 120.0, 90.0, 60.0));
        }
        if (suffix == QStringLiteral("magnifier"))
        {
            item->setMagnifierZoom(3.5);
        }
        item->setZValue(z++);
        scene.addAnnotationItem(item.release());
    }
    QCOMPARE(scene.annotationItems().size(), suffixes.size());

    QJsonObject document;
    QVERIFY2(snapCoveSerializeAnnotationScene(scene, &document, &error), qPrintable(error));
    QCOMPARE(document.value(QStringLiteral("items")).toArray().size(), suffixes.size());

    SnapCoveAnnotationScene restored;
    restored.setBackgroundImage(snapCoveTestBackground());
    QVERIFY2(snapCoveLoadAnnotationScene(restored, document, &registry, &error), qPrintable(error));
    const QVector<SnapCoveAnnotationItem*> items = restored.annotationItems();
    QCOMPARE(items.size(), suffixes.size());

    QSet<QString> types;
    SnapCoveAnnotationItem* magnifier = nullptr;
    SnapCoveAnnotationItem* polyline = nullptr;
    for (SnapCoveAnnotationItem* item : items)
    {
        types.insert(item->typeId());
        if (item->supportsMagnifierZoom())
        {
            magnifier = item;
        }
        if (item->typeId().endsWith(QStringLiteral("polyline")))
        {
            polyline = item;
        }
    }
    for (const QString& suffix : suffixes)
    {
        QVERIFY2(types.contains(QStringLiteral("snapcove.annotation.") + suffix),
                 qPrintable(suffix));
    }
    QVERIFY(magnifier);
    QCOMPARE(magnifier->magnifierZoom(), 3.5);
    QVERIFY(polyline);
    QCOMPARE(polyline->vertexHandles().size(), 3);

    QJsonObject shifted = document;
    QVERIFY(snapCoveShiftAnnotationDocument(&shifted, QPointF(10.0, 20.0)));
    SnapCoveAnnotationScene shiftedScene;
    shiftedScene.setBackgroundImage(snapCoveTestBackground());
    QVERIFY2(snapCoveLoadAnnotationScene(shiftedScene, shifted, &registry, &error),
             qPrintable(error));
    bool foundShiftedMagnifier = false;
    for (SnapCoveAnnotationItem* item : shiftedScene.annotationItems())
    {
        if (item->supportsMagnifierZoom())
        {
            foundShiftedMagnifier = true;
            QCOMPARE(item->geometryRect().topLeft(), QPointF(190.0, 140.0));
        }
    }
    QVERIFY(foundShiftedMagnifier);
}

void TestAnnotation::extendedToolsRender()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    const QImage background = snapCoveTestBackground();
    SnapCoveAnnotationScene scene;
    scene.setBackgroundImage(background);

    int z = 1;
    const auto addItem = [&scene, &z](SnapCoveAnnotationItem* item)
    {
        if (!item)
        {
            return;
        }
        item->setZValue(z++);
        scene.addAnnotationItem(item);
    };
    const auto tool = [&registry](const char* suffix)
    { return registry.createTool(QStringLiteral("snapcove.annotation.") + QLatin1String(suffix)); };

    {
        auto strategy = tool("line");
        QVERIFY(strategy);
        auto item = strategy->createItem(strategy->defaultStyle());
        QVERIFY(item);
        strategy->updateItemGeometry(*item, QPointF(30.0, 200.0), QPointF(120.0, 130.0));
        addItem(item.release());
    }
    {
        auto strategy = tool("polyline");
        QVERIFY(strategy);
        auto item = strategy->createItem(strategy->defaultStyle());
        QVERIFY(item);
        for (const QPointF& point : {QPointF(140.0, 205.0), QPointF(170.0, 160.0),
                                     QPointF(205.0, 200.0), QPointF(240.0, 155.0)})
        {
            strategy->appendPoint(*item, point);
        }
        addItem(item.release());
    }
    {
        auto strategy = tool("marker");
        QVERIFY(strategy);
        auto item = strategy->createItem(strategy->defaultStyle());
        QVERIFY(item);
        strategy->appendPoint(*item, QPointF(270.0, 195.0));
        strategy->appendPoint(*item, QPointF(330.0, 185.0));
        addItem(item.release());
    }
    {
        auto strategy = tool("magnifier");
        QVERIFY(strategy);
        auto item = strategy->createItem(strategy->defaultStyle());
        QVERIFY(item);
        item->setGeometryRect(QRectF(236.0, 24.0, 86.0, 64.0));
        item->setMagnifierZoom(4.0);
        addItem(item.release());
    }
    {
        auto strategy = tool("autoMosaic");
        QVERIFY(strategy);
        auto item = strategy->createItem(strategy->defaultStyle());
        QVERIFY(item);
        item->setGeometryRect(QRectF(16.0, 150.0, 90.0, 46.0));
        addItem(item.release());
    }
    {
        auto strategy = tool("pathMosaic");
        QVERIFY(strategy);
        auto item = strategy->createItem(strategy->defaultStyle());
        QVERIFY(item);
        for (const QPointF& point :
             {QPointF(150.0, 120.0), QPointF(185.0, 110.0), QPointF(220.0, 120.0)})
        {
            strategy->appendPoint(*item, point);
        }
        addItem(item.release());
    }
    {
        auto strategy = tool("rect");
        QVERIFY(strategy);
        SnapCoveAnnotationStyle style = strategy->defaultStyle();
        style.fillEnabled = true;
        style.fillColor = QColor(0, 200, 120, 220);
        auto item = strategy->createItem(style);
        QVERIFY(item);
        item->setGeometryRect(QRectF(250.0, 150.0, 70.0, 44.0));
        addItem(item.release());

        auto eraser = tool("rectEraser");
        QVERIFY(eraser);
        auto eraserItem = eraser->createItem(eraser->defaultStyle());
        QVERIFY(eraserItem);
        eraserItem->setGeometryRect(QRectF(250.0, 150.0, 70.0, 44.0));
        addItem(eraserItem.release());
    }
    {
        auto strategy = tool("pen");
        QVERIFY(strategy);
        SnapCoveAnnotationStyle style = strategy->defaultStyle();
        style.strokeWidth = 8.0;
        auto item = strategy->createItem(style);
        QVERIFY(item);
        strategy->appendPoint(*item, QPointF(40.0, 40.0));
        strategy->appendPoint(*item, QPointF(40.0, 110.0));
        addItem(item.release());

        auto eraser = tool("pixelEraser");
        QVERIFY(eraser);
        SnapCoveAnnotationStyle eraserStyle = eraser->defaultStyle();
        eraserStyle.strokeWidth = 18.0;
        auto eraserItem = eraser->createItem(eraserStyle);
        QVERIFY(eraserItem);
        eraser->appendPoint(*eraserItem, QPointF(40.0, 40.0));
        eraser->appendPoint(*eraserItem, QPointF(40.0, 110.0));
        addItem(eraserItem.release());
    }

    const QImage rendered = scene.renderImage();
    QVERIFY(!rendered.isNull());
    QCOMPARE(rendered.size(), background.size());

    const QColor erasedRect = rendered.pixelColor(285, 172);
    const QColor originalRect = background.pixelColor(285, 172);
    QCOMPARE(erasedRect, originalRect);
    const QColor erasedStroke = rendered.pixelColor(40, 70);
    const QColor originalStroke = background.pixelColor(40, 70);
    QCOMPARE(erasedStroke, originalStroke);

    const QColor magnified = rendered.pixelColor(255, 40);
    const QColor magnifiedSource = background.pixelColor(255, 40);
    QVERIFY(magnified != magnifiedSource);

    if (qEnvironmentVariableIsSet("SNAPCOVE_DUMP_PREVIEW"))
    {
        const QString output = QDir(QCoreApplication::applicationDirPath())
                                   .filePath(QStringLiteral("extended_tools_preview.png"));
        QVERIFY2(rendered.save(output, "PNG"), qPrintable(output));
    }
}

void TestAnnotation::arrowStylesRender()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveAnnotationScene scene;
    QImage background(720, 400, QImage::Format_ARGB32);
    background.fill(QColor(32, 32, 36));
    scene.setBackgroundImage(background);

    struct ArrowStyleCase
    {
        int style;
        bool bothEnds;
    };
    const QVector<ArrowStyleCase> cases = {
        {SnapCoveAnnotationArrowTapered, false},    {SnapCoveAnnotationArrowTriangle, false},
        {SnapCoveAnnotationArrowHollow, false},     {SnapCoveAnnotationArrowRounded, false},
        {SnapCoveAnnotationArrowTapered, true},     {SnapCoveAnnotationArrowTriangle, true},
        {SnapCoveAnnotationArrowBarTriangle, true}, {SnapCoveAnnotationArrowDimension, true},
    };

    auto arrowTool = registry.createTool(QStringLiteral("snapcove.annotation.arrow"));
    QVERIFY(arrowTool);
    int index = 0;
    for (const ArrowStyleCase& entry : cases)
    {
        auto item = arrowTool->createItem(arrowTool->defaultStyle());
        QVERIFY(item);
        SnapCoveAnnotationStyle style = item->style();
        style.strokeColor = QColor(235, 36, 44);
        style.strokeWidth = 5.0;
        style.arrowStart = entry.bothEnds;
        style.arrowEnd = true;
        style.arrowStartStyle = entry.style;
        style.arrowEndStyle = entry.style;
        item->setStyle(style);
        arrowTool->updateItemGeometry(*item, QPointF(50.0, 30.0 + index * 45.0),
                                      QPointF(670.0, 30.0 + index * 45.0));
        item->setZValue(index);
        scene.addAnnotationItem(item.release());
        ++index;
    }

    const QImage rendered = scene.renderImage();
    QVERIFY(!rendered.isNull());
    if (qEnvironmentVariableIsSet("SNAPCOVE_DUMP_PREVIEW"))
    {
        const QString output = QDir(QCoreApplication::applicationDirPath())
                                   .filePath(QStringLiteral("arrow_styles_preview.png"));
        QVERIFY2(rendered.save(output, "PNG"), qPrintable(output));
    }
}

void TestAnnotation::magnifierZoomAndVertexSnapshotUndo()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    auto magnifierTool = registry.createTool(QStringLiteral("snapcove.annotation.magnifier"));
    QVERIFY(magnifierTool);
    std::unique_ptr<SnapCoveAnnotationItem> magnifier =
        magnifierTool->createItem(magnifierTool->defaultStyle());
    QVERIFY(magnifier);
    magnifier->setGeometryRect(QRectF(20.0, 20.0, 80.0, 60.0));
    magnifier->setMagnifierZoom(99.0);
    QCOMPARE(magnifier->magnifierZoom(), 8.0);
    magnifier->setMagnifierZoom(0.1);
    QCOMPARE(magnifier->magnifierZoom(), 1.0);
    magnifier->setMagnifierZoom(3.2);
    QCOMPARE(magnifier->magnifierZoom(), 3.2);

    QUndoStack undoStack;
    const QJsonObject zoomBefore = magnifier->toJson();
    magnifier->setMagnifierZoom(4.4);
    const QJsonObject zoomAfter = magnifier->toJson();
    undoStack.push(new SnapCoveItemSnapshotCommand({{magnifier.get(), zoomBefore, zoomAfter}},
                                                   QStringLiteral("缩放放大镜")));
    QCOMPARE(magnifier->magnifierZoom(), 4.4);
    undoStack.undo();
    QCOMPARE(magnifier->magnifierZoom(), 3.2);
    undoStack.redo();
    QCOMPARE(magnifier->magnifierZoom(), 4.4);

    auto lineTool = registry.createTool(QStringLiteral("snapcove.annotation.line"));
    QVERIFY(lineTool);
    std::unique_ptr<SnapCoveAnnotationItem> line = lineTool->createItem(lineTool->defaultStyle());
    QVERIFY(line);
    lineTool->updateItemGeometry(*line, QPointF(10.0, 10.0), QPointF(110.0, 60.0));
    QCOMPARE(line->vertexHandles().size(), 2);
    const QJsonObject vertexBefore = line->toJson();
    line->moveVertexHandle(1, QPointF(140.0, 90.0));
    const QJsonObject vertexAfter = line->toJson();
    QVERIFY(vertexBefore != vertexAfter);
    undoStack.push(new SnapCoveItemSnapshotCommand({{line.get(), vertexBefore, vertexAfter}},
                                                   QStringLiteral("调整直线顶点")));
    QCOMPARE(line->vertexHandles().at(1), QPointF(140.0, 90.0));
    undoStack.undo();
    QCOMPARE(line->vertexHandles().at(1), QPointF(110.0, 60.0));
    undoStack.redo();
    QCOMPARE(line->vertexHandles().at(1), QPointF(140.0, 90.0));
}

void TestAnnotation::wheelAdjustsToolAndMagnifier()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveAnnotationScene scene;
    scene.setBackgroundImage(snapCoveTestBackground(400, 300));
    QUndoStack undoStack;
    SnapCoveAnnotationView view(&scene, &undoStack);
    view.setFixedZoom(1.0);
    view.resize(400, 300);
    view.setToolRegistry(&registry);
    QVERIFY(view.selectTool(QStringLiteral("snapcove.annotation.pen")));
    SnapCoveAnnotationStyle style = view.style();
    style.strokeWidth = 3.0;
    view.setStyle(style);

    const QPoint center = view.viewport()->rect().center();
    const auto sendWheel =
        [&view](const QPoint& position, int delta, Qt::KeyboardModifiers modifiers)
    {
        QWheelEvent event(QPointF(position), QPointF(view.viewport()->mapToGlobal(position)),
                          QPoint(), QPoint(0, delta), Qt::NoButton, modifiers, Qt::NoScrollPhase,
                          false);
        QApplication::sendEvent(view.viewport(), &event);
    };

    sendWheel(center, 120, Qt::NoModifier);
    QCOMPARE(view.style().strokeWidth, 4.0);
    sendWheel(center, -120, Qt::NoModifier);
    QCOMPARE(view.style().strokeWidth, 3.0);

    view.setFixedZoom(1.0);
    const qreal zoomBefore = view.zoom();
    sendWheel(center, 120, Qt::ControlModifier);
    QCOMPARE(view.style().strokeWidth, 3.0);
    QVERIFY(view.zoom() > zoomBefore);
    view.setFixedZoom(1.0);

    auto magnifierTool = registry.createTool(QStringLiteral("snapcove.annotation.magnifier"));
    QVERIFY(magnifierTool);
    std::unique_ptr<SnapCoveAnnotationItem> magnifier =
        magnifierTool->createItem(magnifierTool->defaultStyle());
    QVERIFY(magnifier);
    magnifier->setGeometryRect(QRectF(150.0, 100.0, 100.0, 70.0));
    magnifier->setZValue(50.0);
    scene.addAnnotationItem(magnifier.get());
    const QPoint magnifierCenter = view.mapFromScene(magnifier->geometryRect().center());
    const int undoBefore = undoStack.count();
    sendWheel(magnifierCenter, 120, Qt::NoModifier);
    QVERIFY(magnifier->magnifierZoom() > 2.0);
    QVERIFY(undoStack.count() > undoBefore);

    scene.removeAnnotationItem(magnifier.get());
}

void TestAnnotation::polylineInteractionCommits()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveAnnotationScene scene;
    scene.setBackgroundImage(snapCoveTestBackground(400, 300));
    QUndoStack undoStack;
    SnapCoveAnnotationView view(&scene, &undoStack);
    view.setFitOnResizeEnabled(false);
    view.resize(400, 300);
    view.setToolRegistry(&registry);
    QVERIFY(view.selectTool(QStringLiteral("snapcove.annotation.polyline")));
    view.setFixedZoom(1.0);

    const auto clickScene = [&view](const QPointF& point)
    {
        const QPoint localPos = view.mapFromScene(point);
        const QPoint globalPos = view.viewport()->mapToGlobal(localPos);
        QMouseEvent press(QEvent::MouseButtonPress, localPos, globalPos, Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(view.viewport(), &press);
        QMouseEvent release(QEvent::MouseButtonRelease, localPos, globalPos, Qt::LeftButton,
                            Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(view.viewport(), &release);
    };
    clickScene(QPointF(40.0, 60.0));
    clickScene(QPointF(150.0, 40.0));
    clickScene(QPointF(120.0, 150.0));
    clickScene(QPointF(220.0, 120.0));
    QCOMPARE(scene.annotationItems().size(), 1);
    QVERIFY(scene.annotationItems().first()->typeId().endsWith(QStringLiteral("polyline")));

    QKeyEvent commit(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(&view, &commit);
    const QVector<SnapCoveAnnotationItem*> items = scene.annotationItems();
    QCOMPARE(items.size(), 1);
    QCOMPARE(items.first()->toJson().value(QStringLiteral("points")).toArray().size(),
             qsizetype(4));
    QCOMPARE(undoStack.count(), 1);
    undoStack.undo();
    QVERIFY(scene.annotationItems().isEmpty());
    undoStack.redo();
    QCOMPARE(scene.annotationItems().size(), 1);
}

void TestAnnotation::textEditorAcceptsKeyboardAndInputMethod()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveAnnotationScene scene;
    scene.setBackgroundImage(snapCoveTestBackground(400, 300));
    QUndoStack undoStack;
    SnapCoveAnnotationView view(&scene, &undoStack);
    view.setFitOnResizeEnabled(false);
    view.resize(400, 300);
    view.setToolRegistry(&registry);
    QVERIFY(view.selectTool(QStringLiteral("snapcove.annotation.text")));
    view.setFixedZoom(1.0);
    view.show();
    QCoreApplication::processEvents();

    const QPointF scenePoint(80.0, 100.0);
    const QPoint localPos = view.mapFromScene(scenePoint);
    const QPoint globalPos = view.viewport()->mapToGlobal(localPos);
    QMouseEvent press(QEvent::MouseButtonPress, localPos, globalPos, Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &press);
    QMouseEvent release(QEvent::MouseButtonRelease, localPos, globalPos, Qt::LeftButton,
                        Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &release);

    QVERIFY(view.isEditingText());
    QGraphicsItem* focusItem = scene.focusItem();
    QVERIFY(focusItem);
    auto* editor = qgraphicsitem_cast<QGraphicsTextItem*>(focusItem);
    QVERIFY(editor);
    QVERIFY(editor->flags().testFlag(QGraphicsItem::ItemAcceptsInputMethod));

    QTest::keyClicks(&view, QStringLiteral("abc"));
    QCOMPARE(editor->toPlainText(), QStringLiteral("abc"));

    QInputMethodEvent ime;
    ime.setCommitString(QStringLiteral("中文测试"));
    QApplication::sendEvent(&view, &ime);
    QCOMPARE(editor->toPlainText(), QStringLiteral("abc中文测试"));

    QKeyEvent commit(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(&view, &commit);
    QVERIFY(!view.isEditingText());
    QCOMPARE(scene.annotationItems().size(), 1);
    QCOMPARE(scene.annotationItems().first()->textContent(), QStringLiteral("abc中文测试"));

    SnapCoveAnnotationItem* textItem = scene.annotationItems().first();
    const QPoint editPos = view.mapFromScene(textItem->geometryRect().center());
    const QPoint editGlobal = view.viewport()->mapToGlobal(editPos);
    QMouseEvent editPress(QEvent::MouseButtonPress, editPos, editGlobal, Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &editPress);
    QMouseEvent editRelease(QEvent::MouseButtonRelease, editPos, editGlobal, Qt::LeftButton,
                            Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &editRelease);

    QVERIFY(view.isEditingText());
    QCOMPARE(scene.annotationItems().size(), 1);
    QVERIFY(qgraphicsitem_cast<QGraphicsTextItem*>(scene.focusItem()) != nullptr);

    QTest::keyClicks(&view, QStringLiteral("X"));
    QKeyEvent commitEdit(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
    QApplication::sendEvent(&view, &commitEdit);
    QVERIFY(!view.isEditingText());
    QCOMPARE(scene.annotationItems().size(), 1);
    QCOMPARE(scene.annotationItems().first()->textContent(), QStringLiteral("abc中文测试X"));
}

void TestAnnotation::dragAnnotationsUseStablePixelGeometry()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveAnnotationScene scene;
    scene.setBackgroundImage(snapCoveTestBackground(400, 300));
    QUndoStack undoStack;
    SnapCoveAnnotationView view(&scene, &undoStack);
    view.setFitOnResizeEnabled(false);
    view.resize(400, 300);
    view.setFixedZoom(0.75);
    view.show();
    QCoreApplication::processEvents();

    auto tool = registry.createTool(QStringLiteral("snapcove.annotation.rect"));
    QVERIFY(tool);
    SnapCoveAnnotationStyle style = tool->defaultStyle();
    style.fillEnabled = true;
    style.fillColor = QColor(40, 120, 220, 140);
    auto item = tool->createItem(style);
    QVERIFY(item);
    item->setGeometryRect(QRectF(80.0, 70.0, 90.0, 60.0));
    item->setSelected(true);
    SnapCoveAnnotationItem* rectItem = item.release();
    scene.addAnnotationItem(rectItem);

    const QPoint start = view.mapFromScene(rectItem->geometryRect().center());
    const QPointF startGlobal = view.viewport()->mapToGlobal(start);
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(start), startGlobal, Qt::LeftButton,
                      Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &press);

    QRectF previous = rectItem->geometryRect();
    constexpr int steps = 40;
    for (int step = 1; step <= steps; ++step)
    {
        const QPoint point = start + QPoint(step, step);
        QMouseEvent move(QEvent::MouseMove, QPointF(point),
                         QPointF(view.viewport()->mapToGlobal(point)), Qt::NoButton, Qt::LeftButton,
                         Qt::NoModifier);
        QApplication::sendEvent(view.viewport(), &move);
        const QRectF current = rectItem->geometryRect();
        QVERIFY(current.left() >= previous.left());
        QVERIFY(current.top() >= previous.top());
        QVERIFY2(std::abs(current.left() - qreal(qRound(current.left()))) < 1e-9,
                 qPrintable(QStringLiteral("fractional x: %1").arg(current.left())));
        QVERIFY2(std::abs(current.top() - qreal(qRound(current.top()))) < 1e-9,
                 qPrintable(QStringLiteral("fractional y: %1").arg(current.top())));
        previous = current;
    }

    const QPoint end = start + QPoint(steps, steps);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(end),
                        QPointF(view.viewport()->mapToGlobal(end)), Qt::LeftButton, Qt::NoButton,
                        Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &release);

    QVERIFY(rectItem->geometryRect().left() > 80.0);
    QVERIFY(rectItem->geometryRect().top() > 70.0);
    QCOMPARE(undoStack.count(), 1);
}

void TestAnnotation::documentRoundTrip()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    const QImage background = snapCoveTestBackground();
    SnapCoveAnnotationScene original;
    original.setBackgroundImage(background);
    QVERIFY2(snapCoveAddDemoItems(original, registry, &error), qPrintable(error));
    QCOMPARE(original.annotationItems().size(), 7);

    QJsonObject document;
    QVERIFY2(snapCoveSerializeAnnotationScene(original, &document, &error), qPrintable(error));
    QCOMPARE(document.value(QStringLiteral("version")).toInt(),
             SNAPCOVE_ANNOTATION_DOCUMENT_VERSION);
    const QJsonObject canvas = document.value(QStringLiteral("canvas")).toObject();
    QCOMPARE(canvas.value(QStringLiteral("width")).toInt(), background.width());
    QCOMPARE(canvas.value(QStringLiteral("height")).toInt(), background.height());
    QCOMPARE(document.value(QStringLiteral("items")).toArray().size(), 7);

    SnapCoveAnnotationScene reloaded;
    reloaded.setBackgroundImage(background);
    QVERIFY2(snapCoveLoadAnnotationScene(reloaded, document, &registry, &error), qPrintable(error));
    QCOMPARE(reloaded.annotationItems().size(), 7);

    QJsonObject reloadedDocument;
    QVERIFY2(snapCoveSerializeAnnotationScene(reloaded, &reloadedDocument, &error),
             qPrintable(error));
    QCOMPARE(QJsonDocument(reloadedDocument).toJson(QJsonDocument::Compact),
             QJsonDocument(document).toJson(QJsonDocument::Compact));

    QCOMPARE(reloaded.renderImage(), original.renderImage());

    QJsonObject withUnknown = document;
    QJsonArray items = withUnknown.value(QStringLiteral("items")).toArray();
    QJsonObject unknown;
    unknown.insert(QStringLiteral("type"), QStringLiteral("snapcove.annotation.unknown"));
    items.append(unknown);
    withUnknown.insert(QStringLiteral("items"), items);
    SnapCoveAnnotationScene tolerant;
    tolerant.setBackgroundImage(background);
    QVERIFY2(snapCoveLoadAnnotationScene(tolerant, withUnknown, &registry, &error),
             qPrintable(error));
    QCOMPARE(tolerant.annotationItems().size(), 7);
}

void TestAnnotation::annotationDocumentShiftMovesGeometryAndPoints()
{
    QJsonObject document;
    document.insert(QStringLiteral("version"), SNAPCOVE_ANNOTATION_DOCUMENT_VERSION);
    QJsonObject canvas;
    canvas.insert(QStringLiteral("width"), 100);
    canvas.insert(QStringLiteral("height"), 80);
    document.insert(QStringLiteral("canvas"), canvas);

    QJsonArray geometry;
    geometry.append(10.0);
    geometry.append(20.0);
    geometry.append(30.0);
    geometry.append(40.0);
    QJsonArray firstPoint;
    firstPoint.append(1.0);
    firstPoint.append(2.0);
    QJsonArray secondPoint;
    secondPoint.append(3.0);
    secondPoint.append(4.0);
    QJsonArray points;
    points.append(firstPoint);
    points.append(secondPoint);
    QJsonObject item;
    item.insert(QStringLiteral("type"), QStringLiteral("snapcove.annotation.rect"));
    item.insert(QStringLiteral("geometry"), geometry);
    item.insert(QStringLiteral("points"), points);
    QJsonArray items;
    items.append(item);
    document.insert(QStringLiteral("items"), items);

    QVERIFY(snapCoveShiftAnnotationDocument(&document, QPointF(5.0, 7.0), QSize(200, 150)));
    const QJsonObject shiftedCanvas = document.value(QStringLiteral("canvas")).toObject();
    QCOMPARE(shiftedCanvas.value(QStringLiteral("width")).toInt(), 200);
    QCOMPARE(shiftedCanvas.value(QStringLiteral("height")).toInt(), 150);
    const QJsonObject shiftedItem =
        document.value(QStringLiteral("items")).toArray().first().toObject();
    const QJsonArray shiftedGeometry = shiftedItem.value(QStringLiteral("geometry")).toArray();
    QCOMPARE(shiftedGeometry.at(0).toDouble(), 15.0);
    QCOMPARE(shiftedGeometry.at(1).toDouble(), 27.0);
    QCOMPARE(shiftedGeometry.at(2).toDouble(), 30.0);
    QCOMPARE(shiftedGeometry.at(3).toDouble(), 40.0);
    const QJsonArray shiftedPoints = shiftedItem.value(QStringLiteral("points")).toArray();
    QCOMPARE(shiftedPoints.at(0).toArray().at(0).toDouble(), 6.0);
    QCOMPARE(shiftedPoints.at(0).toArray().at(1).toDouble(), 9.0);
    QCOMPARE(shiftedPoints.at(1).toArray().at(0).toDouble(), 8.0);
    QCOMPARE(shiftedPoints.at(1).toArray().at(1).toDouble(), 11.0);
}

void TestAnnotation::freehandShiftConstraint()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    std::unique_ptr<SnapCoveAnnotationToolInterface> tool =
        registry.createTool(QStringLiteral("snapcove.annotation.pen"));
    QVERIFY(tool != nullptr);
    std::unique_ptr<SnapCoveAnnotationItem> item = tool->createItem(tool->defaultStyle());
    QVERIFY(item != nullptr);

    for (const QPointF& point : {QPointF(10.0, 10.0), QPointF(20.0, 30.0), QPointF(40.0, 15.0)})
    {
        tool->appendPoint(*item, point);
    }
    auto* stroke = dynamic_cast<SnapCoveStrokeAnnotationItem*>(item.get());
    QVERIFY(stroke != nullptr);
    QCOMPARE(stroke->pointCount(), 3);

    tool->updateItemGeometry(*item, QPointF(10.0, 10.0), QPointF(80.0, 50.0));
    QCOMPARE(stroke->pointCount(), 2);
    QCOMPARE(stroke->points().first(), QPointF(10.0, 10.0));
    QCOMPARE(stroke->points().last(), QPointF(80.0, 50.0));
}

void TestAnnotation::sidecarRoundTrip()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveAnnotationScene scene;
    scene.setBackgroundImage(snapCoveTestBackground());
    QVERIFY2(snapCoveAddDemoItems(scene, registry, &error), qPrintable(error));

    QJsonObject document;
    QVERIFY2(snapCoveSerializeAnnotationScene(scene, &document, &error), qPrintable(error));

    const QString imagePath = directory.filePath(QStringLiteral("capture.png"));
    QVERIFY(QFile::exists(directory.path()));
    QCOMPARE(snapCoveAnnotationSidecarPath(imagePath),
             imagePath + QStringLiteral(".snapcove.json"));

    bool found = true;
    QJsonObject loaded;
    QVERIFY2(snapCoveReadAnnotationSidecar(imagePath, &loaded, &found, &error), qPrintable(error));
    QVERIFY(!found);

    QVERIFY2(snapCoveWriteAnnotationSidecar(imagePath, document, &error), qPrintable(error));
    QVERIFY(QFile::exists(snapCoveAnnotationSidecarPath(imagePath)));

    QVERIFY2(snapCoveReadAnnotationSidecar(imagePath, &loaded, &found, &error), qPrintable(error));
    QVERIFY(found);
    QCOMPARE(QJsonDocument(loaded).toJson(QJsonDocument::Compact),
             QJsonDocument(document).toJson(QJsonDocument::Compact));

    SnapCoveAnnotationScene unsupported;
    unsupported.setBackgroundImage(snapCoveTestBackground());
    QJsonObject futureVersion = document;
    futureVersion.insert(QStringLiteral("version"), 99);
    QVERIFY(!snapCoveLoadAnnotationScene(unsupported, futureVersion, &registry, &error));
    QVERIFY(!error.isEmpty());
}

void TestAnnotation::undoRedoAtLeastFifty()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveAnnotationScene scene;
    scene.setBackgroundImage(snapCoveTestBackground());
    QUndoStack undoStack;

    std::unique_ptr<SnapCoveAnnotationToolInterface> tool =
        registry.createTool(QStringLiteral("snapcove.annotation.rect"));
    QVERIFY(tool != nullptr);

    constexpr int itemCount = 60;
    for (int index = 0; index < itemCount; ++index)
    {
        std::unique_ptr<SnapCoveAnnotationItem> item = tool->createItem(tool->defaultStyle());
        QVERIFY(item != nullptr);
        item->setGeometryRect(QRectF(index * 5.0, index * 3.0, 24.0, 18.0));
        item->setZValue(index + 1.0);
        undoStack.push(new SnapCoveAddAnnotationItemsCommand(&scene, {item.release()},
                                                             QStringLiteral("添加矩形")));
    }
    QCOMPARE(scene.annotationItems().size(), itemCount);
    QCOMPARE(undoStack.count(), itemCount);
    QVERIFY(undoStack.canUndo());

    for (int index = 0; index < itemCount; ++index)
    {
        undoStack.undo();
    }
    QVERIFY(scene.annotationItems().isEmpty());
    QCOMPARE(undoStack.index(), 0);
    QVERIFY(!undoStack.canUndo());

    for (int index = 0; index < itemCount; ++index)
    {
        undoStack.redo();
    }
    QCOMPARE(scene.annotationItems().size(), itemCount);
    QCOMPARE(undoStack.index(), itemCount);

    const QVector<SnapCoveAnnotationItem*> items = scene.annotationItems();
    undoStack.push(new SnapCoveClearAnnotationsCommand(&scene, items, QStringLiteral("清空标注")));
    QVERIFY(scene.annotationItems().isEmpty());
    undoStack.undo();
    QCOMPARE(scene.annotationItems().size(), itemCount);
}

void TestAnnotation::editorServiceOpenClose()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveEditorService service(&registry, nullptr, nullptr, nullptr);
    QCOMPARE(service.editorCount(), 0);

    SnapCoveEditorRequest invalid;
    QVERIFY(!service.openEditor(invalid, &error));
    QVERIFY(!error.isEmpty());

    SnapCoveEditorRequest request;
    request.image = snapCoveTestBackground();
    request.sourceId = QStringLiteral("region");
    QVERIFY2(service.openEditor(request, &error), qPrintable(error));
    QCOMPARE(service.editorCount(), 1);

    QVERIFY2(service.openEditor(request, &error), qPrintable(error));
    QCOMPARE(service.editorCount(), 2);
    service.closeAll();
    QCOMPARE(service.editorCount(), 0);

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString imagePath = directory.filePath(QStringLiteral("reopen.png"));
    QVERIFY(request.image.save(imagePath, "PNG"));

    SnapCoveAnnotationScene scene;
    scene.setBackgroundImage(request.image);
    QVERIFY2(snapCoveAddDemoItems(scene, registry, &error), qPrintable(error));
    QJsonObject document;
    QVERIFY2(snapCoveSerializeAnnotationScene(scene, &document, &error), qPrintable(error));
    QVERIFY2(snapCoveWriteAnnotationSidecar(imagePath, document, &error), qPrintable(error));

    QVERIFY2(service.openEditorForFile(imagePath, &error), qPrintable(error));
    QCOMPARE(service.editorCount(), 1);
    service.closeAll();
    QCOMPARE(service.editorCount(), 0);

    QVERIFY(!service.openEditorForFile(directory.filePath(QStringLiteral("missing.png")), &error));
}

void TestAnnotation::actionsBarPlacesBelowSelection()
{
    const QRect selection(400, 300, 200, 150);
    const QRect screen(0, 0, 1920, 1080);
    const QSize bar(320, 40);

    const auto result = snapCovePlaceActionsBar(bar, selection, screen);
    QCOMPARE(result.placement, SnapCoveActionsBarPlacement::Below);
    QVERIFY(!result.flipped);
    QVERIFY(!result.clamped);
    QCOMPARE(result.rect.width(), bar.width());
    QCOMPARE(result.rect.height(), bar.height());
    QVERIFY(std::abs(result.rect.center().x() - selection.center().x()) <= 1);
    QVERIFY(result.rect.top() > selection.bottom());
    QVERIFY(!result.rect.intersects(selection));
}

void TestAnnotation::actionsBarFlipsWhenNoRoomBelow()
{
    const QRect screen(0, 0, 1920, 1080);
    const QRect selection(400, 1000, 200, 70);
    const QSize bar(320, 40);

    const auto result = snapCovePlaceActionsBar(bar, selection, screen);
    QCOMPARE(result.placement, SnapCoveActionsBarPlacement::Above);
    QVERIFY(result.flipped);
    QVERIFY(result.rect.bottom() < selection.top());
    QVERIFY(screen.contains(result.rect));
}

void TestAnnotation::actionsBarAvoidsLimitRect()
{
    const QRect screen(0, 0, 1920, 1080);
    const QRect selection(400, 300, 200, 150);
    const QSize bar(320, 40);
    const QRect limit = snapCovePlaceActionsBar(bar, selection, screen).rect;

    const auto result = snapCovePlaceActionsBar(bar, selection, screen, limit);
    QVERIFY(!result.rect.intersects(limit));
}

void TestAnnotation::actionsBarClampsIntoScreen()
{
    const QRect screen(0, 0, 1920, 1080);
    const QRect selection(0, 300, 40, 40);
    const QSize bar(320, 40);

    const auto result = snapCovePlaceActionsBar(bar, selection, screen);
    QVERIFY(screen.contains(result.rect));
    QVERIFY(result.rect.left() >= screen.left());

    const QRect narrow(0, 0, 300, 1080);
    const auto narrowResult = snapCovePlaceActionsBar(bar, selection, narrow);
    QVERIFY(narrowResult.clamped);
    QCOMPARE(narrowResult.rect.left(), narrow.left());
}

void TestAnnotation::actionsBarFollowsPrimaryRefRect()
{
    SnapCoveAnnotationToolBar bar(nullptr, nullptr, nullptr, true);
    bar.setSecondaryRefRect(QRect(0, 0, 1920, 1080));
    bar.showBar();
    QVERIFY(bar.isVisible());

    bar.setPrimaryRefRect(QRect(400, 300, 200, 150));
    QCoreApplication::processEvents();
    const QPoint firstPos = bar.pos();
    QVERIFY(bar.y() > 450);

    bar.setPrimaryRefRect(QRect(400, 500, 200, 150));
    QCoreApplication::processEvents();
    QVERIFY(bar.pos() != firstPos);
    QVERIFY(bar.y() > 650);
}

void TestAnnotation::actionsBarHideReasonsPreventFlicker()
{
    SnapCoveAnnotationToolBar bar(nullptr, nullptr, nullptr, true);
    bar.setSecondaryRefRect(QRect(0, 0, 1920, 1080));
    bar.setPrimaryRefRect(QRect(400, 300, 200, 150));

    QVERIFY(!bar.isBarShown());
    QVERIFY(!bar.isVisible());

    bar.showBar();
    QVERIFY(bar.isBarShown());

    bar.hideBar(QStringLiteral("dragging"));
    bar.hideBar(QStringLiteral("modal"));
    QVERIFY(!bar.isBarShown());
    QCOMPARE(bar.hideReasons().size(), 2);

    bar.showBar(QStringLiteral("dragging"));
    QVERIFY(!bar.isBarShown());

    bar.showBar(QStringLiteral("modal"));
    QVERIFY(bar.isBarShown());
}

void TestAnnotation::actionsBarDragDetachesAutoFollow()
{
    SnapCoveAnnotationToolBar bar(nullptr, nullptr, nullptr, true);
    bar.setSecondaryRefRect(QRect(0, 0, 1920, 1080));
    bar.setPrimaryRefRect(QRect(400, 300, 200, 150));
    bar.showBar();
    QVERIFY(!bar.isArrangeManual());

    const QPoint autoPos = bar.pos();
    bar.setPrimaryRefRect(QRect(400, 500, 200, 150));
    QCoreApplication::processEvents();
    QVERIFY(bar.pos() != autoPos);

    const QPoint pressLocal(bar.width() - 3, 2);
    const QPoint pressGlobal = bar.mapToGlobal(pressLocal);
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(pressLocal), QPointF(pressGlobal),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&bar, &press);
    QVERIFY(!bar.isArrangeManual());

    const QPoint movedGlobal = pressGlobal + QPoint(40, 25);
    QMouseEvent move(QEvent::MouseMove, QPointF(pressLocal + QPoint(40, 25)), QPointF(movedGlobal),
                     Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&bar, &move);
    QVERIFY(bar.isArrangeManual());
    QCOMPARE(bar.pos(), movedGlobal - pressLocal);

    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(pressLocal + QPoint(40, 25)),
                        QPointF(movedGlobal), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(&bar, &release);

    const QPoint manualPos = bar.pos();
    bar.setPrimaryRefRect(QRect(1200, 800, 200, 150));
    QCoreApplication::processEvents();
    QCOMPARE(bar.pos(), manualPos);

    QMouseEvent doubleClick(QEvent::MouseButtonDblClick, QPointF(pressLocal),
                            QPointF(bar.mapToGlobal(pressLocal)), Qt::LeftButton, Qt::LeftButton,
                            Qt::NoModifier);
    QApplication::sendEvent(&bar, &doubleClick);
    QVERIFY(!bar.isArrangeManual());
    QVERIFY(bar.pos() != manualPos);
}

void TestAnnotation::actionsBarDoesNotStealKeyboardFocus()
{
    SnapCoveAnnotationToolBar bar(nullptr, nullptr, nullptr, true);
    int toolbarButtonCount = 0;
    for (QToolButton* button : bar.findChildren<QToolButton*>())
    {
        if (button->window() != &bar)
        {
            continue;
        }
        ++toolbarButtonCount;
        QCOMPARE(button->focusPolicy(), Qt::NoFocus);
    }
    QVERIFY(toolbarButtonCount > 0);
}

void TestAnnotation::captureChromeLayeringKeepsToolbarOnTop()
{
    SnapCoveChromeLayer layer = SnapCoveChromeLayer::Content;

    QWidget mask;
    mask.setObjectName(QStringLiteral("snapCoveOverlayWindow"));
    QVERIFY(snapCoveChromeLayerFor(&mask, &layer));
    QCOMPARE(layer, SnapCoveChromeLayer::Mask);

    QWidget editor(nullptr, Qt::Tool | Qt::FramelessWindowHint);
    editor.setProperty("snapCoveCaptureChrome", true);
    QVERIFY(snapCoveChromeLayerFor(&editor, &layer));
    QCOMPARE(layer, SnapCoveChromeLayer::Content);

    SnapCoveAnnotationToolBar bar(nullptr, nullptr, nullptr, true);
    QCOMPARE(bar.objectName(), QStringLiteral("snapCoveInlineToolBar"));
    QVERIFY(snapCoveChromeLayerFor(&bar, &layer));
    QCOMPARE(layer, SnapCoveChromeLayer::Toolbar);

    QWidget stylePopup(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    stylePopup.setObjectName(QStringLiteral("snapCoveInlineStylePopup"));
    QVERIFY(snapCoveChromeLayerFor(&stylePopup, &layer));
    QCOMPARE(layer, SnapCoveChromeLayer::StylePopup);

    QWidget popup(nullptr, Qt::Popup);
    QVERIFY(snapCoveChromeLayerFor(&popup, &layer));
    QCOMPARE(layer, SnapCoveChromeLayer::Popup);

    QWidget plainTool(nullptr, Qt::Tool | Qt::FramelessWindowHint);
    plainTool.setObjectName(QStringLiteral("plainToolWindow"));
    QVERIFY(!snapCoveChromeLayerFor(&plainTool, &layer));

    QMenu toolMenu;
    QVERIFY(snapCoveChromeLayerFor(&toolMenu, &layer));
    QCOMPARE(layer, SnapCoveChromeLayer::Popup);

    QVERIFY(static_cast<int>(SnapCoveChromeLayer::Mask) <
            static_cast<int>(SnapCoveChromeLayer::Content));
    QVERIFY(static_cast<int>(SnapCoveChromeLayer::Content) <
            static_cast<int>(SnapCoveChromeLayer::Toolbar));
    QVERIFY(static_cast<int>(SnapCoveChromeLayer::Toolbar) <
            static_cast<int>(SnapCoveChromeLayer::StylePopup));
    QVERIFY(static_cast<int>(SnapCoveChromeLayer::StylePopup) <
            static_cast<int>(SnapCoveChromeLayer::Popup));

    bar.setSecondaryRefRect(QRect(0, 0, 1920, 1080));
    bar.setPrimaryRefRect(QRect(400, 300, 200, 150));
    bar.showBar();
    QVERIFY(bar.isVisible());

    const QPoint local = bar.rect().center();
    const QPoint global = bar.mapToGlobal(local);
    QEvent enter(QEvent::Enter);
    QApplication::sendEvent(&bar, &enter);
    QMouseEvent move(QEvent::MouseMove, QPointF(local), QPointF(global), Qt::NoButton, Qt::NoButton,
                     Qt::NoModifier);
    QApplication::sendEvent(&bar, &move);
    QCoreApplication::processEvents();
    QVERIFY(bar.isVisible());
    QVERIFY(bar.isBarShown());
}

void TestAnnotation::inlineToolTipSurvivesHoverInsideToolBar()
{
    SnapCoveToolTip::install();

    SnapCoveAnnotationToolBar bar(nullptr, nullptr, nullptr, true);
    bar.setSecondaryRefRect(QRect(0, 0, 1920, 1080));
    bar.setPrimaryRefRect(QRect(400, 300, 200, 150));
    bar.showBar();
    QVERIFY(bar.isVisible());
    QCoreApplication::processEvents();

    QToolButton* button = nullptr;
    for (QToolButton* candidate : bar.findChildren<QToolButton*>())
    {
        if (candidate->window() == &bar && !candidate->toolTip().isEmpty())
        {
            button = candidate;
            break;
        }
    }
    QVERIFY(button);

    const QPoint buttonCenter = button->rect().center();
    const QPoint buttonGlobal = button->mapToGlobal(buttonCenter);
    QHelpEvent toolTipEvent(QEvent::ToolTip, buttonCenter, buttonGlobal);
    QApplication::sendEvent(button, &toolTipEvent);

    const auto findTip = []() -> QWidget*
    {
        for (QWidget* widget : QApplication::topLevelWidgets())
        {
            if (widget && widget->objectName() == QStringLiteral("snapCoveTipLabel") &&
                widget->isVisible())
            {
                return widget;
            }
        }
        return nullptr;
    };
    QPointer<QWidget> tip;
    QTRY_VERIFY_WITH_TIMEOUT((tip = findTip()) != nullptr, 2000);

    QCursor::setPos(buttonGlobal);
    QEvent leave(QEvent::Leave);
    QApplication::sendEvent(button, &leave);
    QApplication::sendEvent(&bar, &leave);
    QCoreApplication::processEvents();
    QTest::qWait(20);
    QVERIFY(tip);
    QVERIFY(tip->isVisible());

    QCursor::setPos(bar.mapToGlobal(QPoint(-200, -200)));
    QEvent hostLeave(QEvent::Leave);
    QApplication::sendEvent(&bar, &hostLeave);
    QTRY_VERIFY_WITH_TIMEOUT(!tip || !tip->isVisible(), 2000);
}

void TestAnnotation::annotationPropertyPanelKeepsDynamicToolTips()
{
    SnapCoveAnnotationPropertyPanel panel(nullptr, nullptr, true);
    const QStringList toolIds{QStringLiteral("snapcove.annotation.rect"),
                              QStringLiteral("snapcove.annotation.ellipse")};

    const auto verifyButtons = [&panel](const QStringList& expectedIds)
    {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        int found = 0;
        for (QToolButton* button : panel.findChildren<QToolButton*>())
        {
            const QString toolId = button->property("snapCoveShapeToolId").toString();
            if (!expectedIds.contains(toolId))
            {
                continue;
            }
            ++found;
            QVERIFY2(button->testAttribute(Qt::WA_AlwaysShowToolTips),
                     qPrintable(QStringLiteral("形状按钮未继承悬停提示属性: %1").arg(toolId)));
            QVERIFY(!button->toolTip().isEmpty());
        }
        QCOMPARE(found, expectedIds.size());
    };

    panel.setShapeTools(toolIds.first(), toolIds);
    verifyButtons(toolIds);

    panel.setShapeTools(toolIds.last(), toolIds);
    verifyButtons(toolIds);
}

void TestAnnotation::compactShapeButtonsStayUnique()
{
    SnapCoveAnnotationPropertyPanel panel(nullptr, nullptr, true);
    const QStringList shapeIds{QStringLiteral("snapcove.annotation.rect"),
                               QStringLiteral("snapcove.annotation.ellipse")};

    for (int iteration = 0; iteration < 4; ++iteration)
    {
        panel.setShapeTools(shapeIds.at(iteration % 2), shapeIds);
    }

    QVector<QToolButton*> shapeButtons;
    for (QToolButton* button : panel.findChildren<QToolButton*>())
    {
        if (shapeIds.contains(button->property("snapCoveShapeToolId").toString()))
        {
            shapeButtons.append(button);
        }
    }
    QCOMPARE(shapeButtons.size(), shapeIds.size());

    QSet<QString> ids;
    int checkedCount = 0;
    for (QToolButton* button : shapeButtons)
    {
        ids.insert(button->property("snapCoveShapeToolId").toString());
        QVERIFY(!button->isHidden());
        if (button->isChecked())
        {
            ++checkedCount;
        }
    }
    QCOMPARE(ids.size(), shapeIds.size());
    QCOMPARE(checkedCount, 1);

    panel.setShapeTools(QString(), {});
    for (QToolButton* button : shapeButtons)
    {
        QVERIFY(button->isHidden());
    }
}

void TestAnnotation::comboPopupAnchorsBelowAndLimitsRows()
{
    SnapCoveAnnotationPropertyPanel panel(nullptr, nullptr, true);
    SnapCoveAnnotationStyle style;
    panel.setContext(style, SnapCoveAnnotationStyleFont, false);
    panel.move(20, 20);
    panel.show();
    QCoreApplication::processEvents();

    QFontComboBox* fontCombo = panel.findChild<QFontComboBox*>();
    QVERIFY(fontCombo);
    QVERIFY(fontCombo->count() > 0);
    fontCombo->setCurrentIndex(fontCombo->count() - 1);
    fontCombo->showPopup();

    QPointer<QWidget> popup;
    QTRY_VERIFY_WITH_TIMEOUT(
        (popup = [&]() -> QWidget*
         {
             for (QWidget* widget : QApplication::topLevelWidgets())
             {
                 if (widget && widget->objectName() == QStringLiteral("snapCoveComboPopup") &&
                     widget->isVisible())
                 {
                     return widget;
                 }
             }
             return nullptr;
         }()) != nullptr,
        2000);

    const QRect comboGlobal(fontCombo->mapToGlobal(QPoint(0, 0)), fontCombo->size());
    QVERIFY(popup->mapToGlobal(QPoint(0, 0)).y() >= comboGlobal.bottom());

    auto* list = popup->findChild<QListView*>();
    QVERIFY(list);
    const int expectedRows = std::min(8, fontCombo->count());
    QVERIFY(list->height() <= expectedRows * 30 + 1);
    QVERIFY(popup->height() <= expectedRows * 30 + 48);

    fontCombo->hidePopup();
    panel.hide();
}

void TestAnnotation::shotHistoryNavigatesWithConfiguredKeys()
{
    QTemporaryDir historyDir;
    QVERIFY(historyDir.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(historyDir.path(), &error), qPrintable(error));

    const QImage olderImage = snapCoveTestBackground(320, 200);
    const QImage newerImage = snapCoveTestBackground(360, 220);
    QVERIFY(history.addRecord(olderImage, QStringLiteral("region"), QString(), &error) > 0);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY(history.addRecord(newerImage, QStringLiteral("region"), QString(), &error) > 0);
    QVERIFY2(error.isEmpty(), qPrintable(error));

    SnapCoveAnnotationRegistry registry;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveEditorService service(&registry, nullptr, nullptr, nullptr, &history);

    SnapCoveEditorRequest request;
    request.image = snapCoveTestBackground(400, 300);
    request.sourceId = QStringLiteral("region");
    request.allowShotHistoryBrowse = true;
    request.shotHistoryCount = 10;
    request.shotHistoryPrevKey = QKeySequence(QStringLiteral("["));
    request.shotHistoryNextKey = QKeySequence(QStringLiteral("]"));

    QVERIFY2(service.openEditor(request, &error), qPrintable(error));

    SnapCoveEditorWindow* editor = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
    }
    QVERIFY(editor);
    QTest::qWait(30);

    auto* view = editor->findChild<SnapCoveAnnotationView*>();
    QVERIFY(view);
    auto* scene = qobject_cast<SnapCoveAnnotationScene*>(view->scene());
    QVERIFY(scene);

    QCOMPARE(editor->focusWidget(), view);

    QTest::keyClick(view, Qt::Key_BracketLeft);
    QTest::qWait(30);
    QCOMPARE(scene->backgroundImage().size(), newerImage.size());

    QTest::keyClick(view, Qt::Key_BracketRight);
    QTest::qWait(30);
    QCOMPARE(scene->backgroundImage().size(), QSize(400, 300));

    QShortcut* prevShortcut =
        editor->findChild<QShortcut*>(QStringLiteral("snapCoveShotPrevShortcut"));
    QShortcut* nextShortcut =
        editor->findChild<QShortcut*>(QStringLiteral("snapCoveShotNextShortcut"));
    QVERIFY(prevShortcut);
    QVERIFY(nextShortcut);
    QCOMPARE(prevShortcut->key(), QKeySequence(QStringLiteral("[")));
    QCOMPARE(nextShortcut->key(), QKeySequence(QStringLiteral("]")));
    QCOMPARE(prevShortcut->context(), Qt::WindowShortcut);
    QCOMPARE(nextShortcut->context(), Qt::WindowShortcut);
    QVERIFY(prevShortcut->isEnabled());
    QVERIFY(nextShortcut->isEnabled());

    QPushButton* focusButton = editor->findChild<QPushButton*>();
    QVERIFY(focusButton);
    focusButton->setFocus(Qt::OtherFocusReason);
    QCOMPARE(editor->focusWidget(), focusButton);
    QVERIFY(prevShortcut->isEnabled());
    QVERIFY(QMetaObject::invokeMethod(prevShortcut, "activated", Qt::DirectConnection));
    QTest::qWait(30);
    QCOMPARE(scene->backgroundImage().size(), newerImage.size());

    QVERIFY(QMetaObject::invokeMethod(nextShortcut, "activated", Qt::DirectConnection));
    QTest::qWait(30);
    QCOMPARE(scene->backgroundImage().size(), QSize(400, 300));

    auto* input = new QLineEdit(editor);
    input->show();
    input->setFocus(Qt::OtherFocusReason);
    QCOMPARE(editor->focusWidget(), input);
    QTest::qWait(30);
    QVERIFY(!prevShortcut->isEnabled());
    QVERIFY(!nextShortcut->isEnabled());
    QTest::keyClick(input, Qt::Key_Period);
    QTest::qWait(30);
    QCOMPARE(scene->backgroundImage().size(), QSize(400, 300));
    QCOMPARE(input->text(), QStringLiteral("."));
}

void TestAnnotation::inlineToolbarShotHistoryShortcutsWork()
{
    QTemporaryDir historyDir;
    QVERIFY(historyDir.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(historyDir.path(), &error), qPrintable(error));
    QVERIFY(history.addRecord(snapCoveTestBackground(320, 200), QStringLiteral("region"), QString(),
                              &error) > 0);
    QVERIFY2(history.addRecord(snapCoveTestBackground(360, 220), QStringLiteral("region"),
                               QString(), &error) > 0,
             qPrintable(error));

    SnapCoveAnnotationRegistry registry;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));
    SnapCoveEditorService service(&registry, nullptr, nullptr, nullptr, &history);

    SnapCoveEditorRequest request;
    request.image = snapCoveTestBackground(400, 300);
    request.sourceId = QStringLiteral("region");
    request.inlineMode = true;
    request.inlineGeometryDip = QRect(100, 100, 400, 300);
    request.screenDpr = 1.0;
    request.allowShotHistoryBrowse = true;
    request.shotHistoryCount = 10;
    request.shotHistoryPrevKey = QKeySequence(QStringLiteral("["));
    request.shotHistoryNextKey = QKeySequence(QStringLiteral("]"));
    QVERIFY2(service.openEditor(request, &error), qPrintable(error));

    SnapCoveEditorWindow* editor = nullptr;
    SnapCoveAnnotationToolBar* toolBar = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
        else if (auto* barCandidate = qobject_cast<SnapCoveAnnotationToolBar*>(widget))
        {
            toolBar = barCandidate;
        }
    }
    QVERIFY(editor);
    QVERIFY(toolBar);
    QTest::qWait(30);

    auto* prevShortcut = toolBar->findChild<QShortcut*>(QStringLiteral("snapCoveShotPrevShortcut"));
    auto* nextShortcut = toolBar->findChild<QShortcut*>(QStringLiteral("snapCoveShotNextShortcut"));
    QVERIFY(prevShortcut);
    QVERIFY(nextShortcut);
    QCOMPARE(prevShortcut->context(), Qt::WindowShortcut);
    QCOMPARE(nextShortcut->context(), Qt::WindowShortcut);

    auto* view = editor->findChild<SnapCoveAnnotationView*>();
    QVERIFY(view);
    auto* scene = qobject_cast<SnapCoveAnnotationScene*>(view->scene());
    QVERIFY(scene);
    QCOMPARE(scene->backgroundImage().size(), QSize(400, 300));

    QVERIFY(QMetaObject::invokeMethod(prevShortcut, "activated", Qt::DirectConnection));
    QTest::qWait(30);
    QCOMPARE(scene->backgroundImage().size(), QSize(360, 220));

    QVERIFY(QMetaObject::invokeMethod(nextShortcut, "activated", Qt::DirectConnection));
    QTest::qWait(30);
    QCOMPARE(scene->backgroundImage().size(), QSize(400, 300));

    service.closeAll();
}

void TestAnnotation::shotHistoryShowsWholeDesktopRecord()
{
    QTemporaryDir historyDir;
    QVERIFY(historyDir.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(historyDir.path(), &error), qPrintable(error));

    SnapCoveHistorySnapshot snapshot;
    snapshot.desktopImage = snapCoveTestBackground(800, 600);
    snapshot.selectionRect = QRect(100, 80, 320, 240);
    QVERIFY(snapshot.isValid());
    QVERIFY2(history.addRecord(snapCoveTestBackground(320, 240), QStringLiteral("region"),
                               QString(), snapshot, &error) > 0,
             qPrintable(error));

    SnapCoveAnnotationRegistry registry;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveEditorService service(&registry, nullptr, nullptr, nullptr, &history);

    SnapCoveEditorRequest request;
    request.image = snapCoveTestBackground(400, 300);
    request.sourceId = QStringLiteral("region");
    request.allowShotHistoryBrowse = true;
    request.shotHistoryCount = 10;
    request.shotHistoryPrevKey = QKeySequence(QStringLiteral("["));
    request.shotHistoryNextKey = QKeySequence(QStringLiteral("]"));
    QVERIFY2(service.openEditor(request, &error), qPrintable(error));

    SnapCoveEditorWindow* editor = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
    }
    QVERIFY(editor);
    auto* view = editor->findChild<SnapCoveAnnotationView*>();
    QVERIFY(view);
    auto* scene = qobject_cast<SnapCoveAnnotationScene*>(view->scene());
    QVERIFY(scene);

    QVERIFY2(editor->navigateShotHistory(-1, &error), qPrintable(error));
    QCOMPARE(scene->backgroundImage().size(), QSize(800, 600));

    QVERIFY2(editor->navigateShotHistory(1, &error), qPrintable(error));
    QCOMPARE(scene->backgroundImage().size(), QSize(400, 300));
}

void TestAnnotation::shotHistoryDesktopRecordKeepsAnnotationsAndExportsSelection()
{
    QTemporaryDir historyDir;
    QVERIFY(historyDir.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(historyDir.path(), &error), qPrintable(error));

    QImage desktop(800, 600, QImage::Format_ARGB32_Premultiplied);
    desktop.fill(QColor(10, 20, 30));
    const QRect selection(100, 80, 320, 240);
    QImage crop = desktop.copy(selection);

    QJsonObject document;
    document.insert(QStringLiteral("version"), SNAPCOVE_ANNOTATION_DOCUMENT_VERSION);
    QJsonObject canvas;
    canvas.insert(QStringLiteral("width"), 320);
    canvas.insert(QStringLiteral("height"), 240);
    document.insert(QStringLiteral("canvas"), canvas);
    QJsonArray geometry;
    geometry.append(10.0);
    geometry.append(20.0);
    geometry.append(30.0);
    geometry.append(40.0);
    QJsonObject item;
    item.insert(QStringLiteral("type"), QStringLiteral("snapcove.annotation.rect"));
    item.insert(QStringLiteral("z"), 1.0);
    item.insert(QStringLiteral("geometry"), geometry);
    item.insert(QStringLiteral("style"), QJsonObject());
    QJsonArray items;
    items.append(item);
    document.insert(QStringLiteral("items"), items);
    const QString annotationJson =
        QString::fromUtf8(QJsonDocument(document).toJson(QJsonDocument::Compact));

    SnapCoveHistorySnapshot snapshot;
    snapshot.desktopImage = desktop;
    snapshot.selectionRect = selection;
    QVERIFY(snapshot.isValid());
    const qint64 recordId =
        history.addRecord(crop, QStringLiteral("region"), annotationJson, snapshot, &error);
    QVERIFY2(recordId > 0, qPrintable(error));

    const QString cropPath = history.records({}, 1, 0, &error).first().imagePath;
    QVERIFY(!cropPath.isEmpty());
    QVERIFY(QFile::remove(cropPath));

    SnapCoveAnnotationRegistry registry;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveFakeOutputService output;
    SnapCoveEditorService service(&registry, &output, nullptr, nullptr, &history);

    SnapCoveEditorRequest request;
    request.image = snapCoveTestBackground(400, 300);
    request.sourceId = QStringLiteral("region");
    request.allowShotHistoryBrowse = true;
    request.shotHistoryCount = 10;
    request.shotHistoryPrevKey = QKeySequence(QStringLiteral("["));
    request.shotHistoryNextKey = QKeySequence(QStringLiteral("]"));
    QVERIFY2(service.openEditor(request, &error), qPrintable(error));

    SnapCoveEditorWindow* editor = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
    }
    QVERIFY(editor);
    auto* view = editor->findChild<SnapCoveAnnotationView*>();
    QVERIFY(view);
    auto* scene = qobject_cast<SnapCoveAnnotationScene*>(view->scene());
    QVERIFY(scene);

    QVERIFY2(editor->navigateShotHistory(-1, &error), qPrintable(error));
    QCOMPARE(scene->backgroundImage().size(), QSize(800, 600));
    QCOMPARE(scene->annotationItems().size(), 1);
    QCOMPARE(scene->annotationItems().first()->geometryRect(), QRectF(110.0, 100.0, 30.0, 40.0));

    QVERIFY2(editor->navigateShotHistory(1, &error), qPrintable(error));
    QVERIFY2(editor->navigateShotHistory(-1, &error), qPrintable(error));
    QCOMPARE(scene->annotationItems().first()->geometryRect(), QRectF(110.0, 100.0, 30.0, 40.0));

    auto* copyButton = editor->findChild<QPushButton*>(QStringLiteral("snapCoveCopyButton"));
    QVERIFY(copyButton);
    copyButton->click();

    QCOMPARE(output.copied.size(), QSize(320, 240));
    QCOMPARE(output.copied.pixelColor(160, 120), QColor(10, 20, 30));
    QCOMPARE(output.copied.pixelColor(0, 0), QColor(10, 20, 30));
    QCOMPARE(output.copied.pixelColor(319, 239), QColor(10, 20, 30));

    const QVector<SnapCoveHistoryRecord> records = history.records({}, 1, 0, &error);
    QCOMPARE(records.size(), 1);
    QCOMPARE(records.first().id, recordId);
    QCOMPARE(records.first().imageSize, QSize(320, 240));
    QCOMPARE(QImage(records.first().imagePath).size(), QSize(320, 240));

    const QJsonDocument saved = QJsonDocument::fromJson(history.annotationJson(recordId).toUtf8());
    QVERIFY(saved.isObject());
    const QJsonArray savedItems = saved.object().value(QStringLiteral("items")).toArray();
    QCOMPARE(savedItems.size(), 1);
    const QJsonArray savedGeometry =
        savedItems.first().toObject().value(QStringLiteral("geometry")).toArray();
    QCOMPARE(savedGeometry.size(), 4);
    QCOMPARE(savedGeometry.at(0).toDouble(), 10.0);
    QCOMPARE(savedGeometry.at(1).toDouble(), 20.0);
    QCOMPARE(savedGeometry.at(2).toDouble(), 30.0);
    QCOMPARE(savedGeometry.at(3).toDouble(), 40.0);
}

void TestAnnotation::shotHistoryOpenLatestWithoutEditorShowsDesktop()
{
    QTemporaryDir historyDir;
    QVERIFY(historyDir.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(historyDir.path(), &error), qPrintable(error));

    QImage desktop(800, 600, QImage::Format_ARGB32_Premultiplied);
    desktop.fill(QColor(18, 52, 86));
    SnapCoveHistorySnapshot snapshot;
    snapshot.desktopImage = desktop;
    snapshot.selectionRect = QRect(120, 90, 300, 220);
    const qint64 recordId =
        history.addRecord(desktop.copy(snapshot.selectionRect), QStringLiteral("region"), QString(),
                          snapshot, &error);
    QVERIFY2(recordId > 0, qPrintable(error));
    QVERIFY(QFile::remove(history.records({}, 1, 0, &error).first().imagePath));

    SnapCoveAnnotationRegistry registry;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));
    SnapCoveEditorService service(&registry, nullptr, nullptr, nullptr, &history);

    QVERIFY2(service.navigateShotHistory(-1, &error), qPrintable(error));

    SnapCoveEditorWindow* editor = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
    }
    QVERIFY(editor);
    auto* view = editor->findChild<SnapCoveAnnotationView*>();
    QVERIFY(view);
    auto* scene = qobject_cast<SnapCoveAnnotationScene*>(view->scene());
    QVERIFY(scene);
    QCOMPARE(scene->backgroundImage().size(), desktop.size());
    QVERIFY(scene->annotationItems().isEmpty());

    service.closeAll();
}

void TestAnnotation::editorHistoryStoresRawBackgroundWithAnnotationSidecar()
{
    QTemporaryDir historyDir;
    QVERIFY(historyDir.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(historyDir.path(), &error), qPrintable(error));

    SnapCoveAnnotationRegistry registry;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));
    SnapCoveFakeOutputService output;
    SnapCoveEditorService service(&registry, &output, nullptr, nullptr, &history);

    QImage background(200, 120, QImage::Format_ARGB32_Premultiplied);
    background.fill(QColor(10, 20, 30));
    SnapCoveEditorRequest request;
    request.image = background;
    request.sourceId = QStringLiteral("region");
    QVERIFY2(service.openEditor(request, &error), qPrintable(error));

    SnapCoveEditorWindow* editor = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
    }
    QVERIFY(editor);
    auto* view = editor->findChild<SnapCoveAnnotationView*>();
    QVERIFY(view);
    auto* scene = qobject_cast<SnapCoveAnnotationScene*>(view->scene());
    QVERIFY(scene);

    std::unique_ptr<SnapCoveAnnotationToolInterface> tool =
        registry.createTool(QStringLiteral("snapcove.annotation.rect"));
    QVERIFY(tool);
    std::unique_ptr<SnapCoveAnnotationItem> item = tool->createItem(tool->defaultStyle());
    QVERIFY(item);
    SnapCoveAnnotationStyle style = tool->defaultStyle();
    style.strokeColor = QColor(255, 0, 0);
    style.fillColor = QColor(255, 0, 0, 180);
    style.opacity = 1.0;
    item->setStyle(style);
    item->setGeometryRect(QRectF(20.0, 20.0, 60.0, 40.0));
    scene->addAnnotationItem(item.release());

    auto* copyButton = editor->findChild<QPushButton*>(QStringLiteral("snapCoveCopyButton"));
    QVERIFY(copyButton);
    copyButton->click();
    QVERIFY(!output.copied.isNull());

    const QVector<SnapCoveHistoryRecord> records = history.records({}, 1, 0, &error);
    QCOMPARE(records.size(), 1);
    const QImage stored(records.first().imagePath);
    QCOMPARE(stored.size(), background.size());
    QCOMPARE(stored.pixelColor(40, 40), QColor(10, 20, 30));
    QVERIFY(!history.annotationJson(records.first().id).isEmpty());
}

void TestAnnotation::inlineEditorOpensWholeDesktopHistoryRecord()
{
    QTemporaryDir historyDir;
    QVERIFY(historyDir.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(historyDir.path(), &error), qPrintable(error));

    QImage desktop(800, 600, QImage::Format_ARGB32_Premultiplied);
    desktop.fill(QColor(35, 70, 105));
    const QRect selection(100, 80, 320, 240);
    SnapCoveHistorySnapshot snapshot;
    snapshot.desktopImage = desktop;
    snapshot.selectionRect = selection;
    const qint64 recordId = history.addRecord(desktop.copy(selection), QStringLiteral("region"),
                                              QString(), snapshot, &error);
    QVERIFY2(recordId > 0, qPrintable(error));

    SnapCoveAnnotationRegistry registry;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));
    SnapCoveEditorService service(&registry, nullptr, nullptr, nullptr, &history);

    SnapCoveEditorRequest request;
    request.image = desktop.copy(selection);
    request.sourceId = QStringLiteral("history");
    request.inlineMode = true;
    request.inlineGeometryDip = selection;
    request.screenDpr = 1.0;
    request.desktopImage = desktop;
    request.desktopGeometryPhysical = QRect(QPoint(0, 0), desktop.size());
    request.selectionPhysical = selection;
    request.historyRecordId = recordId;
    request.allowShotHistoryBrowse = true;
    request.shotHistoryCount = 10;
    QVERIFY2(service.openEditor(request, &error), qPrintable(error));

    SnapCoveEditorWindow* editor = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
    }
    QVERIFY(editor);
    auto* view = editor->findChild<SnapCoveAnnotationView*>();
    QVERIFY(view);
    auto* scene = qobject_cast<SnapCoveAnnotationScene*>(view->scene());
    QVERIFY(scene);

    QCOMPARE(scene->backgroundImage().size(), desktop.size());
    QVERIFY(editor->width() > selection.width() || editor->height() > selection.height());

    service.closeAll();
}

void TestAnnotation::inlineEditorOpensOverSelection()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveEditorService service(&registry, nullptr, nullptr, nullptr);

    SnapCoveEditorRequest request;
    request.image = snapCoveTestBackground(400, 300);
    request.sourceId = QStringLiteral("region");
    request.inlineMode = true;
    request.inlineGeometryDip = QRect(100, 100, 400, 300);
    request.screenDpr = 1.0;
    bool closed = false;
    request.onClosed = [&closed] { closed = true; };

    QVERIFY2(service.openEditor(request, &error), qPrintable(error));
    QCOMPARE(service.editorCount(), 1);

    SnapCoveEditorWindow* editor = nullptr;
    SnapCoveAnnotationToolBar* toolBar = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* editorCandidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = editorCandidate;
        }
        else if (auto* barCandidate = qobject_cast<SnapCoveAnnotationToolBar*>(widget))
        {
            toolBar = barCandidate;
        }
    }
    QVERIFY(editor);
    QVERIFY(toolBar);
    QVERIFY(toolBar->isInlineMode());
    QVERIFY(toolBar->isVisible());
    QCOMPARE(editor->geometry(), request.inlineGeometryDip);
    QVERIFY(toolBar->y() >= request.inlineGeometryDip.bottom());
    QVERIFY(toolBar->width() > 0);

    int buttonCount = 0;
    for (QToolButton* button : toolBar->findChildren<QToolButton*>())
    {
        if (!button->property("snapCoveBarButton").toBool())
        {
            continue;
        }
        ++buttonCount;
        QVERIFY2(!button->toolTip().isEmpty(),
                 qPrintable(QStringLiteral("按钮缺少悬停提示: %1")
                                .arg(button->property("snapCoveToolId").toString())));
    }
    QCOMPARE(buttonCount, 22);
    QToolButton* inlineTranslate = toolBar->findChild<QToolButton*>(QStringLiteral("snapCoveTranslateButton"));
    QVERIFY(inlineTranslate);
    QVERIFY(inlineTranslate->isVisibleTo(toolBar));
    QToolButton* arrowButton = nullptr;
    for (QToolButton* button : toolBar->findChildren<QToolButton*>())
    {
        if (button->property("snapCoveToolId").toString() ==
            QStringLiteral("snapcove.annotation.arrow"))
        {
            arrowButton = button;
            break;
        }
    }
    QVERIFY(arrowButton);
    QVERIFY(arrowButton->isVisibleTo(toolBar));
    bool selectChecked = false;
    for (QToolButton* button : toolBar->findChildren<QToolButton*>())
    {
        if (button->isCheckable() && button->property("snapCoveToolId").toString().isEmpty() &&
            button->isChecked())
        {
            selectChecked = true;
            break;
        }
    }
    QVERIFY(selectChecked);
    QVERIFY(toolBar->testAttribute(Qt::WA_AlwaysShowToolTips));
    QVERIFY(toolBar->stylePanel());
    QVERIFY(!toolBar->isStylePanelVisible());
    if (qEnvironmentVariableIsSet("SNAPCOVE_DUMP_PREVIEW"))
    {
        const QString output = QDir(QCoreApplication::applicationDirPath())
                                   .filePath(QStringLiteral("toolbar_preview.png"));
        QVERIFY2(toolBar->grab().save(output), qPrintable(output));
    }

    const QImage cornerShot = toolBar->grab().toImage();
    QVERIFY(cornerShot.pixelColor(0, 0).alpha() == 0);
    QVERIFY(cornerShot.pixelColor(cornerShot.width() - 1, 0).alpha() == 0);
    QVERIFY(cornerShot.pixelColor(cornerShot.width() / 2, cornerShot.height() / 2).alpha() > 0);

    const QPalette originalPalette = QApplication::palette();
    QPalette darkPalette = originalPalette;
    darkPalette.setColor(QPalette::Window, QColor(30, 31, 34));
    darkPalette.setColor(QPalette::ButtonText, QColor(230, 230, 230));
    QApplication::setPalette(darkPalette);
    QApplication::processEvents();
    const QImage darkShot = toolBar->grab().toImage();
    const QColor darkPixel = darkShot.pixelColor(3, darkShot.height() / 2);

    QPalette lightPalette = originalPalette;
    lightPalette.setColor(QPalette::Window, QColor(244, 245, 247));
    lightPalette.setColor(QPalette::ButtonText, QColor(31, 35, 40));
    QApplication::setPalette(lightPalette);
    QApplication::processEvents();
    const QImage lightShot = toolBar->grab().toImage();
    const QColor lightPixel = lightShot.pixelColor(3, lightShot.height() / 2);

    QVERIFY2(lightPixel.lightness() > darkPixel.lightness() + 80,
             qPrintable(QStringLiteral("工具栏未跟随主题：暗色 %1 / 浅色 %2")
                            .arg(darkPixel.lightness())
                            .arg(lightPixel.lightness())));
    QApplication::setPalette(originalPalette);
    QApplication::processEvents();

    QVERIFY(!toolBar->isActiveWindow());
    QVERIFY(toolBar->testAttribute(Qt::WA_AlwaysShowToolTips));
    QToolButton* penButton = nullptr;
    for (QToolButton* button : toolBar->findChildren<QToolButton*>())
    {
        if (button->property("snapCoveToolId").toString() ==
            QStringLiteral("snapcove.annotation.pen"))
        {
            penButton = button;
            break;
        }
    }
    QVERIFY(penButton);
    QVERIFY(!penButton->toolTip().isEmpty());
    const QPoint buttonCenter = penButton->rect().center();
    QHelpEvent toolTipEvent(QEvent::ToolTip, buttonCenter, penButton->mapToGlobal(buttonCenter));
    QApplication::sendEvent(penButton, &toolTipEvent);
    QTRY_VERIFY_WITH_TIMEOUT(QToolTip::isVisible(), 2000);
    QCOMPARE(QToolTip::text(), penButton->toolTip());
    QToolTip::hideText();
    QApplication::processEvents();

    penButton->click();
    QApplication::processEvents();
    toolBar->setStylePanelVisible(true);
    QVERIFY(toolBar->isStylePanelVisible());
    QVERIFY(toolBar->stylePanel()->isEnabled());
    toolBar->stylePanel()->window()->grab().save(
        QDir::currentPath() + QStringLiteral("/snapcove_inline_style_panel_preview.png"));
    toolBar->setStylePanelVisible(false);
    QVERIFY(!toolBar->isStylePanelVisible());

    QToolButton* rectButton = nullptr;
    for (QToolButton* button : toolBar->findChildren<QToolButton*>())
    {
        if (button->property("snapCoveToolId").toString() ==
            QStringLiteral("snapcove.annotation.rect"))
        {
            rectButton = button;
            break;
        }
    }
    QVERIFY(rectButton);
    rectButton->click();
    QApplication::processEvents();
    toolBar->setStylePanelVisible(true);
    QVERIFY(toolBar->isStylePanelVisible());
    auto* strokeStyleCombo =
        toolBar->stylePanel()->findChild<QComboBox*>(QStringLiteral("snapCoveStrokeStyleCombo"));
    QVERIFY(strokeStyleCombo);
    QVERIFY(strokeStyleCombo->isVisibleTo(toolBar->stylePanel()->window()));
    QCOMPARE(strokeStyleCombo->count(), 5);
    toolBar->setStylePanelVisible(false);

    arrowButton->click();
    QApplication::processEvents();
    toolBar->setStylePanelVisible(true);
    QVERIFY(toolBar->isStylePanelVisible());
    auto* arrowStyleCombo =
        toolBar->stylePanel()->findChild<QComboBox*>(QStringLiteral("snapCoveArrowStyleCombo"));
    QVERIFY(arrowStyleCombo);
    QVERIFY(arrowStyleCombo->isVisibleTo(toolBar->stylePanel()->window()));
    QCOMPARE(arrowStyleCombo->count(), 9);
    QVERIFY(!strokeStyleCombo->isVisibleTo(toolBar->stylePanel()->window()));
    toolBar->setStylePanelVisible(false);

    QCOMPARE(toolBar->currentShapeToolId(), QStringLiteral("snapcove.annotation.rect"));
    QVERIFY(toolBar->metaObject()->indexOfSignal("copyAndCloseRequested()") >= 0);
    toolBar->grab().save(QDir::currentPath() + QStringLiteral("/snapcove_toolbar_preview.png"));
    darkShot.save(QDir::currentPath() + QStringLiteral("/snapcove_toolbar_dark_preview.png"));
    lightShot.save(QDir::currentPath() + QStringLiteral("/snapcove_toolbar_light_preview.png"));

    QSignalSpy toolSpy(toolBar, &SnapCoveAnnotationToolBar::toolSelected);
    QAction* lineAction = nullptr;
    QAction* arrowAction = nullptr;
    QAction* polylineAction = nullptr;
    for (QMenu* menu : toolBar->findChildren<QMenu*>())
    {
        for (QAction* action : menu->actions())
        {
            const QString toolId = action->property("snapCoveToolId").toString();
            if (toolId == QStringLiteral("snapcove.annotation.line"))
            {
                lineAction = action;
            }
            else if (toolId == QStringLiteral("snapcove.annotation.arrow"))
            {
                arrowAction = action;
            }
            else if (toolId == QStringLiteral("snapcove.annotation.polyline"))
            {
                polylineAction = action;
            }
        }
    }
    QVERIFY(arrowAction);
    QVERIFY(lineAction);
    QVERIFY(polylineAction);
    QCOMPARE(arrowButton->property("snapCoveToolId").toString(),
             QStringLiteral("snapcove.annotation.arrow"));

    lineAction->trigger();
    QApplication::processEvents();
    QCOMPARE(arrowButton->property("snapCoveToolId").toString(),
             QStringLiteral("snapcove.annotation.line"));
    QCOMPARE(arrowButton->toolTip(), lineAction->text());
    QVERIFY(!toolSpy.isEmpty());
    QCOMPARE(toolSpy.last().at(0).toString(), QStringLiteral("snapcove.annotation.line"));
    QCOMPARE(toolBar->currentShapeToolId(), QStringLiteral("snapcove.annotation.rect"));
    QVERIFY(arrowAction->isCheckable());
    QVERIFY(!arrowAction->isChecked());
    QVERIFY(lineAction->isChecked());

    polylineAction->trigger();
    QApplication::processEvents();
    QCOMPARE(arrowButton->property("snapCoveToolId").toString(),
             QStringLiteral("snapcove.annotation.polyline"));
    QCOMPARE(arrowButton->toolTip(), polylineAction->text());
    QCOMPARE(toolSpy.last().at(0).toString(), QStringLiteral("snapcove.annotation.polyline"));
    QVERIFY(polylineAction->isChecked());
    QVERIFY(!lineAction->isChecked());
    QVERIFY(!arrowAction->isChecked());

    arrowAction->trigger();
    QApplication::processEvents();
    QCOMPARE(arrowButton->property("snapCoveToolId").toString(),
             QStringLiteral("snapcove.annotation.arrow"));
    QVERIFY(arrowAction->isChecked());
    QVERIFY(!lineAction->isChecked());
    QVERIFY(!polylineAction->isChecked());

    service.closeAll();
    QCOMPARE(service.editorCount(), 0);
    QVERIFY(closed);
}

void TestAnnotation::moreMenuProvidesTranslation()
{
    SnapCoveAnnotationToolBar bar(nullptr, nullptr, nullptr, true);
    QMenu* moreMenu = bar.findChild<QMenu*>(QStringLiteral("snapCoveMoreMenu"));
    QVERIFY(moreMenu);
    QVERIFY(!moreMenu->actions().isEmpty());

    QAction* translateAction = moreMenu->actions().constFirst();
    QVERIFY(translateAction);
    QVERIFY(!translateAction->isSeparator());
    QCOMPARE(translateAction->objectName(), QStringLiteral("snapCoveTranslateAction"));
    QCOMPARE(translateAction->text(), QStringLiteral("翻译"));
    QVERIFY(!translateAction->icon().isNull());

    QAction* deleteAction = bar.findChild<QAction*>(QStringLiteral("snapCoveDeleteAction"));
    QVERIFY(deleteAction);
    QCOMPARE(deleteAction->text(), QStringLiteral("删除"));
    QVERIFY(moreMenu->actions().contains(deleteAction));
    QVERIFY(moreMenu->actions().indexOf(translateAction) <
            moreMenu->actions().indexOf(deleteAction));

    QSignalSpy translateSpy(&bar, &SnapCoveAnnotationToolBar::translateRequested);
    translateAction->trigger();
    QCOMPARE(translateSpy.size(), 1);
}

void TestAnnotation::fullToolbarProvidesTranslationButton()
{
    SnapCoveAnnotationToolBar bar(nullptr, nullptr, nullptr, false);
    QToolButton* button =
        bar.findChild<QToolButton*>(QStringLiteral("snapCoveTranslateButton"));
    QVERIFY(button);
    QVERIFY(button->isVisibleTo(&bar));
    QSignalSpy translateSpy(&bar, &SnapCoveAnnotationToolBar::translateRequested);
    button->click();
    QCOMPARE(translateSpy.size(), 1);
}

void TestAnnotation::editorMoreTranslatePublishesImageRequest()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveFakeOutputService output;
    SnapCoveEventBus events;
    QString publishedTopic;
    QVariantMap publishedPayload;
    const int subscription =
        events.subscribe(QStringLiteral("snapcove.translate.image.requested"),
                         [&](const SnapCoveEvent& event)
                         {
                             publishedTopic = event.topic;
                             publishedPayload = event.payload;
                         });
    SnapCoveEditorService service(&registry, &output, nullptr, nullptr, nullptr, &events);

    const QImage background = snapCoveTestBackground(320, 200);
    SnapCoveEditorRequest request;
    request.image = background;
    request.sourceId = QStringLiteral("region");
    request.inlineMode = true;
    request.inlineGeometryDip = QRect(100, 100, 320, 200);
    request.screenDpr = 1.0;
    QVERIFY2(service.openEditor(request, &error), qPrintable(error));

    SnapCoveEditorWindow* editor = nullptr;
    SnapCoveAnnotationToolBar* toolBar = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
        else if (auto* bar = qobject_cast<SnapCoveAnnotationToolBar*>(widget))
        {
            toolBar = bar;
        }
    }
    QVERIFY(editor);
    QVERIFY(toolBar);
    QAction* translateAction =
        toolBar->findChild<QAction*>(QStringLiteral("snapCoveTranslateAction"));
    QVERIFY(translateAction);

    translateAction->trigger();
    QApplication::processEvents();

    QCOMPARE(publishedTopic, QStringLiteral("snapcove.translate.image.requested"));
    QCOMPARE(publishedPayload.value(QStringLiteral("source")).toString(),
             QStringLiteral("editor"));
    const QImage image = publishedPayload.value(QStringLiteral("image")).value<QImage>();
    QVERIFY(!image.isNull());
    QCOMPARE(image.size(), background.size());
    QCOMPARE(image.pixelColor(60, 80), background.pixelColor(60, 80));
    QVERIFY(editor->isVisible());
    QCOMPARE(service.editorCount(), 1);

    events.unsubscribe(subscription);
    service.closeAll();
}

void TestAnnotation::editorTranslateInlineDisplaysResultOnCanvas()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveFakeOutputService output;
    SnapCoveEventBus events;
    QVariantMap publishedPayload;
    const int subscription =
        events.subscribe(QStringLiteral("snapcove.translate.image.requested"),
                         [&](const SnapCoveEvent& event)
                         { publishedPayload = event.payload; });
    SnapCoveEditorService service(&registry, &output, nullptr, nullptr, nullptr, &events);

    const QImage background = snapCoveTestBackground(320, 200);
    SnapCoveEditorRequest request;
    request.image = background;
    request.sourceId = QStringLiteral("region");
    request.inlineMode = true;
    request.inlineGeometryDip = QRect(100, 100, 320, 200);
    request.screenDpr = 1.0;
    QVERIFY2(service.openEditor(request, &error), qPrintable(error));

    SnapCoveEditorWindow* editor = nullptr;
    SnapCoveAnnotationToolBar* toolBar = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
        else if (auto* bar = qobject_cast<SnapCoveAnnotationToolBar*>(widget))
        {
            toolBar = bar;
        }
    }
    QVERIFY(editor);
    QVERIFY(toolBar);
    QAction* translateAction =
        toolBar->findChild<QAction*>(QStringLiteral("snapCoveTranslateAction"));
    QVERIFY(translateAction);

    translateAction->trigger();
    QCoreApplication::processEvents();

    QCOMPARE(publishedPayload.value(QStringLiteral("source")).toString(),
             QStringLiteral("editor"));
    QVERIFY(publishedPayload.value(QStringLiteral("inline")).toBool());
    const QString requestId = publishedPayload.value(QStringLiteral("requestId")).toString();
    QVERIFY(!requestId.isEmpty());
    QVERIFY(editor->isVisible());
    QVERIFY(!toolBar->isVisible());

    QImage translated(320, 200, QImage::Format_ARGB32_Premultiplied);
    translated.fill(QColor(12, 180, 96));
    translated.setPixelColor(40, 30, QColor(240, 40, 20));
    QVariantMap result;
    result.insert(QStringLiteral("requestId"), requestId);
    result.insert(QStringLiteral("ok"), true);
    result.insert(QStringLiteral("source"), QStringLiteral("editor"));
    result.insert(QStringLiteral("image"), QVariant::fromValue(translated));
    events.publish(snapCoveTranslateImageResultTopic(), result);
    QCoreApplication::processEvents();

    QVERIFY(editor->isVisible());
    QVERIFY(!toolBar->isVisible());
    auto* view = editor->findChild<SnapCoveAnnotationView*>();
    QVERIFY(view);
    auto* scene = qobject_cast<SnapCoveAnnotationScene*>(view->scene());
    QVERIFY(scene);
    QGraphicsPixmapItem* overlay = nullptr;
    for (QGraphicsItem* item : scene->items())
    {
        auto* pixmapItem = dynamic_cast<QGraphicsPixmapItem*>(item);
        if (pixmapItem && pixmapItem->zValue() > 1000.0)
        {
            overlay = pixmapItem;
            break;
        }
    }
    QVERIFY(overlay);
    const QImage overlayImage = overlay->pixmap().toImage();
    QCOMPARE(overlayImage.size(), translated.size());
    QCOMPARE(overlayImage.pixelColor(40, 30), translated.pixelColor(40, 30));
    QCOMPARE(overlayImage.pixelColor(120, 100), translated.pixelColor(120, 100));

    QVERIFY(QMetaObject::invokeMethod(toolBar, "copyRequested", Qt::DirectConnection));
    QCOMPARE(output.copied.size(), translated.size());
    QCOMPARE(output.copied.pixelColor(40, 30), translated.pixelColor(40, 30));
    QCOMPARE(output.copied.pixelColor(120, 100), translated.pixelColor(120, 100));

    events.unsubscribe(subscription);
    service.closeAll();
}

void TestAnnotation::editorTranslateInlineFailureRestoresToolbar()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveFakeOutputService output;
    SnapCoveEventBus events;
    QVariantMap publishedPayload;
    const int subscription =
        events.subscribe(QStringLiteral("snapcove.translate.image.requested"),
                         [&](const SnapCoveEvent& event)
                         { publishedPayload = event.payload; });
    SnapCoveEditorService service(&registry, &output, nullptr, nullptr, nullptr, &events);

    SnapCoveEditorRequest request;
    request.image = snapCoveTestBackground(320, 200);
    request.sourceId = QStringLiteral("region");
    request.inlineMode = true;
    request.inlineGeometryDip = QRect(100, 100, 320, 200);
    request.screenDpr = 1.0;
    QVERIFY2(service.openEditor(request, &error), qPrintable(error));

    SnapCoveEditorWindow* editor = nullptr;
    SnapCoveAnnotationToolBar* toolBar = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
        else if (auto* bar = qobject_cast<SnapCoveAnnotationToolBar*>(widget))
        {
            toolBar = bar;
        }
    }
    QVERIFY(editor);
    QVERIFY(toolBar);
    QAction* translateAction =
        toolBar->findChild<QAction*>(QStringLiteral("snapCoveTranslateAction"));
    QVERIFY(translateAction);

    translateAction->trigger();
    QCoreApplication::processEvents();

    const QString requestId = publishedPayload.value(QStringLiteral("requestId")).toString();
    QVERIFY(!requestId.isEmpty());
    QVERIFY(!toolBar->isVisible());

    QVariantMap result;
    result.insert(QStringLiteral("requestId"), requestId);
    result.insert(QStringLiteral("ok"), false);
    result.insert(QStringLiteral("source"), QStringLiteral("editor"));
    result.insert(QStringLiteral("error"), QStringLiteral("翻译服务连接失败"));
    events.publish(snapCoveTranslateImageResultTopic(), result);
    QCoreApplication::processEvents();

    QCOMPARE(output.lastToast, QStringLiteral("翻译服务连接失败"));
    QVERIFY(editor->isVisible());
    QVERIFY(toolBar->isVisible());
    QVERIFY(!toolBar->hideReasons().contains(QStringLiteral("translate")));
    QCOMPARE(service.editorCount(), 1);

    events.unsubscribe(subscription);
    service.closeAll();
}

void TestAnnotation::editorTranslateWithoutEventBusShowsToast()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveFakeOutputService output;
    SnapCoveEditorService service(&registry, &output, nullptr, nullptr);
    SnapCoveEditorRequest request;
    request.image = snapCoveTestBackground(240, 160);
    request.sourceId = QStringLiteral("region");
    request.inlineMode = true;
    request.inlineGeometryDip = QRect(100, 100, 240, 160);
    request.screenDpr = 1.0;
    QVERIFY2(service.openEditor(request, &error), qPrintable(error));

    SnapCoveEditorWindow* editor = nullptr;
    SnapCoveAnnotationToolBar* toolBar = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
        else if (auto* bar = qobject_cast<SnapCoveAnnotationToolBar*>(widget))
        {
            toolBar = bar;
        }
    }
    QVERIFY(editor);
    QVERIFY(toolBar);
    QAction* translateAction =
        toolBar->findChild<QAction*>(QStringLiteral("snapCoveTranslateAction"));
    QVERIFY(translateAction);

    translateAction->trigger();
    QCOMPARE(output.lastToast, QStringLiteral("翻译功能不可用"));
    QVERIFY(editor->isVisible());
    QCOMPARE(service.editorCount(), 1);
    service.closeAll();
}

void TestAnnotation::inlineLiveSelectionMovesAndWheels()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveEditorService service(&registry, nullptr, nullptr, nullptr);

    const QRect selection(100, 100, 200, 150);
    SnapCoveEditorRequest request;
    request.image = snapCoveTestBackground(400, 300).copy(selection);
    request.sourceId = QStringLiteral("region");
    request.inlineMode = true;
    request.inlineGeometryDip = selection;
    request.screenDpr = 1.0;
    request.liveSelection = true;
    request.desktopImage = snapCoveTestBackground(400, 300);
    request.desktopGeometryPhysical = QRect(0, 0, 400, 300);
    request.selectionPhysical = selection;
    request.selectionBoundsDip = QRect(0, 0, 400, 300);
    request.selectionBoundsPhysical = QRect(0, 0, 400, 300);

    SnapCoveScreenInfo screen;
    screen.id = QStringLiteral("test-screen");
    screen.name = QStringLiteral("test-screen");
    screen.geometryDip = QRect(0, 0, 400, 300);
    screen.geometryPx = QRect(0, 0, 400, 300);
    screen.dpr = 1.0;
    screen.isPrimary = true;
    request.screens = {screen};

    QPoint fakeCursor(200, 175);
    request.cursorPhysical = [&fakeCursor] { return fakeCursor; };

    int changeCount = 0;
    QRect lastDesired;
    request.inlineSelectionChangedPhysical =
        [&changeCount, &lastDesired](const QRect& desiredPhysical, QRect* appliedPhysical,
                                     QRect* appliedDip)
    {
        ++changeCount;
        lastDesired = desiredPhysical;
        if (appliedPhysical)
        {
            *appliedPhysical = desiredPhysical;
        }
        if (appliedDip)
        {
            *appliedDip = desiredPhysical;
        }
        return true;
    };

    QVERIFY2(service.openEditor(request, &error), qPrintable(error));
    SnapCoveEditorWindow* editor = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
    }
    QVERIFY(editor);
    SnapCoveAnnotationView* view = editor->findChild<SnapCoveAnnotationView*>();
    QVERIFY(view);
    QWidget* viewport = view->viewport();
    QVERIFY(viewport);
    QTRY_VERIFY(editor->isVisible());

    const QImage blankShot = editor->grab().toImage();
    const QColor blankPixel = blankShot.pixelColor(blankShot.rect().center());
    QVERIFY2(blankPixel.alpha() <= 1,
             qPrintable(QStringLiteral("内联画布中心不透明: alpha=%1").arg(blankPixel.alpha())));

    const QPoint center = viewport->rect().center();
    const QPoint startGlobal = viewport->mapToGlobal(center);
    const QPoint delta(20, 10);
    fakeCursor = selection.topLeft() + center;
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(center), QPointF(startGlobal),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &press);
    fakeCursor = selection.topLeft() + center + delta;
    QMouseEvent move(QEvent::MouseMove, QPointF(center + delta), QPointF(startGlobal + delta),
                     Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &move);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(center + delta),
                        QPointF(startGlobal + delta), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &release);

    QVERIFY(changeCount >= 1);
    QCOMPARE(lastDesired, selection.translated(delta));
    QCOMPARE(editor->geometry(), selection.translated(delta));

    const QPoint wheelPos = viewport->rect().center();
    QWheelEvent wheel(QPointF(wheelPos), QPointF(viewport->mapToGlobal(wheelPos)), QPoint(),
                      QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(viewport, &wheel);
    QCOMPARE(lastDesired, selection.translated(delta).adjusted(-8, -8, 8, 8));
    QVERIFY(lastDesired.width() > selection.width());
    QCOMPARE(view->zoom(), 1.0);

    service.closeAll();
    QCOMPARE(service.editorCount(), 0);
}

void TestAnnotation::inlineLiveSelectionDragsAcrossMixedDprScreens()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveEditorService service(&registry, nullptr, nullptr, nullptr);

    SnapCoveScreenInfo primary;
    primary.id = QStringLiteral("primary");
    primary.name = QStringLiteral("primary");
    primary.geometryPx = QRect(0, 0, 960, 540);
    primary.geometryDip = QRect(0, 0, 640, 360);
    primary.dpr = 1.5;
    primary.isPrimary = true;

    SnapCoveScreenInfo secondary;
    secondary.id = QStringLiteral("secondary");
    secondary.name = QStringLiteral("secondary");
    secondary.geometryPx = QRect(-640, 72, 640, 360);
    secondary.geometryDip = QRect(-640, 72, 512, 288);
    secondary.dpr = 1.25;

    const QRect selectionPhysical(50, 200, 150, 100);
    const QRect selectionDip(33, 133, 100, 67);

    SnapCoveEditorRequest request;
    request.image = snapCoveTestBackground(1600, 432).copy(selectionPhysical);
    request.sourceId = QStringLiteral("region");
    request.inlineMode = true;
    request.inlineGeometryDip = selectionDip;
    request.screenDpr = primary.dpr;
    request.liveSelection = true;
    request.desktopImage = snapCoveTestBackground(1600, 432);
    request.desktopGeometryPhysical = QRect(-640, 0, 1600, 432);
    request.selectionPhysical = selectionPhysical;
    request.selectionBoundsDip = QRect(-640, 0, 1280, 360);
    request.selectionBoundsPhysical = QRect(-640, 0, 1600, 432);
    request.screens = {primary, secondary};

    QPoint fakeCursor(125, 250);
    request.cursorPhysical = [&fakeCursor] { return fakeCursor; };

    QRect lastDesiredPhysical;
    request.inlineSelectionChangedPhysical = [&lastDesiredPhysical](const QRect& desiredPhysical,
                                                                    QRect* appliedPhysical,
                                                                    QRect* appliedDip)
    {
        lastDesiredPhysical = desiredPhysical;
        if (appliedPhysical)
        {
            *appliedPhysical = desiredPhysical;
        }
        if (appliedDip)
        {
            *appliedDip = QRect();
        }
        return true;
    };

    QVERIFY2(service.openEditor(request, &error), qPrintable(error));
    SnapCoveEditorWindow* editor = nullptr;
    SnapCoveAnnotationToolBar* toolBar = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
        else if (auto* barCandidate = qobject_cast<SnapCoveAnnotationToolBar*>(widget))
        {
            toolBar = barCandidate;
        }
    }
    QVERIFY(editor);
    QVERIFY(toolBar);
    SnapCoveAnnotationView* view = editor->findChild<SnapCoveAnnotationView*>();
    QVERIFY(view);
    QWidget* viewport = view->viewport();
    QVERIFY(viewport);
    QTRY_VERIFY(editor->isVisible());
    QCOMPARE(editor->geometry(), selectionDip);
    QVERIFY2(qAbs(view->zoom() - 1.0 / primary.dpr) < 0.01,
             qPrintable(QStringLiteral("初始缩放系数不对: %1").arg(view->zoom())));

    const QPoint center = viewport->rect().center();
    const QPoint startGlobal = viewport->mapToGlobal(center);
    const QPoint delta(-150, 0);
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(center), QPointF(startGlobal),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &press);
    fakeCursor += delta;
    QMouseEvent move(QEvent::MouseMove, QPointF(center + delta), QPointF(startGlobal + delta),
                     Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &move);

    const QRect expectedPhysical(-100, 200, 150, 100);
    QCOMPARE(lastDesiredPhysical, expectedPhysical);

    const QRect expectedPrimarySegment(0, 133, 33, 67);
    QCOMPARE(editor->geometry(), expectedPrimarySegment);

    QVector<QWidget*> extraSegments;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (widget->objectName() == QStringLiteral("snapCoveInlineSegment"))
        {
            extraSegments.append(widget);
        }
    }
    QCOMPARE(extraSegments.size(), 1);
    QCOMPARE(extraSegments.first()->geometry(), QRect(-208, 174, 80, 80));

    QVERIFY2(qAbs(view->zoom() - 1.0 / primary.dpr) < 0.01,
             qPrintable(QStringLiteral("主屏片段缩放系数不对: %1").arg(view->zoom())));
    SnapCoveAnnotationView* extraView = extraSegments.first()->findChild<SnapCoveAnnotationView*>();
    QVERIFY(extraView);
    QVERIFY2(qAbs(extraView->zoom() - 1.0 / secondary.dpr) < 0.01,
             qPrintable(QStringLiteral("副屏片段缩放系数不对: %1").arg(extraView->zoom())));
    QCOMPARE(toolBar->primaryRefRect(), QRect(-208, 174, 120, 80));

    QWidget* extraWindow = extraSegments.first();
    fakeCursor = QPoint(125, 250);
    QMouseEvent moveBack(QEvent::MouseMove, QPointF(center), QPointF(startGlobal), Qt::NoButton,
                         Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &moveBack);
    QCOMPARE(lastDesiredPhysical, selectionPhysical);
    QCOMPARE(editor->geometry(), selectionDip);
    QVERIFY(extraWindow->isVisible());
    QCOMPARE(extraWindow->geometry(), QRect(-640, 72, 1, 1));

    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(center + delta),
                        QPointF(startGlobal + delta), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &release);

    service.closeAll();
    QCoreApplication::processEvents();
    QCOMPARE(service.editorCount(), 0);
}

void TestAnnotation::inlineEditorClosesWithAnnotations()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveEditorService service(&registry, nullptr, nullptr, nullptr);

    SnapCoveEditorRequest request;
    request.image = snapCoveTestBackground(400, 300);
    request.sourceId = QStringLiteral("region");
    request.inlineMode = true;
    request.inlineGeometryDip = QRect(100, 100, 400, 300);
    request.screenDpr = 1.0;

    QVERIFY2(service.openEditor(request, &error), qPrintable(error));
    SnapCoveEditorWindow* editor = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
    }
    QVERIFY(editor);
    SnapCoveAnnotationView* view = editor->findChild<SnapCoveAnnotationView*>();
    QVERIFY(view);
    QVERIFY(view->selectTool(QStringLiteral("snapcove.annotation.rect")));

    QWidget* viewport = view->viewport();
    const QPoint center = viewport->rect().center();
    const QPoint startGlobal = viewport->mapToGlobal(center);
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(center), QPointF(startGlobal),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &press);
    QMouseEvent move(QEvent::MouseMove, QPointF(center + QPoint(60, 40)),
                     QPointF(startGlobal + QPoint(60, 40)), Qt::NoButton, Qt::LeftButton,
                     Qt::NoModifier);
    QApplication::sendEvent(viewport, &move);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(center + QPoint(60, 40)),
                        QPointF(startGlobal + QPoint(60, 40)), Qt::LeftButton, Qt::NoButton,
                        Qt::NoModifier);
    QApplication::sendEvent(viewport, &release);
    QVERIFY(!view->selectedAnnotationItems().isEmpty());

    editor->closeWithoutPrompt();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QApplication::processEvents();
    QCOMPARE(service.editorCount(), 0);
}

void TestAnnotation::toolCursorMatchesSelectedTool()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveEditorService service(&registry, nullptr, nullptr, nullptr);

    SnapCoveEditorRequest request;
    request.image = snapCoveTestBackground(240, 160);
    request.sourceId = QStringLiteral("region");
    request.inlineMode = true;
    request.inlineGeometryDip = QRect(100, 100, 240, 160);
    request.screenDpr = 1.0;

    QVERIFY2(service.openEditor(request, &error), qPrintable(error));
    SnapCoveEditorWindow* editor = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
    }
    QVERIFY(editor);
    SnapCoveAnnotationView* view = editor->findChild<SnapCoveAnnotationView*>();
    QVERIFY(view);
    QWidget* viewport = view->viewport();
    QVERIFY(viewport);

    viewport->setCursor(Qt::SizeAllCursor);
    QVERIFY(view->selectTool(QStringLiteral("snapcove.annotation.rect")));
    QCOMPARE(viewport->cursor().shape(), Qt::CrossCursor);
    QCOMPARE(view->toolCursor().shape(), Qt::CrossCursor);

    QVERIFY(view->selectTool(QStringLiteral("snapcove.annotation.arrow")));
    QCOMPARE(viewport->cursor().shape(), Qt::CrossCursor);

    QVERIFY(view->selectTool(QStringLiteral("snapcove.annotation.text")));
    QCOMPARE(viewport->cursor().shape(), Qt::IBeamCursor);

    QVERIFY(view->selectTool(QStringLiteral("snapcove.annotation.pen")));
    QCOMPARE(viewport->cursor().shape(), Qt::BitmapCursor);

    QVERIFY(view->selectTool(QStringLiteral("snapcove.annotation.highlight")));
    QCOMPARE(viewport->cursor().shape(), Qt::BitmapCursor);

    viewport->setCursor(Qt::SizeAllCursor);
    view->applyToolCursor();
    QCOMPARE(viewport->cursor().shape(), Qt::BitmapCursor);

    QVERIFY(view->selectTool(QString()));
    QCOMPARE(viewport->cursor().shape(), Qt::ArrowCursor);

    editor->closeWithoutPrompt();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QApplication::processEvents();
    QCOMPARE(service.editorCount(), 0);
}

void TestAnnotation::pinEditCommitsInPlace()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveEditorService service(&registry, nullptr, nullptr, nullptr);

    const QImage background = snapCoveTestBackground(200, 120);
    SnapCoveEditorRequest request;
    request.image = background;
    request.sourceId = QStringLiteral("pin:test");
    request.inlineMode = true;
    request.inlineGeometryDip = QRect(100, 100, 216, 136);
    request.pinEditMode = true;
    request.pinEditMargin = 8;
    request.screenDpr = 1.0;

    bool finished = false;
    bool closed = false;
    QPoint movedDelta;
    QImage resultImage;
    QString resultJson;
    request.pinMoveBy = [&movedDelta](const QPoint& delta) { movedDelta += delta; };
    request.onFinished = [&](const SnapCoveEditorResult& result)
    {
        finished = true;
        resultImage = result.image;
        resultJson = result.annotationJson;
    };
    request.onClosed = [&closed] { closed = true; };

    QVERIFY2(service.openEditor(request, &error), qPrintable(error));
    QCOMPARE(service.editorCount(), 1);

    SnapCoveEditorWindow* editor = nullptr;
    SnapCoveAnnotationToolBar* toolBar = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* editorCandidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = editorCandidate;
        }
        else if (auto* barCandidate = qobject_cast<SnapCoveAnnotationToolBar*>(widget))
        {
            toolBar = barCandidate;
        }
    }
    QVERIFY(editor);
    QVERIFY(toolBar);
    QCOMPARE(editor->geometry(), request.inlineGeometryDip);

    QToolButton* doneButton = nullptr;
    bool hasScreenshotAction = false;
    for (QToolButton* button : toolBar->findChildren<QToolButton*>())
    {
        if (!button->property("snapCoveBarButton").toBool())
        {
            continue;
        }
        if (button->toolTip() == QStringLiteral("完成 (Esc)"))
        {
            doneButton = button;
        }
        if (button->toolTip() == QStringLiteral("保存图像") ||
            button->toolTip() == QStringLiteral("关闭") ||
            button->toolTip() == QStringLiteral("贴图"))
        {
            hasScreenshotAction = true;
        }
    }
    QVERIFY(doneButton);
    QVERIFY(!hasScreenshotAction);

    SnapCoveAnnotationView* view = editor->findChild<SnapCoveAnnotationView*>();
    QVERIFY(view);
    QVERIFY(view->selectTool(QStringLiteral("snapcove.annotation.rect")));
    QWidget* viewport = view->viewport();
    const QPoint center = viewport->rect().center();
    const QPoint startGlobal = viewport->mapToGlobal(center);
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(center), QPointF(startGlobal),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &press);
    QMouseEvent move(QEvent::MouseMove, QPointF(center + QPoint(40, 24)),
                     QPointF(startGlobal + QPoint(40, 24)), Qt::NoButton, Qt::LeftButton,
                     Qt::NoModifier);
    QApplication::sendEvent(viewport, &move);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(center + QPoint(40, 24)),
                        QPointF(startGlobal + QPoint(40, 24)), Qt::LeftButton, Qt::NoButton,
                        Qt::NoModifier);
    QApplication::sendEvent(viewport, &release);
    QVERIFY(!view->selectedAnnotationItems().isEmpty());

    QVERIFY(view->selectTool(QString()));
    const QPoint dragStart(5, 5);
    QVERIFY(!view->hasInteractiveItemAt(dragStart));
    const QPoint dragStartGlobal = viewport->mapToGlobal(dragStart);
    const QPoint editorStart = editor->pos();
    QMouseEvent dragPress(QEvent::MouseButtonPress, QPointF(dragStart), QPointF(dragStartGlobal),
                          Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(viewport, &dragPress);
    QMouseEvent dragMove(QEvent::MouseMove, QPointF(dragStart + QPoint(20, 10)),
                         QPointF(dragStartGlobal + QPoint(20, 10)), Qt::NoButton, Qt::LeftButton,
                         Qt::NoModifier);
    QApplication::sendEvent(viewport, &dragMove);
    QMouseEvent dragRelease(QEvent::MouseButtonRelease, QPointF(dragStart + QPoint(20, 10)),
                            QPointF(dragStartGlobal + QPoint(20, 10)), Qt::LeftButton, Qt::NoButton,
                            Qt::NoModifier);
    QApplication::sendEvent(viewport, &dragRelease);
    QCOMPARE(movedDelta, QPoint(20, 10));
    QCOMPARE(editor->pos(), editorStart + QPoint(20, 10));

    QCoreApplication::processEvents();
    const QRect contentDip = request.inlineGeometryDip.translated(20, 10).adjusted(
        request.pinEditMargin, request.pinEditMargin, -request.pinEditMargin,
        -request.pinEditMargin);
    QCOMPARE(toolBar->primaryRefRect(), contentDip);
    QVERIFY2(toolBar->geometry().intersects(contentDip.adjusted(-260, -120, 260, 120)),
             qPrintable(QStringLiteral("贴图工具栏没有跟随图片: 工具栏 %1,%2 内容区 %3,%4")
                            .arg(toolBar->x())
                            .arg(toolBar->y())
                            .arg(contentDip.x())
                            .arg(contentDip.y())));

    doneButton->click();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QApplication::processEvents();
    QVERIFY(finished);
    QCOMPARE(resultImage.size(), background.size());
    QVERIFY(!resultJson.isEmpty());
    QVERIFY(closed);
    QCOMPARE(service.editorCount(), 0);
}

void TestAnnotation::subRectSerializationShiftsItems()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveAnnotationScene scene;
    scene.setBackgroundImage(snapCoveTestBackground(400, 300));

    std::unique_ptr<SnapCoveAnnotationToolInterface> tool =
        registry.createTool(QStringLiteral("snapcove.annotation.rect"));
    QVERIFY(tool);
    std::unique_ptr<SnapCoveAnnotationItem> item = tool->createItem(tool->defaultStyle());
    QVERIFY(item);
    item->setGeometryRect(QRectF(120.0, 80.0, 50.0, 40.0));
    scene.addAnnotationItem(item.release());

    std::unique_ptr<SnapCoveAnnotationToolInterface> penTool =
        registry.createTool(QStringLiteral("snapcove.annotation.pen"));
    QVERIFY(penTool);
    std::unique_ptr<SnapCoveAnnotationItem> pen = penTool->createItem(penTool->defaultStyle());
    QVERIFY(pen);
    penTool->appendPoint(*pen, QPointF(150.0, 90.0));
    penTool->appendPoint(*pen, QPointF(220.0, 140.0));
    scene.addAnnotationItem(pen.release());

    const QRectF source(100.0, 50.0, 200.0, 150.0);
    QJsonObject document;
    QVERIFY2(snapCoveSerializeAnnotationScene(scene, &document, &error, source), qPrintable(error));
    const QJsonObject canvas = document.value(QStringLiteral("canvas")).toObject();
    QCOMPARE(canvas.value(QStringLiteral("width")).toInt(), 200);
    QCOMPARE(canvas.value(QStringLiteral("height")).toInt(), 150);
    const QJsonArray items = document.value(QStringLiteral("items")).toArray();
    QCOMPARE(items.size(), 2);
    QJsonObject rectObject;
    QJsonObject penObject;
    for (const QJsonValue& value : items)
    {
        const QJsonObject object = value.toObject();
        if (object.contains(QStringLiteral("geometry")))
        {
            rectObject = object;
        }
        if (object.contains(QStringLiteral("points")))
        {
            penObject = object;
        }
    }
    QVERIFY(!rectObject.isEmpty());
    const QJsonArray geometry = rectObject.value(QStringLiteral("geometry")).toArray();
    QCOMPARE(geometry.size(), 4);
    QCOMPARE(geometry.at(0).toDouble(), 20.0);
    QCOMPARE(geometry.at(1).toDouble(), 30.0);
    QCOMPARE(geometry.at(2).toDouble(), 50.0);
    QCOMPARE(geometry.at(3).toDouble(), 40.0);

    QVERIFY(!penObject.isEmpty());
    const QJsonArray points = penObject.value(QStringLiteral("points")).toArray();
    QCOMPARE(points.size(), 2);
    const QJsonArray firstPoint = points.at(0).toArray();
    QCOMPARE(firstPoint.at(0).toDouble(), 50.0);
    QCOMPARE(firstPoint.at(1).toDouble(), 40.0);

    const QImage rendered = scene.renderImage(source);
    QVERIFY(!rendered.isNull());
    QCOMPARE(rendered.size(), QSize(200, 150));
}

void TestAnnotation::brushPixelateToolsPaintAlongPath()
{
    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    const QImage background = snapCoveTestBackground(320, 200);
    const auto verifyBrush =
        [&](const QString& suffix, const QString& expectedTypeId, const QString& expectedMode)
    {
        auto tool = registry.createTool(QStringLiteral("snapcove.annotation.") + suffix);
        QVERIFY2(tool != nullptr, qPrintable(suffix));
        QVERIFY(tool->descriptor().interaction == SnapCoveAnnotationToolInteraction::Freehand);

        SnapCoveAnnotationStyle style = tool->defaultStyle();
        style.strokeWidth = 36.0;
        style.mosaicBlockSize = 12;
        style.blurRadius = 12;
        auto item = tool->createItem(style);
        QVERIFY(item != nullptr);
        item->setBackgroundImage(background);
        tool->appendPoint(*item, QPointF(70.0, 100.0));
        tool->appendPoint(*item, QPointF(150.0, 100.0));
        tool->appendPoint(*item, QPointF(240.0, 100.0));
        item->setPreviewMode(false);

        QImage canvas = background;
        QPainter painter(&canvas);
        item->paint(&painter, nullptr, nullptr);
        painter.end();

        QCOMPARE(item->typeId(), expectedTypeId);
        QCOMPARE(item->toJson().value(QStringLiteral("mode")).toString(), expectedMode);
        QVERIFY2(canvas.pixelColor(150, 100) != background.pixelColor(150, 100),
                 qPrintable(suffix + QStringLiteral(" did not paint along path")));
        QCOMPARE(canvas.pixelColor(300, 20), background.pixelColor(300, 20));
    };

    verifyBrush(QStringLiteral("pathMosaic"), QStringLiteral("snapcove.annotation.pathMosaic"),
                QStringLiteral("pathMosaic"));
    verifyBrush(QStringLiteral("brushBlur"), QStringLiteral("snapcove.annotation.brushBlur"),
                QStringLiteral("brushBlur"));
}

void TestAnnotation::goldenRender()
{
    if (!QFontDatabase::families().contains(QStringLiteral("Microsoft YaHei UI")))
    {
        QFontDatabase::addApplicationFont(
            QDir(QStringLiteral("C:/Windows/Fonts")).filePath(QStringLiteral("msyh.ttc")));
    }

    SnapCoveAnnotationRegistry registry;
    QString error;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));

    SnapCoveAnnotationScene scene;
    scene.setBackgroundImage(snapCoveTestBackground());
    QVERIFY2(snapCoveAddDemoItems(scene, registry, &error), qPrintable(error));

    const QImage actual = scene.renderImage();
    QVERIFY(!actual.isNull());

    const QString directory = snapCoveGoldenDirectory();
    const QString goldenPath = QDir(directory).filePath(QStringLiteral("annotation_basic.png"));
    const bool update = qEnvironmentVariableIntValue("SNAPCOVE_UPDATE_GOLDEN") == 1;
    if (update || !QFileInfo::exists(goldenPath))
    {
        QVERIFY(QDir().mkpath(directory));
        QVERIFY2(actual.save(goldenPath, "PNG"), qPrintable(goldenPath));
        if (!update)
        {
            QFAIL("金样图缺失，已生成新的基准；请检查后随代码提交。");
        }
        return;
    }

    const QImage expected(goldenPath);
    QVERIFY2(!expected.isNull(), qPrintable(goldenPath));
    QCOMPARE(expected.size(), actual.size());

    const QImage actualPixels = actual.convertToFormat(QImage::Format_ARGB32);
    const QImage expectedPixels = expected.convertToFormat(QImage::Format_ARGB32);

    const QRect textRegion(145, 145, 200, 45);
    const QRect numberRegion(300, 160, 40, 40);
    const auto isTextRegion = [&](int x, int y)
    { return textRegion.contains(x, y) || numberRegion.contains(x, y); };

    int maxDiff = 0;
    qint64 sumDiff = 0;
    qint64 comparedPixels = 0;
    for (int y = 0; y < actualPixels.height(); ++y)
    {
        const auto* actualLine = reinterpret_cast<const QRgb*>(actualPixels.constScanLine(y));
        const auto* expectedLine = reinterpret_cast<const QRgb*>(expectedPixels.constScanLine(y));
        for (int x = 0; x < actual.width(); ++x)
        {
            if (isTextRegion(x, y))
            {
                continue;
            }
            const QRgb a = actualLine[x];
            const QRgb b = expectedLine[x];
            const int diff = std::abs(qRed(a) - qRed(b)) + std::abs(qGreen(a) - qGreen(b)) +
                             std::abs(qBlue(a) - qBlue(b)) + std::abs(qAlpha(a) - qAlpha(b));
            sumDiff += diff;
            maxDiff = std::max(maxDiff, diff);
            ++comparedPixels;
        }
    }
    const double meanDiff = double(sumDiff) / (double(comparedPixels) * 4.0);
    QVERIFY2(maxDiff <= 32,
             qPrintable(QStringLiteral("单像素最大通道差 %1 超过阈值 32").arg(maxDiff)));
    QVERIFY2(meanDiff <= 2.0,
             qPrintable(QStringLiteral("平均通道差 %1 超过阈值 2.0").arg(meanDiff)));

    struct InkStats
    {
        int count = 0;
        QRect bounds;
    };
    const auto inkStats = [](const QImage& image, const QRect& region, bool light)
    {
        InkStats stats;
        const QRect area = region.intersected(image.rect());
        for (int y = area.top(); y <= area.bottom(); ++y)
        {
            const auto* line = reinterpret_cast<const QRgb*>(image.constScanLine(y));
            for (int x = area.left(); x <= area.right(); ++x)
            {
                const int gray = qGray(line[x]);
                const bool ink = light ? gray > 220 : gray < 100;
                if (!ink)
                {
                    continue;
                }
                ++stats.count;
                stats.bounds = stats.bounds.united(QRect(x, y, 1, 1));
            }
        }
        return stats;
    };

    const InkStats actualText = inkStats(actualPixels, textRegion, false);
    const InkStats expectedText = inkStats(expectedPixels, textRegion, false);
    QVERIFY2(actualText.count > 200 && expectedText.count > 200,
             qPrintable(QStringLiteral("文字区域墨迹过少 actual=%1 expected=%2")
                            .arg(actualText.count)
                            .arg(expectedText.count)));
    QVERIFY2(qAbs(actualText.count - expectedText.count) <= std::max(80, expectedText.count / 4),
             qPrintable(QStringLiteral("文字墨迹数量偏差过大 actual=%1 expected=%2")
                            .arg(actualText.count)
                            .arg(expectedText.count)));
    QVERIFY2(qAbs(actualText.bounds.left() - expectedText.bounds.left()) <= 4 &&
                 qAbs(actualText.bounds.top() - expectedText.bounds.top()) <= 4 &&
                 qAbs(actualText.bounds.width() - expectedText.bounds.width()) <= 16 &&
                 qAbs(actualText.bounds.height() - expectedText.bounds.height()) <= 6,
             qPrintable(QStringLiteral("文字包围盒偏移过大 actual=%1,%2 %3x%4 expected=%5,%6 %7x%8")
                            .arg(actualText.bounds.left())
                            .arg(actualText.bounds.top())
                            .arg(actualText.bounds.width())
                            .arg(actualText.bounds.height())
                            .arg(expectedText.bounds.left())
                            .arg(expectedText.bounds.top())
                            .arg(expectedText.bounds.width())
                            .arg(expectedText.bounds.height())));

    const InkStats actualNumber = inkStats(actualPixels, numberRegion, true);
    const InkStats expectedNumber = inkStats(expectedPixels, numberRegion, true);
    QVERIFY2(actualNumber.count > 10 && expectedNumber.count > 10,
             qPrintable(QStringLiteral("序号文字缺失 actual=%1 expected=%2")
                            .arg(actualNumber.count)
                            .arg(expectedNumber.count)));
    QVERIFY2(qAbs(actualNumber.count - expectedNumber.count) <=
                 std::max(20, expectedNumber.count / 3),
             qPrintable(QStringLiteral("序号文字墨迹数量偏差过大 actual=%1 expected=%2")
                            .arg(actualNumber.count)
                            .arg(expectedNumber.count)));
}

void TestAnnotation::shotHistoryTargetRecordIdFollowsGlobalOrderWithBoundaries()
{
    const QVector<qint64> ids = {30, 20, 10};
    QCOMPARE(snapCoveShotHistoryTargetRecordId(ids, 0, -1), qint64(30));
    QCOMPARE(snapCoveShotHistoryTargetRecordId(ids, 0, 1), qint64(0));
    QCOMPARE(snapCoveShotHistoryTargetRecordId(ids, 30, -1), qint64(20));
    QCOMPARE(snapCoveShotHistoryTargetRecordId(ids, 30, 1), qint64(0));
    QCOMPARE(snapCoveShotHistoryTargetRecordId(ids, 20, -1), qint64(10));
    QCOMPARE(snapCoveShotHistoryTargetRecordId(ids, 20, 1), qint64(30));
    QCOMPARE(snapCoveShotHistoryTargetRecordId(ids, 10, -1), qint64(0));
    QCOMPARE(snapCoveShotHistoryTargetRecordId(ids, 10, 1), qint64(20));
    QCOMPARE(snapCoveShotHistoryTargetRecordId(ids, 99, -1), qint64(0));
    QCOMPARE(snapCoveShotHistoryTargetRecordId({}, 20, -1), qint64(0));
    QCOMPARE(snapCoveShotHistoryTargetRecordId(ids, 20, 0), qint64(0));
}

void TestAnnotation::shotHistoryKeyHintUsesConfiguredKeys()
{
    QCOMPARE(snapCoveShotHistoryKeyHint(QKeySequence(QStringLiteral("[")),
                                        QKeySequence(QStringLiteral("]"))),
             QStringLiteral("[ / ]"));
    QCOMPARE(snapCoveShotHistoryKeyHint(QKeySequence(QStringLiteral("Up")),
                                        QKeySequence(QStringLiteral("Down"))),
             QStringLiteral("Up / Down"));
    QCOMPARE(snapCoveShotHistoryKeyHint(QKeySequence(QStringLiteral("[")), QKeySequence()),
             QStringLiteral("["));
    QCOMPARE(snapCoveShotHistoryKeyHint(QKeySequence(), QKeySequence()), QString());
}

void TestAnnotation::shotHistorySwitchCallbackUsesGlobalRecordOrder()
{
    QTemporaryDir historyDir;
    QVERIFY(historyDir.isValid());
    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(historyDir.path(), &error), qPrintable(error));
    const auto addShotRecord = [&](int width, int height)
    {
        QImage desktop(500, 400, QImage::Format_ARGB32_Premultiplied);
        desktop.fill(QColor(20, 40, 60));
        SnapCoveHistorySnapshot snapshot;
        snapshot.desktopImage = desktop;
        snapshot.selectionRect = QRect(10, 10, width, height);
        return history.addRecord(desktop.copy(snapshot.selectionRect), QStringLiteral("region"),
                                 QString(), snapshot, &error);
    };
    const qint64 oldestId = addShotRecord(300, 200);
    QVERIFY2(oldestId > 0, qPrintable(error));
    const qint64 middleId = addShotRecord(320, 220);
    QVERIFY2(middleId > 0, qPrintable(error));
    const qint64 newestId = addShotRecord(340, 240);
    QVERIFY2(newestId > 0, qPrintable(error));

    SnapCoveAnnotationRegistry registry;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));
    SnapCoveEditorService service(&registry, nullptr, nullptr, nullptr, &history);
    QVector<qint64> targets;
    const auto openWithBase = [&](qint64 baseId)
    {
        SnapCoveEditorRequest request;
        request.image = snapCoveTestBackground(400, 300);
        request.sourceId = QStringLiteral("region");
        request.allowShotHistoryBrowse = true;
        request.shotHistoryCount = 10;
        request.shotHistoryPrevKey = QKeySequence(QStringLiteral("["));
        request.shotHistoryNextKey = QKeySequence(QStringLiteral("]"));
        request.historyRecordId = baseId;
        request.shotHistorySwitchToOverlay = [&targets](qint64 recordId)
        {
            targets.append(recordId);
            return true;
        };
        return service.openEditor(request, &error);
    };

    QVERIFY2(openWithBase(newestId), qPrintable(error));
    SnapCoveEditorWindow* editor = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
    }
    QVERIFY(editor);
    QTest::qWait(30);
    auto* view = editor->findChild<SnapCoveAnnotationView*>();
    QVERIFY(view);
    QTest::keyClick(view, Qt::Key_BracketLeft);
    QTest::qWait(30);
    QCOMPARE(targets, QVector<qint64>({middleId}));
    service.closeAll();
    QCoreApplication::processEvents();

    const qint64 reopenedBase = targets.constLast();
    targets.clear();
    QVERIFY2(openWithBase(reopenedBase), qPrintable(error));
    editor = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
    }
    QVERIFY(editor);
    QTest::qWait(30);
    view = editor->findChild<SnapCoveAnnotationView*>();
    QVERIFY(view);
    QTest::keyClick(view, Qt::Key_BracketLeft);
    QTest::qWait(30);
    QTest::keyClick(view, Qt::Key_BracketRight);
    QTest::qWait(30);
    QCOMPARE(targets, QVector<qint64>({oldestId, newestId}));
    service.closeAll();
    QCoreApplication::processEvents();

    targets.clear();
    QVERIFY2(openWithBase(newestId), qPrintable(error));
    editor = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
    }
    QVERIFY(editor);
    QTest::qWait(30);
    view = editor->findChild<SnapCoveAnnotationView*>();
    QVERIFY(view);
    QTest::keyClick(view, Qt::Key_BracketRight);
    QTest::qWait(30);
    QCOMPARE(targets, QVector<qint64>({0}));
    service.closeAll();
    QCoreApplication::processEvents();
}

void TestAnnotation::shotHistoryBrowseRecordsFiltersAndCaps()
{
    QVector<SnapCoveHistoryRecord> records;
    SnapCoveHistoryRecord withDesktop;
    withDesktop.id = 1;
    withDesktop.desktopPath = QStringLiteral("desktop.png");
    withDesktop.selectionRect = QRect(0, 0, 10, 10);
    SnapCoveHistoryRecord imageOnly;
    imageOnly.id = 2;
    SnapCoveHistoryRecord secondDesktop;
    secondDesktop.id = 3;
    secondDesktop.desktopPath = QStringLiteral("desktop2.png");
    secondDesktop.selectionRect = QRect(1, 1, 5, 5);
    records = {imageOnly, withDesktop, secondDesktop};
    const QVector<SnapCoveHistoryRecord> filtered =
        snapCoveShotHistoryBrowseRecords(records, 10);
    QCOMPARE(filtered.size(), 2);
    QCOMPARE(filtered.at(0).id, qint64(1));
    QCOMPARE(filtered.at(1).id, qint64(3));
    QCOMPARE(snapCoveShotHistoryBrowseRecords(records, 1).size(), 1);
    QVERIFY(snapCoveShotHistoryBrowseRecords(records, 0).isEmpty());
}

void TestAnnotation::shotHistorySwitchUnknownCurrentShowsNoFallback()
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
    snapshot.selectionRect = QRect(10, 10, 100, 80);
    QVERIFY(history.addRecord(desktop.copy(snapshot.selectionRect), QStringLiteral("region"),
                              QString(), snapshot, &error) > 0);
    SnapCoveAnnotationRegistry registry;
    QVERIFY2(snapCoveRegisterBuiltinAnnotationTools(&registry, QStringLiteral("test."), &error),
             qPrintable(error));
    SnapCoveEditorService service(&registry, nullptr, nullptr, nullptr, &history);
    QVector<qint64> targets;
    SnapCoveEditorRequest request;
    request.image = snapCoveTestBackground(400, 300);
    request.sourceId = QStringLiteral("region");
    request.allowShotHistoryBrowse = true;
    request.shotHistoryCount = 10;
    request.shotHistoryPrevKey = QKeySequence(QStringLiteral("["));
    request.shotHistoryNextKey = QKeySequence(QStringLiteral("]"));
    request.historyRecordId = 999999;
    request.shotHistorySwitchToOverlay = [&targets](qint64 recordId)
    {
        targets.append(recordId);
        return true;
    };
    QVERIFY2(service.openEditor(request, &error), qPrintable(error));
    SnapCoveEditorWindow* editor = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* candidate = qobject_cast<SnapCoveEditorWindow*>(widget))
        {
            editor = candidate;
        }
    }
    QVERIFY(editor);
    QTest::qWait(30);
    auto* view = editor->findChild<SnapCoveAnnotationView*>();
    QVERIFY(view);
    QTest::keyClick(view, Qt::Key_BracketLeft);
    QTest::qWait(30);
    QVERIFY(targets.isEmpty());
    service.closeAll();
    QCoreApplication::processEvents();
}

QTEST_MAIN(TestAnnotation)

#include "test_annotation.moc"
