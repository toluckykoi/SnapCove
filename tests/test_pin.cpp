// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 贴图功能测试

#include <snapcove/SnapCovePinStore.h>
#include <snapcove/SnapCovePinWindow.h>

#include <QDir>
#include <QFile>
#include <QImage>
#include <QScreen>
#include <QTemporaryDir>
#include <QWindow>

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4701)
#endif
#include <QtTest>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

using namespace snapcove;

class TestPin : public QObject
{
    Q_OBJECT

  private slots:
    void storeRoundTrip();
    void storeSanitizesImagePath();
    void storeRejectsCorruptDocument();
    void windowState();
    void windowRendersContent();
    void windowMasksMarginWithoutCompositing();
    void windowExportsAdjustments();
    void windowSelectsOcrText();
    void windowClicksOcrWord();
    void windowMapsOcrTextWhenRotated();
    void windowKeepsPhysicalSizeAcrossScreens();
};

void TestPin::storeRoundTrip()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    SnapCovePinStore store(tempDir.filePath(QStringLiteral("pin")));

    SnapCovePinRecord record;
    record.id = SnapCovePinStore::newId();
    record.groupId = QStringLiteral("工作");
    record.geometryDip = QRect(120, 80, 640, 360);
    record.opacity = 0.65;
    record.rotation = 270;
    record.flipHorizontal = true;
    record.flipVertical = true;
    record.locked = true;
    record.mouseThrough = true;
    record.alwaysOnTop = false;
    record.visible = false;
    record.keepRatio = false;
    record.imageFile = QStringLiteral("base.png");
    record.displayFile = QStringLiteral("display.png");
    record.annotationJson = QStringLiteral("{\"items\":[{\"text\":\"中文标注\"}]}");
    record.ocrJson = QStringLiteral("{\"version\":1,\"lines\":[]}");
    record.createdAtMs = 1730000000123;
    record.kind = QStringLiteral("file");
    record.title = QStringLiteral("报告.pdf");
    record.sourceText = QStringLiteral("复制文本");
    record.filePath = QStringLiteral("C:/docs/报告.pdf");
    record.animationPath = QStringLiteral("C:/docs/动图.gif");
    record.grayscale = true;
    record.invert = true;
    record.brightness = 25;
    record.closedAtMs = 1730000000999;

    SnapCovePinDocument document;
    document.activeGroupId = QStringLiteral("工作");
    document.pins.append(record);
    document.closed.append(record);

    QString error;
    QVERIFY2(store.save(document, &error), qPrintable(error));
    QVERIFY(QFile::exists(QDir(store.dataDir()).filePath(QStringLiteral("pins.json"))));

    SnapCovePinDocument loaded;
    QVERIFY2(store.load(&loaded, &error), qPrintable(error));
    QCOMPARE(loaded.version, 1);
    QCOMPARE(loaded.activeGroupId, document.activeGroupId);
    QCOMPARE(loaded.pins.size(), 1);
    QCOMPARE(loaded.closed.size(), 1);

    const SnapCovePinRecord& value = loaded.pins.constFirst();
    QCOMPARE(value.id, record.id);
    QCOMPARE(value.groupId, record.groupId);
    QCOMPARE(value.geometryDip, record.geometryDip);
    QCOMPARE(value.opacity, record.opacity);
    QCOMPARE(value.rotation, record.rotation);
    QCOMPARE(value.flipHorizontal, record.flipHorizontal);
    QCOMPARE(value.flipVertical, record.flipVertical);
    QCOMPARE(value.locked, record.locked);
    QCOMPARE(value.mouseThrough, record.mouseThrough);
    QCOMPARE(value.alwaysOnTop, record.alwaysOnTop);
    QCOMPARE(value.visible, record.visible);
    QCOMPARE(value.keepRatio, record.keepRatio);
    QCOMPARE(value.imageFile, record.imageFile);
    QCOMPARE(value.displayFile, record.displayFile);
    QCOMPARE(value.annotationJson, record.annotationJson);
    QCOMPARE(value.ocrJson, record.ocrJson);
    QCOMPARE(value.createdAtMs, record.createdAtMs);
    QCOMPARE(value.kind, record.kind);
    QCOMPARE(value.title, record.title);
    QCOMPARE(value.sourceText, record.sourceText);
    QCOMPARE(value.filePath, record.filePath);
    QCOMPARE(value.animationPath, record.animationPath);
    QCOMPARE(value.grayscale, record.grayscale);
    QCOMPARE(value.invert, record.invert);
    QCOMPARE(value.brightness, record.brightness);
    QCOMPARE(value.closedAtMs, record.closedAtMs);
}

