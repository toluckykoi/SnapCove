// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 快速粘贴窗口实现

#include <snapcove/SnapCoveQuickPasteWindow.h>
#include <snapcove/SnapCovePopupLayer.h>

#include <snapcove/SnapCoveAnnotationIcons.h>
#include <snapcove/SnapCoveClipEditorDialog.h>
#include <snapcove/SnapCoveClipboardPaste.h>
#include <snapcove/SnapCoveClipboardService.h>
#include <snapcove/SnapCoveClipboardStorage.h>
#include <snapcove/SnapCoveClipboardTransforms.h>
#include <snapcove/SnapCoveConfigServiceInterface.h>
#include <snapcove/SnapCoveFloatingBar.h>
#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCovePreviewHtml.h>
#include <snapcove/SnapCoveSafeForeground.h>
#include <snapcove/SnapCoveScreenTopology.h>
#include <snapcove/SnapCoveTranslationInterface.h>
#include <snapcove/SnapCoveUiTheme.h>

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QCursor>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontMetrics>
#include <QFormLayout>
#include <QGridLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QImageReader>
#include <QInputDialog>
#include <QKeyEvent>
#include <QKeySequence>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPushButton>
#include <QScreen>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QStringList>
#include <QStyleOptionViewItem>
#include <QStyledItemDelegate>
#include <QTextBrowser>
#include <QTextStream>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>
#include <cstring>
#include <optional>
#include <utility>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

namespace snapcove
{

namespace
{

enum SnapCoveClipRole
{
    SnapCoveClipIdRole = Qt::UserRole,
    SnapCoveClipDescriptionRole,
    SnapCoveClipMetaRole,
    SnapCoveClipThumbnailRole,
    SnapCoveClipStickyRole,
    SnapCoveClipCrcRole
};

QVector<qint64> snapCoveSelectedClipIds(QListWidget* list)
{
    QVector<qint64> ids;
    if (!list)
    {
        return ids;
    }
    QList<QListWidgetItem*> selected = list->selectedItems();
    std::sort(selected.begin(), selected.end(), [](QListWidgetItem* left, QListWidgetItem* right)
              { return left->listWidget()->row(left) < right->listWidget()->row(right); });
    for (QListWidgetItem* item : selected)
    {
        const qint64 id = item->data(SnapCoveClipIdRole).toLongLong();
        if (id > 0)
        {
            ids.append(id);
        }
    }
    return ids;
}

QString snapCoveClipDefaultDescription(const SnapCoveClipboardItem& item)
{
    const QString quick = item.quickPasteText.trimmed();
    if (!quick.isEmpty())
    {
        return quick;
    }
    const QString text = item.text.simplified();
    if (!text.isEmpty())
    {
        return text;
    }
    return QStringLiteral("(空剪贴项)");
}

QString snapCoveClipMetaText(const SnapCoveClipboardItem& item)
{
    QStringList parts;
    if (item.created.isValid())
    {
        parts.append(item.created.toString(QStringLiteral("MM-dd HH:mm")));
    }
    if (!item.sourceApp.isEmpty())
    {
        parts.append(item.sourceApp);
    }
    if (item.stickyClipOrder != SnapCoveClipboardInvalidSticky)
    {
        parts.append(QStringLiteral("固定"));
    }
    if (item.parentId > 0)
    {
        parts.append(QStringLiteral("分组内"));
    }
    return parts.join(QStringLiteral(" · "));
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

QStringList snapCoveDropFilePaths(const QVector<SnapCoveClipboardFormat>& formats)
{
#if defined(Q_OS_WIN)
    struct SnapCoveDropFiles
    {
        quint32 pFiles;
        qint32 x;
        qint32 y;
        qint32 fNC;
        qint32 fWide;
    };
    static_assert(sizeof(SnapCoveDropFiles) == 20);
    for (const SnapCoveClipboardFormat& format : formats)
    {
        if (format.name.compare(QStringLiteral("CF_HDROP"), Qt::CaseInsensitive) != 0)
        {
            continue;
        }
        if (format.data.size() < int(sizeof(SnapCoveDropFiles)))
        {
            return {};
        }
        const auto* drop = reinterpret_cast<const SnapCoveDropFiles*>(format.data.constData());
        int offset = int(drop->pFiles);
        if (offset <= 0 || offset >= format.data.size())
        {
            return {};
        }
        QStringList paths;
        QString current;
        if (drop->fWide)
        {
            while (offset + 1 < format.data.size())
            {
                ushort value = 0;
                std::memcpy(&value, format.data.constData() + offset, sizeof(value));
                offset += int(sizeof(value));
                if (value == 0)
                {
                    if (!current.isEmpty())
                    {
                        paths.append(current);
                        current.clear();
                    }
                    else if (!paths.isEmpty())
                    {
                        break;
                    }
                }
                else
                {
                    current.append(QChar(value));
                }
            }
        }
        else
        {
            QByteArray ansi;
            while (offset < format.data.size())
            {
                const char value = format.data.at(offset++);
                if (value == '\0')
                {
                    if (!ansi.isEmpty())
                    {
                        paths.append(QString::fromLocal8Bit(ansi));
                        ansi.clear();
                    }
                    else if (!paths.isEmpty())
                    {
                        break;
                    }
                }
                else
                {
                    ansi.append(value);
                }
            }
        }
        return paths;
    }
#else
    for (const SnapCoveClipboardFormat& format : formats)
    {
        const QString name = format.name.trimmed().toLower();
        if (name != QStringLiteral("text/uri-list") &&
            name != QStringLiteral("x-special/gnome-copied-files"))
        {
            continue;
        }
        QStringList lines = QString::fromUtf8(format.data).split(QLatin1Char('\n'));
        QStringList paths;
        for (QString line : lines)
        {
            line = line.trimmed();
            if (line.isEmpty() || line == QStringLiteral("copy") || line == QStringLiteral("cut") ||
                line.startsWith(QLatin1Char('#')))
            {
                continue;
            }
            const QUrl url(line);
            if (url.isLocalFile())
            {
                paths.append(url.toLocalFile());
            }
        }
        if (!paths.isEmpty())
        {
            return paths;
        }
    }
#endif
    return {};
}

QColor snapCoveWithAlpha(QColor color, int alpha)
{
    color.setAlpha(alpha);
    return color;
}

bool snapCoveQuickPasteInteractiveTarget(QWidget* widget, QWidget* root)
{
    for (QWidget* current = widget; current && current != root; current = current->parentWidget())
    {
        if (qobject_cast<QAbstractButton*>(current) || qobject_cast<QLineEdit*>(current) ||
            qobject_cast<QAbstractItemView*>(current) ||
            qobject_cast<QAbstractScrollArea*>(current) ||
            qobject_cast<QAbstractSpinBox*>(current) || qobject_cast<QComboBox*>(current) ||
            qobject_cast<QAbstractSlider*>(current) || qobject_cast<QSplitter*>(current) ||
            current->inherits("QSplitterHandle"))
        {
            return true;
        }
    }
    return false;
}

int snapCoveClampToRange(int value, int minimum, int maximum)
{
    if (maximum < minimum)
    {
        return minimum;
    }
    return std::clamp(value, minimum, maximum);
}

int snapCoveClampToAvailableX(int value, int width, const QRect& available)
{
    constexpr int margin = 6;
    return snapCoveClampToRange(value, available.left() + margin,
                                available.right() - width - margin);
}

int snapCoveClampToAvailableY(int value, int height, const QRect& available)
{
    constexpr int margin = 6;
    return snapCoveClampToRange(value, available.top() + margin,
                                available.bottom() - height - margin);
}

constexpr int snapCoveResizeBorder = 8;

bool snapCoveSizeJumpedByScale(const QSize& actual, const QSize& expected)
{
    if (expected.isEmpty() || actual.isEmpty())
    {
        return false;
    }
    const int tolerance = qMax(4, qRound(qMax(expected.width(), expected.height()) * 0.05));
    return qAbs(actual.width() - expected.width()) > tolerance ||
           qAbs(actual.height() - expected.height()) > tolerance;
}

void snapCoveEnableMouseTracking(QWidget* widget)
{
    if (!widget)
    {
        return;
    }
    widget->setMouseTracking(true);
    const QList<QWidget*> children =
        widget->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly);
    for (QWidget* child : children)
    {
        snapCoveEnableMouseTracking(child);
    }
}

Qt::CursorShape snapCoveResizeCursorShape(Qt::Edges edges)
{
    const Qt::Edges topLeft = Qt::LeftEdge | Qt::TopEdge;
    const Qt::Edges topRight = Qt::RightEdge | Qt::TopEdge;
    const Qt::Edges bottomLeft = Qt::LeftEdge | Qt::BottomEdge;
    const Qt::Edges bottomRight = Qt::RightEdge | Qt::BottomEdge;
    if (edges == topLeft || edges == bottomRight)
    {
        return Qt::SizeFDiagCursor;
    }
    if (edges == topRight || edges == bottomLeft)
    {
        return Qt::SizeBDiagCursor;
    }
    if (edges & (Qt::LeftEdge | Qt::RightEdge))
    {
        return Qt::SizeHorCursor;
    }
    if (edges & (Qt::TopEdge | Qt::BottomEdge))
    {
        return Qt::SizeVerCursor;
    }
    return Qt::ArrowCursor;
}

constexpr qreal kSnapCoveClipTextPt = 9.4;
constexpr qreal kSnapCoveClipMetaPt = 6.9;
constexpr qreal kSnapCoveClipMetaGap = 2.5;
constexpr int kSnapCoveClipThumbWidth = 50;
constexpr int kSnapCoveClipThumbHeight = 38;

class SnapCoveClipItemDelegate final : public QStyledItemDelegate
{
  public:
    explicit SnapCoveClipItemDelegate(QObject* parent = nullptr) : QStyledItemDelegate(parent) {}

    void snapCoveSetTheme(const SnapCoveUiTheme& theme, int rows, bool showThumbnails)
    {
        snapCoveTheme_ = theme;
        snapCoveRows_ = std::clamp(rows, 1, 4);
        snapCoveShowThumbnails_ = showThumbnails;
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QFont descriptionFont = option.font;
        descriptionFont.setPointSizeF(kSnapCoveClipTextPt);
        descriptionFont.setWeight(QFont::Normal);
        QFont metaFont = option.font;
        metaFont.setPointSizeF(kSnapCoveClipMetaPt);
        metaFont.setWeight(QFont::Normal);
        const QFontMetrics descriptionMetrics(descriptionFont);
        const QFontMetrics metaMetrics(metaFont);

        int height =
            descriptionMetrics.height() + metaMetrics.height() + qRound(kSnapCoveClipMetaGap) + 8;
        const QImage thumbnail = index.data(SnapCoveClipThumbnailRole).value<QImage>();
        if (snapCoveShowThumbnails_ && !thumbnail.isNull())
        {
            height = qMax(height, 44);
        }
        return QSize(320, qMax(30, height));
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const bool selected = option.state & QStyle::State_Selected;
        const bool hovered = option.state & QStyle::State_MouseOver;

        const QRectF cardRect = QRectF(option.rect).adjusted(2.0, 0.75, -2.0, -0.75);

        QColor background = Qt::transparent;
        if (selected)
        {
            background = snapCoveTheme_.accent;
        }
        else if (hovered)
        {
            background = snapCoveTheme_.hover;
        }
        if (background.alpha() > 0)
        {
            painter->setPen(Qt::NoPen);
            painter->setBrush(background);
            painter->drawRoundedRect(cardRect, 8.0, 8.0);
        }

        const bool sticky = index.data(SnapCoveClipStickyRole).toBool();
        if (sticky)
        {
            painter->setPen(Qt::NoPen);
            painter->setBrush(selected ? QColor(255, 255, 255, 210) : snapCoveTheme_.accent);
            painter->drawRoundedRect(
                QRectF(cardRect.left() + 2.0, cardRect.top() + 8.0, 3.0, cardRect.height() - 16.0),
                1.5, 1.5);
        }

        const QImage thumbnail = index.data(SnapCoveClipThumbnailRole).value<QImage>();
        const bool hasThumbnail = snapCoveShowThumbnails_ && !thumbnail.isNull();
        qreal rightPadding = 12.0;
        if (hasThumbnail)
        {
            const QRectF thumbRect(cardRect.right() - 64.0, cardRect.center().y() - 20.0, 52.0,
                                   40.0);
            painter->setPen(
                QPen(snapCoveWithAlpha(selected ? QColor(255, 255, 255, 90) : snapCoveTheme_.border,
                                       160),
                     1.0));
            painter->setBrush(selected ? QColor(255, 255, 255, 24) : snapCoveTheme_.background);
            painter->drawRoundedRect(thumbRect, 5.0, 5.0);
            painter->drawImage(thumbRect.adjusted(1.0, 1.0, -1.0, -1.0), thumbnail);
            rightPadding = 82.0;
        }

        const QRectF textRect = cardRect.adjusted(12.0, 2.0, -rightPadding, -2.0);

        QFont descriptionFont = option.font;
        descriptionFont.setPointSizeF(kSnapCoveClipTextPt);
        descriptionFont.setWeight(QFont::Normal);
        QFont metaFont = option.font;
        metaFont.setPointSizeF(kSnapCoveClipMetaPt);
        metaFont.setWeight(QFont::Normal);
        const QFontMetrics descriptionMetrics(descriptionFont);
        const QFontMetrics metaMetrics(metaFont);
        constexpr qreal lineGap = kSnapCoveClipMetaGap;
        const qreal blockHeight = descriptionMetrics.height() + lineGap + metaMetrics.height();
        const qreal blockTop = textRect.top() + qMax(0.0, (textRect.height() - blockHeight) / 2.0);

        painter->setFont(descriptionFont);
        painter->setPen(selected ? QColor(255, 255, 255) : snapCoveTheme_.text);

        const QString description = index.data(SnapCoveClipDescriptionRole).toString();
        painter->drawText(
            QRectF(textRect.left(), blockTop, textRect.width(), descriptionMetrics.height()),
            Qt::AlignLeft | Qt::AlignVCenter,
            descriptionMetrics.elidedText(description, Qt::ElideRight,
                                          qMax(10, int(textRect.width()))));

        painter->setFont(metaFont);
        painter->setPen(selected ? QColor(255, 255, 255, 205) : snapCoveTheme_.muted);
        const QString meta = index.data(SnapCoveClipMetaRole).toString();
        painter->drawText(
            QRectF(textRect.left(), blockTop + descriptionMetrics.height() + lineGap,
                   textRect.width(), metaMetrics.height()),
            Qt::AlignLeft | Qt::AlignVCenter,
            metaMetrics.elidedText(meta, Qt::ElideRight, qMax(10, int(textRect.width()))));

        painter->restore();
    }

  private:
    SnapCoveUiTheme snapCoveTheme_ = snapCoveUiThemeFor(QPalette());
    int snapCoveRows_ = 2;
    bool snapCoveShowThumbnails_ = true;
};

class SnapCoveListFade final : public QWidget
{
  public:
    explicit SnapCoveListFade(QWidget* parent = nullptr) : QWidget(parent)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setAutoFillBackground(false);
    }

    void snapCoveSetColor(const QColor& color)
    {
        if (color == snapCoveColor_)
        {
            return;
        }
        snapCoveColor_ = color;
        update();
    }

  protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event)
        QPainter painter(this);
        QLinearGradient gradient(0.0, 0.0, 0.0, qreal(height()));
        QColor top = snapCoveColor_;
        top.setAlpha(0);
        gradient.setColorAt(0.0, top);
        gradient.setColorAt(1.0, snapCoveColor_);
        painter.fillRect(rect(), gradient);
    }

  private:
    QColor snapCoveColor_ = QColor(0xf7, 0xf8, 0xfa);
};

} // namespace

QString snapCoveQuickPasteStyleSheet(const SnapCoveUiTheme& theme)
{
    const QColor panel = theme.dark ? QColor(0x1a, 0x1e, 0x24) : QColor(0xf4, 0xf6, 0xfa);
    const QColor input = theme.dark ? QColor(0x24, 0x29, 0x31) : QColor(0xff, 0xff, 0xff);
    return QStringLiteral(
               "#quickPasteTitle { color: %2; font-weight: 600; }"
               "#quickPasteSearch {"
               "  background: %3;"
               "  border: 1px solid %1;"
               "  border-radius: 8px;"
               "  padding: 3px 9px;"
               "  color: %2;"
               "  font-size: 12px;"
               "  selection-background-color: %4;"
               "}"
               "#quickPasteSearch:focus { border-color: %4; }"
               "#quickPasteGroupPanel, #quickPastePreviewPanel {"
               "  background: %5;"
               "  border: 1px solid %1;"
               "  border-radius: 9px;"
               "}"
               "#quickPasteGroupTitle, #quickPastePreviewTitle {"
               "  color: %6;"
               "  font-size: 11px;"
               "  font-weight: 600;"
               "}"
               "QListWidget {"
               "  background: transparent;"
               "  border: none;"
               "  outline: 0;"
               "  color: %2;"
               "}"

               "QListWidget#quickPasteList { padding-bottom: 12px; }"
               "QListWidget::item { border: none; background: transparent; }"
               "QListWidget#quickPasteGroups::item {"
               "  padding: 6px 8px; border-radius: 6px; color: %2;"
               "}"
               "QListWidget#quickPasteGroups::item:hover { background: %7; }"
               "QListWidget#quickPasteGroups::item:selected {"
               "  background: %4; color: #ffffff;"
               "}"
               "QTextBrowser {"
               "  background: transparent;"
               "  border: none;"
               "  color: %2;"
               "  selection-background-color: %4;"
               "}"
               "QPushButton {"
               "  background: %3;"
               "  border: 1px solid %1;"
               "  border-radius: 5px;"
               "  padding: 1px 8px;"
               "  min-width: 0px;"
               "  font-size: 12px;"
               "  color: %2;"
               "}"
               "QPushButton:hover { background: %7; }"
               "QPushButton:pressed { background: %8; }"
               "QPushButton:default {"
               "  background: %4;"
               "  border-color: %4;"
               "  color: #ffffff;"
               "}"
               "QToolButton {"
               "  background: transparent;"
               "  border: 1px solid transparent;"
               "  border-radius: 5px;"
               "  padding: 2px 7px;"
               "  color: %2;"
               "}"
               "#quickPasteMore { padding: 1px 14px 1px 6px; min-width: 0px; font-size: 12px; }"
               "#quickPasteMore::menu-indicator {"
               "  subcontrol-origin: padding;"
               "  subcontrol-position: right center;"
               "  right: 4px;"
               "}"
               "QToolButton:hover { background: %7; border-color: %1; }"
               "QToolButton:checked {"
               "  background: %9;"
               "  border-color: %4;"
               "}"
               "QSplitter::handle { background: transparent; width: 6px; }"
               "QScrollBar:vertical { background: transparent; width: 9px; margin: 2px; }"
               "QScrollBar::handle:vertical {"
               "  background: %1; border-radius: 4px; min-height: 24px;"
               "}"
               "QScrollBar::handle:vertical:hover { background: %6; }"
               "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }"
               "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical { background: none; }"
               "QLabel { background: transparent; color: %2; }"
               "#quickPasteStatus { color: %6; font-size: 11px; }"
               "#quickPasteMeta { color: %6; font-size: 11px; }")
        .arg(theme.border.name(), theme.text.name(), input.name(), theme.accent.name(),
             panel.name(), theme.muted.name(), theme.hover.name(), theme.pressed.name(),
             theme.checked.name());
}

namespace
{

QRect snapCovePhysicalRectToDip(const QRect& physical)
{
    if (!physical.isValid())
    {
        return QRect();
    }
    const QVector<SnapCoveScreenInfo> screens = SnapCoveScreenTopology::currentScreens();
    if (screens.isEmpty())
    {
        return physical;
    }

    SnapCoveScreenInfo matched;
    if (!SnapCoveScreenTopology::screenAtPhysical(screens, physical.center(), &matched))
    {
        qint64 bestArea = 0;
        for (const SnapCoveScreenInfo& screen : screens)
        {
            const QRect overlap = screen.geometryPx.intersected(physical);
            const qint64 area = qint64(overlap.width()) * qint64(overlap.height());
            if (area > bestArea)
            {
                bestArea = area;
                matched = screen;
            }
        }
    }
    if (matched.geometryPx.isEmpty())
    {
        return QRect();
    }

    return SnapCoveScreenTopology::mapPhysicalRectToDip(matched, physical).toAlignedRect();
}

}

