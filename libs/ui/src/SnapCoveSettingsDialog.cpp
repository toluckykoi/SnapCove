// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 设置对话框实现

#include <snapcove/SnapCoveSettingsDialog.h>

#include <snapcove/SnapCoveAnnotationIcons.h>
#include <snapcove/SnapCoveAppPaths.h>
#include <snapcove/SnapCoveClipboardService.h>
#include <snapcove/SnapCoveClipboardStorage.h>
#include <snapcove/SnapCoveConfigServiceInterface.h>
#include <snapcove/SnapCoveDiagnostics.h>
#include <snapcove/SnapCoveFloatingBar.h>
#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCovePopupComboBox.h>
#include <snapcove/SnapCoveSettingsHost.h>
#include <snapcove/SnapCoveTranslateService.h>
#include <snapcove/SnapCoveTranslateTypes.h>
#include <snapcove/SnapCoveTranslationInterface.h>
#include <snapcove/SnapCoveUiTheme.h>
#include <snapcove/SnapCoveWindowLevel.h>

#include <QAbstractItemView>
#include <QCheckBox>
#include <QColor>
#include <QColorDialog>
#include <QComboBox>
#include <QCoreApplication>
#include <QCursor>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFontComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QIcon>
#include <QJsonObject>
#include <QKeyEvent>
#include <QKeySequence>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QLinearGradient>
#include <QListView>
#include <QListWidget>
#include <QMap>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadialGradient>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QShowEvent>
#include <QSizePolicy>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QSysInfo>
#include <QTabWidget>
#include <QTimer>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace snapcove
{

namespace
{

constexpr int snapCoveSettingsRowHeight = 36;
constexpr int snapCoveSettingsRowSpacing = 4;

QCursor snapCoveMoveCursor()
{
    constexpr int kSize = 24;
    QPixmap pixmap(kSize, kSize);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const auto triangle = [](qreal ax, qreal ay, qreal bx, qreal by, qreal cx, qreal cy)
    {
        QPainterPath path;
        path.moveTo(ax, ay);
        path.lineTo(bx, by);
        path.lineTo(cx, cy);
        path.closeSubpath();
        return path;
    };
    QPainterPath cross;
    cross.addRoundedRect(QRectF(6.4, 10.3, 11.2, 3.4), 1.0, 1.0);
    cross.addRoundedRect(QRectF(10.3, 6.4, 3.4, 11.2), 1.0, 1.0);
    cross = cross.united(triangle(2.0, 12.0, 7.2, 8.2, 7.2, 15.8));
    cross = cross.united(triangle(22.0, 12.0, 16.8, 8.2, 16.8, 15.8));
    cross = cross.united(triangle(12.0, 2.0, 8.2, 7.2, 15.8, 7.2));
    cross = cross.united(triangle(12.0, 22.0, 8.2, 16.8, 15.8, 16.8));
    painter.setPen(QPen(QColor(24, 24, 28), 1.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(QColor(255, 255, 255));
    painter.drawPath(cross.simplified());
    painter.end();
    return QCursor(pixmap, 12, 12);
}

QColor snapCoveAboutAccentColor(const SnapCoveUiTheme& theme)
{
    return theme.accent;
}

QColor snapCoveAboutInkColor(const SnapCoveUiTheme& theme)
{
    return theme.text;
}

QString snapCoveAboutVersionText()
{
    const QString version = QCoreApplication::applicationVersion();
    return version.isEmpty() ? QStringLiteral("1.0.0") : version;
}

QPixmap snapCoveAboutIconPixmap(const QPixmap& source, const QColor& accent, int size, bool dark)
{
    if (!source.isNull())
    {
        // 应用图标自带圆角透明边，直接平滑缩放展示原始大图标。
        return source.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    QPixmap result(size, size);
    result.fill(Qt::transparent);
    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.setPen(Qt::NoPen);
    QColor tint = accent;
    tint.setAlpha(dark ? 44 : 28);
    painter.setBrush(tint);
    const qreal radius = size * 0.22;
    painter.drawRoundedRect(QRectF(0, 0, size, size), radius, radius);
    const int glyphSize = qRound(size * 0.55);
    const QPixmap glyph =
        snapCoveAnnotationIcon(QStringLiteral("settingsAbout"), accent, glyphSize)
            .pixmap(glyphSize, glyphSize);
    painter.drawPixmap(QPointF((size - glyphSize) / 2.0, (size - glyphSize) / 2.0), glyph);
    painter.end();
    return result;
}


int snapCovePageRank(const QString& page)
{
    if (page == QStringLiteral("general"))
    {
        return 0;
    }
    if (page == QStringLiteral("screenshot"))
    {
        return 1;
    }
    if (page == QStringLiteral("annotation"))
    {
        return 2;
    }
    if (page == QStringLiteral("pin"))
    {
        return 3;
    }
    if (page == QStringLiteral("output"))
    {
        return 4;
    }
    if (page == QStringLiteral("history"))
    {
        return 5;
    }
    if (page == QStringLiteral("shortcuts"))
    {
        return 6;
    }
    if (page == QStringLiteral("translation"))
    {
        return 7;
    }
    if (page == QStringLiteral("clipboard"))
    {
        return 20;
    }
    if (page == QStringLiteral("clipboardTypes"))
    {
        return 21;
    }
    if (page == QStringLiteral("clipboardQuickPaste"))
    {
        return 22;
    }
    if (page == QStringLiteral("clipboardShortcuts"))
    {
        return 23;
    }
    if (page == QStringLiteral("clipboardBuffers"))
    {
        return 24;
    }
    if (page == QStringLiteral("clipboardScripts"))
    {
        return 25;
    }
    if (page == QStringLiteral("clipboardStats"))
    {
        return 26;
    }
    return 100;
}

bool snapCovePageIsClipboard(const QString& page)
{
    return page.startsWith(QStringLiteral("clipboard"));
}

QIcon snapCovePageIcon(const QString& page, const QColor& color, const QColor& selectedColor)
{
    const QString name = [&]
    {
        if (page == QStringLiteral("general"))
        {
            return QStringLiteral("settingsGeneral");
        }
        if (page == QStringLiteral("screenshot"))
        {
            return QStringLiteral("settingsScreenshot");
        }
        if (page == QStringLiteral("annotation"))
        {
            return QStringLiteral("settingsAnnotation");
        }
        if (page == QStringLiteral("pin"))
        {
            return QStringLiteral("settingsPin");
        }
        if (page == QStringLiteral("output"))
        {
            return QStringLiteral("settingsOutput");
        }
        if (page == QStringLiteral("history"))
        {
            return QStringLiteral("settingsHistory");
        }
        if (page == QStringLiteral("shortcuts"))
        {
            return QStringLiteral("settingsShortcuts");
        }
        if (page == QStringLiteral("translation"))
        {
            return QStringLiteral("translate");
        }
        if (page == QStringLiteral("clipboard"))
        {
            return QStringLiteral("settingsClipboard");
        }
        if (page == QStringLiteral("clipboardTypes"))
        {
            return QStringLiteral("settingsClipboardTypes");
        }
        if (page == QStringLiteral("clipboardQuickPaste"))
        {
            return QStringLiteral("settingsClipboardQuickPaste");
        }
        if (page == QStringLiteral("clipboardShortcuts"))
        {
            return QStringLiteral("settingsClipboardShortcuts");
        }
        if (page == QStringLiteral("clipboardBuffers"))
        {
            return QStringLiteral("settingsClipboardBuffers");
        }
        if (page == QStringLiteral("clipboardScripts"))
        {
            return QStringLiteral("settingsClipboardShortcuts");
        }
        if (page == QStringLiteral("clipboardStats"))
        {
            return QStringLiteral("settingsClipboardStats");
        }
        if (page == QStringLiteral("about"))
        {
            return QStringLiteral("settingsAbout");
        }
        return QStringLiteral("settingsGeneral");
    }();
    // 按常见屏幕缩放倍率预生成物理像素图标，让侧栏菜单在高分屏上保持锐利。
    QIcon icon;
    const qreal scales[] = {1.0, 1.5, 2.0, 3.0};
    for (const qreal scale : scales)
    {
        const int pixelSize = qRound(24.0 * scale);
        QPixmap normal = snapCoveAnnotationPixmap(name, color, pixelSize);
        normal.setDevicePixelRatio(scale);
        icon.addPixmap(normal, QIcon::Normal);
        QPixmap selected = snapCoveAnnotationPixmap(name, selectedColor, pixelSize);
        selected.setDevicePixelRatio(scale);
        icon.addPixmap(selected, QIcon::Selected);
    }
    return icon;
}

QString snapCoveGroupIconName(const QString& group)
{
    if (group == QStringLiteral("appearance") || group == QStringLiteral("display") ||
        group == QStringLiteral("overlay"))
    {
        return QStringLiteral("settingsGroupAppearance");
    }
    if (group == QStringLiteral("behavior") || group == QStringLiteral("global"))
    {
        return QStringLiteral("settingsGroupBehavior");
    }
    if (group == QStringLiteral("advanced"))
    {
        return QStringLiteral("settingsGroupAdvanced");
    }
    if (group == QStringLiteral("capture"))
    {
        return QStringLiteral("settingsScreenshot");
    }
    if (group == QStringLiteral("save") || group == QStringLiteral("naming") ||
        group == QStringLiteral("storage"))
    {
        return QStringLiteral("settingsGroupStorage");
    }
    if (group == QStringLiteral("defaults"))
    {
        return QStringLiteral("settingsAnnotation");
    }
    if (group == QStringLiteral("pin"))
    {
        return QStringLiteral("settingsPin");
    }
    if (group == QStringLiteral("longshot"))
    {
        return QStringLiteral("settingsGroupAdvanced");
    }
    if (group.startsWith(QStringLiteral("translate")))
    {
        return QStringLiteral("translate");
    }
    if (group == QStringLiteral("clipboard") || group == QStringLiteral("clipboardQuickPaste"))
    {
        return QStringLiteral("settingsClipboard");
    }
    if (group == QStringLiteral("clipboardTypes"))
    {
        return QStringLiteral("settingsClipboardTypes");
    }
    if (group == QStringLiteral("clipboardShortcuts"))
    {
        return QStringLiteral("settingsClipboardShortcuts");
    }
    if (group == QStringLiteral("clipboardBuffers"))
    {
        return QStringLiteral("settingsClipboardBuffers");
    }
    if (group == QStringLiteral("clipboardScripts"))
    {
        return QStringLiteral("settingsClipboardShortcuts");
    }
    if (group.startsWith(QStringLiteral("clipboardStats")))
    {
        return QStringLiteral("settingsClipboardStats");
    }
    return QStringLiteral("settingsGroupBehavior");
}

QString snapCoveFormatBytes(qint64 bytes)
{
    if (bytes < 1024)
    {
        return QStringLiteral("%1 B").arg(bytes);
    }
    if (bytes < 1024 * 1024)
    {
        return QStringLiteral("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    }
    if (bytes < qint64(1024) * 1024 * 1024)
    {
        return QStringLiteral("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 2);
    }
    return QStringLiteral("%1 GB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

QString snapCoveSettingsStyleSheet(const SnapCoveUiTheme& theme)
{
    QString style = QStringLiteral(
        "QDialog { background: @CONTENT@; }"
        "SnapCoveSettingsDialog { background: @CONTENT@; }"
        "#snapCoveSettingsTitleBar {"
        "  background: @SIDEBAR@;"
        "  border-bottom: 1px solid @BORDER@;"
        "}"
        "#snapCoveSettingsTitleLabel {"
        "  color: @TEXT@;"
        "  background: transparent;"
        "  font-size: 13px;"
        "  font-weight: 600;"
        "}"
        "QPushButton#snapCoveSettingsCloseButton {"
        "  background: transparent;"
        "  border: none;"
        "  border-radius: 6px;"
        "  padding: 0;"
        "}"
        "QPushButton#snapCoveSettingsCloseButton:hover { background: @SIDEBAR_HOVER@; }"
        "QPushButton#snapCoveSettingsCloseButton:pressed { background: @PRESSED@; }"
        "QWidget[snapCoveSidePanel=\"true\"] {"
        "  background: @SIDEBAR@;"
        "  border-right: 1px solid @BORDER@;"
        "}"
        "#settingsPages {"
        "  background: transparent;"
        "  border: none;"
        "}"
        "#settingsPages::item {"
        "  border: 1px solid transparent;"
        "  border-radius: 6px;"
        "  padding: 6px 10px;"
        "  margin: 2px 6px;"
        "}"
        "#settingsPages::item:hover:!selected {"
        "  background: @SIDEBAR_HOVER@;"
        "}"
        "#settingsPages::item:selected {"
        "  background: @SIDEBAR_SELECTED@;"
        "  border-color: @SIDEBAR_SELECTED_BORDER@;"
        "  color: @SIDEBAR_SELECTED_TEXT@;"
        "  font-weight: bold;"
        "}"
        "#settingsSearch {"
        "  background: @SEARCH_BG@;"
        "  border: 1px solid @BORDER@;"
        "  border-radius: 8px;"
        "  padding: 6px 12px;"
        "  color: @TEXT@;"
        "  font-size: 12px;"
        "}"
        "#settingsSearch:focus { border-color: @ACCENT@; }"
        "QWidget[snapCoveGroupCard=\"true\"] {"
        "  background: @CARD@;"
        "  border: 1px solid @BORDER@;"
        "  border-radius: 10px;"
        "}"
        "QLabel#snapCoveGroupTitle { color: @TEXT@; font-weight: 600; }"
        "QLabel { color: @TEXT@; background: transparent; }"
        "QLabel#snapCoveGroupIcon { background: transparent; border: none; }"
        "QStackedWidget { background: transparent; }"
        "QDialogButtonBox { background: transparent; }"
        "QGroupBox {"
        "  background: @CARD@;"
        "  border: 1px solid @BORDER@;"
        "  border-radius: 10px;"
        "  margin-top: 10px;"
        "  padding-top: 6px;"
        "  font-weight: 600;"
        "}"
        "QGroupBox::title {"
        "  subcontrol-origin: margin;"
        "  left: 12px;"
        "  padding: 0 4px;"
        "  color: @TEXT@;"
        "}"
        "QScrollArea { background: transparent; border: none; }"
        "QScrollArea > QWidget > QWidget { background: transparent; }"
        "QLineEdit, QPlainTextEdit, QComboBox, QSpinBox, QDoubleSpinBox,"
        " QFontComboBox, QKeySequenceEdit {"
        "  background: @INPUT@;"
        "  border: 1px solid @BORDER@;"
        "  border-radius: 6px;"
        "  padding: 5px 8px;"
        "  color: @TEXT@;"
        "  selection-background-color: @ACCENT@;"
        "}"
        "QLineEdit:focus, QPlainTextEdit:focus, QComboBox:focus, QSpinBox:focus,"
        " QDoubleSpinBox:focus, QFontComboBox:focus, QKeySequenceEdit:focus {"
        "  border-color: @ACCENT@;"
        "}"
        "QComboBox, QFontComboBox {"
        "  border-radius: 8px;"
        "  padding: 5px 30px 5px 10px;"
        "}"
        "QComboBox:hover, QFontComboBox:hover {"
        "  border-color: @BORDER_STRONG@;"
        "}"
        "QComboBox[snapCovePopupOpen=\"true\"], QFontComboBox[snapCovePopupOpen=\"true\"] {"
        "  border-color: @ACCENT@;"
        "}"
        "QComboBox:disabled, QFontComboBox:disabled {"
        "  background: @CARD@;"
        "  color: @MUTED@;"
        "}"
        "QComboBox::drop-down, QFontComboBox::drop-down {"
        "  border: none; width: 28px;"
        "}"
        "QComboBox::down-arrow, QFontComboBox::down-arrow {"
        "  image: none; width: 0px; height: 0px;"
        "}"
        "QSpinBox::up-button, QSpinBox::down-button,"
        " QDoubleSpinBox::up-button, QDoubleSpinBox::down-button {"
        "  border: none; width: 18px;"
        "}"
        "QFontComboBox QAbstractItemView {"
        "  background: @PANEL@;"
        "  border: 1px solid @BORDER@;"
        "  border-radius: 8px;"
        "  padding: 4px;"
        "  outline: 0;"
        "  selection-background-color: @ACCENT@;"
        "  selection-color: #ffffff;"
        "}"
        "QPushButton {"
        "  background: @INPUT@;"
        "  border: 1px solid @BORDER@;"
        "  border-radius: 6px;"
        "  padding: 6px 14px;"
        "  color: @TEXT@;"
        "}"
        "QPushButton:hover { background: @HOVER@; }"
        "QPushButton:pressed { background: @PRESSED@; }"
        "QLabel#snapCoveAboutMuted { color: @MUTED@; font-size: 9pt; }"
        "QScrollArea#snapCoveAboutScroll { background: transparent; border: none; }"
        "QScrollArea#snapCoveAboutScroll QWidget#snapCoveAboutPage {"
        "  background: transparent;"
        "  border: none;"
        "}"
        "QLabel#snapCoveAboutTitle {"
        "  color: @TEXT@;"
        "  font-size: 38px;"
        "  font-weight: 700;"
        "}"
        "QLabel#snapCoveAboutPill {"
        "  background: @ACCENT_TINT@;"
        "  color: @ACCENT@;"
        "  border: 1px solid @ACCENT_TINT_STRONG@;"
        "  border-radius: 12px;"
        "  padding: 3px 10px;"
        "  font-size: 12px;"
        "  font-weight: 600;"
        "}"
        "QLabel#snapCoveAboutTagline { color: @MUTED@; font-size: 13px; }"
        "QPushButton#snapCoveAboutPrimaryButton {"
        "  background: @ACCENT@;"
        "  color: #ffffff;"
        "  border: 1px solid @ACCENT@;"
        "  border-radius: 7px;"
        "  padding: 0 14px;"
        "  font-size: 12px;"
        "  font-weight: 600;"
        "}"
        "QPushButton#snapCoveAboutPrimaryButton:hover {"
        "  background: @ACCENT_HOVER@;"
        "  border-color: @ACCENT_HOVER@;"
        "}"
        "QPushButton#snapCoveAboutPrimaryButton:pressed {"
        "  background: @ACCENT_PRESSED@;"
        "  border-color: @ACCENT_PRESSED@;"
        "}"
        "QPushButton#snapCoveAboutOutlineButton {"
        "  background: @INPUT@;"
        "  border: 1px solid @BORDER@;"
        "  border-radius: 7px;"
        "  padding: 0 12px;"
        "  color: @TEXT@;"
        "  font-size: 12px;"
        "  font-weight: 500;"
        "}"
        "QPushButton#snapCoveAboutOutlineButton:hover {"
        "  background: @HOVER@;"
        "  border-color: @BORDER_STRONG@;"
        "}"
        "QPushButton#snapCoveAboutOutlineButton:pressed { background: @PRESSED@; }"
        "QPushButton#snapCoveAboutGiteeButton {"
        "  background: @INPUT@;"
        "  border: 1px solid @BORDER@;"
        "  border-radius: 7px;"
        "  padding: 0 12px;"
        "  color: @ACCENT@;"
        "  font-size: 12px;"
        "  font-weight: 600;"
        "}"
        "QPushButton#snapCoveAboutGiteeButton:hover {"
        "  background: @ACCENT_TINT@;"
        "  border-color: @ACCENT_TINT_STRONG@;"
        "}"
        "QPushButton#snapCoveAboutGiteeButton:pressed { background: @ACCENT_TINT_STRONG@; }"
        "QPushButton#snapCoveAboutGithubButton {"
        "  background: @INPUT@;"
        "  border: 1px solid @BORDER@;"
        "  border-radius: 7px;"
        "  padding: 0 12px;"
        "  color: @ACCENT@;"
        "  font-size: 12px;"
        "  font-weight: 600;"
        "}"
        "QPushButton#snapCoveAboutGithubButton:hover {"
        "  background: @ACCENT_TINT@;"
        "  border-color: @ACCENT_TINT_STRONG@;"
        "}"
        "QPushButton#snapCoveAboutGithubButton:pressed { background: @ACCENT_TINT_STRONG@; }"
        "QLabel#snapCoveAboutSectionTitle {"
        "  color: @MUTED@;"
        "  font-size: 13px;"
        "  font-weight: 600;"
        "}"
        "QWidget#snapCoveAboutFeatureCard {"
        "  background: @CARD@;"
        "  border: 1px solid @BORDER@;"
        "  border-radius: 10px;"
        "}"
        "QLabel#snapCoveAboutFeatureIcon { background: transparent; border: none; }"
        "QLabel#snapCoveAboutFeatureTitle {"
        "  color: @TEXT@;"
        "  font-size: 14px;"
        "  font-weight: 600;"
        "}"
        "QLabel#snapCoveAboutFeatureDesc { color: @MUTED@; font-size: 12px; }"
        "QFrame#snapCoveAboutDivider {"
        "  background: @BORDER@;"
        "  border: none;"
        "  max-height: 1px;"
        "}"
        "QLabel#snapCoveAboutFooter { color: @MUTED@; font-size: 12px; }"
        "QLabel#snapCoveAboutCopyright { color: @ABOUT_COPYRIGHT@; font-size: 11px; }"
        "QLabel#snapCoveAboutIconTile {"
        "  background: @ACCENT_TINT@;"
        "  border: 1px solid @ACCENT_TINT_STRONG@;"
        "  border-radius: 14px;"
        "}"
        "QPushButton:disabled { color: @MUTED@; }"
        "QPushButton#snapCoveSettingsOkButton {"
        "  background: @ACCENT@;"
        "  border: 1px solid @ACCENT@;"
        "  border-radius: 8px;"
        "  padding: 6px 20px;"
        "  color: #ffffff;"
        "  font-weight: 600;"
        "}"
        "QPushButton#snapCoveSettingsOkButton:hover {"
        "  background: @ACCENT_HOVER@;"
        "  border-color: @ACCENT_HOVER@;"
        "}"
        "QPushButton#snapCoveSettingsOkButton:pressed {"
        "  background: @ACCENT_PRESSED@;"
        "  border-color: @ACCENT_PRESSED@;"
        "}"
        "QPushButton#snapCoveSettingsOkButton:focus {"
        "  border-color: @ACCENT_FOCUS@;"
        "}"
        "QPushButton#snapCoveSettingsOkButton:disabled {"
        "  background: @BORDER@;"
        "  border-color: @BORDER@;"
        "  color: @MUTED@;"
        "}"
        "QPushButton#snapCoveSettingsCancelButton {"
        "  background: @INPUT@;"
        "  border: 1px solid @BORDER@;"
        "  border-radius: 8px;"
        "  padding: 6px 20px;"
        "  color: @TEXT@;"
        "  font-weight: 500;"
        "}"
        "QPushButton#snapCoveSettingsCancelButton:hover {"
        "  background: @HOVER@;"
        "  border-color: @BORDER_STRONG@;"
        "}"
        "QPushButton#snapCoveSettingsCancelButton:pressed {"
        "  background: @PRESSED@;"
        "  border-color: @BORDER_STRONG@;"
        "}"
        "QPushButton#snapCoveSettingsCancelButton:focus {"
        "  border-color: @ACCENT@;"
        "}"
        "QPushButton#snapCoveSettingsCancelButton:disabled {"
        "  background: @INPUT@;"
        "  border-color: @BORDER@;"
        "  color: @MUTED@;"
        "}"
        "QPushButton#snapCoveSettingsResetButton {"
        "  background: @INPUT@;"
        "  border: 1px solid @BORDER@;"
        "  border-radius: 8px;"
        "  padding: 6px 14px;"
        "  color: @TEXT@;"
        "}"
        "QPushButton#snapCoveSettingsResetButton:hover {"
        "  background: @ACCENT_TINT@;"
        "  border-color: @ACCENT@;"
        "}"
        "QPushButton#snapCoveSettingsResetButton:pressed {"
        "  background: @ACCENT_TINT_STRONG@;"
        "  border-color: @ACCENT@;"
        "}"
        "QPushButton#snapCoveSettingsResetButton[snapCoveResetActive=\"true\"] {"
        "  background: @ACCENT@;"
        "  border-color: @ACCENT@;"
        "  color: #ffffff;"
        "  font-weight: 600;"
        "}"
        "QPushButton#snapCoveSettingsResetButton[snapCoveResetActive=\"true\"]:hover {"
        "  background: @ACCENT_HOVER@;"
        "  border-color: @ACCENT_HOVER@;"
        "}"
        "QPushButton#snapCoveSettingsResetButton:disabled {"
        "  background: @INPUT@;"
        "  border-color: @BORDER@;"
        "  color: @MUTED@;"
        "}"
        "QCheckBox { color: @TEXT@; spacing: 8px; }"
        "QCheckBox::indicator { width: 16px; height: 16px; }"
        "QListWidget, QListView { background: transparent; }"
        "QScrollBar:vertical { background: transparent; width: 8px; margin: 2px; }"
        "QScrollBar::handle:vertical {"
        "  background: @BORDER@; border-radius: 4px; min-height: 24px;"
        "}"
        "QScrollBar::handle:vertical:hover { background: @MUTED@; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; }"
        "QSlider { background: transparent; min-height: 26px; }");

    const QString input = theme.dark ? QStringLiteral("#272b32") : QStringLiteral("#ffffff");
    const QString content = theme.dark ? QStringLiteral("#272b32") : QStringLiteral("#eef1f5");
    const QString card = theme.dark ? QStringLiteral("#272b32") : QStringLiteral("#f7f9fc");
    const QString sidebar = theme.dark ? QStringLiteral("#1b1e24") : QStringLiteral("#e9edf3");
    const QString sidebarHover = theme.dark ? QStringLiteral("#292e37") : QStringLiteral("#dfe4ec");
    const QString sidebarSelected = QStringLiteral("#2563eb");
    const QString sidebarSelectedBorder =
        theme.dark ? QStringLiteral("#60a5fa") : QStringLiteral("#1d4ed8");
    const QString sidebarSelectedText = QStringLiteral("#ffffff");
    const QColor accentHover =
        theme.dark ? theme.accent.lighter(114) : theme.accent.darker(108);
    const QColor accentPressed =
        theme.dark ? theme.accent.darker(112) : theme.accent.darker(120);
    const QColor accentFocus =
        theme.dark ? theme.accent.lighter(140) : theme.accent.darker(118);
    const QColor borderStrong =
        theme.dark ? theme.border.lighter(140) : theme.border.darker(115);
    const auto mixColor = [](const QColor& base, const QColor& overlay, qreal ratio)
    {
        return QColor(qRound(base.red() * (1.0 - ratio) + overlay.red() * ratio),
                      qRound(base.green() * (1.0 - ratio) + overlay.green() * ratio),
                      qRound(base.blue() * (1.0 - ratio) + overlay.blue() * ratio));
    };
    const QColor accentTint = mixColor(QColor(input), theme.accent, theme.dark ? 0.22 : 0.12);
    const QColor accentTintStrong =
        mixColor(QColor(input), theme.accent, theme.dark ? 0.34 : 0.22);
    const QString aboutCopyright =
        mixColor(theme.muted, QColor(content), theme.dark ? 0.25 : 0.35).name();
    style.replace(QStringLiteral("@BG@"), theme.background.name())
        .replace(QStringLiteral("@CONTENT@"), content)
        .replace(QStringLiteral("@SIDEBAR@"), sidebar)
        .replace(QStringLiteral("@SIDEBAR_HOVER@"), sidebarHover)
        .replace(QStringLiteral("@SIDEBAR_SELECTED@"), sidebarSelected)
        .replace(QStringLiteral("@SIDEBAR_SELECTED_BORDER@"), sidebarSelectedBorder)
        .replace(QStringLiteral("@SIDEBAR_SELECTED_TEXT@"), sidebarSelectedText)
        .replace(QStringLiteral("@SEARCH_BG@"), input)
        .replace(QStringLiteral("@CARD@"), card)
        .replace(QStringLiteral("@PANEL@"), theme.surface.name())
        .replace(QStringLiteral("@INPUT@"), input)
        .replace(QStringLiteral("@BORDER@"), theme.border.name())
        .replace(QStringLiteral("@HOVER@"), theme.hover.name())
        .replace(QStringLiteral("@PRESSED@"), theme.pressed.name())
        .replace(QStringLiteral("@CHECKED@"), theme.checked.name())
        .replace(QStringLiteral("@ACCENT_HOVER@"), accentHover.name())
        .replace(QStringLiteral("@ACCENT_PRESSED@"), accentPressed.name())
        .replace(QStringLiteral("@ABOUT_COPYRIGHT@"), aboutCopyright)
        .replace(QStringLiteral("@ACCENT_FOCUS@"), accentFocus.name())
        .replace(QStringLiteral("@ACCENT_TINT@"), accentTint.name())
        .replace(QStringLiteral("@ACCENT_TINT_STRONG@"), accentTintStrong.name())
        .replace(QStringLiteral("@BORDER_STRONG@"), borderStrong.name())
        .replace(QStringLiteral("@ACCENT@"), theme.accent.name())
        .replace(QStringLiteral("@MUTED@"), theme.muted.name())
        .replace(QStringLiteral("@TEXT@"), theme.text.name());
    return style;
}

class SnapCoveSettingsSlider final : public QSlider
{
  public:
    explicit SnapCoveSettingsSlider(QWidget* parent = nullptr) : QSlider(Qt::Horizontal, parent)
    {
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover, true);
        connect(this, &QSlider::sliderPressed, this, [this] { update(); });
        connect(this, &QSlider::sliderReleased, this, [this] { update(); });
    }

    void snapCoveSetTheme(const SnapCoveUiTheme& theme)
    {
        snapCoveTheme_ = theme;
        snapCoveHasTheme_ = true;
        update();
    }

  protected:
    bool event(QEvent* event) override
    {
        switch (event->type())
        {
        case QEvent::Enter:
        case QEvent::Leave:
        case QEvent::HoverEnter:
        case QEvent::HoverLeave:
            update();
            break;
        default:
            break;
        }
        return QSlider::event(event);
    }

    void focusInEvent(QFocusEvent* event) override
    {
        snapCoveFocusReason_ = event->reason();
        QSlider::focusInEvent(event);
        update();
    }

    void focusOutEvent(QFocusEvent* event) override
    {
        snapCoveFocusReason_ = Qt::NoFocusReason;
        QSlider::focusOutEvent(event);
        update();
    }

    void paintEvent(QPaintEvent*) override
    {
        const SnapCoveUiTheme theme =
            snapCoveHasTheme_
                ? snapCoveTheme_
                : snapCoveUiThemeFor(parentWidget() ? parentWidget()->palette() : palette());
        const bool enabled = isEnabled();
        const bool hovered = underMouse();
        const bool pressed = isSliderDown();
        const bool keyboardFocus = hasFocus() && (snapCoveFocusReason_ == Qt::TabFocusReason ||
                                                  snapCoveFocusReason_ == Qt::BacktabFocusReason);

        QColor accent = enabled ? theme.accent : theme.muted;
        if (enabled && pressed)
        {
            accent = accent.darker(108);
        }
        else if (enabled && hovered)
        {
            accent = accent.lighter(106);
        }

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        constexpr qreal thumbWidth = 16.0;
        constexpr qreal thumbHeight = 10.0;
        constexpr qreal thumbEdgeInset = 4.0;
        constexpr qreal trackHeight = 4.0;
        const qreal trackMargin = thumbWidth / 2.0 + thumbEdgeInset;
        const qreal trackRadius = trackHeight / 2.0;
        const qreal trackY = (height() - trackHeight) / 2.0;
        const qreal trackLeft = trackMargin;
        const qreal trackRight = width() - trackMargin;
        const qreal trackWidth = qMax<qreal>(0.0, trackRight - trackLeft);

        QColor trackColor = theme.dark ? QColor(0x35, 0x3a, 0x44) : QColor(0xdf, 0xe5, 0xee);
        if (!enabled)
        {
            trackColor = theme.dark ? QColor(0x2a, 0x2e, 0x36) : QColor(0xea, 0xed, 0xf3);
        }
        painter.setPen(Qt::NoPen);
        painter.setBrush(trackColor);
        painter.drawRoundedRect(QRectF(trackLeft, trackY, trackWidth, trackHeight), trackRadius,
                                trackRadius);

        const qreal ratio =
            maximum() > minimum() ? qreal(value() - minimum()) / qreal(maximum() - minimum()) : 0.0;
        const qreal centerX = trackLeft + ratio * trackWidth;

        if (centerX > trackLeft)
        {
            painter.setBrush(accent);
            painter.drawRoundedRect(QRectF(trackLeft, trackY, centerX - trackLeft, trackHeight),
                                    trackRadius, trackRadius);
        }

        const QRectF thumbRect(centerX - thumbWidth / 2.0, (height() - thumbHeight) / 2.0,
                               thumbWidth, thumbHeight);

        if (enabled && (hovered || pressed || keyboardFocus))
        {
            const qreal glowRadius = pressed ? 18.0 : (keyboardFocus ? 17.0 : 15.0);
            const int centerAlpha = pressed ? 72 : (keyboardFocus ? 56 : 42);
            const int middleAlpha = pressed ? 40 : (keyboardFocus ? 30 : 20);
            QColor center = theme.accent;
            center.setAlpha(centerAlpha);
            QColor middle = theme.accent;
            middle.setAlpha(middleAlpha);
            QColor edge = theme.accent;
            edge.setAlpha(0);
            QRadialGradient glow(QPointF(centerX, height() / 2.0), glowRadius);
            glow.setColorAt(0.0, center);
            glow.setColorAt(0.48, middle);
            glow.setColorAt(1.0, edge);
            painter.setPen(Qt::NoPen);
            painter.setBrush(glow);
            painter.drawEllipse(QPointF(centerX, height() / 2.0), glowRadius, glowRadius);
        }

        QLinearGradient gradient(thumbRect.topLeft(), thumbRect.bottomLeft());
        gradient.setColorAt(0.0, accent.lighter(theme.dark ? 116 : 110));
        gradient.setColorAt(1.0, accent.darker(theme.dark ? 98 : 104));
        painter.setBrush(gradient);
        painter.setPen(QPen(accent.darker(theme.dark ? 125 : 112), 1.0));
        painter.drawEllipse(thumbRect);
    }

  private:
    SnapCoveUiTheme snapCoveTheme_;
    bool snapCoveHasTheme_ = false;
    Qt::FocusReason snapCoveFocusReason_ = Qt::NoFocusReason;
};

constexpr int snapCoveSettingsComboRowHeight = 34;
constexpr int snapCoveSettingsComboPanelPadding = 6;
constexpr qreal snapCoveSettingsComboPanelRadius = 12.0;
constexpr qreal snapCoveSettingsComboShadowBottom = 7.0;
constexpr qreal snapCoveSettingsComboShadowOffset = 2.0;
constexpr int snapCoveSettingsComboGap = 4;

QColor snapCoveComboMixColor(const QColor& base, const QColor& overlay, qreal ratio)
{
    const qreal keep = 1.0 - ratio;
    return QColor(qRound(base.red() * keep + overlay.red() * ratio),
                  qRound(base.green() * keep + overlay.green() * ratio),
                  qRound(base.blue() * keep + overlay.blue() * ratio));
}

QColor snapCoveDropdownAccent(const SnapCoveUiTheme& theme)
{
    return theme.dark ? QColor(0x60, 0xa5, 0xfa) : QColor(0x25, 0x63, 0xeb);
}

int snapCoveComboVerticalMargins()
{
    return snapCoveSettingsComboPanelPadding * 2 + int(snapCoveSettingsComboShadowBottom);
}

int snapCoveComboHorizontalMargins()
{
    return snapCoveSettingsComboPanelPadding * 2;
}

class SnapCoveSettingsComboDelegate final : public QStyledItemDelegate
{
  public:
    explicit SnapCoveSettingsComboDelegate(QAbstractItemView* view)
        : QStyledItemDelegate(view), snapCoveView_(view)
    {
    }

    void snapCoveSetTheme(const SnapCoveUiTheme& theme)
    {
        snapCoveAccent_ = snapCoveDropdownAccent(theme);
        snapCoveText_ = theme.text;
        snapCoveSelectedFill_ = snapCoveComboMixColor(theme.surface, snapCoveAccent_,
                                                      theme.dark ? 0.18 : 0.08);
        snapCoveSelectedHoverFill_ = snapCoveComboMixColor(theme.surface, snapCoveAccent_,
                                                           theme.dark ? 0.28 : 0.16);
        snapCoveHoverFill_ =
            theme.dark ? theme.hover : snapCoveComboMixColor(theme.surface, theme.text, 0.055);
    }

    void snapCoveSetSelectedRow(int row)
    {
        snapCoveSelectedRow_ = row;
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        const int activeRow = snapCoveView_ ? snapCoveView_->currentIndex().row() : -1;
        const bool selected = index.row() == snapCoveSelectedRow_;
        const bool active = index.row() == activeRow;
        const bool hovered = (option.state & QStyle::State_MouseOver) != 0;
        const QRectF rect = QRectF(option.rect).adjusted(0.0, 2.0, 0.0, -2.0);
        if (selected || active || hovered)
        {
            const QColor fill =
                selected ? ((active || hovered) ? snapCoveSelectedHoverFill_ : snapCoveSelectedFill_)
                         : snapCoveHoverFill_;
            painter->setPen(Qt::NoPen);
            painter->setBrush(fill);
            painter->drawRoundedRect(rect, 8.0, 8.0);
        }
        QFont font = option.font;
        if (selected)
        {
            font.setWeight(QFont::DemiBold);
        }
        painter->setFont(font);
        painter->setPen(selected ? snapCoveAccent_ : snapCoveText_);
        const QRectF textRect = rect.adjusted(12.0, 0.0, -34.0, 0.0);
        const QString label =
            QFontMetrics(font).elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight,
                                          qMax(0, int(textRect.width())));
        painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, label);
        if (selected)
        {
            const QRect checkRect(qRound(rect.right()) - 10 - 14, qRound(rect.center().y()) - 7, 14,
                                  14);
            snapCoveAnnotationIcon(QStringLiteral("check"), snapCoveAccent_, 14)
                .paint(painter, checkRect, Qt::AlignCenter);
        }
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        size.setHeight(qMax(size.height(), snapCoveSettingsComboRowHeight));
        return size;
    }

  private:
    QAbstractItemView* snapCoveView_ = nullptr;
    QColor snapCoveAccent_;
    QColor snapCoveText_;
    QColor snapCoveSelectedFill_;
    QColor snapCoveSelectedHoverFill_;
    QColor snapCoveHoverFill_;
    int snapCoveSelectedRow_ = -1;
};

class SnapCoveSettingsComboPopup final : public QFrame
{
  public:
    static SnapCoveSettingsHost* snapCoveHostOf(QWidget* widget)
    {
        for (QWidget* current = widget; current; current = current->parentWidget())
        {
            if (auto* host = qobject_cast<SnapCoveSettingsHost*>(current))
            {
                return host;
            }
        }
        return nullptr;
    }

    explicit SnapCoveSettingsComboPopup(QComboBox* combo)
        : QFrame(snapCoveHostOf(combo) ? static_cast<QWidget*>(snapCoveHostOf(combo))
                                       : static_cast<QWidget*>(combo),
                 snapCoveHostOf(combo)
                     ? Qt::WindowFlags(Qt::Widget)
                     : Qt::WindowFlags(Qt::Tool | Qt::FramelessWindowHint |
                                       Qt::WindowStaysOnTopHint | Qt::NoDropShadowWindowHint)),
          snapCoveCombo_(combo)
    {
        setObjectName(QStringLiteral("snapCoveSettingsComboPopup"));

        setProperty("snapCoveTransientPopup", true);
        setProperty("snapCovePromotePopup", true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(
            snapCoveSettingsComboPanelPadding, snapCoveSettingsComboPanelPadding,
            snapCoveSettingsComboPanelPadding,
            snapCoveSettingsComboPanelPadding + int(snapCoveSettingsComboShadowBottom));
        layout->setSpacing(0);

        snapCoveList_ = new QListView(this);
        snapCoveList_->setFrameShape(QFrame::NoFrame);
        snapCoveList_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        snapCoveList_->setSelectionMode(QAbstractItemView::SingleSelection);
        snapCoveList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        snapCoveList_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        snapCoveList_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        snapCoveList_->setUniformItemSizes(true);
        snapCoveList_->setMouseTracking(true);
        snapCoveList_->viewport()->setMouseTracking(true);
        snapCoveList_->setFocusPolicy(Qt::NoFocus);
        snapCoveDelegate_ = new SnapCoveSettingsComboDelegate(snapCoveList_);
        snapCoveList_->setItemDelegate(snapCoveDelegate_);
        layout->addWidget(snapCoveList_);
        setFocusPolicy(Qt::StrongFocus);

        connect(snapCoveList_, &QListView::clicked, this,
                [this](const QModelIndex& index) { snapCoveActivate(index.row()); });
        connect(snapCoveList_, &QListView::activated, this,
                [this](const QModelIndex& index) { snapCoveActivate(index.row()); });
        connect(snapCoveList_, &QListView::entered, this,
                [this](const QModelIndex& index) { snapCoveList_->setCurrentIndex(index); });

        snapCoveDismissTimer_ = new QTimer(this);
        snapCoveDismissTimer_->setInterval(100);
        connect(snapCoveDismissTimer_, &QTimer::timeout, this,
                [this]()
                {
                    if (snapCoveContains(snapCoveList_) || snapCoveContains(snapCoveCombo_))
                    {
                        snapCoveMissed_ = 0;
                        return;
                    }
                    if (++snapCoveMissed_ >= 2)
                    {
                        snapCoveMissed_ = 0;
                        hide();
                    }
                });
    }

    void snapCoveSetTheme(const SnapCoveUiTheme& theme)
    {
        const QColor scrollHandle =
            snapCoveComboMixColor(theme.surface, theme.text, theme.dark ? 0.24 : 0.18);
        setStyleSheet(
            QStringLiteral(
                "QFrame#snapCoveSettingsComboPopup { background: transparent; }"
                "QListView { background: transparent; border: 0px; padding: 0px;"
                " margin: 0px; outline: none; font-size: 13px; }"
                "QScrollBar:vertical { background: transparent; width: 6px; margin: 2px 1px; }"
                "QScrollBar::handle:vertical {"
                "  background: %1; border-radius: 3px; min-height: 24px;"
                "}"
                "QScrollBar::handle:vertical:hover { background: %2; }"
                "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
                "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; "
                "}")
                .arg(scrollHandle.name(), theme.muted.name()));
        snapCoveTheme_ = theme;
        snapCoveDelegate_->snapCoveSetTheme(theme);
        update();
    }

    void snapCoveOpen(QComboBox* combo)
    {
        if (!combo || combo->count() <= 0)
        {
            hide();
            return;
        }
        snapCoveCombo_ = combo;
        snapCoveList_->setModel(combo->model());
        snapCoveList_->setModelColumn(combo->modelColumn());
        const int current = combo->currentIndex();
        const QModelIndex currentIndex = combo->model()->index(current, combo->modelColumn());
        snapCoveSelectedRow_ = current;
        snapCoveDelegate_->snapCoveSetSelectedRow(current);
        snapCoveList_->setCurrentIndex(currentIndex);

        const QRect comboRect = snapCoveGlobalRectOf(combo);
        const int marginsV = snapCoveComboVerticalMargins();
        const int marginsH = snapCoveComboHorizontalMargins();
        const int shadowBottom = int(snapCoveSettingsComboShadowBottom);
        const int rows = qBound(1, combo->count(), 8);
        int listHeight = rows * snapCoveSettingsComboRowHeight;
        int height = listHeight + marginsV;
        int width = qMax(comboRect.width(), 120) + marginsH;

        QRect available(0, 0, 1920, 1080);
        SnapCoveSettingsHost* host = snapCoveHost();
        if (host)
        {
            available = QRect(host->snapCoveGlobalOrigin(), host->size());
        }
        else if (const QScreen* screen = QGuiApplication::screenAt(comboRect.center()))
        {
            available = screen->availableGeometry();
        }
        else if (const QScreen* primary = QGuiApplication::primaryScreen())
        {
            available = primary->availableGeometry();
        }
        width = std::min(width, std::max(160, available.width() - 8));

        const int bodyHeight = height - shadowBottom;
        const int belowTop = comboRect.bottom() + 1 + snapCoveSettingsComboGap;
        int y = belowTop;
        if (belowTop + bodyHeight > available.bottom() + 1)
        {
            const int aboveTop = comboRect.top() - snapCoveSettingsComboGap - bodyHeight;
            if (aboveTop >= available.top())
            {
                y = aboveTop;
            }
            else
            {
                const int belowSpace = available.bottom() + 1 - belowTop;
                const int chrome = marginsV - shadowBottom;
                if (belowSpace >= snapCoveSettingsComboRowHeight + chrome)
                {
                    const int fitRows =
                        std::max(1, (belowSpace - chrome) / snapCoveSettingsComboRowHeight);
                    if (fitRows < rows)
                    {
                        listHeight = fitRows * snapCoveSettingsComboRowHeight;
                        height = listHeight + marginsV;
                    }
                    y = belowTop;
                }
                else
                {
                    y = std::max(available.top(),
                                 comboRect.top() - snapCoveSettingsComboGap - bodyHeight);
                }
            }
        }
        int x = comboRect.center().x() - width / 2;
        x = std::clamp(x, available.left() + 4,
                       std::max(available.left() + 4, available.right() - width - 3));
        y = std::clamp(y, available.top(),
                       std::max(available.top(), available.bottom() - height + 1));

        snapCoveList_->setFixedHeight(listHeight);
        resize(width, height);
        if (host)
        {
            move(host->snapCoveMapFromGlobal(QPoint(x, y)));
            show();
            raise();
            host->snapCoveRefreshMask();
        }
        else
        {
            move(x, y);
            show();
            raise();
            snapcove::setWindowTopmost(quintptr(winId()), true);
        }
        snapCoveList_->scrollTo(currentIndex, QAbstractItemView::EnsureVisible);
    }

  protected:
    void showEvent(QShowEvent* event) override
    {
        QFrame::showEvent(event);
        snapCoveMissed_ = 0;
        snapCoveDismissTimer_->start();
        if (qApp)
        {
            qApp->installEventFilter(this);
        }
        if (snapCoveCombo_)
        {
            snapCoveCombo_->setProperty("snapCovePopupOpen", true);
        }

        setFocus(Qt::OtherFocusReason);
    }

    void hideEvent(QHideEvent* event) override
    {
        snapCoveDismissTimer_->stop();
        if (qApp)
        {
            qApp->removeEventFilter(this);
        }
        if (snapCoveCombo_)
        {
            snapCoveCombo_->setProperty("snapCovePopupOpen", false);
        }
        QFrame::hideEvent(event);
    }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (!isVisible())
        {
            return QFrame::eventFilter(watched, event);
        }

        if (event->type() == QEvent::Hide || event->type() == QEvent::Close)
        {
            auto* widget = qobject_cast<QWidget*>(watched);
            if (widget && widget != this && snapCoveCombo_ &&
                (widget == snapCoveCombo_ || widget == snapCoveCombo_->window()))
            {
                hide();
            }
        }
        if (event->type() == QEvent::ApplicationDeactivate)
        {
            hide();
        }
        if (event->type() == QEvent::Leave && watched == snapCoveList_->viewport())
        {
            snapCoveResetActiveRow();
        }
        if (event->type() == QEvent::KeyPress)
        {

            auto* key = static_cast<QKeyEvent*>(event);
            const bool plain =
                key->modifiers() == Qt::NoModifier || key->modifiers() == Qt::KeypadModifier;
            if (plain && key->key() == Qt::Key_Escape)
            {
                hide();
                return true;
            }
            if (plain && (key->key() == Qt::Key_Down || key->key() == Qt::Key_Up))
            {
                snapCoveMoveActiveRow(key->key() == Qt::Key_Down ? 1 : -1);
                return true;
            }
            if (plain && (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter ||
                          key->key() == Qt::Key_Space))
            {
                snapCoveActivate(snapCoveList_->currentIndex().row());
                return true;
            }
        }
        if (event->type() == QEvent::MouseButtonPress)
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() == Qt::LeftButton)
            {
                const QPoint global = mouse->globalPosition().toPoint();
                const QRect selfRect(mapToGlobal(QPoint(0, 0)), size());
                const QRect comboRect(snapCoveCombo_->mapToGlobal(QPoint(0, 0)),
                                      snapCoveCombo_->size());
                if (!selfRect.contains(global) && !comboRect.contains(global))
                {
                    hide();
                }
            }
        }
        return QFrame::eventFilter(watched, event);
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        if (event->key() == Qt::Key_Escape)
        {
            hide();
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Down || event->key() == Qt::Key_Up)
        {
            snapCoveMoveActiveRow(event->key() == Qt::Key_Down ? 1 : -1);
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter ||
            event->key() == Qt::Key_Space)
        {
            snapCoveActivate(snapCoveList_->currentIndex().row());
            event->accept();
            return;
        }
        QFrame::keyPressEvent(event);
    }

    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        snapCovePaintFloatingBar(painter, QRectF(rect()), snapCoveTheme_.surface,
                                 snapCoveTheme_.border, snapCoveFloatingBarShadowColor(snapCoveTheme_),
                                 snapCoveSettingsComboPanelRadius,
                                 snapCoveSettingsComboShadowBottom,
                                 snapCoveSettingsComboShadowOffset);
    }

  private:
    SnapCoveSettingsHost* snapCoveHost() const
    {
        return qobject_cast<SnapCoveSettingsHost*>(parentWidget());
    }

    QRect snapCoveGlobalRectOf(const QWidget* widget) const
    {
        if (!widget)
        {
            return {};
        }
        if (auto* host = snapCoveHost())
        {
            return QRect(host->snapCoveMapToGlobal(widget->mapTo(host, QPoint(0, 0))),
                         widget->size());
        }
        return QRect(widget->mapToGlobal(QPoint(0, 0)), widget->size());
    }

    QRect snapCoveCursorRectOf(const QWidget* widget) const
    {
        if (!widget)
        {
            return {};
        }
        if (auto* host = snapCoveHost())
        {
            return QRect(widget->mapTo(host, QPoint(0, 0)), widget->size());
        }
        return QRect(widget->mapToGlobal(QPoint(0, 0)), widget->size());
    }

    bool snapCoveContains(const QWidget* widget) const
    {
        if (!widget || !widget->isVisible())
        {
            return false;
        }
        return snapCoveCursorRectOf(widget).contains(QCursor::pos());
    }

    void snapCoveMoveActiveRow(int step)
    {
        if (!snapCoveCombo_)
        {
            return;
        }
        int row = snapCoveList_->currentIndex().row();
        if (row < 0)
        {
            row = qMax(0, snapCoveSelectedRow_);
        }
        else
        {
            row += step;
        }
        row = std::clamp(row, 0, std::max(0, snapCoveCombo_->count() - 1));
        const QModelIndex index = snapCoveCombo_->model()->index(
            row, qMax(0, snapCoveCombo_->modelColumn()));
        snapCoveList_->setCurrentIndex(index);
        snapCoveList_->scrollTo(index);
    }

    void snapCoveResetActiveRow()
    {
        if (!snapCoveCombo_ || snapCoveSelectedRow_ < 0)
        {
            return;
        }
        const QModelIndex index = snapCoveCombo_->model()->index(
            snapCoveSelectedRow_, qMax(0, snapCoveCombo_->modelColumn()));
        if (index.isValid())
        {
            snapCoveList_->setCurrentIndex(index);
        }
    }

    void snapCoveActivate(int row)
    {
        if (!snapCoveCombo_ || row < 0)
        {
            hide();
            return;
        }

        hide();
        snapCoveCombo_->setCurrentIndex(row);
    }

    QComboBox* snapCoveCombo_ = nullptr;
    QListView* snapCoveList_ = nullptr;
    SnapCoveSettingsComboDelegate* snapCoveDelegate_ = nullptr;
    QTimer* snapCoveDismissTimer_ = nullptr;
    int snapCoveMissed_ = 0;
    int snapCoveSelectedRow_ = -1;
    SnapCoveUiTheme snapCoveTheme_;
};

class SnapCoveSettingsComboBox final : public QComboBox
{
  public:
    explicit SnapCoveSettingsComboBox(QWidget* parent = nullptr) : QComboBox(parent)
    {
        setCursor(Qt::PointingHandCursor);
    }

    ~SnapCoveSettingsComboBox() override
    {
        delete snapCovePopup_;
        snapCovePopup_ = nullptr;
    }

    void snapCoveSetTheme(const SnapCoveUiTheme& theme)
    {
        snapCoveTheme_ = theme;
        if (snapCovePopup_)
        {
            snapCovePopup_->snapCoveSetTheme(theme);
        }
        update();
    }

    void showPopup() override
    {
        if (!snapCoveTheme_.accent.isValid())
        {
            snapCoveTheme_ = snapCoveUiThemeFor(palette());
        }
        if (!snapCovePopup_)
        {
            snapCovePopup_ = new SnapCoveSettingsComboPopup(this);
            snapCovePopup_->snapCoveSetTheme(snapCoveTheme_);
        }
        snapCoveSyncPopupOpen(true);
        snapCovePopup_->snapCoveOpen(this);
    }

    void hidePopup() override
    {
        if (snapCovePopup_)
        {
            snapCovePopup_->hide();
        }
        snapCoveSyncPopupOpen(false);
    }

    void hideEvent(QHideEvent* event) override
    {
        hidePopup();
        QComboBox::hideEvent(event);
    }

  private:
    void snapCoveSyncPopupOpen(bool open)
    {
        setProperty("snapCovePopupOpen", open);
        style()->unpolish(this);
        style()->polish(this);
        update();
    }

  protected:
    void paintEvent(QPaintEvent* event) override
    {
        QComboBox::paintEvent(event);
        const SnapCoveUiTheme theme =
            snapCoveTheme_.accent.isValid() ? snapCoveTheme_ : snapCoveUiThemeFor(palette());
        const bool open = property("snapCovePopupOpen").toBool();
        const QColor accent = snapCoveDropdownAccent(theme);
        QColor arrowColor = theme.muted;
        if (!isEnabled())
        {
            arrowColor = theme.muted;
        }
        else if (open)
        {
            arrowColor = accent;
        }
        else if (underMouse())
        {
            arrowColor = theme.text;
        }
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setOpacity(isEnabled() ? 1.0 : 0.5);
        constexpr int arrowSize = 14;
        const QRect arrowRect(width() - 10 - arrowSize, (height() - arrowSize) / 2, arrowSize,
                              arrowSize);
        snapCoveAnnotationIcon(open ? QStringLiteral("chevronUp") : QStringLiteral("chevronDown"),
                               arrowColor, arrowSize)
            .paint(&painter, arrowRect, Qt::AlignCenter);
    }

    void enterEvent(QEnterEvent* event) override
    {
        QComboBox::enterEvent(event);
        update();
    }

    void leaveEvent(QEvent* event) override
    {
        QComboBox::leaveEvent(event);
        update();
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton)
        {
            if (snapCovePopup_ && snapCovePopup_->isVisible())
            {
                snapCovePopup_->hide();
            }
            else
            {
                showPopup();
            }
            event->accept();
            return;
        }
        QComboBox::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton)
        {
            event->accept();
            return;
        }
        QComboBox::mouseReleaseEvent(event);
    }

  private:
    SnapCoveUiTheme snapCoveTheme_;
    SnapCoveSettingsComboPopup* snapCovePopup_ = nullptr;
};

}

class SnapCoveSettingsTestBridge final : public SnapCoveConfigServiceInterface
{
  public:
    explicit SnapCoveSettingsTestBridge(SnapCoveConfigServiceInterface* base)
        : snapCoveBase_(base)
    {
    }

    void snapCoveSetOverrides(const QHash<QString, QVariant>& overrides)
    {
        snapCoveOverrides_ = overrides;
    }

    bool registerSchema(const QVector<SnapCoveConfigItemSchema>& items, QString* error) override
    {
        return snapCoveBase_ ? snapCoveBase_->registerSchema(items, error) : false;
    }

    QVariant value(const QString& key) const override
    {
        const auto it = snapCoveOverrides_.constFind(key);
        if (it != snapCoveOverrides_.constEnd())
        {
            return it.value();
        }
        return snapCoveBase_ ? snapCoveBase_->value(key) : QVariant();
    }

    bool setValue(const QString& key, const QVariant& value, QString* error) override
    {
        return snapCoveBase_ ? snapCoveBase_->setValue(key, value, error) : false;
    }

    bool reset(const QString& key, QString* error) override
    {
        return snapCoveBase_ ? snapCoveBase_->reset(key, error) : false;
    }

    bool resetPage(const QString& page, QString* error) override
    {
        return snapCoveBase_ ? snapCoveBase_->resetPage(page, error) : false;
    }

    bool resetAll(QString* error) override
    {
        return snapCoveBase_ ? snapCoveBase_->resetAll(error) : false;
    }

    bool exportTo(const QString& path, QString* error) override
    {
        return snapCoveBase_ ? snapCoveBase_->exportTo(path, error) : false;
    }

    bool importFrom(const QString& path, QString* error) override
    {
        return snapCoveBase_ ? snapCoveBase_->importFrom(path, error) : false;
    }

    int addObserver(std::function<void(const QString&, const QVariant&)> observer) override
    {
        return snapCoveBase_ ? snapCoveBase_->addObserver(std::move(observer)) : -1;
    }

    void removeObserver(int token) override
    {
        if (snapCoveBase_)
        {
            snapCoveBase_->removeObserver(token);
        }
    }

    QVector<SnapCoveConfigItemSchema> schemas() const override
    {
        return snapCoveBase_ ? snapCoveBase_->schemas() : QVector<SnapCoveConfigItemSchema>();
    }

  private:
    SnapCoveConfigServiceInterface* snapCoveBase_ = nullptr;
    QHash<QString, QVariant> snapCoveOverrides_;
};

SnapCoveSettingsDialog::SnapCoveSettingsDialog(SnapCoveConfigServiceInterface* config,
                                               SnapCoveTranslationInterface* translation,
                                               QWidget* parent, SnapCoveClipboardService* clipboard)
    : QDialog(parent), snapCoveConfig_(config), snapCoveTranslation_(translation),
      snapCoveClipboard_(clipboard)
{
    const bool hosted = qobject_cast<SnapCoveSettingsHost*>(parent) != nullptr;
    if (hosted)
    {
        setWindowFlags(Qt::Widget);
    }
    const QString windowTitle =
        snapCoveText(QStringLiteral("settings.title"), QStringLiteral("SnapCove 设置"));
    setWindowTitle(windowTitle);
    int preferredHeight = 623;
    if (const QScreen* primaryScreen = QGuiApplication::primaryScreen())
    {
        preferredHeight =
            std::clamp(primaryScreen->availableGeometry().height() - 140, 600, preferredHeight);
    }
    if (hosted)
    {
        preferredHeight += 36;
    }
    resize(855, preferredHeight);

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    if (hosted)
    {
        auto* titleBar = new QWidget(this);
        titleBar->setObjectName(QStringLiteral("snapCoveSettingsTitleBar"));
        titleBar->setFixedHeight(36);
        titleBar->setCursor(snapCoveMoveCursor());
        auto* titleLayout = new QHBoxLayout(titleBar);
        titleLayout->setContentsMargins(14, 0, 8, 0);
        titleLayout->setSpacing(6);
        auto* titleLabel = new QLabel(windowTitle, titleBar);
        titleLabel->setObjectName(QStringLiteral("snapCoveSettingsTitleLabel"));
        titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        titleLayout->addWidget(titleLabel);
        titleLayout->addStretch(1);
        auto* closeButton = new QPushButton(titleBar);
        closeButton->setObjectName(QStringLiteral("snapCoveSettingsCloseButton"));
        closeButton->setFixedSize(28, 28);
        closeButton->setIconSize(QSize(14, 14));
        closeButton->setCursor(Qt::PointingHandCursor);
        closeButton->setFlat(true);
        closeButton->setAutoDefault(false);
        closeButton->setToolTip(snapCoveText(QStringLiteral("settings.close"), QStringLiteral("关闭")));
        connect(closeButton, &QPushButton::clicked, this, &QDialog::reject);
        titleLayout->addWidget(closeButton);
        titleBar->installEventFilter(this);
        outerLayout->addWidget(titleBar);
    }

    auto* bodyLayout = new QHBoxLayout();
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);

    auto* sidePanel = new QWidget(this);
    sidePanel->setProperty("snapCoveSidePanel", true);
    sidePanel->setFixedWidth(176);
    auto* sideLayout = new QVBoxLayout(sidePanel);
    sideLayout->setContentsMargins(10, 14, 10, 14);
    sideLayout->setSpacing(12);

    snapCoveSearchEdit_ = new QLineEdit(sidePanel);
    snapCoveSearchEdit_->setObjectName(QStringLiteral("settingsSearch"));
    snapCoveSearchEdit_->setClearButtonEnabled(true);
    snapCoveSearchEdit_->setPlaceholderText(
        snapCoveText(QStringLiteral("settings.searchPlaceholder"), QStringLiteral("搜索设置项…")));
    snapCoveSearchEdit_->setFixedHeight(28);
    sideLayout->addWidget(snapCoveSearchEdit_);

    snapCovePageList_ = new QListWidget(sidePanel);
    snapCovePageList_->setObjectName(QStringLiteral("settingsPages"));
    snapCovePageList_->setIconSize(QSize(24, 24));
    snapCovePageList_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    snapCovePageList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    snapCovePageList_->setUniformItemSizes(false);
    snapCovePageList_->setFocusPolicy(Qt::NoFocus);
    connect(snapCovePageList_, &QListWidget::currentRowChanged, this,
            [this](int row)
            {
                QListWidgetItem* item = snapCovePageList_->item(row);
                if (!item)
                {
                    return;
                }
                const int pageIndex = item->data(Qt::UserRole).toInt();
                if (pageIndex >= 0)
                {
                    const int previousScroll = snapCovePageList_->verticalScrollBar()
                                                   ? snapCovePageList_->verticalScrollBar()->value()
                                                   : 0;
                    const bool preserveScroll = snapCoveSearchEdit_->text().trimmed().isEmpty();
                    snapCoveStack_->setCurrentIndex(pageIndex);
                    if (preserveScroll)
                    {
                        QTimer::singleShot(0, snapCovePageList_,
                                           [list = snapCovePageList_, previousScroll]
                                           {
                                               if (QScrollBar* scrollBar =
                                                       list->verticalScrollBar())
                                               {
                                                   scrollBar->setValue(previousScroll);
                                               }
                                               if (QListWidgetItem* current = list->currentItem())
                                               {
                                                   if (!list->viewport()->rect().intersects(
                                                           list->visualItemRect(current)))
                                                   {
                                                       list->scrollToItem(current);
                                                   }
                                               }
                                           });
                    }
                    QWidget* current = snapCoveStack_->currentWidget();
                    if (current && current->objectName() == QStringLiteral("clipboardStatsPage"))
                    {
                        snapCoveRefreshClipboardStats();
                    }
                }
            });
    sideLayout->addWidget(snapCovePageList_, 1);

    bodyLayout->addWidget(sidePanel);

    auto* contentLayout = new QVBoxLayout();
    contentLayout->setContentsMargins(14, 12, 14, 10);
    contentLayout->setSpacing(8);

    snapCoveStack_ = new QStackedWidget(this);
    contentLayout->addWidget(snapCoveStack_, 1);

    auto* buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    if (auto* okButton = buttonBox->button(QDialogButtonBox::Ok))
    {
        okButton->setObjectName(QStringLiteral("snapCoveSettingsOkButton"));
        okButton->setText(snapCoveText(QStringLiteral("settings.ok"), QStringLiteral("确定")));
        okButton->setDefault(true);
        okButton->setAutoDefault(true);
        okButton->setCursor(Qt::PointingHandCursor);
        okButton->setIconSize(QSize(16, 16));
    }
    if (auto* cancelButton = buttonBox->button(QDialogButtonBox::Cancel))
    {
        cancelButton->setObjectName(QStringLiteral("snapCoveSettingsCancelButton"));
        cancelButton->setText(
            snapCoveText(QStringLiteral("settings.cancel"), QStringLiteral("取消")));
        cancelButton->setAutoDefault(false);
        cancelButton->setCursor(Qt::PointingHandCursor);
        cancelButton->setIconSize(QSize(14, 14));
    }
    const auto showResetDone = [this](QPushButton* button)
    {
        if (!button->property("snapCoveResetOriginalText").isValid())
        {
            button->setProperty("snapCoveResetOriginalText", button->text());
        }
        const int generation = button->property("snapCoveResetGeneration").toInt() + 1;
        button->setProperty("snapCoveResetGeneration", generation);
        button->setText(
            snapCoveText(QStringLiteral("settings.resetDoneShort"), QStringLiteral("已恢复 ✓")));
        button->setProperty("snapCoveResetActive", true);
        button->style()->unpolish(button);
        button->style()->polish(button);
        QTimer::singleShot(1500, button,
                           [button, generation]
                           {
                               if (button->property("snapCoveResetGeneration").toInt() !=
                                   generation)
                               {
                                   return;
                               }
                               button->setProperty("snapCoveResetActive", false);
                               button->setText(
                                   button->property("snapCoveResetOriginalText").toString());
                               button->style()->unpolish(button);
                               button->style()->polish(button);
                           });
    };

    auto* resetButton = new QPushButton(
        snapCoveText(QStringLiteral("settings.resetPage"), QStringLiteral("恢复本页默认")), this);
    resetButton->setObjectName(QStringLiteral("snapCoveSettingsResetButton"));
    resetButton->setAutoDefault(false);
    resetButton->setCursor(Qt::PointingHandCursor);
    buttonBox->addButton(resetButton, QDialogButtonBox::ResetRole);

    connect(resetButton, &QPushButton::clicked, this,
            [this, resetButton, showResetDone]
            {
                snapCoveResetCurrentPage();
                showResetDone(resetButton);
            });

    auto* resetAllButton = new QPushButton(
        snapCoveText(QStringLiteral("settings.resetAll"), QStringLiteral("恢复全部默认")), this);
    resetAllButton->setObjectName(QStringLiteral("snapCoveSettingsResetButton"));
    resetAllButton->setAutoDefault(false);
    resetAllButton->setCursor(Qt::PointingHandCursor);
    buttonBox->addButton(resetAllButton, QDialogButtonBox::ResetRole);
    connect(resetAllButton, &QPushButton::clicked, this,
            [this, resetAllButton, showResetDone]
            {
                snapCoveResetAll();
                showResetDone(resetAllButton);
            });

    connect(buttonBox, &QDialogButtonBox::accepted, this, &SnapCoveSettingsDialog::accept);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    contentLayout->addWidget(buttonBox);

    bodyLayout->addLayout(contentLayout, 1);
    outerLayout->addLayout(bodyLayout, 1);

    connect(snapCoveSearchEdit_, &QLineEdit::textChanged, this,
            [this](const QString& text) { snapCoveApplySearch(text); });

    snapCoveRebuild();
    snapCoveApplyTheme();

    const auto updateResetState = [this, resetButton]
    {
        const QListWidgetItem* item = snapCovePageList_->currentItem();
        const int index = item ? item->data(Qt::UserRole).toInt() : -1;
        bool hasBindings = false;
        if (index >= 0 && index < snapCovePages_.size())
        {
            const QString page = snapCovePages_.at(index).page;
            for (const Binding& binding : snapCoveBindings_)
            {
                if (binding.schema.page == page && binding.write)
                {
                    hasBindings = true;
                    break;
                }
            }
        }
        resetButton->setEnabled(hasBindings);
    };
    connect(snapCovePageList_, &QListWidget::currentRowChanged, this,
            [updateResetState](int) { updateResetState(); });
    updateResetState();

    if (snapCoveClipboard_)
    {
        connect(snapCoveClipboard_, &SnapCoveClipboardService::snapCoveClipChanged, this,
                [this] { snapCoveRefreshClipboardStats(); });
        connect(snapCoveClipboard_, &SnapCoveClipboardService::snapCoveClipAdded, this,
                [this](qint64) { snapCoveRefreshClipboardStats(); });
    }
}

