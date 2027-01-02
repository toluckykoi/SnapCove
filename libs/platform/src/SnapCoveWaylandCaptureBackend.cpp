// @Author      ：幸运锦鲤
// @Time        : 2027-01-01
// @version     : C++
// @Update time : 2027-01-01
// @Description : Wayland 屏幕捕获后端实现

#include <snapcove/SnapCoveWaylandCaptureBackend.h>

#include <snapcove/SnapCoveLinuxSession.h>
#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCoveMemory.h>

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusInterface>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusUnixFileDescriptor>
#include <QDataStream>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>
#include <QPoint>
#include <QProcess>
#include <QSize>
#include <QStandardPaths>
#include <QStringList>
#include <QThread>
#include <QTemporaryDir>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <QVariant>
#include <QVariantMap>
#include <QWaitCondition>

#include <atomic>
#include <chrono>
#include <cstring>
#include <functional>
#include <memory>
#include <optional>
#include <thread>
#include <unistd.h>

#if defined(SNAPCOVE_HAVE_PIPEWIRE)
#include <pipewire/pipewire.h>
#include <spa/buffer/buffer.h>
#include <spa/buffer/meta.h>
#include <spa/param/video/format-utils.h>
#include <spa/param/video/raw.h>
#include <spa/pod/builder.h>
#include <spa/pod/vararg.h>
#include <spa/utils/defs.h>
#endif

namespace snapcove
{

class SnapCovePortalResponseReceiver : public QObject
{
    Q_OBJECT
  public:
    bool received = false;
    uint response = 2;
    QVariantMap results;
    std::function<void(const QVariantMap&)> hook;

  public slots:
    void snapCoveOnResponse(uint value, const QVariantMap& map)
    {
        received = true;
        response = value;
        results = map;
        if (hook)
        {
            hook(map);
        }
        emit snapCoveDone();
    }

  signals:
    void snapCoveDone();
};

namespace
{

constexpr const char* kPortalService = "org.freedesktop.portal.Desktop";
constexpr const char* kPortalPath = "/org/freedesktop/portal/desktop";

QString snapCovePortalToken()
{
    return QStringLiteral("snapcove") + QUuid::createUuid().toString(QUuid::Id128).left(20);
}

QString snapCovePortalRequestPath(const QDBusConnection& bus, const QString& token)
{
    QString sender = bus.baseService();
    if (sender.startsWith(QLatin1Char(':')))
    {
        sender.remove(0, 1);
    }
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    return QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2").arg(sender, token);
}

QString snapCoveObjectPathText(const QVariant& value)
{
    if (value.userType() == qMetaTypeId<QDBusObjectPath>())
    {
        return value.value<QDBusObjectPath>().path();
    }
    return value.toString();
}

bool snapCovePortalRequest(QDBusConnection& bus, const QString& interface, const QString& method,
                           const QVariantList& leadingArgs, QVariantMap options, int timeoutMs,
                           uint* responseOut, QVariantMap* resultsOut, QString* error,
                           std::function<void(const QVariantMap&)> onResponse = {})
{
    const QString service = QString::fromLatin1(kPortalService);
    const QString requestInterface = QStringLiteral("org.freedesktop.portal.Request");
    const QString signalName = QStringLiteral("Response");
    const char* slot = SLOT(snapCoveOnResponse(uint,QVariantMap));
    const QString token = snapCovePortalToken();
    options.insert(QStringLiteral("handle_token"), token);
    const QString predicted = snapCovePortalRequestPath(bus, token);

    SnapCovePortalResponseReceiver receiver;
    receiver.hook = std::move(onResponse);
    QEventLoop loop;
    QObject::connect(&receiver, &SnapCovePortalResponseReceiver::snapCoveDone, &loop,
                     &QEventLoop::quit);
    bus.connect(service, predicted, requestInterface, signalName, &receiver, slot);

    QDBusMessage msg =
        QDBusMessage::createMethodCall(service, QString::fromLatin1(kPortalPath), interface, method);
    for (const QVariant& arg : leadingArgs)
    {
        msg << arg;
    }
    msg << options;
    const QDBusMessage reply = bus.call(msg, QDBus::Block, 25000);
    if (reply.type() == QDBusMessage::ErrorMessage)
    {
        bus.disconnect(service, predicted, requestInterface, signalName, &receiver, slot);
        if (error)
        {
            *error = reply.errorMessage();
        }
        return false;
    }
    QString actual = predicted;
    if (!reply.arguments().isEmpty())
    {
        const QString path = snapCoveObjectPathText(reply.arguments().constFirst());
        if (!path.isEmpty())
        {
            actual = path;
        }
    }
    const bool extra = actual != predicted;
    if (extra)
    {
        bus.connect(service, actual, requestInterface, signalName, &receiver, slot);
    }
    if (!receiver.received)
    {
        QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
        loop.exec();
    }
    bus.disconnect(service, predicted, requestInterface, signalName, &receiver, slot);
    if (extra)
    {
        bus.disconnect(service, actual, requestInterface, signalName, &receiver, slot);
    }
    if (!receiver.received)
    {
        if (error)
        {
            *error = QStringLiteral("等待门户响应超时");
        }
        return false;
    }
    if (responseOut)
    {
        *responseOut = receiver.response;
    }
    if (resultsOut)
    {
        *resultsOut = receiver.results;
    }
    if (receiver.response != 0)
    {
        if (error)
        {
            *error = receiver.response == 1 ? QStringLiteral("用户取消了屏幕共享")
                                            : QStringLiteral("门户请求失败");
        }
        return false;
    }
    return true;
}

QPoint snapCovePointFromVariant(const QVariant& value, bool* ok)
{
    *ok = false;
    if (!value.isValid())
    {
        return {};
    }
    if (value.userType() == qMetaTypeId<QPoint>())
    {
        *ok = true;
        return value.toPoint();
    }
    if (value.userType() == qMetaTypeId<QSize>())
    {
        const QSize size = value.toSize();
        *ok = true;
        return QPoint(size.width(), size.height());
    }
    if (value.userType() == qMetaTypeId<QDBusArgument>())
    {
        const QDBusArgument arg = value.value<QDBusArgument>();
        arg.beginStructure();
        int x = 0;
        int y = 0;
        arg >> x >> y;
        arg.endStructure();
        *ok = true;
        return QPoint(x, y);
    }
    return {};
}

QSize snapCoveSizeFromVariant(const QVariant& value, bool* ok)
{
    const QPoint point = snapCovePointFromVariant(value, ok);
    return *ok ? QSize(point.x(), point.y()) : QSize();
}

bool snapCovePortalHasInterface(const QString& interface)
{
    const QString name =
        QStringLiteral("snapcove-portal-probe-") + QUuid::createUuid().toString(QUuid::Id128).left(12);
    QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, name);
    bool ok = false;
    if (bus.isConnected())
    {
        QDBusInterface probe(QString::fromLatin1(kPortalService), QString::fromLatin1(kPortalPath),
                             interface, bus);
        ok = probe.isValid();
    }
    QDBusConnection::disconnectFromBus(name);
    return ok;
}

QString snapCoveFastCastTokenPath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    return dir + QStringLiteral("/screencast.token");
}

QString snapCoveFastCastToken()
{
    QFile file(snapCoveFastCastTokenPath());
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    return QString::fromUtf8(file.readAll()).trimmed();
}