SnapCoveQuickPasteWindow::SnapCoveQuickPasteWindow(SnapCoveClipboardService* service,
                                                   SnapCoveTranslationInterface* translation,
                                                   QWidget* parent)
    : QWidget(parent), snapCoveService_(service), snapCoveTranslation_(translation)
{
    setObjectName(QStringLiteral("quickPasteWindow"));
    setWindowTitle(
        snapCoveText(QStringLiteral("clipboard.quickPaste.title"), QStringLiteral("剪贴板")));
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                   Qt::NoDropShadowWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_StyledBackground, false);
    resize(940, 560);
    snapCovePreferredSize_ = QSize(940, 560);
    setMinimumSize(560, 360);

    snapCoveBuildUi();
    snapCoveClipReloadTimer_ = new QTimer(this);
    snapCoveClipReloadTimer_->setSingleShot(true);
    snapCoveClipReloadTimer_->setInterval(0);
    connect(snapCoveClipReloadTimer_, &QTimer::timeout, this,
            [this]
            {
                if (isVisible())
                {
                    snapCoveReloadClips(true);
                }
            });
    snapCoveApplyTheme();
    snapCoveEnableMouseTracking(this);

    if (snapCoveService_)
    {
        connect(snapCoveService_, &SnapCoveClipboardService::snapCoveClipChanged, this,
                [this]
                {
                    if (isVisible())
                    {
                        snapCoveClipReloadTimer_->start();
                    }
                });
        connect(snapCoveService_, &SnapCoveClipboardService::snapCoveClipAdded, this,
                [this](qint64 id)
                {
                    snapCovePendingSelectId_ = id;
                    if (isVisible())
                    {
                        snapCoveClipReloadTimer_->start();
                    }
                });
    }
    qApp->installEventFilter(this);
}

SnapCoveQuickPasteWindow::~SnapCoveQuickPasteWindow()
{
    if (qApp)
    {
        qApp->removeEventFilter(this);
    }
}

void SnapCoveQuickPasteWindow::snapCoveBuildUi()
{
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(snapCoveFloatingBarPadding, snapCoveFloatingBarPadding,
                              snapCoveFloatingBarPadding,
                              snapCoveFloatingBarPadding + int(snapCoveFloatingBarShadowBottom));
    outer->setSpacing(0);

    auto* card = new QWidget(this);
    card->setObjectName(QStringLiteral("quickPasteCard"));
    outer->addWidget(card);

    auto* root = new QVBoxLayout(card);
    root->setContentsMargins(8, 6, 8, 4);
    root->setSpacing(4);

    auto* header = new QHBoxLayout();
    header->setSpacing(6);
    auto* title = new QLabel(
        snapCoveText(QStringLiteral("clipboard.quickPaste.title"), QStringLiteral("剪贴板")), card);
    title->setObjectName(QStringLiteral("quickPasteTitle"));
    title->setCursor(Qt::SizeAllCursor);
    title->setToolTip(snapCoveText(QStringLiteral("clipboard.quickPaste.dragHint"),
                                   QStringLiteral("按住拖动窗口")));
    QFont titleFont = title->font();
    titleFont.setPointSizeF(13.0);
    titleFont.setWeight(QFont::DemiBold);
    title->setFont(titleFont);
    header->addWidget(title);

    snapCoveSearch_ = new QLineEdit(card);
    snapCoveSearch_->setObjectName(QStringLiteral("quickPasteSearch"));
    snapCoveSearch_->setClearButtonEnabled(true);
    snapCoveSearch_->setPlaceholderText(snapCoveText(
        QStringLiteral("clipboard.quickPaste.searchPlaceholder"), QStringLiteral("搜索剪贴板…")));
    snapCoveSearch_->setFixedHeight(28);
    snapCoveSearch_->setMinimumWidth(200);
    snapCoveSearch_->setMaximumWidth(420);
    header->addWidget(snapCoveSearch_, 1);
    header->addStretch(1);

    snapCoveGroupsToggle_ = new QToolButton(card);
    snapCoveGroupsToggle_->setText(
        snapCoveText(QStringLiteral("clipboard.quickPaste.groups"), QStringLiteral("分组")));
    snapCoveGroupsToggle_->setCheckable(true);
    snapCoveGroupsToggle_->setChecked(false);
    snapCoveGroupsToggle_->setToolTip(snapCoveText(
        QStringLiteral("clipboard.quickPaste.toggleGroups"), QStringLiteral("显示/隐藏分组")));
    header->addWidget(snapCoveGroupsToggle_);

    snapCovePreviewToggle_ = new QToolButton(card);
    snapCovePreviewToggle_->setText(
        snapCoveText(QStringLiteral("clipboard.quickPaste.preview"), QStringLiteral("预览")));
    snapCovePreviewToggle_->setCheckable(true);
    snapCovePreviewToggle_->setChecked(true);
    snapCovePreviewToggle_->setToolTip(snapCoveText(
        QStringLiteral("clipboard.quickPaste.togglePreview"), QStringLiteral("显示/隐藏预览")));
    header->addWidget(snapCovePreviewToggle_);

    auto* settingsButton = new QToolButton(card);
    settingsButton->setIcon(snapCoveAnnotationIcon(QStringLiteral("settingsGeneral"),
                                                   snapCoveUiThemeFor(palette()).icon, 18));
    settingsButton->setToolTip(snapCoveText(QStringLiteral("clipboard.quickPaste.settings"),
                                            QStringLiteral("剪贴板设置")));
    header->addWidget(settingsButton);

    auto* closeButton = new QToolButton(card);
    closeButton->setObjectName(QStringLiteral("quickPasteClose"));
    closeButton->setIcon(
        snapCoveAnnotationIcon(QStringLiteral("close"), snapCoveUiThemeFor(palette()).icon, 18));
    closeButton->setToolTip(
        snapCoveText(QStringLiteral("clipboard.quickPaste.close"), QStringLiteral("关闭（Esc）")));
    closeButton->setCursor(Qt::PointingHandCursor);
    header->addWidget(closeButton);
    connect(closeButton, &QToolButton::clicked, this, [this] { snapCoveHideQuickPaste(); });
    root->addLayout(header);

    snapCoveGroupPanel_ = new QWidget(card);
    snapCoveGroupPanel_->setObjectName(QStringLiteral("quickPasteGroupPanel"));
    auto* groupLayout = new QVBoxLayout(snapCoveGroupPanel_);
    groupLayout->setContentsMargins(8, 8, 8, 8);
    groupLayout->setSpacing(6);
    auto* groupTitle = new QLabel(
        snapCoveText(QStringLiteral("clipboard.quickPaste.groups"), QStringLiteral("分组")),
        snapCoveGroupPanel_);
    groupTitle->setObjectName(QStringLiteral("quickPasteGroupTitle"));
    groupLayout->addWidget(groupTitle);
    snapCoveGroups_ = new QListWidget(snapCoveGroupPanel_);
    snapCoveGroups_->setObjectName(QStringLiteral("quickPasteGroups"));
    snapCoveGroups_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    snapCoveGroups_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    snapCoveGroups_->setContextMenuPolicy(Qt::CustomContextMenu);
    groupLayout->addWidget(snapCoveGroups_, 1);

    auto* groupButtons = new QHBoxLayout();
    groupButtons->setSpacing(4);
    auto* newGroupButton = new QToolButton(snapCoveGroupPanel_);
    newGroupButton->setText(QStringLiteral("+"));
    newGroupButton->setToolTip(
        snapCoveText(QStringLiteral("clipboard.group.new"), QStringLiteral("新建分组")));
    auto* renameGroupButton = new QToolButton(snapCoveGroupPanel_);
    renameGroupButton->setText(QStringLiteral("✎"));
    renameGroupButton->setToolTip(
        snapCoveText(QStringLiteral("clipboard.group.rename"), QStringLiteral("重命名分组")));
    auto* deleteGroupButton = new QToolButton(snapCoveGroupPanel_);
    deleteGroupButton->setText(QStringLiteral("−"));
    deleteGroupButton->setToolTip(
        snapCoveText(QStringLiteral("clipboard.group.delete"), QStringLiteral("删除分组")));
    groupButtons->addWidget(newGroupButton);
    groupButtons->addWidget(renameGroupButton);
    groupButtons->addWidget(deleteGroupButton);
    groupButtons->addStretch(1);
    groupLayout->addLayout(groupButtons);

    auto* clipsPanel = new QWidget(card);
    auto* clipsLayout = new QVBoxLayout(clipsPanel);
    clipsLayout->setContentsMargins(0, 0, 0, 4);
    clipsLayout->setSpacing(4);
    snapCoveClips_ = new QListWidget(clipsPanel);
    snapCoveClips_->setObjectName(QStringLiteral("quickPasteList"));
    snapCoveClips_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    snapCoveClips_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    snapCoveClips_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    snapCoveClips_->setMouseTracking(true);
    snapCoveClips_->setSpacing(0);
    snapCoveClips_->setUniformItemSizes(false);
    snapCoveClips_->setContextMenuPolicy(Qt::CustomContextMenu);
    snapCoveClips_->setItemDelegate(new SnapCoveClipItemDelegate(snapCoveClips_));
    clipsLayout->addWidget(snapCoveClips_, 1);
    snapCoveListFade_ = new SnapCoveListFade(snapCoveClips_->viewport());
    snapCoveClips_->viewport()->installEventFilter(this);
    snapCoveListFade_->raise();
    if (QScrollBar* bar = snapCoveClips_->verticalScrollBar())
    {
        connect(bar, &QScrollBar::valueChanged, this, [this] { snapCoveUpdateListFade(); });
        connect(bar, &QScrollBar::rangeChanged, this, [this] { snapCoveUpdateListFade(); });
    }
    connect(snapCoveClips_, &QListWidget::currentItemChanged, this,
            [this] { snapCoveUpdateListFade(); });
    connect(snapCoveClips_, &QListWidget::itemSelectionChanged, this,
            [this] { snapCoveUpdateListFade(); });

    auto* previewPanel = new QWidget(card);
    previewPanel->setObjectName(QStringLiteral("quickPastePreviewPanel"));
    auto* previewLayout = new QVBoxLayout(previewPanel);
    previewLayout->setContentsMargins(10, 9, 10, 9);
    previewLayout->setSpacing(6);
    auto* previewTitle = new QLabel(
        snapCoveText(QStringLiteral("clipboard.quickPaste.preview"), QStringLiteral("预览")),
        previewPanel);
    previewTitle->setObjectName(QStringLiteral("quickPastePreviewTitle"));
    previewLayout->addWidget(previewTitle);
    snapCovePreviewMeta_ = new QLabel(previewPanel);
    snapCovePreviewMeta_->setObjectName(QStringLiteral("quickPasteMeta"));
    snapCovePreviewMeta_->setWordWrap(true);
    previewLayout->addWidget(snapCovePreviewMeta_);
    snapCovePreviewStack_ = new QStackedWidget(previewPanel);
    snapCovePreviewText_ = new QTextBrowser(snapCovePreviewStack_);
    snapCovePreviewText_->setOpenLinks(false);
    snapCovePreviewText_->setOpenExternalLinks(false);
    snapCovePreviewText_->setReadOnly(true);
    snapCovePreviewImage_ = new QLabel(snapCovePreviewStack_);
    snapCovePreviewImage_->setAlignment(Qt::AlignCenter);
    snapCovePreviewImage_->setMinimumSize(160, 160);
    snapCovePreviewStack_->addWidget(snapCovePreviewText_);
    snapCovePreviewStack_->addWidget(snapCovePreviewImage_);
    previewLayout->addWidget(snapCovePreviewStack_, 1);
    auto* previewHint = new QLabel(
        snapCoveText(QStringLiteral("clipboard.quickPaste.previewHint"),
                     QStringLiteral("Enter 粘贴 · Shift+Enter 纯文本 · Ctrl+Enter 复制")),
        previewPanel);
    previewHint->setObjectName(QStringLiteral("quickPasteMeta"));
    previewHint->setWordWrap(true);
    previewLayout->addWidget(previewHint);

    snapCoveSplitter_ = new QSplitter(Qt::Horizontal, card);
    snapCoveSplitter_->setChildrenCollapsible(false);
    snapCoveSplitter_->addWidget(snapCoveGroupPanel_);
    snapCoveSplitter_->addWidget(clipsPanel);
    snapCoveSplitter_->addWidget(previewPanel);
    snapCoveSplitter_->setStretchFactor(0, 0);
    snapCoveSplitter_->setStretchFactor(1, 1);
    snapCoveSplitter_->setStretchFactor(2, 0);
    snapCoveSplitter_->setSizes({150, 470, 300});
    root->addWidget(snapCoveSplitter_, 1);
    snapCoveShowGroups(false);

    auto* footer = new QHBoxLayout();
    footer->setSpacing(4);
    snapCoveStatus_ = new QLabel(card);
    snapCoveStatus_->setObjectName(QStringLiteral("quickPasteStatus"));
    footer->addWidget(snapCoveStatus_, 1);

    auto* pasteButton = new QPushButton(
        snapCoveText(QStringLiteral("clipboard.action.paste"), QStringLiteral("粘贴")), card);
    pasteButton->setDefault(true);
    auto* plainButton = new QPushButton(
        snapCoveText(QStringLiteral("clipboard.action.pastePlainShort"), QStringLiteral("纯文本")),
        card);
    auto* copyButton = new QPushButton(
        snapCoveText(QStringLiteral("clipboard.action.copy"), QStringLiteral("复制")), card);
    auto* editButton = new QPushButton(
        snapCoveText(QStringLiteral("clipboard.action.edit"), QStringLiteral("编辑")), card);
    auto* deleteButton = new QPushButton(
        snapCoveText(QStringLiteral("clipboard.action.delete"), QStringLiteral("删除")), card);
    auto* moreButton = new QToolButton(card);
    moreButton->setObjectName(QStringLiteral("quickPasteMore"));
    moreButton->setText(
        snapCoveText(QStringLiteral("clipboard.action.more"), QStringLiteral("更多")));
    moreButton->setPopupMode(QToolButton::InstantPopup);
    for (QPushButton* button : {pasteButton, plainButton, copyButton, editButton, deleteButton})
    {
        button->setFixedHeight(22);
        button->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        button->setCursor(Qt::PointingHandCursor);
    }
    moreButton->setFixedHeight(22);
    moreButton->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    moreButton->setCursor(Qt::PointingHandCursor);
    auto* moreMenu = new QMenu(moreButton);
    snapcove::snapCoveApplyRoundedMenu(moreMenu);
    moreButton->setMenu(moreMenu);
    footer->addWidget(pasteButton);
    footer->addWidget(plainButton);
    footer->addWidget(copyButton);
    footer->addWidget(editButton);
    footer->addWidget(deleteButton);
    footer->addWidget(moreButton);
    root->addLayout(footer);

    auto* searchTimer = new QTimer(this);
    searchTimer->setSingleShot(true);
    searchTimer->setInterval(120);
    connect(snapCoveSearch_, &QLineEdit::textChanged, searchTimer, qOverload<>(&QTimer::start));
    connect(searchTimer, &QTimer::timeout, this, [this] { snapCoveReloadClips(false); });

    connect(snapCoveGroups_, &QListWidget::currentRowChanged, this,
            [this](int row)
            {
                if (snapCoveReloading_ || row < 0)
                {
                    return;
                }
                const QListWidgetItem* item = snapCoveGroups_->item(row);
                if (!item)
                {
                    return;
                }
                snapCoveGroupId_ = item->data(Qt::UserRole).toLongLong();
                snapCoveReloadClips(false);
            });
    connect(snapCoveClips_, &QListWidget::currentRowChanged, this,
            [this](int)
            {
                snapCoveUpdatePreview();
                snapCoveUpdateStatus();
            });
    connect(snapCoveClips_, &QListWidget::itemDoubleClicked, this,
            [this](QListWidgetItem*) { snapCovePasteSelected(SnapCoveClipboardPasteMode::Paste); });
    connect(snapCoveClips_, &QListWidget::customContextMenuRequested, this,
            [this](const QPoint& position)
            { snapCoveShowContextMenu(snapCoveClips_->viewport()->mapToGlobal(position)); });
    connect(snapCoveGroups_, &QListWidget::customContextMenuRequested, this,
            [this](const QPoint& position)
            {
                const QPoint global = snapCoveGroups_->viewport()->mapToGlobal(position);
                QMenu menu(snapCoveGroups_);
                snapcove::snapCoveApplyRoundedMenu(&menu);
                QAction* newAction = menu.addAction(snapCoveText(
                    QStringLiteral("clipboard.group.new"), QStringLiteral("新建分组…")));
                QAction* subgroupAction = menu.addAction(snapCoveText(
                    QStringLiteral("clipboard.group.newSubgroup"), QStringLiteral("新建子分组…")));
                QAction* renameAction = menu.addAction(snapCoveText(
                    QStringLiteral("clipboard.group.rename"), QStringLiteral("重命名分组…")));
                QAction* deleteAction = menu.addAction(snapCoveText(
                    QStringLiteral("clipboard.group.delete"), QStringLiteral("删除分组")));
                subgroupAction->setEnabled(snapCoveGroupId_ > 0);
                renameAction->setEnabled(snapCoveGroupId_ > 0);
                deleteAction->setEnabled(snapCoveGroupId_ > 0);
                QAction* chosen = menu.exec(global);
                if (chosen == newAction)
                {
                    snapCoveCreateGroup();
                }
                else if (chosen == subgroupAction)
                {
                    snapCoveCreateGroup();
                }
                else if (chosen == renameAction)
                {
                    snapCoveRenameGroup();
                }
                else if (chosen == deleteAction)
                {
                    snapCoveDeleteGroup();
                }
            });

    connect(pasteButton, &QPushButton::clicked, this,
            [this] { snapCovePasteSelected(SnapCoveClipboardPasteMode::Paste); });
    connect(plainButton, &QPushButton::clicked, this,
            [this] { snapCovePasteSelected(SnapCoveClipboardPasteMode::PastePlainText); });
    connect(copyButton, &QPushButton::clicked, this, [this] { snapCoveCopySelected(); });
    connect(editButton, &QPushButton::clicked, this, [this] { snapCoveEditSelected(); });
    connect(deleteButton, &QPushButton::clicked, this, [this] { snapCoveDeleteSelected(); });
    connect(moreButton, &QToolButton::clicked, this, [this, moreButton]
            { snapCoveShowContextMenu(moreButton->mapToGlobal(QPoint(0, moreButton->height()))); });
    connect(newGroupButton, &QToolButton::clicked, this, [this] { snapCoveCreateGroup(); });
    connect(renameGroupButton, &QToolButton::clicked, this, [this] { snapCoveRenameGroup(); });
    connect(deleteGroupButton, &QToolButton::clicked, this, [this] { snapCoveDeleteGroup(); });
    connect(settingsButton, &QToolButton::clicked, this,
            [this] { emit snapCoveSettingsRequested(); });
    connect(snapCoveGroupsToggle_, &QToolButton::toggled, this,
            [this](bool checked) { snapCoveShowGroups(checked); });
    connect(snapCovePreviewToggle_, &QToolButton::toggled, this,
            [this](bool checked) { snapCoveSetPreviewVisible(checked); });
    connect(
        moreMenu, &QMenu::aboutToShow, this,
        [this, moreMenu]
        {
            moreMenu->clear();
            const qint64 id = snapCoveCurrentClipId();
            QAction* paste = moreMenu->addAction(
                snapCoveText(QStringLiteral("clipboard.action.paste"), QStringLiteral("粘贴")));
            QAction* plain = moreMenu->addAction(snapCoveText(
                QStringLiteral("clipboard.action.pastePlain"), QStringLiteral("粘贴为纯文本")));
            QAction* copy = moreMenu->addAction(
                snapCoveText(QStringLiteral("clipboard.action.copy"), QStringLiteral("复制")));
            QAction* keepOrder =
                moreMenu->addAction(snapCoveText(QStringLiteral("clipboard.action.pasteKeepOrder"),
                                                 QStringLiteral("粘贴（不改变顺序）")));
            paste->setEnabled(id > 0);
            plain->setEnabled(id > 0);
            copy->setEnabled(id > 0);
            keepOrder->setEnabled(id > 0);
            connect(paste, &QAction::triggered, this,
                    [this] { snapCovePasteSelected(SnapCoveClipboardPasteMode::Paste); });
            connect(plain, &QAction::triggered, this,
                    [this] { snapCovePasteSelected(SnapCoveClipboardPasteMode::PastePlainText); });
            connect(copy, &QAction::triggered, this, [this] { snapCoveCopySelected(); });
            connect(keepOrder, &QAction::triggered, this,
                    [this] { snapCovePasteSelected(SnapCoveClipboardPasteMode::PasteKeepOrder); });
            moreMenu->addSeparator();
            QAction* newClip = moreMenu->addAction(snapCoveText(
                QStringLiteral("clipboard.action.new"), QStringLiteral("新建剪贴项…")));
            QAction* edit = moreMenu->addAction(
                snapCoveText(QStringLiteral("clipboard.action.edit"), QStringLiteral("编辑…")));
            QAction* remove = moreMenu->addAction(
                snapCoveText(QStringLiteral("clipboard.action.delete"), QStringLiteral("删除")));
            QAction* properties = moreMenu->addAction(snapCoveText(
                QStringLiteral("clipboard.action.properties"), QStringLiteral("属性…")));
            QAction* deleteData = moreMenu->addAction(snapCoveText(
                QStringLiteral("clipboard.action.deleteData"), QStringLiteral("删除剪贴数据…")));
            QAction* compare = moreMenu->addAction(snapCoveText(
                QStringLiteral("clipboard.action.compare"), QStringLiteral("与当前剪贴板比较…")));
            QAction* filter = moreMenu->addAction(snapCoveText(
                QStringLiteral("clipboard.action.filter"), QStringLiteral("筛选此剪贴项")));
            edit->setEnabled(id > 0);
            remove->setEnabled(id > 0);
            properties->setEnabled(id > 0);
            deleteData->setEnabled(id > 0);
            compare->setEnabled(id > 0);
            filter->setEnabled(id > 0);
            connect(newClip, &QAction::triggered, this, [this] { snapCoveCreateNewClip(); });
            connect(edit, &QAction::triggered, this, [this] { snapCoveEditSelected(); });
            connect(remove, &QAction::triggered, this, [this] { snapCoveDeleteSelected(); });
            connect(properties, &QAction::triggered, this,
                    [this] { snapCoveShowClipProperties(); });
            connect(deleteData, &QAction::triggered, this, [this] { snapCoveDeleteClipData(); });
            connect(compare, &QAction::triggered, this, [this] { snapCoveCompareWithClipboard(); });
            connect(filter, &QAction::triggered, this, [this] { snapCoveFilterOnSelected(); });
            moreMenu->addSeparator();
            QMenu* exportMenu = moreMenu->addMenu(snapCoveText(
                QStringLiteral("clipboard.action.exportMenu"), QStringLiteral("导出 / 导入")));
            QAction* exportAction = exportMenu->addAction(snapCoveText(
                QStringLiteral("clipboard.action.export"), QStringLiteral("导出剪贴项…")));
            QAction* exportImage = exportMenu->addAction(snapCoveText(
                QStringLiteral("clipboard.action.exportImage"), QStringLiteral("导出为图片…")));
            QAction* importFiles = exportMenu->addAction(snapCoveText(
                QStringLiteral("clipboard.action.importFiles"), QStringLiteral("导入文件内容…")));
            QMenu* databaseMenu = moreMenu->addMenu(snapCoveText(
                QStringLiteral("clipboard.action.databaseMenu"), QStringLiteral("数据库")));
            QAction* import = databaseMenu->addAction(snapCoveText(
                QStringLiteral("clipboard.action.import"), QStringLiteral("导入剪贴项…")));
            QAction* backup = databaseMenu->addAction(snapCoveText(
                QStringLiteral("clipboard.action.backup"), QStringLiteral("备份数据库…")));
            QAction* restore = databaseMenu->addAction(snapCoveText(
                QStringLiteral("clipboard.action.restore"), QStringLiteral("恢复数据库…")));
            QAction* stats = databaseMenu->addAction(
                snapCoveText(QStringLiteral("clipboard.action.stats"), QStringLiteral("统计…")));
            QAction* buffers = moreMenu->addAction(snapCoveText(
                QStringLiteral("clipboard.buffers.manage"), QStringLiteral("复制缓冲管理…")));
            QAction* settings = moreMenu->addAction(
                snapCoveText(QStringLiteral("clipboard.action.settings"), QStringLiteral("设置…")));
            exportAction->setEnabled(id > 0);
            exportImage->setEnabled(id > 0);
            importFiles->setEnabled(id > 0);
            connect(import, &QAction::triggered, this, [this] { snapCoveImportClips(); });
            connect(exportAction, &QAction::triggered, this, [this] { snapCoveExportSelected(); });
            connect(exportImage, &QAction::triggered, this,
                    [this] { snapCoveExportSelectedImage(); });
            connect(importFiles, &QAction::triggered, this,
                    [this] { snapCoveImportFileContents(); });
            connect(backup, &QAction::triggered, this, [this] { snapCoveBackupDatabase(); });
            connect(restore, &QAction::triggered, this, [this] { snapCoveRestoreDatabase(); });
            connect(stats, &QAction::triggered, this, [this] { snapCoveShowStatistics(); });
            connect(buffers, &QAction::triggered, this, [this] { snapCoveShowCopyBuffers(); });
            connect(settings, &QAction::triggered, this,
                    [this] { emit snapCoveSettingsRequested(); });
            snapcove::snapCoveApplyRoundedMenu(moreMenu);
        });

    snapCoveReloadGroups();
}