SnapCoveSettingsDialog::~SnapCoveSettingsDialog()
{
    if (snapCoveTestService_)
    {
        disconnect(snapCoveTestService_, nullptr, this, nullptr);
        delete snapCoveTestService_;
        snapCoveTestService_ = nullptr;
    }
    delete snapCoveTestBridge_;
    snapCoveTestBridge_ = nullptr;
}

bool SnapCoveSettingsDialog::snapCoveIsHosted() const
{
    return qobject_cast<SnapCoveSettingsHost*>(parentWidget()) != nullptr;
}

QRect SnapCoveSettingsDialog::snapCoveGlobalGeometry() const
{
    if (auto* host = qobject_cast<SnapCoveSettingsHost*>(parentWidget()))
    {
        if (snapCoveGlobalRect_.isValid())
        {
            return snapCoveGlobalRect_;
        }
        return QRect(host->snapCoveMapToGlobal(pos()), size());
    }
    return geometry();
}

void SnapCoveSettingsDialog::snapCoveSetGlobalGeometry(const QRect& geometry)
{
    if (!geometry.isValid())
    {
        return;
    }
    snapCoveGlobalRect_ = geometry;
    snapCoveApplyGlobalGeometry();
}

void SnapCoveSettingsDialog::snapCoveApplyGlobalGeometry()
{
    if (auto* host = qobject_cast<SnapCoveSettingsHost*>(parentWidget()))
    {
        if (snapCoveGlobalRect_.isValid())
        {
            setGeometry(QRect(host->snapCoveMapFromGlobal(snapCoveGlobalRect_.topLeft()),
                              snapCoveGlobalRect_.size()));
        }
        return;
    }
    if (snapCoveGlobalRect_.isValid())
    {
        setGeometry(snapCoveGlobalRect_);
    }
}