void snapCoveStoreFastCastToken(const QString& token)
{
    if (token.isEmpty())
    {
        return;
    }
    const QString path = snapCoveFastCastTokenPath();
    if (snapCoveFastCastToken() == token)
    {
        return;
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        file.write(token.toUtf8());
    }
}

QString snapCoveFastCastDeclinePath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    return dir + QStringLiteral("/screencast.declined");
}

bool snapCoveFastCastDeclined()
{
    return QFileInfo::exists(snapCoveFastCastDeclinePath());
}

void snapCoveMarkFastCastDeclined()
{
    const QString path = snapCoveFastCastDeclinePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        file.write("1");
    }
}

bool snapCoveFastCastEnabled()
{
    const QString value = qEnvironmentVariable("SNAPCOVE_WAYLAND_FAST_CAPTURE").trimmed().toLower();
    return value == QStringLiteral("1") || value == QStringLiteral("on") ||
           value == QStringLiteral("true") || value == QStringLiteral("fast") ||
           value == QStringLiteral("fast-cast") || value == QStringLiteral("cast");
}

int snapCoveFastCastIdleSeconds()
{
    const QString value = qEnvironmentVariable("SNAPCOVE_WAYLAND_FAST_IDLE").trimmed();
    if (value.isEmpty())
    {
        return 10;
    }
    bool ok = false;
    const int seconds = value.toInt(&ok);
    if (!ok || seconds < 0)
    {
        return 10;
    }
    return seconds;
}

bool snapCoveKwinScreenshotAvailable()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface())
    {
        return false;
    }
    if (!bus.interface()->isServiceRegistered(QStringLiteral("org.kde.KWin")))
    {
        return false;
    }
    QDBusInterface probe(QStringLiteral("org.kde.KWin"), QStringLiteral("/org/kde/KWin/ScreenShot2"),
                         QStringLiteral("org.kde.KWin.ScreenShot2"), bus);
    return probe.isValid();
}

bool snapCoveTakeKwinScreenshot(const QRect& area, bool includeCursor, QImage* out, QString* error)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
    {
        if (error)
        {
            *error = QStringLiteral("无法连接会话总线");
        }
        return false;
    }
    int fds[2] = {-1, -1};
    if (::pipe(fds) != 0)
    {
        if (error)
        {
            *error = QStringLiteral("创建管道失败");
        }
        return false;
    }
    QVariantMap options;
    options.insert(QStringLiteral("include-cursor"), includeCursor);
    options.insert(QStringLiteral("native-resolution"), false);
    QDBusMessage call = QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"), QStringLiteral("/org/kde/KWin/ScreenShot2"),
        QStringLiteral("org.kde.KWin.ScreenShot2"), QStringLiteral("CaptureArea"));
    call << int(area.x()) << int(area.y()) << uint(area.width()) << uint(area.height()) << options
         << QVariant::fromValue(QDBusUnixFileDescriptor(fds[1]));
    const QDBusMessage reply = bus.call(call, QDBus::Block, 5000);
    ::close(fds[1]);
    QByteArray payload;
    char buffer[65536];
    for (;;)
    {
        const ssize_t read = ::read(fds[0], buffer, sizeof(buffer));
        if (read <= 0)
        {
            break;
        }
        payload.append(buffer, static_cast<int>(read));
    }
    ::close(fds[0]);
    if (reply.type() == QDBusMessage::ErrorMessage)
    {
        if (error)
        {
            *error = QStringLiteral("KWin 截图失败: %1").arg(reply.errorMessage());
        }
        return false;
    }
    if (payload.size() < 16)
    {
        if (error)
        {
            *error = QStringLiteral("KWin 截图数据为空");
        }
        return false;
    }
    QDataStream stream(&payload, QIODevice::ReadOnly);
    quint32 width = 0;
    quint32 height = 0;
    quint32 format = 0;
    quint32 stride = 0;
    stream >> width >> height >> format >> stride;
    const qint64 expected = qint64(stride) * qint64(height);
    if (width == 0 || height == 0 || stride < width * 4 || payload.size() < 16 + expected)
    {
        if (error)
        {
            *error = QStringLiteral("KWin 截图数据格式异常");
        }
        return false;
    }
    QImage::Format imageFormat = static_cast<QImage::Format>(format);
    switch (imageFormat)
    {
    case QImage::Format_ARGB32:
    case QImage::Format_ARGB32_Premultiplied:
    case QImage::Format_RGB32:
    case QImage::Format_RGBA8888:
    case QImage::Format_RGBA8888_Premultiplied:
    case QImage::Format_RGBX8888:
        break;
    default:
        imageFormat = QImage::Format_ARGB32;
        break;
    }
    QImage image(static_cast<int>(width), static_cast<int>(height), imageFormat);
    if (image.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("KWin 截图创建图像失败");
        }
        return false;
    }
    const char* source = payload.constData() + 16;
    for (quint32 row = 0; row < height; ++row)
    {
        std::memcpy(image.scanLine(static_cast<int>(row)), source + qint64(row) * stride, width * 4);
    }
    *out = image;
    return true;
}

bool snapCoveGrimAvailable()
{
    if (QStandardPaths::findExecutable(QStringLiteral("grim")).isEmpty())
    {
        return false;
    }
    const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP").toLower();
    return !desktop.contains(QStringLiteral("gnome")) && !desktop.contains(QStringLiteral("kde")) &&
           !desktop.contains(QStringLiteral("plasma")) && !desktop.contains(QStringLiteral("unity"));
}

bool snapCoveTakeGrimScreenshot(const QRect& area, bool includeCursor, QImage* out, QString* error)
{
    const QString program = QStandardPaths::findExecutable(QStringLiteral("grim"));
    if (program.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("未找到 grim");
        }
        return false;
    }
    QStringList args;
    if (!area.isEmpty())
    {
        args << QStringLiteral("-g")
             << QStringLiteral("%1,%2 %3x%4")
                    .arg(area.x())
                    .arg(area.y())
                    .arg(area.width())
                    .arg(area.height());
    }
    if (includeCursor)
    {
        args << QStringLiteral("-c");
    }
    args << QStringLiteral("-t") << QStringLiteral("png") << QStringLiteral("-");
    QProcess process;
    process.start(program, args);
    if (!process.waitForStarted(3000))
    {
        if (error)
        {
            *error = QStringLiteral("启动 grim 失败");
        }
        return false;
    }
    if (!process.waitForFinished(8000))
    {
        process.kill();
        process.waitForFinished(1000);
        if (error)
        {
            *error = QStringLiteral("grim 执行超时");
        }
        return false;
    }
    const QImage image = QImage::fromData(process.readAllStandardOutput(), "PNG");
    if (image.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("grim 未返回图像: %1")
                         .arg(QString::fromLocal8Bit(process.readAllStandardError()).trimmed());
        }
        return false;
    }
    *out = image;
    return true;
}

bool snapCoveShellScreenshotAvailable()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface())
    {
        return false;
    }
    return bus.interface()->isServiceRegistered(QStringLiteral("org.gnome.Shell.Screenshot"));
}