void SnapCoveQuickPasteWindow::snapCoveApplyTheme()
{
    if (snapCoveApplyingTheme_)
    {
        return;
    }
    snapCoveApplyingTheme_ = true;
    struct SnapCoveThemeGuard
    {
        bool* flag;
        ~SnapCoveThemeGuard()
        {
            *flag = false;
        }
    } snapCoveThemeGuard{&snapCoveApplyingTheme_};

    const SnapCoveUiTheme theme = snapCoveUiThemeFor(palette());
    snapCoveTheme_ = theme;
    const QString styleSheet = snapCoveQuickPasteStyleSheet(theme);
    if (styleSheet != snapCoveStyleSheet_)
    {
        snapCoveStyleSheet_ = styleSheet;
        setStyleSheet(styleSheet);
    }

    const int rows =
        snapCoveService_
            ? snapCoveConfigValue(snapCoveService_->config(),
                                  QStringLiteral("snapcove.clipboard.quickPaste.rows"), 2)
                  .toInt()
            : 2;
    const bool thumbnails =
        snapCoveService_
            ? snapCoveConfigValue(snapCoveService_->config(),
                                  QStringLiteral("snapcove.clipboard.quickPaste.showThumbnails"),
                                  true)
                  .toBool()
            : true;
    if (snapCoveClips_)
    {
        if (auto* delegate =
                dynamic_cast<SnapCoveClipItemDelegate*>(snapCoveClips_->itemDelegate()))
        {
            delegate->snapCoveSetTheme(theme, rows, thumbnails);
        }
        if (auto* fade = dynamic_cast<SnapCoveListFade*>(snapCoveListFade_))
        {

            fade->snapCoveSetColor(theme.background);
            snapCoveUpdateListFade();
        }
    }

    const int opacity = std::clamp(
        snapCoveService_
            ? snapCoveConfigValue(snapCoveService_->config(),
                                  QStringLiteral("snapcove.clipboard.quickPaste.opacity"), 100)
                  .toInt()
            : 100,
        40, 100);
    if (opacity != snapCoveAppliedOpacityPercent_)
    {
        snapCoveAppliedOpacityPercent_ = opacity;
        if (opacity >= 100)
        {

            if (windowOpacity() < 1.0)
            {
                setWindowOpacity(1.0);
            }
        }
        else
        {
            setWindowOpacity(opacity / 100.0);
        }
    }

    const bool alwaysOnTop =
        snapCoveService_
            ? snapCoveConfigValue(snapCoveService_->config(),
                                  QStringLiteral("snapcove.clipboard.quickPaste.alwaysOnTop"), true)
                  .toBool()
            : true;
    if (!isVisible())
    {
        snapCoveHasPendingAlwaysOnTop_ = false;
        if (windowFlags().testFlag(Qt::WindowStaysOnTopHint) != alwaysOnTop)
        {
            setWindowFlag(Qt::WindowStaysOnTopHint, alwaysOnTop);
        }
    }
    else
    {

        snapCovePendingAlwaysOnTop_ = alwaysOnTop;
        snapCoveHasPendingAlwaysOnTop_ = true;
    }
    update();
}

void SnapCoveQuickPasteWindow::snapCoveReloadGroups()
{
    if (!snapCoveGroups_ || !snapCoveService_ || !snapCoveService_->storage())
    {
        return;
    }

    const int previousScroll =
        snapCoveGroups_->verticalScrollBar() ? snapCoveGroups_->verticalScrollBar()->value() : 0;
    const QSignalBlocker blocker(snapCoveGroups_);
    snapCoveReloading_ = true;
    snapCoveGroups_->clear();

    auto* allItem = new QListWidgetItem(
        snapCoveText(QStringLiteral("clipboard.group.all"), QStringLiteral("全部")),
        snapCoveGroups_);
    allItem->setData(Qt::UserRole, qint64(0));
    auto* ungroupedItem = new QListWidgetItem(
        snapCoveText(QStringLiteral("clipboard.group.ungrouped"), QStringLiteral("未分组")),
        snapCoveGroups_);
    ungroupedItem->setData(Qt::UserRole, qint64(-1));

    QString error;
    const QVector<SnapCoveClipboardItem> groups = snapCoveService_->storage()->groups(&error);
    for (const SnapCoveClipboardItem& group : groups)
    {
        QString label = group.text;
        if (label.trimmed().isEmpty())
        {
            label = QStringLiteral("分组 %1").arg(group.id);
        }
        if (group.parentId > 0)
        {
            label.prepend(QStringLiteral("   "));
        }
        auto* item = new QListWidgetItem(label, snapCoveGroups_);
        item->setData(Qt::UserRole, group.id);
    }

    int row = 0;
    for (int index = 0; index < snapCoveGroups_->count(); ++index)
    {
        if (snapCoveGroups_->item(index)->data(Qt::UserRole).toLongLong() == snapCoveGroupId_)
        {
            row = index;
            break;
        }
    }
    if (snapCoveGroups_->count() > 0)
    {
        snapCoveGroups_->setCurrentRow(row);
    }
    if (QScrollBar* scrollBar = snapCoveGroups_->verticalScrollBar())
    {
        scrollBar->setValue(previousScroll);
        QTimer::singleShot(
            0, snapCoveGroups_,
            [list = snapCoveGroups_, previousScroll]
            {
                if (QScrollBar* delayedScrollBar = list->verticalScrollBar())
                {
                    delayedScrollBar->setValue(previousScroll);
                }
                if (QListWidgetItem* current = list->currentItem())
                {
                    if (!list->viewport()->rect().intersects(list->visualItemRect(current)))
                    {
                        list->scrollToItem(current);
                    }
                }
            });
    }
    snapCoveReloading_ = false;
    snapCoveReloadClips(true);
    if (!error.isEmpty() && snapCoveStatus_)
    {
        snapCoveStatus_->setText(error);
    }
}

void SnapCoveQuickPasteWindow::snapCoveReloadClips(bool preserveSelection)
{
    if (!snapCoveClips_ || !snapCoveService_ || !snapCoveService_->storage())
    {
        return;
    }
    if (snapCoveReloading_)
    {
        return;
    }

    snapCoveReloading_ = true;
    const qint64 previousId = preserveSelection ? snapCoveCurrentClipId() : qint64(-1);
    const qint64 selectId = snapCovePendingSelectId_ > 0 ? snapCovePendingSelectId_ : previousId;

    snapCoveClips_->clear();
    snapCoveItems_.clear();

    SnapCoveClipboardQuery query;
    query.search = snapCoveSearch_ ? snapCoveSearch_->text().trimmed() : QString();
    query.searchMode =
        snapCoveService_->config()
            ? snapCoveConfigValue(snapCoveService_->config(),
                                  QStringLiteral("snapcove.clipboard.quickPaste.searchMode"),
                                  QStringLiteral("simple"))
                  .toString()
            : QStringLiteral("simple");
    query.searchScope =
        snapCoveService_->config()
            ? snapCoveConfigValue(snapCoveService_->config(),
                                  QStringLiteral("snapcove.clipboard.quickPaste.searchScope"),
                                  QStringLiteral("all"))
                  .toString()
            : QStringLiteral("all");
    query.limit = 500;
    query.includeGroups = false;
    if (snapCoveGroupId_ == 0)
    {
        query.parentId = -1;
        query.topLevelOnly = false;
    }
    else if (snapCoveGroupId_ == -1)
    {
        query.parentId = 0;
        query.topLevelOnly = false;
    }
    else
    {
        query.parentId = snapCoveGroupId_;
        query.topLevelOnly = false;
    }
    query.sort = snapCoveService_->config()
                     ? snapCoveConfigValue(snapCoveService_->config(),
                                           QStringLiteral("snapcove.clipboard.quickPaste.sort"),
                                           QStringLiteral("newest"))
                           .toString()
                     : QStringLiteral("newest");

    QString error;
    snapCoveItems_ = snapCoveService_->storage()->items(query, &error);
    for (const SnapCoveClipboardItem& clip : snapCoveItems_)
    {
        auto* item = new QListWidgetItem(snapCoveClips_);
        item->setData(SnapCoveClipIdRole, clip.id);
        item->setData(SnapCoveClipDescriptionRole, snapCoveClipDefaultDescription(clip));
        item->setData(SnapCoveClipMetaRole, snapCoveClipMetaText(clip));
        item->setData(SnapCoveClipStickyRole,
                      clip.stickyClipOrder != SnapCoveClipboardInvalidSticky);
        item->setData(SnapCoveClipCrcRole, quint64(clip.crc));
    }

    const bool showThumbnails =
        snapCoveService_->config()
            ? snapCoveConfigValue(snapCoveService_->config(),
                                  QStringLiteral("snapcove.clipboard.quickPaste.showThumbnails"),
                                  true)
                  .toBool()
            : true;
    if (showThumbnails)
    {
        if (snapCoveThumbnailCache_.size() > 600)
        {
            snapCoveThumbnailCache_.clear();
        }
        const int limit = std::min(30, snapCoveClips_->count());
        for (int index = 0; index < limit; ++index)
        {
            QListWidgetItem* listItem = snapCoveClips_->item(index);
            const qint64 clipId = listItem->data(SnapCoveClipIdRole).toLongLong();
            const quint32 crc = quint32(listItem->data(SnapCoveClipCrcRole).toULongLong());
            auto cached = snapCoveThumbnailCache_.find(clipId);
            if (cached != snapCoveThumbnailCache_.end() && cached->crc == crc)
            {
                if (!cached->image.isNull())
                {
                    listItem->setData(SnapCoveClipThumbnailRole, cached->image);
                }
                continue;
            }
            QString loadError;
            const QImage image = snapCoveService_->storage()->image(clipId, &loadError);
            QImage thumbnail;
            if (!image.isNull())
            {
                thumbnail = image.scaled(QSize(kSnapCoveClipThumbWidth, kSnapCoveClipThumbHeight),
                                         Qt::KeepAspectRatio, Qt::SmoothTransformation);
            }
            snapCoveThumbnailCache_.insert(clipId, {crc, thumbnail});
            if (!thumbnail.isNull())
            {
                listItem->setData(SnapCoveClipThumbnailRole, thumbnail);
            }
        }
    }

    if (!error.isEmpty() && snapCoveStatus_)
    {
        snapCoveStatus_->setText(error);
    }

    int targetRow = -1;
    for (int index = 0; index < snapCoveClips_->count(); ++index)
    {
        if (snapCoveClips_->item(index)->data(SnapCoveClipIdRole).toLongLong() == selectId)
        {
            targetRow = index;
            break;
        }
    }
    if (targetRow < 0 && snapCoveClips_->count() > 0)
    {
        targetRow = 0;
    }
    if (targetRow >= 0)
    {
        snapCoveClips_->setCurrentRow(targetRow);
    }
    snapCovePendingSelectId_ = -1;
    snapCoveReloading_ = false;

    snapCoveUpdatePreview();
    snapCoveUpdateStatus();
    snapCoveUpdateListFade();
    snapCoveClips_->viewport()->update();
}

void SnapCoveQuickPasteWindow::snapCoveUpdatePreview()
{
    if (!snapCoveService_ || !snapCoveService_->storage() || !snapCovePreviewStack_ ||
        !snapCovePreviewText_ || !snapCovePreviewImage_ || !snapCovePreviewMeta_)
    {
        return;
    }

    const qint64 id = snapCoveCurrentClipId();
    if (id <= 0)
    {
        snapCovePreviewMeta_->clear();
        snapCoveResetPreviewFormat(snapCovePreviewText_);
        snapCovePreviewText_->clear();
        snapCovePreviewImage_->clear();
        snapCovePreviewStack_->setCurrentWidget(snapCovePreviewText_);
        return;
    }

    QString error;
    const auto item = snapCoveService_->storage()->item(id, true, &error);
    if (!item)
    {
        snapCovePreviewMeta_->setText(error);
        snapCoveResetPreviewFormat(snapCovePreviewText_);
        snapCovePreviewText_->setPlainText(error);
        snapCovePreviewStack_->setCurrentWidget(snapCovePreviewText_);
        return;
    }

    QStringList metaParts;
    if (item->created.isValid())
    {
        metaParts.append(item->created.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));
    }
    if (!item->sourceApp.isEmpty())
    {
        metaParts.append(item->sourceApp);
    }
    const QString formatSummary = snapCoveClipboardFormatSummary(item->formats);
    if (!formatSummary.isEmpty())
    {
        metaParts.append(formatSummary);
    }
    if (!item->quickPasteText.trimmed().isEmpty())
    {
        metaParts.append(QStringLiteral("快捷：%1").arg(item->quickPasteText.trimmed()));
    }
    snapCovePreviewMeta_->setText(metaParts.join(QStringLiteral(" · ")));

    const QImage image = snapCoveClipboardImageFromFormats(item->formats);
    if (!image.isNull())
    {
        const QSize target = snapCovePreviewImage_->size() - QSize(10, 10);
        snapCovePreviewImage_->setPixmap(QPixmap::fromImage(image).scaled(
            target.expandedTo(QSize(80, 80)), Qt::KeepAspectRatio, Qt::SmoothTransformation));
        snapCovePreviewStack_->setCurrentWidget(snapCovePreviewImage_);
        return;
    }

    const QString html = snapCoveClipboardHtmlFromFormats(item->formats);
    const QString text = snapCoveClipboardTextFromFormats(item->formats);
    snapCoveResetPreviewFormat(snapCovePreviewText_);
    if (!html.isEmpty())
    {
        snapCovePreviewText_->setHtml(snapCoveSanitizePreviewHtml(html));
    }
    else if (!text.isEmpty())
    {
        snapCovePreviewText_->setPlainText(text);
    }
    else
    {
        snapCovePreviewText_->setPlainText(snapCoveText(QStringLiteral("clipboard.preview.empty"),
                                                        QStringLiteral("(无可预览内容)")));
    }
    snapCovePreviewStack_->setCurrentWidget(snapCovePreviewText_);
}

void SnapCoveQuickPasteWindow::snapCoveUpdateStatus()
{
    if (!snapCoveStatus_ || !snapCoveService_ || !snapCoveService_->storage())
    {
        return;
    }

    SnapCoveClipboardQuery query;
    query.search = snapCoveSearch_ ? snapCoveSearch_->text().trimmed() : QString();
    query.searchMode =
        snapCoveService_->config()
            ? snapCoveConfigValue(snapCoveService_->config(),
                                  QStringLiteral("snapcove.clipboard.quickPaste.searchMode"),
                                  QStringLiteral("simple"))
                  .toString()
            : QStringLiteral("simple");
    query.searchScope =
        snapCoveService_->config()
            ? snapCoveConfigValue(snapCoveService_->config(),
                                  QStringLiteral("snapcove.clipboard.quickPaste.searchScope"),
                                  QStringLiteral("all"))
                  .toString()
            : QStringLiteral("all");
    query.includeGroups = false;
    if (snapCoveGroupId_ == 0)
    {
        query.parentId = -1;
        query.topLevelOnly = false;
    }
    else if (snapCoveGroupId_ == -1)
    {
        query.parentId = 0;
        query.topLevelOnly = false;
    }
    else
    {
        query.parentId = snapCoveGroupId_;
        query.topLevelOnly = false;
    }
    QString error;
    const int total = snapCoveService_->storage()->count(query, &error);
    if (!error.isEmpty())
    {
        snapCoveStatus_->setText(error);
        return;
    }
    snapCoveStatus_->setText(
        snapCoveText(QStringLiteral("clipboard.status"), QStringLiteral("显示 %1 条 · 共 %2 条"))
            .arg(snapCoveClips_ ? snapCoveClips_->count() : 0)
            .arg(total));
}

