// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 单实例互斥与唤醒实现

#include <snapcove/SnapCoveSingleInstanceGuard.h>

#include <snapcove/SnapCoveLog.h>

#include <QCryptographicHash>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QStandardPaths>

#include <utility>

namespace
{

constexpr int snapCoveInstanceProtocolVersion = 1;
constexpr int snapCoveMaxInstanceMessageBytes = 64 * 1024;

QByteArray snapCoveEncodeArguments(const QStringList& arguments)
{
    QJsonObject object;
    object.insert(QStringLiteral("protocol"), snapCoveInstanceProtocolVersion);
    object.insert(QStringLiteral("args"), QJsonArray::fromStringList(arguments));
    return QJsonDocument(object).toJson(QJsonDocument::Compact) + '\n';
}

bool snapCoveDecodeArguments(const QByteArray& data, QStringList* arguments)
{
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
    {
        return false;
    }
    const QJsonObject object = document.object();
    const int protocol =
        object.value(QStringLiteral("protocol")).toInt(snapCoveInstanceProtocolVersion);
    if (protocol != snapCoveInstanceProtocolVersion)
    {
        return false;
    }
    const QJsonValue argsValue = object.value(QStringLiteral("args"));
    if (!argsValue.isArray())
    {
        return false;
    }
    arguments->clear();
    for (const QJsonValue& value : argsValue.toArray())
    {
        if (!value.isString())
        {
            return false;
        }
        arguments->append(value.toString());
    }
    return true;
}

}

