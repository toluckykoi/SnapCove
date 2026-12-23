// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 摄像头采集

#pragma once

#include <QImage>
#include <QSize>
#include <QString>
#include <QStringList>

#include <functional>
#include <memory>

namespace snapcove
{

class SnapCoveCameraCapture final
{
  public:
    SnapCoveCameraCapture();
    ~SnapCoveCameraCapture();

    SnapCoveCameraCapture(const SnapCoveCameraCapture&) = delete;
    SnapCoveCameraCapture& operator=(const SnapCoveCameraCapture&) = delete;

    static QStringList listDevices(QString* error = nullptr);

    bool start(int deviceIndex, const QSize& frameSize, QSize* actualSize,
               QString* error = nullptr);
    void stop();
    bool isRunning() const;

    bool latestFrame(class QImage* frame, qint64* timestampMs) const;

  private:
    class Impl;
    std::unique_ptr<Impl> snapCoveImpl_;
};

}
