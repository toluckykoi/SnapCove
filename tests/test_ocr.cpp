// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : OCR 功能测试

#include <snapcove/SnapCoveOcrEngine.h>
#include <snapcove/SnapCoveOcrSelection.h>
#include <snapcove/SnapCoveOcrService.h>
#include <snapcove/SnapCoveOcrTypes.h>

#include <QColor>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QtTest>

using namespace snapcove;

namespace
{

SnapCoveOcrLine snapCoveMakeLine(const QString& text, const QRectF& box, bool withChars)
{
    SnapCoveOcrLine line;
    line.text = text;
    line.box = box;
    line.confidence = 0.99F;
    if (!withChars)
    {
        return line;
    }
    const QVector<uint> codepoints = text.toUcs4();
    const int count = int(codepoints.size());
    const double cellWidth = box.width() / std::max(1, count);
    for (int index = 0; index < count; ++index)
    {
        if (QChar::isSpace(ushort(codepoints.at(index))))
        {
            continue;
        }
        SnapCoveOcrChar character;
        character.text =
            QString::fromUcs4(reinterpret_cast<const char32_t*>(codepoints.constData() + index), 1);
        character.box =
            QRectF(box.left() + index * cellWidth, box.top(), cellWidth * 0.92, box.height());
        character.confidence = 0.99F;
        line.chars.append(character);
    }
    return line;
}

QString snapCoveTestGpuCachePath()
{
    return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
        .filePath(QStringLiteral("ocr-gpu-cache.json"));
}

QJsonObject snapCoveTestReadGpuCache()
{
    QFile file(snapCoveTestGpuCachePath());
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    return QJsonDocument::fromJson(file.readAll()).object();
}

bool snapCoveTestWriteGpuCache(const QJsonObject& object)
{
    QFile file(snapCoveTestGpuCachePath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return false;
    }
    return file.write(QJsonDocument(object).toJson(QJsonDocument::Compact)) >= 0;
}

}

class TestOcr : public QObject
{
    Q_OBJECT

  private slots:
    void modelsAvailable();
    void selectionAndReadingOrder();
    void selectionRangeFollowsReadingOrder();
    void engineRecognizesSyntheticImage();
    void largeImageFallbackKeepsGpuCache();
    void unusableGpuCachePreservesReason();
    void serviceRecognizesAsync();
    void serviceCancelsStaleJob();
};

void TestOcr::modelsAvailable()
{
    const QString directory = snapCoveOcrDefaultModelDirectory();
    QString error;
    QVERIFY2(snapCoveOcrModelsAvailable(directory, &error),
             qPrintable(QStringLiteral("%1: %2").arg(directory, error)));
    QCOMPARE(snapCoveOcrModelFileNames().size(), 4);
}

void TestOcr::selectionAndReadingOrder()
{
    SnapCoveOcrResult result;
    result.sourceSize = QSize(400, 200);
    result.lines.append(
        snapCoveMakeLine(QStringLiteral("SnapCove OCR"), QRectF(10, 80, 220, 30), true));
    result.lines.append(
        snapCoveMakeLine(QStringLiteral("Hello world"), QRectF(10, 20, 200, 30), true));

    snapCoveOcrSortReadingOrder(&result);
    QCOMPARE(result.lines.size(), 2);
    QVERIFY(result.lines.at(0).box.top() < result.lines.at(1).box.top());
    QCOMPARE(result.fullText(), QStringLiteral("Hello world\nSnapCove OCR"));
    const SnapCoveOcrResult restored = SnapCoveOcrResult::fromJsonString(result.toJsonString());
    QCOMPARE(restored.sourceSize, result.sourceSize);
    QCOMPARE(restored.fullText(), result.fullText());
    QCOMPARE(restored.lines.at(0).chars.size(), result.lines.at(0).chars.size());

    const QVector<SnapCoveOcrCharRef> hello = snapCoveOcrCharsInRect(result, QRectF(8, 18, 80, 34));
    QVERIFY(!hello.isEmpty());
    QCOMPARE(snapCoveOcrTextForChars(result, hello), QStringLiteral("Hello"));

    const QVector<SnapCoveOcrCharRef> word = snapCoveOcrWordAt(result, QPointF(25, 35));
    QVERIFY(!word.isEmpty());
    QCOMPARE(snapCoveOcrTextForChars(result, word), QStringLiteral("Hello"));

    SnapCoveOcrResult cjk;
    cjk.sourceSize = QSize(300, 100);
    cjk.lines.append(snapCoveMakeLine(QStringLiteral("贴图选字"), QRectF(10, 10, 160, 40), true));
    const QVector<SnapCoveOcrCharRef> cjkWord = snapCoveOcrWordAt(cjk, QPointF(30, 30));
    QVERIFY(!cjkWord.isEmpty());
    QCOMPARE(snapCoveOcrTextForChars(cjk, cjkWord), QStringLiteral("贴"));
}

