// @Author      ：幸运锦鲤
// @Time        : 2026-11-22
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图预览窗口

#pragma once

#include <QImage>
#include <QPoint>
#include <QRect>
#include <QWidget>

namespace snapcove
{

class SnapCoveTranslationInterface;

class SnapCoveLongShotPreview final : public QWidget
{
    Q_OBJECT

  public:
    explicit SnapCoveLongShotPreview(SnapCoveTranslationInterface* translation,
                                     QWidget* parent = nullptr);
    ~SnapCoveLongShotPreview() override;

    void snapCoveSetImage(const QImage& image);

    void snapCoveAttachTo(const QRect& selectionDip, const QRect& availableDip);

    bool snapCoveCaptureExclusionActive() const;

  protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

  private:
    QSize snapCoveUpdateGeometry();

    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;
    QImage snapCoveImage_;
    QImage snapCoveDisplayImage_;
    QSize snapCoveImageDisplaySize_;
    bool snapCoveDragging_ = false;
    QPoint snapCoveDragOffset_;
    bool snapCoveCaptureExclusionActive_ = false;
};

}
