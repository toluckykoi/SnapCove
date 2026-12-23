// @Author      ：幸运锦鲤
// @Time        : 2026-11-16
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图功能测试

#include <snapcove/SnapCoveLongShotEncoder.h>
#include <snapcove/SnapCoveLongShotMatcher.h>
#include <snapcove/SnapCoveLongShotStitcher.h>
#include <snapcove/SnapCoveLongShotTrim.h>

#include <QFile>
#include <QImage>
#include <QImageReader>
#include <QPainter>
#include <QRandomGenerator>
#include <QTemporaryDir>
#include <QtTest>

#include <cstdlib>

using namespace snapcove;

namespace
{

QImage snapCoveMakePage(int width, int totalHeight, quint32 seed)
{
    QImage page(width, totalHeight, QImage::Format_ARGB32_Premultiplied);
    QRandomGenerator random(seed);
    for (int y = 0; y < totalHeight; ++y)
    {
        auto* line = reinterpret_cast<QRgb*>(page.scanLine(y));
        for (int x = 0; x < width; ++x)
        {
            const int base = int(random.bounded(200)) + 20;
            const int tint = (y / 3 + x / 7) % 40;
            line[x] = qRgb(qBound(0, base + tint, 255), qBound(0, base - tint / 2, 255),
                           qBound(0, 255 - base / 2 + tint, 255));
        }
    }
    return page;
}

QImage snapCoveCropFrame(const QImage& page, int top, int height)
{
    return page.copy(0, qBound(0, top, page.height() - height), page.width(), height);
}

}

class TestLongShot : public QObject
{
    Q_OBJECT

  private slots:
    void stitchingAppendsScrolledContent();
    void stitchingRejectsIdenticalFrame();
    void stitchingTracksBackwardScroll();
    void stitchingHandlesUpwardScrollWithPrepend();
    void stitchingUpwardScrollAcrossChunkBoundaries();
    void stitchingRespectsMaxHeight();
    void stitchingRejectsOversizedScroll();
    void previewKeepsAspectRatio();
    void previewImageSafeAfterUpwardPrepend();
    void emptyStitcherProducesNoImage();
    void featurelessContentIsRejectedSafely();
    void stitchingPeriodicContentKeepsDirection();
    void stitchingStaticPeriodicContentReportsNoChange();
    void stitchingBlinkingCursorIsNotTreatedAsScroll();
    void stitchingStaticPeriodicContentWithBlinkReportsDuplicate();
    void stitchingDuplicateFramesStopAfterTwoAttempts();
    void mismatchedFrameSizeIsRejected();
    void oversizedScrollKeepsStitcherUsable();
    void wheelDrivenManualScrollingRecoversAfterFastScroll();

    void horizontalStitchingRotatesFramesAndRestoresOnExport();
    void horizontalScrollBackwardKeepsContent();
    void horizontalWebpExportKeepsOrientation();
    void autoCropTrimsTailWhenScrollingBackUp();
    void autoCropTrimsHeadWhenScrollingBackDown();
    void autoCropDisabledKeepsRedundantContent();
    void superLongThresholdMatchesReference();
    void encoderWritesPngRowByRow();
    void encoderWritesHorizontalPngRowByRow();
    void encoderWritesHorizontalPngAcrossChunks();
    void encoderWritesJpegRowByRow();
    void encoderRejectsJpegBeyondDimensionLimit();
    void encoderReportsMissingContent();

    void matcherDetectsVerticalDisplacementBothDirections();
    void matcherReportsNoChangeForIdenticalFrames();
    void matcherRejectsFeaturelessContent();
    void matcherHonorsAsymmetricSearchWindow();
    void matcherDirectionHintBreaksPeriodicTies();
    void matcherDirectionHintOverridesContinuityOnReversal();
    void matcherAmbiguousKeepsContinuousShift();
    void matcherRejectsPeriodicShiftWhenFrameNearlyStill();
    void matcherExclusionMaskIgnoresPinnedOverlay();
    void stitcherExclusionMaskIgnoresPinnedOverlay();
    void previewImageTracksAppendedContent();
    void previewCoversWholeSelection();
    void trimSelectionPullsInBorderEdges();
    void trimSelectionKeepsIntentionallyWideSelection();
    void trimSelectionIgnoresUnrelatedContent();
};

void TestLongShot::stitchingAppendsScrolledContent()
{
    constexpr int width = 240;
    constexpr int viewHeight = 300;
    constexpr int pageHeight = 1500;
    const QImage page = snapCoveMakePage(width, pageHeight, 0x51a7u);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);

    QString error;
    QVERIFY2(stitcher.setFirstFrame(snapCoveCropFrame(page, 0, viewHeight), &error),
             qPrintable(error));

    int top = 0;
    int appendedFrames = 0;
    while (top + viewHeight < pageHeight)
    {
        top += 120;
        const QImage frame = snapCoveCropFrame(page, top, viewHeight);
        const SnapCoveLongShotAppendResult result = stitcher.appendFrame(frame);
        QVERIFY2(result.status == SnapCoveLongShotAppendResult::Status::Appended ||
                     result.status == SnapCoveLongShotAppendResult::Status::LimitReached,
                 qPrintable(QStringLiteral("帧 %1 拼接失败: %2 (displacement=%3)")
                                .arg(appendedFrames)
                                .arg(result.detail)
                                .arg(result.displacement)));
        QCOMPARE(result.displacement, 120);
        ++appendedFrames;
    }

    QCOMPARE(stitcher.height(), pageHeight);
    const QImage stitched = stitcher.image();
    QVERIFY(!stitched.isNull());
    QCOMPARE(stitched.size(), QSize(width, pageHeight));

    int mismatchedRows = 0;
    for (int y = 0; y < pageHeight; ++y)
    {
        if (memcmp(stitched.constScanLine(y), page.constScanLine(y), size_t(width * 4)) != 0)
        {
            ++mismatchedRows;
        }
    }
    QCOMPARE(mismatchedRows, 0);
}

void TestLongShot::stitchingRejectsIdenticalFrame()
{
    const QImage page = snapCoveMakePage(160, 800, 0x11u);
    const QImage frame = snapCoveCropFrame(page, 0, 260);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.setFirstFrame(frame));
    const int before = stitcher.height();

    const SnapCoveLongShotAppendResult result = stitcher.appendFrame(frame);
    QCOMPARE(result.status, SnapCoveLongShotAppendResult::Status::NoChange);
    QCOMPARE(result.displacement, 0);
    QCOMPARE(stitcher.height(), before);
}

void TestLongShot::stitchingTracksBackwardScroll()
{
    constexpr int width = 200;
    constexpr int viewHeight = 640;
    constexpr int step = 120;
    const QImage page = snapCoveMakePage(width, 2000, 0x77u);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.setFirstFrame(snapCoveCropFrame(page, 0, viewHeight)));

    const SnapCoveLongShotAppendResult first =
        stitcher.appendFrame(snapCoveCropFrame(page, step, viewHeight));
    QVERIFY2(first.status == SnapCoveLongShotAppendResult::Status::Appended,
             qPrintable(QStringLiteral("status=%1 disp=%2 score=%3 second=%4 %5")
                            .arg(int(first.status))
                            .arg(first.displacement)
                            .arg(first.score)
                            .arg(first.secondScore)
                            .arg(first.detail)));
    QCOMPARE(first.displacement, step);

    const SnapCoveLongShotAppendResult second =
        stitcher.appendFrame(snapCoveCropFrame(page, step * 2, viewHeight));
    QVERIFY2(second.status == SnapCoveLongShotAppendResult::Status::Appended,
             qPrintable(QStringLiteral("status=%1 disp=%2 score=%3 second=%4 %5")
                            .arg(int(second.status))
                            .arg(second.displacement)
                            .arg(second.score)
                            .arg(second.secondScore)
                            .arg(second.detail)));
    const int heightAfterForward = stitcher.height();
    QCOMPARE(heightAfterForward, viewHeight + step * 2);

    const SnapCoveLongShotAppendResult back =
        stitcher.appendFrame(snapCoveCropFrame(page, step, viewHeight));
    QCOMPARE(back.displacement, -step);
    QCOMPARE(back.status, SnapCoveLongShotAppendResult::Status::NoNewContent);
    QCOMPARE(stitcher.height(), heightAfterForward);

    const SnapCoveLongShotAppendResult forward =
        stitcher.appendFrame(snapCoveCropFrame(page, step * 2, viewHeight));
    QCOMPARE(forward.status, SnapCoveLongShotAppendResult::Status::NoNewContent);
    QCOMPARE(stitcher.height(), heightAfterForward);
}