void SnapCoveQuickPasteWindow::snapCoveUpdateListFade()
{
    auto* fade = dynamic_cast<SnapCoveListFade*>(snapCoveListFade_);
    if (!fade || !snapCoveClips_)
    {
        return;
    }
    QWidget* viewport = snapCoveClips_->viewport();
    const int viewportWidth = viewport->width();
    const int viewportHeight = viewport->height();
    if (viewportWidth <= 0 || viewportHeight <= 0)
    {
        fade->hide();
        return;
    }

    // 渐隐只覆盖被视口截断的最末一条可见内容的可见部分，避免遮挡完整行、
    // 选中高亮；列表已到底或最末一条完整可见时隐藏。
    QListWidgetItem* clipped = snapCoveClips_->itemAt(QPoint(1, viewportHeight - 1));
    if (!clipped)
    {
        fade->hide();
        return;
    }
    const QRect rect = snapCoveClips_->visualItemRect(clipped);
    if (rect.isNull() || rect.top() >= viewportHeight || rect.bottom() < viewportHeight ||
        clipped->isSelected() || clipped == snapCoveClips_->currentItem())
    {
        fade->hide();
        return;
    }
    constexpr int kMaxFadeHeight = 14;
    const int top = std::max(rect.top(), viewportHeight - kMaxFadeHeight);
    const int height = viewportHeight - top;
    if (height <= 0)
    {
        fade->hide();
        return;
    }
    fade->setGeometry(0, top, viewportWidth, height);
    fade->raise();
    fade->show();
}

QListWidgetItem* SnapCoveQuickPasteWindow::snapCoveCurrentItem() const
{
    return snapCoveClips_ ? snapCoveClips_->currentItem() : nullptr;
}

qint64 SnapCoveQuickPasteWindow::snapCoveCurrentClipId() const
{
    QListWidgetItem* item = snapCoveCurrentItem();
    return item ? item->data(SnapCoveClipIdRole).toLongLong() : qint64(-1);
}

qint64 SnapCoveQuickPasteWindow::snapCoveSelectedClipId() const
{
    return snapCoveCurrentClipId();
}

QString SnapCoveQuickPasteWindow::snapCoveSelectedText() const
{
    if (!snapCoveService_)
    {
        return {};
    }
    return snapCoveService_->plainText(snapCoveCurrentClipId());
}

QString SnapCoveQuickPasteWindow::snapCoveText(const QString& key, const QString& fallback) const
{
    return snapCoveTranslate(snapCoveTranslation_, key, fallback);
}

void SnapCoveQuickPasteWindow::snapCoveSelectClip(qint64 id)
{
    if (!snapCoveClips_)
    {
        return;
    }
    for (int index = 0; index < snapCoveClips_->count(); ++index)
    {
        if (snapCoveClips_->item(index)->data(SnapCoveClipIdRole).toLongLong() == id)
        {
            snapCoveClips_->setCurrentRow(index);
            snapCoveClips_->scrollToItem(snapCoveClips_->item(index));
            return;
        }
    }
}