void SnapCoveSettingsDialog::showEvent(QShowEvent* event)
{
    if (snapCoveIsHosted())
    {
        snapCoveApplyGlobalGeometry();
        QWidget::showEvent(event);
        return;
    }
    QDialog::showEvent(event);
}

void SnapCoveSettingsDialog::accept()
{
    if (!snapCoveConfig_)
    {
        QDialog::reject();
        return;
    }

    QHash<QString, QHash<QString, QStringList>> shortcutOwners;
    for (const Binding& binding : snapCoveBindings_)
    {
        if (binding.schema.type != SnapCoveConfigType::KeySequence || !binding.read)
        {
            continue;
        }
        const QString sequence = binding.read().toString().trimmed();
        QString effective = sequence;
        if (effective.isEmpty())
        {
            effective = binding.schema.defaultValue.toString().trimmed();
        }
        if (effective.isEmpty())
        {
            continue;
        }
        shortcutOwners[binding.schema.shortcutScope][effective].append(
            snapCoveText(binding.schema.labelKey, binding.schema.key));
    }
    QStringList conflictLines;
    for (auto scopeIt = shortcutOwners.cbegin(); scopeIt != shortcutOwners.cend(); ++scopeIt)
    {
        for (auto it = scopeIt.value().cbegin(); it != scopeIt.value().cend(); ++it)
        {
            if (it.value().size() > 1)
            {
                conflictLines.append(
                    QStringLiteral("%1 → %2").arg(it.key(), it.value().join(QStringLiteral("、"))));
            }
        }
    }
    if (!conflictLines.isEmpty())
    {
        QMessageBox::warning(
            this,
            snapCoveText(QStringLiteral("settings.shortcutConflictTitle"),
                         QStringLiteral("快捷键冲突")),
            snapCoveText(QStringLiteral("settings.shortcutConflictText"),
                         QStringLiteral("以下快捷键被多个动作占用，请修改后再保存：")) +
                QLatin1Char('\n') + conflictLines.join(QLatin1Char('\n')));
        return;
    }

    QHash<QString, QVariant> originals;
    for (const Binding& binding : snapCoveBindings_)
    {
        if (binding.read)
        {
            originals.insert(binding.schema.key, snapCoveConfig_->value(binding.schema.key));
        }
    }

    QStringList errors;
    for (const Binding& binding : snapCoveBindings_)
    {
        if (!binding.read)
        {
            continue;
        }
        QString error;
        if (!snapCoveConfig_->setValue(binding.schema.key, binding.read(), &error))
        {
            errors.append(QStringLiteral("%1: %2").arg(binding.schema.key, error));
        }
    }

    if (!errors.isEmpty())
    {
        QStringList rollbackFailures;
        for (const Binding& binding : snapCoveBindings_)
        {
            if (!binding.read)
            {
                continue;
            }
            QString rollbackError;
            if (!snapCoveConfig_->setValue(binding.schema.key, originals.value(binding.schema.key),
                                           &rollbackError) &&
                !rollbackError.isEmpty())
            {
                rollbackFailures.append(
                    QStringLiteral("%1: %2").arg(binding.schema.key, rollbackError));
            }
        }
        if (!rollbackFailures.isEmpty())
        {
            SNAPCOVE_LOG_ERROR(logcategory::Ui,
                               QStringLiteral("设置回滚失败，配置可能停留在部分提交状态: %1")
                                   .arg(rollbackFailures.join(QStringLiteral("; "))));
        }
        QMessageBox::warning(this,
                             snapCoveText(QStringLiteral("settings.applyFailed"),
                                          QStringLiteral("部分设置未能保存")),
                             errors.join(QLatin1Char('\n')));
        return;
    }
    QDialog::accept();
}

