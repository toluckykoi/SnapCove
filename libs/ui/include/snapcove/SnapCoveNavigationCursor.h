// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 导航光标管理

#pragma once

namespace snapcove
{

class SnapCoveNavigationCursor final
{
  public:
    void setCount(int count);
    int count() const;

    int index() const;
    void setIndex(int index);
    void reset();

    bool isCurrent() const;
    bool step(int delta, int* newIndex = nullptr);

  private:
    int snapCoveCount_ = 0;
    int snapCoveIndex_ = 0;
};

}