void SnapCoveQuickPasteWindow::snapCovePasteSelected(SnapCoveClipboardPasteMode mode)
{
    if (!snapCoveService_)
    {
        return;
    }
    QVector<qint64> ids = snapCoveSelectedClipIds(snapCoveClips_);
    if (ids.isEmpty())
    {
        const qint64 current = snapCoveCurrentClipId();
        if (current > 0)
        {
            ids.append(current);
        }
    }
    const qint64 id = ids.isEmpty() ? -1 : ids.first();
    if (id <= 0)
    {
        return;
    }
    const bool multiPaste =
        snapCoveService_->config()
            ? snapCoveConfigValue(snapCoveService_->config(),
                                  QStringLiteral("snapcove.clipboard.multiPaste.enabled"), true)
                  .toBool()
            : true;
    if (multiPaste && ids.size() > 1)
    {
        const QString separator =
            snapCoveService_->config()
                ? snapCoveConfigValue(snapCoveService_->config(),
                                      QStringLiteral("snapcove.clipboard.multiPaste.separator"),
                                      QStringLiteral("\n"))
                      .toString()
                : QStringLiteral("\n");
        QStringList pieces;
        for (qint64 selectedId : ids)
        {
            const QString text = snapCoveService_->plainText(selectedId);
            if (!text.isEmpty())
            {
                pieces.append(text);
            }
        }
        if (!pieces.isEmpty())
        {
            snapCoveHideQuickPaste();
            QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
            QString aggregateError;
            if (!snapCoveService_->pasteClipWithText(id, SnapCoveClipboardPasteMode::PastePlainText,
                                                     pieces.join(separator), &aggregateError) &&
                !aggregateError.isEmpty())
            {
                QMessageBox::warning(
                    nullptr,
                    snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
                    aggregateError);
            }
            return;
        }
    }
    snapCoveHideQuickPaste();
    QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    QString error;
    if (!snapCoveService_->pasteClip(id, mode, &error) && !error.isEmpty())
    {
        QMessageBox::warning(
            nullptr,
            snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")), error);
    }
}

void SnapCoveQuickPasteWindow::snapCoveCopySelected()
{
    if (!snapCoveService_)
    {
        return;
    }
    QVector<qint64> ids = snapCoveSelectedClipIds(snapCoveClips_);
    if (ids.isEmpty())
    {
        const qint64 current = snapCoveCurrentClipId();
        if (current > 0)
        {
            ids.append(current);
        }
    }
    const qint64 id = ids.isEmpty() ? -1 : ids.first();
    if (id <= 0)
    {
        return;
    }
    if (ids.size() > 1)
    {
        const QString separator =
            snapCoveService_->config()
                ? snapCoveConfigValue(snapCoveService_->config(),
                                      QStringLiteral("snapcove.clipboard.multiPaste.separator"),
                                      QStringLiteral("\n"))
                      .toString()
                : QStringLiteral("\n");
        QStringList pieces;
        for (qint64 selectedId : ids)
        {
            const QString text = snapCoveService_->plainText(selectedId);
            if (!text.isEmpty())
            {
                pieces.append(text);
            }
        }
        if (!pieces.isEmpty())
        {
            QString aggregateError;
            if (!snapCoveService_->copyTextToClipboard(pieces.join(separator), &aggregateError))
            {
                QMessageBox::warning(
                    this,
                    snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
                    aggregateError);
                return;
            }
            snapCoveStatus_->setText(snapCoveText(QStringLiteral("clipboard.toast.copied"),
                                                  QStringLiteral("已复制到剪贴板")));
            return;
        }
    }
    QString error;
    if (!snapCoveService_->copyClip(id, &error))
    {
        QMessageBox::warning(
            this, snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
            error);
        return;
    }
    snapCoveStatus_->setText(
        snapCoveText(QStringLiteral("clipboard.toast.copied"), QStringLiteral("已复制到剪贴板")));
}

void SnapCoveQuickPasteWindow::snapCoveDeleteSelected()
{
    if (!snapCoveService_)
    {
        return;
    }
    QVector<qint64> ids = snapCoveSelectedClipIds(snapCoveClips_);
    if (ids.isEmpty())
    {
        const qint64 current = snapCoveCurrentClipId();
        if (current > 0)
        {
            ids.append(current);
        }
    }
    const qint64 id = ids.isEmpty() ? -1 : ids.first();
    if (id <= 0)
    {
        return;
    }
    const bool confirm =
        snapCoveService_->config()
            ? snapCoveConfigValue(snapCoveService_->config(),
                                  QStringLiteral("snapcove.clipboard.confirmDelete"), false)
                  .toBool()
            : false;
    if (confirm &&
        QMessageBox::question(
            this,
            snapCoveText(QStringLiteral("clipboard.delete.title"), QStringLiteral("删除剪贴项")),
            snapCoveText(QStringLiteral("clipboard.delete.confirm"),
                         QStringLiteral("确定删除这条剪贴项吗？此操作不可撤销。"))) !=
            QMessageBox::Yes)
    {
        return;
    }
    QString firstError;
    for (qint64 selectedId : ids)
    {
        QString error;
        if (!snapCoveService_->deleteClip(selectedId, &error) && firstError.isEmpty())
        {
            firstError = error;
        }
    }
    if (!firstError.isEmpty())
    {
        QMessageBox::warning(
            this, snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
            firstError);
        return;
    }
    snapCoveReloadClips(true);
}

void SnapCoveQuickPasteWindow::snapCoveReorderSelected(SnapCoveClipboardMove move)
{
    if (!snapCoveService_ || !snapCoveService_->storage())
    {
        return;
    }
    const qint64 id = snapCoveCurrentClipId();
    if (id <= 0)
    {
        return;
    }
    QString error;
    const auto item = snapCoveService_->storage()->item(id, false, &error);
    if (item && item->stickyClipOrder != SnapCoveClipboardInvalidSticky)
    {
        if (snapCoveStatus_)
        {
            snapCoveStatus_->setText(
                snapCoveText(QStringLiteral("clipboard.action.reorderStickyDisabled"),
                             QStringLiteral("固定项不支持排序")));
        }
        return;
    }
    if (!snapCoveService_->storage()->moveClip(id, move, &error))
    {
        QMessageBox::warning(
            this, snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
            error);
        return;
    }
    snapCoveReloadClips(true);
}

void SnapCoveQuickPasteWindow::snapCoveShowClipProperties()
{
    if (!snapCoveService_ || !snapCoveService_->storage())
    {
        return;
    }
    const qint64 id = snapCoveCurrentClipId();
    if (id <= 0)
    {
        return;
    }
    QString error;
    const auto item = snapCoveService_->storage()->item(id, true, &error);
    if (!item)
    {
        if (!error.isEmpty())
        {
            QMessageBox::warning(
                this,
                snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
                error);
        }
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(
        snapCoveText(QStringLiteral("clipboard.properties.title"), QStringLiteral("剪贴项属性")));
    dialog.resize(620, 520);
    auto* layout = new QVBoxLayout(&dialog);
    auto* form = new QFormLayout();
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(7);

    const auto addValue = [form](const QString& label, const QString& value)
    {
        auto* valueLabel = new QLabel(value);
        valueLabel->setWordWrap(true);
        valueLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        form->addRow(label, valueLabel);
    };
    addValue(snapCoveText(QStringLiteral("clipboard.properties.id"), QStringLiteral("ID")),
             QString::number(item->id));
    addValue(
        snapCoveText(QStringLiteral("clipboard.properties.created"), QStringLiteral("创建时间")),
        item->created.isValid() ? item->created.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                                : QStringLiteral("未知"));
    addValue(
        snapCoveText(QStringLiteral("clipboard.properties.lastUsed"), QStringLiteral("最后使用")),
        item->lastPasteDate > 0 ? QDateTime::fromSecsSinceEpoch(item->lastPasteDate)
                                      .toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                                : QStringLiteral("从未"));
    QString source = item->sourceApp;
    if (!item->sourceTitle.trimmed().isEmpty())
    {
        source += (source.isEmpty() ? QString() : QStringLiteral(" · ")) + item->sourceTitle;
    }
    addValue(snapCoveText(QStringLiteral("clipboard.properties.source"), QStringLiteral("来源")),
             source.isEmpty() ? QStringLiteral("未知") : source);

    qint64 totalBytes = 0;
    QStringList formatLines;
    for (const SnapCoveClipboardFormat& format : item->formats)
    {
        totalBytes += format.data.size();
        formatLines.append(
            QStringLiteral("%1  (%2)")
                .arg(format.name.isEmpty() ? QStringLiteral("未知格式") : format.name,
                     snapCoveFormatBytes(format.data.size())));
    }
    addValue(snapCoveText(QStringLiteral("clipboard.properties.formats"), QStringLiteral("格式")),
             QStringLiteral("%1 个 · %2")
                 .arg(item->formats.size())
                 .arg(snapCoveFormatBytes(totalBytes)));
    if (!formatLines.isEmpty())
    {
        auto* formatLabel = new QLabel(formatLines.join(QLatin1Char('\n')));
        formatLabel->setWordWrap(true);
        formatLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        layout->addWidget(formatLabel);
    }
    auto* quickEdit = new QLineEdit(item->quickPasteText, &dialog);
    quickEdit->setPlaceholderText(
        snapCoveText(QStringLiteral("clipboard.properties.quickPlaceholder"),
                     QStringLiteral("快速粘贴时显示的短文本")));
    form->addRow(snapCoveText(QStringLiteral("clipboard.properties.quickPaste"),
                              QStringLiteral("快速粘贴文本")),
                 quickEdit);
    auto* dontAutoDelete =
        new QCheckBox(snapCoveText(QStringLiteral("clipboard.properties.dontAutoDelete"),
                                   QStringLiteral("永不过期")),
                      &dialog);
    dontAutoDelete->setChecked(item->dontAutoDelete);
    form->addRow(QString(), dontAutoDelete);
    auto* hotkeyEdit =
        new QKeySequenceEdit(SnapCoveClipboardService::decodeClipHotkey(item->shortcut), &dialog);
    hotkeyEdit->setToolTip(
        snapCoveText(QStringLiteral("clipboard.properties.hotkeyHint"),
                     QStringLiteral("为该剪贴项分配全局快捷键；按 Backspace/Delete 可清除")));
    form->addRow(
        snapCoveText(QStringLiteral("clipboard.properties.hotkey"), QStringLiteral("剪贴项快捷键")),
        hotkeyEdit);
    layout->addLayout(form);
    layout->addStretch(1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    if (auto* ok = buttons->button(QDialogButtonBox::Ok))
    {
        ok->setText(
            snapCoveText(QStringLiteral("clipboard.properties.save"), QStringLiteral("保存")));
        ok->setDefault(true);
    }
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }

    QKeySequence sequence = hotkeyEdit->keySequence();
    if (sequence.count() > 1)
    {
        sequence = QKeySequence(sequence[0]);
    }
    const QString quickText = quickEdit->text().trimmed();
    const bool dontAuto = dontAutoDelete->isChecked();
    const qint64 encodedShortcut = SnapCoveClipboardService::encodeClipHotkey(sequence);
    QString propertyError;
    if (!snapCoveService_->storage()->setClipProperties(id, quickText, dontAuto, encodedShortcut,
                                                        true, &propertyError))
    {
        QMessageBox::warning(
            this, snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
            propertyError);
        return;
    }
    QString hotkeyError;
    if (sequence.isEmpty())
    {
        snapCoveService_->unregisterClipHotkey(id);
    }
    else if (!snapCoveService_->registerClipHotkey(id, sequence, &hotkeyError))
    {
        QMessageBox::warning(
            this, snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
            hotkeyError);
    }
    snapCoveReloadClips(true);
}

void SnapCoveQuickPasteWindow::snapCoveDeleteClipData()
{
    if (!snapCoveService_ || !snapCoveService_->storage())
    {
        return;
    }
    const qint64 id = snapCoveCurrentClipId();
    if (id <= 0)
    {
        return;
    }
    if (QMessageBox::question(
            this,
            snapCoveText(QStringLiteral("clipboard.deleteData.title"),
                         QStringLiteral("删除剪贴数据")),
            snapCoveText(
                QStringLiteral("clipboard.deleteData.confirm"),
                QStringLiteral("只删除该剪贴项保存的全部格式数据，主记录仍会保留。继续吗？"))) !=
        QMessageBox::Yes)
    {
        return;
    }
    QString error;
    if (!snapCoveService_->storage()->deleteClipData(id, &error))
    {
        QMessageBox::warning(
            this, snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
            error);
        return;
    }
    snapCoveReloadClips(true);
}

void SnapCoveQuickPasteWindow::snapCoveCompareWithClipboard()
{
    if (!snapCoveService_)
    {
        return;
    }
    const qint64 id = snapCoveCurrentClipId();
    if (id <= 0)
    {
        return;
    }
    const QString clipText = snapCoveService_->plainText(id);
    const QString clipboardText = QApplication::clipboard()->text();
    if (clipText == clipboardText)
    {
        QMessageBox::information(this,
                                 snapCoveText(QStringLiteral("clipboard.compare.title"),
                                              QStringLiteral("与当前剪贴板比较")),
                                 snapCoveText(QStringLiteral("clipboard.compare.same"),
                                              QStringLiteral("两者文本完全相同。")));
        return;
    }

    const int limit = std::min(clipText.size(), clipboardText.size());
    int firstDifference = 0;
    while (firstDifference < limit &&
           clipText.at(firstDifference) == clipboardText.at(firstDifference))
    {
        ++firstDifference;
    }
    const int line = clipText.left(firstDifference).count(QLatin1Char('\n')) + 1;
    const int lastNewline = clipText.lastIndexOf(QLatin1Char('\n'), firstDifference - 1);
    const int column = firstDifference - lastNewline;
    const QString clipSnippet = clipText.mid(qMax(0, firstDifference - 20), 40)
                                    .replace(QLatin1Char('\n'), QStringLiteral("\\n"))
                                    .replace(QLatin1Char('\r'), QStringLiteral("\\r"))
                                    .replace(QLatin1Char('\t'), QStringLiteral("\\t"));
    const QString clipboardSnippet = clipboardText.mid(qMax(0, firstDifference - 20), 40)
                                         .replace(QLatin1Char('\n'), QStringLiteral("\\n"))
                                         .replace(QLatin1Char('\r'), QStringLiteral("\\r"))
                                         .replace(QLatin1Char('\t'), QStringLiteral("\\t"));
    QMessageBox::information(
        this,
        snapCoveText(QStringLiteral("clipboard.compare.title"), QStringLiteral("与当前剪贴板比较")),
        snapCoveText(QStringLiteral("clipboard.compare.different"),
                     QStringLiteral("首次差异：第 %1 行，第 %2 列（字符 %3）\n\n"
                                    "剪贴项（%4 字符）：\n%5\n\n"
                                    "当前剪贴板（%6 字符）：\n%7"))
            .arg(line)
            .arg(column)
            .arg(firstDifference)
            .arg(clipText.size())
            .arg(clipSnippet.isEmpty() ? QStringLiteral("(空)") : clipSnippet)
            .arg(clipboardText.size())
            .arg(clipboardSnippet.isEmpty() ? QStringLiteral("(空)") : clipboardSnippet));
}

void SnapCoveQuickPasteWindow::snapCoveExportSelectedImage()
{
    if (!snapCoveService_ || !snapCoveService_->storage())
    {
        return;
    }
    const qint64 id = snapCoveCurrentClipId();
    if (id <= 0)
    {
        return;
    }
    QString error;
    const auto item = snapCoveService_->storage()->item(id, true, &error);
    if (!item)
    {
        return;
    }
    const QImage image = snapCoveClipboardImageFromFormats(item->formats);
    if (image.isNull())
    {
        QMessageBox::information(this,
                                 snapCoveText(QStringLiteral("clipboard.exportImage.title"),
                                              QStringLiteral("导出为图片")),
                                 snapCoveText(QStringLiteral("clipboard.exportImage.noImage"),
                                              QStringLiteral("该剪贴项没有可导出的图片格式。")));
        return;
    }
    QString path = QFileDialog::getSaveFileName(
        this,
        snapCoveText(QStringLiteral("clipboard.exportImage.title"), QStringLiteral("导出为图片")),
        QStringLiteral("snapcove_clip_%1.png")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"))),
        snapCoveText(QStringLiteral("clipboard.exportImage.filter"),
                     QStringLiteral("PNG 图片 (*.png);;所有文件 (*)")));
    if (path.isEmpty())
    {
        return;
    }
    if (!path.endsWith(QStringLiteral(".png"), Qt::CaseInsensitive))
    {
        path += QStringLiteral(".png");
    }
    if (!image.save(path, "PNG"))
    {
        QMessageBox::warning(
            this, snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
            snapCoveText(QStringLiteral("clipboard.exportImage.failed"),
                         QStringLiteral("无法写入图片文件。")));
    }
}

void SnapCoveQuickPasteWindow::snapCoveImportFileContents()
{
    if (!snapCoveService_ || !snapCoveService_->storage())
    {
        return;
    }
    const qint64 id = snapCoveCurrentClipId();
    if (id <= 0)
    {
        return;
    }
    QString error;
    const auto item = snapCoveService_->storage()->item(id, true, &error);
    if (!item)
    {
        return;
    }
    const QStringList paths = snapCoveDropFilePaths(item->formats);
    if (paths.isEmpty())
    {
        QMessageBox::information(this,
                                 snapCoveText(QStringLiteral("clipboard.importFile.title"),
                                              QStringLiteral("导入文件内容")),
                                 snapCoveText(QStringLiteral("clipboard.importFile.noFiles"),
                                              QStringLiteral("该剪贴项不包含文件列表。")));
        return;
    }
    int imported = 0;
    for (const QString& path : paths)
    {
        const QFileInfo info(path);
        if (!info.exists() || !info.isFile())
        {
            continue;
        }
        QImageReader reader(path);
        if (reader.canRead())
        {
            const QImage image = reader.read();
            if (!image.isNull())
            {
                QString imageError;
                if (snapCoveService_->createImageClip(image, &imageError) > 0)
                {
                    ++imported;
                }
                continue;
            }
        }
        if (info.size() > 16 * 1024 * 1024)
        {
            continue;
        }
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
        {
            continue;
        }
        const QByteArray bytes = file.readAll();
        QString text;
        if (bytes.startsWith("\xFF\xFE"))
        {
            text = QString::fromUtf16(reinterpret_cast<const char16_t*>(bytes.constData() + 2),
                                      (bytes.size() - 2) / 2);
        }
        else if (bytes.startsWith("\xFE\xFF"))
        {
            QByteArray swapped = bytes.mid(2);
            for (int index = 0; index + 1 < swapped.size(); index += 2)
            {
                std::swap(swapped[index], swapped[index + 1]);
            }
            text = QString::fromUtf16(reinterpret_cast<const char16_t*>(swapped.constData()),
                                      swapped.size() / 2);
        }
        else if (!bytes.contains('\0'))
        {
            text = QString::fromUtf8(bytes);
            if (text.contains(QChar::ReplacementCharacter))
            {
                text = QString::fromLocal8Bit(bytes);
            }
        }
        else
        {
            continue;
        }
        QString textError;
        if (!text.trimmed().isEmpty() &&
            snapCoveService_->createTextClip(text, info.fileName(), &textError) > 0)
        {
            ++imported;
        }
    }
    QMessageBox::information(
        this,
        snapCoveText(QStringLiteral("clipboard.importFile.title"), QStringLiteral("导入文件内容")),
        snapCoveText(QStringLiteral("clipboard.importFile.imported"),
                     QStringLiteral("已从文件列表导入 %1 条剪贴项。"))
            .arg(imported));
    snapCoveReloadClips(true);
}

void SnapCoveQuickPasteWindow::snapCoveFilterOnSelected()
{
    if (!snapCoveService_ || !snapCoveService_->storage() || !snapCoveSearch_)
    {
        return;
    }
    const qint64 id = snapCoveCurrentClipId();
    if (id <= 0)
    {
        return;
    }
    QString error;
    const auto item = snapCoveService_->storage()->item(id, false, &error);
    if (!item)
    {
        return;
    }
    QString filterText = item->quickPasteText.trimmed();
    if (filterText.isEmpty())
    {
        filterText = snapCoveService_->plainText(id).section(QLatin1Char('\n'), 0, 0).trimmed();
    }
    if (filterText.isEmpty())
    {
        filterText = item->text.section(QLatin1Char('\n'), 0, 0).trimmed();
    }
    if (filterText.isEmpty())
    {
        return;
    }
    if (filterText.size() > 120)
    {
        filterText = filterText.left(120);
    }
    snapCoveSearch_->setText(filterText);
    snapCoveReloadClips(false);
}

void SnapCoveQuickPasteWindow::snapCoveEditSelected()
{
    const qint64 id = snapCoveCurrentClipId();
    if (id <= 0 || !snapCoveService_)
    {
        return;
    }
    bool changed = false;
    if (SnapCoveClipEditorDialog::snapCoveEditClip(snapCoveService_, id, this, &changed))
    {
        snapCoveReloadClips(true);
        if (changed && snapCoveStatus_)
        {
            snapCoveStatus_->setText(snapCoveText(QStringLiteral("clipboard.toast.updated"),
                                                  QStringLiteral("已更新剪贴项")));
        }
    }
}

void SnapCoveQuickPasteWindow::snapCoveCreateNewClip()
{
    if (!snapCoveService_)
    {
        return;
    }
    const qint64 id = SnapCoveClipEditorDialog::snapCoveCreateTextClip(snapCoveService_, this);
    if (id > 0)
    {
        snapCovePendingSelectId_ = id;
        snapCoveReloadClips(true);
    }
}

void SnapCoveQuickPasteWindow::snapCoveCreateGroup()
{
    if (!snapCoveService_ || !snapCoveService_->storage())
    {
        return;
    }
    const bool subgroup = snapCoveGroupId_ > 0;
    bool ok = false;
    const QString name = QInputDialog::getText(
        this,
        snapCoveText(subgroup ? QStringLiteral("clipboard.group.newSubgroupTitle")
                              : QStringLiteral("clipboard.group.newTitle"),
                     subgroup ? QStringLiteral("新建子分组") : QStringLiteral("新建分组")),
        snapCoveText(QStringLiteral("clipboard.group.name"), QStringLiteral("分组名称")),
        QLineEdit::Normal, QString(), &ok);
    if (!ok || name.trimmed().isEmpty())
    {
        return;
    }
    const qint64 parentId = subgroup ? snapCoveGroupId_ : qint64(0);
    QString error;
    const qint64 id = snapCoveService_->storage()->createGroup(name.trimmed(), parentId, &error);
    if (id <= 0)
    {
        QMessageBox::warning(
            this, snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
            error);
        return;
    }
    snapCoveGroupId_ = id;
    snapCoveReloadGroups();
}

void SnapCoveQuickPasteWindow::snapCoveRenameGroup()
{
    if (!snapCoveService_ || !snapCoveService_->storage() || snapCoveGroupId_ <= 0)
    {
        return;
    }
    QString loadError;
    const auto group = snapCoveService_->storage()->item(snapCoveGroupId_, false, &loadError);
    if (!group)
    {
        return;
    }
    bool ok = false;
    const QString name = QInputDialog::getText(
        this,
        snapCoveText(QStringLiteral("clipboard.group.renameTitle"), QStringLiteral("重命名分组")),
        snapCoveText(QStringLiteral("clipboard.group.name"), QStringLiteral("分组名称")),
        QLineEdit::Normal, group->text, &ok);
    if (!ok || name.trimmed().isEmpty())
    {
        return;
    }
    QString error;
    if (!snapCoveService_->storage()->updateClipMetadata(
            group->id, name.trimmed(), group->quickPasteText, group->dontAutoDelete, &error))
    {
        QMessageBox::warning(
            this, snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
            error);
        return;
    }
    snapCoveReloadGroups();
}

void SnapCoveQuickPasteWindow::snapCoveDeleteGroup()
{
    if (!snapCoveService_ || !snapCoveService_->storage() || snapCoveGroupId_ <= 0)
    {
        return;
    }
    if (QMessageBox::question(
            this,
            snapCoveText(QStringLiteral("clipboard.group.deleteTitle"), QStringLiteral("删除分组")),
            snapCoveText(QStringLiteral("clipboard.group.deleteConfirm"),
                         QStringLiteral("删除分组只会移除分组，不会删除其中的剪贴项。继续吗？"))) !=
        QMessageBox::Yes)
    {
        return;
    }
    QString error;
    if (!snapCoveService_->storage()->removeGroup(snapCoveGroupId_, &error))
    {
        QMessageBox::warning(
            this, snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
            error);
        return;
    }
    snapCoveGroupId_ = 0;
    snapCoveReloadGroups();
}

void SnapCoveQuickPasteWindow::snapCoveMoveSelectedToGroup()
{
    if (!snapCoveService_ || !snapCoveService_->storage())
    {
        return;
    }
    const qint64 id = snapCoveCurrentClipId();
    if (id <= 0)
    {
        return;
    }
    QString error;
    const QVector<SnapCoveClipboardItem> groups = snapCoveService_->storage()->groups(&error);

    QMenu menu(this);
    snapcove::snapCoveApplyRoundedMenu(&menu);
    QAction* ungrouped = menu.addAction(
        snapCoveText(QStringLiteral("clipboard.group.ungrouped"), QStringLiteral("未分组")));
    menu.addSeparator();
    for (const SnapCoveClipboardItem& group : groups)
    {
        QAction* action = menu.addAction(group.text);
        connect(action, &QAction::triggered, this,
                [this, id, group]
                {
                    QString moveError;
                    if (!snapCoveService_->storage()->moveToGroup(id, group.id, &moveError))
                    {
                        QMessageBox::warning(this,
                                             snapCoveText(QStringLiteral("clipboard.error.title"),
                                                          QStringLiteral("剪贴板")),
                                             moveError);
                        return;
                    }
                    snapCoveReloadClips(true);
                });
    }
    menu.addSeparator();
    QAction* create = menu.addAction(
        snapCoveText(QStringLiteral("clipboard.group.new"), QStringLiteral("新建分组…")));

    QAction* chosen = menu.exec(QCursor::pos());
    if (chosen == ungrouped)
    {
        QString moveError;
        if (!snapCoveService_->storage()->moveToGroup(id, 0, &moveError))
        {
            QMessageBox::warning(
                this,
                snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
                moveError);
        }
        else
        {
            snapCoveReloadClips(true);
        }
    }
    else if (chosen == create)
    {
        bool ok = false;
        const QString name = QInputDialog::getText(
            this,
            snapCoveText(QStringLiteral("clipboard.group.newTitle"), QStringLiteral("新建分组")),
            snapCoveText(QStringLiteral("clipboard.group.name"), QStringLiteral("分组名称")),
            QLineEdit::Normal, QString(), &ok);
        if (!ok || name.trimmed().isEmpty())
        {
            return;
        }
        QString createError;
        const qint64 groupId =
            snapCoveService_->storage()->createGroup(name.trimmed(), 0, &createError);
        if (groupId <= 0)
        {
            QMessageBox::warning(
                this,
                snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
                createError);
            return;
        }
        if (!snapCoveService_->storage()->moveToGroup(id, groupId, &createError))
        {
            QMessageBox::warning(
                this,
                snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
                createError);
        }
        snapCoveReloadGroups();
    }
}

void SnapCoveQuickPasteWindow::snapCoveSetSticky(SnapCoveClipboardSticky sticky)
{
    if (!snapCoveService_ || !snapCoveService_->storage())
    {
        return;
    }
    const qint64 id = snapCoveCurrentClipId();
    if (id <= 0)
    {
        return;
    }
    QString error;
    if (!snapCoveService_->storage()->setSticky(id, sticky, &error))
    {
        QMessageBox::warning(
            this, snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
            error);
        return;
    }
    snapCoveReloadClips(true);
}

void SnapCoveQuickPasteWindow::snapCoveToggleDontAutoDelete()
{
    if (!snapCoveService_ || !snapCoveService_->storage())
    {
        return;
    }
    const qint64 id = snapCoveCurrentClipId();
    if (id <= 0)
    {
        return;
    }
    QString error;
    const auto item = snapCoveService_->storage()->item(id, false, &error);
    if (!item)
    {
        return;
    }
    if (!snapCoveService_->storage()->setDontAutoDelete(id, !item->dontAutoDelete, &error))
    {
        QMessageBox::warning(
            this, snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
            error);
        return;
    }
    if (snapCoveStatus_)
    {
        snapCoveStatus_->setText(item->dontAutoDelete
                                     ? snapCoveText(QStringLiteral("clipboard.toast.autoDeleteOn"),
                                                    QStringLiteral("已恢复自动清理"))
                                     : snapCoveText(QStringLiteral("clipboard.toast.autoDeleteOff"),
                                                    QStringLiteral("已设置永不过期")));
    }
    snapCoveReloadClips(true);
}

void SnapCoveQuickPasteWindow::snapCoveExportSelected()
{
    if (!snapCoveService_ || !snapCoveService_->storage())
    {
        return;
    }
    const qint64 id = snapCoveCurrentClipId();
    if (id <= 0)
    {
        return;
    }
    const QString defaultName =
        QStringLiteral("snapcove_clip_%1")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss")));
    QString path = QFileDialog::getSaveFileName(
        this, snapCoveText(QStringLiteral("clipboard.export.title"), QStringLiteral("导出剪贴项")),
        defaultName,
        snapCoveText(QStringLiteral("clipboard.export.filter"),
                     QStringLiteral("文本文件 (*.txt);;剪贴板数据库 (*.db);;所有文件 (*)")));
    if (path.isEmpty())
    {
        return;
    }

    QString error;
    if (path.endsWith(QStringLiteral(".db"), Qt::CaseInsensitive))
    {
        if (!snapCoveService_->storage()->exportToDatabase({id}, path, &error))
        {
            QMessageBox::warning(
                this,
                snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
                error);
            return;
        }
    }
    else
    {
        if (!path.contains(QLatin1Char('.')))
        {
            path += QStringLiteral(".txt");
        }
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        {
            QMessageBox::warning(
                this,
                snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
                file.errorString());
            return;
        }
        file.write(snapCoveSelectedText().toUtf8());
        file.close();
    }
    if (snapCoveStatus_)
    {
        snapCoveStatus_->setText(snapCoveText(QStringLiteral("clipboard.toast.exported"),
                                              QStringLiteral("已导出剪贴项")));
    }
}

void SnapCoveQuickPasteWindow::snapCoveImportClips()
{
    if (!snapCoveService_ || !snapCoveService_->storage())
    {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(
        this, snapCoveText(QStringLiteral("clipboard.import.title"), QStringLiteral("导入剪贴项")),
        QString(),
        snapCoveText(QStringLiteral("clipboard.databaseFilter"),
                     QStringLiteral("剪贴板数据库 (*.db);;所有文件 (*)")));
    if (path.isEmpty())
    {
        return;
    }
    QString error;
    if (!snapCoveService_->storage()->importFromDatabase(path, false, &error))
    {
        QMessageBox::warning(
            this, snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
            error);
        return;
    }
    snapCoveReloadGroups();
    if (snapCoveStatus_)
    {
        snapCoveStatus_->setText(snapCoveText(QStringLiteral("clipboard.toast.imported"),
                                              QStringLiteral("已导入剪贴项")));
    }
}

void SnapCoveQuickPasteWindow::snapCoveBackupDatabase()
{
    if (!snapCoveService_ || !snapCoveService_->storage())
    {
        return;
    }
    const QString suggested =
        QStringLiteral("snapcove_cut_backup_%1.db")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss")));
    const QString path = QFileDialog::getSaveFileName(
        this,
        snapCoveText(QStringLiteral("clipboard.backup.title"), QStringLiteral("备份剪贴板数据库")),
        suggested,
        snapCoveText(QStringLiteral("clipboard.databaseFilter"),
                     QStringLiteral("剪贴板数据库 (*.db);;所有文件 (*)")));
    if (path.isEmpty())
    {
        return;
    }
    QString error;
    if (!snapCoveService_->storage()->backupTo(path, &error))
    {
        QMessageBox::warning(
            this, snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
            error);
        return;
    }
    if (snapCoveStatus_)
    {
        snapCoveStatus_->setText(snapCoveText(QStringLiteral("clipboard.toast.backedUp"),
                                              QStringLiteral("数据库已备份")));
    }
}

void SnapCoveQuickPasteWindow::snapCoveRestoreDatabase()
{
    if (!snapCoveService_ || !snapCoveService_->storage())
    {
        return;
    }
    const QString path = QFileDialog::getOpenFileName(
        this,
        snapCoveText(QStringLiteral("clipboard.restore.title"), QStringLiteral("恢复剪贴板数据库")),
        QString(),
        snapCoveText(QStringLiteral("clipboard.databaseFilter"),
                     QStringLiteral("剪贴板数据库 (*.db);;所有文件 (*)")));
    if (path.isEmpty())
    {
        return;
    }
    if (QMessageBox::question(
            this,
            snapCoveText(QStringLiteral("clipboard.restore.title"),
                         QStringLiteral("恢复剪贴板数据库")),
            snapCoveText(QStringLiteral("clipboard.restore.confirm"),
                         QStringLiteral("恢复会覆盖当前剪贴板数据库，当前内容将丢失。继续吗？"))) !=
        QMessageBox::Yes)
    {
        return;
    }
    QString error;
    if (!snapCoveService_->storage()->restoreFrom(path, &error))
    {
        QMessageBox::warning(
            this, snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
            error);
        return;
    }
    snapCoveGroupId_ = 0;
    snapCoveReloadGroups();
}

void SnapCoveQuickPasteWindow::snapCoveShowStatistics()
{
    if (!snapCoveService_ || !snapCoveService_->storage())
    {
        return;
    }
    QDialog dialog(this);
    dialog.setWindowTitle(
        snapCoveText(QStringLiteral("clipboard.stats.title"), QStringLiteral("剪贴板统计")));
    dialog.resize(540, 560);
    auto* layout = new QVBoxLayout(&dialog);
    auto* statsLabel = new QLabel(&dialog);
    statsLabel->setWordWrap(true);
    statsLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(statsLabel);

    const auto refreshStats = [this, statsLabel]
    {
        QString statsError;
        const SnapCoveClipboardStats stats = snapCoveService_->storage()->stats(&statsError);
        if (!statsError.isEmpty())
        {
            statsLabel->setText(statsError);
            return;
        }
        const auto row = [](const QString& label, const QString& value)
        {
            return QStringLiteral("<tr><td style=\"padding:2px 14px 2px 0;\"><b>%1</b></td>"
                                  "<td style=\"padding:2px 0;\">%2</td></tr>")
                .arg(label, value);
        };
        QString html = QStringLiteral("<table style=\"border-collapse:collapse;\">");
        html += row(snapCoveText(QStringLiteral("clipboard.stats.items"), QStringLiteral("剪贴项")),
                    QString::number(stats.itemCount));
        html += row(snapCoveText(QStringLiteral("clipboard.stats.groups"), QStringLiteral("分组")),
                    QString::number(stats.groupCount));
        html +=
            row(snapCoveText(QStringLiteral("clipboard.stats.formats"), QStringLiteral("格式数据")),
                QString::number(stats.formatCount));
        html +=
            row(snapCoveText(QStringLiteral("clipboard.stats.data"), QStringLiteral("数据大小")),
                snapCoveFormatBytes(stats.dataBytes));
        html += row(
            snapCoveText(QStringLiteral("clipboard.stats.database"), QStringLiteral("数据库大小")),
            snapCoveFormatBytes(stats.databaseBytes));
        html += row(
            snapCoveText(QStringLiteral("clipboard.stats.totalCopies"), QStringLiteral("累计复制")),
            QString::number(stats.totalCopies));
        html += row(
            snapCoveText(QStringLiteral("clipboard.stats.totalPastes"), QStringLiteral("累计粘贴")),
            QString::number(stats.totalPastes));
        html += row(
            snapCoveText(QStringLiteral("clipboard.stats.tripCopies"), QStringLiteral("本次复制")),
            QString::number(stats.tripCopies));
        html += row(
            snapCoveText(QStringLiteral("clipboard.stats.tripPastes"), QStringLiteral("本次粘贴")),
            QString::number(stats.tripPastes));
        html += row(
            snapCoveText(QStringLiteral("clipboard.stats.deleted"), QStringLiteral("已删除记录")),
            QString::number(stats.deletedCount));
        html += row(
            snapCoveText(QStringLiteral("clipboard.stats.lastLaunch"), QStringLiteral("上次启动")),
            stats.lastLaunchAt.isValid()
                ? stats.lastLaunchAt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                : QStringLiteral("未知"));
        html += row(
            snapCoveText(QStringLiteral("clipboard.stats.lastVersion"), QStringLiteral("上次版本")),
            stats.lastLaunchVersion.isEmpty() ? QStringLiteral("未知") : stats.lastLaunchVersion);
        html += QStringLiteral("</table>");
        statsLabel->setText(html);
    };
    refreshStats();

    layout->addStretch(1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    auto* removeUnused =
        buttons->addButton(snapCoveText(QStringLiteral("clipboard.stats.removeUnused"),
                                        QStringLiteral("删除未使用的剪贴项")),
                           QDialogButtonBox::ActionRole);
    auto* purgeDeleted =
        buttons->addButton(snapCoveText(QStringLiteral("clipboard.stats.purgeDeleted"),
                                        QStringLiteral("清理已删除数据")),
                           QDialogButtonBox::ActionRole);
    auto* compact = buttons->addButton(
        snapCoveText(QStringLiteral("clipboard.stats.compact"), QStringLiteral("压缩数据库")),
        QDialogButtonBox::ActionRole);
    auto* fixupSticky =
        buttons->addButton(snapCoveText(QStringLiteral("clipboard.stats.fixupSticky"),
                                        QStringLiteral("修复固定项排序")),
                           QDialogButtonBox::ActionRole);
    auto* resetTrip = buttons->addButton(
        snapCoveText(QStringLiteral("clipboard.stats.resetTrip"), QStringLiteral("重置本次统计")),
        QDialogButtonBox::ResetRole);
    connect(
        removeUnused, &QPushButton::clicked, &dialog,
        [this, &dialog, refreshStats]
        {
            if (QMessageBox::question(
                    &dialog,
                    snapCoveText(QStringLiteral("clipboard.stats.removeUnused"),
                                 QStringLiteral("删除未使用的剪贴项")),
                    snapCoveText(QStringLiteral("clipboard.stats.removeUnusedConfirm"),
                                 QStringLiteral("删除所有没有任何格式数据的空剪贴项。继续吗？"))) !=
                QMessageBox::Yes)
            {
                return;
            }
            QString error;
            const qint64 removed = snapCoveService_->storage()->removeUnused(&error);
            if (!error.isEmpty())
            {
                QMessageBox::warning(
                    &dialog,
                    snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
                    error);
                return;
            }
            QMessageBox::information(&dialog,
                                     snapCoveText(QStringLiteral("clipboard.stats.removeUnused"),
                                                  QStringLiteral("删除未使用的剪贴项")),
                                     snapCoveText(QStringLiteral("clipboard.stats.removedCount"),
                                                  QStringLiteral("已删除 %1 个剪贴项。"))
                                         .arg(removed));
            refreshStats();
            snapCoveReloadClips(true);
        });
    connect(
        purgeDeleted, &QPushButton::clicked, &dialog,
        [this, &dialog, refreshStats]
        {
            if (QMessageBox::question(
                    &dialog,
                    snapCoveText(QStringLiteral("clipboard.stats.purgeDeleted"),
                                 QStringLiteral("清理已删除数据")),
                    snapCoveText(
                        QStringLiteral("clipboard.stats.purgeDeletedConfirm"),
                        QStringLiteral("永久清理已删除剪贴项留下的数据和归档记录。继续吗？"))) !=
                QMessageBox::Yes)
            {
                return;
            }
            QString error;
            const qint64 purged = snapCoveService_->storage()->purgeDeletedData(&error);
            if (!error.isEmpty())
            {
                QMessageBox::warning(
                    &dialog,
                    snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
                    error);
                return;
            }
            QMessageBox::information(&dialog,
                                     snapCoveText(QStringLiteral("clipboard.stats.purgeDeleted"),
                                                  QStringLiteral("清理已删除数据")),
                                     snapCoveText(QStringLiteral("clipboard.stats.purgedCount"),
                                                  QStringLiteral("已清理 %1 条归档记录。"))
                                         .arg(purged));
            refreshStats();
        });
    connect(
        compact, &QPushButton::clicked, &dialog,
        [this, &dialog, refreshStats]
        {
            if (QMessageBox::question(
                    &dialog,
                    snapCoveText(QStringLiteral("clipboard.stats.compact"),
                                 QStringLiteral("压缩数据库")),
                    snapCoveText(
                        QStringLiteral("clipboard.stats.compactConfirm"),
                        QStringLiteral(
                            "VACUUM 可能需要较长时间，并临时占用约两倍数据库空间。继续吗？"))) !=
                QMessageBox::Yes)
            {
                return;
            }
            QString error;
            if (!snapCoveService_->storage()->vacuum(&error))
            {
                QMessageBox::warning(
                    &dialog,
                    snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")),
                    error);
                return;
            }
            QMessageBox::information(&dialog,
                                     snapCoveText(QStringLiteral("clipboard.stats.compact"),
                                                  QStringLiteral("压缩数据库")),
                                     snapCoveText(QStringLiteral("clipboard.stats.compacted"),
                                                  QStringLiteral("数据库已压缩。")));
            refreshStats();
        });
    connect(fixupSticky, &QPushButton::clicked, &dialog,
            [this, &dialog]
            {
                QString error;
                if (!snapCoveService_->storage()->fixupStickyOrder(&error))
                {
                    QMessageBox::warning(&dialog,
                                         snapCoveText(QStringLiteral("clipboard.error.title"),
                                                      QStringLiteral("剪贴板")),
                                         error);
                    return;
                }
                QMessageBox::information(&dialog,
                                         snapCoveText(QStringLiteral("clipboard.stats.fixupSticky"),
                                                      QStringLiteral("修复固定项排序")),
                                         snapCoveText(QStringLiteral("clipboard.stats.fixedSticky"),
                                                      QStringLiteral("固定项排序已重新编号。")));
                snapCoveReloadClips(true);
            });
    connect(resetTrip, &QPushButton::clicked, &dialog,
            [this, &dialog, refreshStats]
            {
                QString error;
                if (!snapCoveService_->storage()->resetTripStats(&error))
                {
                    QMessageBox::warning(&dialog,
                                         snapCoveText(QStringLiteral("clipboard.error.title"),
                                                      QStringLiteral("剪贴板")),
                                         error);
                    return;
                }
                refreshStats();
            });
    auto* reset = buttons->addButton(
        snapCoveText(QStringLiteral("clipboard.stats.reset"), QStringLiteral("重置累计统计")),
        QDialogButtonBox::ResetRole);
    connect(reset, &QPushButton::clicked, &dialog,
            [this, &dialog, refreshStats]
            {
                if (QMessageBox::question(
                        &dialog,
                        snapCoveText(QStringLiteral("clipboard.stats.reset"),
                                     QStringLiteral("重置统计")),
                        snapCoveText(QStringLiteral("clipboard.stats.resetConfirm"),
                                     QStringLiteral("确定清零累计复制/粘贴统计吗？"))) !=
                    QMessageBox::Yes)
                {
                    return;
                }
                QString resetError;
                if (!snapCoveService_->storage()->resetStats(&resetError))
                {
                    QMessageBox::warning(&dialog,
                                         snapCoveText(QStringLiteral("clipboard.error.title"),
                                                      QStringLiteral("剪贴板")),
                                         resetError);
                    return;
                }
                refreshStats();
            });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.exec();
}

void SnapCoveQuickPasteWindow::snapCoveShowCopyBuffers()
{
    if (!snapCoveService_ || !snapCoveService_->storage())
    {
        return;
    }
    const qint64 currentId = snapCoveCurrentClipId();

    QDialog dialog(this);
    dialog.setWindowTitle(
        snapCoveText(QStringLiteral("clipboard.buffers.title"), QStringLiteral("复制缓冲")));
    dialog.resize(560, 330);
    auto* layout = new QVBoxLayout(&dialog);
    auto* grid = new QGridLayout();
    QVector<QLabel*> previews;
    for (int slot = 1; slot <= 5; ++slot)
    {
        auto* label = new QLabel(
            snapCoveText(QStringLiteral("clipboard.buffers.slot"), QStringLiteral("缓冲 %1"))
                .arg(slot));
        QFont font = label->font();
        font.setWeight(QFont::DemiBold);
        label->setFont(font);
        grid->addWidget(label, slot - 1, 0);

        const qint64 clipId = snapCoveService_->storage()->copyBufferClip(slot, nullptr);
        const QString preview =
            clipId > 0
                ? snapCoveClipboardShortPreview(snapCoveService_->plainText(clipId))
                : snapCoveText(QStringLiteral("clipboard.buffers.empty"), QStringLiteral("(空)"));
        auto* previewLabel = new QLabel(preview);
        previewLabel->setWordWrap(false);
        previews.append(previewLabel);
        grid->addWidget(previewLabel, slot - 1, 1);

        auto* saveButton = new QPushButton(
            snapCoveText(QStringLiteral("clipboard.buffers.save"), QStringLiteral("存入当前")),
            &dialog);
        saveButton->setEnabled(currentId > 0);
        auto* pasteButton = new QPushButton(
            snapCoveText(QStringLiteral("clipboard.buffers.paste"), QStringLiteral("粘贴")),
            &dialog);
        pasteButton->setEnabled(clipId > 0);
        auto* clearButton = new QPushButton(
            snapCoveText(QStringLiteral("clipboard.buffers.clear"), QStringLiteral("清除")),
            &dialog);
        clearButton->setEnabled(clipId > 0);
        grid->addWidget(saveButton, slot - 1, 2);
        grid->addWidget(pasteButton, slot - 1, 3);
        grid->addWidget(clearButton, slot - 1, 4);

        connect(saveButton, &QPushButton::clicked, &dialog,
                [this, slot, currentId]
                {
                    QString error;
                    if (snapCoveService_->storage()->assignCopyBuffer(slot, currentId, &error))
                    {
                        QMessageBox::information(
                            this,
                            snapCoveText(QStringLiteral("clipboard.buffers.title"),
                                         QStringLiteral("复制缓冲")),
                            snapCoveText(QStringLiteral("clipboard.buffers.saved"),
                                         QStringLiteral("已存入缓冲 %1"))
                                .arg(slot));
                    }
                    else if (!error.isEmpty())
                    {
                        QMessageBox::warning(this,
                                             snapCoveText(QStringLiteral("clipboard.error.title"),
                                                          QStringLiteral("剪贴板")),
                                             error);
                    }
                });
        connect(
            pasteButton, &QPushButton::clicked, &dialog,
            [this, slot, &dialog]
            {
                const qint64 id = snapCoveService_->storage()->copyBufferClip(slot, nullptr);
                if (id <= 0)
                {
                    return;
                }
                dialog.accept();
                snapCoveHideQuickPaste();
                QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
                QString error;
                if (!snapCoveService_->pasteClip(id, SnapCoveClipboardPasteMode::Paste, &error) &&
                    !error.isEmpty())
                {
                    QMessageBox::warning(nullptr,
                                         snapCoveText(QStringLiteral("clipboard.error.title"),
                                                      QStringLiteral("剪贴板")),
                                         error);
                }
            });
        connect(clearButton, &QPushButton::clicked, &dialog,
                [this, slot]
                {
                    QString error;
                    snapCoveService_->storage()->assignCopyBuffer(slot, -1, &error);
                    QMessageBox::information(
                        this,
                        snapCoveText(QStringLiteral("clipboard.buffers.title"),
                                     QStringLiteral("复制缓冲")),
                        snapCoveText(QStringLiteral("clipboard.buffers.cleared"),
                                     QStringLiteral("已清除缓冲 %1"))
                            .arg(slot));
                });
    }
    layout->addLayout(grid);
    layout->addStretch(1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    dialog.exec();
}

void SnapCoveQuickPasteWindow::snapCoveApplyTextTransform(int transform)
{
    if (!snapCoveService_)
    {
        return;
    }
    const qint64 id = snapCoveCurrentClipId();
    if (id <= 0)
    {
        return;
    }
    const QString text = snapCoveService_->plainText(id);
    QString transformed;
    switch (transform)
    {
    case 0:
        transformed = snapCoveClipboardTransforms::upper(text);
        break;
    case 1:
        transformed = snapCoveClipboardTransforms::lower(text);
        break;
    case 2:
        transformed = snapCoveClipboardTransforms::capitalize(text);
        break;
    case 3:
        transformed = snapCoveClipboardTransforms::sentenceCase(text);
        break;
    case 4:
        transformed = snapCoveClipboardTransforms::invertCase(text);
        break;
    case 5:
        transformed = snapCoveClipboardTransforms::trimWhitespace(text);
        break;
    case 6:
        transformed = snapCoveClipboardTransforms::removeLineFeeds(text);
        break;
    case 7:
        transformed = snapCoveClipboardTransforms::addLineFeeds(text, 1);
        break;
    case 8:
        transformed = snapCoveClipboardTransforms::appendCurrentTime(text);
        break;
    case 9:
        transformed = snapCoveClipboardTransforms::slugify(text);
        break;
    case 10:
        transformed = snapCoveClipboardTransforms::camelCase(text);
        break;
    case 11:
        transformed = snapCoveClipboardTransforms::typoglycemia(text);
        break;
    default:
        return;
    }
    if (transformed.isEmpty())
    {
        return;
    }
    snapCoveHideQuickPaste();
    QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    QString error;
    if (!snapCoveService_->pasteClipWithText(id, SnapCoveClipboardPasteMode::PastePlainText,
                                             transformed, &error) &&
        !error.isEmpty())
    {
        QMessageBox::warning(
            nullptr,
            snapCoveText(QStringLiteral("clipboard.error.title"), QStringLiteral("剪贴板")), error);
    }
}

void SnapCoveQuickPasteWindow::snapCoveShowContextMenu(const QPoint& position)
{
    QMenu menu(this);
    snapcove::snapCoveApplyRoundedMenu(&menu);
    const qint64 id = snapCoveCurrentClipId();
    QString error;
    std::optional<SnapCoveClipboardItem> item;
    if (id > 0 && snapCoveService_ && snapCoveService_->storage())
    {
        item = snapCoveService_->storage()->item(id, false, &error);
    }

    const auto addClipActions = [this, &menu, id]
    {
        QAction* paste = menu.addAction(
            snapCoveText(QStringLiteral("clipboard.action.paste"), QStringLiteral("粘贴")));
        paste->setShortcut(QKeySequence(Qt::Key_Return));
        QAction* plain = menu.addAction(snapCoveText(QStringLiteral("clipboard.action.pastePlain"),
                                                     QStringLiteral("粘贴为纯文本")));
        plain->setShortcut(QKeySequence(QStringLiteral("Shift+Return")));
        QAction* copy = menu.addAction(
            snapCoveText(QStringLiteral("clipboard.action.copy"), QStringLiteral("复制")));
        copy->setShortcut(QKeySequence(QStringLiteral("Ctrl+Return")));
        QAction* keepOrder =
            menu.addAction(snapCoveText(QStringLiteral("clipboard.action.pasteKeepOrder"),
                                        QStringLiteral("粘贴（不改变顺序）")));
        QAction* edit = menu.addAction(
            snapCoveText(QStringLiteral("clipboard.action.edit"), QStringLiteral("编辑…")));
        QAction* properties = menu.addAction(
            snapCoveText(QStringLiteral("clipboard.action.properties"), QStringLiteral("属性…")));
        QAction* rename = menu.addAction(snapCoveText(QStringLiteral("clipboard.action.rename"),
                                                      QStringLiteral("编辑快速粘贴文本…")));
        QAction* remove = menu.addAction(
            snapCoveText(QStringLiteral("clipboard.action.delete"), QStringLiteral("删除")));
        QAction* deleteData = menu.addAction(snapCoveText(
            QStringLiteral("clipboard.action.deleteData"), QStringLiteral("删除剪贴数据…")));
        QAction* compare = menu.addAction(snapCoveText(QStringLiteral("clipboard.action.compare"),
                                                       QStringLiteral("与当前剪贴板比较…")));
        QAction* filter = menu.addAction(snapCoveText(QStringLiteral("clipboard.action.filter"),
                                                      QStringLiteral("筛选此剪贴项")));
        paste->setEnabled(id > 0);
        plain->setEnabled(id > 0);
        copy->setEnabled(id > 0);
        keepOrder->setEnabled(id > 0);
        edit->setEnabled(id > 0);
        properties->setEnabled(id > 0);
        rename->setEnabled(id > 0);
        remove->setEnabled(id > 0);
        deleteData->setEnabled(id > 0);
        compare->setEnabled(id > 0);
        filter->setEnabled(id > 0);
        connect(paste, &QAction::triggered, this,
                [this] { snapCovePasteSelected(SnapCoveClipboardPasteMode::Paste); });
        connect(plain, &QAction::triggered, this,
                [this] { snapCovePasteSelected(SnapCoveClipboardPasteMode::PastePlainText); });
        connect(copy, &QAction::triggered, this, [this] { snapCoveCopySelected(); });
        connect(keepOrder, &QAction::triggered, this,
                [this] { snapCovePasteSelected(SnapCoveClipboardPasteMode::PasteKeepOrder); });
        connect(edit, &QAction::triggered, this, [this] { snapCoveEditSelected(); });
        connect(properties, &QAction::triggered, this, [this] { snapCoveShowClipProperties(); });
        connect(
            rename, &QAction::triggered, this,
            [this]
            {
                const qint64 current = snapCoveCurrentClipId();
                if (current <= 0)
                {
                    return;
                }
                QString loadError;
                const auto clip = snapCoveService_->storage()->item(current, false, &loadError);
                if (!clip)
                {
                    return;
                }
                bool ok = false;
                const QString text = QInputDialog::getText(
                    this,
                    snapCoveText(QStringLiteral("clipboard.action.rename"),
                                 QStringLiteral("编辑快速粘贴文本")),
                    snapCoveText(QStringLiteral("clipboard.action.renameLabel"),
                                 QStringLiteral("快速粘贴文本")),
                    QLineEdit::Normal, clip->quickPasteText, &ok);
                if (!ok)
                {
                    return;
                }
                QString updateError;
                if (!snapCoveService_->storage()->setQuickPasteText(current, text, &updateError) &&
                    !updateError.isEmpty())
                {
                    QMessageBox::warning(this,
                                         snapCoveText(QStringLiteral("clipboard.error.title"),
                                                      QStringLiteral("剪贴板")),
                                         updateError);
                }
                snapCoveReloadClips(true);
            });
        connect(remove, &QAction::triggered, this, [this] { snapCoveDeleteSelected(); });
        connect(deleteData, &QAction::triggered, this, [this] { snapCoveDeleteClipData(); });
        connect(compare, &QAction::triggered, this, [this] { snapCoveCompareWithClipboard(); });
        connect(filter, &QAction::triggered, this, [this] { snapCoveFilterOnSelected(); });
        menu.addSeparator();
    };

    if (id > 0)
    {
        addClipActions();
    }

    QAction* pasteNow = menu.addAction(
        snapCoveText(QStringLiteral("clipboard.action.new"), QStringLiteral("新建剪贴项…")));
    QAction* capture = menu.addAction(snapCoveText(QStringLiteral("clipboard.action.saveClipboard"),
                                                   QStringLiteral("保存当前剪贴板")));
    connect(pasteNow, &QAction::triggered, this, [this] { snapCoveCreateNewClip(); });
    connect(capture, &QAction::triggered, this,
            [this]
            {
                QString captureError;
                const qint64 newId = snapCoveService_->captureNow(&captureError);
                if (newId <= 0 && !captureError.isEmpty() && snapCoveStatus_)
                {
                    snapCoveStatus_->setText(captureError);
                }
                else if (newId > 0)
                {
                    snapCovePendingSelectId_ = newId;
                    snapCoveReloadClips(true);
                }
            });
    menu.addSeparator();

    if (id > 0)
    {
        const bool sticky = item && item->stickyClipOrder != SnapCoveClipboardInvalidSticky;
        QMenu* reorderMenu = menu.addMenu(
            snapCoveText(QStringLiteral("clipboard.action.reorder"), QStringLiteral("重新排序")));
        QAction* moveUp = reorderMenu->addAction(
            snapCoveText(QStringLiteral("clipboard.action.moveUp"), QStringLiteral("上移")));
        QAction* moveDown = reorderMenu->addAction(
            snapCoveText(QStringLiteral("clipboard.action.moveDown"), QStringLiteral("下移")));
        QAction* moveTop = reorderMenu->addAction(
            snapCoveText(QStringLiteral("clipboard.action.moveTop"), QStringLiteral("移到顶部")));
        QAction* moveBottom = reorderMenu->addAction(snapCoveText(
            QStringLiteral("clipboard.action.moveBottom"), QStringLiteral("移到底部")));
        moveUp->setEnabled(!sticky);
        moveDown->setEnabled(!sticky);
        moveTop->setEnabled(!sticky);
        moveBottom->setEnabled(!sticky);
        if (sticky)
        {
            const QString reason =
                snapCoveText(QStringLiteral("clipboard.action.reorderStickyDisabled"),
                             QStringLiteral("固定项不支持排序"));
            moveUp->setToolTip(reason);
            moveDown->setToolTip(reason);
            moveTop->setToolTip(reason);
            moveBottom->setToolTip(reason);
        }
        connect(moveUp, &QAction::triggered, this,
                [this] { snapCoveReorderSelected(SnapCoveClipboardMove::Up); });
        connect(moveDown, &QAction::triggered, this,
                [this] { snapCoveReorderSelected(SnapCoveClipboardMove::Down); });
        connect(moveTop, &QAction::triggered, this,
                [this] { snapCoveReorderSelected(SnapCoveClipboardMove::Top); });
        connect(moveBottom, &QAction::triggered, this,
                [this] { snapCoveReorderSelected(SnapCoveClipboardMove::Bottom); });

        QMenu* stickyMenu = menu.addMenu(
            snapCoveText(QStringLiteral("clipboard.action.sticky"), QStringLiteral("固定")));
        QAction* stickyTop = stickyMenu->addAction(snapCoveText(
            QStringLiteral("clipboard.action.stickyTop"), QStringLiteral("固定到顶部")));
        QAction* stickyLast = stickyMenu->addAction(snapCoveText(
            QStringLiteral("clipboard.action.stickyLast"), QStringLiteral("固定到底部")));
        QAction* stickyReplace = stickyMenu->addAction(snapCoveText(
            QStringLiteral("clipboard.action.stickyReplaceTop"), QStringLiteral("替换顶部固定项")));
        QAction* stickyNone = stickyMenu->addAction(snapCoveText(
            QStringLiteral("clipboard.action.stickyNone"), QStringLiteral("取消固定")));
        connect(stickyTop, &QAction::triggered, this,
                [this] { snapCoveSetSticky(SnapCoveClipboardSticky::Top); });
        connect(stickyLast, &QAction::triggered, this,
                [this] { snapCoveSetSticky(SnapCoveClipboardSticky::Last); });
        connect(stickyReplace, &QAction::triggered, this,
                [this] { snapCoveSetSticky(SnapCoveClipboardSticky::ReplaceTop); });
        connect(stickyNone, &QAction::triggered, this,
                [this] { snapCoveSetSticky(SnapCoveClipboardSticky::None); });

        QAction* keep = menu.addAction(snapCoveText(QStringLiteral("clipboard.action.noAutoDelete"),
                                                    QStringLiteral("永不过期")));
        keep->setCheckable(true);
        keep->setChecked(item && item->dontAutoDelete);
        connect(keep, &QAction::triggered, this, [this] { snapCoveToggleDontAutoDelete(); });

        menu.addAction(snapCoveText(QStringLiteral("clipboard.action.moveGroup"),
                                    QStringLiteral("移动到分组…")),
                       this, [this] { snapCoveMoveSelectedToGroup(); });

        QMenu* bufferMenu = menu.addMenu(
            snapCoveText(QStringLiteral("clipboard.action.buffers"), QStringLiteral("复制缓冲")));
        for (int slot = 1; slot <= 5; ++slot)
        {
            QAction* save =
                bufferMenu->addAction(snapCoveText(QStringLiteral("clipboard.buffers.saveSlot"),
                                                   QStringLiteral("存入缓冲 %1"))
                                          .arg(slot));
            connect(save, &QAction::triggered, this,
                    [this, slot]
                    {
                        const qint64 current = snapCoveCurrentClipId();
                        QString bufferError;
                        snapCoveService_->storage()->assignCopyBuffer(slot, current, &bufferError);
                    });
            QAction* take =
                bufferMenu->addAction(snapCoveText(QStringLiteral("clipboard.buffers.pasteSlot"),
                                                   QStringLiteral("粘贴缓冲 %1"))
                                          .arg(slot));
            connect(take, &QAction::triggered, this,
                    [this, slot]
                    {
                        const qint64 bufferId =
                            snapCoveService_->storage()->copyBufferClip(slot, nullptr);
                        if (bufferId <= 0)
                        {
                            return;
                        }
                        snapCoveHideQuickPaste();
                        QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
                        QString bufferError;
                        snapCoveService_->pasteClip(bufferId, SnapCoveClipboardPasteMode::Paste,
                                                    &bufferError);
                    });
            if (slot < 5)
            {
                bufferMenu->addSeparator();
            }
        }

        QMenu* transformMenu = menu.addMenu(
            snapCoveText(QStringLiteral("clipboard.action.transform"), QStringLiteral("文本转换")));
        const QVector<QPair<int, QString>> transforms = {
            {0, QStringLiteral("全部大写")},     {1, QStringLiteral("全部小写")},
            {2, QStringLiteral("首字母大写")},   {3, QStringLiteral("句首大写")},
            {4, QStringLiteral("反转大小写")},   {5, QStringLiteral("去除首尾空白")},
            {6, QStringLiteral("删除换行")},     {7, QStringLiteral("加一个换行")},
            {8, QStringLiteral("追加当前时间")}, {9, QStringLiteral("Slugify")},
            {10, QStringLiteral("CamelCase")},   {11, QStringLiteral("Typoglycemia")}};
        for (const auto& transform : transforms)
        {
            connect(transformMenu->addAction(transform.second), &QAction::triggered, this,
                    [this, code = transform.first] { snapCoveApplyTextTransform(code); });
        }

        QMenu* exportMenu = menu.addMenu(snapCoveText(QStringLiteral("clipboard.action.exportMenu"),
                                                      QStringLiteral("导出 / 导入")));
        exportMenu->addAction(
            snapCoveText(QStringLiteral("clipboard.action.export"), QStringLiteral("导出剪贴项…")),
            this, [this] { snapCoveExportSelected(); });
        exportMenu->addAction(snapCoveText(QStringLiteral("clipboard.action.exportImage"),
                                           QStringLiteral("导出为图片…")),
                              this, [this] { snapCoveExportSelectedImage(); });
        exportMenu->addAction(snapCoveText(QStringLiteral("clipboard.action.importFiles"),
                                           QStringLiteral("导入文件内容…")),
                              this, [this] { snapCoveImportFileContents(); });
        menu.addSeparator();
    }

    QMenu* databaseMenu = menu.addMenu(
        snapCoveText(QStringLiteral("clipboard.action.databaseMenu"), QStringLiteral("数据库")));
    databaseMenu->addAction(
        snapCoveText(QStringLiteral("clipboard.action.import"), QStringLiteral("导入剪贴项…")),
        this, [this] { snapCoveImportClips(); });
    databaseMenu->addAction(
        snapCoveText(QStringLiteral("clipboard.action.backup"), QStringLiteral("备份数据库…")),
        this, [this] { snapCoveBackupDatabase(); });
    databaseMenu->addAction(
        snapCoveText(QStringLiteral("clipboard.action.restore"), QStringLiteral("恢复数据库…")),
        this, [this] { snapCoveRestoreDatabase(); });
    databaseMenu->addAction(
        snapCoveText(QStringLiteral("clipboard.action.stats"), QStringLiteral("统计…")), this,
        [this] { snapCoveShowStatistics(); });
    menu.addAction(
        snapCoveText(QStringLiteral("clipboard.buffers.manage"), QStringLiteral("复制缓冲管理…")),
        this, [this] { snapCoveShowCopyBuffers(); });
    menu.addSeparator();
    menu.addAction(
        snapCoveText(QStringLiteral("clipboard.action.settings"), QStringLiteral("设置…")), this,
        [this] { emit snapCoveSettingsRequested(); });

    menu.exec(position);
}

void SnapCoveQuickPasteWindow::snapCoveShowNearCursor()
{
    snapCoveShowNearAnchor(QRect());
}

void SnapCoveQuickPasteWindow::snapCoveShowNearAnchor(const QRect& anchorPhysical)
{
    if (!snapCoveService_)
    {
        return;
    }
    if (snapCoveService_->paste() && snapCoveService_->paste()->targetWindow() == 0)
    {
        snapCoveService_->rememberTargetWindow();
    }

    snapCoveApplyTheme();
    if (isVisible())
    {
        snapCoveReloadGroups();
    }

    const bool visible = isVisible();
    if (!visible)
    {

        snapCoveRestoreGeometry();
    }
    const QRect anchorDip = snapCovePhysicalRectToDip(anchorPhysical);
    if (!visible && anchorDip.isValid())
    {
        QScreen* screen = QGuiApplication::screenAt(anchorDip.center());
        if (!screen)
        {
            screen = QGuiApplication::primaryScreen();
        }
        if (screen)
        {
            const QRect available = screen->availableGeometry();
            constexpr int gap = 12;
            int x = anchorDip.left();
            int y = anchorDip.bottom() + gap;
            if (y + height() > available.bottom())
            {
                y = anchorDip.top() - height() - gap;
            }
            if (x + width() > available.right())
            {
                x = anchorDip.right() - width();
            }
            x = snapCoveClampToAvailableX(x, width(), available);
            y = snapCoveClampToAvailableY(y, height(), available);
            move(x, y);
        }
    }
    else if (!visible)
    {
        const QPoint cursor = QCursor::pos();
        QScreen* screen = QGuiApplication::screenAt(cursor);
        if (!screen)
        {
            screen = QGuiApplication::primaryScreen();
        }
        if (screen)
        {
            const QRect available = screen->availableGeometry();
            int x = cursor.x() + 16;
            int y = cursor.y() + 16;
            if (x + width() > available.right())
            {
                x = cursor.x() - width() - 16;
            }
            if (y + height() > available.bottom())
            {
                y = cursor.y() - height() - 16;
            }
            x = snapCoveClampToAvailableX(x, width(), available);
            y = snapCoveClampToAvailableY(y, height(), available);
            move(x, y);
        }
    }

    snapCovePositionedBeforeShow_ = !visible;
    show();
    const bool alwaysOnTop =
        snapCoveService_->config()
            ? snapCoveConfigValue(snapCoveService_->config(),
                                  QStringLiteral("snapcove.clipboard.quickPaste.alwaysOnTop"), true)
                  .toBool()
            : true;
    snapCoveBringToForeground(this, nullptr, alwaysOnTop);
    QTimer::singleShot(0, this,
                       [this]
                       {
                           if (snapCovePendingSelectId_ > 0)
                           {
                               snapCoveSelectClip(snapCovePendingSelectId_);
                               snapCovePendingSelectId_ = -1;
                           }
                           else if (snapCoveClips_ && snapCoveClips_->count() > 0 &&
                                    snapCoveClips_->currentRow() < 0)
                           {
                               snapCoveClips_->setCurrentRow(0);
                           }

                           if (snapCoveClips_ && snapCoveClips_->count() > 0)
                           {
                               snapCoveClips_->setFocus(Qt::ShortcutFocusReason);
                           }
                       });
}

void SnapCoveQuickPasteWindow::snapCoveRefresh()
{
    snapCoveReloadGroups();
}

void SnapCoveQuickPasteWindow::snapCoveSetPreviewVisible(bool visible)
{
    snapCovePreviewVisible_ = visible;
    if (snapCoveSplitter_ && snapCoveSplitter_->count() > 2)
    {
        snapCoveSplitter_->widget(2)->setVisible(visible);
    }
    if (snapCovePreviewToggle_)
    {
        const QSignalBlocker blocker(snapCovePreviewToggle_);
        snapCovePreviewToggle_->setChecked(visible);
    }
}

bool SnapCoveQuickPasteWindow::snapCovePreviewVisible() const
{
    return snapCovePreviewVisible_;
}

void SnapCoveQuickPasteWindow::snapCoveShowGroups(bool visible)
{
    snapCoveGroupsVisible_ = visible;
    if (snapCoveGroupPanel_)
    {
        snapCoveGroupPanel_->setVisible(visible);
    }
    if (snapCoveGroupsToggle_)
    {
        const QSignalBlocker blocker(snapCoveGroupsToggle_);
        snapCoveGroupsToggle_->setChecked(visible);
    }
}

void SnapCoveQuickPasteWindow::keyPressEvent(QKeyEvent* event)
{
    if (!snapCoveHandleShortcutKey(event))
    {
        QWidget::keyPressEvent(event);
    }
}

bool SnapCoveQuickPasteWindow::snapCoveHandleShortcutKey(QKeyEvent* event)
{
    if (!event)
    {
        return false;
    }

    const int key = event->key();
    const Qt::KeyboardModifiers modifiers = event->modifiers();

    if (key == Qt::Key_Escape)
    {
        snapCoveHideQuickPaste();
        event->accept();
        return true;
    }
    if (key == Qt::Key_F && (modifiers & Qt::ControlModifier))
    {
        if (snapCoveSearch_)
        {
            snapCoveSearch_->setFocus(Qt::ShortcutFocusReason);
            snapCoveSearch_->selectAll();
        }
        event->accept();
        return true;
    }
    if (key == Qt::Key_N && (modifiers & Qt::ControlModifier))
    {
        snapCoveCreateNewClip();
        event->accept();
        return true;
    }
    if (key == Qt::Key_E && (modifiers & Qt::ControlModifier))
    {
        snapCoveEditSelected();
        event->accept();
        return true;
    }
    if (key == Qt::Key_Delete)
    {
        snapCoveDeleteSelected();
        event->accept();
        return true;
    }
    if (key == Qt::Key_F2)
    {
        const qint64 current = snapCoveCurrentClipId();
        if (current > 0 && snapCoveService_)
        {
            QString error;
            const auto item = snapCoveService_->storage()->item(current, false, &error);
            if (item)
            {
                bool ok = false;
                const QString text = QInputDialog::getText(
                    this,
                    snapCoveText(QStringLiteral("clipboard.action.rename"),
                                 QStringLiteral("编辑快速粘贴文本")),
                    snapCoveText(QStringLiteral("clipboard.action.renameLabel"),
                                 QStringLiteral("快速粘贴文本")),
                    QLineEdit::Normal, item->quickPasteText, &ok);
                if (ok)
                {
                    snapCoveService_->storage()->setQuickPasteText(current, text, &error);
                    snapCoveReloadClips(true);
                }
            }
        }
        event->accept();
        return true;
    }
    if (key == Qt::Key_Space)
    {
        snapCoveSetPreviewVisible(!snapCovePreviewVisible_);
        event->accept();
        return true;
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter)
    {
        if (modifiers & Qt::ShiftModifier)
        {
            snapCovePasteSelected(SnapCoveClipboardPasteMode::PastePlainText);
        }
        else if (modifiers & Qt::ControlModifier)
        {
            snapCoveCopySelected();
        }
        else
        {
            snapCovePasteSelected(SnapCoveClipboardPasteMode::Paste);
        }
        event->accept();
        return true;
    }
    if ((modifiers & Qt::ControlModifier) && key >= Qt::Key_1 && key <= Qt::Key_5)
    {
        const int slot = key - Qt::Key_1 + 1;
        const qint64 id = snapCoveService_->storage()->copyBufferClip(slot, nullptr);
        if (id > 0)
        {
            snapCoveHideQuickPaste();
            QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
            QString error;
            snapCoveService_->pasteClip(id, SnapCoveClipboardPasteMode::Paste, &error);
        }
        event->accept();
        return true;
    }

    return false;
}

void SnapCoveQuickPasteWindow::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    snapCoveShownAtMs_ = QDateTime::currentMSecsSinceEpoch();
    if (snapCoveService_)
    {
        snapCoveService_->setQuickPasteVisible(true);
    }
    snapCoveApplyTheme();
    if (!snapCovePositionedBeforeShow_)
    {
        snapCoveRestoreGeometry();
    }
    snapCovePositionedBeforeShow_ = false;
    snapCoveEnsureOnScreen();

    const QScreen* current = screen() ? screen() : QGuiApplication::primaryScreen();
    if (current && snapCoveLastDpr_ <= 0.0)
    {
        snapCoveLastDpr_ = current->devicePixelRatio();
    }
    snapCoveReloadGroups();
}

void SnapCoveQuickPasteWindow::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    snapCovePaintFloatingBar(painter, QRectF(rect()), snapCoveTheme_.surface, snapCoveTheme_.border,
                             QColor(0, 0, 0, 0), 12.0, snapCoveFloatingBarShadowBottom,
                             snapCoveFloatingBarShadowOffset);
}

void SnapCoveQuickPasteWindow::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (!event || event->size().isEmpty() || snapCoveScaleSyncing_)
    {
        return;
    }
    if (snapCoveDragging_ && snapCoveDragUsesSystemMove_ && !snapCoveDragStartGeometry_.isEmpty() &&
        snapCoveSizeJumpedByScale(event->size(), snapCoveDragStartGeometry_.size()))
    {

        if (!snapCovePendingDragSizeRestore_)
        {
            snapCovePendingDragSizeRestore_ = true;
            QTimer::singleShot(
                0, this,
                [this]
                {
                    snapCovePendingDragSizeRestore_ = false;
                    if (!snapCoveDragging_ || snapCoveDragStartGeometry_.isEmpty())
                    {
                        return;
                    }
                    if (!snapCoveSizeJumpedByScale(size(), snapCoveDragStartGeometry_.size()))
                    {
                        return;
                    }
                    snapCoveScaleSyncing_ = true;
                    resize(snapCoveDragStartGeometry_.size());
                    snapCoveScaleSyncing_ = false;
                });
        }
        return;
    }

    const bool settlePending = snapCoveScreenSettleTimer_ && snapCoveScreenSettleTimer_->isActive();
    if (!snapCoveScaleSyncing_ && !snapCoveSettling_ && !snapCoveDragging_ && !settlePending &&
        event && !event->size().isEmpty())
    {

        snapCovePreferredSize_ = event->size();
    }
}

void SnapCoveQuickPasteWindow::hideEvent(QHideEvent* event)
{
    snapCoveSaveGeometry();
    snapCoveEndDrag();
    snapCoveEndResize();
    snapCoveApplyResizeCursor({});
    if (snapCoveScreenSettleTimer_)
    {
        snapCoveScreenSettleTimer_->stop();
    }
    QTimer::singleShot(0, this, [this] { snapCoveApplyPendingAlwaysOnTop(); });
    if (snapCoveSearch_)
    {
        snapCoveSearch_->clearFocus();
    }
    if (snapCoveService_)
    {
        snapCoveService_->setQuickPasteVisible(false);
    }
    QWidget::hideEvent(event);
}

void SnapCoveQuickPasteWindow::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event &&
        (event->type() == QEvent::PaletteChange ||
         event->type() == QEvent::ApplicationPaletteChange || event->type() == QEvent::StyleChange))
    {
        if (snapCoveApplyingTheme_)
        {
            return;
        }
        snapCoveApplyTheme();
    }
}