void SnapCoveSettingsDialog::snapCoveRebuild()
{
    snapCoveBindings_.clear();
    snapCovePages_.clear();
    snapCovePageSeparator_ = nullptr;
    snapCovePageList_->clear();
    while (snapCoveStack_->count() > 0)
    {
        QWidget* page = snapCoveStack_->widget(0);
        snapCoveStack_->removeWidget(page);
        page->deleteLater();
    }

    if (!snapCoveConfig_)
    {
        return;
    }

    QVector<SnapCoveConfigItemSchema> schemas = snapCoveConfig_->schemas();
    QStringList pages;
    for (const SnapCoveConfigItemSchema& schema : schemas)
    {
        if (schema.widget == QStringLiteral("hidden"))
        {
            continue;
        }
        if (!pages.contains(schema.page))
        {
            pages.append(schema.page);
        }
    }
    if (snapCoveClipboard_)
    {
        pages.append(QStringLiteral("clipboardStats"));
    }
    std::stable_sort(pages.begin(), pages.end(), [](const QString& left, const QString& right)
                     { return snapCovePageRank(left) < snapCovePageRank(right); });

    bool clipboardSectionStarted = false;
    int pageIndex = 0;
    for (const QString& page : pages)
    {
        if (!clipboardSectionStarted && snapCovePageIsClipboard(page))
        {
            auto* separatorItem =
                new QListWidgetItem(QStringLiteral("────────────────"), snapCovePageList_);
            separatorItem->setFlags(Qt::ItemIsEnabled);
            separatorItem->setSizeHint(QSize(0, 16));
            separatorItem->setTextAlignment(Qt::AlignCenter);
            separatorItem->setForeground(snapCoveUiThemeFor(palette()).border);
            separatorItem->setData(Qt::UserRole, -1);
            snapCovePageSeparator_ = separatorItem;
            clipboardSectionStarted = true;
        }
        PageFilter filter;
        filter.page = page;
        if (page == QStringLiteral("clipboardStats"))
        {
            filter.widget = snapCoveCreateClipboardStatsPage();
            filter.searchText =
                QStringLiteral("%1 %2 %3 %4 %5 %6 %7 %8")
                    .arg(snapCoveText(QStringLiteral("settings.page.clipboardStats"),
                                      QStringLiteral("统计")),
                         snapCoveText(QStringLiteral("settings.group.clipboardStatsOverall"),
                                      QStringLiteral("总体统计")),
                         snapCoveText(QStringLiteral("settings.group.clipboardStatsSession"),
                                      QStringLiteral("阶段统计")),
                         snapCoveText(QStringLiteral("settings.group.clipboardStatsSaved"),
                                      QStringLiteral("保存的复制")),
                         snapCoveText(QStringLiteral("settings.group.clipboardStatsInfo"),
                                      QStringLiteral("运行信息")),
                         snapCoveText(QStringLiteral("clipboard.stats.overallCopies"),
                                      QStringLiteral("复制项目")),
                         snapCoveText(QStringLiteral("clipboard.stats.overallPastes"),
                                      QStringLiteral("粘贴项目")),
                         snapCoveText(QStringLiteral("clipboard.stats.databaseSize"),
                                      QStringLiteral("数据库大小")));
        }
        else
        {
            QVector<SnapCoveConfigItemSchema> items;
            for (const SnapCoveConfigItemSchema& schema : schemas)
            {
                if (schema.page == page && schema.widget != QStringLiteral("hidden"))
                {
                    items.append(schema);
                }
            }
            filter.widget = snapCoveCreatePage(page, items, &snapCoveBindings_, &filter);
        }
        const QString titleKey = QStringLiteral("settings.page.%1").arg(page);
        const QString title = snapCoveText(titleKey, page);
        filter.item = new QListWidgetItem(title, snapCovePageList_);
        filter.item->setData(Qt::UserRole, pageIndex);
        filter.item->setIcon(
            snapCovePageIcon(page, snapCoveUiThemeFor(palette()).icon, QColor(0xff, 0xff, 0xff)));
        filter.item->setSizeHint(QSize(0, 42));
        filter.searchText = filter.searchText.isEmpty()
                                ? title
                                : QStringLiteral("%1 %2").arg(title, filter.searchText);
        snapCoveStack_->addWidget(filter.widget);
        snapCovePages_.append(filter);
        ++pageIndex;
    }

    PageFilter about;
    about.page = QStringLiteral("about");
    about.widget = snapCoveCreateAboutPage();
    about.item = new QListWidgetItem(
        snapCoveText(QStringLiteral("settings.page.about"), QStringLiteral("关于")),
        snapCovePageList_);
    about.item->setData(Qt::UserRole, pageIndex);
    about.item->setIcon(snapCovePageIcon(
        QStringLiteral("about"), snapCoveUiThemeFor(palette()).icon, QColor(0xff, 0xff, 0xff)));
    about.item->setSizeHint(QSize(0, 42));
    about.searchText = snapCoveText(QStringLiteral("settings.page.about"), QStringLiteral("关于")) +
                       QStringLiteral(" SnapCove ") + QCoreApplication::applicationVersion();
    snapCoveStack_->addWidget(about.widget);
    snapCovePages_.append(about);
    ++pageIndex;

    for (int row = 0; row < snapCovePageList_->count(); ++row)
    {
        QListWidgetItem* item = snapCovePageList_->item(row);
        if (item && item->data(Qt::UserRole).toInt() >= 0)
        {
            snapCovePageList_->setCurrentRow(row);
            break;
        }
    }
    snapCoveApplySearch(snapCoveSearchEdit_ ? snapCoveSearchEdit_->text() : QString());
    for (QPushButton* button : findChildren<QPushButton*>())
    {
        if (button->objectName() != QLatin1String("snapCoveSettingsOkButton"))
        {
            button->setAutoDefault(false);
        }
    }
}

