// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 输出服务接口，负责保存、复制与导出结果

#pragma once

#include <snapcove/SnapCoveService.h>

#include <QImage>
#include <QString>

class QWidget;

namespace snapcove
{

class SnapCoveOutputServiceInterface : public SnapCoveService
{
  public:
    ~SnapCoveOutputServiceInterface() override = default;

    virtual bool copyImage(const QImage& image, QString* error) = 0;

    virtual bool saveImageWithDialog(const QImage& image, QWidget* parent,
                                     const QString& suggestedPath, QString* savedPath,
                                     QString* error) = 0;

    virtual bool saveImage(const QImage& image, const QString& path, const QString& format,
                           int quality, QString* error) = 0;

    virtual void showToast(const QString& message, int durationMs = 2500) = 0;
    virtual void showError(const QString& title, const QString& message) = 0;
};

}