bool SnapCoveQuickPasteWindow::event(QEvent* event)
{
    if (event && event->type() == QEvent::WindowDeactivate)
    {
        snapCoveScheduleHideOnFocusLoss();
    }
    else if (event && event->type() == QEvent::ScreenChangeInternal)
    {
        snapCoveHandleScreenChange();
    }
    return QWidget::event(event);
}

bool SnapCoveQuickPasteWindow::eventFilter(QObject* watched, QEvent* event)
{
    auto* dragWidget = qobject_cast<QWidget*>(watched);
    if (event && dragWidget && (dragWidget == this || isAncestorOf(dragWidget)))
    {
        if (event->type() == QEvent::MouseButtonPress)
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() == Qt::LeftButton)
            {
                const QPoint local = mapFromGlobal(mouse->globalPosition().toPoint());
                const Qt::Edges edges = snapCoveResizeEdgesAt(local);
                if (snapCoveBeginResize(edges, mouse->globalPosition().toPoint()))
                {
                    return true;
                }
                if (!snapCoveQuickPasteInteractiveTarget(dragWidget, this))
                {
                    snapCoveBeginDrag(mouse->globalPosition().toPoint());
                    return true;
                }
            }
        }
        else if (event->type() == QEvent::MouseMove && snapCoveResizing_)
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (!snapCoveResizeUsesSystem_)
            {
                snapCoveUpdateResize(mouse->globalPosition().toPoint());
            }
            return true;
        }
        else if (event->type() == QEvent::MouseMove && snapCoveDragging_)
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (!snapCoveDragUsesSystemMove_)
            {
                move(mouse->globalPosition().toPoint() - snapCoveDragOffset_);
            }
            return true;
        }
        else if (event->type() == QEvent::MouseMove)
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            const QPoint local = mapFromGlobal(mouse->globalPosition().toPoint());
            snapCoveApplyResizeCursor(snapCoveResizeEdgesAt(local));
        }
        else if ((event->type() == QEvent::MouseButtonRelease ||
                  event->type() == QEvent::NonClientAreaMouseButtonRelease) &&
                 snapCoveResizing_)
        {
            snapCoveEndResize();
            snapCoveEnsureOnScreen();
            return true;
        }
        else if ((event->type() == QEvent::MouseButtonRelease ||
                  event->type() == QEvent::NonClientAreaMouseButtonRelease) &&
                 snapCoveDragging_)
        {
            snapCoveEndDrag();
            snapCoveEnsureOnScreen();
            return true;
        }
        else if (event->type() == QEvent::Leave && dragWidget == this && !snapCoveResizing_ &&
                 !snapCoveDragging_)
        {
            if (!rect().contains(mapFromGlobal(QCursor::pos())))
            {
                snapCoveApplyResizeCursor({});
            }
        }
    }

    if (watched == qApp && event && event->type() == QEvent::ApplicationDeactivate)
    {
        snapCoveScheduleHideOnFocusLoss();
        return QWidget::eventFilter(watched, event);
    }

    if (event && event->type() == QEvent::KeyPress &&
        (watched == this || watched == snapCoveClips_ ||
         (snapCoveClips_ && watched == snapCoveClips_->viewport())))
    {
        if (snapCoveHandleShortcutKey(static_cast<QKeyEvent*>(event)))
        {
            return true;
        }
    }

    if (snapCoveListFade_ && snapCoveClips_ && watched == snapCoveClips_->viewport() && event &&
        event->type() == QEvent::Resize)
    {
        snapCoveUpdateListFade();
    }

    if (watched == snapCoveSearch_ && event && event->type() == QEvent::KeyPress)
    {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Escape)
        {
            snapCoveHideQuickPaste();
            return true;
        }
        if (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter)
        {
            if (keyEvent->modifiers() & Qt::ShiftModifier)
            {
                snapCovePasteSelected(SnapCoveClipboardPasteMode::PastePlainText);
            }
            else if (keyEvent->modifiers() & Qt::ControlModifier)
            {
                snapCoveCopySelected();
            }
            else
            {
                snapCovePasteSelected(SnapCoveClipboardPasteMode::Paste);
            }
            return true;
        }
        if (keyEvent->key() == Qt::Key_Down && snapCoveClips_ && snapCoveClips_->count() > 0)
        {
            if (snapCoveClips_->currentRow() < 0)
            {
                snapCoveClips_->setCurrentRow(0);
            }
            snapCoveClips_->setFocus(Qt::ShortcutFocusReason);
            return true;
        }
    }

    return QWidget::eventFilter(watched, event);
}

