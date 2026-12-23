// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : OCR 探测工具入口

#include <snapcove/SnapCoveOcrEngine.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QImage>
#include <QTextStream>

int main(int argc, char* argv[])
{
    QGuiApplication application(argc, argv);
    if (application.arguments().size() < 2)
    {
        QTextStream(stderr) << "usage: snapcove_ocr_probe <image>\n";
        return 2;
    }

    const QString path = application.arguments().at(1);
    const QImage image(path);
    if (image.isNull())
    {
        QTextStream(stderr) << "cannot load image: " << path << '\n';
        return 2;
    }

    snapcove::SnapCoveOcrEngineSettings settings;
    settings.modelDirectory = snapcove::snapCoveOcrDefaultModelDirectory();
    settings.minConfidence = 0.4F;

    snapcove::SnapCoveOcrEngine engine;
    QElapsedTimer timer;
    timer.start();
    QString error;
    if (!engine.load(settings, &error))
    {
        QTextStream(stderr) << "load failed: " << error << '\n';
        return 1;
    }
    const qint64 loadMs = timer.elapsed();

    timer.restart();
    snapcove::SnapCoveOcrResult result = engine.recognize(image, &error);
    const qint64 firstRunMs = timer.elapsed();
    timer.restart();
    result = engine.recognize(image, &error);
    const qint64 runMs = timer.elapsed();
    if (!error.isEmpty())
    {
        QTextStream(stderr) << "recognize failed: " << error << '\n';
        return 1;
    }

    QTextStream out(stdout);
    out << "modelDir=" << settings.modelDirectory << '\n';
    out << "backend=" << engine.backendName() << " gpu=" << engine.gpuActive()
        << " note=" << engine.backendNote() << '\n';
    out << "image=" << image.width() << 'x' << image.height() << " loadMs=" << loadMs
        << " firstRunMs=" << firstRunMs << " runMs=" << runMs << " lines=" << result.lines.size()
        << '\n';
    for (int index = 0; index < result.lines.size(); ++index)
    {
        const snapcove::SnapCoveOcrLine& line = result.lines.at(index);
        out << '[' << index << "] conf=" << line.confidence << " box=" << line.box.x() << ','
            << line.box.y() << ',' << line.box.width() << 'x' << line.box.height()
            << " text=" << line.text << " chars=" << line.chars.size() << '\n';
    }
    out << "=== fullText ===\n" << result.fullText() << '\n';
    out.flush();
    return result.isEmpty() ? 1 : 0;
}