void TestLongShot::stitchingHandlesUpwardScrollWithPrepend()
{
    constexpr int width = 200;
    constexpr int viewHeight = 640;
    constexpr int step = 120;
    const QImage page = snapCoveMakePage(width, 2400, 0x2b2bu);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.setFirstFrame(snapCoveCropFrame(page, 1200, viewHeight)));

    const SnapCoveLongShotAppendResult up1 =
        stitcher.appendFrame(snapCoveCropFrame(page, 1200 - step, viewHeight));
    QVERIFY2(up1.status == SnapCoveLongShotAppendResult::Status::Appended,
             qPrintable(QStringLiteral("status=%1 disp=%2 score=%3 %4")
                            .arg(int(up1.status))
                            .arg(up1.displacement)
                            .arg(up1.score)
                            .arg(up1.detail)));
    QCOMPARE(up1.displacement, -step);

    QVERIFY(stitcher.appendFrame(snapCoveCropFrame(page, 1200 - step * 2, viewHeight)).status ==
            SnapCoveLongShotAppendResult::Status::Appended);

    QCOMPARE(stitcher.height(), viewHeight + step * 2);
    const QImage stitched = stitcher.image();
    QVERIFY(!stitched.isNull());

    const int startRow = 1200 - step * 2;
    const QImage expected = page.copy(0, startRow, width, viewHeight + step * 2);
    int mismatchedRows = 0;
    for (int y = 0; y < expected.height(); ++y)
    {
        if (memcmp(stitched.constScanLine(y), expected.constScanLine(y), size_t(width * 4)) != 0)
        {
            ++mismatchedRows;
        }
    }
    QCOMPARE(mismatchedRows, 0);
}

void TestLongShot::stitchingUpwardScrollAcrossChunkBoundaries()
{
    constexpr int width = 200;
    constexpr int viewHeight = 400;
    constexpr int step = 100;
    constexpr int startTop = 2600;
    const QImage page = snapCoveMakePage(width, 3000, 0x517u);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.setFirstFrame(snapCoveCropFrame(page, startTop, viewHeight)));

    int top = startTop;
    while (top > 0)
    {
        top = std::max(0, top - step);
        const SnapCoveLongShotAppendResult result =
            stitcher.appendFrame(snapCoveCropFrame(page, top, viewHeight), -1);
        QVERIFY2(result.status == SnapCoveLongShotAppendResult::Status::Appended,
                 qPrintable(QStringLiteral("top=%1 拼接失败: %2").arg(top).arg(result.detail)));
        QCOMPARE(result.displacement, -(step));
    }

    QCOMPARE(stitcher.height(), startTop + viewHeight);
    const QImage stitched = stitcher.image();
    QVERIFY(!stitched.isNull());
    QCOMPARE(stitched.size(), QSize(width, startTop + viewHeight));

    int mismatchedRows = 0;
    for (int y = 0; y < startTop + viewHeight; ++y)
    {
        if (memcmp(stitched.constScanLine(y), page.constScanLine(y), size_t(width * 4)) != 0)
        {
            ++mismatchedRows;
        }
    }
    QCOMPARE(mismatchedRows, 0);
}

void TestLongShot::previewImageSafeAfterUpwardPrepend()
{
    constexpr int width = 200;
    constexpr int viewHeight = 400;
    constexpr int step = 100;
    constexpr int startTop = 2600;
    const QImage page = snapCoveMakePage(width, 3000, 0x517u);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.setFirstFrame(snapCoveCropFrame(page, startTop, viewHeight)));

    int top = startTop;
    while (top > 0)
    {
        top = std::max(0, top - step);
        const SnapCoveLongShotAppendResult result =
            stitcher.appendFrame(snapCoveCropFrame(page, top, viewHeight), -1);
        QVERIFY2(result.status == SnapCoveLongShotAppendResult::Status::Appended,
                 qPrintable(QStringLiteral("top=%1 拼接失败: %2").arg(top).arg(result.detail)));

        const QImage preview = stitcher.previewImage(QSize(180, 180));
        QVERIFY(!preview.isNull());
        QVERIFY(preview.width() <= 180);
        QVERIFY(preview.height() <= 180);
    }

    QCOMPARE(stitcher.height(), startTop + viewHeight);
    const QImage stitched = stitcher.image();
    QVERIFY(!stitched.isNull());
    QCOMPARE(stitched.size(), QSize(width, startTop + viewHeight));
    int mismatchedRows = 0;
    for (int y = 0; y < startTop + viewHeight; ++y)
    {
        if (memcmp(stitched.constScanLine(y), page.constScanLine(y), size_t(width * 4)) != 0)
        {
            ++mismatchedRows;
        }
    }
    QCOMPARE(mismatchedRows, 0);

    const QImage preview = stitcher.previewImage(QSize(180, 180));
    QVERIFY(!preview.isNull());
}

void TestLongShot::stitchingRespectsMaxHeight()
{
    const QImage page = snapCoveMakePage(120, 2000, 0x99u);
    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(1000);
    QCOMPARE(stitcher.maxHeight(), 1000);

    QVERIFY(stitcher.setFirstFrame(snapCoveCropFrame(page, 0, 400)));
    QCOMPARE(stitcher.height(), 400);

    bool sawLimit = false;
    int top = 0;
    for (int i = 0; i < 20 && !sawLimit; ++i)
    {
        top += 100;
        const SnapCoveLongShotAppendResult result =
            stitcher.appendFrame(snapCoveCropFrame(page, top, 400));
        if (result.status == SnapCoveLongShotAppendResult::Status::LimitReached)
        {
            sawLimit = true;
        }
    }
    QVERIFY2(sawLimit, "未在达到最大高度时报告 LimitReached");
    QCOMPARE(stitcher.height(), 1000);
    QVERIFY(stitcher.image().height() == 1000);
}

void TestLongShot::stitchingRejectsOversizedScroll()
{
    const QImage page = snapCoveMakePage(120, 3000, 0x5u);
    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.setFirstFrame(snapCoveCropFrame(page, 0, 200)));

    const SnapCoveLongShotAppendResult result =
        stitcher.appendFrame(snapCoveCropFrame(page, 900, 200));
    QVERIFY(result.status == SnapCoveLongShotAppendResult::Status::MatchFailed ||
            result.displacement == 0);
    QCOMPARE(stitcher.height(), 200);
}

void TestLongShot::previewKeepsAspectRatio()
{
    const QImage page = snapCoveMakePage(200, 1600, 0x33u);
    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.setFirstFrame(snapCoveCropFrame(page, 0, 400)));

    const QImage preview = stitcher.previewImage(QSize(100, 100));
    QVERIFY(!preview.isNull());
    QCOMPARE(preview.size(), QSize(50, 100));
}

void TestLongShot::emptyStitcherProducesNoImage()
{
    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.isEmpty());
    QCOMPARE(stitcher.height(), 0);

    QString error;
    QVERIFY(stitcher.image(&error).isNull());
    QVERIFY(!error.isEmpty());
}

void TestLongShot::mismatchedFrameSizeIsRejected()
{
    const QImage page = snapCoveMakePage(200, 1200, 0x99u);
    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.setFirstFrame(snapCoveCropFrame(page, 0, 600)));
    const int before = stitcher.height();

    const SnapCoveLongShotAppendResult result =
        stitcher.appendFrame(snapCoveCropFrame(page, 120, 500));
    QCOMPARE(result.status, SnapCoveLongShotAppendResult::Status::MatchFailed);
    QVERIFY(result.detail.contains(QStringLiteral("尺寸")));
    QCOMPARE(stitcher.height(), before);
}