void SnapCoveQuickPasteWindow::snapCoveBeginDrag(const QPoint& globalPosition)
{
    if (snapCoveDragging_)
    {
        return;
    }

    snapCoveDragging_ = true;
    snapCoveDragUsesSystemMove_ = false;
    snapCoveDragIdleTicks_ = 0;
    snapCoveDragOffset_ = globalPosition - frameGeometry().topLeft();
    snapCoveDragStartGlobal_ = globalPosition;
    snapCoveDragStartGeometry_ = geometry();
    snapCovePreferredSize_ = geometry().size();
    snapCoveApplyResizeCursor({});

    QWindow* handle = windowHandle();
    if (handle && handle->startSystemMove())
    {
        snapCoveDragUsesSystemMove_ = true;
        if (QScreen* current = screen())
        {
            snapCoveLastDpr_ = current->devicePixelRatio();
        }
    }
    else
    {
        if (QWidget::mouseGrabber() != this)
        {
            grabMouse();
        }
        if (!QApplication::overrideCursor())
        {
            QApplication::setOverrideCursor(Qt::SizeAllCursor);
            snapCoveDragOverrideCursor_ = true;
        }
    }

    if (!snapCoveDragWatchdog_)
    {
        snapCoveDragWatchdog_ = new QTimer(this);
        snapCoveDragWatchdog_->setInterval(40);
        connect(snapCoveDragWatchdog_, &QTimer::timeout, this,
                [this]
                {
                    if (!snapCoveDragging_)
                    {
                        snapCoveStopDragWatchdog();
                        return;
                    }
                    if (!(QGuiApplication::mouseButtons() & Qt::LeftButton))
                    {

                        if (++snapCoveDragIdleTicks_ >= 3)
                        {
                            snapCoveEndDrag();
                            snapCoveEnsureOnScreen();
                        }
                    }
                    else
                    {
                        snapCoveDragIdleTicks_ = 0;
                    }
                });
    }
    snapCoveDragWatchdog_->start();
}

