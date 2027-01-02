// @Author      ：幸运锦鲤
// @Time        : 2027-01-02
// @version     : C++
// @Update time : 2027-01-02
// @Description : 设置对话框承载宿主窗口（Wayland 定位层）

#pragma once

#include <QPointer>
#include <QRegion>
#include <QWidget>

class QScreen;

namespace snapcove
{

class SnapCoveSettingsHost : public QWidget
{
    Q_OBJECT

  public:
    explicit SnapCoveSettingsHost(QScreen* target, QWidget* parent = nullptr);

    QScreen* snapCoveTargetScreen() const;
    QPoint snapCoveGlobalOrigin() const;
    QPoint snapCoveMapFromGlobal(const QPoint& globalPos) const;
    QPoint snapCoveMapToGlobal(const QPoint& hostPos) const;
    void snapCoveRefreshMask();
    void snapCoveSyncChildren();

  protected:
    void showEvent(QShowEvent* event) override;
    void moveEvent(QMoveEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void childEvent(QChildEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

  private:
    void snapCoveApplyHostGeometry();

    QPointer<QScreen> snapCoveTarget_;
    QRegion snapCoveMaskRegion_;
    QRegion snapCoveStaleRegion_;
};

}