void TestOcr::selectionRangeFollowsReadingOrder()
{
    SnapCoveOcrResult result;
    result.sourceSize = QSize(400, 200);
    result.lines.append(
        snapCoveMakeLine(QStringLiteral("SnapCove OCR"), QRectF(10, 80, 220, 30), true));
    result.lines.append(
        snapCoveMakeLine(QStringLiteral("Hello world"), QRectF(10, 20, 200, 30), true));
    snapCoveOcrSortReadingOrder(&result);

    const QVector<SnapCoveOcrCharRef> forward =
        snapCoveOcrCharsInRange(result, QPointF(55, 35), QPointF(202, 95));
    QVERIFY(!forward.isEmpty());
    QCOMPARE(forward.constFirst().line, 0);
    QCOMPARE(forward.constFirst().character, 2);
    QCOMPARE(forward.constLast().line, 1);
    QCOMPARE(forward.constLast().character, 9);
    QCOMPARE(snapCoveOcrTextForChars(result, forward), QStringLiteral("llo world\nSnapCove OC"));

    const QVector<SnapCoveOcrCharRef> backward =
        snapCoveOcrCharsInRange(result, QPointF(202, 95), QPointF(55, 35));
    QCOMPARE(snapCoveOcrTextForChars(result, backward), QStringLiteral("llo world\nSnapCove OC"));

    QCOMPARE(snapCoveOcrTextForChars(
                 result, snapCoveOcrCharsInRange(result, QPointF(205, 35), QPointF(15, 95))),
             QStringLiteral("d\nS"));

    QCOMPARE(snapCoveOcrTextForChars(
                 result, snapCoveOcrCharsInRange(result, QPointF(55, 35), QPointF(165, 35))),
             QStringLiteral("llo wor"));
    QCOMPARE(snapCoveOcrTextForChars(
                 result, snapCoveOcrCharsInRange(result, QPointF(205, 35), QPointF(55, 35))),
             QStringLiteral("llo world"));

    QCOMPARE(snapCoveOcrTextForChars(
                 result, snapCoveOcrCharsInRange(result, QPointF(-20, 35), QPointF(202, 95))),
             QStringLiteral("Hello world\nSnapCove OC"));
    QCOMPARE(snapCoveOcrTextForChars(
                 result, snapCoveOcrCharsInRange(result, QPointF(55, 35), QPointF(-20, 95))),
             QStringLiteral("llo world\nS"));

    SnapCoveOcrResult lineOnly;
    lineOnly.lines.append(snapCoveMakeLine(QStringLiteral("Alpha"), QRectF(10, 10, 100, 20), false));
    lineOnly.lines.append(snapCoveMakeLine(QStringLiteral("Beta"), QRectF(10, 40, 100, 20), false));
    const QVector<SnapCoveOcrCharRef> lineRefs =
        snapCoveOcrCharsInRange(lineOnly, QPointF(50, 15), QPointF(50, 45));
    QCOMPARE(lineRefs.size(), 2);
    QCOMPARE(lineRefs.constFirst().character, -1);
    QCOMPARE(lineRefs.constLast().character, -1);
    QCOMPARE(snapCoveOcrTextForChars(lineOnly, lineRefs), QStringLiteral("Alpha\nBeta"));
}

