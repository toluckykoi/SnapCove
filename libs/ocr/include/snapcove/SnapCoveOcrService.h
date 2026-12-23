// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : OCR 异步服务与任务调度

#pragma once

#include <snapcove/SnapCoveOcrEngine.h>
#include <snapcove/SnapCoveOcrTypes.h>

#include <QHash>
#include <QImage>
#include <QObject>
#include <QString>

#include <atomic>
#include <memory>

class QThread;
class QTimer;

namespace snapcove
{

class SnapCoveOcrWorker;

struct SnapCoveOcrJobToken
{
    std::atomic_bool canceled{false};
};

class SnapCoveOcrService final : public QObject
{
    Q_OBJECT

  public:
    explicit SnapCoveOcrService(QObject* parent = nullptr);
    ~SnapCoveOcrService() override;

    void snapCoveSetSettings(const SnapCoveOcrEngineSettings& settings);
    const SnapCoveOcrEngineSettings& snapCoveSettings() const;
    void snapCoveWarmup();
    void snapCoveUnloadIfIdle();
    void snapCoveRequest(const QString& jobId, quint64 generation, const QImage& image);
    void snapCoveCancel(const QString& jobId);
    void snapCoveCancelAll();

  signals:
    void snapCoveReady(bool ready, const QString& message);
    void snapCoveUnloaded();
    void snapCoveFinished(const QString& jobId, quint64 generation,
                          const snapcove::SnapCoveOcrResult& result);
    void snapCoveFailed(const QString& jobId, quint64 generation, const QString& error);
    void snapCoveCanceled(const QString& jobId, quint64 generation);

  private slots:
    void snapCoveCheckIdle();

  private:
    QThread* snapCoveThread_ = nullptr;
    SnapCoveOcrWorker* snapCoveWorker_ = nullptr;
    SnapCoveOcrEngineSettings snapCoveSettings_;
    bool snapCoveLoadRequested_ = false;
    QTimer* snapCoveIdleTimer_ = nullptr;
    qint64 snapCoveLastRequestMs_ = 0;
    int snapCoveBusyCount_ = 0;
    QHash<QString, QHash<quint64, std::shared_ptr<SnapCoveOcrJobToken>>> snapCoveJobTokens_;
};

}

Q_DECLARE_METATYPE(snapcove::SnapCoveOcrEngineSettings)
Q_DECLARE_METATYPE(snapcove::SnapCoveOcrResult)