bool snapCoveTakeShellScreenshot(const QString& path, bool includeCursor, QString* error)
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected() || !bus.interface())
    {
        if (error)
        {
            *error = QStringLiteral("无法连接会话总线");
        }
        return false;
    }

    bool ownedName = false;
    if (!bus.interface()->isServiceRegistered(QStringLiteral("org.gnome.Screenshot")))
    {
        ownedName = bus.registerService(QStringLiteral("org.gnome.Screenshot"));
    }

    QDBusMessage message = QDBusMessage::createMethodCall(
        QStringLiteral("org.gnome.Shell.Screenshot"),
        QStringLiteral("/org/gnome/Shell/Screenshot"),
        QStringLiteral("org.gnome.Shell.Screenshot"), QStringLiteral("Screenshot"));
    message << includeCursor << false << path;

    const QDBusMessage reply = bus.call(message, QDBus::Block, 8000);
    if (ownedName)
    {
        bus.unregisterService(QStringLiteral("org.gnome.Screenshot"));
    }

    if (reply.type() == QDBusMessage::ErrorMessage)
    {
        if (QFileInfo::exists(path))
        {
            return true;
        }
        if (error)
        {
            *error = QStringLiteral("Shell 截图失败: %1").arg(reply.errorMessage());
        }
        return false;
    }

    for (int attempt = 0; attempt < 40 && !QFileInfo::exists(path); ++attempt)
    {
        QThread::msleep(25);
    }

    const QVariantList arguments = reply.arguments();
    if (!arguments.isEmpty() && !arguments.first().toBool())
    {
        if (error)
        {
            *error = QStringLiteral("Shell 截图未成功");
        }
        return false;
    }
    if (!QFileInfo::exists(path))
    {
        if (error)
        {
            *error = QStringLiteral("Shell 截图未生成文件");
        }
        return false;
    }
    return true;
}