namespace snapcove
{

SnapCoveSingleInstanceGuard::SnapCoveSingleInstanceGuard(QString serverName, QObject* parent)
    : QObject(parent),
      snapCoveServerName_(serverName.isEmpty() ? defaultServerName() : std::move(serverName))
{
}

SnapCoveSingleInstanceGuard::~SnapCoveSingleInstanceGuard()
{
    if (snapCoveServer_)
    {
        snapCoveServer_->close();
        QLocalServer::removeServer(snapCoveServerName_);
    }
}

SnapCoveSingleInstanceGuard::Role
SnapCoveSingleInstanceGuard::acquire(const QStringList& forwardArgs, QString* error)
{
    if (snapCovePrimary_)
    {
        return Role::Primary;
    }

    if (sendToExisting(forwardArgs))
    {
        SNAPCOVE_LOG_INFO(logcategory::App, QStringLiteral("检测到已有实例，已转发命令: %1")
                                                .arg(forwardArgs.join(QLatin1Char(' '))));
        return Role::Secondary;
    }

    if (sendToExisting(forwardArgs))
    {
        SNAPCOVE_LOG_INFO(logcategory::App, QStringLiteral("重试后连接到已有实例，已转发命令: %1")
                                                .arg(forwardArgs.join(QLatin1Char(' '))));
        return Role::Secondary;
    }

    QLocalServer::removeServer(snapCoveServerName_);

    if (!snapCoveServer_)
    {
        snapCoveServer_ = new QLocalServer(this);
        connect(snapCoveServer_, &QLocalServer::newConnection, this,
                &SnapCoveSingleInstanceGuard::onNewConnection);
    }
    snapCoveServer_->setSocketOptions(QLocalServer::UserAccessOption);

    if (!snapCoveServer_->listen(snapCoveServerName_))
    {
        QLocalServer::removeServer(snapCoveServerName_);
        if (!snapCoveServer_->listen(snapCoveServerName_))
        {
            if (error)
            {
                *error = QStringLiteral("无法监听单实例服务 %1: %2")
                             .arg(snapCoveServerName_, snapCoveServer_->errorString());
            }
            return Role::Failed;
        }
    }

    snapCovePrimary_ = true;
    SNAPCOVE_LOG_INFO(logcategory::App,
                      QStringLiteral("单实例主进程已就绪: %1").arg(snapCoveServerName_));

    if (!forwardArgs.isEmpty())
    {
        snapCovePendingCommands_.append(forwardArgs);
        SNAPCOVE_LOG_INFO(
            logcategory::App,
            QStringLiteral("缓存首次启动命令: %1").arg(forwardArgs.join(QLatin1Char(' '))));
    }
    return Role::Primary;
}

bool SnapCoveSingleInstanceGuard::isPrimary() const
{
    return snapCovePrimary_;
}

QVector<QStringList> SnapCoveSingleInstanceGuard::takePendingCommands()
{
    QVector<QStringList> pending;
    pending.swap(snapCovePendingCommands_);
    return pending;
}

bool SnapCoveSingleInstanceGuard::forwardToRunningInstance(const QStringList& arguments)
{
    SnapCoveSingleInstanceGuard probe;
    return probe.sendToExisting(arguments);
}

QString SnapCoveSingleInstanceGuard::defaultServerName()
{
    const QString seed = QDir::homePath() + QLatin1Char('|') + qEnvironmentVariable("USERNAME") +
                         QLatin1Char('|') + QStringLiteral("SnapCove.SingleInstance");
    const QByteArray hash =
        QCryptographicHash::hash(seed.toUtf8(), QCryptographicHash::Sha1).toHex().left(16);
    return QStringLiteral("SnapCove.SingleInstance.") + QString::fromLatin1(hash);
}

bool SnapCoveSingleInstanceGuard::sendToExisting(const QStringList& arguments)
{
    constexpr int snapCoveConnectTimeoutMs = 2000;
    constexpr int snapCoveWriteTimeoutMs = 2000;
    constexpr int snapCoveAckTimeoutMs = 4000;
    QLocalSocket socket;
    socket.connectToServer(snapCoveServerName_);
    if (!socket.waitForConnected(snapCoveConnectTimeoutMs))
    {
        return false;
    }

    const QByteArray payload = snapCoveEncodeArguments(arguments);
    if (socket.write(payload) != payload.size())
    {
        socket.disconnectFromServer();
        return false;
    }
    if (!socket.waitForBytesWritten(snapCoveWriteTimeoutMs))
    {
        socket.disconnectFromServer();
        return false;
    }
    if (!socket.waitForReadyRead(snapCoveAckTimeoutMs))
    {
        socket.disconnectFromServer();
        return false;
    }

    const QByteArray response = socket.readAll().trimmed();
    socket.disconnectFromServer();
    return response == QByteArrayLiteral("SNAPCOVE-OK");
}

void SnapCoveSingleInstanceGuard::onNewConnection()
{
    while (snapCoveServer_ && snapCoveServer_->hasPendingConnections())
    {
        QLocalSocket* socket = snapCoveServer_->nextPendingConnection();
        if (!socket)
        {
            continue;
        }
        socket->setParent(snapCoveServer_);
        socket->setProperty("snapCoveInstanceBuffer", QByteArray());

        connect(socket, &QLocalSocket::readyRead, this,
                [this, socket]
                {
                    QByteArray buffer = socket->property("snapCoveInstanceBuffer").toByteArray();
                    buffer += socket->readAll();
                    if (buffer.size() > snapCoveMaxInstanceMessageBytes)
                    {
                        socket->disconnectFromServer();
                        return;
                    }
                    const int newline = buffer.indexOf('\n');
                    if (newline < 0)
                    {
                        socket->setProperty("snapCoveInstanceBuffer", buffer);
                        return;
                    }

                    const QByteArray line = buffer.left(newline);
                    QStringList arguments;
                    if (!snapCoveDecodeArguments(line, &arguments))
                    {
                        socket->write("SNAPCOVE-ERR\n");
                        socket->flush();
                        socket->disconnectFromServer();
                        return;
                    }

                    SNAPCOVE_LOG_INFO(
                        logcategory::App,
                        QStringLiteral("收到实例命令: %1").arg(arguments.join(QLatin1Char(' '))));
                    if (receivers(SIGNAL(snapCoveCommandReceived(QStringList))) <= 0)
                    {
                        snapCovePendingCommands_.append(arguments);
                    }
                    else
                    {
                        emit snapCoveCommandReceived(arguments);
                    }
                    socket->write("SNAPCOVE-OK\n");
                    socket->flush();
                    socket->disconnectFromServer();
                    return;
                });

        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
    }
}

}
