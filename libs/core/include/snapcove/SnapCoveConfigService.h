// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 配置服务实现

#pragma once

#include <snapcove/SnapCoveConfigServiceInterface.h>

#include <QHash>
#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QTimer>

#include <functional>

namespace snapcove
{

class SnapCoveEventBusInterface;

class SnapCoveConfigService final : public QObject, public SnapCoveConfigServiceInterface
{
  public:
    explicit SnapCoveConfigService(QObject* parent = nullptr);
    ~SnapCoveConfigService() override;

    bool initialize(const QString& configFilePath, const QString& backupFilePath, QString* error);

    void setEventBus(SnapCoveEventBusInterface* eventBus);
    void setAutoSaveEnabled(bool enabled);
    bool flush(QString* error = nullptr);

    bool registerSchema(const QVector<SnapCoveConfigItemSchema>& items, QString* error) override;
    QVariant value(const QString& key) const override;
    bool setValue(const QString& key, const QVariant& value, QString* error) override;
    bool reset(const QString& key, QString* error) override;
    bool resetPage(const QString& page, QString* error) override;
    bool resetAll(QString* error) override;

    bool exportTo(const QString& path, QString* error) override;
    bool importFrom(const QString& path, QString* error) override;

    int addObserver(std::function<void(const QString&, const QVariant&)> observer) override;
    void removeObserver(int token) override;

    QVector<SnapCoveConfigItemSchema> schemas() const override;

    static constexpr int currentFileVersion = 1;

  private:
    bool load(QString* error);
    bool loadFile(const QString& path, QJsonObject* root, QString* error) const;
    bool migrate(QJsonObject* root, QString* error) const;
    bool coerceValue(const SnapCoveConfigItemSchema& schema, const QVariant& raw,
                     QVariant* normalized, QString* error) const;
    QJsonObject buildValuesObject(bool includeSecrets = true) const;

    void scheduleSave();
    void notifyChanged(const QString& key, const QVariant& value);
    void notifyMany(const QVector<QString>& keys);
    bool writeJsonFile(const QString& path, const QJsonObject& root, QString* error) const;
    void recoverCorruptMainFile();

    QString snapCoveConfigPath_;
    QString snapCoveBackupPath_;
    QJsonObject snapCoveRawValues_;
    QHash<QString, QVariant> snapCoveValues_;
    QMap<QString, SnapCoveConfigItemSchema> snapCoveSchemas_;
    QMap<int, std::function<void(const QString&, const QVariant&)>> snapCoveObservers_;
    QTimer snapCoveSaveTimer_;
    SnapCoveEventBusInterface* snapCoveEventBus_ = nullptr;
    int snapCoveNextObserverToken_ = 1;
    bool snapCoveInitialized_ = false;
    bool snapCoveDirty_ = false;
    bool snapCoveAutoSaveEnabled_ = true;
    bool snapCoveMainFileCorrupt_ = false;
};

}
