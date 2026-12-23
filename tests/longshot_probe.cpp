// @Author      ：幸运锦鲤
// @Time        : 2026-12-02
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图流程探测工具

#include <snapcove/SnapCoveLongShotService.h>
#include <snapcove/SnapCovePlatformCaptureService.h>
#include <snapcove/SnapCovePlatformService.h>
#include <snapcove/SnapCoveTranslationInterface.h>
#include <snapcove/SnapCoveX11Support.h>

#include <QApplication>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScreen>
#include <QThread>
#include <QTimer>

#include <cstdio>
#include <memory>

namespace
{

class ProbeTranslation final : public snapcove::SnapCoveTranslationInterface
{
  public:
    QString text(const QString& key) const override
    {
        return key;
    }
    QString language() const override
    {
        return QStringLiteral("zh_CN");
    }
    bool setLanguage(const QString&) override
    {
        return true;
    }
    QStringList availableLanguages() const override
    {
        return {QStringLiteral("zh_CN")};
    }
};

int argumentValue(int argc, char** argv, const QString& name, int fallback)
{
    for (int i = 1; i + 1 < argc; ++i)
    {
        if (QString::fromLocal8Bit(argv[i]) == name)
        {
            bool ok = false;
            const int value = QString::fromLocal8Bit(argv[i + 1]).toInt(&ok);
            if (ok)
            {
                return value;
            }
        }
    }
    return fallback;
}

QString argumentString(int argc, char** argv, const QString& name)
{
    for (int i = 1; i + 1 < argc; ++i)
    {
        if (QString::fromLocal8Bit(argv[i]) == name)
        {
            return QString::fromLocal8Bit(argv[i + 1]);
        }
    }
    return {};
}

quintptr findWindowByTitle(const QString& title, int waitMs)
{
    QElapsedTimer timer;
    timer.start();
    quintptr best = 0;
    int bestArea = 0;
    while (timer.elapsed() < waitMs)
    {
        const QVector<quintptr> windows = snapcove::x11::topLevelWindows(true);
        if (qEnvironmentVariableIsSet("SNAPCOVE_PROBE_DEBUG"))
        {
            std::fprintf(stderr, "topLevelWindows=%d\n", int(windows.size()));
        }
        for (const quintptr window : windows)
        {
            if (qEnvironmentVariableIsSet("SNAPCOVE_PROBE_DEBUG"))
            {
                const QRect debugRect = snapcove::x11::clientRect(window);
                std::fprintf(stderr, "window %lu mapped=%d rect=%d,%d %dx%d title=%s\n",
                             static_cast<unsigned long>(window),
                             snapcove::x11::isMapped(window) ? 1 : 0, debugRect.x(), debugRect.y(),
                             debugRect.width(), debugRect.height(),
                             qPrintable(snapcove::x11::windowTitle(window)));
            }
            if (snapcove::x11::windowTitle(window).contains(title) &&
                snapcove::x11::isMapped(window))
            {
                const QRect rect = snapcove::x11::clientRect(window);
                const int area = rect.width() * rect.height();
                if (area > bestArea)
                {
                    best = window;
                    bestArea = area;
                }
            }
        }
        if (best != 0)
        {
            return best;
        }
        QThread::msleep(100);
    }
    return 0;
}

}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("SnapCoveLongShotProbe"));

    const QString title = argumentString(argc, argv, QStringLiteral("--window-title"));
    const QString out = argumentString(argc, argv, QStringLiteral("--out"));
    const int insetTop = argumentValue(argc, argv, QStringLiteral("--inset-top"), 0);
    const int insetBottom = argumentValue(argc, argv, QStringLiteral("--inset-bottom"), 0);
    const int insetLeft = argumentValue(argc, argv, QStringLiteral("--inset-left"), 0);
    const int insetRight = argumentValue(argc, argv, QStringLiteral("--inset-right"), 0);
    const int step = argumentValue(argc, argv, QStringLiteral("--step"), 120);
    const int timeoutMs = argumentValue(argc, argv, QStringLiteral("--timeout"), 90000);
    const int direction = argumentValue(argc, argv, QStringLiteral("--direction"), 1);

    snapcove::SnapCovePlatformService platform;
    QString error;
    if (!platform.initialize(&error))
    {
        std::fprintf(stderr, "platform initialize failed: %s\n", qPrintable(error));
        return 1;
    }

    auto capture = std::make_shared<snapcove::SnapCovePlatformCaptureService>();
    if (!capture->initialize(&error))
    {
        std::fprintf(stderr, "capture initialize failed: %s\n", qPrintable(error));
        return 1;
    }
    capture->prewarm(&error);

    QRect selection(argumentValue(argc, argv, QStringLiteral("--x"), 0),
                    argumentValue(argc, argv, QStringLiteral("--y"), 0),
                    argumentValue(argc, argv, QStringLiteral("--width"), 0),
                    argumentValue(argc, argv, QStringLiteral("--height"), 0));
    if (!title.isEmpty())
    {
        const quintptr window = findWindowByTitle(title, 30000);
        if (window == 0)
        {
            std::fprintf(stderr, "window not found: %s\n", qPrintable(title));
            return 2;
        }
        selection = snapcove::x11::clientRect(window);
        if (selection.isEmpty())
        {
            selection = snapcove::x11::contentRect(window);
        }
        std::fprintf(stderr, "target window=%lu rect=%d,%d %dx%d\n",
                     static_cast<unsigned long>(window), selection.x(), selection.y(),
                     selection.width(), selection.height());
    }
    if (selection.isEmpty())
    {
        std::fprintf(stderr, "empty selection\n");
        return 2;
    }
    selection.adjust(insetLeft + 1, insetTop, -insetRight - 1, -insetBottom);

    ProbeTranslation translation;
    snapcove::SnapCoveLongShotService service(&platform, capture, &translation);

    qreal dpr = QGuiApplication::primaryScreen()
                    ? QGuiApplication::primaryScreen()->devicePixelRatio()
                    : 1.0;
    if (dpr <= 0.0)
    {
        dpr = 1.0;
    }

    snapcove::SnapCoveLongShotRequest request;
    request.selectionPhysical = selection;
    request.selectionDip = QRect(qRound(selection.x() / dpr), qRound(selection.y() / dpr),
                                 qRound(selection.width() / dpr), qRound(selection.height() / dpr));
    request.screenDpr = dpr;
    request.autoScroll = true;
    request.autoDirection = direction < 0 ? -1 : 1;
    request.scrollStepDip = step;
    request.maxHeight = 30000;

    bool finished = false;
    snapcove::SnapCoveLongShotResult finalResult;

    const bool begun = service.begin(
        request,
        [&](const snapcove::SnapCoveLongShotResult& result)
        {
            finalResult = result;
            finished = true;
            QCoreApplication::quit();
        },
        &error);
    if (!begun)
    {
        std::fprintf(stderr, "longshot begin failed: %s\n", qPrintable(error));
        return 3;
    }

    QTimer guard;
    guard.setSingleShot(true);
    QObject::connect(&guard, &QTimer::timeout,
                     [&]
                     {
                         if (service.isActive())
                         {
                             service.finishWithAction(snapcove::SnapCoveLongShotAction::Copy);
                         }
                         else
                         {
                             QCoreApplication::quit();
                         }
                     });
    guard.start(timeoutMs);

    app.exec();

    QJsonObject root;
    root.insert(QStringLiteral("finished"), finished);
    root.insert(QStringLiteral("action"), int(finalResult.action));
    root.insert(QStringLiteral("frameCount"), finalResult.frameCount);
    root.insert(QStringLiteral("width"), finalResult.pixelSize.width());
    root.insert(QStringLiteral("height"), finalResult.pixelSize.height());
    root.insert(QStringLiteral("error"), finalResult.error);
    bool saved = false;
    if (finished && !out.isEmpty() && finalResult.exportToFile)
    {
        QString exportError;
        saved = finalResult.exportToFile(out, &exportError);
        if (!saved)
        {
            root.insert(QStringLiteral("exportError"), exportError);
        }
    }
    root.insert(QStringLiteral("saved"), saved);
    root.insert(QStringLiteral("output"), out);
    std::printf("%s\n", QJsonDocument(root).toJson(QJsonDocument::Compact).constData());
    return finished && saved ? 0 : 4;
}