QWidget* SnapCoveSettingsDialog::snapCoveCreatePage(const QString& page,
                                                    const QVector<SnapCoveConfigItemSchema>& items,
                                                    QVector<Binding>* bindings, PageFilter* filter)
{
    Q_UNUSED(page)
    auto* container = new QWidget();
    auto* pageLayout = new QVBoxLayout(container);
    pageLayout->setContentsMargins(0, 0, 0, 0);
    pageLayout->setSpacing(12);

    QString currentGroup;
    QWidget* currentGroupLabel = nullptr;
    QString currentGroupTitle;
    QGridLayout* currentRows = nullptr;
    QWidget* currentGroupCard = nullptr;

    const auto finishGroup = [this, container, pageLayout, &currentGroupCard, &currentRows]()
    {
        if (!currentGroupCard)
        {
            return;
        }
        if (currentRows)
        {
            currentRows->setRowStretch(currentRows->rowCount(), 1);
        }
        pageLayout->addWidget(currentGroupCard);
        currentGroupCard = nullptr;
        currentRows = nullptr;
    };

    for (const SnapCoveConfigItemSchema& schema : items)
    {
        const bool groupChanged = schema.group != currentGroup;
        const bool needCard = !currentGroupCard || (groupChanged && !schema.group.isEmpty());
        if (needCard)
        {
            finishGroup();
            currentGroup = schema.group;
            currentGroupTitle =
                schema.group.isEmpty()
                    ? QString()
                    : snapCoveText(QStringLiteral("settings.group.%1").arg(currentGroup),
                                   currentGroup);
            const bool showHeader = !schema.group.isEmpty();

            currentGroupCard = new QWidget(container);
            currentGroupCard->setProperty("snapCoveGroupCard", true);
            auto* cardLayout = new QVBoxLayout(currentGroupCard);
            cardLayout->setContentsMargins(14, 10, 14, 12);
            cardLayout->setSpacing(8);

            if (showHeader)
            {
                auto* header = new QWidget(currentGroupCard);
                header->setStyleSheet(QStringLiteral("background: transparent;"));
                auto* headerLayout = new QHBoxLayout(header);
                headerLayout->setContentsMargins(0, 0, 0, 0);
                headerLayout->setSpacing(7);
                auto* headerIcon = new QLabel(header);
                headerIcon->setObjectName(QStringLiteral("snapCoveGroupIcon"));
                headerIcon->setProperty("snapCoveIconName", snapCoveGroupIconName(currentGroup));
                headerIcon->setPixmap(snapCoveAnnotationIcon(snapCoveGroupIconName(currentGroup),
                                                             snapCoveUiThemeFor(palette()).muted,
                                                             20)
                                          .pixmap(20, 20));
                headerIcon->setFixedSize(20, 20);
                headerIcon->setAlignment(Qt::AlignCenter);
                headerLayout->addWidget(headerIcon);
                currentGroupLabel = new QLabel(currentGroupTitle, header);
                QFont groupFont = currentGroupLabel->font();
                groupFont.setBold(true);
                currentGroupLabel->setFont(groupFont);
                currentGroupLabel->setObjectName(QStringLiteral("snapCoveGroupTitle"));
                headerLayout->addWidget(currentGroupLabel);
                headerLayout->addStretch(1);
                cardLayout->addWidget(header);
            }
            else
            {
                currentGroupLabel = nullptr;
            }

            currentRows = new QGridLayout();
            currentRows->setHorizontalSpacing(18);
            currentRows->setVerticalSpacing(snapCoveSettingsRowSpacing);
            currentRows->setColumnStretch(0, 1);
            currentRows->setColumnStretch(1, 1);
            cardLayout->addLayout(currentRows);

            const bool translationGroup = currentGroup == QLatin1String("translateBYoudao") ||
                                          currentGroup == QLatin1String("translateCBaidu") ||
                                          currentGroup == QLatin1String("translateDCloud");
            if (translationGroup)
            {
                auto* footer = new QWidget(currentGroupCard);
                footer->setStyleSheet(QStringLiteral("background: transparent;"));
                footer->setProperty("snapCoveTestGroup", currentGroup);
                auto* footerLayout = new QHBoxLayout(footer);
                footerLayout->setContentsMargins(0, 4, 0, 0);
                footerLayout->setSpacing(10);
                auto* resultLabel = new QLabel(footer);
                resultLabel->setObjectName(QStringLiteral("snapCoveTestResult"));
                resultLabel->setProperty("snapCoveTestGroup", currentGroup);
                resultLabel->setWordWrap(true);
                resultLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
                resultLabel->hide();
                auto* testButton = new QPushButton(
                    snapCoveText(QStringLiteral("translate.config.test"), QStringLiteral("测试")),
                    footer);
                testButton->setProperty("snapCoveTestGroup", currentGroup);
                testButton->setCursor(Qt::PointingHandCursor);
                testButton->setAutoDefault(false);
                connect(testButton, &QPushButton::clicked, this,
                        [this, currentGroup, footer]
                        { snapCoveRunTranslationTest(currentGroup, footer); });
                footerLayout->addWidget(resultLabel, 1);
                footerLayout->addWidget(testButton, 0, Qt::AlignRight | Qt::AlignVCenter);
                cardLayout->addWidget(footer);
            }
        }

        if (!currentRows)
        {
            continue;
        }

        Binding binding;
        binding.schema = schema;
        binding.fieldWidget = snapCoveCreateEditor(
            schema, snapCoveConfig_ ? snapCoveConfig_->value(schema.key) : schema.defaultValue,
            &binding.read, &binding.write);

        const QString labelText = snapCoveText(schema.labelKey, schema.labelKey);
        auto* label = new QLabel(labelText, currentGroupCard);
        binding.rowWidget = label;

        const int rowIndex = currentRows->rowCount();
        currentRows->addWidget(label, rowIndex, 0);
        currentRows->addWidget(binding.fieldWidget, rowIndex, 1);
        if (binding.fieldWidget)
        {
            binding.fieldWidget->setMinimumHeight(snapCoveSettingsRowHeight);
        }
        bindings->append(std::move(binding));

        if (filter)
        {
            RowFilter row;
            row.label = label;
            row.field = binding.fieldWidget;
            row.groupLabel = currentGroupCard;
            row.searchText = QStringLiteral("%1 %2 %3 %4")
                                 .arg(labelText, schema.key, schema.labelKey, currentGroupTitle);
            filter->rows.append(row);
        }
    }
    {
        QComboBox* sourceCombo = nullptr;
        QComboBox* targetCombo = nullptr;
        for (const Binding& binding : *bindings)
        {
            if (binding.schema.key == QLatin1String(translateconfig::SourceLanguage))
            {
                sourceCombo = qobject_cast<QComboBox*>(binding.fieldWidget);
            }
            else if (binding.schema.key == QLatin1String(translateconfig::TargetLanguage))
            {
                targetCombo = qobject_cast<QComboBox*>(binding.fieldWidget);
            }
        }
        if (sourceCombo && targetCombo)
        {
            const auto syncTargetWithSource = [sourceCombo, targetCombo]()
            {
                const QString source = sourceCombo->currentData().toString();
                if (source == QStringLiteral("auto"))
                {
                    return;
                }
                const QString target = targetCombo->currentData().toString();
                if (target == QStringLiteral("auto") || target == source)
                {
                    const int index = targetCombo->findData(
                        snapCoveOppositeTranslateLanguage(source));
                    if (index >= 0)
                    {
                        targetCombo->setCurrentIndex(index);
                    }
                }
            };
            const auto syncSourceWithTarget = [sourceCombo, targetCombo]()
            {
                const QString target = targetCombo->currentData().toString();
                const QString source = sourceCombo->currentData().toString();
                if (target != QStringLiteral("auto") && source != QStringLiteral("auto") &&
                    source == target)
                {
                    const int index = sourceCombo->findData(
                        snapCoveOppositeTranslateLanguage(target));
                    if (index >= 0)
                    {
                        sourceCombo->setCurrentIndex(index);
                    }
                }
            };
            const QSignalBlocker sourceBlocker(sourceCombo);
            const QSignalBlocker targetBlocker(targetCombo);
            syncTargetWithSource();
            QObject::connect(sourceCombo, qOverload<int>(&QComboBox::currentIndexChanged),
                             sourceCombo,
                             [syncTargetWithSource](int) { syncTargetWithSource(); });
            QObject::connect(targetCombo, qOverload<int>(&QComboBox::currentIndexChanged),
                             targetCombo,
                             [syncSourceWithTarget](int) { syncSourceWithTarget(); });
        }
    }
    finishGroup();
    pageLayout->addStretch(1);

    auto* scroll = new QScrollArea();
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(container);
    return scroll;
}

