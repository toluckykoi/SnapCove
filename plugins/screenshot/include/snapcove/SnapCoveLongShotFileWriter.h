// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图文件异步写入

#pragma once

#include <QObject>
#include <QString>

#include <atomic>
#include <functional>
#include <memory>
#include <thread>

namespace snapcove
{

class SnapCoveLongShotFileWriter : public QObject
{
    Q_OBJECT
  public:
    using ExportFn = std::function<bool(const QString& path, QString* error)>;
    using DoneFn = std::function<void(bool ok, const QString& path, const QString& error)>;

    explicit SnapCoveLongShotFileWriter(QObject* parent = nullptr);
    ~SnapCoveLongShotFileWriter() override;

    bool snapCoveStart(const ExportFn& exportFn, const QString& path, DoneFn done);

    bool snapCoveIsBusy() const;

  private:
    struct SnapCoveJobState
    {
        std::atomic_bool abandoned{false};
        std::atomic_bool finished{false};
    };

    void snapCoveDeliver(bool ok, const QString& path, const QString& error);

    std::thread snapCoveWorker_;
    std::shared_ptr<SnapCoveJobState> snapCoveJobState_;
    std::atomic_bool snapCoveBusy_{false};
    DoneFn snapCoveDone_;
};

}