void TestLongShot::featurelessContentIsRejectedSafely()
{
    constexpr int width = 160;
    constexpr int viewHeight = 640;
    constexpr int step = 120;
    const int pageHeight = 2000;

    QImage page(width, pageHeight, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < pageHeight; ++y)
    {
        auto* line = reinterpret_cast<QRgb*>(page.scanLine(y));
        for (int x = 0; x < width; ++x)
        {
            const int value = qBound(0, 40 + (y * 3) / 2 + (x * 5) / 4, 255);
            line[x] = qRgb(value, qBound(0, value - 20, 255), qBound(0, 255 - value / 2, 255));
        }
    }

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.setFirstFrame(page.copy(0, 0, width, viewHeight)));
    const int before = stitcher.height();

    const SnapCoveLongShotAppendResult result =
        stitcher.appendFrame(page.copy(0, step, width, viewHeight));
    QVERIFY2(result.status == SnapCoveLongShotAppendResult::Status::MatchFailed ||
                 result.status == SnapCoveLongShotAppendResult::Status::NoChange,
             qPrintable(QStringLiteral("状态=%1 位移=%2 %3")
                            .arg(int(result.status))
                            .arg(result.displacement)
                            .arg(result.detail)));
    QCOMPARE(stitcher.height(), before);
}

QImage snapCoveMakeNotepadPage(int width, int totalLines, int lineHeight)
{
    QImage page(width, totalLines * lineHeight + 40, QImage::Format_ARGB32_Premultiplied);
    page.fill(QColor(240, 240, 240));
    QPainter painter(&page);
    QFont font(QStringLiteral("Consolas"));
    font.setPixelSize(lineHeight - 5);
    painter.setFont(font);
    painter.setPen(QColor(0, 0, 0));
    for (int line = 0; line < totalLines; ++line)
    {
        painter.drawText(QPoint(4, line * lineHeight + lineHeight - 5),
                         QStringLiteral("L%1 The quick brown fox jumps over the lazy dog %2")
                             .arg(line, 4, 10, QLatin1Char('0'))
                             .arg(line * 13 % 997));
        const int barX = 60 + (line * 37) % (width - 80);
        painter.fillRect(barX, line * lineHeight + 2, 3, lineHeight - 4,
                         QColor(200 - (line * 61) % 160, 30, 30));
    }
    painter.end();
    return page;
}

void TestLongShot::stitchingPeriodicContentKeepsDirection()
{
    constexpr int width = 480;
    constexpr int lineHeight = 20;
    constexpr int viewHeight = 400;
    const QImage page = snapCoveMakeNotepadPage(width, 200, lineHeight);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    int top = 0;
    QVERIFY2(stitcher.setFirstFrame(page.copy(0, top, width, viewHeight)), "首帧设置失败");

    const int steps[] = {40, 60, 20, 60, 40, 60, 20, 40};
    for (int i = 0; i < 8; ++i)
    {
        top += steps[i];
        const SnapCoveLongShotAppendResult result =
            stitcher.appendFrame(page.copy(0, top, width, viewHeight), +1);
        QVERIFY2(result.status == SnapCoveLongShotAppendResult::Status::Appended,
                 qPrintable(QStringLiteral("帧 %1 拼接失败: %2 (disp=%3)")
                                .arg(i)
                                .arg(result.detail)
                                .arg(result.displacement)));
        QVERIFY2(result.displacement == steps[i],
                 qPrintable(QStringLiteral("帧 %1 位移错误: 期望 %2 实际 %3")
                                .arg(i)
                                .arg(steps[i])
                                .arg(result.displacement)));
    }

    const QImage stitched = stitcher.image();
    QVERIFY(!stitched.isNull());
    QCOMPARE(stitched.size(), QSize(width, top + viewHeight));
    const QImage expected = page.copy(0, 0, width, stitcher.height());
    int mismatchedRows = 0;
    for (int y = 0; y < expected.height(); ++y)
    {
        if (memcmp(stitched.constScanLine(y), expected.constScanLine(y), size_t(width * 4)) != 0)
        {
            ++mismatchedRows;
        }
    }
    QCOMPARE(mismatchedRows, 0);
}

void TestLongShot::stitchingStaticPeriodicContentReportsNoChange()
{
    constexpr int width = 480;
    constexpr int lineHeight = 20;
    constexpr int viewHeight = 400;
    const QImage page = snapCoveMakeNotepadPage(width, 200, lineHeight);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.setFirstFrame(page.copy(0, 0, width, viewHeight)));
    const int before = stitcher.height();

    const QImage frame = page.copy(0, 0, width, viewHeight);
    for (int i = 0; i < 4; ++i)
    {
        const SnapCoveLongShotAppendResult result = stitcher.appendFrame(frame, +1);
        QCOMPARE(result.status, SnapCoveLongShotAppendResult::Status::NoChange);
        QCOMPARE(result.displacement, 0);
        QCOMPARE(stitcher.height(), before);
    }
}

void TestLongShot::stitchingBlinkingCursorIsNotTreatedAsScroll()
{
    constexpr int width = 320;
    constexpr int viewHeight = 420;
    constexpr int step = 90;
    const QImage page = snapCoveMakePage(width, 2200, 0x6du);
    const QImage first = snapCoveCropFrame(page, 300, viewHeight);

    QImage blinked = first.copy();
    {
        QPainter painter(&blinked);
        painter.fillRect(QRect(140, 210, 3, 18), QColor(20, 20, 20));
    }

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.setFirstFrame(first));
    const int before = stitcher.height();

    const SnapCoveLongShotAppendResult duplicate = stitcher.appendFrame(blinked, +1);
    QCOMPARE(duplicate.status, SnapCoveLongShotAppendResult::Status::NoChange);
    QVERIFY2(duplicate.duplicate,
             qPrintable(QStringLiteral("光标闪烁应判定为重复帧: %1").arg(duplicate.detail)));
    QCOMPARE(duplicate.displacement, 0);
    QCOMPARE(stitcher.height(), before);

    const SnapCoveLongShotAppendResult scrolled =
        stitcher.appendFrame(snapCoveCropFrame(page, 300 + step, viewHeight), +1);
    QVERIFY2(scrolled.status == SnapCoveLongShotAppendResult::Status::Appended,
             qPrintable(QStringLiteral("真实滚动仍应被采纳: %1 (disp=%2)")
                            .arg(scrolled.detail)
                            .arg(scrolled.displacement)));
    QCOMPARE(scrolled.displacement, step);
    QCOMPARE(stitcher.height(), before + step);
}

void TestLongShot::stitchingStaticPeriodicContentWithBlinkReportsDuplicate()
{
    constexpr int width = 320;
    constexpr int frameHeight = 400;
    constexpr int period = 20;

    QImage page(width, 1600, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < page.height(); ++y)
    {
        const QRgb color = (y / period) % 2 == 0 ? qRgb(28, 28, 28) : qRgb(228, 228, 228);
        auto* line = reinterpret_cast<QRgb*>(page.scanLine(y));
        for (int x = 0; x < width; ++x)
        {
            line[x] = color;
        }
    }

    const QImage first = page.copy(0, 400, width, frameHeight);
    QImage blinked = first.copy();
    {
        QPainter painter(&blinked);
        painter.fillRect(QRect(100, 200, 4, 20), QColor(30, 90, 220));
    }

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.setFirstFrame(first));
    const int before = stitcher.height();

    for (int i = 0; i < 3; ++i)
    {
        const SnapCoveLongShotAppendResult result = stitcher.appendFrame(blinked, +1);
        QCOMPARE(result.status, SnapCoveLongShotAppendResult::Status::NoChange);
        QVERIFY2(result.duplicate,
                 qPrintable(QStringLiteral("第 %1 帧应判定为重复: %2").arg(i).arg(result.detail)));
        QCOMPARE(result.displacement, 0);
        QCOMPARE(stitcher.height(), before);
    }
}

void TestLongShot::stitchingDuplicateFramesStopAfterTwoAttempts()
{
    const QImage page = snapCoveMakePage(240, 1200, 0x2f0u);
    const QImage frame = snapCoveCropFrame(page, 0, 320);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.setFirstFrame(frame));
    const int before = stitcher.height();

    int duplicateStreak = 0;
    int attempts = 0;
    for (int i = 0; i < 8; ++i)
    {
        const SnapCoveLongShotAppendResult result = stitcher.appendFrame(frame, +1);
        ++attempts;
        if (result.duplicate)
        {
            ++duplicateStreak;
        }
        else
        {
            duplicateStreak = 0;
        }
        if (duplicateStreak >= 2)
        {
            break;
        }
    }
    QCOMPARE(attempts, 2);
    QCOMPARE(duplicateStreak, 2);
    QCOMPARE(stitcher.height(), before);
    QCOMPARE(stitcher.frameCount(), 3);
}