QImage snapCoveCropForScreen(const QImage& full, const SnapCoveScreenInfo& screen)
{
    if (full.isNull())
    {
        return {};
    }
    const QRect target(screen.geometryPx.topLeft(), screen.geometryPx.size());
    QRect source = target.intersected(full.rect());
    if (source.isEmpty())
    {
        source = full.rect();
    }
    QImage crop = full.copy(source);
    if (!screen.geometryPx.isEmpty() && crop.size() != screen.geometryPx.size())
    {
        crop = crop.scaled(screen.geometryPx.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    return crop;
}

class SnapCovePortalExecutor
{
  public:
    ~SnapCovePortalExecutor() { stop(); }

    template <typename Fn> void runSync(Fn&& fn)
    {
        QMutexLocker locker(&mutex_);
        if (!thread_.joinable())
        {
            stopping_ = false;
            thread_ = std::thread([this] { threadMain(); });
        }
        task_ = std::function<void()>(std::forward<Fn>(fn));
        hasTask_ = true;
        done_ = false;
        cond_.wakeAll();
        while (!done_)
        {
            cond_.wait(&mutex_);
        }
    }

    QDBusConnection connection() const
    {
        QMutexLocker locker(&mutex_);
        if (bus_)
        {
            return *bus_;
        }
        return QDBusConnection(QStringLiteral("snapcove-wayland-portal"));
    }

    void stop()
    {
        {
            QMutexLocker locker(&mutex_);
            stopping_ = true;
            cond_.wakeAll();
        }
        if (thread_.joinable())
        {
            thread_.join();
        }
    }

  private:
    void threadMain()
    {
        const QString name = QStringLiteral("snapcove-wayland-portal");
        const QDBusConnection bus = QDBusConnection::connectToBus(QDBusConnection::SessionBus, name);
        {
            QMutexLocker locker(&mutex_);
            bus_ = bus;
        }
        QMutexLocker locker(&mutex_);
        for (;;)
        {
            while (!hasTask_ && !stopping_)
            {
                cond_.wait(&mutex_);
            }
            if (hasTask_)
            {
                std::function<void()> task = std::move(task_);
                task_ = nullptr;
                hasTask_ = false;
                locker.unlock();
                task();
                locker.relock();
                done_ = true;
                cond_.wakeAll();
            }
            if (stopping_)
            {
                break;
            }
        }
        locker.unlock();
        QDBusConnection::disconnectFromBus(name);
    }

    mutable QMutex mutex_;
    QWaitCondition cond_;
    std::function<void()> task_;
    bool hasTask_ = false;
    bool done_ = false;
    bool stopping_ = false;
    std::optional<QDBusConnection> bus_;
    std::thread thread_;
};

struct SnapCovePortalStream
{
    uint nodeId = 0;
    QString id;
    QPoint position;
    QSize size;
    bool hasPosition = false;
    bool hasSize = false;
};

bool snapCoveParsePortalStreams(const QVariant& value, QVector<SnapCovePortalStream>* streams)
{
    if (!value.isValid() || value.userType() != qMetaTypeId<QDBusArgument>())
    {
        return false;
    }
    const QDBusArgument arg = value.value<QDBusArgument>();
    arg.beginArray();
    while (!arg.atEnd())
    {
        arg.beginStructure();
        uint nodeId = 0;
        QVariantMap props;
        arg >> nodeId;
        arg >> props;
        arg.endStructure();
        SnapCovePortalStream stream;
        stream.nodeId = nodeId;
        stream.id = props.value(QStringLiteral("id")).toString();
        stream.position = snapCovePointFromVariant(props.value(QStringLiteral("position")),
                                                   &stream.hasPosition);
        stream.size = snapCoveSizeFromVariant(props.value(QStringLiteral("size")), &stream.hasSize);
        streams->append(stream);
    }
    arg.endArray();
    return !streams->isEmpty();
}

}

struct SnapCoveWaylandCaptureBackend::Impl
{
    enum Mode
    {
        ModeUnavailable = 0,
        ModeShellDBus,
        ModeGnomeScreenshot,
        ModePortalScreenCast,
        ModePortalScreenshot,
        ModeKwinShot2,
        ModeGrim
    };

    struct WaylandFrame
    {
        QImage image;
        QImage cursorImage;
        QPoint cursorPos;
        QPoint cursorHotspot;
        quint64 serial = 0;
    };

#if defined(SNAPCOVE_HAVE_PIPEWIRE)
    struct PwStreamState
    {
        Impl* self = nullptr;
        int index = 0;
        uint32_t nodeId = 0;
        pw_stream* stream = nullptr;
        spa_hook listener{};
        uint32_t format = 0;
        int width = 0;
        int height = 0;
    };
#endif

    QMutex captureMutex;
    int resolvedMode = -1;
    QString resolvedReason;

    SnapCovePortalExecutor portalExecutor;
    bool portalSessionReady = false;
    QString portalSessionHandle;
    QVector<SnapCovePortalStream> portalStreams;
    bool fastCastPreferred = snapCoveFastCastEnabled();
    bool fastCastBlocked = false;
    bool warmCastLogged = false;
    int fastCastIdleSeconds = snapCoveFastCastIdleSeconds();
    std::thread fastCastIdleThread;
    std::atomic<bool> fastCastIdleStop{false};
    std::atomic<qint64> fastCastLastUseMs{0};

    QMutex frameMutex;
    QWaitCondition frameCond;
    QVector<WaylandFrame> frames;

#if defined(SNAPCOVE_HAVE_PIPEWIRE)
    std::thread pwThread;
    std::atomic<bool> pwStop{false};
    pw_main_loop* pwLoop = nullptr;
    QMutex pwMutex;
    QString pwError;
#endif

    ~Impl()
    {
        fastCastIdleStop = true;
        if (fastCastIdleThread.joinable())
        {
            fastCastIdleThread.join();
        }
        snapCoveReleasePortal();
    }

    void snapCoveTouchCastUse()
    {
        if (fastCastIdleSeconds <= 0)
        {
            return;
        }
        fastCastLastUseMs = QDateTime::currentMSecsSinceEpoch();
        if (!fastCastIdleThread.joinable())
        {
            fastCastIdleStop = false;
            fastCastIdleThread = std::thread([this] { snapCoveIdleWatchLoop(); });
        }
    }

    void snapCoveIdleWatchLoop()
    {
        while (!fastCastIdleStop.load())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            if (fastCastIdleStop.load())
            {
                break;
            }
            const qint64 last = fastCastLastUseMs.load();
            if (last <= 0)
            {
                continue;
            }
            if (QDateTime::currentMSecsSinceEpoch() - last < qint64(fastCastIdleSeconds) * 1000)
            {
                continue;
            }
            QMutexLocker locker(&captureMutex);
            if (!portalSessionReady)
            {
                fastCastLastUseMs = 0;
                continue;
            }
            snapCoveReleasePortal();
            fastCastLastUseMs = 0;
            SNAPCOVE_LOG_INFO(logcategory::Capture,
                              QStringLiteral("常驻屏幕共享空闲 %1 秒，已停止共享")
                                  .arg(fastCastIdleSeconds));
        }
    }

    int snapCoveResolveMode()
    {
        if (resolvedMode >= 0)
        {
            return resolvedMode;
        }
        resolvedMode = ModeUnavailable;
        resolvedReason = QStringLiteral("当前不是 Wayland 会话");
        if (!snapCoveIsWaylandSession())
        {
            return resolvedMode;
        }
        const QString overrideMode =
            qEnvironmentVariable("SNAPCOVE_WAYLAND_CAPTURE").trimmed().toLower();
        const bool hasGnomeShot =
            !QStandardPaths::findExecutable(QStringLiteral("gnome-screenshot")).isEmpty();
        bool hasPortalCast = false;
        bool hasPortalShot = false;
        const bool hasPipeWire =
#if defined(SNAPCOVE_HAVE_PIPEWIRE)
            true;
#else
            false;
#endif
        if (overrideMode.isEmpty() || overrideMode == QStringLiteral("auto"))
        {
            hasPortalCast = snapCovePortalHasInterface(QStringLiteral("org.freedesktop.portal.ScreenCast"));
            hasPortalShot = snapCovePortalHasInterface(QStringLiteral("org.freedesktop.portal.Screenshot"));
            if (snapCoveKwinScreenshotAvailable())
            {
                resolvedMode = ModeKwinShot2;
                resolvedReason.clear();
                return resolvedMode;
            }
            if (snapCoveGrimAvailable())
            {
                resolvedMode = ModeGrim;
                resolvedReason.clear();
                return resolvedMode;
            }
            const bool fastCastAllowed =
                hasPortalCast && hasPipeWire && fastCastPreferred && !fastCastBlocked &&
                (!snapCoveFastCastToken().isEmpty() || !snapCoveFastCastDeclined());
            if (fastCastAllowed)
            {
                resolvedMode = ModePortalScreenCast;
                resolvedReason.clear();
                return resolvedMode;
            }
            if (snapCoveShellScreenshotAvailable())
            {
                resolvedMode = ModeShellDBus;
                resolvedReason.clear();
                return resolvedMode;
            }
            if (hasGnomeShot)
            {
                resolvedMode = ModeGnomeScreenshot;
                resolvedReason.clear();
                return resolvedMode;
            }
            if (hasPortalCast && hasPipeWire)
            {
                resolvedMode = ModePortalScreenCast;
                resolvedReason.clear();
            }
            else if (hasPortalShot)
            {
                resolvedMode = ModePortalScreenshot;
                resolvedReason.clear();
            }
            else
            {
                resolvedReason = QStringLiteral("Wayland 会话没有可用的截屏方式");
            }
            return resolvedMode;
        }
        if (overrideMode == QStringLiteral("shell") ||
            overrideMode == QStringLiteral("shell-dbus"))
        {
            if (snapCoveShellScreenshotAvailable())
            {
                resolvedMode = ModeShellDBus;
                resolvedReason.clear();
            }
            else
            {
                resolvedReason = QStringLiteral("Shell 截图接口不可用");
            }
            return resolvedMode;
        }
        if (overrideMode == QStringLiteral("gnome-screenshot"))
        {
            if (hasGnomeShot)
            {
                resolvedMode = ModeGnomeScreenshot;
                resolvedReason.clear();
            }
            else
            {
                resolvedReason = QStringLiteral("未找到 gnome-screenshot 可执行文件");
            }
            return resolvedMode;
        }
        if (overrideMode == QStringLiteral("portal") ||
            overrideMode == QStringLiteral("portal-screencast") ||
            overrideMode == QStringLiteral("fast") || overrideMode == QStringLiteral("fast-cast") ||
            overrideMode == QStringLiteral("cast"))
        {
            if (!hasPipeWire)
            {
                resolvedReason = QStringLiteral("未编译 PipeWire 支持");
            }
            else if (!snapCovePortalHasInterface(QStringLiteral("org.freedesktop.portal.ScreenCast")))
            {
                resolvedReason = QStringLiteral("门户不支持 ScreenCast 接口");
            }
            else
            {
                resolvedMode = ModePortalScreenCast;
                resolvedReason.clear();
            }
            return resolvedMode;
        }
        if (overrideMode == QStringLiteral("portal-screenshot"))
        {
            if (snapCovePortalHasInterface(QStringLiteral("org.freedesktop.portal.Screenshot")))
            {
                resolvedMode = ModePortalScreenshot;
                resolvedReason.clear();
            }
            else
            {
                resolvedReason = QStringLiteral("门户不支持 Screenshot 接口");
            }
            return resolvedMode;
        }
        resolvedReason = QStringLiteral("未知的 SNAPCOVE_WAYLAND_CAPTURE 取值: %1").arg(overrideMode);
        return resolvedMode;
    }

    void snapCoveReleasePortal()
    {
#if defined(SNAPCOVE_HAVE_PIPEWIRE)
        pwStop = true;
        {
            QMutexLocker locker(&pwMutex);
            if (pwLoop)
            {
                pw_main_loop_quit(pwLoop);
            }
        }
        if (pwThread.joinable())
        {
            pwThread.join();
        }
        pwError.clear();
#endif
        {
            QMutexLocker locker(&frameMutex);
            frames.clear();
            portalStreams.clear();
        }
        snapcove::snapCoveTrimProcessMemory();
        if (portalSessionReady)
        {
            const QString session = portalSessionHandle;
            portalExecutor.runSync([this, session] {
                QDBusConnection bus = portalExecutor.connection();
                if (!bus.isConnected())
                {
                    return;
                }
                QDBusMessage msg = QDBusMessage::createMethodCall(
                    QString::fromLatin1(kPortalService), session,
                    QStringLiteral("org.freedesktop.portal.Session"), QStringLiteral("Close"));
                bus.call(msg, QDBus::Block, 5000);
            });
        }
        portalSessionReady = false;
        portalSessionHandle.clear();
        portalStreams.clear();
        portalExecutor.stop();
    }

    bool snapCoveRequestPortalScreenshot(QImage* image, QString* error)
    {
        QDBusConnection bus = portalExecutor.connection();
        if (!bus.isConnected())
        {
            if (error)
            {
                *error = QStringLiteral("无法连接会话总线");
            }
            return false;
        }
        uint response = 0;
        QVariantMap results;
        QString message;
        if (!snapCovePortalRequest(bus, QStringLiteral("org.freedesktop.portal.Screenshot"),
                                   QStringLiteral("Screenshot"), {QString()}, {}, 120000, &response,
                                   &results, &message))
        {
            if (error)
            {
                *error = QStringLiteral("门户截图失败: %1").arg(message);
            }
            return false;
        }
        const QString uri = results.value(QStringLiteral("uri")).toString();
        if (uri.isEmpty())
        {
            if (error)
            {
                *error = QStringLiteral("门户截图未返回文件");
            }
            return false;
        }
        const QString local = QUrl(uri).toLocalFile();
        QImage shot(local);
        if (shot.isNull())
        {
            if (error)
            {
                *error = QStringLiteral("读取门户截图文件失败");
            }
            return false;
        }
        QFile::remove(local);
        *image = shot;
        return true;
    }

    bool snapCoveStartPortalSession(QString* error)
    {
        if (portalSessionReady)
        {
            return true;
        }
        QDBusConnection bus = portalExecutor.connection();
        if (!bus.isConnected())
        {
            if (error)
            {
                *error = QStringLiteral("无法连接会话总线");
            }
            return false;
        }
        uint response = 0;
        QVariantMap results;
        QString message;
        QVariantMap createOptions;
        createOptions.insert(QStringLiteral("session_handle_token"), snapCovePortalToken());
        if (!snapCovePortalRequest(bus, QStringLiteral("org.freedesktop.portal.ScreenCast"),
                                   QStringLiteral("CreateSession"), {}, createOptions, 25000,
                                   &response, &results, &message))
        {
            if (error)
            {
                *error = QStringLiteral("创建屏幕共享会话失败: %1").arg(message);
            }
            return false;
        }
        const QString session = snapCoveObjectPathText(results.value(QStringLiteral("session_handle")));
        if (session.isEmpty())
        {
            if (error)
            {
                *error = QStringLiteral("屏幕共享会话句柄为空");
            }
            return false;
        }
        auto fail = [&](const QString& text) {
            QDBusMessage close = QDBusMessage::createMethodCall(
                QString::fromLatin1(kPortalService), session,
                QStringLiteral("org.freedesktop.portal.Session"), QStringLiteral("Close"));
            bus.call(close, QDBus::Block, 5000);
            if (error)
            {
                *error = text;
            }
            return false;
        };

        QVariantMap selectOptions;
        selectOptions.insert(QStringLiteral("types"), uint(1));
        selectOptions.insert(QStringLiteral("multiple"), true);
        selectOptions.insert(QStringLiteral("cursor_mode"), uint(4));
        selectOptions.insert(QStringLiteral("persist_mode"), uint(2));
        const QString restoreToken = snapCoveFastCastToken();
        if (!restoreToken.isEmpty())
        {
            selectOptions.insert(QStringLiteral("restore_token"), restoreToken);
        }
        if (!snapCovePortalRequest(bus, QStringLiteral("org.freedesktop.portal.ScreenCast"),
                                   QStringLiteral("SelectSources"),
                                   {QVariant::fromValue(QDBusObjectPath(session))}, selectOptions,
                                   60000, &response, &results, &message))
        {
            return fail(QStringLiteral("选择共享源失败: %1").arg(message));
        }

        QVector<SnapCovePortalStream> streams;
        if (!snapCovePortalRequest(
                bus, QStringLiteral("org.freedesktop.portal.ScreenCast"), QStringLiteral("Start"),
                {QVariant::fromValue(QDBusObjectPath(session)), QString()}, {}, 120000, &response,
                &results, &message, [&streams](const QVariantMap& map) {
                    snapCoveParsePortalStreams(map.value(QStringLiteral("streams")), &streams);
                }))
        {
            return fail(QStringLiteral("启动屏幕共享失败: %1").arg(message));
        }

        const QString newToken = results.value(QStringLiteral("restore_token")).toString();
        if (!newToken.isEmpty())
        {
            snapCoveStoreFastCastToken(newToken);
        }

        if (streams.isEmpty())
        {
            return fail(QStringLiteral("屏幕共享未返回可用流"));
        }

#if defined(SNAPCOVE_HAVE_PIPEWIRE)
        QDBusMessage msg = QDBusMessage::createMethodCall(
            QString::fromLatin1(kPortalService), QString::fromLatin1(kPortalPath),
            QStringLiteral("org.freedesktop.portal.ScreenCast"), QStringLiteral("OpenPipeWireRemote"));
        msg << QVariant::fromValue(QDBusObjectPath(session));
        msg << QVariantMap();
        const QDBusMessage reply = bus.call(msg, QDBus::Block, 25000);
        if (reply.type() == QDBusMessage::ErrorMessage || reply.arguments().isEmpty())
        {
            return fail(QStringLiteral("打开 PipeWire 远程失败: %1").arg(reply.errorMessage()));
        }
        const QDBusUnixFileDescriptor descriptor =
            reply.arguments().constFirst().value<QDBusUnixFileDescriptor>();
        if (!descriptor.isValid())
        {
            return fail(QStringLiteral("打开 PipeWire 远程失败: 无效文件描述符"));
        }
        const int dupFd = ::dup(descriptor.fileDescriptor());
        if (dupFd < 0)
        {
            return fail(QStringLiteral("复制 PipeWire 文件描述符失败"));
        }
        QVector<uint32_t> nodes;
        for (const SnapCovePortalStream& stream : streams)
        {
            nodes.append(stream.nodeId);
        }
        {
            QMutexLocker locker(&frameMutex);
            frames.clear();
        }
        pwStop = false;
        pwError.clear();
        if (pwThread.joinable())
        {
            pwThread.join();
        }
        pwThread = std::thread([this, dupFd, nodes] { snapCovePwThreadMain(dupFd, nodes); });
        portalStreams = streams;
        portalSessionHandle = session;
        portalSessionReady = true;
        return true;
#else
        Q_UNUSED(streams)
        return fail(QStringLiteral("未编译 PipeWire 支持"));
#endif
    }

    int snapCoveStreamIndexForScreen(const SnapCoveScreenInfo& screen) const
    {
        const QVector<SnapCovePortalStream>& streams = portalStreams;
        for (int i = 0; i < streams.size(); ++i)
        {
            if (streams[i].hasPosition && streams[i].position == screen.geometryDip.topLeft() &&
                (!streams[i].hasSize || streams[i].size == screen.geometryDip.size()))
            {
                return i;
            }
        }
        for (int i = 0; i < streams.size(); ++i)
        {
            if (streams[i].hasPosition && streams[i].position == screen.geometryPx.topLeft() &&
                (!streams[i].hasSize || streams[i].size == screen.geometryPx.size()))
            {
                return i;
            }
        }
        if (streams.size() == 1)
        {
            return 0;
        }
        for (int i = 0; i < streams.size(); ++i)
        {
            if (streams[i].hasSize && streams[i].size == screen.geometryPx.size())
            {
                return i;
            }
        }
        for (int i = 0; i < streams.size(); ++i)
        {
            if (streams[i].hasSize && streams[i].size == screen.geometryDip.size())
            {
                return i;
            }
        }
        return -1;
    }

    bool snapCoveTakeFrame(int index, const SnapCoveCaptureOptions& options, bool includeCursor,
                           QImage* out, QString* error, bool waitForFresh)
    {
        QMutexLocker locker(&frameMutex);
        const bool hadFrame = index < frames.size() && !frames[index].image.isNull();
        const quint64 baseline = hadFrame ? frames[index].serial : 0;
        const qint64 budget = hadFrame ? (waitForFresh ? 150 : 2)
                                       : qMax(options.timeoutMs, 1500);
        const qint64 deadline = QDateTime::currentMSecsSinceEpoch() + budget;
        for (;;)
        {
#if defined(SNAPCOVE_HAVE_PIPEWIRE)
            if (!pwError.isEmpty())
            {
                if (error)
                {
                    *error = pwError;
                }
                return false;
            }
#endif
            const bool ready = index < frames.size() && !frames[index].image.isNull() &&
                               (hadFrame ? frames[index].serial > baseline : true);
            if (ready)
            {
                break;
            }
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            if (now >= deadline)
            {
                break;
            }
            frameCond.wait(&frameMutex, static_cast<unsigned long>(deadline - now));
        }
        if (index >= frames.size() || frames[index].image.isNull())
        {
            if (error)
            {
#if defined(SNAPCOVE_HAVE_PIPEWIRE)
                *error = pwError.isEmpty() ? QStringLiteral("等待屏幕帧超时") : pwError;
#else
                *error = QStringLiteral("等待屏幕帧超时");
#endif
            }
            return false;
        }
        const WaylandFrame frame = frames[index];
        locker.unlock();
        QImage image = frame.image;
        if (includeCursor && !frame.cursorImage.isNull())
        {
            QPainter painter(&image);
            painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
            painter.drawImage(frame.cursorPos - frame.cursorHotspot, frame.cursorImage);
        }
        *out = image;
        return true;
    }

#if defined(SNAPCOVE_HAVE_PIPEWIRE)
    static QImage::Format snapCoveFormatForSpa(uint32_t format)
    {
        switch (format)
        {
        case SPA_VIDEO_FORMAT_BGRx:
        case SPA_VIDEO_FORMAT_xRGB:
            return QImage::Format_RGB32;
        case SPA_VIDEO_FORMAT_BGRA:
            return QImage::Format_ARGB32;
        case SPA_VIDEO_FORMAT_RGBx:
        case SPA_VIDEO_FORMAT_RGBA:
            return QImage::Format_RGBA8888;
        case SPA_VIDEO_FORMAT_xBGR:
            return QImage::Format_RGBX8888;
        default:
            return QImage::Format_Invalid;
        }
    }

    static void snapCovePwOnStateChanged(void* data, pw_stream_state old, pw_stream_state state,
                                         const char* error)
    {
        Q_UNUSED(old)
        auto* st = static_cast<PwStreamState*>(data);
        Impl* self = st->self;
        if (state == PW_STREAM_STATE_ERROR)
        {
            QMutexLocker locker(&self->frameMutex);
            if (self->pwError.isEmpty())
            {
                self->pwError = error ? QString::fromUtf8(error) : QStringLiteral("PipeWire 流错误");
            }
            self->frameCond.wakeAll();
        }
    }

    static void snapCovePwOnParamChanged(void* data, uint32_t id, const spa_pod* param)
    {
        auto* st = static_cast<PwStreamState*>(data);
        if (id != SPA_PARAM_Format || !param)
        {
            return;
        }
        spa_video_info_raw info{};
        if (spa_format_video_raw_parse(param, &info) < 0)
        {
            return;
        }
        st->format = info.format;
        st->width = static_cast<int>(info.size.width);
        st->height = static_cast<int>(info.size.height);
    }

    static void snapCovePwOnProcess(void* data)
    {
        auto* st = static_cast<PwStreamState*>(data);
        Impl* self = st->self;
        pw_buffer* buffer = pw_stream_dequeue_buffer(st->stream);
        if (!buffer)
        {
            return;
        }
        if (buffer->buffer && buffer->buffer->n_datas > 0)
        {
            self->snapCoveStoreFrame(*st, *buffer->buffer);
        }
        pw_stream_queue_buffer(st->stream, buffer);
    }

    void snapCoveStoreFrame(const PwStreamState& state, const spa_buffer& buffer)
    {
        const spa_data& data = buffer.datas[0];
        if (!data.data || !data.chunk || data.chunk->size <= 0)
        {
            return;
        }
        const int width = state.width;
        const int height = state.height;
        const QImage::Format format = snapCoveFormatForSpa(state.format);
        if (width <= 0 || height <= 0 || format == QImage::Format_Invalid)
        {
            return;
        }
        const qint64 stride = data.chunk->stride;
        const qint64 absStride = stride >= 0 ? stride : -stride;
        const qint64 rowBytes = qint64(width) * 4;
        if (absStride < rowBytes)
        {
            return;
        }
        const uchar* base = static_cast<const uchar*>(data.data) + data.chunk->offset;
        const uchar* first = stride >= 0 ? base : base + qint64(height - 1) * absStride;
        QImage image(width, height, format);
        if (image.isNull())
        {
            return;
        }
        for (int y = 0; y < height; ++y)
        {
            std::memcpy(image.scanLine(y), first + qint64(y) * stride, static_cast<size_t>(rowBytes));
        }

        QImage cursorImage;
        QPoint cursorPos;
        QPoint cursorHotspot;
        const void* metaPtr =
            spa_buffer_find_meta_data(&buffer, SPA_META_Cursor, sizeof(spa_meta_cursor));
        const spa_meta_cursor* cursor = static_cast<const spa_meta_cursor*>(metaPtr);
        if (cursor && cursor->id != 0)
        {
            cursorPos = QPoint(cursor->position.x, cursor->position.y);
            cursorHotspot = QPoint(cursor->hotspot.x, cursor->hotspot.y);
            if (cursor->bitmap_offset >= sizeof(spa_meta_cursor))
            {
                const spa_meta_bitmap* bitmap = reinterpret_cast<const spa_meta_bitmap*>(
                    reinterpret_cast<const uint8_t*>(cursor) + cursor->bitmap_offset);
                const QImage::Format cursorFormat = snapCoveFormatForSpa(bitmap->format);
                if (cursorFormat != QImage::Format_Invalid &&
                    bitmap->offset >= sizeof(spa_meta_bitmap) && bitmap->size.width > 0 &&
                    bitmap->size.height > 0)
                {
                    const uchar* cursorData =
                        reinterpret_cast<const uchar*>(bitmap) + bitmap->offset;
                    const int cw = static_cast<int>(bitmap->size.width);
                    const int ch = static_cast<int>(bitmap->size.height);
                    const qint64 cstride = bitmap->stride >= 0 ? bitmap->stride : -bitmap->stride;
                    if (cstride >= qint64(cw) * 4)
                    {
                        QImage shot(cw, ch, cursorFormat);
                        if (!shot.isNull())
                        {
                            for (int y = 0; y < ch; ++y)
                            {
                                std::memcpy(shot.scanLine(y),
                                            cursorData + qint64(y) * bitmap->stride,
                                            static_cast<size_t>(qint64(cw) * 4));
                            }
                            cursorImage = shot;
                        }
                    }
                }
            }
        }

        QMutexLocker locker(&frameMutex);
        if (frames.size() <= state.index)
        {
            frames.resize(state.index + 1);
        }
        WaylandFrame& frame = frames[state.index];
        frame.image = image;
        if (!cursorImage.isNull())
        {
            frame.cursorImage = cursorImage;
        }
        if (cursor && cursor->id != 0)
        {
            frame.cursorPos = cursorPos;
            frame.cursorHotspot = cursorHotspot;
        }
        frame.serial += 1;
        frameCond.wakeAll();
    }

    void snapCovePwThreadMain(int fd, QVector<uint32_t> nodes)
    {
        pw_init(nullptr, nullptr);
        pw_main_loop* loop = pw_main_loop_new(nullptr);
        {
            QMutexLocker locker(&pwMutex);
            pwLoop = loop;
        }
        pw_context* context = pw_context_new(pw_main_loop_get_loop(loop), nullptr, 0);
        pw_core* core = nullptr;
        if (!context)
        {
            setPwError(QStringLiteral("创建 PipeWire 上下文失败"));
            ::close(fd);
        }
        else
        {
            core = pw_context_connect_fd(context, fd, nullptr, 0);
            if (!core)
            {
                setPwError(QStringLiteral("连接 PipeWire 失败"));
            }
        }
        std::vector<std::unique_ptr<PwStreamState>> states;
        if (core)
        {
            for (int i = 0; i < nodes.size(); ++i)
            {
                auto state = std::make_unique<PwStreamState>();
                state->self = this;
                state->index = i;
                state->nodeId = nodes.at(i);
                pw_properties* props =
                    pw_properties_new(PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CATEGORY, "Capture",
                                      PW_KEY_MEDIA_ROLE, "Screen", nullptr);
                state->stream = pw_stream_new(core, "snapcove-capture", props);
                if (!state->stream)
                {
                    continue;
                }
                pw_stream_events events{};
                events.version = PW_VERSION_STREAM_EVENTS;
                events.state_changed = &Impl::snapCovePwOnStateChanged;
                events.param_changed = &Impl::snapCovePwOnParamChanged;
                events.process = &Impl::snapCovePwOnProcess;
                pw_stream_add_listener(state->stream, &state->listener, &events, state.get());
                uint8_t podBuffer[1024];
                spa_pod_builder builder = SPA_POD_BUILDER_INIT(podBuffer, sizeof(podBuffer));
                const spa_pod* param = reinterpret_cast<const spa_pod*>(spa_pod_builder_add_object(
                    &builder, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat, SPA_FORMAT_mediaType,
                    SPA_POD_Id(SPA_MEDIA_TYPE_video), SPA_FORMAT_mediaSubtype,
                    SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw), SPA_FORMAT_VIDEO_format,
                    SPA_POD_CHOICE_ENUM_Id(6, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRx,
                                           SPA_VIDEO_FORMAT_BGRA, SPA_VIDEO_FORMAT_RGBx,
                                           SPA_VIDEO_FORMAT_RGBA, SPA_VIDEO_FORMAT_xRGB)));
                const int result = pw_stream_connect(
                    state->stream, PW_DIRECTION_INPUT, state->nodeId,
                    static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT |
                                                 PW_STREAM_FLAG_MAP_BUFFERS),
                    &param, 1);
                if (result < 0)
                {
                    setPwError(QStringLiteral("连接 PipeWire 流失败: %1").arg(result));
                }
                states.push_back(std::move(state));
            }
        }
        if (!pwStop.load() && pwErrorEmpty())
        {
            pw_main_loop_run(loop);
        }
        for (auto& state : states)
        {
            if (state->stream)
            {
                pw_stream_destroy(state->stream);
                state->stream = nullptr;
            }
        }
        states.clear();
        if (core)
        {
            pw_core_disconnect(core);
        }
        if (context)
        {
            pw_context_destroy(context);
        }
        pw_main_loop_destroy(loop);
        {
            QMutexLocker locker(&pwMutex);
            pwLoop = nullptr;
        }
        pw_deinit();
    }

    void setPwError(const QString& error)
    {
        QMutexLocker locker(&frameMutex);
        if (pwError.isEmpty())
        {
            pwError = error;
        }
        frameCond.wakeAll();
    }

    bool pwErrorEmpty()
    {
        QMutexLocker locker(&frameMutex);
        return pwError.isEmpty();
    }