QWidget* SnapCoveSettingsDialog::snapCoveCreateClipboardStatsPage()
{
    auto* container = new QWidget();
    container->setObjectName(QStringLiteral("clipboardStatsContent"));
    auto* root = new QVBoxLayout(container);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(12);

    const auto addCard = [this, container, root](const QString& titleKey, const QString& fallback,
                                                 QGridLayout** gridOut)
    {
        auto* card = new QWidget(container);
        card->setProperty("snapCoveGroupCard", true);
        auto* cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(14, 10, 14, 12);
        cardLayout->setSpacing(8);

        auto* header = new QWidget(card);
        header->setStyleSheet(QStringLiteral("background: transparent;"));
        auto* headerLayout = new QHBoxLayout(header);
        headerLayout->setContentsMargins(0, 0, 0, 0);
        headerLayout->setSpacing(7);
        auto* icon = new QLabel(header);
        icon->setObjectName(QStringLiteral("snapCoveGroupIcon"));
        icon->setProperty("snapCoveIconName", QStringLiteral("settingsClipboardStats"));
        icon->setPixmap(snapCoveAnnotationIcon(QStringLiteral("settingsClipboardStats"),
                                               snapCoveUiThemeFor(palette()).muted, 20)
                            .pixmap(20, 20));
        icon->setFixedSize(20, 20);
        icon->setAlignment(Qt::AlignCenter);
        headerLayout->addWidget(icon);
        auto* title = new QLabel(snapCoveText(titleKey, fallback), header);
        QFont titleFont = title->font();
        titleFont.setBold(true);
        title->setFont(titleFont);
        title->setObjectName(QStringLiteral("snapCoveGroupTitle"));
        headerLayout->addWidget(title);
        headerLayout->addStretch(1);
        cardLayout->addWidget(header);

        auto* grid = new QGridLayout();
        grid->setHorizontalSpacing(12);
        grid->setVerticalSpacing(8);
        grid->setColumnStretch(1, 1);
        grid->setColumnStretch(3, 1);
        cardLayout->addLayout(grid);
        root->addWidget(card);
        *gridOut = grid;
    };

    const auto addCaption = [](QGridLayout* grid, int row, int column, const QString& text)
    {
        auto* label = new QLabel(text);
        QFont font = label->font();
        font.setWeight(QFont::DemiBold);
        label->setFont(font);
        grid->addWidget(label, row, column);
    };

    const auto addValue = [](QGridLayout* grid, int row, int column, int columnSpan = 1)
    {
        auto* label = new QLabel(QStringLiteral("—"));
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        grid->addWidget(label, row, column, 1, columnSpan);
        return label;
    };

    const auto addDate =
        [](QGridLayout* grid, int row, int column, int columnSpan, const QString& objectName)
    {
        auto* edit = new QLineEdit();
        edit->setObjectName(objectName);
        edit->setReadOnly(true);
        edit->setMinimumWidth(210);
        edit->setText(QStringLiteral("—"));
        grid->addWidget(edit, row, column, 1, columnSpan);
        return edit;
    };

    QGridLayout* overallGrid = nullptr;
    addCard(QStringLiteral("settings.group.clipboardStatsOverall"), QStringLiteral("总体统计"),
            &overallGrid);
    addCaption(overallGrid, 0, 0,
               snapCoveText(QStringLiteral("clipboard.stats.overallSince"),
                            QStringLiteral("统计起始时间")));
    snapCoveStatsOverallSince_ =
        addDate(overallGrid, 0, 1, 3, QStringLiteral("clipboardStatsOverallSince"));
    addCaption(
        overallGrid, 1, 0,
        snapCoveText(QStringLiteral("clipboard.stats.overallCopies"), QStringLiteral("复制项目")));
    snapCoveStatsOverallCopies_ = addValue(overallGrid, 1, 1);
    snapCoveStatsOverallCopies_->setObjectName(QStringLiteral("clipboardStatsOverallCopies"));
    addCaption(
        overallGrid, 1, 2,
        snapCoveText(QStringLiteral("clipboard.stats.overallPastes"), QStringLiteral("粘贴项目")));
    snapCoveStatsOverallPastes_ = addValue(overallGrid, 1, 3);
    snapCoveStatsOverallPastes_->setObjectName(QStringLiteral("clipboardStatsOverallPastes"));

    QGridLayout* sessionGrid = nullptr;
    addCard(QStringLiteral("settings.group.clipboardStatsSession"), QStringLiteral("阶段统计"),
            &sessionGrid);
    addCaption(sessionGrid, 0, 0,
               snapCoveText(QStringLiteral("clipboard.stats.sessionSince"),
                            QStringLiteral("本次起始时间")));
    snapCoveStatsSessionSince_ =
        addDate(sessionGrid, 0, 1, 2, QStringLiteral("clipboardStatsSessionSince"));
    auto* resetSession = new QPushButton(
        snapCoveText(QStringLiteral("clipboard.stats.resetSession"), QStringLiteral("重置")));
    resetSession->setObjectName(QStringLiteral("clipboardStatsResetSession"));
    sessionGrid->addWidget(resetSession, 0, 3, Qt::AlignRight);
    addCaption(
        sessionGrid, 1, 0,
        snapCoveText(QStringLiteral("clipboard.stats.sessionCopies"), QStringLiteral("复制项目")));
    snapCoveStatsSessionCopies_ = addValue(sessionGrid, 1, 1);
    snapCoveStatsSessionCopies_->setObjectName(QStringLiteral("clipboardStatsSessionCopies"));
    addCaption(
        sessionGrid, 1, 2,
        snapCoveText(QStringLiteral("clipboard.stats.sessionPastes"), QStringLiteral("粘贴项目")));
    snapCoveStatsSessionPastes_ = addValue(sessionGrid, 1, 3);
    snapCoveStatsSessionPastes_->setObjectName(QStringLiteral("clipboardStatsSessionPastes"));

    QGridLayout* savedGrid = nullptr;
    addCard(QStringLiteral("settings.group.clipboardStatsSaved"), QStringLiteral("保存的复制"),
            &savedGrid);
    addCaption(savedGrid, 0, 0,
               snapCoveText(QStringLiteral("clipboard.stats.savedItems"),
                            QStringLiteral("保存的复制项目")));
    snapCoveStatsSavedItems_ = addValue(savedGrid, 0, 1);
    snapCoveStatsSavedItems_->setObjectName(QStringLiteral("clipboardStatsSavedItems"));
    auto* removeAll = new QPushButton(
        snapCoveText(QStringLiteral("clipboard.stats.removeAll"), QStringLiteral("全部移除")));
    removeAll->setObjectName(QStringLiteral("clipboardStatsRemoveAll"));
    savedGrid->addWidget(removeAll, 0, 2, 2, 1, Qt::AlignRight | Qt::AlignTop);
    addCaption(savedGrid, 1, 0,
               snapCoveText(QStringLiteral("clipboard.stats.savedData"),
                            QStringLiteral("保存的复制数据")));
    snapCoveStatsSavedData_ = addValue(savedGrid, 1, 1);
    snapCoveStatsSavedData_->setObjectName(QStringLiteral("clipboardStatsSavedData"));

    QGridLayout* infoGrid = nullptr;
    addCard(QStringLiteral("settings.group.clipboardStatsInfo"), QStringLiteral("运行信息"),
            &infoGrid);
    addCaption(
        infoGrid, 0, 0,
        snapCoveText(QStringLiteral("clipboard.stats.lastLaunch"), QStringLiteral("上次启动")));
    snapCoveStatsLastLaunch_ = addValue(infoGrid, 0, 1, 3);
    snapCoveStatsLastLaunch_->setObjectName(QStringLiteral("clipboardStatsLastLaunch"));
    addCaption(
        infoGrid, 1, 0,
        snapCoveText(QStringLiteral("clipboard.stats.databaseSize"), QStringLiteral("数据库大小")));
    snapCoveStatsDatabaseSize_ = addValue(infoGrid, 1, 1, 3);
    snapCoveStatsDatabaseSize_->setObjectName(QStringLiteral("clipboardStatsDatabaseSize"));
    addCaption(
        infoGrid, 2, 0,
        snapCoveText(QStringLiteral("clipboard.stats.sentClips"), QStringLiteral("发送剪贴项")));
    snapCoveStatsSentClips_ = addValue(infoGrid, 2, 1);
    snapCoveStatsSentClips_->setObjectName(QStringLiteral("clipboardStatsSentClips"));
    addCaption(infoGrid, 2, 2,
               snapCoveText(QStringLiteral("clipboard.stats.receivedClips"),
                            QStringLiteral("接收剪贴项")));
    snapCoveStatsReceivedClips_ = addValue(infoGrid, 2, 3);
    snapCoveStatsReceivedClips_->setObjectName(QStringLiteral("clipboardStatsReceivedClips"));
    auto* sinceLastLaunch = new QCheckBox(snapCoveText(
        QStringLiteral("clipboard.stats.sinceLastLaunch"), QStringLiteral("自上次启动")));
    sinceLastLaunch->setObjectName(QStringLiteral("clipboardStatsSinceLastLaunch"));
    sinceLastLaunch->setChecked(false);
    sinceLastLaunch->setEnabled(false);
    infoGrid->addWidget(sinceLastLaunch, 3, 0, 1, 4);
    auto* sinceLastLaunchHint = new QLabel(
        snapCoveText(QStringLiteral("clipboard.stats.sinceLastLaunchHint"),
                     QStringLiteral("局域网剪贴项同步当前未启用")),
        container);
    sinceLastLaunchHint->setObjectName(QStringLiteral("snapCoveAboutMuted"));
    sinceLastLaunchHint->setWordWrap(true);
    infoGrid->addWidget(sinceLastLaunchHint, 4, 0, 1, 4);

    snapCoveStatsError_ = new QLabel(container);
    snapCoveStatsError_->setWordWrap(true);
    snapCoveStatsError_->setVisible(false);
    root->addWidget(snapCoveStatsError_);
    root->addStretch(1);

    connect(resetSession, &QPushButton::clicked, this,
            [this]
            {
                if (!snapCoveClipboard_ || !snapCoveClipboard_->storage())
                {
                    return;
                }
                if (QMessageBox::question(
                        this,
                        snapCoveText(QStringLiteral("clipboard.stats.resetSessionTitle"),
                                     QStringLiteral("重置阶段统计")),
                        snapCoveText(QStringLiteral("clipboard.stats.resetSessionConfirm"),
                                     QStringLiteral("确定重置阶段统计吗？"))) != QMessageBox::Yes)
                {
                    return;
                }
                QString resetError;
                if (!snapCoveClipboard_->storage()->resetTripStats(&resetError) &&
                    !resetError.isEmpty())
                {
                    QMessageBox::warning(
                        this,
                        snapCoveText(QStringLiteral("clipboard.stats.resetSessionTitle"),
                                     QStringLiteral("重置阶段统计")),
                        resetError);
                    return;
                }
                snapCoveRefreshClipboardStats();
            });

    connect(removeAll, &QPushButton::clicked, this,
            [this]
            {
                if (!snapCoveClipboard_ || !snapCoveClipboard_->storage())
                {
                    return;
                }
                if (QMessageBox::question(
                        this,
                        snapCoveText(QStringLiteral("clipboard.stats.removeAllTitle"),
                                     QStringLiteral("全部移除")),
                        snapCoveText(
                            QStringLiteral("clipboard.stats.removeAllConfirm"),
                            QStringLiteral("确定移除全部已保存的剪贴项吗？此操作不可撤销。"))) !=
                    QMessageBox::Yes)
                {
                    return;
                }
                QString clearError;
                if (!snapCoveClipboard_->storage()->clearAll(&clearError) && !clearError.isEmpty())
                {
                    QMessageBox::warning(
                        this,
                        snapCoveText(QStringLiteral("clipboard.stats.removeAllTitle"),
                                     QStringLiteral("全部移除")),
                        clearError);
                    return;
                }
                snapCoveRefreshClipboardStats();
            });

    auto* scroll = new QScrollArea();
    scroll->setObjectName(QStringLiteral("clipboardStatsPage"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(container);
    snapCoveRefreshClipboardStats();
    return scroll;
}

void SnapCoveSettingsDialog::snapCoveRefreshClipboardStats()
{
    if (!snapCoveStatsOverallSince_)
    {
        return;
    }

    const auto setLabel = [](QLabel* label, const QString& text)
    {
        if (label)
        {
            label->setText(text);
        }
    };
    const auto formatDate = [](const QDateTime& value)
    {
        return value.isValid() ? value.toString(QStringLiteral("yyyy/M/d H:mm:ss"))
                               : QStringLiteral("—");
    };

    if (!snapCoveClipboard_ || !snapCoveClipboard_->storage())
    {
        snapCoveStatsOverallSince_->setText(QStringLiteral("—"));
        snapCoveStatsSessionSince_->setText(QStringLiteral("—"));
        setLabel(snapCoveStatsOverallCopies_, QStringLiteral("0"));
        setLabel(snapCoveStatsOverallPastes_, QStringLiteral("0"));
        setLabel(snapCoveStatsSessionCopies_, QStringLiteral("0"));
        setLabel(snapCoveStatsSessionPastes_, QStringLiteral("0"));
        setLabel(snapCoveStatsSavedItems_, QStringLiteral("0"));
        setLabel(snapCoveStatsSavedData_, snapCoveFormatBytes(0));
        setLabel(snapCoveStatsLastLaunch_, QStringLiteral("—"));
        setLabel(snapCoveStatsDatabaseSize_, snapCoveFormatBytes(0));
        setLabel(snapCoveStatsSentClips_, QStringLiteral("0"));
        setLabel(snapCoveStatsReceivedClips_, QStringLiteral("0"));
        if (snapCoveStatsError_)
        {
            snapCoveStatsError_->setText(snapCoveText(QStringLiteral("clipboard.stats.unavailable"),
                                                      QStringLiteral("剪切板统计不可用")));
            snapCoveStatsError_->setVisible(true);
        }
        return;
    }

    QString error;
    const SnapCoveClipboardStats stats = snapCoveClipboard_->storage()->stats(&error);
    snapCoveStatsOverallSince_->setText(formatDate(stats.totalSince));
    snapCoveStatsSessionSince_->setText(formatDate(stats.tripSince));
    setLabel(snapCoveStatsOverallCopies_, QString::number(stats.totalCopies));
    setLabel(snapCoveStatsOverallPastes_, QString::number(stats.totalPastes));
    setLabel(snapCoveStatsSessionCopies_, QString::number(stats.tripCopies));
    setLabel(snapCoveStatsSessionPastes_, QString::number(stats.tripPastes));
    setLabel(snapCoveStatsSavedItems_, QString::number(stats.itemCount));
    setLabel(snapCoveStatsSavedData_, snapCoveFormatBytes(stats.dataBytes));

    QString launch = formatDate(stats.lastLaunchAt);
    if (stats.lastLaunchAt.isValid() && !stats.lastLaunchVersion.trimmed().isEmpty())
    {
        launch += QStringLiteral(" - %1").arg(stats.lastLaunchVersion.trimmed());
    }
    setLabel(snapCoveStatsLastLaunch_, launch);
    setLabel(snapCoveStatsDatabaseSize_, snapCoveFormatBytes(stats.databaseBytes));
    setLabel(snapCoveStatsSentClips_, QStringLiteral("0"));
    setLabel(snapCoveStatsReceivedClips_, QStringLiteral("0"));
    if (snapCoveStatsError_)
    {
        snapCoveStatsError_->setText(error);
        snapCoveStatsError_->setVisible(!error.isEmpty());
    }
}

QWidget* SnapCoveSettingsDialog::snapCoveCreateAboutPage()
{
    const SnapCoveUiTheme theme = snapCoveUiThemeFor(palette());
    const QColor accent = snapCoveAboutAccentColor(theme);
    const QColor ink = snapCoveAboutInkColor(theme);

    auto* page = new QWidget();
    page->setObjectName(QStringLiteral("snapCoveAboutPage"));
    page->setAttribute(Qt::WA_StyledBackground, true);
    auto* root = new QVBoxLayout(page);
    root->setContentsMargins(0, 0, 0, 6);
    root->setSpacing(0);

    // 头部：应用图标 + 标题 / 版本胶囊 / 标语
    auto* header = new QHBoxLayout();
    header->setSpacing(14);
    auto* iconLabel = new QLabel(page);
    iconLabel->setAlignment(Qt::AlignCenter);
    constexpr int logoSize = 72;
    const QPixmap appIcon = windowIcon().isNull() ? QPixmap() : windowIcon().pixmap(logoSize, logoSize);
    const QPixmap iconPixmap = snapCoveAboutIconPixmap(appIcon, accent, logoSize, theme.dark);
    iconLabel->setFixedSize(logoSize, logoSize);
    iconLabel->setPixmap(iconPixmap);
    header->addWidget(iconLabel, 0, Qt::AlignTop);

    auto* nameColumn = new QVBoxLayout();
    nameColumn->setContentsMargins(0, 5, 0, 0);
    nameColumn->setSpacing(2);
    auto* nameRow = new QHBoxLayout();
    nameRow->setSpacing(12);
    auto* title = new QLabel(QStringLiteral("SnapCove"), page);
    title->setObjectName(QStringLiteral("snapCoveAboutTitle"));
    title->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    nameRow->addWidget(title, 0, Qt::AlignVCenter);
    auto* versionPill = new QLabel(QStringLiteral("v%1").arg(snapCoveAboutVersionText()), page);
    versionPill->setObjectName(QStringLiteral("snapCoveAboutPill"));
    versionPill->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    nameRow->addWidget(versionPill, 0, Qt::AlignVCenter);
    nameRow->addStretch(1);
    nameColumn->addLayout(nameRow);
    auto* tagline = new QLabel(
        snapCoveText(QStringLiteral("settings.about.tagline"),
                     QStringLiteral("截图 · 标注 · 长截图 · 录屏 · 贴图 · 翻译 · 剪切板")),
        page);
    tagline->setObjectName(QStringLiteral("snapCoveAboutTagline"));
    nameColumn->addWidget(tagline);
    nameColumn->addStretch(1);
    header->addLayout(nameColumn, 1);
    root->addLayout(header);

    root->addSpacing(18);

    // 操作按钮行
    auto* actionRow = new QHBoxLayout();
    actionRow->setSpacing(8);
    const auto makeButton = [page](const QString& text, const QString& objectName)
    {
        auto* button = new QPushButton(text, page);
        button->setObjectName(objectName);
        button->setCursor(Qt::PointingHandCursor);
        button->setFixedHeight(32);
        return button;
    };

    auto* checkUpdate = makeButton(
        snapCoveText(QStringLiteral("settings.about.checkUpdate"), QStringLiteral("检查更新")),
        QStringLiteral("snapCoveAboutPrimaryButton"));

    auto* giteeButton = makeButton(
        snapCoveText(QStringLiteral("settings.about.gitee"), QStringLiteral("Gitee 主页")),
        QStringLiteral("snapCoveAboutGiteeButton"));
    giteeButton->setIcon(snapCoveAnnotationIcon(QStringLiteral("aboutGitee"), accent, 16));
    giteeButton->setIconSize(QSize(16, 16));

    auto* githubButton = makeButton(
        snapCoveText(QStringLiteral("settings.about.github"), QStringLiteral("GitHub 主页")),
        QStringLiteral("snapCoveAboutGithubButton"));
    githubButton->setIcon(snapCoveAnnotationIcon(QStringLiteral("aboutGithub"), accent, 16));
    githubButton->setIconSize(QSize(16, 16));

    auto* dataButton = makeButton(
        snapCoveText(QStringLiteral("settings.about.openData"), QStringLiteral("打开数据目录")),
        QStringLiteral("snapCoveAboutOutlineButton"));
    dataButton->setProperty("snapCoveIconName", QStringLiteral("aboutFolder"));
    dataButton->setIcon(snapCoveAnnotationIcon(QStringLiteral("aboutFolder"), ink, 15));
    dataButton->setIconSize(QSize(15, 15));

    auto* exportButton = makeButton(
        snapCoveText(QStringLiteral("settings.about.exportLogs"), QStringLiteral("导出日志")),
        QStringLiteral("snapCoveAboutOutlineButton"));
    exportButton->setProperty("snapCoveIconName", QStringLiteral("aboutExportLog"));
    exportButton->setIcon(snapCoveAnnotationIcon(QStringLiteral("aboutExportLog"), ink, 15));
    exportButton->setIconSize(QSize(15, 15));

    actionRow->addWidget(checkUpdate);
    actionRow->addWidget(giteeButton);
    actionRow->addWidget(githubButton);
    actionRow->addWidget(dataButton);
    actionRow->addWidget(exportButton);
    actionRow->addStretch(1);
    root->addLayout(actionRow);

    root->addSpacing(26);

    // 功能亮点
    auto* sectionTitle = new QLabel(
        snapCoveText(QStringLiteral("settings.about.features"), QStringLiteral("功能亮点")), page);
    sectionTitle->setObjectName(QStringLiteral("snapCoveAboutSectionTitle"));
    root->addWidget(sectionTitle);

    root->addSpacing(10);

    struct FeatureItem
    {
        QString icon;
        QString titleKey;
        QString titleFallback;
        QString descKey;
        QString descFallback;
    };
    const QVector<FeatureItem> features = {
        {QStringLiteral("aboutRegion"),
         QStringLiteral("settings.about.feature.region.title"), QStringLiteral("区域截图"),
         QStringLiteral("settings.about.feature.region.desc"), QStringLiteral("框选任意区域")},
        {QStringLiteral("aboutLongShot"),
         QStringLiteral("settings.about.feature.longshot.title"), QStringLiteral("长截图"),
         QStringLiteral("settings.about.feature.longshot.desc"), QStringLiteral("滚动拼接长图")},
        {QStringLiteral("aboutRecord"),
         QStringLiteral("settings.about.feature.record.title"), QStringLiteral("录屏"),
         QStringLiteral("settings.about.feature.record.desc"), QStringLiteral("多轨视频录制")},
        {QStringLiteral("aboutAnnotate"),
         QStringLiteral("settings.about.feature.annotate.title"), QStringLiteral("标注编辑"),
         QStringLiteral("settings.about.feature.annotate.desc"), QStringLiteral("画笔箭头文字")},
        {QStringLiteral("aboutOcr"),
         QStringLiteral("settings.about.feature.ocr.title"), QStringLiteral("贴图 OCR"),
         QStringLiteral("settings.about.feature.ocr.desc"), QStringLiteral("一键文字识别")},
        {QStringLiteral("aboutClipboard"),
         QStringLiteral("settings.about.feature.clipboard.title"), QStringLiteral("剪切板历史"),
         QStringLiteral("settings.about.feature.clipboard.desc"), QStringLiteral("图文历史回溯")},
        {QStringLiteral("aboutShotTranslate"),
         QStringLiteral("settings.about.feature.shotTranslate.title"), QStringLiteral("截图翻译"),
         QStringLiteral("settings.about.feature.shotTranslate.desc"), QStringLiteral("截图一键翻译")},
        {QStringLiteral("aboutTextTranslate"),
         QStringLiteral("settings.about.feature.textTranslate.title"), QStringLiteral("文本翻译"),
         QStringLiteral("settings.about.feature.textTranslate.desc"), QStringLiteral("双栏文本互译")}};

    auto* grid = new QGridLayout();
    grid->setContentsMargins(0, 0, 0, 0);
    grid->setHorizontalSpacing(10);
    grid->setVerticalSpacing(12);
    for (int index = 0; index < features.size(); ++index)
    {
        const FeatureItem& feature = features.at(index);
        auto* card = new QWidget(page);
        card->setObjectName(QStringLiteral("snapCoveAboutFeatureCard"));
        card->setAttribute(Qt::WA_StyledBackground, true);
        card->setFixedHeight(100);
        card->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        auto* cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(14, 12, 14, 12);
        cardLayout->setSpacing(0);

        auto* icon = new QLabel(card);
        icon->setObjectName(QStringLiteral("snapCoveAboutFeatureIcon"));
        icon->setProperty("snapCoveIconName", feature.icon);
        icon->setProperty("snapCoveIconSize", 22);
        icon->setFixedSize(22, 22);
        icon->setPixmap(snapCoveAnnotationIcon(feature.icon, accent, 22).pixmap(22, 22));
        cardLayout->addWidget(icon, 0, Qt::AlignLeft);

        cardLayout->addSpacing(10);

        auto* cardTitle = new QLabel(snapCoveText(feature.titleKey, feature.titleFallback), card);
        cardTitle->setObjectName(QStringLiteral("snapCoveAboutFeatureTitle"));
        cardLayout->addWidget(cardTitle);

        cardLayout->addSpacing(3);

        auto* cardDesc = new QLabel(snapCoveText(feature.descKey, feature.descFallback), card);
        cardDesc->setObjectName(QStringLiteral("snapCoveAboutFeatureDesc"));
        cardLayout->addWidget(cardDesc);
        cardLayout->addStretch(1);

        grid->addWidget(card, index / 4, index % 4);
    }
    for (int column = 0; column < 4; ++column)
    {
        grid->setColumnStretch(column, 1);
    }
    root->addLayout(grid);

    root->addStretch(1);

    const auto showLicenses = [this](int tabIndex)
    {
        const auto readResource = [this](const QString& path)
        {
            QFile file(path);
            if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
            {
                return snapCoveText(QStringLiteral("settings.about.licenseMissing"),
                                    QStringLiteral("许可证文本缺失。"));
            }
            return QString::fromUtf8(file.readAll());
        };

        auto* dialog = new QDialog(this);
        dialog->setWindowTitle(
            snapCoveText(QStringLiteral("settings.about.licenses"), QStringLiteral("开源许可")));
        dialog->resize(760, 600);
        auto* layout = new QVBoxLayout(dialog);
        layout->setContentsMargins(16, 16, 16, 12);
        layout->setSpacing(10);
        auto* intro = new QLabel(
            snapCoveText(QStringLiteral("settings.about.licenseIntro"),
                         QStringLiteral("SnapCove 以 Apache License 2.0 发布，"
                                        "Copyright © 2026 luckykoi。\n"
                                        "Qt %1 以 LGPL-3.0 动态链接；"
                                        "Qt 及其相关商标归 The Qt Company Ltd. 所有。"))
                .arg(QString::fromLatin1(qVersion())),
            dialog);
        intro->setWordWrap(true);
        layout->addWidget(intro);
        auto* tabs = new QTabWidget(dialog);
        const auto addTab = [tabs](const QString& title, const QString& body)
        {
            auto* view = new QPlainTextEdit(tabs);
            view->setReadOnly(true);
            view->setPlainText(body);
            tabs->addTab(view, title);
        };
        addTab(QStringLiteral("Apache-2.0"),
               readResource(QStringLiteral(":/snapcove/licenses/Apache-2.0.txt")));
        addTab(QStringLiteral("LGPL-3.0"),
               readResource(QStringLiteral(":/snapcove/licenses/LGPL-3.0.txt")));
        addTab(snapCoveText(QStringLiteral("settings.about.components"),
                            QStringLiteral("第三方组件")),
               QStringLiteral("OpenCV 4.14.0 — Apache-2.0\n"
                              "FFmpeg 7.1 — LGPL-2.1+\n"
                              "ONNX Runtime 1.24.4 — MIT\n"
                              "RapidOCR — Apache-2.0"));
        tabs->setCurrentIndex(qBound(0, tabIndex, tabs->count() - 1));
        layout->addWidget(tabs, 1);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, dialog);
        layout->addWidget(buttons);
        connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->open();
    };

    // 页脚
    auto* divider = new QFrame(page);
    divider->setObjectName(QStringLiteral("snapCoveAboutDivider"));
    divider->setFixedHeight(1);
    root->addWidget(divider);
    root->addSpacing(10);

    const QString versionLabel =
        snapCoveText(QStringLiteral("settings.about.versionLabel"), QStringLiteral("版本"));
    const QString authorLabel =
        snapCoveText(QStringLiteral("settings.about.author"), QStringLiteral("作者"));
    const QString licensesLabel =
        snapCoveText(QStringLiteral("settings.about.licenses"), QStringLiteral("开源许可"));
    const QString footerHtml =
        QStringLiteral("%1 %2 · %3 luckykoi · "
                       "<a href=\"apache\">%4 Apache-2.0</a> · "
                       "<a href=\"qt\">Qt %5 / C++20</a>")
            .arg(versionLabel.toHtmlEscaped(), snapCoveAboutVersionText().toHtmlEscaped(),
                 authorLabel.toHtmlEscaped(), licensesLabel.toHtmlEscaped(),
                 QString::fromLatin1(qVersion()).toHtmlEscaped());
    auto* footerLine = new QLabel(footerHtml, page);
    footerLine->setObjectName(QStringLiteral("snapCoveAboutFooter"));
    footerLine->setTextFormat(Qt::RichText);
    footerLine->setTextInteractionFlags(Qt::LinksAccessibleByMouse);
    footerLine->setWordWrap(true);
    {
        QPalette footerPalette = footerLine->palette();
        footerPalette.setColor(QPalette::Link, accent);
        footerPalette.setColor(QPalette::LinkVisited, accent);
        footerLine->setPalette(footerPalette);
    }
    connect(footerLine, &QLabel::linkActivated, this,
            [showLicenses](const QString& link)
            {
                showLicenses(link == QLatin1String("qt") ? 1 : 0);
            });
    root->addWidget(footerLine);
    root->addSpacing(4);
    auto* copyright = new QLabel(
        snapCoveText(QStringLiteral("settings.about.copyrightLine"),
                     QStringLiteral("Copyright © 2026 luckykoi")),
        page);
    copyright->setObjectName(QStringLiteral("snapCoveAboutCopyright"));
    root->addWidget(copyright);

    connect(checkUpdate, &QPushButton::clicked, this,
            []
            {
                QDesktopServices::openUrl(
                    QUrl(QStringLiteral("https://gitee.com/snapcove/SnapCove/releases")));
            });
    connect(giteeButton, &QPushButton::clicked, this,
            []
            {
                QDesktopServices::openUrl(QUrl(QStringLiteral("https://gitee.com/snapcove")));
            });
    connect(githubButton, &QPushButton::clicked, this,
            []
            {
                QDesktopServices::openUrl(
                    QUrl(QStringLiteral("https://github.com/toluckykoi/SnapCove")));
            });
    connect(dataButton, &QPushButton::clicked, this,
            [] { QDesktopServices::openUrl(QUrl::fromLocalFile(SnapCoveAppPaths::dataDir())); });
    connect(exportButton, &QPushButton::clicked, this,
            [this, page] { snapCoveExportDiagnostics(page); });

    auto* scroll = new QScrollArea();
    scroll->setObjectName(QStringLiteral("snapCoveAboutScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    scroll->setWidget(page);
    return scroll;
}

void SnapCoveSettingsDialog::snapCoveExportDiagnostics(QWidget* parent)
{
    QJsonObject extra;
    extra.insert(QStringLiteral("source"), QStringLiteral("settings"));
    QString reportPath;
    QString error;
    if (!SnapCoveDiagnostics::writeReport(SnapCoveAppPaths::logDir(),
                                          QCoreApplication::applicationVersion(), extra,
                                          &reportPath, &error))
    {
        QMessageBox::warning(parent,
                             snapCoveText(QStringLiteral("settings.about.diagnosticsFailed"),
                                          QStringLiteral("导出诊断失败")),
                             error);
        return;
    }
    QMessageBox::information(parent,
                             snapCoveText(QStringLiteral("settings.about.diagnosticsTitle"),
                                          QStringLiteral("诊断信息已导出")),
                             reportPath);
}

void SnapCoveSettingsDialog::snapCoveRunTranslationTest(const QString& group, QWidget* footer)
{
    if (!snapCoveConfig_ || !footer)
    {
        return;
    }

    QHash<QString, QVariant> overrides;
    for (const Binding& binding : snapCoveBindings_)
    {
        if (binding.schema.page == QLatin1String("translation") && binding.read)
        {
            overrides.insert(binding.schema.key, binding.read());
        }
    }
    QString providerKey = QStringLiteral("youdao");
    if (group == QLatin1String("translateCBaidu"))
    {
        providerKey = QStringLiteral("baidu");
    }
    else if (group == QLatin1String("translateDCloud"))
    {
        providerKey = QStringLiteral("selfHosted");
    }
    overrides.insert(QString::fromLatin1(translateconfig::Provider), providerKey);

    if (!snapCoveTestBridge_)
    {
        snapCoveTestBridge_ = new SnapCoveSettingsTestBridge(snapCoveConfig_);
    }
    snapCoveTestBridge_->snapCoveSetOverrides(overrides);

    if (snapCoveTestService_)
    {
        snapCoveTestRequestId_.clear();
        snapCoveTestService_->snapCoveCancelAll();
    }
    if (snapCoveTestFooter_ && snapCoveTestFooter_ != footer)
    {
        snapCoveShowTestResult(snapCoveTestFooter_, QString(), QString());
    }

    if (!snapCoveTestService_)
    {
        snapCoveTestService_ = new SnapCoveTranslateService(snapCoveTestBridge_, this);
        connect(snapCoveTestService_, &SnapCoveTranslateService::snapCoveFinished, this,
                [this](const SnapCoveTranslateResult& result)
                {
                    if (snapCoveTestRequestId_.isEmpty() ||
                        result.requestId != snapCoveTestRequestId_)
                    {
                        return;
                    }
                    snapCoveTestRequestId_.clear();
                    QWidget* footerWidget = snapCoveTestFooter_;
                    if (!footerWidget)
                    {
                        return;
                    }
                    if (result.ok)
                    {
                        QString summary = result.translatedText.trimmed();
                        summary.replace(QLatin1Char('\n'), QLatin1Char(' '));
                        if (summary.size() > 60)
                        {
                            summary = summary.left(60) + QStringLiteral("…");
                        }
                        QString message =
                            snapCoveText(QStringLiteral("translate.config.testSuccess"),
                                         QStringLiteral("测试成功"));
                        if (!summary.isEmpty())
                        {
                            message += QStringLiteral("：") + summary;
                        }
                        message += QStringLiteral("（%1 ms）").arg(result.elapsedMs);
                        snapCoveShowTestResult(footerWidget, QStringLiteral("ok"), message);
                    }
                    else
                    {
                        snapCoveShowTestResult(
                            footerWidget, QStringLiteral("fail"),
                            snapCoveText(QStringLiteral("translate.config.testFailed"),
                                         QStringLiteral("测试失败")) +
                                QStringLiteral("：") + result.error);
                    }
                });
    }

    snapCoveTestRequestId_.clear();
    snapCoveTestFooter_ = footer;
    snapCoveShowTestResult(footer, QString(),
                           snapCoveText(QStringLiteral("translate.config.testRunning"),
                                        QStringLiteral("测试中…")));

    SnapCoveTranslateRequest request;
    request.requestId = QUuid::createUuid().toString(QUuid::WithoutBraces);
    request.text = QStringLiteral("Hello");
    request.sourceLanguage = QStringLiteral("auto");
    const QString targetLanguage =
        overrides.value(QString::fromLatin1(translateconfig::TargetLanguage))
            .toString()
            .trimmed();
    request.targetLanguage =
        targetLanguage.isEmpty() ? QStringLiteral("zh-CN") : targetLanguage;

    snapCoveTestRequestId_ = request.requestId;
    snapCoveTestService_->snapCoveRequestText(request);
}

void SnapCoveSettingsDialog::snapCoveShowTestResult(QWidget* footer, const QString& state,
                                                    const QString& text)
{
    if (!footer)
    {
        return;
    }
    auto* label = footer->findChild<QLabel*>(QStringLiteral("snapCoveTestResult"));
    if (!label)
    {
        return;
    }
    label->setProperty("snapCoveTestState", state);
    label->setText(text);
    label->setVisible(!text.isEmpty());
    snapCoveRefreshTestResultStyles();
}

void SnapCoveSettingsDialog::snapCoveRefreshTestResultStyles()
{
    const SnapCoveUiTheme theme = snapCoveUiThemeFor(palette());
    QColor success = theme.dark ? QColor(0x4a, 0xde, 0x80) : QColor(0x16, 0xa3, 0x4a);
    QColor failure = theme.dark ? QColor(0xf8, 0x71, 0x71) : QColor(0xdc, 0x26, 0x26);
    for (QLabel* label : findChildren<QLabel*>(QStringLiteral("snapCoveTestResult")))
    {
        const QString state = label->property("snapCoveTestState").toString();
        QColor color = theme.muted;
        if (state == QLatin1String("ok"))
        {
            color = success;
        }
        else if (state == QLatin1String("fail"))
        {
            color = failure;
        }
        label->setStyleSheet(QStringLiteral("color: %1; background: transparent; font-size: 9pt;")
                                 .arg(color.name()));
    }
}

QWidget* SnapCoveSettingsDialog::snapCoveCreateEditor(const SnapCoveConfigItemSchema& schema,
                                                      const QVariant& value,
                                                      std::function<QVariant()>* read,
                                                      std::function<void(const QVariant&)>* write)
{
    switch (schema.type)
    {
    case SnapCoveConfigType::Bool:
    {
        auto* checkBox = new QCheckBox();
        checkBox->setChecked(value.toBool());
        *read = [checkBox] { return QVariant(checkBox->isChecked()); };
        *write = [checkBox](const QVariant& newValue) { checkBox->setChecked(newValue.toBool()); };
        return checkBox;
    }
    case SnapCoveConfigType::Int:
    {
        const int minimum = schema.constraints.value(QStringLiteral("min"), 0).toInt();
        const int maximum = schema.constraints.value(QStringLiteral("max"), 100).toInt();
        auto* slider = new SnapCoveSettingsSlider();
        slider->setRange(minimum, maximum);
        slider->setValue(value.toInt());
        slider->setMinimumWidth(220);
        slider->setMinimumHeight(snapCoveSettingsRowHeight);
        auto* spinBox = new QSpinBox();
        spinBox->setRange(minimum, maximum);
        spinBox->setValue(value.toInt());
        spinBox->setFixedWidth(76);
        spinBox->setAlignment(Qt::AlignCenter);
        QObject::connect(slider, &QSlider::valueChanged, spinBox, &QSpinBox::setValue);
        QObject::connect(spinBox, qOverload<int>(&QSpinBox::valueChanged), slider,
                         &QSlider::setValue);
        *read = [spinBox] { return QVariant(spinBox->value()); };
        *write = [spinBox](const QVariant& newValue) { spinBox->setValue(newValue.toInt()); };
        auto* container = new QWidget();
        container->setStyleSheet(QStringLiteral("background: transparent;"));
        auto* layout = new QHBoxLayout(container);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(10);
        layout->addWidget(slider, 1);
        layout->addWidget(spinBox, 0, Qt::AlignRight | Qt::AlignVCenter);
        return container;
    }
    case SnapCoveConfigType::Double:
    {
        auto* spinBox = new QDoubleSpinBox();
        spinBox->setDecimals(2);
        spinBox->setRange(schema.constraints.value(QStringLiteral("min"), -1000000.0).toDouble(),
                          schema.constraints.value(QStringLiteral("max"), 1000000.0).toDouble());
        spinBox->setValue(value.toDouble());
        *read = [spinBox] { return QVariant(spinBox->value()); };
        *write = [spinBox](const QVariant& newValue) { spinBox->setValue(newValue.toDouble()); };
        return spinBox;
    }
    case SnapCoveConfigType::Enum:
    {
        auto* comboBox = new SnapCoveSettingsComboBox();
        const QStringList options =
            schema.constraints.value(QStringLiteral("options")).toStringList();
        for (const QString& option : options)
        {
            comboBox->addItem(
                snapCoveText(QStringLiteral("settings.option.%1").arg(option), option), option);
        }
        const QString storedValue = value.toString();
        const int index = comboBox->findData(storedValue);
        if (index >= 0)
        {
            comboBox->setCurrentIndex(index);
        }
        else
        {
            comboBox->setCurrentIndex(-1);
        }
        *read = [comboBox, storedValue]
        {
            const QVariant current = comboBox->currentData();
            return current.isValid() ? current : QVariant(storedValue);
        };
        *write = [comboBox](const QVariant& newValue)
        {
            const int newIndex = comboBox->findData(newValue.toString());
            if (newIndex >= 0)
            {
                comboBox->setCurrentIndex(newIndex);
            }
        };
        return comboBox;
    }
    case SnapCoveConfigType::Color:
    {
        auto* button = new QPushButton();
        const QString colorName = value.toString();
        button->setText(colorName);
        button->setProperty("snapCoveColor", colorName);
        button->setStyleSheet(
            QStringLiteral("QPushButton { text-align: left; padding-left: 8px; }"));
        connect(button, &QPushButton::clicked, this,
                [this, button]
                {
                    const QColor initial(button->property("snapCoveColor").toString());
                    const QColor color =
                        QColorDialog::getColor(initial.isValid() ? initial : Qt::black, button,
                                               snapCoveText(QStringLiteral("settings.chooseColor"),
                                                            QStringLiteral("选择颜色")));
                    if (color.isValid())
                    {
                        const QString name = color.name(QColor::HexArgb);
                        button->setText(name);
                        button->setProperty("snapCoveColor", name);
                    }
                });
        *read = [button] { return button->property("snapCoveColor"); };
        *write = [button](const QVariant& newValue)
        {
            button->setText(newValue.toString());
            button->setProperty("snapCoveColor", newValue.toString());
        };
        return button;
    }
    case SnapCoveConfigType::Font:
    {
        auto* fontBox = new SnapCovePopupFontComboBox();
        fontBox->setProperty("snapCoveDrawArrow", true);
        fontBox->setCurrentFont(QFont(value.toString()));
        *read = [fontBox] { return QVariant(fontBox->currentFont().family()); };
        *write = [fontBox](const QVariant& newValue)
        { fontBox->setCurrentFont(QFont(newValue.toString())); };
        return fontBox;
    }
    case SnapCoveConfigType::KeySequence:
    {
        auto* edit = new QKeySequenceEdit(
            QKeySequence::fromString(value.toString(), QKeySequence::PortableText));
        edit->setMaximumSequenceLength(1);
        edit->setClearButtonEnabled(true);
        if (auto* lineEdit = edit->findChild<QLineEdit*>())
        {
            lineEdit->setPlaceholderText(snapCoveText(QStringLiteral("settings.hotkeyPlaceholder"),
                                                      QStringLiteral("按下快捷键")));
        }
        *read = [edit]
        { return QVariant(edit->keySequence().toString(QKeySequence::PortableText)); };
        *write = [edit](const QVariant& newValue)
        {
            edit->setKeySequence(
                QKeySequence::fromString(newValue.toString(), QKeySequence::PortableText));
        };
        return edit;
    }
    case SnapCoveConfigType::Path:
    {
        auto* container = new QWidget();
        container->setStyleSheet(QStringLiteral("background: transparent;"));
        auto* layout = new QHBoxLayout(container);
        layout->setContentsMargins(0, 0, 0, 0);
        auto* edit = new QLineEdit(value.toString());
        auto* browse = new QPushButton(
            snapCoveText(QStringLiteral("settings.browse"), QStringLiteral("浏览…")));
        layout->addWidget(edit, 1);
        layout->addWidget(browse);
        connect(browse, &QPushButton::clicked, this,
                [this, edit]
                {
                    const QString directory = QFileDialog::getExistingDirectory(
                        edit,
                        snapCoveText(QStringLiteral("settings.chooseDirectory"),
                                     QStringLiteral("选择目录")),
                        edit->text());
                    if (!directory.isEmpty())
                    {
                        edit->setText(directory);
                    }
                });
        *read = [edit] { return QVariant(edit->text()); };
        *write = [edit](const QVariant& newValue) { edit->setText(newValue.toString()); };
        return container;
    }
    case SnapCoveConfigType::StringList:
    {
        auto* edit = new QPlainTextEdit();
        edit->setFixedHeight(84);
        edit->setPlainText(value.toStringList().join(QLatin1Char('\n')));
        *read = [edit]
        { return QVariant(edit->toPlainText().split(QLatin1Char('\n'), Qt::SkipEmptyParts)); };
        *write = [edit](const QVariant& newValue)
        { edit->setPlainText(newValue.toStringList().join(QLatin1Char('\n'))); };
        return edit;
    }
    case SnapCoveConfigType::String:
    default:
    {
        if (schema.widget == QStringLiteral("password") ||
            schema.constraints.value(QStringLiteral("secret")).toBool())
        {
            auto* container = new QWidget();
            container->setStyleSheet(QStringLiteral("background: transparent;"));
            auto* layout = new QHBoxLayout(container);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(6);
            auto* edit = new QLineEdit(value.toString());
            edit->setObjectName(QStringLiteral("snapCoveSecretEdit"));
            edit->setEchoMode(QLineEdit::Password);
            edit->setPlaceholderText(
                snapCoveText(QStringLiteral("settings.secretPlaceholder"),
                             QStringLiteral("未配置")));
            auto* reveal = new QPushButton(
                snapCoveText(QStringLiteral("settings.show"), QStringLiteral("显示")));
            reveal->setAutoDefault(false);
            reveal->setCheckable(true);
            connect(reveal, &QPushButton::toggled, this,
                    [this, reveal, edit](bool shown)
                    {
                        edit->setEchoMode(shown ? QLineEdit::Normal : QLineEdit::Password);
                        reveal->setText(
                            snapCoveText(shown ? QStringLiteral("settings.hide")
                                               : QStringLiteral("settings.show"),
                                         shown ? QStringLiteral("隐藏")
                                               : QStringLiteral("显示")));
                    });
            layout->addWidget(edit, 1);
            layout->addWidget(reveal);
            *read = [edit] { return QVariant(edit->text()); };
            *write = [edit](const QVariant& newValue) { edit->setText(newValue.toString()); };
            return container;
        }
        auto* edit = new QLineEdit(value.toString());
        *read = [edit] { return QVariant(edit->text()); };
        *write = [edit](const QVariant& newValue) { edit->setText(newValue.toString()); };
        return edit;
    }
    }
}

QString SnapCoveSettingsDialog::snapCoveText(const QString& key, const QString& fallback) const
{
    return snapCoveTranslate(snapCoveTranslation_, key, fallback);
}

void SnapCoveSettingsDialog::snapCoveApplyTheme()
{
    if (snapCoveApplyingTheme_)
    {
        return;
    }
    snapCoveApplyingTheme_ = true;

    const SnapCoveUiTheme theme = snapCoveUiThemeFor(palette());
    setStyleSheet(snapCoveSettingsStyleSheet(theme));
    if (auto* okButton =
            findChild<QPushButton*>(QStringLiteral("snapCoveSettingsOkButton")))
    {
        okButton->setIcon(snapCoveAnnotationIcon(QStringLiteral("check"),
                                                 QColor(0xff, 0xff, 0xff), 16));
    }
    if (auto* cancelButton =
            findChild<QPushButton*>(QStringLiteral("snapCoveSettingsCancelButton")))
    {
        cancelButton->setIcon(
            snapCoveAnnotationIcon(QStringLiteral("close"), theme.muted, 14));
    }
    if (auto* closeButton =
            findChild<QPushButton*>(QStringLiteral("snapCoveSettingsCloseButton")))
    {
        closeButton->setIcon(snapCoveAnnotationIcon(QStringLiteral("close"), theme.muted, 14));
    }
    for (QSlider* slider : findChildren<QSlider*>())
    {
        if (auto* settingsSlider = dynamic_cast<SnapCoveSettingsSlider*>(slider))
        {
            settingsSlider->snapCoveSetTheme(theme);
        }
    }
    for (QComboBox* combo : findChildren<QComboBox*>())
    {
        if (auto* settingsCombo = dynamic_cast<SnapCoveSettingsComboBox*>(combo))
        {
            settingsCombo->snapCoveSetTheme(theme);
            continue;
        }
        if (auto* fontCombo = dynamic_cast<SnapCovePopupFontComboBox*>(combo))
        {
            fontCombo->setPopupTheme(theme);
        }
    }
    snapCoveRefreshIconButtons();
    snapCoveRefreshTestResultStyles();
    snapCoveApplyingTheme_ = false;
}

void SnapCoveSettingsDialog::snapCoveRefreshIconButtons()
{
    const SnapCoveUiTheme theme = snapCoveUiThemeFor(palette());
    const QColor aboutAccent = snapCoveAboutAccentColor(theme);
    const QColor aboutInk = snapCoveAboutInkColor(theme);
    for (PageFilter& page : snapCovePages_)
    {
        if (page.item)
        {
            page.item->setIcon(snapCovePageIcon(page.page, theme.icon, QColor(0xff, 0xff, 0xff)));
        }
        if (!page.widget)
        {
            continue;
        }
        for (QLabel* iconLabel : page.widget->findChildren<QLabel*>())
        {
            if (iconLabel->objectName() == QLatin1String("snapCoveAboutFeatureIcon"))
            {
                const QString iconKey = iconLabel->property("snapCoveIconName").toString();
                int iconSize = iconLabel->property("snapCoveIconSize").toInt();
                if (iconSize <= 0)
                {
                    iconSize = 22;
                }
                if (!iconKey.isEmpty())
                {
                    iconLabel->setPixmap(
                        snapCoveAnnotationIcon(iconKey, aboutAccent, iconSize)
                            .pixmap(iconSize, iconSize));
                }
                continue;
            }
            if (iconLabel->objectName() != QLatin1String("snapCoveGroupIcon"))
            {
                continue;
            }
            const QString iconKey = iconLabel->property("snapCoveIconName").toString();
            if (!iconKey.isEmpty())
            {
                iconLabel->setPixmap(
                    snapCoveAnnotationIcon(iconKey, theme.muted, 20).pixmap(20, 20));
            }
        }
        for (QPushButton* button : page.widget->findChildren<QPushButton*>())
        {
            if (button->objectName() == QLatin1String("snapCoveAboutGiteeButton"))
            {
                button->setIcon(snapCoveAnnotationIcon(QStringLiteral("aboutGitee"), aboutAccent, 16));
                button->setIconSize(QSize(16, 16));
            }
            else if (button->objectName() == QLatin1String("snapCoveAboutGithubButton"))
            {
                button->setIcon(snapCoveAnnotationIcon(QStringLiteral("aboutGithub"), aboutAccent, 16));
                button->setIconSize(QSize(16, 16));
            }
            else if (button->objectName() == QLatin1String("snapCoveAboutOutlineButton"))
            {
                const QString iconKey = button->property("snapCoveIconName").toString();
                if (!iconKey.isEmpty())
                {
                    button->setIcon(snapCoveAnnotationIcon(iconKey, aboutInk, 15));
                    button->setIconSize(QSize(15, 15));
                }
            }
        }
    }
}

bool SnapCoveSettingsDialog::event(QEvent* event)
{
    switch (event->type())
    {
    case QEvent::PaletteChange:
    case QEvent::ApplicationPaletteChange:
        snapCoveApplyTheme();
        break;
    case QEvent::Show:
        QTimer::singleShot(0, this,
                           [this]
                           {
                               if (snapCoveSearchEdit_ && snapCoveSearchEdit_->hasFocus())
                               {
                                   setFocus(Qt::OtherFocusReason);
                               }
                           });
        break;
    default:
        break;
    }
    return QDialog::event(event);
}

bool SnapCoveSettingsDialog::eventFilter(QObject* watched, QEvent* event)
{
    if (watched && watched->objectName() == QLatin1String("snapCoveSettingsTitleBar"))
    {
        if (event->type() == QEvent::MouseButtonPress)
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() == Qt::LeftButton && snapCoveIsHosted())
            {
                snapCoveDragActive_ = true;
                snapCoveDragOffset_ =
                    mouse->globalPosition().toPoint() - snapCoveGlobalGeometry().topLeft();
                return true;
            }
        }
        else if (event->type() == QEvent::MouseMove && snapCoveDragActive_)
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->buttons() & Qt::LeftButton)
            {
                snapCoveSetGlobalGeometry(
                    QRect(mouse->globalPosition().toPoint() - snapCoveDragOffset_, size()));
                return true;
            }
        }
        else if (event->type() == QEvent::MouseButtonRelease && snapCoveDragActive_)
        {
            snapCoveDragActive_ = false;
            return true;
        }
    }
    return QDialog::eventFilter(watched, event);
}