void TestPin::storeSanitizesImagePath()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    SnapCovePinStore store(tempDir.path());

    const QString escaped = store.absoluteImagePath(QStringLiteral("../../outside/base.png"));
    QCOMPARE(escaped, QDir(store.imagesDir()).filePath(QStringLiteral("base.png")));
    QVERIFY(!escaped.contains(QStringLiteral("..")));
    QCOMPARE(store.absoluteImagePath(QString()), QString());
    QCOMPARE(store.relativeImagePath(QDir(store.imagesDir()).filePath(QStringLiteral("x.png"))),
             QStringLiteral("x.png"));
}

void TestPin::storeRejectsCorruptDocument()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    SnapCovePinStore store(tempDir.path());
    QFile file(QDir(store.dataDir()).filePath(QStringLiteral("pins.json")));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("{ not json");
    file.close();

    SnapCovePinDocument document;
    QString error;
    QVERIFY(!store.load(&document, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(document.pins.isEmpty());
}

void TestPin::windowState()
{
    SnapCovePinWindow window(nullptr);
    QCOMPARE(SnapCovePinWindow::snapCoveFrameMargin(), 8);

    QImage base(32, 16, QImage::Format_ARGB32_Premultiplied);
    base.fill(Qt::red);
    window.snapCoveSetContent(base, base, QStringLiteral("{}"));
    QCOMPARE(window.snapCoveDisplayImage().size(), QSize(32, 16));
    QCOMPARE(window.snapCoveBaseImage().size(), QSize(32, 16));
    QCOMPARE(window.snapCoveAnnotationJson(), QStringLiteral("{}"));

    window.snapCoveSetRotation(450);
    QCOMPARE(window.snapCoveRotation(), 90);
    window.snapCoveSetRotation(-90);
    QCOMPARE(window.snapCoveRotation(), 270);
    window.snapCoveToggleFlipHorizontal();
    QVERIFY(window.snapCoveFlipHorizontal());
    window.snapCoveToggleFlipHorizontal();
    QVERIFY(!window.snapCoveFlipHorizontal());

    window.snapCoveSetLocked(true);
    QVERIFY(window.snapCoveLocked());
    window.snapCoveSetLocked(false);
    QVERIFY(!window.snapCoveLocked());

    window.snapCoveSetOpacityValue(0.5);
    QVERIFY(qAbs(window.snapCoveOpacity() - 0.5) < 0.01);
    window.snapCoveSetOpacityValue(0.01);
    QVERIFY(qAbs(window.snapCoveOpacity() - 0.1) < 0.01);

    window.snapCoveSetUserVisible(false);
    QVERIFY(!window.snapCoveUserVisible());
    window.snapCoveSetUserVisible(true);
    QVERIFY(window.snapCoveUserVisible());
}

void TestPin::windowRendersContent()
{
    SnapCovePinWindow window(nullptr);
    QImage base(64, 32, QImage::Format_ARGB32_Premultiplied);
    base.fill(QColor(0, 128, 255));
    window.snapCoveSetContent(base, base, QString());
    window.resize(64 + 2 * SnapCovePinWindow::snapCoveFrameMargin(),
                  32 + 2 * SnapCovePinWindow::snapCoveFrameMargin());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QTest::qWait(50);

    const QImage rendered = window.grab().toImage();
    const QPoint center = QPoint(rendered.width() / 2, rendered.height() / 2);
    const QColor color = rendered.pixelColor(center);
    QVERIFY2(color.alpha() > 250,
             qPrintable(QStringLiteral("中心像素 alpha 异常: %1").arg(color.alpha())));
    QVERIFY2(color.blue() > 200 && color.red() < 60,
             qPrintable(QStringLiteral("中心像素颜色异常: %1").arg(color.name())));

    const QColor corner = rendered.pixelColor(0, 0);
    QVERIFY2(corner.alpha() < 100,
             qPrintable(QStringLiteral("角落 alpha 异常: %1").arg(corner.alpha())));
}

void TestPin::windowMasksMarginWithoutCompositing()
{
    struct CompositingGuard
    {
        CompositingGuard()
        {
            SnapCovePinWindow::snapCoveSetCompositingAvailable(false);
        }
        ~CompositingGuard()
        {
            SnapCovePinWindow::snapCoveSetCompositingAvailable(true);
        }
    } guard;

    SnapCovePinWindow window(nullptr);
    const int margin = SnapCovePinWindow::snapCoveFrameMargin();
    window.resize(64 + 2 * margin, 32 + 2 * margin);
    window.show();
    QCoreApplication::processEvents();

    const QRegion mask = window.mask();
    QVERIFY2(!mask.isEmpty(), "无合成器时贴图窗口必须设置 mask");
    QCOMPARE(mask.boundingRect(), QRect(margin, margin, 64, 32));
}

void TestPin::windowExportsAdjustments()
{
    SnapCovePinWindow window(nullptr);
    QImage base(8, 8, QImage::Format_ARGB32_Premultiplied);
    base.fill(QColor(10, 20, 30));
    window.snapCoveSetContent(base, base, QString());

    QImage exported = window.snapCoveExportImage();
    QCOMPARE(exported.pixelColor(4, 4), QColor(10, 20, 30));

    window.snapCoveSetGrayscale(true);
    QVERIFY(window.snapCoveGrayscale());
    exported = window.snapCoveExportImage();
    const QColor gray = exported.pixelColor(4, 4);
    QVERIFY(gray.red() == gray.green() && gray.green() == gray.blue());
    QCOMPARE(gray.red(), qGray(10, 20, 30));

    window.snapCoveSetGrayscale(false);
    window.snapCoveSetInvert(true);
    QVERIFY(window.snapCoveInvert());
    exported = window.snapCoveExportImage();
    QCOMPARE(exported.pixelColor(4, 4), QColor(245, 235, 225));

    window.snapCoveSetInvert(false);
    window.snapCoveSetBrightness(50);
    QCOMPARE(window.snapCoveBrightness(), 50);
    exported = window.snapCoveExportImage();
    const QColor bright = exported.pixelColor(4, 4);
    QCOMPARE(bright.red(), 137);
    QCOMPARE(bright.green(), 147);
    QCOMPARE(bright.blue(), 157);

    window.snapCoveSetBrightness(1000);
    QCOMPARE(window.snapCoveBrightness(), 100);
}

void TestPin::windowSelectsOcrText()
{
    SnapCovePinWindow window(nullptr);
    QImage base(300, 100, QImage::Format_ARGB32_Premultiplied);
    base.fill(Qt::white);
    window.snapCoveSetContent(base, base, QString());

    SnapCoveOcrResult result;
    result.sourceSize = QSize(300, 100);
    SnapCoveOcrLine line;
    line.text = QStringLiteral("Hello world");
    line.box = QRectF(10, 20, 200, 30);
    line.confidence = 0.99F;
    const QVector<uint> codepoints = line.text.toUcs4();
    const double cellWidth = line.box.width() / codepoints.size();
    for (int index = 0; index < codepoints.size(); ++index)
    {
        if (QChar::isSpace(ushort(codepoints.at(index))))
        {
            continue;
        }
        SnapCoveOcrChar character;
        character.text =
            QString::fromUcs4(reinterpret_cast<const char32_t*>(codepoints.constData() + index), 1);
        character.box = QRectF(line.box.left() + index * cellWidth, line.box.top(),
                               cellWidth * 0.92, line.box.height());
        character.confidence = 0.99F;
        line.chars.append(character);
    }
    result.lines.append(line);
    window.snapCoveSetOcrResult(result);
    QVERIFY(window.snapCoveOcrSelectable());

    const int margin = SnapCovePinWindow::snapCoveFrameMargin();
    window.resize(base.width() + margin * 2, base.height() + margin * 2);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QTest::qWait(50);

    QCOMPARE(window.snapCoveOcrTextForWidgetRect(QRectF(margin + 10, margin + 20, 80, 35)),
             QStringLiteral("Hello"));

    QSignalSpy spy(&window, &SnapCovePinWindow::snapCoveOcrTextSelected);
    const QPoint start = QPoint(margin + 14, margin + 35);
    const QPoint end = QPoint(margin + 100, margin + 35);
    QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, start);
    QTest::mouseMove(&window, end, 20);
    QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, end);
    QTRY_COMPARE(spy.count(), 1);
    QCOMPARE(spy.takeFirst().at(0).toString(), QStringLiteral("Hello"));
    QTest::qWait(900);
    QCOMPARE(window.snapCoveOcrSelectedText(), QStringLiteral("Hello"));
}

