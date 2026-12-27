// @Author      ：幸运锦鲤
// @Time        : 2026-12-27
// @version     : C++
// @Update time : 2026-12-27
// @Description : 快速粘贴窗口 QSS 占位符与配色回归测试

#include <snapcove/SnapCoveQuickPasteWindow.h>
#include <snapcove/SnapCoveUiTheme.h>

#include <QPalette>
#include <QRegularExpression>
#include <QStringList>
#include <QtTest>

using namespace snapcove;

namespace
{

SnapCoveUiTheme snapCoveThemeForMode(bool dark)
{
    QPalette palette;
    palette.setColor(QPalette::Window, dark ? QColor(0x16, 0x18, 0x1d) : QColor(0xf7, 0xf8, 0xfa));
    return snapCoveUiThemeFor(palette);
}

QStringList g_capturedMessages;

void snapCoveTestMessageHandler(QtMsgType type, const QMessageLogContext&, const QString& message)
{
    if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg)
    {
        g_capturedMessages.append(message);
    }
}

} // namespace

class TestQuickPasteStyle : public QObject
{
    Q_OBJECT

  private slots:
    void styleSheetHasNoResidualPlaceholders_data();
    void styleSheetHasNoResidualPlaceholders();
    void styleSheetHasExpectedColors_data();
    void styleSheetHasExpectedColors();
    void styleSheetEmitsNoArgWarnings_data();
    void styleSheetEmitsNoArgWarnings();
};

void TestQuickPasteStyle::styleSheetHasNoResidualPlaceholders_data()
{
    QTest::addColumn<bool>("dark");
    QTest::newRow("light") << false;
    QTest::newRow("dark") << true;
}

void TestQuickPasteStyle::styleSheetHasNoResidualPlaceholders()
{
    QFETCH(bool, dark);
    const SnapCoveUiTheme theme = snapCoveThemeForMode(dark);
    QCOMPARE(theme.dark, dark);
    const QString styleSheet = snapCoveQuickPasteStyleSheet(theme);
    QVERIFY(!styleSheet.isEmpty());
    const QRegularExpression residualPlaceholder(QStringLiteral("%[0-9]+"));
    QVERIFY2(!residualPlaceholder.match(styleSheet).hasMatch(),
             qPrintable(QStringLiteral("residual placeholder in QSS: %1").arg(styleSheet)));
}

void TestQuickPasteStyle::styleSheetHasExpectedColors_data()
{
    QTest::addColumn<bool>("dark");
    QTest::newRow("light") << false;
    QTest::newRow("dark") << true;
}

void TestQuickPasteStyle::styleSheetHasExpectedColors()
{
    QFETCH(bool, dark);
    const SnapCoveUiTheme theme = snapCoveThemeForMode(dark);
    QCOMPARE(theme.dark, dark);
    const QString styleSheet = snapCoveQuickPasteStyleSheet(theme);
    const QString panel = dark ? QStringLiteral("#1a1e24") : QStringLiteral("#f4f6fa");
    const QString input = dark ? QStringLiteral("#242931") : QStringLiteral("#ffffff");

    QVERIFY2(styleSheet.contains(
                 QStringLiteral("#quickPasteTitle { color: %1; font-weight: 600; }")
                     .arg(theme.text.name())),
             qPrintable(styleSheet));
    QVERIFY2(styleSheet.contains(
                 QStringLiteral("#quickPasteSearch {"
                                "  background: %1;"
                                "  border: 1px solid %2;"
                                "  border-radius: 8px;"
                                "  padding: 3px 9px;"
                                "  color: %3;"
                                "  font-size: 12px;"
                                "  selection-background-color: %4;"
                                "}")
                     .arg(input, theme.border.name(), theme.text.name(), theme.accent.name())),
             qPrintable(styleSheet));
    QVERIFY2(styleSheet.contains(
                 QStringLiteral("#quickPasteGroupPanel, #quickPastePreviewPanel {"
                                "  background: %1;"
                                "  border: 1px solid %2;")
                     .arg(panel, theme.border.name())),
             qPrintable(styleSheet));
    QVERIFY2(styleSheet.contains(
                 QStringLiteral("QPushButton {"
                                "  background: %1;"
                                "  border: 1px solid %2;"
                                "  border-radius: 5px;"
                                "  padding: 1px 8px;"
                                "  min-width: 0px;"
                                "  font-size: 12px;"
                                "  color: %3;"
                                "}")
                     .arg(input, theme.border.name(), theme.text.name())),
             qPrintable(styleSheet));
    QVERIFY2(styleSheet.contains(
                 QStringLiteral("QPushButton:hover { background: %1; }").arg(theme.hover.name())),
             qPrintable(styleSheet));
    QVERIFY2(styleSheet.contains(
                 QStringLiteral("QPushButton:pressed { background: %1; }")
                     .arg(theme.pressed.name())),
             qPrintable(styleSheet));
    QVERIFY2(styleSheet.contains(
                 QStringLiteral("QListWidget#quickPasteGroups::item:hover { background: %1; }")
                     .arg(theme.hover.name())),
             qPrintable(styleSheet));
    QVERIFY2(styleSheet.contains(QStringLiteral("QToolButton:hover { background: %1; border-color: "
                                                "%2; }")
                                     .arg(theme.hover.name(), theme.border.name())),
             qPrintable(styleSheet));
    QVERIFY2(styleSheet.contains(QStringLiteral("QPushButton:default {"
                                                "  background: %1;"
                                                "  border-color: %1;"
                                                "  color: #ffffff;")
                                     .arg(theme.accent.name())),
             qPrintable(styleSheet));
    QVERIFY2(styleSheet.contains(QStringLiteral("QToolButton:checked {"
                                                "  background: %1;")
                                     .arg(theme.checked.name())),
             qPrintable(styleSheet));
    QVERIFY2(styleSheet.contains(QStringLiteral("#quickPasteStatus { color: %1;")
                                     .arg(theme.muted.name())),
             qPrintable(styleSheet));
    QVERIFY2(styleSheet.contains(QStringLiteral("#quickPasteGroupTitle, #quickPastePreviewTitle {"
                                                "  color: %1;")
                                     .arg(theme.muted.name())),
             qPrintable(styleSheet));
    QVERIFY2(styleSheet.contains(QStringLiteral("QScrollBar::handle:vertical {"
                                                "  background: %1; border-radius: 4px; min-height: "
                                                "24px;")
                                     .arg(theme.border.name())),
             qPrintable(styleSheet));
}

void TestQuickPasteStyle::styleSheetEmitsNoArgWarnings_data()
{
    QTest::addColumn<bool>("dark");
    QTest::newRow("light") << false;
    QTest::newRow("dark") << true;
}

void TestQuickPasteStyle::styleSheetEmitsNoArgWarnings()
{
    QFETCH(bool, dark);
    const SnapCoveUiTheme theme = snapCoveThemeForMode(dark);
    QCOMPARE(theme.dark, dark);
    g_capturedMessages.clear();
    QtMessageHandler previous = qInstallMessageHandler(snapCoveTestMessageHandler);
    const QString styleSheet = snapCoveQuickPasteStyleSheet(theme);
    qInstallMessageHandler(previous);
    Q_UNUSED(styleSheet)
    QVERIFY2(g_capturedMessages.isEmpty(),
             qPrintable(g_capturedMessages.join(QLatin1Char('\n'))));
}

QTEST_MAIN(TestQuickPasteStyle)
#include "test_quick_paste_style.moc"