void SnapCoveSettingsDialog::snapCoveResetCurrentPage()
{
    if (!snapCoveConfig_)
    {
        return;
    }
    const QListWidgetItem* currentItem = snapCovePageList_->currentItem();
    const int pageIndex = currentItem ? currentItem->data(Qt::UserRole).toInt() : -1;
    if (pageIndex < 0 || pageIndex >= snapCovePages_.size())
    {
        return;
    }
    const QString currentPage = snapCovePages_.at(pageIndex).page;

    for (Binding& binding : snapCoveBindings_)
    {
        if (binding.schema.page != currentPage || !binding.write)
        {
            continue;
        }
        binding.write(binding.schema.defaultValue);
    }
}

void SnapCoveSettingsDialog::snapCoveResetAll()
{
    for (Binding& binding : snapCoveBindings_)
    {
        if (binding.write)
        {
            binding.write(binding.schema.defaultValue);
        }
    }
}

void SnapCoveSettingsDialog::snapCoveApplySearch(const QString& text)
{
    const QString needle = text.trimmed();
    bool selectedVisible = false;

    for (PageFilter& page : snapCovePages_)
    {
        bool anyVisible = false;
        QVector<QWidget*> groupLabels;
        for (RowFilter& row : page.rows)
        {
            const bool match = needle.isEmpty() ||
                               row.searchText.contains(needle, Qt::CaseInsensitive) ||
                               page.searchText.contains(needle, Qt::CaseInsensitive);
            if (row.label)
            {
                row.label->setVisible(match);
            }
            if (row.field)
            {
                row.field->setVisible(match);
            }
            if (match && row.groupLabel && !groupLabels.contains(row.groupLabel))
            {
                groupLabels.append(row.groupLabel);
            }
            anyVisible = anyVisible || match;
        }
        for (RowFilter& row : page.rows)
        {
            if (row.groupLabel)
            {
                row.groupLabel->setVisible(groupLabels.contains(row.groupLabel));
            }
        }

        if (page.rows.isEmpty())
        {
            anyVisible = needle.isEmpty() || page.searchText.contains(needle, Qt::CaseInsensitive);
        }
        if (page.item)
        {
            page.item->setHidden(!anyVisible && !needle.isEmpty());
        }
        if (page.item && page.item == snapCovePageList_->currentItem() && anyVisible)
        {
            selectedVisible = true;
        }
    }

    if (snapCovePageSeparator_)
    {
        bool hasVisibleAbove = false;
        bool hasVisibleBelow = false;
        bool separatorSeen = false;
        for (int row = 0; row < snapCovePageList_->count(); ++row)
        {
            QListWidgetItem* item = snapCovePageList_->item(row);
            if (!item)
            {
                continue;
            }
            if (item == snapCovePageSeparator_)
            {
                separatorSeen = true;
                continue;
            }
            if (!item->isHidden())
            {
                if (separatorSeen)
                {
                    hasVisibleBelow = true;
                }
                else
                {
                    hasVisibleAbove = true;
                }
            }
        }
        snapCovePageSeparator_->setHidden(!needle.isEmpty() || !hasVisibleAbove ||
                                          !hasVisibleBelow);
    }

    if (!needle.isEmpty() && !selectedVisible)
    {
        for (const PageFilter& page : snapCovePages_)
        {
            if (page.item && !page.item->isHidden())
            {
                snapCovePageList_->setCurrentItem(page.item);
                break;
            }
        }
    }
}

}
