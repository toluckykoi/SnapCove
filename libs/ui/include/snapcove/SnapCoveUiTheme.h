// @Author      ：幸运锦鲤
// @Time        : 2026-11-22
// @version     : C++
// @Update time : 2026-12-23
// @Description : UI 主题配色结构

#pragma once

#include <QColor>
#include <QPalette>

namespace snapcove
{

struct SnapCoveUiTheme
{
    bool dark = true;
    QColor background;
    QColor surface;
    QColor border;
    QColor hover;
    QColor pressed;
    QColor checked;
    QColor accent;
    QColor icon;
    QColor muted;
    QColor separator;
    QColor text;
};

inline bool snapCoveIsDarkPalette(const QPalette& palette)
{
    return palette.color(QPalette::Window).lightness() < 128;
}

inline SnapCoveUiTheme snapCoveUiThemeFor(const QPalette& palette)
{
    SnapCoveUiTheme theme;
    theme.dark = snapCoveIsDarkPalette(palette);
    if (theme.dark)
    {
        theme.background = QColor(0x16, 0x18, 0x1d);
        theme.surface = QColor(0x1e, 0x21, 0x27);
        theme.border = QColor(0x2f, 0x33, 0x3b);
        theme.hover = QColor(0x36, 0x3c, 0x46);
        theme.pressed = QColor(0x44, 0x4b, 0x57);
        theme.checked = QColor(0x3b, 0x82, 0xf6);
        theme.accent = QColor(0x3b, 0x82, 0xf6);
        theme.icon = QColor(0xe8, 0xea, 0xef);
        theme.muted = QColor(0x8f, 0x96, 0xa3);
        theme.separator = QColor(0x2f, 0x33, 0x3b);
        theme.text = QColor(0xe8, 0xea, 0xef);
    }
    else
    {
        theme.background = QColor(0xf7, 0xf8, 0xfa);
        theme.surface = QColor(0xff, 0xff, 0xff);
        theme.border = QColor(0xe5, 0xe8, 0xee);
        theme.hover = QColor(0xe2, 0xe6, 0xef);
        theme.pressed = QColor(0xd2, 0xd9, 0xe8);
        theme.checked = QColor(0xc9, 0xdc, 0xff);
        theme.accent = QColor(0x3b, 0x82, 0xf6);
        theme.icon = QColor(0x1f, 0x29, 0x37);
        theme.muted = QColor(0x71, 0x78, 0x85);
        theme.separator = QColor(0xe5, 0xe8, 0xee);
        theme.text = QColor(0x17, 0x1d, 0x28);
    }
    return theme;
}

inline QColor snapCoveSoftIconColor(const SnapCoveUiTheme& theme)
{
    constexpr int kMutedWeight = 35;
    constexpr int kOwnWeight = 100 - kMutedWeight;
    return QColor((theme.icon.red() * kOwnWeight + theme.muted.red() * kMutedWeight) / 100,
                  (theme.icon.green() * kOwnWeight + theme.muted.green() * kMutedWeight) / 100,
                  (theme.icon.blue() * kOwnWeight + theme.muted.blue() * kMutedWeight) / 100);
}

}