#endif
};

SnapCoveWaylandCaptureBackend::SnapCoveWaylandCaptureBackend()
    : snapCoveImpl_(std::make_unique<Impl>())
{
}

SnapCoveWaylandCaptureBackend::~SnapCoveWaylandCaptureBackend() = default;

QString SnapCoveWaylandCaptureBackend::id() const
{
    return QStringLiteral("Wayland");
}

int SnapCoveWaylandCaptureBackend::priority() const
{
    return 80;
}

bool SnapCoveWaylandCaptureBackend::isAvailable(QString* reason) const
{
    const int mode = snapCoveImpl_->snapCoveResolveMode();
    if (mode == Impl::ModeUnavailable)
    {
        if (reason)
        {
            *reason = snapCoveImpl_->resolvedReason;
        }
        return false;
    }
    return true;
}

bool SnapCoveWaylandCaptureBackend::prewarm(const QVector<SnapCoveScreenInfo>& screens,
                                            QString* error)
{
    Q_UNUSED(screens)
    const int mode = snapCoveImpl_->snapCoveResolveMode();
    if (mode == Impl::ModeUnavailable)
    {
        if (error)
        {
            *error = snapCoveImpl_->resolvedReason;
        }
        return false;
    }
    return true;
}

void SnapCoveWaylandCaptureBackend::release()
{
    QMutexLocker locker(&snapCoveImpl_->captureMutex);
    snapCoveImpl_->snapCoveReleasePortal();
}