void TestPin::windowClicksOcrWord()
{
    SnapCovePinWindow window(nullptr);
    QImage base(300, 100, QImage::Format_ARGB32_Premultiplied);
    base.fill(Qt::white);
    window.snapCoveSetContent(base, base, QString());

    SnapCoveOcrResult result;
    result.sourceSize = QSize(300, 100);
    SnapCoveOcrLine line;
    line.text = QStringLiteral("Hello world");
    line.box = QRectF(10, 20, 200, 30);
    line.confidence = 0.99F;
    const QVector<uint> codepoints = line.text.toUcs4();
    const double cellWidth = line.box.width() / codepoints.size();
    for (int index = 0; index < codepoints.size(); ++index)
    {
        if (QChar::isSpace(ushort(codepoints.at(index))))
        {
            continue;
        }
        SnapCoveOcrChar character;
        character.text =
            QString::fromUcs4(reinterpret_cast<const char32_t*>(codepoints.constData() + index), 1);
        character.box = QRectF(line.box.left() + index * cellWidth, line.box.top(),
                               cellWidth * 0.92, line.box.height());
        character.confidence = 0.99F;
        line.chars.append(character);
    }
    result.lines.append(line);
    window.snapCoveSetOcrResult(result);

    const int margin = SnapCovePinWindow::snapCoveFrameMargin();
    window.resize(base.width() + margin * 2, base.height() + margin * 2);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QTest::qWait(50);

    QSignalSpy spy(&window, &SnapCovePinWindow::snapCoveOcrTextSelected);
    QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, QPoint(margin + 14, margin + 35));
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 1500);
    QCOMPARE(spy.takeFirst().at(0).toString(), QStringLiteral("Hello"));
    QTest::qWait(900);
    QCOMPARE(window.snapCoveOcrSelectedText(), QStringLiteral("Hello"));
}

