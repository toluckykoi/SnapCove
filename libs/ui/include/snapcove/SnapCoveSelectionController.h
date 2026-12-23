// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 选区交互控制

#pragma once

#include <QPoint>
#include <QRect>

namespace snapcove
{

class SnapCoveSelectionController final
{
  public:
    enum class Handle
    {
        None,
        Body,
        TopLeft,
        Top,
        TopRight,
        Right,
        BottomRight,
        Bottom,
        BottomLeft,
        Left
    };

    enum class Interaction
    {
        None,
        Creating,
        Moving,
        Resizing
    };

    explicit SnapCoveSelectionController(int minimumSize = 2, int handleRadius = 10);

    void setBounds(const QRect& boundsPhysical);
    QRect bounds() const;

    void setSelection(const QRect& selectionPhysical);
    void clear();
    bool hasSelection() const;
    QRect selection() const;

    void press(const QPoint& physicalPoint);
    void move(const QPoint& physicalPoint);
    void release(const QPoint& physicalPoint);

    void setHandleRadius(int radiusPhysical);
    int handleRadius() const;

    Interaction interaction() const;

    void nudge(int dx, int dy, bool resize, bool fast);

    static Handle hitTest(const QRect& selection, const QPoint& point, int radius);

  private:
    QRect snapCoveClampToBounds(const QRect& rect) const;
    void snapCoveBeginCreate(const QPoint& point);
    void snapCoveBeginMove(const QPoint& point);
    void snapCoveBeginResize(Handle handle, const QPoint& point);
    void snapCoveUpdateCreate(const QPoint& point);
    void snapCoveUpdateMove(const QPoint& point);
    void snapCoveUpdateResize(const QPoint& point);

    int snapCoveMinimumSize_ = 2;
    int snapCoveHandleRadius_ = 10;
    QRect snapCoveBounds_;
    QRect snapCoveSelection_;
    QRect snapCoveInitialSelection_;
    QPoint snapCoveAnchor_;
    QPoint snapCovePressPoint_;
    QPoint snapCoveLastPoint_;
    Handle snapCoveHandle_ = Handle::None;
    Interaction snapCoveInteraction_ = Interaction::None;
    bool snapCoveHadSelectionOnPress_ = false;
};

}