void TestLongShot::oversizedScrollKeepsStitcherUsable()
{
    constexpr int width = 240;
    constexpr int viewHeight = 400;
    const QImage page = snapCoveMakePage(width, 3000, 0x7a3u);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.setFirstFrame(snapCoveCropFrame(page, 0, viewHeight)));
    const int before = stitcher.height();

    const SnapCoveLongShotAppendResult fling =
        stitcher.appendFrame(snapCoveCropFrame(page, 1200, viewHeight));
    QVERIFY2(fling.status == SnapCoveLongShotAppendResult::Status::MatchFailed ||
                 fling.status == SnapCoveLongShotAppendResult::Status::NoChange,
             qPrintable(QStringLiteral("甩滚不应被采纳: status=%1 disp=%2")
                            .arg(int(fling.status))
                            .arg(fling.displacement)));
    QCOMPARE(stitcher.height(), before);

    int top = 1200;
    int lastHeight = stitcher.height();
    for (int notch = 0; notch < 3; ++notch)
    {
        top += 120;
        const SnapCoveLongShotAppendResult result =
            stitcher.appendFrame(snapCoveCropFrame(page, top, viewHeight));
        QVERIFY2(
            result.status == SnapCoveLongShotAppendResult::Status::Appended,
            qPrintable(QStringLiteral("甩滚后第 %1 格失败: %2").arg(notch).arg(result.detail)));
        QCOMPARE(result.displacement, 120);
        QVERIFY2(stitcher.height() > lastHeight, "采纳的帧必须让长图增长");
        lastHeight = stitcher.height();
    }
}

void TestLongShot::wheelDrivenManualScrollingRecoversAfterFastScroll()
{
    constexpr int width = 240;
    constexpr int viewHeight = 400;
    const QImage page = snapCoveMakePage(width, 2400, 0x9c1u);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.setFirstFrame(snapCoveCropFrame(page, 0, viewHeight)));

    const SnapCoveLongShotAppendResult up =
        stitcher.appendFrame(snapCoveCropFrame(page, 0, viewHeight), -1);
    QVERIFY2(up.status == SnapCoveLongShotAppendResult::Status::NoChange ||
                 up.status == SnapCoveLongShotAppendResult::Status::NoNewContent,
             qPrintable(QStringLiteral("回滚状态异常: %1").arg(int(up.status))));

    int top = 0;
    for (int notch = 0; notch < 3; ++notch)
    {
        top += 130;
        const SnapCoveLongShotAppendResult result =
            stitcher.appendFrame(snapCoveCropFrame(page, top, viewHeight));
        QVERIFY2(result.status == SnapCoveLongShotAppendResult::Status::Appended,
                 qPrintable(QStringLiteral("第 %1 格失败: %2").arg(notch).arg(result.detail)));
        QCOMPARE(result.displacement, 130);
    }
    QCOMPARE(stitcher.height(), viewHeight + 130 * 3);
}

int snapCoveCountMismatchedPixels(const QImage& left, const QImage& right)
{
    if (left.size() != right.size())
    {
        return -1;
    }
    const QImage a = left.convertToFormat(QImage::Format_RGB32);
    const QImage b = right.convertToFormat(QImage::Format_RGB32);
    int mismatched = 0;
    for (int y = 0; y < a.height(); ++y)
    {
        const auto* lineA = reinterpret_cast<const QRgb*>(a.constScanLine(y));
        const auto* lineB = reinterpret_cast<const QRgb*>(b.constScanLine(y));
        for (int x = 0; x < a.width(); ++x)
        {
            if (lineA[x] != lineB[x])
            {
                ++mismatched;
            }
        }
    }
    return mismatched;
}

void TestLongShot::horizontalStitchingRotatesFramesAndRestoresOnExport()
{
    constexpr int pageWidth = 1400;
    constexpr int pageHeight = 300;
    constexpr int viewWidth = 400;
    constexpr int step = 120;
    const QImage page = snapCoveMakePage(pageWidth, pageHeight, 0x4c1u);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    stitcher.setHorizontal(true);
    QVERIFY(stitcher.isHorizontal());
    QVERIFY(stitcher.setFirstFrame(page.copy(0, 0, viewWidth, pageHeight)));

    QCOMPARE(stitcher.width(), pageHeight);
    QCOMPARE(stitcher.height(), viewWidth);

    int left = 0;
    while (left + viewWidth < pageWidth)
    {
        const int next = std::min(left + step, pageWidth - viewWidth);
        const SnapCoveLongShotAppendResult result =
            stitcher.appendFrame(page.copy(next, 0, viewWidth, pageHeight));
        QVERIFY2(result.status == SnapCoveLongShotAppendResult::Status::Appended ||
                     result.status == SnapCoveLongShotAppendResult::Status::LimitReached,
                 qPrintable(QStringLiteral("横向第 %1 帧失败: %2").arg(next).arg(result.detail)));
        QCOMPARE(result.displacement, next - left);
        left = next;
    }

    QCOMPARE(stitcher.height(), pageWidth);
    const QImage stitched = stitcher.image();
    QVERIFY(!stitched.isNull());
    QCOMPARE(stitched.size(), QSize(pageWidth, pageHeight));
    QCOMPARE(snapCoveCountMismatchedPixels(stitched, page), 0);

    const QSize output =
        SnapCoveLongShotEncoder::snapCoveOutputSize(stitcher, stitcher.isHorizontal());
    QCOMPARE(output, QSize(pageWidth, pageHeight));
}

void TestLongShot::horizontalScrollBackwardKeepsContent()
{
    constexpr int pageWidth = 1600;
    constexpr int pageHeight = 260;
    constexpr int viewWidth = 400;
    constexpr int step = 120;
    const QImage page = snapCoveMakePage(pageWidth, pageHeight, 0x2d7u);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    stitcher.setHorizontal(true);
    QVERIFY(stitcher.setFirstFrame(page.copy(0, 0, viewWidth, pageHeight)));
    QVERIFY(stitcher.appendFrame(page.copy(step, 0, viewWidth, pageHeight)).status ==
            SnapCoveLongShotAppendResult::Status::Appended);
    const int widthAfterForward = stitcher.height();

    const SnapCoveLongShotAppendResult back =
        stitcher.appendFrame(page.copy(0, 0, viewWidth, pageHeight));
    QCOMPARE(back.displacement, -step);
    QCOMPARE(back.status, SnapCoveLongShotAppendResult::Status::NoNewContent);
    QCOMPARE(stitcher.height(), widthAfterForward);
}

void TestLongShot::horizontalWebpExportKeepsOrientation()
{
    constexpr int pageWidth = 900;
    constexpr int pageHeight = 260;
    constexpr int viewWidth = 300;
    constexpr int step = 120;
    const QImage page = snapCoveMakePage(pageWidth, pageHeight, 0x7a3u);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    stitcher.setHorizontal(true);
    QVERIFY(stitcher.setFirstFrame(page.copy(0, 0, viewWidth, pageHeight)));
    int left = 0;
    while (left + viewWidth < pageWidth)
    {
        const int next = std::min(left + step, pageWidth - viewWidth);
        QVERIFY(stitcher.appendFrame(page.copy(next, 0, viewWidth, pageHeight)).status ==
                SnapCoveLongShotAppendResult::Status::Appended);
        left = next;
    }

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("横向长图.webp"));
    QString error;
    QVERIFY2(SnapCoveLongShotEncoder::snapCoveEncodeToFile(
                 stitcher, path, SnapCoveLongShotEncoder::Format::WebP, 92, true, &error),
             qPrintable(error));

    const QImage written = QImageReader(path).read();
    QVERIFY(!written.isNull());
    QCOMPARE(written.size(), QSize(pageWidth, pageHeight));

    const QImage rgb = written.convertToFormat(QImage::Format_RGB32);
    const QImage expected = page.convertToFormat(QImage::Format_RGB32);
    qint64 diff = 0;
    for (int y = 0; y < pageHeight; ++y)
    {
        const QRgb* a = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
        const QRgb* b = reinterpret_cast<const QRgb*>(expected.constScanLine(y));
        for (int x = 0; x < pageWidth; ++x)
        {
            diff += std::abs(qRed(a[x]) - qRed(b[x]));
            diff += std::abs(qGreen(a[x]) - qGreen(b[x]));
            diff += std::abs(qBlue(a[x]) - qBlue(b[x]));
        }
    }
    const double meanError = double(diff) / (double(pageWidth) * double(pageHeight) * 3.0);
    QVERIFY2(meanError < 24.0, qPrintable(QStringLiteral("WebP 平均误差 %1").arg(meanError)));
}

