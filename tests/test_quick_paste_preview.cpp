// @Author      ：幸运锦鲤
// @Time        : 2026-12-20
// @version     : C++
// @Update time : 2026-12-23
// @Description : 快速粘贴预览测试

#include <snapcove/SnapCovePreviewHtml.h>

#include <QTextBlock>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextFragment>
#include <QtTest>

using namespace snapcove;

namespace
{

const QString kChromiumFontList = QStringLiteral(
    "-apple-system, BlinkMacSystemFont, &quot;Segoe UI&quot;, Roboto, &quot;Helvetica Neue&quot;, "
    "Arial, &quot;Noto Sans&quot;, sans-serif, &quot;Apple Color Emoji&quot;, "
    "&quot;Segoe UI Emoji&quot;, &quot;Noto Color Emoji&quot;");

QString snapCoveChromiumHtml()
{
    return QStringLiteral(
               "<span style=\"color: #171d28; font-family: %1; font-size: 14px;\">"
               "2026-12-15 [INFO] id=bf20fb6e gen=1</span>")
        .arg(kChromiumFontList);
}

QStringList snapCoveFontFamilies(const QTextCharFormat& format)
{
    return format.property(QTextFormat::FontFamilies).toStringList();
}

void snapCoveCollectFragmentFormats(const QTextDocument* document, QList<QTextCharFormat>* formats)
{
    for (QTextBlock block = document->begin(); block.isValid(); block = block.next())
    {
        for (QTextBlock::iterator it = block.begin(); !it.atEnd(); ++it)
        {
            if (it.fragment().isValid())
            {
                formats->append(it.fragment().charFormat());
            }
        }
    }
}

}

class TestQuickPastePreview : public QObject
{
    Q_OBJECT

  private slots:
    void sanitizeReplacesBrowserFontFamily();
    void sanitizeKeepsMonospaceAsFixedFont();
    void sanitizeRewritesFontTagAndStyleBlock();
    void sanitizeLeavesPlainHtmlUntouched();
    void resetPreventsPlainTextInheritingHtmlFormat();
    void sanitizedHtmlAvoidsEmojiFallbackFamilies();
};

void TestQuickPastePreview::sanitizeReplacesBrowserFontFamily()
{
    const QString html = snapCoveChromiumHtml();
    const QString sanitized = snapCoveSanitizePreviewHtml(html);
    QVERIFY(!sanitized.contains(QStringLiteral("Noto Color Emoji")));
    QVERIFY(!sanitized.contains(QStringLiteral("-apple-system")));
    QVERIFY(!sanitized.contains(QStringLiteral("Segoe UI")));
    QVERIFY(!sanitized.contains(QStringLiteral("Apple Color Emoji")));
    QVERIFY(sanitized.contains(QStringLiteral("font-family: %1").arg(snapCovePreviewFontFamily())));
    QVERIFY(sanitized.contains(QStringLiteral("color: #171d28")));
    QVERIFY(sanitized.contains(QStringLiteral("font-size: 14px")));
    QVERIFY(sanitized.contains(QStringLiteral("2026-12-15 [INFO] id=bf20fb6e gen=1")));
}

void TestQuickPastePreview::sanitizeKeepsMonospaceAsFixedFont()
{
    const QString html = QStringLiteral(
        "<code style=\"font-family: Consolas, Menlo, 'Courier New', monospace;\">12345</code>");
    const QString sanitized = snapCoveSanitizePreviewHtml(html);
    QVERIFY(!sanitized.contains(QStringLiteral("Consolas")));
    QVERIFY(!sanitized.contains(QStringLiteral("Menlo")));
    QVERIFY(!sanitized.contains(QStringLiteral("Courier")));
    QCOMPARE(sanitized, QStringLiteral("<code style=\"font-family: %1;\">12345</code>")
                            .arg(snapCovePreviewFixedFontFamily()));
    QVERIFY(sanitized.contains(QStringLiteral(">12345</code>")));
}