void TestOcr::engineRecognizesSyntheticImage()
{
    QImage image(760, 220, QImage::Format_RGB32);
    image.fill(Qt::white);
    {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::black);
        QFont font(QStringLiteral("Arial"));
        font.setPixelSize(58);
        font.setBold(true);
        painter.setFont(font);
        painter.drawText(image.rect().adjusted(30, 30, -30, -30), Qt::AlignLeft | Qt::AlignTop,
                         QStringLiteral("SnapCove OCR 2026"));
    }

    SnapCoveOcrEngine engine;
    SnapCoveOcrEngineSettings settings;
    settings.modelDirectory = snapCoveOcrDefaultModelDirectory();
    settings.detLimitSideLen = 1600;
    settings.minConfidence = 0.3F;
    QString error;
    QVERIFY2(engine.load(settings, &error), qPrintable(error));
    QVERIFY(!engine.backendName().isEmpty());
    const SnapCoveOcrResult result = engine.recognize(image, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY2(!result.isEmpty(), "未识别到合成图片文字");
    const QString text = result.fullText().simplified();
    QVERIFY2(text.contains(QStringLiteral("SnapCove")) || text.contains(QStringLiteral("OCR")),
             qPrintable(text));

    QImage dark(760, 220, QImage::Format_RGB32);
    dark.fill(QColor(24, 24, 28));
    {
        QPainter painter(&dark);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::white);
        QFont font(QStringLiteral("Arial"));
        font.setPixelSize(58);
        font.setBold(true);
        painter.setFont(font);
        painter.drawText(dark.rect().adjusted(30, 30, -30, -30), Qt::AlignLeft | Qt::AlignTop,
                         QStringLiteral("Dark Mode OCR"));
    }
    const SnapCoveOcrResult darkResult = engine.recognize(dark, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    const QString darkText = darkResult.fullText().simplified();
    QVERIFY2(darkText.contains(QStringLiteral("Dark")) || darkText.contains(QStringLiteral("OCR")),
             qPrintable(darkText));

    QImage wide(3000, 200, QImage::Format_RGB32);
    wide.fill(Qt::white);
    {
        QPainter painter(&wide);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::black);
        QFont font(QStringLiteral("Arial"));
        font.setPixelSize(48);
        font.setBold(true);
        painter.setFont(font);
        painter.drawText(QRect(80, 50, 900, 100), Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("Left Tile"));
        painter.drawText(QRect(2100, 50, 850, 100), Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("Right Tile"));
    }
    const SnapCoveOcrResult wideResult = engine.recognize(wide, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    const QString wideText = wideResult.fullText().simplified();
    QVERIFY2(wideText.contains(QStringLiteral("Left")), qPrintable(wideText));
    QVERIFY2(wideText.contains(QStringLiteral("Right")), qPrintable(wideText));
}

void TestOcr::largeImageFallbackKeepsGpuCache()
{
    const QString cachePath = snapCoveTestGpuCachePath();
    const bool hadReprobe = qEnvironmentVariableIsSet("SNAPCOVE_OCR_REPROBE_GPU");
    const QByteArray oldReprobe = qgetenv("SNAPCOVE_OCR_REPROBE_GPU");
    QScopeGuard cleanup(
        [&]()
        {
            if (hadReprobe)
            {
                qputenv("SNAPCOVE_OCR_REPROBE_GPU", oldReprobe);
            }
            else
            {
                qunsetenv("SNAPCOVE_OCR_REPROBE_GPU");
            }
            QFile::remove(cachePath);
        });
    QFile::remove(cachePath);
    qputenv("SNAPCOVE_OCR_REPROBE_GPU", "1");

    SnapCoveOcrEngineSettings settings;
    settings.modelDirectory = snapCoveOcrDefaultModelDirectory();
    settings.detLimitSideLen = 1600;
    settings.minConfidence = 0.3F;

    SnapCoveOcrEngine engine;
    QString error;
    QVERIFY2(engine.load(settings, &error), qPrintable(error));
    if (!engine.gpuActive())
    {
        QSKIP("当前环境无可用 GPU 后端，跳过大图缓存回归");
    }
    QCOMPARE(snapCoveTestReadGpuCache().value(QStringLiteral("usable")).toBool(), true);

    QImage large(3600, 220, QImage::Format_RGB32);
    large.fill(Qt::white);
    {
        QPainter painter(&large);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::black);
        QFont font(QStringLiteral("Arial"));
        font.setPixelSize(48);
        font.setBold(true);
        painter.setFont(font);
        painter.drawText(QRect(80, 50, 900, 100), Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("Large Left"));
        painter.drawText(QRect(2200, 50, 900, 100), Qt::AlignLeft | Qt::AlignVCenter,
                         QStringLiteral("Large Right"));
    }
    const SnapCoveOcrResult result = engine.recognize(large, &error);
    QVERIFY2(error.isEmpty(), qPrintable(error));
    QVERIFY2(result.fullText().contains(QStringLiteral("Large")), qPrintable(result.fullText()));

    const QJsonObject cache = snapCoveTestReadGpuCache();
    QCOMPARE(cache.value(QStringLiteral("usable")).toBool(), true);
    QVERIFY(cache.value(QStringLiteral("reason")).toString().isEmpty());

    qunsetenv("SNAPCOVE_OCR_REPROBE_GPU");
    SnapCoveOcrEngine reloaded;
    QVERIFY2(reloaded.load(settings, &error), qPrintable(error));
    QVERIFY(reloaded.gpuActive());
}

