// @Author      ：幸运锦鲤
// @Time        : 2026-11-16
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图拼接

#pragma once

#include <snapcove/SnapCoveLongShotMatcher.h>

#include <QImage>
#include <QSize>
#include <QString>
#include <QVector>

namespace snapcove
{

struct SnapCoveLongShotAppendResult
{
    enum class Status
    {
        Appended,
        NoChange,
        NoNewContent,
        MatchFailed,
        LimitReached
    };

    Status status = Status::NoChange;
    int displacement = 0;
    int addedHeight = 0;
    int totalHeight = 0;
    double score = 1.0;
    double secondScore = 1.0;
    bool duplicate = false;
    QString detail;
};

class SnapCoveLongShotStitcher
{
  public:
    static constexpr int snapCoveDefaultMaxHeight = 20000;
    static constexpr int snapCoveHardMaxHeight = 30000;
    static constexpr int snapCoveMaxChunkRows = 512;
    static constexpr int snapCoveSuperLongHeight = 29000;

    void reset(int maxHeight = snapCoveDefaultMaxHeight);

    bool isEmpty() const;
    QSize size() const;
    int width() const;
    int height() const;
    int frameCount() const;
    int maxHeight() const;

    void setHorizontal(bool horizontal);
    bool isHorizontal() const;
    void setAutoCrop(bool enabled);
    bool autoCrop() const;

    bool setFirstFrame(const QImage& frame, QString* error = nullptr);

    SnapCoveLongShotAppendResult appendFrame(const QImage& frame, int directionHint = 0,
                                             int searchDownMax = 2147483647,
                                             int searchUpMax = 2147483647,
                                             const QImage& mask = QImage());

    int tileCount() const;
    QImage tileImage(int index) const;
    int tileValidFrom(int index) const;
    int tileValidTo(int index) const;

    QImage image(QString* error = nullptr) const;
    QImage previewImage(const QSize& maximum) const;

    bool trimHeadRows(int rows);

  private:
    struct Chunk
    {
        QImage image;
        int validFrom = 0;
        int validTo = 0;
        int usedRows() const
        {
            return validTo - validFrom;
        }
    };

    void snapCoveAppendRows(const QImage& frame, int fromRow, int rowCount);
    void snapCovePrependRows(const QImage& frame, int fromRow, int rowCount);
    void snapCoveRemoveTailRows(int rows);
    void snapCoveRemoveHeadRows(int rows);
    QImage snapCoveOrientFrame(const QImage& frame) const;

    QVector<Chunk> snapCoveChunks_;
    QImage snapCoveLastFrame_;
    QSize snapCoveSize_;
    int snapCoveTotalHeight_ = 0;
    int snapCoveViewTop_ = 0;
    int snapCoveMaxHeight_ = snapCoveDefaultMaxHeight;
    int snapCoveFrameCount_ = 0;
    SnapCoveLongShotMatcher snapCoveMatcher_;
    bool snapCoveHorizontal_ = false;
    bool snapCoveAutoCrop_ = false;
    int snapCoveLastGrowDirection_ = 0;
};

}