void TestLongShot::autoCropTrimsTailWhenScrollingBackUp()
{
    constexpr int width = 200;
    constexpr int viewHeight = 640;
    constexpr int step = 120;
    const QImage page = snapCoveMakePage(width, 2400, 0x6b1u);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    stitcher.setAutoCrop(true);
    QVERIFY(stitcher.autoCrop());
    QVERIFY(stitcher.setFirstFrame(snapCoveCropFrame(page, 0, viewHeight)));
    QVERIFY(stitcher.appendFrame(snapCoveCropFrame(page, step, viewHeight)).status ==
            SnapCoveLongShotAppendResult::Status::Appended);
    QVERIFY(stitcher.appendFrame(snapCoveCropFrame(page, step * 2, viewHeight)).status ==
            SnapCoveLongShotAppendResult::Status::Appended);
    QCOMPARE(stitcher.height(), viewHeight + step * 2);

    const SnapCoveLongShotAppendResult back =
        stitcher.appendFrame(snapCoveCropFrame(page, step, viewHeight), -1);
    QCOMPARE(back.displacement, -step);
    QCOMPARE(back.status, SnapCoveLongShotAppendResult::Status::NoNewContent);
    QCOMPARE(stitcher.height(), viewHeight + step);

    QCOMPARE(
        snapCoveCountMismatchedPixels(stitcher.image(), page.copy(0, 0, width, viewHeight + step)),
        0);

    const SnapCoveLongShotAppendResult again =
        stitcher.appendFrame(snapCoveCropFrame(page, step * 2, viewHeight));
    QCOMPARE(again.status, SnapCoveLongShotAppendResult::Status::Appended);
    QCOMPARE(again.displacement, step);
    QCOMPARE(stitcher.height(), viewHeight + step * 2);
    QCOMPARE(snapCoveCountMismatchedPixels(stitcher.image(),
                                           page.copy(0, 0, width, viewHeight + step * 2)),
             0);
}

void TestLongShot::autoCropTrimsHeadWhenScrollingBackDown()
{
    constexpr int width = 200;
    constexpr int viewHeight = 640;
    constexpr int step = 120;
    const QImage page = snapCoveMakePage(width, 3000, 0x8e5u);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    stitcher.setAutoCrop(true);
    QVERIFY(stitcher.setFirstFrame(snapCoveCropFrame(page, 1200, viewHeight)));
    QVERIFY(stitcher.appendFrame(snapCoveCropFrame(page, 1200 - step, viewHeight), -1).status ==
            SnapCoveLongShotAppendResult::Status::Appended);
    QVERIFY(stitcher.appendFrame(snapCoveCropFrame(page, 1200 - step * 2, viewHeight), -1).status ==
            SnapCoveLongShotAppendResult::Status::Appended);
    QCOMPARE(stitcher.height(), viewHeight + step * 2);

    const SnapCoveLongShotAppendResult down =
        stitcher.appendFrame(snapCoveCropFrame(page, 1200 - step, viewHeight), +1);
    QCOMPARE(down.displacement, step);
    QCOMPARE(down.status, SnapCoveLongShotAppendResult::Status::NoNewContent);
    QCOMPARE(stitcher.height(), viewHeight + step);

    const int startRow = 1200 - step;
    QCOMPARE(snapCoveCountMismatchedPixels(stitcher.image(),
                                           page.copy(0, startRow, width, viewHeight + step)),
             0);

    QVERIFY(stitcher.appendFrame(snapCoveCropFrame(page, 1200, viewHeight)).status ==
            SnapCoveLongShotAppendResult::Status::NoNewContent);
    QCOMPARE(stitcher.height(), viewHeight + step);

    const SnapCoveLongShotAppendResult next =
        stitcher.appendFrame(snapCoveCropFrame(page, 1200 + step, viewHeight));
    QVERIFY2(next.status == SnapCoveLongShotAppendResult::Status::Appended,
             qPrintable(QStringLiteral("裁头后追加失败: %1").arg(next.detail)));
    QCOMPARE(next.displacement, step);
    QCOMPARE(stitcher.height(), viewHeight + step * 2);
    QCOMPARE(snapCoveCountMismatchedPixels(stitcher.image(),
                                           page.copy(0, startRow, width, viewHeight + step * 2)),
             0);
}

void TestLongShot::autoCropDisabledKeepsRedundantContent()
{
    constexpr int width = 200;
    constexpr int viewHeight = 640;
    constexpr int step = 120;
    const QImage page = snapCoveMakePage(width, 2400, 0x6b1u);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(!stitcher.autoCrop());
    QVERIFY(stitcher.setFirstFrame(snapCoveCropFrame(page, 0, viewHeight)));
    QVERIFY(stitcher.appendFrame(snapCoveCropFrame(page, step, viewHeight)).status ==
            SnapCoveLongShotAppendResult::Status::Appended);
    QVERIFY(stitcher.appendFrame(snapCoveCropFrame(page, step * 2, viewHeight)).status ==
            SnapCoveLongShotAppendResult::Status::Appended);

    QVERIFY(stitcher.appendFrame(snapCoveCropFrame(page, step, viewHeight), -1).status ==
            SnapCoveLongShotAppendResult::Status::NoNewContent);
    QCOMPARE(stitcher.height(), viewHeight + step * 2);
}

void TestLongShot::superLongThresholdMatchesReference()
{
    QCOMPARE(SnapCoveLongShotStitcher::snapCoveSuperLongHeight, 29000);
    QVERIFY(!SnapCoveLongShotEncoder::snapCoveIsSuperLong(1200, 28999));
    QVERIFY(SnapCoveLongShotEncoder::snapCoveIsSuperLong(1200, 29000));
    QVERIFY(SnapCoveLongShotEncoder::snapCoveIsSuperLong(29000, 600));
}

void TestLongShot::encoderWritesPngRowByRow()
{
    constexpr int width = 240;
    constexpr int viewHeight = 300;
    const QImage page = snapCoveMakePage(width, 1500, 0x51a7u);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.setFirstFrame(snapCoveCropFrame(page, 0, viewHeight)));
    for (int top = 120; top + viewHeight <= 1500; top += 120)
    {
        QVERIFY(stitcher.appendFrame(snapCoveCropFrame(page, top, viewHeight)).status ==
                SnapCoveLongShotAppendResult::Status::Appended);
    }

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("长图.png"));

    SnapCoveLongShotEncoder::Format format = SnapCoveLongShotEncoder::Format::WebP;
    QVERIFY(SnapCoveLongShotEncoder::snapCoveFormatForPath(path, &format));
    QCOMPARE(format, SnapCoveLongShotEncoder::Format::Png);
    QVERIFY(SnapCoveLongShotEncoder::snapCoveSupportsStreaming(format));

    QString error;
    QVERIFY2(
        SnapCoveLongShotEncoder::snapCoveEncodeToFile(stitcher, path, format, 92, false, &error),
        qPrintable(error));
    QVERIFY(QFile::exists(path));

    QImageReader reader(path);
    const QImage written = reader.read();
    QVERIFY(!written.isNull());
    QCOMPARE(written.size(), QSize(width, stitcher.height()));
    QCOMPARE(snapCoveCountMismatchedPixels(written, stitcher.image()), 0);
}

