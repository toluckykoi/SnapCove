// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 输出服务测试

#include <snapcove/SnapCoveBuiltinExporters.h>
#include <snapcove/SnapCoveConfigService.h>
#include <snapcove/SnapCoveExporterRegistry.h>
#include <snapcove/SnapCoveOutputService.h>

#include <QApplication>
#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QImageWriter>
#include <QMimeData>
#include <QTemporaryDir>
#include <QtTest>

using namespace snapcove;

namespace
{

QImage snapCoveTestImage(int width = 64, int height = 48)
{
    QImage image(width, height, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < height; ++y)
    {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < width; ++x)
        {
            line[x] = qRgba(x * 4 % 256, y * 5 % 256, (x + y) % 256, 255);
        }
    }
    return image;
}

QImage snapCoveTestTransparentImage(int width = 64, int height = 48)
{
    QImage image(width, height, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    for (int y = 4; y < height - 4; ++y)
    {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 4; x < width - 4; ++x)
        {
            line[x] = qRgba(x * 4 % 256, y * 5 % 256, (x + y) % 256, 255);
        }
    }
    return image;
}

SnapCoveConfigService* snapCoveConfigureCopyAsFile(QTemporaryDir* directory,
                                                   SnapCoveConfigService* config,
                                                   const QString& format, int quality,
                                                   QString* error)
{
    if (!config->initialize(QDir(directory->path()).filePath(QStringLiteral("config.json")),
                            QDir(directory->path()).filePath(QStringLiteral("config.backup.json")),
                            error))
    {
        return nullptr;
    }
    QVector<SnapCoveConfigItemSchema> schema;
    SnapCoveConfigItemSchema copyAsFile;
    copyAsFile.key = QStringLiteral("snapcove.output.copyAsFile");
    copyAsFile.type = SnapCoveConfigType::Enum;
    copyAsFile.defaultValue = QStringLiteral("auto");
    copyAsFile.page = QStringLiteral("clipboard");
    copyAsFile.labelKey = QStringLiteral("output.config.copyAsFile");
    copyAsFile.constraints.insert(QStringLiteral("options"),
                                  QStringList{QStringLiteral("auto"), QStringLiteral("png"),
                                              QStringLiteral("jpg"), QStringLiteral("webp"),
                                              QStringLiteral("bmp"), QStringLiteral("avif")});
    schema.append(copyAsFile);
    SnapCoveConfigItemSchema qualityItem;
    qualityItem.key = QStringLiteral("snapcove.output.quality");
    qualityItem.type = SnapCoveConfigType::Int;
    qualityItem.defaultValue = 90;
    qualityItem.page = QStringLiteral("output");
    qualityItem.labelKey = QStringLiteral("output.config.quality");
    qualityItem.constraints.insert(QStringLiteral("min"), 1);
    qualityItem.constraints.insert(QStringLiteral("max"), 100);
    schema.append(qualityItem);
    if (!config->registerSchema(schema, error))
    {
        return nullptr;
    }
    if (!config->setValue(QStringLiteral("snapcove.output.copyAsFile"), format, error) ||
        !config->setValue(QStringLiteral("snapcove.output.quality"), quality, error))
    {
        return nullptr;
    }
    return config;
}

}

class TestOutputService : public QObject
{
    Q_OBJECT

  private slots:
    void clipboardReceivesImage();
    void copyAsFileAutoChoosesFormat();
    void copyAsFileExplicitFormats();
    void savesPngJpegWebP();
    void fallsBackWithoutExporterRegistry();
    void rejectsInvalidInput();
};

void TestOutputService::clipboardReceivesImage()
{
    SnapCoveOutputService service(nullptr);
    const QImage image = snapCoveTestImage();

    QString error;
    QVERIFY2(service.copyImage(image, &error), qPrintable(error));

    QClipboard* clipboard = QApplication::clipboard();
    QVERIFY(clipboard != nullptr);
    const QMimeData* mime = clipboard->mimeData();
    QVERIFY(mime != nullptr);
    QVERIFY(mime->hasImage());
    QVERIFY(mime->hasFormat(QStringLiteral("image/png")));
    QCOMPARE(clipboard->image().size(), image.size());

    const QByteArray png = mime->data(QStringLiteral("image/png"));
    QVERIFY(png.startsWith("\x89PNG\r\n\x1a\n"));
    QVERIFY(png.size() > 64);
}

