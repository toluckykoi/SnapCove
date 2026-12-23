// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 录制特效与摄像头轨道读取实现

#include <snapcove/SnapCovePlatformFont.h>
#include <snapcove/SnapCoveRecordEffects.h>

#include <snapcove/SnapCoveEventTrack.h>

#include <QFile>
#include <QFont>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>

#include <algorithm>
#include <cmath>
#include <cstring>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_LINUX)
#include <X11/Xlib.h>
#include <X11/keysym.h>
#endif

namespace snapcove
{

namespace
{

QString snapCoveKeyName(int vk)
{
#if defined(Q_OS_WIN)
    switch (vk)
    {
    case VK_CONTROL:
    case VK_LCONTROL:
    case VK_RCONTROL:
        return QStringLiteral("Ctrl");
    case VK_SHIFT:
    case VK_LSHIFT:
    case VK_RSHIFT:
        return QStringLiteral("Shift");
    case VK_MENU:
    case VK_LMENU:
    case VK_RMENU:
        return QStringLiteral("Alt");
    case VK_RETURN:
        return QStringLiteral("Enter");
    case VK_ESCAPE:
        return QStringLiteral("Esc");
    case VK_TAB:
        return QStringLiteral("Tab");
    case VK_BACK:
        return QStringLiteral("Backspace");
    case VK_DELETE:
        return QStringLiteral("Delete");
    case VK_SPACE:
        return QStringLiteral("Space");
    case VK_LEFT:
        return QStringLiteral("←");
    case VK_RIGHT:
        return QStringLiteral("→");
    case VK_UP:
        return QStringLiteral("↑");
    case VK_DOWN:
        return QStringLiteral("↓");
    default:
        break;
    }
    if (vk >= '0' && vk <= '9')
    {
        return QString(QChar(vk));
    }
    if (vk >= 'A' && vk <= 'Z')
    {
        return QString(QChar(vk));
    }
    const UINT mapped = MapVirtualKeyW(UINT(vk), MAPVK_VK_TO_CHAR);
    if (mapped > 0)
    {
        return QString(QChar(ushort(mapped)));
    }
    return QStringLiteral("Key%1").arg(vk);
#elif defined(Q_OS_MACOS)

    switch (vk)
    {
    case 55:
    case 54:
        return QStringLiteral("Cmd");
    case 56:
    case 60:
        return QStringLiteral("Shift");
    case 58:
    case 61:
        return QStringLiteral("Alt");
    case 59:
    case 62:
        return QStringLiteral("Ctrl");
    case 36:
    case 76:
        return QStringLiteral("Enter");
    case 53:
        return QStringLiteral("Esc");
    case 48:
        return QStringLiteral("Tab");
    case 51:
        return QStringLiteral("Backspace");
    case 117:
        return QStringLiteral("Delete");
    case 49:
        return QStringLiteral("Space");
    case 123:
        return QStringLiteral("←");
    case 124:
        return QStringLiteral("→");
    case 126:
        return QStringLiteral("↑");
    case 125:
        return QStringLiteral("↓");
    case 115:
        return QStringLiteral("Home");
    case 119:
        return QStringLiteral("End");
    case 116:
        return QStringLiteral("PageUp");
    case 121:
        return QStringLiteral("PageDown");
    case 122:
        return QStringLiteral("F1");
    case 120:
        return QStringLiteral("F2");
    case 99:
        return QStringLiteral("F3");
    case 118:
        return QStringLiteral("F4");
    case 96:
        return QStringLiteral("F5");
    case 97:
        return QStringLiteral("F6");
    case 98:
        return QStringLiteral("F7");
    case 100:
        return QStringLiteral("F8");
    case 101:
        return QStringLiteral("F9");
    case 109:
        return QStringLiteral("F10");
    case 103:
        return QStringLiteral("F11");
    case 111:
        return QStringLiteral("F12");
    default:
        break;
    }

    static const struct
    {
        int keyCode;
        char letter;
    } snapCoveMacLetterKeys[] = {
        {0, 'A'},  {11, 'B'}, {8, 'C'},  {2, 'D'},  {14, 'E'}, {3, 'F'},  {5, 'G'},
        {4, 'H'},  {34, 'I'}, {38, 'J'}, {40, 'K'}, {37, 'L'}, {41, 'M'}, {45, 'N'},
        {31, 'O'}, {35, 'P'}, {12, 'Q'}, {15, 'R'}, {1, 'S'},  {17, 'T'}, {32, 'U'},
        {9, 'V'},  {13, 'W'}, {7, 'X'},  {16, 'Y'}, {6, 'Z'},
    };
    for (const auto& entry : snapCoveMacLetterKeys)
    {
        if (entry.keyCode == vk)
        {
            return QString(QChar(entry.letter));
        }
    }
    static const struct
    {
        int keyCode;
        char digit;
    } snapCoveMacDigitKeys[] = {
        {29, '0'}, {18, '1'}, {19, '2'}, {20, '3'}, {21, '4'},
        {23, '5'}, {22, '6'}, {26, '7'}, {28, '8'}, {25, '9'},
    };
    for (const auto& entry : snapCoveMacDigitKeys)
    {
        if (entry.keyCode == vk)
        {
            return QString(QChar(entry.digit));
        }
    }
    return QStringLiteral("Key%1").arg(vk);
#else

    switch (vk)
    {
    case XK_Control_L:
    case XK_Control_R:
        return QStringLiteral("Ctrl");
    case XK_Shift_L:
    case XK_Shift_R:
        return QStringLiteral("Shift");
    case XK_Alt_L:
    case XK_Alt_R:
        return QStringLiteral("Alt");
    case XK_Super_L:
    case XK_Super_R:
    case XK_Meta_L:
    case XK_Meta_R:
        return QStringLiteral("Win");
    case XK_Return:
    case XK_KP_Enter:
        return QStringLiteral("Enter");
    case XK_Escape:
        return QStringLiteral("Esc");
    case XK_Tab:
        return QStringLiteral("Tab");
    case XK_BackSpace:
        return QStringLiteral("Backspace");
    case XK_Delete:
        return QStringLiteral("Delete");
    case XK_space:
        return QStringLiteral("Space");
    case XK_Left:
        return QStringLiteral("←");
    case XK_Right:
        return QStringLiteral("→");
    case XK_Up:
        return QStringLiteral("↑");
    case XK_Down:
        return QStringLiteral("↓");
    default:
        break;
    }
    if (vk >= XK_a && vk <= XK_z)
    {
        return QString(QChar('A' + (vk - XK_a)));
    }
    if (vk >= XK_0 && vk <= XK_9)
    {
        return QString(QChar(vk));
    }
    if (vk >= 0x20 && vk <= 0x7e)
    {
        return QString(QChar(vk));
    }
    if (const char* name = XKeysymToString(KeySym(vk)))
    {
        return QString::fromLatin1(name);
    }
    return QStringLiteral("Key%1").arg(vk);
#endif
}

void snapCoveDrawCursor(QPainter& painter, const QPointF& position)
{
    QPainterPath cursor;
    cursor.moveTo(position.x(), position.y());
    cursor.lineTo(position.x(), position.y() + 17.0);
    cursor.lineTo(position.x() + 12.0, position.y() + 12.5);
    cursor.lineTo(position.x() + 3.0, position.y() + 11.0);
    cursor.closeSubpath();
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(QColor(0, 0, 0, 200), 1.5));
    painter.setBrush(QColor(255, 255, 255, 235));
    painter.drawPath(cursor);
    painter.restore();
}

void snapCoveDrawClickRipple(QPainter& painter, const QPointF& center, double progress, int button)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QColor base = button == 2 ? QColor(255, 170, 60) : QColor(59, 130, 246);
    const double radius = 8.0 + 26.0 * progress;
    const int alpha = int(220.0 * (1.0 - progress));
    painter.setPen(QPen(QColor(base.red(), base.green(), base.blue(), alpha), 3.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(center, radius, radius);
    const double innerRadius = 4.0 + 14.0 * progress;
    painter.setPen(QPen(QColor(base.red(), base.green(), base.blue(), alpha / 2), 2.0));
    painter.drawEllipse(center, innerRadius, innerRadius);
    painter.restore();
}

void snapCoveDrawWheelIndicator(QPainter& painter, const QPointF& position, int delta,
                                double progress)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    const int alpha = int(220.0 * (1.0 - progress));
    const QColor color(60, 200, 120, alpha);
    painter.setPen(QPen(color, 3.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(Qt::NoBrush);
    const double offset = 14.0 * progress;
    const double y = position.y() + (delta > 0 ? -offset : offset);
    const double x = position.x() + 20.0;
    const double arrowTip = delta > 0 ? y - 12.0 : y + 12.0;
    painter.drawLine(QPointF(x, y), QPointF(x, arrowTip));
    const double headY = arrowTip;
    const double headDir = delta > 0 ? 10.0 : -10.0;
    painter.drawLine(QPointF(x, headY), QPointF(x - 6.0, headY + headDir));
    painter.drawLine(QPointF(x, headY), QPointF(x + 6.0, headY + headDir));
    painter.restore();
}

void snapCoveDrawKeyboardCaptions(QPainter& painter, const QVector<SnapCoveTrackEvent>& keyEvents,
                                  qint64 nowMs, int keepTimeMs, const QSize& frameSize)
{
    QVector<QPair<QString, qint64>> visible;
    for (const SnapCoveTrackEvent& event : keyEvents)
    {
        if (event.type != SnapCoveTrackEvent::Type::KeyDown)
        {
            continue;
        }
        const QString name = snapCoveKeyName(event.key);
        if (!visible.isEmpty() && visible.last().first == name && nowMs - event.timestampMs < 80)
        {
            continue;
        }
        visible.append({name, event.timestampMs});
    }
    if (visible.isEmpty())
    {
        return;
    }

    painter.save();
    painter.setFont(QFont(snapCoveUiFontFamily(), 10, QFont::Bold));
    const QFontMetrics metrics(painter.font());
    const int pillHeight = metrics.height() + 10;
    QVector<QRect> pills;
    int totalWidth = -6;
    for (const auto& entry : visible)
    {
        const int pillWidth = metrics.horizontalAdvance(entry.first) + 18;
        pills.append(QRect(0, 0, pillWidth, pillHeight));
        totalWidth += pillWidth + 6;
    }
    int x = (frameSize.width() - totalWidth) / 2;
    const int y = frameSize.height() - pillHeight - 18;
    for (int i = 0; i < visible.size(); ++i)
    {
        const qint64 age = nowMs - visible.at(i).second;
        const int alpha = age > keepTimeMs ? std::max(0, 255 - int((age - keepTimeMs) * 8)) : 255;
        if (alpha <= 0)
        {
            continue;
        }
        QRect rect = pills.at(i);
        rect.moveTo(x, y);
        painter.setPen(QPen(QColor(120, 180, 255, alpha), 1.5));
        painter.setBrush(QColor(20, 24, 30, alpha * 3 / 4));
        painter.drawRoundedRect(rect, 6, 6);
        painter.setPen(QColor(240, 244, 250, alpha));
        painter.drawText(rect, Qt::AlignCenter, visible.at(i).first);
        x += rect.width() + 6;
    }
    painter.restore();
}

}

SnapCoveRecordEffects::SnapCoveRecordEffects(const SnapCoveEventTrackWriter& eventTrack)
    : snapCoveEventTrack_(eventTrack)
{
}

bool SnapCoveCameraTrackReader::load(const QString& path, QString* error)
{
    snapCoveEntries_.clear();
    snapCoveLastIndex_ = -1;
    snapCoveLastFrame_ = QImage();
    snapCoveFile_ = std::make_unique<QFile>(path);
    if (!snapCoveFile_->open(QIODevice::ReadOnly))
    {
        if (error)
        {
            *error = QStringLiteral("摄像头轨打开失败: %1").arg(path);
        }
        snapCoveFile_.reset();
        return false;
    }
    const QByteArray header = snapCoveFile_->read(4 + sizeof(qint64));
    constexpr int headerSize = 4 + int(sizeof(qint64));
    if (header.size() < headerSize || std::memcmp(header.constData(), "SLCM", 4) != 0)
    {
        if (error)
        {
            *error = QStringLiteral("摄像头轨格式无效");
        }
        snapCoveFile_.reset();
        return false;
    }
    qint64 count = 0;
    std::memcpy(&count, header.constData() + 4, sizeof(count));
    qint64 position = headerSize;
    const int entryHeader = int(sizeof(SnapCoveCameraFrameEntry));
    const qint64 fileSize = snapCoveFile_->size();
    for (qint64 i = 0; i < count; ++i)
    {
        if (position + entryHeader > fileSize)
        {
            break;
        }
        if (!snapCoveFile_->seek(position))
        {
            break;
        }
        const QByteArray head = snapCoveFile_->read(entryHeader);
        if (head.size() != entryHeader)
        {
            break;
        }
        SnapCoveCameraFrameEntry entry;
        std::memcpy(&entry, head.constData(), entryHeader);
        position += entryHeader;
        if (entry.size <= 0 || entry.offset <= 0 || entry.offset + entry.size > fileSize)
        {
            break;
        }
        Entry parsed;
        parsed.timestampMs = entry.timestampMs;
        parsed.offset = entry.offset;
        parsed.size = entry.size;
        snapCoveEntries_.append(parsed);
        position += entry.size;
    }
    if (snapCoveEntries_.isEmpty())
    {
        snapCoveFile_.reset();
    }
    return true;
}

QImage SnapCoveCameraTrackReader::frameAt(qint64 timestampMs) const
{
    if (snapCoveEntries_.isEmpty())
    {
        return QImage();
    }
    int low = 0;
    int high = snapCoveEntries_.size() - 1;
    if (snapCoveEntries_.first().timestampMs > timestampMs)
    {
        low = 0;
    }
    else
    {
        while (low < high)
        {
            const int mid = (low + high + 1) / 2;
            if (snapCoveEntries_.at(mid).timestampMs <= timestampMs)
            {
                low = mid;
            }
            else
            {
                high = mid - 1;
            }
        }
    }
    if (low == snapCoveLastIndex_ && !snapCoveLastFrame_.isNull())
    {
        return snapCoveLastFrame_;
    }
    const Entry& entry = snapCoveEntries_.at(low);
    QImage frame;
    if (snapCoveFile_)
    {
        if (snapCoveFile_->seek(entry.offset))
        {
            const QByteArray jpeg = snapCoveFile_->read(entry.size);
            if (jpeg.size() == entry.size)
            {
                frame =
                    QImage::fromData(reinterpret_cast<const uchar*>(jpeg.constData()), jpeg.size());
            }
        }
    }
    if (frame.isNull())
    {
        return snapCoveLastFrame_;
    }
    snapCoveLastIndex_ = low;
    snapCoveLastFrame_ = frame;
    return frame;
}

QImage SnapCoveRecordEffects::apply(const QImage& frame, const SnapCoveEventTrackWriter& eventTrack,
                                    qint64 fromMs, qint64 toMs,
                                    const SnapCoveRecordSession& session,
                                    const SnapCoveRecordConfig* config)
{
    return apply(frame, eventTrack.snapshot(), fromMs, toMs, session, config);
}

QImage SnapCoveRecordEffects::apply(const QImage& frame, const SnapCoveEventTrackSnapshot& track,
                                    qint64 fromMs, qint64 toMs,
                                    const SnapCoveRecordSession& session,
                                    const SnapCoveRecordConfig* config)
{
    const SnapCoveRecordConfig defaults;
    const SnapCoveRecordConfig& cfg = config ? *config : defaults;
    if (!cfg.recordMouse && !cfg.recordKeyboard)
    {
        return frame;
    }

    if (track.moves.isEmpty() && track.actions.isEmpty() && track.keys.isEmpty())
    {
        return frame;
    }
    QImage result = frame.format() == QImage::Format_RGB32
                        ? frame
                        : frame.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&result);
    painter.setRenderHint(QPainter::Antialiasing, true);

    SnapCoveTrackEvent cursorMove;
    const bool hasCursor =
        cfg.recordMouse && SnapCoveEventTrackWriter::latestMoveIn(track, fromMs, &cursorMove);
    const QPointF cursorPosition(double(cursorMove.x - session.rect.left()),
                                 double(cursorMove.y - session.rect.top()));

    if (cfg.recordMouse && cfg.mouseSmoothTrack)
    {
        const auto moves = SnapCoveEventTrackWriter::movesIn(track, fromMs - 600, fromMs);
        painter.setPen(
            QPen(QColor(59, 130, 246, 140), 2.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        QPointF last = cursorPosition;
        for (auto it = moves.rbegin(); it != moves.rend(); ++it)
        {
            if (it->type != SnapCoveTrackEvent::Type::MouseMove)
            {
                continue;
            }
            const QPointF point(double(it->x - session.rect.left()),
                                double(it->y - session.rect.top()));
            painter.drawLine(last, point);
            last = point;
        }
    }

    if (cfg.recordMouse)
    {
        const auto actions = SnapCoveEventTrackWriter::actionsIn(track, fromMs - 400, toMs);
        for (const SnapCoveTrackEvent& event : actions)
        {
            const double age = double(toMs - event.timestampMs);
            if (event.type == SnapCoveTrackEvent::Type::MouseDown && cfg.mouseShowActionButton)
            {
                const double progress = std::clamp(age / 450.0, 0.0, 1.0);
                snapCoveDrawClickRipple(painter,
                                        QPointF(double(event.x - session.rect.left()),
                                                double(event.y - session.rect.top())),
                                        progress, event.button);
            }
            else if (event.type == SnapCoveTrackEvent::Type::Wheel && cfg.mouseShowWheel)
            {
                const double progress = std::clamp(age / 400.0, 0.0, 1.0);
                snapCoveDrawWheelIndicator(painter,
                                           QPointF(double(event.x - session.rect.left()),
                                                   double(event.y - session.rect.top())),
                                           event.button, progress);
            }
        }
        if (hasCursor)
        {
            snapCoveDrawCursor(painter, cursorPosition);
        }
    }

    if (cfg.recordKeyboard && cfg.keyboardShowKeyType)
    {
        const auto keys = SnapCoveEventTrackWriter::actionsIn(
            track, fromMs - qint64(cfg.keyboardKeepTimeMs + 200), toMs);
        snapCoveDrawKeyboardCaptions(painter, keys, toMs, cfg.keyboardKeepTimeMs, result.size());
    }

    painter.end();
    return result;
}

void SnapCoveRecordEffects::drawCameraOverlay(QImage* frame, const QImage& cameraFrame,
                                              const SnapCoveRecordConfig& config)
{
    if (!frame || cameraFrame.isNull())
    {
        return;
    }
    const int pipHeight = std::max(80, frame->height() / 4);
    const int pipWidth = config.cameraShape == QStringLiteral("circle")
                             ? pipHeight
                             : pipHeight * cameraFrame.width() / std::max(1, cameraFrame.height());
    const int margin = 16;
    const int pipW = std::min(pipWidth, std::max(1, frame->width() - 2 * margin));
    const int pipH = std::min(pipHeight, std::max(1, frame->height() - 2 * margin));
    const int x = std::max(0, frame->width() - pipW - margin);
    const int y = std::max(0, frame->height() - pipH - margin);
    if (pipW <= 0 || pipH <= 0)
    {
        return;
    }
    const int drawW = pipW;
    const int drawH = pipH;

    QImage content =
        cameraFrame.scaled(drawW, drawH, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    if (config.cameraMirrored)
    {
        content = content.mirrored(true, false);
    }
    if (config.cameraRotation == 90)
    {
        content = content.transformed(QTransform().rotate(90));
    }
    else if (config.cameraRotation == 180)
    {
        content = content.transformed(QTransform().rotate(180));
    }
    else if (config.cameraRotation == 270)
    {
        content = content.transformed(QTransform().rotate(270));
    }

    QPainter painter(frame);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QColor border(config.cameraBorderColor);
    if (config.cameraShape == QStringLiteral("circle"))
    {
        QPainterPath circle;
        circle.addEllipse(QRectF(x, y, drawW, drawH));
        painter.setClipPath(circle);
        painter.drawImage(QRect(x, y, drawW, drawH), content);
        painter.setClipping(false);
        if (config.cameraBorderWidth > 0)
        {
            painter.setPen(QPen(border, config.cameraBorderWidth));
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(QRectF(x, y, drawW, drawH));
        }
    }
    else
    {
        painter.drawImage(QRect(x, y, drawW, drawH), content);
        if (config.cameraBorderWidth > 0)
        {
            painter.setPen(QPen(border, config.cameraBorderWidth));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(QRect(x, y, drawW, drawH));
        }
    }
    painter.end();
}

}
