// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : 弹出式下拉框控件

#pragma once

#include <snapcove/SnapCoveUiTheme.h>

#include <QComboBox>
#include <QFontComboBox>

class QEnterEvent;
class QHideEvent;
class QMouseEvent;
class QEvent;
class QPaintEvent;

namespace snapcove
{

class SnapCoveComboPopup;

template <typename Base> class SnapCovePopupCombo final : public Base
{
  public:
    explicit SnapCovePopupCombo(QWidget* parent = nullptr);

    void setPopupTheme(const SnapCoveUiTheme& theme);
    void setPopupVisibleRows(int rows);
    int popupVisibleRows() const;

    void showPopup() override;
    void hidePopup() override;

  protected:
    void hideEvent(QHideEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

  private:
    void snapCoveEnsurePopup();
    void snapCoveSyncPopupOpen(bool open);

    SnapCoveComboPopup* snapCovePopup_ = nullptr;
    SnapCoveUiTheme snapCoveTheme_;
    int snapCoveVisibleRows_ = 8;
    bool snapCoveHasTheme_ = false;
    bool snapCovePressHandled_ = false;
};

using SnapCovePopupComboBox = SnapCovePopupCombo<QComboBox>;
using SnapCovePopupFontComboBox = SnapCovePopupCombo<QFontComboBox>;

extern template class SnapCovePopupCombo<QComboBox>;
extern template class SnapCovePopupCombo<QFontComboBox>;

}