void SnapCoveQuickPasteWindow::snapCoveEndDrag()
{
    snapCoveStopDragWatchdog();
    if (!snapCoveDragging_)
    {
        return;
    }

    if (snapCoveDragUsesSystemMove_)
    {
        snapCoveKeepDragSize();
    }
    snapCoveDragging_ = false;
    snapCoveDragUsesSystemMove_ = false;
    snapCoveDragIdleTicks_ = 0;
    if (QWidget::mouseGrabber() == this)
    {
        releaseMouse();
    }
    if (snapCoveDragOverrideCursor_)
    {
        snapCoveDragOverrideCursor_ = false;
        if (QApplication::overrideCursor())
        {
            QApplication::restoreOverrideCursor();
        }
    }
    snapCoveApplyResizeCursor({});
    snapCoveScheduleScreenSettle();
}

void SnapCoveQuickPasteWindow::snapCoveStopDragWatchdog()
{
    if (snapCoveDragWatchdog_ && snapCoveDragWatchdog_->isActive())
    {
        snapCoveDragWatchdog_->stop();
    }
}

void SnapCoveQuickPasteWindow::snapCoveKeepDragSize()
{

    if (snapCoveDragStartGeometry_.isEmpty())
    {
        return;
    }
    const QSize want = snapCoveDragStartGeometry_.size();
    if (!snapCoveSizeJumpedByScale(size(), want))
    {
        return;
    }
    resize(want);
}

Qt::Edges SnapCoveQuickPasteWindow::snapCoveResizeEdgesAt(const QPoint& position) const
{
    if (!rect().contains(position))
    {
        return {};
    }

    const int border = snapCoveResizeBorder;
    const int corner = border + 4;
    const bool left = position.x() < border;
    const bool right = position.x() >= width() - border;
    const bool top = position.y() < border;
    const bool bottom = position.y() >= height() - border;
    const bool nearLeft = position.x() < corner;
    const bool nearRight = position.x() >= width() - corner;
    const bool nearTop = position.y() < corner;
    const bool nearBottom = position.y() >= height() - corner;

    Qt::Edges edges = {};
    if (nearTop && nearLeft)
    {
        edges = Qt::LeftEdge | Qt::TopEdge;
    }
    else if (nearTop && nearRight)
    {
        edges = Qt::RightEdge | Qt::TopEdge;
    }
    else if (nearBottom && nearRight)
    {
        edges = Qt::RightEdge | Qt::BottomEdge;
    }
    else if (nearBottom && nearLeft)
    {
        edges = Qt::LeftEdge | Qt::BottomEdge;
    }
    else if (left)
    {
        edges = Qt::LeftEdge;
    }
    else if (right)
    {
        edges = Qt::RightEdge;
    }
    else if (top)
    {
        edges = Qt::TopEdge;
    }
    else if (bottom)
    {
        edges = Qt::BottomEdge;
    }
    return edges;
}

void SnapCoveQuickPasteWindow::snapCoveApplyResizeCursor(Qt::Edges edges)
{
    const Qt::CursorShape shape = snapCoveResizeCursorShape(edges);
    if (shape == snapCoveHoverCursorShape_ &&
        snapCoveCursorOverridden_ == (shape != Qt::ArrowCursor))
    {
        return;
    }
    snapCoveHoverCursorShape_ = shape;

    if (snapCoveCursorOverridden_)
    {
        QApplication::restoreOverrideCursor();
        snapCoveCursorOverridden_ = false;
    }
    if (shape != Qt::ArrowCursor)
    {
        QApplication::setOverrideCursor(shape);
        snapCoveCursorOverridden_ = true;
    }
}

bool SnapCoveQuickPasteWindow::snapCoveBeginResize(Qt::Edges edges, const QPoint& globalPosition)
{
    if (snapCoveResizing_ || snapCoveDragging_ || edges == 0)
    {
        return false;
    }

    snapCoveResizing_ = true;
    snapCoveResizeUsesSystem_ = false;
    snapCoveResizeIdleTicks_ = 0;
    snapCoveResizeEdges_ = edges;
    snapCoveResizeStartGlobal_ = globalPosition;
    snapCoveResizeStartGeometry_ = geometry();
    snapCovePreferredSize_ = geometry().size();
    snapCoveApplyResizeCursor(edges);

    QWindow* handle = windowHandle();
    bool useSystemResize = false;
#if !defined(Q_OS_WIN)

    useSystemResize = handle && handle->startSystemResize(edges);
#else
    Q_UNUSED(handle)
#endif
    if (useSystemResize)
    {
        snapCoveResizeUsesSystem_ = true;
    }
    else
    {
        if (QWidget::mouseGrabber() != this)
        {
            grabMouse();
        }
    }

    if (!snapCoveResizeWatchdog_)
    {
        snapCoveResizeWatchdog_ = new QTimer(this);
        snapCoveResizeWatchdog_->setInterval(40);
        connect(snapCoveResizeWatchdog_, &QTimer::timeout, this,
                [this]
                {
                    if (!snapCoveResizing_)
                    {
                        snapCoveStopResizeWatchdog();
                        return;
                    }
                    if (!(QGuiApplication::mouseButtons() & Qt::LeftButton))
                    {
                        if (++snapCoveResizeIdleTicks_ >= 3)
                        {
                            snapCoveEndResize();
                            snapCoveEnsureOnScreen();
                        }
                    }
                    else
                    {
                        snapCoveResizeIdleTicks_ = 0;
                    }
                });
    }
    snapCoveResizeWatchdog_->start();
    return true;
}

void SnapCoveQuickPasteWindow::snapCoveUpdateResize(const QPoint& globalPosition)
{
    if (!snapCoveResizing_ || snapCoveResizeUsesSystem_)
    {
        return;
    }

    const QPoint delta = globalPosition - snapCoveResizeStartGlobal_;
    QRect target = snapCoveResizeStartGeometry_;
    const int minWidth = minimumWidth();
    const int minHeight = minimumHeight();

    if (snapCoveResizeEdges_ & Qt::LeftEdge)
    {
        const int newLeft = qMin(target.left() + delta.x(), target.right() - minWidth + 1);
        target.setLeft(newLeft);
    }
    if (snapCoveResizeEdges_ & Qt::RightEdge)
    {
        target.setRight(qMax(target.right() + delta.x(), target.left() + minWidth - 1));
    }
    if (snapCoveResizeEdges_ & Qt::TopEdge)
    {
        const int newTop = qMin(target.top() + delta.y(), target.bottom() - minHeight + 1);
        target.setTop(newTop);
    }
    if (snapCoveResizeEdges_ & Qt::BottomEdge)
    {
        target.setBottom(qMax(target.bottom() + delta.y(), target.top() + minHeight - 1));
    }

    if (target != geometry())
    {
        setGeometry(target);
    }
}

void SnapCoveQuickPasteWindow::snapCoveEndResize()
{
    snapCoveStopResizeWatchdog();
    if (!snapCoveResizing_)
    {
        return;
    }

    snapCoveResizing_ = false;
    snapCoveResizeUsesSystem_ = false;
    snapCoveResizeIdleTicks_ = 0;
    snapCoveResizeEdges_ = {};
    if (QWidget::mouseGrabber() == this)
    {
        releaseMouse();
    }
    if (!geometry().size().isEmpty())
    {
        snapCovePreferredSize_ = geometry().size();
    }
    snapCoveApplyResizeCursor({});
    snapCoveScheduleScreenSettle();
}

void SnapCoveQuickPasteWindow::snapCoveStopResizeWatchdog()
{
    if (snapCoveResizeWatchdog_ && snapCoveResizeWatchdog_->isActive())
    {
        snapCoveResizeWatchdog_->stop();
    }
}

void SnapCoveQuickPasteWindow::snapCoveApplyPendingAlwaysOnTop()
{
    if (!snapCoveHasPendingAlwaysOnTop_ || isVisible())
    {
        return;
    }

    snapCoveHasPendingAlwaysOnTop_ = false;
    if (windowFlags().testFlag(Qt::WindowStaysOnTopHint) != snapCovePendingAlwaysOnTop_)
    {
        setWindowFlag(Qt::WindowStaysOnTopHint, snapCovePendingAlwaysOnTop_);
    }
}

void SnapCoveQuickPasteWindow::snapCoveEnsureOnScreen()
{
    if (!isVisible())
    {
        return;
    }

    const QRect frame = frameGeometry();
    if (frame.isEmpty())
    {
        return;
    }

    const qint64 frameArea = qint64(frame.width()) * qint64(frame.height());
    qint64 visibleArea = 0;
    for (QScreen* candidate : QGuiApplication::screens())
    {
        if (!candidate)
        {
            continue;
        }
        const QRect overlap = frame.intersected(candidate->availableGeometry());
        visibleArea += qint64(overlap.width()) * qint64(overlap.height());
    }
    if (frameArea > 0 && visibleArea * 4 >= frameArea)
    {
        return;
    }

    QScreen* screen = QGuiApplication::screenAt(frame.center());
    if (!screen)
    {
        screen = windowHandle() ? windowHandle()->screen() : nullptr;
    }
    if (!screen)
    {
        screen = QGuiApplication::primaryScreen();
    }
    if (!screen)
    {
        return;
    }

    const QRect available = screen->availableGeometry();
    const int maxWidth = qMax(minimumWidth(), available.width() - 12);
    const int maxHeight = qMax(minimumHeight(), available.height() - 12);
    QRect target = frame;
    if (target.width() > maxWidth || target.height() > maxHeight)
    {
        target.setSize(QSize(qMin(target.width(), maxWidth), qMin(target.height(), maxHeight)));
    }
    const int x = snapCoveClampToAvailableX(target.x(), target.width(), available);
    const int y = snapCoveClampToAvailableY(target.y(), target.height(), available);
    if (target != frame || x != frame.x() || y != frame.y())
    {
        setGeometry(QRect(QPoint(x, y), target.size()));
    }
}

void SnapCoveQuickPasteWindow::snapCoveHandleScreenChange()
{
    if (!isVisible())
    {
        return;
    }

    if (snapCoveDragging_)
    {
        if (!snapCoveDragUsesSystemMove_)
        {
            snapCoveDragOffset_ = QCursor::pos() - frameGeometry().topLeft();
        }

        snapCoveScheduleScreenSettle();
        return;
    }
    snapCoveScheduleScreenSettle();
    QTimer::singleShot(0, this,
                       [this]
                       {
                           if (isVisible())
                           {
                               snapCoveEnsureOnScreen();
                           }
                       });
}

void SnapCoveQuickPasteWindow::snapCoveSyncScreenScale()
{
    if (snapCoveScaleSyncing_)
    {
        return;
    }
    const QScreen* target = screen();
    if (!target)
    {
        target = QGuiApplication::primaryScreen();
    }
    const qreal dpr = target ? target->devicePixelRatio() : 1.0;
    const bool dprChanged = snapCoveLastDpr_ > 0.0 && !qFuzzyCompare(dpr, snapCoveLastDpr_);
    snapCoveLastDpr_ = dpr;
    if (!dprChanged || !isVisible())
    {
        return;
    }

    QSize keep = snapCovePreferredSize_.isEmpty() ? size() : snapCovePreferredSize_;
    if (keep.isEmpty())
    {
        return;
    }
    snapCoveScaleSyncing_ = true;
    if (size() != keep)
    {
        resize(keep);
    }
#if defined(Q_OS_WIN)
    resize(keep.width() + 1, keep.height());
    resize(keep);
#endif
    snapCoveScaleSyncing_ = false;
    update();
}

void SnapCoveQuickPasteWindow::snapCoveScheduleScreenSettle()
{
    if (!snapCoveScreenSettleTimer_)
    {
        snapCoveScreenSettleTimer_ = new QTimer(this);
        snapCoveScreenSettleTimer_->setSingleShot(true);
        snapCoveScreenSettleTimer_->setInterval(160);
        connect(snapCoveScreenSettleTimer_, &QTimer::timeout, this,
                [this] { snapCoveApplyScreenSettle(); });
    }
    snapCoveScreenSettleTimer_->start();
}

void SnapCoveQuickPasteWindow::snapCoveApplyScreenSettle()
{
    if (!isVisible() || snapCoveDragging_ || snapCoveResizing_)
    {
        return;
    }
    if (snapCoveSettling_)
    {
        return;
    }
    snapCoveSettling_ = true;
    struct SnapCoveSettleGuard
    {
        bool* flag;
        ~SnapCoveSettleGuard()
        {
            *flag = false;
        }
    } snapCoveSettleGuard{&snapCoveSettling_};

    snapCoveSyncScreenScale();
    snapCoveEnsureOnScreen();
}

void SnapCoveQuickPasteWindow::snapCoveReleaseFocusToTarget()
{
    if (!snapCoveService_)
    {
        return;
    }
    SnapCoveClipboardPaste* paste = snapCoveService_->paste();
    if (!paste)
    {
        return;
    }

    if (paste->targetWindow() != 0)
    {
        QString error;
        if (!paste->activateTarget(&error) && !error.isEmpty())
        {
            SNAPCOVE_LOG_DEBUG(logcategory::Platform,
                               QStringLiteral("快速粘贴隐藏前还原焦点失败: %1").arg(error));
        }
    }
}

void SnapCoveQuickPasteWindow::snapCoveHideQuickPaste(bool releaseFocus)
{
    if (!isVisible())
    {
        return;
    }
    if (releaseFocus)
    {
        snapCoveReleaseFocusToTarget();
    }
    hide();
}

bool SnapCoveQuickPasteWindow::snapCoveRestoreGeometry()
{
    if (!snapCoveService_ || !snapCoveService_->config())
    {
        return false;
    }
    if (!snapCoveConfigValue(snapCoveService_->config(),
                             QStringLiteral("snapcove.clipboard.quickPaste.rememberGeometry"), true)
             .toBool())
    {
        return false;
    }
    const QString encoded =
        snapCoveConfigValue(snapCoveService_->config(),
                            QStringLiteral("snapcove.clipboard.quickPaste.geometry"), QString())
            .toString();
    const QStringList parts = encoded.split(QLatin1Char(','));
    if (parts.size() != 4)
    {
        return false;
    }
    bool okX = false;
    bool okY = false;
    bool okW = false;
    bool okH = false;
    const int x = parts.at(0).trimmed().toInt(&okX);
    const int y = parts.at(1).trimmed().toInt(&okY);
    const int widthValue = parts.at(2).trimmed().toInt(&okW);
    const int heightValue = parts.at(3).trimmed().toInt(&okH);
    if (!okX || !okY || !okW || !okH || widthValue < 480 || heightValue < 320)
    {
        return false;
    }
    const QRect rect(x, y, widthValue, heightValue);
    for (QScreen* screen : QGuiApplication::screens())
    {
        if (screen && screen->availableGeometry().intersects(rect))
        {
            setGeometry(rect);
            snapCovePreferredSize_ = rect.size();
            return true;
        }
    }
    return false;
}

void SnapCoveQuickPasteWindow::snapCoveSaveGeometry()
{
    if (!snapCoveService_ || !snapCoveService_->config())
    {
        return;
    }
    if (!snapCoveConfigValue(snapCoveService_->config(),
                             QStringLiteral("snapcove.clipboard.quickPaste.rememberGeometry"), true)
             .toBool())
    {
        return;
    }
    QRect rect = geometry();

    if (!snapCovePreferredSize_.isEmpty())
    {
        rect.setSize(snapCovePreferredSize_);
    }
    const QString encoded = QStringLiteral("%1,%2,%3,%4")
                                .arg(rect.x())
                                .arg(rect.y())
                                .arg(rect.width())
                                .arg(rect.height());
    QString error;
    snapCoveService_->config()->setValue(QStringLiteral("snapcove.clipboard.quickPaste.geometry"),
                                         encoded, &error);
}

void SnapCoveQuickPasteWindow::snapCoveScheduleHideOnFocusLoss()
{
    if (!isVisible() || !snapCoveService_)
    {
        return;
    }
    QTimer::singleShot(
        90, this,
        [this]
        {
            if (!isVisible() || !snapCoveService_ || snapCoveDragging_)
            {
                return;
            }
            if (QDateTime::currentMSecsSinceEpoch() - snapCoveShownAtMs_ < 120)
            {
                return;
            }
            if (QApplication::activePopupWidget() || QApplication::activeModalWidget())
            {
                return;
            }
            if (isActiveWindow())
            {
                return;
            }
            const bool hideOnFocusOut =
                snapCoveConfigValue(snapCoveService_->config(),
                                    QStringLiteral("snapcove.clipboard.quickPaste.hideOnFocusOut"),
                                    true)
                    .toBool();
            if (hideOnFocusOut)
            {

                snapCoveHideQuickPaste(false);
            }
        });
}

}
