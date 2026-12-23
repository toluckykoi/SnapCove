// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图文件异步写入实现

#include <snapcove/SnapCoveLongShotFileWriter.h>

#include <QMetaObject>
#include <QPointer>

#include <chrono>
#include <thread>
#include <utility>

namespace snapcove
{

SnapCoveLongShotFileWriter::SnapCoveLongShotFileWriter(QObject* parent) : QObject(parent) {}

SnapCoveLongShotFileWriter::~SnapCoveLongShotFileWriter()
{
    if (snapCoveJobState_)
    {
        snapCoveJobState_->abandoned.store(true);
    }
    if (snapCoveWorker_.joinable())
    {
        const std::shared_ptr<SnapCoveJobState> jobState = snapCoveJobState_;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        bool joined = false;
        while (std::chrono::steady_clock::now() < deadline)
        {
            if (!jobState || jobState->finished.load() || !snapCoveBusy_.load())
            {
                snapCoveWorker_.join();
                joined = true;
                break;
            }
            std::this_thread::yield();
        }
        if (!joined)
        {
            snapCoveWorker_.detach();
        }
    }
}

bool SnapCoveLongShotFileWriter::snapCoveStart(const ExportFn& exportFn, const QString& path,
                                               DoneFn done)
{
    if (snapCoveBusy_.load() || !exportFn)
    {
        return false;
    }
    if (snapCoveWorker_.joinable())
    {
        snapCoveWorker_.join();
    }
    snapCoveBusy_.store(true);
    snapCoveDone_ = std::move(done);
    auto jobState = std::make_shared<SnapCoveJobState>();
    snapCoveJobState_ = jobState;
    QPointer<SnapCoveLongShotFileWriter> receiver(this);

    try
    {
        snapCoveWorker_ = std::thread(
            [jobState, receiver, exportFn, path]()
            {
                QString error;
                bool ok = false;
                try
                {
                    ok = exportFn(path, &error);
                }
                catch (...)
                {
                    ok = false;
                    error = QStringLiteral("导出时发生未知错误");
                }
                jobState->finished.store(true, std::memory_order_release);
                if (jobState->abandoned.load())
                {
                    return;
                }
                if (receiver.isNull())
                {
                    return;
                }
                QMetaObject::invokeMethod(
                    receiver.data(),
                    [receiver, jobState, ok, path, error]()
                    {
                        if (jobState->abandoned.load() || receiver.isNull())
                        {
                            return;
                        }
                        receiver->snapCoveDeliver(ok, path, error);
                    },
                    Qt::QueuedConnection);
            });
    }
    catch (...)
    {
        snapCoveBusy_.store(false);
        snapCoveJobState_.reset();
        snapCoveDone_ = nullptr;
        return false;
    }
    return true;
}

bool SnapCoveLongShotFileWriter::snapCoveIsBusy() const
{
    return snapCoveBusy_.load();
}

void SnapCoveLongShotFileWriter::snapCoveDeliver(bool ok, const QString& path, const QString& error)
{
    snapCoveBusy_.store(false);
    DoneFn done = std::move(snapCoveDone_);
    snapCoveDone_ = nullptr;
    snapCoveJobState_.reset();
    if (done)
    {
        done(ok, path, error);
    }
}

}
