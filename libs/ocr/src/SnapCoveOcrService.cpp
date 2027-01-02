// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : OCR 异步服务与任务调度实现

#include <snapcove/SnapCoveOcrService.h>

#include <snapcove/SnapCoveMemory.h>

#include <QDateTime>
#include <QDebug>
#include <QMetaObject>
#include <QThread>
#include <QTimer>

namespace snapcove
{

class SnapCoveOcrWorker final : public QObject
{
    Q_OBJECT

  public:
    explicit SnapCoveOcrWorker(QObject* parent = nullptr) : QObject(parent) {}

  public slots:
    QString snapCoveDescribeBackend() const
    {
        const QString name = snapCoveEngine_.backendName();
        const QString note = snapCoveEngine_.backendNote();
        if (note.isEmpty() || note == name)
        {
            return name;
        }
        if (name == QStringLiteral("CPU") && note.startsWith(QStringLiteral("CPU")))
        {
            return note;
        }
        return QStringLiteral("%1 (%2)").arg(name, note);
    }

    void snapCoveLoad(const snapcove::SnapCoveOcrEngineSettings& settings)
    {
        snapCoveSettings_ = settings;
        if (snapCoveEngine_.isLoaded())
        {
            emit snapCoveReady(true, snapCoveDescribeBackend());
            return;
        }
        QString error;
        const bool ok = snapCoveEngine_.load(settings, &error);
        emit snapCoveReady(ok, ok ? snapCoveDescribeBackend() : error);
    }

    void snapCoveUnload()
    {
        if (!snapCoveEngine_.isLoaded())
        {
            return;
        }
        snapCoveEngine_.unload();

        snapCoveTrimProcessMemory();
        emit snapCoveUnloaded();
    }

    void snapCoveRecognize(const QString& jobId, quint64 generation, const QImage& image,
                           const std::shared_ptr<SnapCoveOcrJobToken>& token)
    {
        if (!token || token->canceled.load(std::memory_order_acquire))
        {
            emit snapCoveCanceled(jobId, generation);
            return;
        }
        if (!snapCoveEngine_.isLoaded())
        {
            QString loadError;
            if (!snapCoveEngine_.load(snapCoveSettings_, &loadError))
            {
                emit snapCoveFailed(jobId, generation, loadError);
                return;
            }
            if (token->canceled.load(std::memory_order_acquire))
            {
                emit snapCoveCanceled(jobId, generation);
                return;
            }
        }
        QString error;
        const SnapCoveOcrResult result = snapCoveEngine_.recognize(image, &error);
        snapcove::snapCoveTrimProcessMemory();
        if (token->canceled.load(std::memory_order_acquire))
        {
            emit snapCoveCanceled(jobId, generation);
            return;
        }
        if (!error.isEmpty())
        {
            emit snapCoveFailed(jobId, generation, error);
            return;
        }
        emit snapCoveFinished(jobId, generation, result);
    }

  signals:
    void snapCoveReady(bool ready, const QString& message);
    void snapCoveUnloaded();
    void snapCoveFinished(const QString& jobId, quint64 generation,
                          const snapcove::SnapCoveOcrResult& result);
    void snapCoveFailed(const QString& jobId, quint64 generation, const QString& error);
    void snapCoveCanceled(const QString& jobId, quint64 generation);