void SnapCoveWaylandCaptureBackend::invalidate()
{
    QMutexLocker locker(&snapCoveImpl_->captureMutex);
    snapCoveImpl_->snapCoveReleasePortal();
}

QVector<SnapCoveScreenCaptureResult>
SnapCoveWaylandCaptureBackend::captureScreens(const QVector<SnapCoveScreenInfo>& screens,
                                              const SnapCoveCaptureOptions& options)
{
    QMutexLocker locker(&snapCoveImpl_->captureMutex);
    QVector<SnapCoveScreenCaptureResult> results;
    results.reserve(screens.size());
    const int mode = snapCoveImpl_->snapCoveResolveMode();
    if (mode == Impl::ModeUnavailable)
    {
        for (const SnapCoveScreenInfo& screen : screens)
        {
            SnapCoveScreenCaptureResult result;
            result.screen = screen;
            result.backendId = id();
            result.error = snapCoveImpl_->resolvedReason;
            results.append(result);
        }
        return results;
    }

    if (mode == Impl::ModeShellDBus || mode == Impl::ModeGnomeScreenshot)
    {
        QElapsedTimer timer;
        timer.start();
        QImage full;
        QString error;
        const QString program = QStandardPaths::findExecutable(QStringLiteral("gnome-screenshot"));
        QTemporaryDir dir(QDir::tempPath() + QStringLiteral("/snapcove-shot-XXXXXX"));
        if (!dir.isValid())
        {
            error = QStringLiteral("创建临时目录失败");
        }
        else
        {
            const QString path = dir.filePath(QStringLiteral("shot.png"));
            const bool shellFirst = mode == Impl::ModeShellDBus ||
                                    (mode == Impl::ModeGnomeScreenshot &&
                                     snapCoveShellScreenshotAvailable());
            if (shellFirst)
            {
                for (int attempt = 0; attempt < 3 && full.isNull(); ++attempt)
                {
                    if (attempt > 0)
                    {
                        QThread::msleep(300);
                    }
                    QString shellError;
                    if (snapCoveTakeShellScreenshot(path, options.includeCursor, &shellError))
                    {
                        full = QImage(path);
                        if (full.isNull())
                        {
                            error = QStringLiteral("读取 Shell 截图输出失败");
                        }
                        else
                        {
                            error.clear();
                        }
                    }
                    else
                    {
                        error = shellError;
                    }
                }
                if (!full.isNull())
                {
                    SNAPCOVE_LOG_INFO(logcategory::Capture,
                                      QStringLiteral("Wayland 截图使用 Shell D-Bus 接口（无闪光），耗时 %1ms")
                                          .arg(timer.elapsed()));
                }
            }
            if (full.isNull() && !program.isEmpty())
            {
                QStringList args;
                args << QStringLiteral("-f") << path;
                if (options.includeCursor)
                {
                    args << QStringLiteral("-p");
                }
                for (int attempt = 0; attempt < 3 && full.isNull(); ++attempt)
                {
                    if (attempt > 0)
                    {
                        QThread::msleep(400);
                    }
                    QProcess process;
                    process.start(program, args);
                    if (!process.waitForStarted(3000))
                    {
                        error = QStringLiteral("启动 gnome-screenshot 失败");
                        continue;
                    }
                    if (!process.waitForFinished(qMax(options.timeoutMs, 8000)))
                    {
                        process.kill();
                        process.waitForFinished(1000);
                        error = QStringLiteral("gnome-screenshot 执行超时");
                        continue;
                    }
                    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
                    {
                        error = QStringLiteral("gnome-screenshot 执行失败: %1")
                                    .arg(QString::fromLocal8Bit(process.readAllStandardError())
                                             .trimmed());
                        continue;
                    }
                    full = QImage(path);
                    error = full.isNull() ? QStringLiteral("读取 gnome-screenshot 输出失败")
                                          : QString();
                }
            }
            else if (full.isNull() && program.isEmpty())
            {
                error = QStringLiteral("未找到 gnome-screenshot");
            }
        }
        for (const SnapCoveScreenInfo& screen : screens)
        {
            SnapCoveScreenCaptureResult result;
            result.screen = screen;
            result.backendId = id();
            result.elapsedMs = timer.elapsed();
            if (!error.isEmpty())
            {
                result.error = error;
            }
            else
            {
                result.image = snapCoveCropForScreen(full, screen);
                if (result.image.isNull())
                {
                    result.error = QStringLiteral("截屏结果为空");
                }
            }
            results.append(result);
        }
        return results;
    }

    if (mode == Impl::ModeKwinShot2 || mode == Impl::ModeGrim)
    {
        QElapsedTimer timer;
        timer.start();
        QRect unionRect;
        for (const SnapCoveScreenInfo& screen : screens)
        {
            unionRect = unionRect.united(screen.geometryDip);
        }
        QImage full;
        QString error;
        const bool ok = mode == Impl::ModeKwinShot2
                            ? snapCoveTakeKwinScreenshot(unionRect, options.includeCursor, &full, &error)
                            : snapCoveTakeGrimScreenshot(unionRect, options.includeCursor, &full, &error);
        for (const SnapCoveScreenInfo& screen : screens)
        {
            SnapCoveScreenCaptureResult result;
            result.screen = screen;
            result.backendId = id();
            result.elapsedMs = timer.elapsed();
            if (!ok || full.isNull())
            {
                result.error = error.isEmpty() ? QStringLiteral("截屏结果为空") : error;
            }
            else
            {
                QRect source(screen.geometryDip.topLeft() - unionRect.topLeft(),
                             screen.geometryDip.size());
                if (unionRect.size() != full.size() && screens.size() == 1)
                {
                    source = full.rect();
                }
                QRect clipped = source.intersected(full.rect());
                if (clipped.isEmpty())
                {
                    clipped = full.rect();
                }
                QImage image = full.copy(clipped);
                if (!screen.geometryPx.isEmpty() && image.size() != screen.geometryPx.size())
                {
                    image = image.scaled(screen.geometryPx.size(), Qt::IgnoreAspectRatio,
                                         Qt::SmoothTransformation);
                }
                result.image = image;
            }
            results.append(result);
        }
        SNAPCOVE_LOG_INFO(logcategory::Capture,
                          QStringLiteral("Wayland 截图使用 %1，耗时 %2ms")
                              .arg(mode == Impl::ModeKwinShot2 ? QStringLiteral("KWin ScreenShot2")
                                                               : QStringLiteral("grim"))
                              .arg(timer.elapsed()));
        return results;
    }

    if (mode == Impl::ModePortalScreenshot)
    {
        QElapsedTimer timer;
        timer.start();
        QImage full;
        QString error;
        snapCoveImpl_->portalExecutor.runSync(
            [this, &full, &error] { snapCoveImpl_->snapCoveRequestPortalScreenshot(&full, &error); });
        for (const SnapCoveScreenInfo& screen : screens)
        {
            SnapCoveScreenCaptureResult result;
            result.screen = screen;
            result.backendId = id();
            result.elapsedMs = timer.elapsed();
            if (!error.isEmpty())
            {
                result.error = error;
            }
            else
            {
                result.image = snapCoveCropForScreen(full, screen);
                if (result.image.isNull())
                {
                    result.error = QStringLiteral("截屏结果为空");
                }
            }
            results.append(result);
        }
        return results;
    }

    QString sessionError;
    snapCoveImpl_->portalExecutor.runSync(
        [this, &sessionError] { snapCoveImpl_->snapCoveStartPortalSession(&sessionError); });
    if (!sessionError.isEmpty())
    {
        if (sessionError.contains(QStringLiteral("用户取消")))
        {
            snapCoveMarkFastCastDeclined();
        }
        snapCoveImpl_->fastCastBlocked = true;
        snapCoveImpl_->resolvedMode = -1;
        const int fallback = snapCoveImpl_->snapCoveResolveMode();
        if (fallback != Impl::ModeUnavailable && fallback != Impl::ModePortalScreenCast)
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("常驻屏幕共享不可用（%1），改用备用采集方式").arg(sessionError));
            return captureScreens(screens, options);
        }
        for (const SnapCoveScreenInfo& screen : screens)
        {
            SnapCoveScreenCaptureResult result;
            result.screen = screen;
            result.backendId = id();
            result.error = sessionError;
            results.append(result);
        }
        return results;
    }
    if (!snapCoveImpl_->warmCastLogged)
    {
        snapCoveImpl_->warmCastLogged = true;
        SNAPCOVE_LOG_INFO(logcategory::Capture,
                          QStringLiteral("Wayland 启用常驻屏幕共享采集（毫秒级，系统会显示屏幕共享指示，空闲 %1 秒后自动关闭）")
                              .arg(snapCoveImpl_->fastCastIdleSeconds));
    }
    for (const SnapCoveScreenInfo& screen : screens)
    {
        QElapsedTimer timer;
        timer.start();
        SnapCoveScreenCaptureResult result;
        result.screen = screen;
        result.backendId = id();
        const int index = snapCoveImpl_->snapCoveStreamIndexForScreen(screen);
        if (index < 0)
        {
            result.error = QStringLiteral("未找到匹配的共享屏幕流");
        }
        else
        {
            QImage image;
            QString error;
            if (snapCoveImpl_->snapCoveTakeFrame(index, options, options.includeCursor, &image,
                                                 &error, options.requireFreshFrame))
            {
                if (!screen.geometryPx.isEmpty() && image.size() != screen.geometryPx.size())
                {
                    image = image.scaled(screen.geometryPx.size(), Qt::IgnoreAspectRatio,
                                         Qt::SmoothTransformation);
                }
                result.image = image;
            }
            else
            {
                result.error = error;
            }
        }
        result.elapsedMs = timer.elapsed();
        results.append(result);
    }
    snapCoveImpl_->snapCoveTouchCastUse();
    return results;
}

}

#include "SnapCoveWaylandCaptureBackend.moc"