void TestLongShot::encoderWritesJpegRowByRow()
{
    constexpr int width = 240;
    constexpr int viewHeight = 320;
    const int pageHeight = 1200;

    QImage page(width, pageHeight, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < pageHeight; ++y)
    {
        auto* line = reinterpret_cast<QRgb*>(page.scanLine(y));
        for (int x = 0; x < width; ++x)
        {
            const int band = (y / 60) % 4;
            const int r = qBound(0, 40 + (y * 180) / pageHeight + band * 8, 255);
            const int g = qBound(0, 60 + (x * 150) / width + band * 12, 255);
            const int b = qBound(0, 90 + ((x + y) * 120) / (width + pageHeight), 255);
            line[x] = qRgb(r, g, b);
        }
    }

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.setFirstFrame(snapCoveCropFrame(page, 0, viewHeight)));
    for (int top = 120; top + viewHeight <= pageHeight; top += 120)
    {
        QVERIFY(stitcher.appendFrame(snapCoveCropFrame(page, top, viewHeight)).status ==
                SnapCoveLongShotAppendResult::Status::Appended);
    }

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("long.jpg"));

    QString error;
    QVERIFY2(SnapCoveLongShotEncoder::snapCoveEncodeToFile(
                 stitcher, path, SnapCoveLongShotEncoder::Format::Jpeg, 95, false, &error),
             qPrintable(error));

    QImageReader reader(path);
    const QImage written = reader.read();
    QVERIFY(!written.isNull());
    QCOMPARE(written.size(), QSize(width, stitcher.height()));

    const QImage expected = stitcher.image().convertToFormat(QImage::Format_RGB32);
    const QImage actual = written.convertToFormat(QImage::Format_RGB32);
    qint64 totalDiff = 0;
    qint64 samples = 0;
    for (int y = 0; y < expected.height(); ++y)
    {
        const auto* lineE = reinterpret_cast<const QRgb*>(expected.constScanLine(y));
        const auto* lineA = reinterpret_cast<const QRgb*>(actual.constScanLine(y));
        for (int x = 0; x < expected.width(); ++x)
        {
            totalDiff += std::abs(qRed(lineE[x]) - qRed(lineA[x]));
            totalDiff += std::abs(qGreen(lineE[x]) - qGreen(lineA[x]));
            totalDiff += std::abs(qBlue(lineE[x]) - qBlue(lineA[x]));
            samples += 3;
        }
    }
    const double meanError = samples > 0 ? double(totalDiff) / double(samples) : 255.0;
    QVERIFY2(meanError < 12.0, qPrintable(QStringLiteral("JPEG 平均误差过大: %1").arg(meanError)));
}

void TestLongShot::encoderRejectsJpegBeyondDimensionLimit()
{
    QString error;
    QVERIFY(!SnapCoveLongShotEncoder::snapCoveCheckSize(SnapCoveLongShotEncoder::Format::Jpeg, 800,
                                                        65001, &error));
    QVERIFY(error.contains(QStringLiteral("65000")));
    QVERIFY(SnapCoveLongShotEncoder::snapCoveCheckSize(SnapCoveLongShotEncoder::Format::Jpeg, 800,
                                                       65000, &error));

    error.clear();
    QVERIFY(SnapCoveLongShotEncoder::snapCoveCheckSize(SnapCoveLongShotEncoder::Format::Png, 1920,
                                                       30000, &error));
    QVERIFY(SnapCoveLongShotEncoder::snapCoveCheckSize(SnapCoveLongShotEncoder::Format::Png, 1200,
                                                       1600, &error));
    QVERIFY(SnapCoveLongShotEncoder::snapCoveCheckSize(SnapCoveLongShotEncoder::Format::Png, 6000,
                                                       30000, &error));
    QVERIFY(!SnapCoveLongShotEncoder::snapCoveCheckSize(SnapCoveLongShotEncoder::Format::Png,
                                                        1000001, 100, &error));
    QVERIFY(!error.isEmpty());
    error.clear();
    QVERIFY(!SnapCoveLongShotEncoder::snapCoveCheckSize(SnapCoveLongShotEncoder::Format::Png, 60000,
                                                        60000, &error));
}

void TestLongShot::encoderWritesHorizontalPngRowByRow()
{
    constexpr int pageWidth = 900;
    constexpr int pageHeight = 260;
    constexpr int viewWidth = 300;
    constexpr int step = 100;
    const QImage page = snapCoveMakePage(pageWidth, pageHeight, 0x77c3u);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    stitcher.setHorizontal(true);
    QVERIFY(stitcher.setFirstFrame(page.copy(0, 0, viewWidth, pageHeight)));

    int left = 0;
    while (left + viewWidth < pageWidth)
    {
        const int next = std::min(left + step, pageWidth - viewWidth);
        QVERIFY(stitcher.appendFrame(page.copy(next, 0, viewWidth, pageHeight)).status ==
                SnapCoveLongShotAppendResult::Status::Appended);
        left = next;
    }

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("横向长图.png"));

    QString error;
    QVERIFY2(SnapCoveLongShotEncoder::snapCoveEncodeToFile(
                 stitcher, path, SnapCoveLongShotEncoder::Format::Png, 92, true, &error),
             qPrintable(error));

    QImageReader reader(path);
    const QImage written = reader.read();
    QVERIFY(!written.isNull());
    QCOMPARE(written.size(), QSize(pageWidth, pageHeight));
    QCOMPARE(snapCoveCountMismatchedPixels(written, page), 0);
}

void TestLongShot::encoderWritesHorizontalPngAcrossChunks()
{
    constexpr int pageWidth = 1800;
    constexpr int pageHeight = 280;
    constexpr int viewWidth = 700;
    constexpr int step = 90;
    const QImage page = snapCoveMakePage(pageWidth, pageHeight, 0x91b4u);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    stitcher.setHorizontal(true);
    QVERIFY(stitcher.setFirstFrame(page.copy(0, 0, viewWidth, pageHeight)));

    int left = 0;
    while (left + viewWidth < pageWidth)
    {
        const int next = std::min(left + step, pageWidth - viewWidth);
        QVERIFY(stitcher.appendFrame(page.copy(next, 0, viewWidth, pageHeight)).status ==
                SnapCoveLongShotAppendResult::Status::Appended);
        left = next;
    }
    QVERIFY(stitcher.tileCount() > 1);

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("横向跨块长图.png"));

    QString error;
    QVERIFY2(SnapCoveLongShotEncoder::snapCoveEncodeToFile(
                 stitcher, path, SnapCoveLongShotEncoder::Format::Png, 92, true, &error),
             qPrintable(error));

    const QImage written = QImageReader(path).read();
    QVERIFY(!written.isNull());
    QCOMPARE(written.size(), QSize(pageWidth, pageHeight));
    QCOMPARE(snapCoveCountMismatchedPixels(written, page), 0);
}

void TestLongShot::encoderReportsMissingContent()
{
    SnapCoveLongShotStitcher stitcher;
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("empty.png"));

    QString error;
    QVERIFY(!SnapCoveLongShotEncoder::snapCoveEncodeToFile(
        stitcher, path, SnapCoveLongShotEncoder::Format::Png, 92, false, &error));
    QVERIFY(!error.isEmpty());
    QVERIFY(!QFile::exists(path));
}

void TestLongShot::matcherDetectsVerticalDisplacementBothDirections()
{
    const QImage page = snapCoveMakePage(200, 1200, 0xa17u);
    const QImage first = snapCoveCropFrame(page, 300, 300);
    const QImage scrolledDown = snapCoveCropFrame(page, 300 + 120, 300);
    const QImage scrolledUp = snapCoveCropFrame(page, 300 - 120, 300);

    SnapCoveLongShotMatcher matcher;

    const SnapCoveOffsetMatch down = matcher.detect(first, scrolledDown, 2147483647, 2147483647);
    QVERIFY2(down.ok, qPrintable(down.detail));
    QCOMPARE(down.bestOffset, 120);
    QVERIFY2(down.bestScore < 0.05,
             qPrintable(QStringLiteral("向下位移得分过高: %1").arg(down.bestScore)));

    matcher.reset();
    const SnapCoveOffsetMatch up = matcher.detect(first, scrolledUp, 2147483647, 2147483647);
    QVERIFY2(up.ok, qPrintable(up.detail));
    QCOMPARE(up.bestOffset, -120);
    QVERIFY2(up.bestScore < 0.05,
             qPrintable(QStringLiteral("向上位移得分过高: %1").arg(up.bestScore)));
}