void TestOutputService::copyAsFileAutoChoosesFormat()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SnapCoveConfigService config;
    QString error;
    QVERIFY2(snapCoveConfigureCopyAsFile(&directory, &config, QStringLiteral("auto"), 90, &error),
             qPrintable(error));
    SnapCoveOutputService service(nullptr, nullptr, nullptr, &config);

    QVERIFY2(service.copyImage(snapCoveTestImage(), &error), qPrintable(error));
    const QMimeData* opaqueMime = QApplication::clipboard()->mimeData();
    QVERIFY(opaqueMime);
    QVERIFY(opaqueMime->hasImage());
    QVERIFY(opaqueMime->hasUrls());
    const QFileInfo opaqueFile(opaqueMime->urls().constFirst().toLocalFile());
    QVERIFY2(opaqueFile.exists(), qPrintable(opaqueFile.absoluteFilePath()));
    QCOMPARE(opaqueFile.suffix().toLower(), QStringLiteral("jpg"));
    QVERIFY(!QImage(opaqueFile.absoluteFilePath()).isNull());

    QVERIFY2(service.copyImage(snapCoveTestTransparentImage(), &error), qPrintable(error));
    const QMimeData* transparentMime = QApplication::clipboard()->mimeData();
    QVERIFY(transparentMime);
    QVERIFY(transparentMime->hasImage());
    QVERIFY(transparentMime->hasUrls());
    const QUrl url = transparentMime->urls().constFirst();
    QVERIFY(url.isLocalFile());
    const QFileInfo file(url.toLocalFile());
    QVERIFY(file.exists());
    QCOMPARE(file.suffix().toLower(), QStringLiteral("png"));
    QVERIFY(!QImage(file.absoluteFilePath()).isNull());
}

void TestOutputService::copyAsFileExplicitFormats()
{
    const QList<QByteArray> supported = QImageWriter::supportedImageFormats();
    const QVector<QPair<QString, QString>> cases{
        {QStringLiteral("png"), QStringLiteral("png")},
        {QStringLiteral("jpg"), QStringLiteral("jpg")},
        {QStringLiteral("webp"), QStringLiteral("webp")},
        {QStringLiteral("bmp"), QStringLiteral("bmp")},
        {QStringLiteral("avif"), supported.contains(QByteArrayLiteral("avif"))
                                     ? QStringLiteral("avif")
                                     : QStringLiteral("png")},
    };

    for (const auto& testCase : cases)
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        SnapCoveConfigService config;
        QString error;
        QVERIFY2(snapCoveConfigureCopyAsFile(&directory, &config, testCase.first, 80, &error),
                 qPrintable(error));
        SnapCoveOutputService service(nullptr, nullptr, nullptr, &config);

        QVERIFY2(service.copyImage(snapCoveTestTransparentImage(), &error), qPrintable(error));
        const QMimeData* mime = QApplication::clipboard()->mimeData();
        QVERIFY(mime);
        QVERIFY(mime->hasUrls());
        const QFileInfo file(mime->urls().constFirst().toLocalFile());
        QVERIFY2(file.exists(), qPrintable(file.absoluteFilePath()));
        QCOMPARE(file.suffix().toLower(), testCase.second);
        QVERIFY2(!QImage(file.absoluteFilePath()).isNull(), qPrintable(file.absoluteFilePath()));
    }
}

void TestOutputService::savesPngJpegWebP()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveExporterRegistry registry;
    QString registerError;
    QVERIFY2(snapCoveRegisterBuiltinImageExporters(&registry, &registerError),
             qPrintable(registerError));
    SnapCoveOutputService service(&registry);
    const QImage image = snapCoveTestImage();

    const QVector<QPair<QString, QString>> cases{
        {QStringLiteral("png"), QStringLiteral("test.png")},
        {QStringLiteral("jpeg"), QStringLiteral("test.jpg")},
        {QStringLiteral("webp"), QStringLiteral("test.webp")},
    };
    for (const auto& testCase : cases)
    {
        const QString path = directory.filePath(testCase.second);
        QString error;
        QVERIFY2(service.saveImage(image, path, testCase.first, 90, &error),
                 qPrintable(QStringLiteral("%1: %2").arg(testCase.first, error)));
        QVERIFY2(QFileInfo::exists(path), qPrintable(path));
        QVERIFY(QFileInfo(path).size() > 0);

        QImage loaded(path);
        QVERIFY2(!loaded.isNull(), qPrintable(path));
        QCOMPARE(loaded.size(), image.size());
    }
}

void TestOutputService::fallsBackWithoutExporterRegistry()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SnapCoveOutputService service(nullptr);
    const QString path = directory.filePath(QStringLiteral("fallback.png"));

    QString error;
    QVERIFY2(service.saveImage(snapCoveTestImage(), path, QString(), 90, &error),
             qPrintable(error));
    QVERIFY(QFileInfo::exists(path));
    QCOMPARE(QImage(path).size(), QSize(64, 48));
}

void TestOutputService::rejectsInvalidInput()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SnapCoveOutputService service(nullptr);

    QString error;
    QVERIFY(!service.copyImage(QImage(), &error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!service.saveImage(QImage(), directory.filePath(QStringLiteral("empty.png")),
                               QStringLiteral("png"), 90, &error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!service.saveImage(snapCoveTestImage(), QString(), QStringLiteral("png"), 90, &error));
    QVERIFY(!error.isEmpty());
}

QTEST_MAIN(TestOutputService)

#include "test_output_service.moc"