void TestOcr::unusableGpuCachePreservesReason()
{
    const QString cachePath = snapCoveTestGpuCachePath();
    const bool hadReprobe = qEnvironmentVariableIsSet("SNAPCOVE_OCR_REPROBE_GPU");
    const QByteArray oldReprobe = qgetenv("SNAPCOVE_OCR_REPROBE_GPU");
    QScopeGuard cleanup(
        [&]()
        {
            if (hadReprobe)
            {
                qputenv("SNAPCOVE_OCR_REPROBE_GPU", oldReprobe);
            }
            else
            {
                qunsetenv("SNAPCOVE_OCR_REPROBE_GPU");
            }
            QFile::remove(cachePath);
        });
    QFile::remove(cachePath);
    qputenv("SNAPCOVE_OCR_REPROBE_GPU", "1");

    SnapCoveOcrEngineSettings settings;
    settings.modelDirectory = snapCoveOcrDefaultModelDirectory();
    settings.detLimitSideLen = 1600;
    settings.minConfidence = 0.3F;

    SnapCoveOcrEngine probe;
    QString error;
    QVERIFY2(probe.load(settings, &error), qPrintable(error));
    if (!probe.gpuActive())
    {
        QSKIP("当前环境无可用 GPU 后端，跳过 GPU 缓存回归");
    }
    probe.unload();

    QJsonObject cache = snapCoveTestReadGpuCache();
    QCOMPARE(cache.value(QStringLiteral("usable")).toBool(), true);
    const qint64 originalTime = qint64(cache.value(QStringLiteral("time")).toDouble());
    QVERIFY(originalTime > 0);
    cache.insert(QStringLiteral("usable"), false);
    cache.insert(QStringLiteral("reason"), QStringLiteral("模拟 GPU 图不兼容"));
    cache.insert(QStringLiteral("time"), double(originalTime - 3600));
    QVERIFY(snapCoveTestWriteGpuCache(cache));

    qunsetenv("SNAPCOVE_OCR_REPROBE_GPU");
    SnapCoveOcrEngine cached;
    QVERIFY2(cached.load(settings, &error), qPrintable(error));
    if (cached.gpuActive())
    {
        QSKIP("当前 GPU 后端不读取预检缓存，跳过缓存保持回归");
    }
    QCOMPARE(cached.backendName(), QStringLiteral("CPU"));
    QVERIFY2(cached.backendNote().contains(QStringLiteral("模拟 GPU 图不兼容")),
             qPrintable(cached.backendNote()));

    const QJsonObject after = snapCoveTestReadGpuCache();
    QCOMPARE(after.value(QStringLiteral("usable")).toBool(), false);
    QCOMPARE(after.value(QStringLiteral("reason")).toString(),
             QStringLiteral("模拟 GPU 图不兼容"));
    QCOMPARE(qint64(after.value(QStringLiteral("time")).toDouble()), originalTime - 3600);
}