void TestQuickPastePreview::sanitizeRewritesFontTagAndStyleBlock()
{
    const QString html = QStringLiteral(
        "<font face=\"Courier New\" color=\"#123456\">code</font>"
        "<style>.b { font-family: Arial, sans-serif; color: red; }</style>"
        "<span style='font-family: \"Times New Roman\", serif'>body</span>");
    const QString sanitized = snapCoveSanitizePreviewHtml(html);
    QVERIFY(!sanitized.contains(QStringLiteral("Courier New")));
    QVERIFY(!sanitized.contains(QStringLiteral("Arial")));
    QVERIFY(!sanitized.contains(QStringLiteral("Times New Roman")));
    QVERIFY(sanitized.contains(
        QStringLiteral("<font face=\"%1\" color=\"#123456\">").arg(snapCovePreviewFixedFontFamily())));
    QVERIFY(sanitized.contains(QStringLiteral("font-family: %1").arg(snapCovePreviewFontFamily())));
    QVERIFY(sanitized.contains(QStringLiteral("color: red")));
    QVERIFY(sanitized.contains(QStringLiteral(">body</span>")));
}

void TestQuickPastePreview::sanitizeLeavesPlainHtmlUntouched()
{
    const QString html = QStringLiteral(
        "<div><p>Hello <b>world</b></p><a href=\"https://example.com\">link</a></div>");
    QCOMPARE(snapCoveSanitizePreviewHtml(html), html);
}

void TestQuickPastePreview::resetPreventsPlainTextInheritingHtmlFormat()
{
    QTextBrowser browser;
    browser.setStyleSheet(
        QStringLiteral("QTextBrowser { font-family: \"%1\"; font-size: 13px; }")
            .arg(snapCovePreviewFontFamily()));
    browser.resize(320, 240);
    browser.show();
    QVERIFY(QTest::qWaitForWindowExposed(&browser));

    browser.setHtml(snapCoveChromiumHtml());
    QTextCursor cursor = browser.textCursor();
    cursor.setPosition(qMax(0, browser.document()->characterCount() - 2));
    browser.setTextCursor(cursor);
    const QTextCharFormat htmlFormat = browser.textCursor().charFormat();
    QVERIFY(snapCoveFontFamilies(htmlFormat).join(QStringLiteral(","))
                .contains(QStringLiteral("Noto Color Emoji")));

    browser.setPlainText(QStringLiteral("2026-12-15 [INFO] 12345"));
    QList<QTextCharFormat> polluted;
    snapCoveCollectFragmentFormats(browser.document(), &polluted);
    QVERIFY(!polluted.isEmpty());
    bool pollutedHasFamilies = false;
    for (const QTextCharFormat& format : polluted)
    {
        pollutedHasFamilies = pollutedHasFamilies || !snapCoveFontFamilies(format).isEmpty();
    }
    QVERIFY(pollutedHasFamilies);

    browser.setHtml(snapCoveChromiumHtml());
    cursor = browser.textCursor();
    cursor.setPosition(qMax(0, browser.document()->characterCount() - 2));
    browser.setTextCursor(cursor);
    snapCoveResetPreviewFormat(&browser);
    browser.setPlainText(QStringLiteral("2026-12-15 [INFO] 12345"));
    QList<QTextCharFormat> cleaned;
    snapCoveCollectFragmentFormats(browser.document(), &cleaned);
    QVERIFY(!cleaned.isEmpty());
    for (const QTextCharFormat& format : cleaned)
    {
        QVERIFY(snapCoveFontFamilies(format).isEmpty());
        QVERIFY(!format.hasProperty(QTextFormat::ForegroundBrush));
        QVERIFY(!format.hasProperty(QTextFormat::FontFamilies));
    }
}

void TestQuickPastePreview::sanitizedHtmlAvoidsEmojiFallbackFamilies()
{
    QTextBrowser browser;
    browser.resize(320, 240);
    browser.show();
    QVERIFY(QTest::qWaitForWindowExposed(&browser));
    browser.setHtml(snapCoveSanitizePreviewHtml(snapCoveChromiumHtml()));

    QList<QTextCharFormat> formats;
    snapCoveCollectFragmentFormats(browser.document(), &formats);
    QVERIFY(!formats.isEmpty());
    for (const QTextCharFormat& format : formats)
    {
        const QStringList families = snapCoveFontFamilies(format);
        QVERIFY(!families.join(QStringLiteral(",")).contains(QStringLiteral("Emoji")));
        QVERIFY(!families.join(QStringLiteral(",")).contains(QStringLiteral("-apple-system")));
        for (const QString& family : families)
        {
            QCOMPARE(family, snapCovePreviewFontFamily());
        }
    }
}

QTEST_MAIN(TestQuickPastePreview)
#include "test_quick_paste_preview.moc"
