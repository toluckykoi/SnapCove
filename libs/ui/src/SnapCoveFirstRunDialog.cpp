// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 首次运行引导对话框实现

#include <snapcove/SnapCoveFirstRunDialog.h>

#include <snapcove/SnapCoveConfigServiceInterface.h>
#include <snapcove/SnapCoveTranslationInterface.h>
#include <snapcove/SnapCoveUiTheme.h>

#include <QDialogButtonBox>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QVBoxLayout>

namespace snapcove
{

SnapCoveFirstRunDialog::SnapCoveFirstRunDialog(SnapCoveConfigServiceInterface* config,
                                               SnapCoveTranslationInterface* translation,
                                               QWidget* parent)
    : QDialog(parent), snapCoveConfig_(config), snapCoveTranslation_(translation)
{
    setWindowTitle(
        snapCoveText(QStringLiteral("onboarding.title"), QStringLiteral("欢迎使用 SnapCove")));
    setMinimumWidth(560);
    setSizeGripEnabled(false);

    const SnapCoveUiTheme theme = snapCoveUiThemeFor(palette());
    const QString accent = theme.accent.name();
    const QString textColor = theme.text.name();
    const QString mutedColor = theme.muted.name();
    const QString borderColor = theme.border.name();
    const QString surfaceColor = theme.surface.name();

    setStyleSheet(QStringLiteral("QDialog { background: %1; }").arg(theme.background.name()));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(30, 26, 30, 24);
    root->setSpacing(16);

    auto* hero = new QHBoxLayout();
    hero->setSpacing(16);
    auto* logo = new QLabel(this);
    logo->setFixedSize(72, 72);
    logo->setAlignment(Qt::AlignCenter);
    const QPixmap logoPixmap(QStringLiteral(":/snapcove/icons/snapcove-256.png"));
    if (!logoPixmap.isNull())
    {
        logo->setPixmap(logoPixmap.scaled(68, 68, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    hero->addWidget(logo, 0, Qt::AlignTop);

    auto* heroText = new QVBoxLayout();
    heroText->setSpacing(4);
    auto* appName = new QLabel(QStringLiteral("SnapCove"), this);
    QFont appNameFont = appName->font();
    appNameFont.setPointSize(18);
    appNameFont.setBold(true);
    appName->setFont(appNameFont);
    appName->setStyleSheet(QStringLiteral("color: %1;").arg(textColor));
    heroText->addWidget(appName);

    auto* heading = new QLabel(
        snapCoveText(QStringLiteral("onboarding.heading"),
                     QStringLiteral("截图、标注、长截图、录屏、翻译，一站完成")),
        this);
    QFont headingFont = heading->font();
    headingFont.setPointSize(headingFont.pointSize() + 1);
    heading->setFont(headingFont);
    heading->setWordWrap(true);
    heading->setStyleSheet(QStringLiteral("color: %1;").arg(accent));
    heroText->addWidget(heading);
    hero->addLayout(heroText, 1);
    root->addLayout(hero);

    auto* intro =
        new QLabel(snapCoveText(QStringLiteral("onboarding.intro"),
                                QStringLiteral("SnapCove 常驻系统托盘，随时待命。按下区域截图快捷键框选后，"
                                               "可直接标注、取色、识别文字（OCR）或翻译；截图翻译、文本翻译、"
                                               "长截图、屏幕录制与历史回溯也都从托盘一键开始。"
                                               "右键可随时取消。")),
                   this);
    intro->setWordWrap(true);
    intro->setStyleSheet(QStringLiteral("color: %1;").arg(mutedColor));
    root->addWidget(intro);

    auto* shortcutCard = new QFrame(this);
    shortcutCard->setObjectName(QStringLiteral("firstRunShortcutCard"));
    shortcutCard->setStyleSheet(QStringLiteral("QFrame#firstRunShortcutCard { background: %1;"
                                               "  border: 1px solid %2; border-radius: 10px; }")
                                    .arg(surfaceColor, borderColor));
    auto* grid = new QGridLayout(shortcutCard);
    grid->setContentsMargins(18, 14, 18, 14);
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(10);
    grid->setColumnStretch(0, 1);

    const auto addShortcutRow = [&](int row, const QString& actionId, const QString& labelKey,
                                    const QString& defaultLabel, const QString& defaultSequence)
    {
        auto* action = new QLabel(snapCoveText(labelKey, defaultLabel), shortcutCard);
        action->setStyleSheet(QStringLiteral("color: %1;").arg(textColor));
        auto* key = new QLabel(snapCoveShortcut(actionId, defaultSequence), shortcutCard);
        key->setStyleSheet(QStringLiteral("background: %1; border: 1px solid %2; border-radius: 6px;"
                                          " padding: 2px 12px; font-weight: 600; color: %3;")
                               .arg(surfaceColor, borderColor, textColor));
        grid->addWidget(action, row, 0);
        grid->addWidget(key, row, 1, Qt::AlignRight);
    };

    addShortcutRow(0, QStringLiteral("snapcove.capture.region"),
                   QStringLiteral("screenshot.action.region"), QStringLiteral("区域截图"),
                   QStringLiteral("Ctrl+Alt+W"));
    addShortcutRow(1, QStringLiteral("snapcove.capture.fullscreen"),
                   QStringLiteral("screenshot.action.fullscreen"), QStringLiteral("截取全部屏幕"),
                   QStringLiteral("Ctrl+Alt+F"));
    addShortcutRow(2, QStringLiteral("snapcove.capture.currentScreen"),
                   QStringLiteral("screenshot.action.currentScreen"), QStringLiteral("截取当前屏幕"),
                   QStringLiteral("Ctrl+Alt+D"));
    addShortcutRow(3, QStringLiteral("snapcove.capture.longShot"),
                   QStringLiteral("screenshot.action.longShot"), QStringLiteral("长截图"),
                   QStringLiteral("Ctrl+Alt+L"));
    addShortcutRow(4, QStringLiteral("snapcove.capture.translate"),
                   QStringLiteral("screenshot.action.translate"), QStringLiteral("截图翻译"),
                   QStringLiteral("Ctrl+Alt+Y"));
    addShortcutRow(5, QStringLiteral("snapcove.translate.text"),
                   QStringLiteral("translate.action.text"), QStringLiteral("文本翻译"),
                   QStringLiteral("Ctrl+Alt+Q"));
    root->addWidget(shortcutCard);

    auto* tips =
        new QLabel(snapCoveText(QStringLiteral("onboarding.tips"),
                                QStringLiteral("提示：\n"
                                               "• 贴图窗口可框选识别出的文字直接复制，截图后可取色、用放大镜精确定位\n"
                                               "• 截图翻译框选即可识别并翻译，文本翻译可直接输入或粘贴文本；"
                                               "引擎、源/目标语言与场景可在「设置 → 翻译」中配置\n"
                                               "• 所有截图都会进入历史记录，可随时回看、重新编辑\n"
                                               "• 托盘单击、双击与中键动作可在「设置 → 通用」中配置；"
                                               "热键冲突可在「设置 → 快捷键」中修改")),
                   this);
    tips->setWordWrap(true);
    tips->setStyleSheet(QStringLiteral("color: %1;").arg(mutedColor));
    root->addWidget(tips);

    auto* buttons = new QDialogButtonBox(this);
    auto* settingsButton = buttons->addButton(
        snapCoveText(QStringLiteral("onboarding.openSettings"), QStringLiteral("打开设置")),
        QDialogButtonBox::ActionRole);
    settingsButton->setObjectName(QStringLiteral("firstRunSecondary"));
    settingsButton->setCursor(Qt::PointingHandCursor);
    settingsButton->setStyleSheet(
        QStringLiteral("QPushButton { background: transparent; color: %1; border: 1px solid %2;"
                       " border-radius: 8px; padding: 7px 16px; }"
                       "QPushButton:hover { background: %3; }")
            .arg(textColor, borderColor, theme.hover.name()));
    auto* startButton = buttons->addButton(
        snapCoveText(QStringLiteral("onboarding.start"), QStringLiteral("开始使用")),
        QDialogButtonBox::AcceptRole);
    startButton->setObjectName(QStringLiteral("firstRunPrimary"));
    startButton->setDefault(true);
    startButton->setCursor(Qt::PointingHandCursor);
    startButton->setStyleSheet(
        QStringLiteral("QPushButton { background: %1; color: white; font-weight: 600;"
                       " border: 1px solid %1; border-radius: 8px; padding: 7px 18px; }"
                       "QPushButton:hover { background: %2; border-color: %2; }")
            .arg(accent, theme.accent.lighter(115).name()));
    root->addWidget(buttons);

    connect(settingsButton, &QPushButton::clicked, this,
            [this]
            {
                emit snapCoveOpenSettingsRequested();
                accept();
            });
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    resize(sizeHint());
}

QString SnapCoveFirstRunDialog::snapCoveText(const QString& key, const QString& fallback) const
{
    return snapCoveTranslate(snapCoveTranslation_, key, fallback);
}

QString SnapCoveFirstRunDialog::snapCoveShortcut(const QString& actionId,
                                                 const QString& defaultSequence) const
{
    QString sequenceText =
        snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.shortcuts.%1").arg(actionId),
                            defaultSequence)
            .toString();
    if (sequenceText.isEmpty())
    {
        return snapCoveText(QStringLiteral("onboarding.unbound"), QStringLiteral("未设置"));
    }
    return QKeySequence::fromString(sequenceText, QKeySequence::PortableText)
        .toString(QKeySequence::NativeText);
}

}