  private:
    SnapCoveOcrEngineSettings snapCoveSettings_;
    SnapCoveOcrEngine snapCoveEngine_;
};

SnapCoveOcrService::SnapCoveOcrService(QObject* parent) : QObject(parent)
{
    qRegisterMetaType<SnapCoveOcrEngineSettings>("snapcove::SnapCoveOcrEngineSettings");
    qRegisterMetaType<SnapCoveOcrResult>("snapcove::SnapCoveOcrResult");

    snapCoveSettings_.modelDirectory = snapCoveOcrDefaultModelDirectory();
    snapCoveThread_ = new QThread(this);
    snapCoveThread_->setObjectName(QStringLiteral("SnapCoveOcr"));
    snapCoveWorker_ = new SnapCoveOcrWorker();
    snapCoveWorker_->moveToThread(snapCoveThread_);

    QObject::connect(
        snapCoveWorker_, &SnapCoveOcrWorker::snapCoveFinished, this,
        [this](const QString& jobId, quint64 generation, const snapcove::SnapCoveOcrResult&)
        {
            auto jobIt = snapCoveJobTokens_.find(jobId);
            if (jobIt != snapCoveJobTokens_.end())
            {
                jobIt->remove(generation);
                if (jobIt->isEmpty())
                {
                    snapCoveJobTokens_.erase(jobIt);
                }
            }
            if (snapCoveBusyCount_ > 0)
            {
                --snapCoveBusyCount_;
            }
        });
    QObject::connect(snapCoveWorker_, &SnapCoveOcrWorker::snapCoveFailed, this,
                     [this](const QString& jobId, quint64 generation, const QString&)
                     {
                         auto jobIt = snapCoveJobTokens_.find(jobId);
                         if (jobIt != snapCoveJobTokens_.end())
                         {
                             jobIt->remove(generation);
                             if (jobIt->isEmpty())
                             {
                                 snapCoveJobTokens_.erase(jobIt);
                             }
                         }
                         if (snapCoveBusyCount_ > 0)
                         {
                             --snapCoveBusyCount_;
                         }
                     });
    QObject::connect(snapCoveWorker_, &SnapCoveOcrWorker::snapCoveCanceled, this,
                     [this](const QString& jobId, quint64 generation)
                     {
                         auto jobIt = snapCoveJobTokens_.find(jobId);
                         if (jobIt != snapCoveJobTokens_.end())
                         {
                             jobIt->remove(generation);
                             if (jobIt->isEmpty())
                             {
                                 snapCoveJobTokens_.erase(jobIt);
                             }
                         }
                         if (snapCoveBusyCount_ > 0)
                         {
                             --snapCoveBusyCount_;
                         }
                     });
    QObject::connect(snapCoveWorker_, &SnapCoveOcrWorker::snapCoveReady, this,
                     &SnapCoveOcrService::snapCoveReady);
    QObject::connect(snapCoveWorker_, &SnapCoveOcrWorker::snapCoveUnloaded, this,
                     &SnapCoveOcrService::snapCoveUnloaded);
    QObject::connect(snapCoveWorker_, &SnapCoveOcrWorker::snapCoveFinished, this,
                     &SnapCoveOcrService::snapCoveFinished);
    QObject::connect(snapCoveWorker_, &SnapCoveOcrWorker::snapCoveFailed, this,
                     &SnapCoveOcrService::snapCoveFailed);
    QObject::connect(snapCoveWorker_, &SnapCoveOcrWorker::snapCoveCanceled, this,
                     &SnapCoveOcrService::snapCoveCanceled);
    QObject::connect(snapCoveWorker_, &SnapCoveOcrWorker::snapCoveUnloaded, this,
                     [this] { snapCoveLoadRequested_ = false; });
    snapCoveThread_->start(QThread::LowPriority);

    snapCoveIdleTimer_ = new QTimer(this);
    snapCoveIdleTimer_->setInterval(30 * 1000);
    QObject::connect(snapCoveIdleTimer_, &QTimer::timeout, this,
                     &SnapCoveOcrService::snapCoveCheckIdle);
    snapCoveIdleTimer_->start();
}

SnapCoveOcrService::~SnapCoveOcrService()
{
    if (!snapCoveThread_)
    {
        return;
    }
    snapCoveCancelAll();
    snapCoveThread_->quit();
    if (!snapCoveThread_->wait(10000))
    {
        qWarning() << "SnapCove OCR worker did not stop in time; terminating";
        snapCoveThread_->terminate();
        snapCoveThread_->wait();
    }
    if (snapCoveWorker_)
    {
        delete snapCoveWorker_;
        snapCoveWorker_ = nullptr;
    }
    delete snapCoveThread_;
    snapCoveThread_ = nullptr;
}

void SnapCoveOcrService::snapCoveSetSettings(const SnapCoveOcrEngineSettings& settings)
{
    snapCoveSettings_ = settings;
    if (snapCoveSettings_.modelDirectory.trimmed().isEmpty())
    {
        snapCoveSettings_.modelDirectory = snapCoveOcrDefaultModelDirectory();
    }
}

const SnapCoveOcrEngineSettings& SnapCoveOcrService::snapCoveSettings() const
{
    return snapCoveSettings_;
}

void SnapCoveOcrService::snapCoveWarmup()
{
    if (!snapCoveWorker_ || snapCoveLoadRequested_)
    {
        return;
    }
    snapCoveLoadRequested_ = true;
    QMetaObject::invokeMethod(snapCoveWorker_, "snapCoveLoad", Qt::QueuedConnection,
                              Q_ARG(snapcove::SnapCoveOcrEngineSettings, snapCoveSettings_));
}

void SnapCoveOcrService::snapCoveUnloadIfIdle()
{
    if (!snapCoveWorker_ || !snapCoveLoadRequested_ || snapCoveBusyCount_ > 0)
    {
        return;
    }
    snapCoveLoadRequested_ = false;
    snapCoveLastRequestMs_ = 0;
    QMetaObject::invokeMethod(snapCoveWorker_, "snapCoveUnload", Qt::QueuedConnection);
}

void SnapCoveOcrService::snapCoveRequest(const QString& jobId, quint64 generation,
                                         const QImage& image)
{
    if (!snapCoveWorker_ || jobId.isEmpty() || image.isNull())
    {
        return;
    }
    auto& jobTokens = snapCoveJobTokens_[jobId];
    for (const auto& token : jobTokens)
    {
        token->canceled.store(true, std::memory_order_release);
    }
    jobTokens.clear();
    auto token = std::make_shared<SnapCoveOcrJobToken>();
    jobTokens.insert(generation, token);

    snapCoveLastRequestMs_ = QDateTime::currentMSecsSinceEpoch();
    ++snapCoveBusyCount_;
    snapCoveWarmup();
    QMetaObject::invokeMethod(
        snapCoveWorker_, [worker = snapCoveWorker_, jobId, generation, image, token]
        { worker->snapCoveRecognize(jobId, generation, image, token); }, Qt::QueuedConnection);
}

void SnapCoveOcrService::snapCoveCancel(const QString& jobId)
{
    const auto jobIt = snapCoveJobTokens_.find(jobId);
    if (jobIt == snapCoveJobTokens_.end())
    {
        return;
    }
    for (const auto& token : jobIt.value())
    {
        token->canceled.store(true, std::memory_order_release);
    }
    snapCoveJobTokens_.erase(jobIt);
}

void SnapCoveOcrService::snapCoveCancelAll()
{
    for (auto jobIt = snapCoveJobTokens_.begin(); jobIt != snapCoveJobTokens_.end(); ++jobIt)
    {
        for (const auto& token : jobIt.value())
        {
            token->canceled.store(true, std::memory_order_release);
        }
    }
    snapCoveJobTokens_.clear();
}

void SnapCoveOcrService::snapCoveCheckIdle()
{
    if (!snapCoveWorker_ || !snapCoveLoadRequested_ || snapCoveBusyCount_ > 0)
    {
        return;
    }
    qint64 idleMs = 20000;
    int idleSeconds = 0;
    bool ok = false;
    idleSeconds = qEnvironmentVariableIntValue("SNAPCOVE_OCR_IDLE_UNLOAD_SECONDS", &ok);
    if (ok)
    {
        idleMs = qint64(qMax(0, idleSeconds)) * 1000;
    }
    else
    {
        int idleMinutes = qEnvironmentVariableIntValue("SNAPCOVE_OCR_IDLE_UNLOAD_MINUTES", &ok);
        if (ok)
        {
            idleMs = qint64(qMax(0, idleMinutes)) * 60000;
        }
    }
    if (idleMs <= 0)
    {
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (snapCoveLastRequestMs_ <= 0 || now - snapCoveLastRequestMs_ < idleMs)
    {
        return;
    }
    snapCoveLastRequestMs_ = 0;
    snapCoveLoadRequested_ = false;
    QMetaObject::invokeMethod(snapCoveWorker_, "snapCoveUnload", Qt::QueuedConnection);
}

}

#include "SnapCoveOcrService.moc"
