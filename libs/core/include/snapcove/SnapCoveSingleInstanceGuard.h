// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 单实例互斥与唤醒

#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

class QLocalServer;

namespace snapcove
{

class SnapCoveSingleInstanceGuard final : public QObject
{
    Q_OBJECT

  public:
    enum class Role
    {
        Primary,
        Secondary,
        Failed
    };

    explicit SnapCoveSingleInstanceGuard(QString serverName = {}, QObject* parent = nullptr);
    ~SnapCoveSingleInstanceGuard() override;

    Role acquire(const QStringList& forwardArgs, QString* error);

    bool isPrimary() const;

    QVector<QStringList> takePendingCommands();

    static bool forwardToRunningInstance(const QStringList& arguments);

    static QString defaultServerName();

  signals:
    void snapCoveCommandReceived(const QStringList& arguments);

  private:
    bool sendToExisting(const QStringList& arguments);
    void onNewConnection();

    QString snapCoveServerName_;
    QLocalServer* snapCoveServer_ = nullptr;
    bool snapCovePrimary_ = false;
    QVector<QStringList> snapCovePendingCommands_;
};

}