void TestLongShot::matcherReportsNoChangeForIdenticalFrames()
{
    const QImage page = snapCoveMakePage(200, 800, 0x31u);
    const QImage frame = snapCoveCropFrame(page, 100, 260);

    SnapCoveLongShotMatcher matcher;
    const SnapCoveOffsetMatch result = matcher.detect(frame, frame, 2147483647, 2147483647);
    QVERIFY2(result.ok, qPrintable(result.detail));
    QCOMPARE(result.bestOffset, 0);
}

void TestLongShot::matcherRejectsFeaturelessContent()
{
    QImage flat(160, 300, QImage::Format_ARGB32_Premultiplied);
    flat.fill(QColor(180, 190, 200));

    SnapCoveLongShotMatcher matcher;
    const SnapCoveOffsetMatch result = matcher.detect(flat, flat, 2147483647, 2147483647);
    if (result.ok)
    {
        QCOMPARE(result.bestOffset, 0);
    }
    else
    {
        QVERIFY2(result.ambiguous || result.bestOffset == 0,
                 qPrintable(QStringLiteral("无特征画面返回了可疑位移 %1: %2")
                                .arg(result.bestOffset)
                                .arg(result.detail)));
    }
}

void TestLongShot::matcherHonorsAsymmetricSearchWindow()
{
    const QImage page = snapCoveMakePage(200, 1200, 0xb29u);
    const QImage first = snapCoveCropFrame(page, 500, 300);
    const QImage scrolledUp = snapCoveCropFrame(page, 500 - 200, 300);

    SnapCoveLongShotMatcher matcher;
    const SnapCoveOffsetMatch blocked = matcher.detect(first, scrolledUp, 2147483647, 64);
    QVERIFY2(!blocked.ok || blocked.bestOffset == 0,
             qPrintable(QStringLiteral("反方向位移不应被采纳: %1 (%2)")
                            .arg(blocked.bestOffset)
                            .arg(blocked.detail)));

    matcher.reset();
    const SnapCoveOffsetMatch allowed = matcher.detect(first, scrolledUp, 64, 2147483647);
    QVERIFY2(allowed.ok, qPrintable(allowed.detail));
    QCOMPARE(allowed.bestOffset, -200);
}

void TestLongShot::matcherDirectionHintBreaksPeriodicTies()
{
    constexpr int width = 480;
    constexpr int lineHeight = 20;
    const QImage page = snapCoveMakeNotepadPage(width, 120, lineHeight);
    const QImage first = page.copy(0, 200, width, 300);
    const QImage scrolled = page.copy(0, 220, width, 300);

    SnapCoveLongShotMatcher matcher;
    const SnapCoveOffsetMatch result = matcher.detect(first, scrolled, 2147483647, 2147483647, +1);
    QVERIFY2(result.ok, qPrintable(result.detail));
    QCOMPARE(result.bestOffset, lineHeight);
}

void TestLongShot::matcherDirectionHintOverridesContinuityOnReversal()
{
    constexpr int width = 240;
    constexpr int frameHeight = 300;
    constexpr int period = 20;

    QImage page(width, 1600, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < page.height(); ++y)
    {
        const QRgb color = (y / period) % 2 == 0 ? qRgb(28, 28, 28) : qRgb(228, 228, 228);
        auto* line = reinterpret_cast<QRgb*>(page.scanLine(y));
        for (int x = 0; x < width; ++x)
        {
            line[x] = color;
        }
    }

    const QImage first = page.copy(0, 400, width, frameHeight);
    const QImage scrolledDown = page.copy(0, 400 + period, width, frameHeight);

    SnapCoveLongShotMatcher matcher;
    const SnapCoveOffsetMatch forward =
        matcher.detect(first, scrolledDown, 2147483647, 2147483647, +1);
    QVERIFY2(forward.ok, qPrintable(forward.detail));
    QCOMPARE(forward.bestOffset, period);

    const SnapCoveOffsetMatch reversed =
        matcher.detect(scrolledDown, first, 2147483647, 2147483647, -1);
    QVERIFY2(reversed.ok, qPrintable(reversed.detail));
    QCOMPARE(reversed.bestOffset, -period);
}

void TestLongShot::matcherAmbiguousKeepsContinuousShift()
{
    constexpr int width = 320;
    constexpr int frameHeight = 300;
    const QImage page = snapCoveMakePage(width, 2400, 0x7e5u);
    const QImage first = snapCoveCropFrame(page, 300, frameHeight);
    const QImage cleanSecond = snapCoveCropFrame(page, 300 + 150, frameHeight);

    QImage second = cleanSecond.copy();
    QPainter painter(&second);
    painter.setOpacity(0.5);
    painter.drawImage(0, frameHeight / 2, first, 0, frameHeight / 2, width, frameHeight / 2);
    painter.end();

    SnapCoveLongShotMatcher matcher;
    const SnapCoveOffsetMatch prior = matcher.detect(first, cleanSecond, 2147483647, 2147483647);
    QVERIFY2(prior.ok, qPrintable(prior.detail));
    QCOMPARE(prior.bestOffset, 150);

    const SnapCoveOffsetMatch result = matcher.detect(cleanSecond, second, 2147483647, 2147483647);
    if (result.ok)
    {
        QVERIFY2(
            result.bestOffset > 0,
            qPrintable(QStringLiteral("连续滚动不应回退到非正向位移: %1").arg(result.bestOffset)));
        QVERIFY2(result.bestOffset <= 150 + 96,
                 qPrintable(QStringLiteral("连续滚动位移不应跳变过大: %1").arg(result.bestOffset)));
    }
    else
    {
        QVERIFY2(
            !result.ambiguous,
            qPrintable(QStringLiteral("同向连续滚动不应因歧义直接失败: %1").arg(result.detail)));
    }
}

void TestLongShot::matcherRejectsPeriodicShiftWhenFrameNearlyStill()
{
    constexpr int width = 320;
    constexpr int frameHeight = 400;
    constexpr int period = 20;

    QImage page(width, 1600, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < page.height(); ++y)
    {
        const QRgb color = (y / period) % 2 == 0 ? qRgb(30, 30, 30) : qRgb(225, 225, 225);
        auto* line = reinterpret_cast<QRgb*>(page.scanLine(y));
        for (int x = 0; x < width; ++x)
        {
            line[x] = color;
        }
    }

    const QImage first = page.copy(0, 400, width, frameHeight);
    QImage blinked = first.copy();
    {
        QPainter painter(&blinked);
        painter.fillRect(QRect(120, 210, 4, 18), QColor(40, 100, 220));
    }

    SnapCoveLongShotMatcher matcher;
    const SnapCoveOffsetMatch result = matcher.detect(first, blinked, 2147483647, 2147483647, +1);
    QVERIFY2(result.ok, qPrintable(result.detail));
    QCOMPARE(result.bestOffset, 0);
    QVERIFY2(result.stillScore <= 0.01,
             qPrintable(QStringLiteral("静止画面得分应接近 0: %1").arg(result.stillScore)));
}

void TestLongShot::matcherExclusionMaskIgnoresPinnedOverlay()
{
    constexpr int width = 320;
    constexpr int pageHeight = 1200;
    const QImage page = snapCoveMakePage(width, pageHeight, 0x9c0u);
    const QImage cleanFirst = snapCoveCropFrame(page, 200, 300);
    const QImage cleanSecond = snapCoveCropFrame(page, 200 + 90, 300);

    QImage first = cleanFirst.copy();
    QImage second = cleanSecond.copy();
    for (QImage* image : {&first, &second})
    {
        QPainter painter(image);
        painter.fillRect(QRect(0, 40, width, 24), QColor(255, 170, 40));
    }

    SnapCoveLongShotMatcher matcher;
    (void)matcher.detect(first, second, 2147483647, 2147483647);

    QImage mask(first.size(), QImage::Format_Grayscale8);
    mask.fill(255);
    for (int y = 40; y < 64; ++y)
    {
        std::memset(mask.scanLine(y), 0, size_t(width));
    }

    matcher.reset();
    const SnapCoveOffsetMatch masked =
        matcher.detect(first, second, 2147483647, 2147483647, 0, mask);
    QVERIFY2(masked.ok, qPrintable(masked.detail));
    QCOMPARE(masked.bestOffset, 90);
    QVERIFY2(masked.bestScore < 0.30 && masked.bestScore >= 0.0,
             qPrintable(QStringLiteral("最佳位移评分应可信: %1").arg(masked.bestScore)));
    QVERIFY2(masked.secondScore >= masked.bestScore * 1.5,
             qPrintable(QStringLiteral("掩膜后次优评分应显著拉开: %1 vs %2")
                            .arg(masked.bestScore)
                            .arg(masked.secondScore)));
}

