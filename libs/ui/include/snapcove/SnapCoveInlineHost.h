// @Author      ：幸运锦鲤
// @Time        : 2027-01-01
// @version     : C++
// @Update time : 2027-01-01
// @Description : 内联标注宿主窗口（Wayland 全屏承载层）

#pragma once

#include <QWidget>

class QMoveEvent;
class QResizeEvent;
class QScreen;

namespace snapcove
{

class SnapCoveInlineHost : public QWidget
{
    Q_OBJECT

public:
    explicit SnapCoveInlineHost(QScreen* target, QWidget* parent = nullptr);

    QScreen* snapCoveTargetScreen() const;
    QPoint snapCoveGlobalOrigin() const;
    QPoint snapCoveMapFromGlobal(const QPoint& global) const;
    QRect snapCoveMapFromGlobal(const QRect& global) const;
    void setSnapCoveKeyTarget(QWidget* target);

signals:
    void snapCoveHostGeometryChanged();

protected:
    void showEvent(QShowEvent* event) override;
    void moveEvent(QMoveEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;

private:
    void snapCoveApplyHostGeometry();

    QScreen* snapCoveTarget_ = nullptr;
    QWidget* snapCoveKeyTarget_ = nullptr;
    bool snapCoveForwardingKey_ = false;
};

}