void TestPin::windowMapsOcrTextWhenRotated()
{
    SnapCovePinWindow window(nullptr);
    QImage base(300, 100, QImage::Format_ARGB32_Premultiplied);
    base.fill(Qt::white);
    window.snapCoveSetContent(base, base, QString());

    SnapCoveOcrResult result;
    result.sourceSize = QSize(300, 100);
    SnapCoveOcrLine line;
    line.text = QStringLiteral("Hello world");
    line.box = QRectF(10, 20, 200, 30);
    line.confidence = 0.99F;
    result.lines.append(line);
    window.snapCoveSetOcrResult(result);

    window.snapCoveSetRotation(90);
    const int margin = SnapCovePinWindow::snapCoveFrameMargin();
    window.resize(100 + margin * 2, 300 + margin * 2);
    QCOMPARE(window.snapCoveOcrTextForWidgetRect(QRectF(window.snapCoveContentViewport())),
             QStringLiteral("Hello world"));

    window.snapCoveToggleFlipHorizontal();
    QCOMPARE(window.snapCoveOcrTextForWidgetRect(QRectF(window.snapCoveContentViewport())),
             QStringLiteral("Hello world"));
}

void TestPin::windowKeepsPhysicalSizeAcrossScreens()
{
    const QList<QScreen*> screens = QGuiApplication::screens();
    if (screens.size() < 2)
    {
        QSKIP("需要至少两个屏幕");
    }

    SnapCovePinWindow window(nullptr);
    QImage base(400, 240, QImage::Format_ARGB32_Premultiplied);
    base.fill(Qt::darkCyan);
    window.snapCoveSetContent(base, base, QString());
    const int margin = SnapCovePinWindow::snapCoveFrameMargin();
    const auto applyGeometryForScreen = [&window, margin](QScreen* screen)
    {
        const qreal dpr =
            screen && screen->devicePixelRatio() > 0.0 ? screen->devicePixelRatio() : 1.0;
        const QSize content(qRound(400.0 / dpr), qRound(240.0 / dpr));
        const QPoint position = screen ? screen->availableGeometry().topLeft() : QPoint(100, 100);
        window.setGeometry(position.x() + 80, position.y() + 80, content.width() + margin * 2,
                           content.height() + margin * 2);
    };

    applyGeometryForScreen(screens.first());
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QTest::qWait(80);

    const auto physicalContentSize = [&window]
    {
        const QSize content = window.snapCoveContentViewport().size();
        const qreal dpr = window.screen() && window.screen()->devicePixelRatio() > 0.0
                              ? window.screen()->devicePixelRatio()
                              : 1.0;
        return QSize(qRound(content.width() * dpr), qRound(content.height() * dpr));
    };

    const QSize before = physicalContentSize();
    QVERIFY(qAbs(before.width() - 400) <= 2);
    QVERIFY(qAbs(before.height() - 240) <= 2);

    QWindow* handle = window.windowHandle();
    QVERIFY(handle);
    handle->setScreen(screens.last());
    QTest::qWait(120);
    const QSize after = physicalContentSize();
    QVERIFY2(qAbs(after.width() - before.width()) <= 2,
             qPrintable(
                 QStringLiteral("width changed %1 -> %2").arg(before.width()).arg(after.width())));
    QVERIFY2(
        qAbs(after.height() - before.height()) <= 2,
        qPrintable(
            QStringLiteral("height changed %1 -> %2").arg(before.height()).arg(after.height())));
}

QTEST_MAIN(TestPin)
#include "test_pin.moc"