void TestOcr::serviceRecognizesAsync()
{
    QImage image(620, 180, QImage::Format_RGB32);
    image.fill(Qt::white);
    {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::black);
        QFont font(QStringLiteral("Arial"));
        font.setPixelSize(48);
        font.setBold(true);
        painter.setFont(font);
        painter.drawText(image.rect().adjusted(24, 24, -24, -24), Qt::AlignLeft | Qt::AlignTop,
                         QStringLiteral("Async OCR Test"));
    }

    snapcove::SnapCoveOcrService service;
    snapcove::SnapCoveOcrEngineSettings settings;
    settings.modelDirectory = snapcove::snapCoveOcrDefaultModelDirectory();
    settings.minConfidence = 0.3F;
    service.snapCoveSetSettings(settings);

    QSignalSpy readySpy(&service, &snapcove::SnapCoveOcrService::snapCoveReady);
    QSignalSpy resultSpy(&service, &snapcove::SnapCoveOcrService::snapCoveFinished);
    QSignalSpy failedSpy(&service, &snapcove::SnapCoveOcrService::snapCoveFailed);
    service.snapCoveRequest(QStringLiteral("job"), 7, image);
    QTRY_VERIFY_WITH_TIMEOUT(!resultSpy.isEmpty() || !failedSpy.isEmpty(), 30000);
    QCOMPARE(failedSpy.size(), 0);
    QCOMPARE(resultSpy.size(), 1);
    QCOMPARE(resultSpy.at(0).at(0).toString(), QStringLiteral("job"));
    QCOMPARE(resultSpy.at(0).at(1).toULongLong(), quint64(7));
    const auto result = resultSpy.at(0).at(2).value<snapcove::SnapCoveOcrResult>();
    QVERIFY2(!result.isEmpty(), qPrintable(result.fullText()));
    QVERIFY2(result.fullText().contains(QStringLiteral("OCR")), qPrintable(result.fullText()));
    QTRY_VERIFY_WITH_TIMEOUT(!readySpy.isEmpty(), 5000);
    QVERIFY(readySpy.at(0).at(0).toBool());
}

void TestOcr::serviceCancelsStaleJob()
{
    QImage image(620, 180, QImage::Format_RGB32);
    image.fill(Qt::white);
    {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::black);
        QFont font(QStringLiteral("Arial"));
        font.setPixelSize(48);
        font.setBold(true);
        painter.setFont(font);
        painter.drawText(image.rect().adjusted(24, 24, -24, -24), Qt::AlignLeft | Qt::AlignTop,
                         QStringLiteral("Cancel OCR Test"));
    }

    snapcove::SnapCoveOcrService service;
    snapcove::SnapCoveOcrEngineSettings settings;
    settings.modelDirectory = snapcove::snapCoveOcrDefaultModelDirectory();
    settings.minConfidence = 0.3F;
    service.snapCoveSetSettings(settings);

    QSignalSpy canceledSpy(&service, &snapcove::SnapCoveOcrService::snapCoveCanceled);
    QSignalSpy resultSpy(&service, &snapcove::SnapCoveOcrService::snapCoveFinished);
    QSignalSpy failedSpy(&service, &snapcove::SnapCoveOcrService::snapCoveFailed);

    service.snapCoveRequest(QStringLiteral("stale"), 1, image);
    service.snapCoveCancel(QStringLiteral("stale"));
    service.snapCoveRequest(QStringLiteral("fresh"), 2, image);

    QTRY_VERIFY_WITH_TIMEOUT(!resultSpy.isEmpty() || !failedSpy.isEmpty(), 30000);
    QCOMPARE(failedSpy.size(), 0);
    QCOMPARE(canceledSpy.size(), 1);
    QCOMPARE(canceledSpy.at(0).at(0).toString(), QStringLiteral("stale"));
    QCOMPARE(canceledSpy.at(0).at(1).toULongLong(), quint64(1));
    QCOMPARE(resultSpy.size(), 1);
    QCOMPARE(resultSpy.at(0).at(0).toString(), QStringLiteral("fresh"));
    QCOMPARE(resultSpy.at(0).at(1).toULongLong(), quint64(2));
    const auto result = resultSpy.at(0).at(2).value<snapcove::SnapCoveOcrResult>();
    QVERIFY(!result.isEmpty());
}

QTEST_MAIN(TestOcr)
#include "test_ocr.moc"
