// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图帧偏移匹配

#pragma once

#include <QImage>
#include <QString>
#include <QVector>

namespace snapcove
{

struct SnapCoveOffsetMatch
{
    bool ok = false;
    int bestOffset = 0;
    double bestScore = 1.0;
    double stillScore = 1.0;
    bool ambiguous = false;
    double secondScore = 1.0;
    QString detail;
};

class SnapCoveLongShotMatcher
{
  public:
    static constexpr int snapCoveSadDiffThreshold = 10;
    static constexpr int snapCoveMinOverlapRows = 32;
    static constexpr double snapCoveFailThreshold = 0.30;

    SnapCoveLongShotMatcher();
    ~SnapCoveLongShotMatcher();
    SnapCoveLongShotMatcher(const SnapCoveLongShotMatcher&) = delete;
    SnapCoveLongShotMatcher& operator=(const SnapCoveLongShotMatcher&) = delete;

    void reset();

    SnapCoveOffsetMatch detect(const QImage& previous, const QImage& current, int searchDownMax,
                               int searchUpMax, int directionHint = 0,
                               const QImage& mask = QImage());

  private:
    int snapCoveLastShift_ = 0;
    QImage snapCoveCachedGray_;
    qint64 snapCoveCachedGrayKey_ = 0;
};

}