void TestLongShot::stitcherExclusionMaskIgnoresPinnedOverlay()
{
    constexpr int width = 240;
    constexpr int viewHeight = 300;
    constexpr int step = 100;
    constexpr int pageHeight = 1500;
    const QImage page = snapCoveMakePage(width, pageHeight, 0x77e5u);

    QImage overlayFirst = snapCoveCropFrame(page, 0, viewHeight).copy();
    QPainter painter(&overlayFirst);
    painter.fillRect(QRect(0, 0, width, 18), QColor(90, 200, 250));
    painter.end();

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QString error;
    QVERIFY2(stitcher.setFirstFrame(overlayFirst, &error), qPrintable(error));

    QImage mask(viewHeight > 0 ? overlayFirst.size() : QSize(), QImage::Format_Grayscale8);
    mask = QImage(overlayFirst.size(), QImage::Format_Grayscale8);
    mask.fill(255);
    for (int y = 0; y < 18; ++y)
    {
        std::memset(mask.scanLine(y), 0, size_t(width));
    }

    for (int top = step; top + viewHeight <= pageHeight; top += step)
    {
        QImage frame = snapCoveCropFrame(page, top, viewHeight).copy();
        QPainter framePainter(&frame);
        framePainter.fillRect(QRect(0, 0, width, 18), QColor(90, 200, 250));
        framePainter.end();
        const SnapCoveLongShotAppendResult result =
            stitcher.appendFrame(frame, +1, 2147483647, 2147483647, mask);
        QVERIFY2(result.status == SnapCoveLongShotAppendResult::Status::Appended,
                 qPrintable(QStringLiteral("top=%1 status=%2 %3")
                                .arg(top)
                                .arg(int(result.status))
                                .arg(result.detail)));
    }

    const QImage stitched = stitcher.image();
    QCOMPARE(stitched.height(), pageHeight);
    const QRgb bandColor = QColor(90, 200, 250).rgb();
    int mismatched = 0;
    int firstBadRow = -1;
    for (int y = 0; y < pageHeight; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            const QRgb got = stitched.pixel(x, y);
            const QRgb want = y < 18 ? bandColor : page.pixel(x, y);
            if (got != want)
            {
                ++mismatched;
                if (firstBadRow < 0)
                {
                    firstBadRow = y;
                }
            }
        }
    }
    QVERIFY2(mismatched == 0,
             qPrintable(QStringLiteral("拼接结果应与原页逐像素一致: %1 个像素不同, 首行 %2")
                            .arg(mismatched)
                            .arg(firstBadRow)));
}

void TestLongShot::previewImageTracksAppendedContent()
{
    constexpr int width = 220;
    constexpr int viewHeight = 260;
    constexpr int step = 90;
    constexpr int pageHeight = 1200;
    const QImage page = snapCoveMakePage(width, pageHeight, 0x5eedu);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QString error;
    QVERIFY2(stitcher.setFirstFrame(snapCoveCropFrame(page, 0, viewHeight), &error),
             qPrintable(error));

    const QImage firstPreview = stitcher.previewImage(QSize(220, 400));
    QCOMPARE(firstPreview.width(), width);
    QCOMPARE(firstPreview.height(), viewHeight);
    const int initialHeight = stitcher.height();

    int appended = 0;
    for (int top = step; top + viewHeight <= pageHeight; top += step)
    {
        if (stitcher.appendFrame(snapCoveCropFrame(page, top, viewHeight)).status ==
            SnapCoveLongShotAppendResult::Status::Appended)
        {
            ++appended;
        }
    }
    QVERIFY(appended > 0);
    QVERIFY(stitcher.height() > initialHeight);

    const QImage laterPreview = stitcher.previewImage(QSize(220, 400));
    QVERIFY2(laterPreview.height() > firstPreview.height(),
             qPrintable(QStringLiteral("预览高度应随拼接增长: %1 -> %2")
                            .arg(firstPreview.height())
                            .arg(laterPreview.height())));
    QCOMPARE(laterPreview.height(), 400);
    QVERIFY2(laterPreview.width() >= 70 && laterPreview.width() <= 80,
             qPrintable(QStringLiteral("预览宽度应等比缩放: %1").arg(laterPreview.width())));
    const double ratioPreview = double(laterPreview.height()) / double(laterPreview.width());
    const double ratioActual = double(stitcher.height()) / double(stitcher.width());
    QVERIFY2(
        std::abs(ratioPreview - ratioActual) / ratioActual < 0.05,
        qPrintable(
            QStringLiteral("预览纵横比偏差过大: %1 vs %2").arg(ratioPreview).arg(ratioActual)));
}

void TestLongShot::previewCoversWholeSelection()
{
    constexpr int width = 300;
    constexpr int viewHeight = 400;
    constexpr int step = 200;
    constexpr int pageHeight = 3000;
    const QImage page = snapCoveMakePage(width, pageHeight, 0x7a11u);

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(20000);
    QVERIFY(stitcher.setFirstFrame(snapCoveCropFrame(page, 0, viewHeight)));
    for (int top = step; top + viewHeight <= pageHeight; top += step)
    {
        stitcher.appendFrame(snapCoveCropFrame(page, top, viewHeight));
    }
    QCOMPARE(stitcher.height(), pageHeight);

    const QSize maximum(180, 420);
    const QImage preview = stitcher.previewImage(maximum);
    QVERIFY(!preview.isNull());
    QVERIFY(preview.width() <= maximum.width());
    QVERIFY(preview.height() <= maximum.height());
    QCOMPARE(preview.height(), maximum.height());

    const double previewRatio = double(preview.width()) / double(preview.height());
    const double actualRatio = double(stitcher.width()) / double(stitcher.height());
    QVERIFY2(std::abs(previewRatio - actualRatio) / actualRatio < 0.05,
             qPrintable(QStringLiteral("预览应覆盖完整选区，而不是只取尾部: "
                                       "预览 %1x%2，拼接 %3x%4")
                            .arg(preview.width())
                            .arg(preview.height())
                            .arg(stitcher.width())
                            .arg(stitcher.height())));
}

void TestLongShot::trimSelectionPullsInBorderEdges()
{
    const QRect content(100, 137, 480, 400);
    const QRect trimmed =
        snapcove::snapCoveTrimSelectionToContent(QRect(98, 137, 242, 400), content, 8);
    QCOMPARE(trimmed, QRect(100, 137, 240, 400));

    const QRect allSides =
        snapcove::snapCoveTrimSelectionToContent(QRect(97, 135, 486, 404), content, 8);
    QCOMPARE(allSides, content);
}

void TestLongShot::trimSelectionKeepsIntentionallyWideSelection()
{
    const QRect content(100, 137, 480, 400);
    QVERIFY(snapcove::snapCoveTrimSelectionToContent(QRect(60, 137, 300, 400), content, 8)
                .isNull());
    QVERIFY(snapcove::snapCoveTrimSelectionToContent(QRect(200, 200, 100, 100), content, 8)
                .isNull());
    QVERIFY(snapcove::snapCoveTrimSelectionToContent(QRect(98, 137, 242, 400), content, 0)
                .isNull());
}

void TestLongShot::trimSelectionIgnoresUnrelatedContent()
{
    QVERIFY(snapcove::snapCoveTrimSelectionToContent(QRect(100, 137, 242, 400),
                                                     QRect(2000, 2000, 100, 100), 8)
                .isNull());
    QVERIFY(snapcove::snapCoveTrimSelectionToContent(QRect(99, 137, 5, 400),
                                                     QRect(100, 137, 480, 400), 8)
                .isNull());
}

QTEST_MAIN(TestLongShot)
#include "test_long_shot.moc"
