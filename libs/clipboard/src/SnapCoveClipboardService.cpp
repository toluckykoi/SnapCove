// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板服务协调器实现

#include <snapcove/SnapCoveClipboardService.h>

#include <snapcove/SnapCoveClipboardCapture.h>
#include <snapcove/SnapCoveClipboardHotkeys.h>
#include <snapcove/SnapCoveClipboardPaste.h>
#include <snapcove/SnapCoveClipboardScripts.h>
#include <snapcove/SnapCoveClipboardStorage.h>
#include <snapcove/SnapCoveClipboardTransforms.h>
#include <snapcove/SnapCoveConfigServiceInterface.h>
#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCoveTranslationInterface.h>

#include <QApplication>
#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QKeySequence>
#include <QMetaType>
#include <QRegularExpression>
#include <QStringList>
#include <QTimer>

#include <algorithm>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

namespace snapcove
{

namespace
{

constexpr int snapCoveQuickPasteHotkey = 1;
constexpr int snapCovePositionHotkeyBase = 200;
constexpr int snapCoveCopyBufferHotkeyBase = 400;
constexpr int snapCoveClipHotkeyBase = 1000;

QVariant snapCoveConfigValue(SnapCoveConfigServiceInterface* config, const QString& key,
                             const QVariant& fallback)
{
    if (!config)
    {
        return fallback;
    }
    const QVariant value = config->value(key);
    return value.isValid() ? value : fallback;
}

QStringList snapCoveSplitList(const QString& text)
{
    QStringList result;
    const QStringList pieces =
        text.split(QRegularExpression(QStringLiteral("[,;\\n]")), Qt::SkipEmptyParts);
    for (const QString& piece : pieces)
    {
        const QString trimmed = piece.trimmed();
        if (!trimmed.isEmpty())
        {
            result.append(trimmed);
        }
    }
    return result;
}

QStringList snapCoveConfigStringList(SnapCoveConfigServiceInterface* config, const QString& key,
                                     const QStringList& fallback)
{
    const QVariant value = snapCoveConfigValue(config, key, fallback);
    if (value.metaType().id() == QMetaType::QStringList)
    {
        return value.toStringList();
    }
    const QStringList converted = snapCoveSplitList(value.toString());
    return converted.isEmpty() ? fallback : converted;
}

QByteArray snapCoveUtf16Data(const QString& text)
{
    const int units = text.size() + 1;
    return QByteArray(reinterpret_cast<const char*>(text.utf16()), units * 2);
}

QByteArray snapCoveAnsiData(const QString& text)
{
    QByteArray data = text.toLocal8Bit();
    data.append('\0');
    return data;
}

QByteArray snapCoveDibData(const QImage& image)
{
    QByteArray bmp;
    QBuffer buffer(&bmp);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, "BMP"))
    {
        return {};
    }
    return bmp.mid(14);
}

void snapCoveReplaceTextFormats(SnapCoveClipboardItem* item, const QString& text)
{
    if (!item)
    {
        return;
    }
    item->formats.erase(std::remove_if(item->formats.begin(), item->formats.end(),
                                       [](const SnapCoveClipboardFormat& format)
                                       {
                                           return format.name == QStringLiteral("CF_UNICODETEXT") ||
                                                  format.name == QStringLiteral("CF_TEXT");
                                       }),
                        item->formats.end());
    if (!text.isEmpty())
    {
        item->formats.prepend({QStringLiteral("CF_TEXT"), snapCoveAnsiData(text)});
        item->formats.prepend({QStringLiteral("CF_UNICODETEXT"), snapCoveUtf16Data(text)});
    }
}

qint64 snapCoveEncodeHotkey(const QKeySequence& sequence)
{
    if (sequence.isEmpty())
    {
        return 0;
    }
    const QKeyCombination combination = sequence[0];
    const qint64 modifiers =
        qint64(combination.keyboardModifiers() &
               (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
    return (modifiers << 32) | qint64(combination.key());
}

QKeySequence snapCoveDecodeHotkey(qint64 encoded)
{
    if (encoded == 0)
    {
        return {};
    }
    const auto modifiers = Qt::KeyboardModifiers(static_cast<int>(encoded >> 32));
    const auto key = static_cast<Qt::Key>(encoded & 0xffffffff);
    return QKeySequence(QKeyCombination(modifiers, key));
}

}

SnapCoveClipboardService::SnapCoveClipboardService(SnapCoveConfigServiceInterface* config,
                                                   SnapCoveTranslationInterface* translation,
                                                   QObject* parent)
    : QObject(parent), snapCoveConfig_(config), snapCoveTranslation_(translation)
{
}

SnapCoveClipboardService::~SnapCoveClipboardService()
{
    shutdown();
}

bool SnapCoveClipboardService::initialize(const QString& dataDirectory, QString* error)
{
    if (snapCoveInitialized_)
    {
        return true;
    }
    if (dataDirectory.trimmed().isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据目录为空");
        }
        return false;
    }

    const QString directory =
        QDir::cleanPath(QDir(dataDirectory).filePath(QStringLiteral("clipboard")));
    if (!QDir().mkpath(directory))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建剪切板数据目录: %1").arg(directory);
        }
        return false;
    }

    snapCoveStorage_ = std::make_unique<SnapCoveClipboardStorage>();
    const QString databasePath = QDir(directory).filePath(QStringLiteral("snapcove_cut.db"));
    QString storageError;
    if (!snapCoveStorage_->initialize(databasePath, &storageError))
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库初始化失败: %1").arg(storageError);
        }
        return false;
    }
    QString sessionError;
    if (!snapCoveStorage_->beginSession(QDateTime::currentDateTime(),
                                        QCoreApplication::applicationVersion(), &sessionError))
    {
        SNAPCOVE_LOG_WARN(logcategory::Storage,
                          QStringLiteral("剪切板会话统计初始化失败: %1").arg(sessionError));
    }

    snapCovePaste_ = std::make_unique<SnapCoveClipboardPaste>();
    snapCoveCapture_ = std::make_unique<SnapCoveClipboardCapture>();
    snapCoveScripts_ = std::make_unique<SnapCoveClipboardScripts>();
    snapCoveHotkeys_ = std::make_unique<SnapCoveClipboardHotkeys>();
    snapCoveForegroundTimer_ = new QTimer(this);
    snapCoveForegroundTimer_->setInterval(300);
    connect(snapCoveForegroundTimer_, &QTimer::timeout, this,
            [this]
            {
                if (snapCovePaste_ && !snapCoveQuickPasteVisible_)
                {
                    snapCovePaste_->rememberForegroundWindow();
                }
            });
    snapCoveForegroundTimer_->start();

    connect(snapCoveCapture_.get(), &SnapCoveClipboardCapture::snapCoveClipboardCaptured, this,
            &SnapCoveClipboardService::snapCoveCaptureClip);
    connect(snapCoveCapture_.get(), &SnapCoveClipboardCapture::snapCoveClipboardCaptureFailed, this,
            [this](const QString& reason) { emit snapCoveToast(reason, true); });
    connect(snapCoveHotkeys_.get(), &SnapCoveClipboardHotkeys::snapCoveHotkeyPressed, this,
            &SnapCoveClipboardService::snapCoveHandleHotkey);

    QString hotkeyError;
    if (!snapCoveHotkeys_->initialize(&hotkeyError))
    {
        SNAPCOVE_LOG_WARN(logcategory::Platform,
                          QStringLiteral("剪切板热键服务初始化失败: %1").arg(hotkeyError));
    }

    snapCoveInitialized_ = true;
    applySettings();
    refreshHotkeys();
    reloadClipHotkeys();

    const int maxEntries =
        snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.clipboard.maxEntries"), 2000)
            .toInt();
    const int maxAgeDays =
        snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.clipboard.maxAgeDays"), 0)
            .toInt();
    if (maxEntries > 0 || maxAgeDays > 0)
    {
        QString pruneError;
        snapCoveStorage_->prune(maxEntries, maxAgeDays, &pruneError);
    }

    SNAPCOVE_LOG_INFO(logcategory::Storage,
                      QStringLiteral("剪切板服务已初始化: %1").arg(databasePath));
    return true;
}

void SnapCoveClipboardService::shutdown()
{
    if (!snapCoveInitialized_)
    {
        return;
    }
    snapCoveInitialized_ = false;
    if (snapCoveHotkeys_)
    {
        snapCoveHotkeys_->shutdown();
    }
    if (snapCoveForegroundTimer_)
    {
        snapCoveForegroundTimer_->stop();
    }
    if (snapCoveCapture_)
    {
        snapCoveCapture_->stop();
    }
    if (snapCoveStorage_)
    {
        snapCoveStorage_->close();
    }
}

SnapCoveClipboardStorage* SnapCoveClipboardService::storage() const
{
    return snapCoveStorage_.get();
}

SnapCoveClipboardPaste* SnapCoveClipboardService::paste() const
{
    return snapCovePaste_.get();
}

SnapCoveConfigServiceInterface* SnapCoveClipboardService::config() const
{
    return snapCoveConfig_;
}

SnapCoveTranslationInterface* SnapCoveClipboardService::translation() const
{
    return snapCoveTranslation_;
}

bool SnapCoveClipboardService::isMonitoring() const
{
    return snapCoveMonitoringEnabled_;
}

void SnapCoveClipboardService::setMonitoringEnabled(bool enabled)
{
    if (snapCoveMonitoringEnabled_ == enabled)
    {
        return;
    }
    snapCoveMonitoringEnabled_ = enabled;
    if (snapCoveCapture_)
    {
        if (enabled && !snapCoveMonitoringPaused_)
        {
            QString startError;
            if (!snapCoveCapture_->start(&startError))
            {
                emit snapCoveToast(startError, true);
            }
        }
        else
        {
            snapCoveCapture_->stop();
        }
    }
    emit snapCoveMonitoringChanged(enabled);
}

void SnapCoveClipboardService::setMonitoringPaused(bool paused)
{
    if (snapCoveMonitoringPaused_ == paused)
    {
        return;
    }
    snapCoveMonitoringPaused_ = paused;
    if (!snapCoveCapture_ || !snapCoveMonitoringEnabled_)
    {
        return;
    }
    if (paused)
    {
        snapCoveCapture_->stop();
    }
    else
    {
        QString startError;
        if (!snapCoveCapture_->start(&startError))
        {
            emit snapCoveToast(startError, true);
        }
    }
}

bool SnapCoveClipboardService::isMonitoringPaused() const
{
    return snapCoveMonitoringPaused_;
}

QString SnapCoveClipboardService::databasePath() const
{
    return snapCoveStorage_ ? snapCoveStorage_->databasePath() : QString();
}

void SnapCoveClipboardService::applySettings()
{
    const bool enabled =
        snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.clipboard.enabled"), true)
            .toBool();
    snapCoveMonitoringEnabled_ = enabled;

    if (snapCoveCapture_)
    {
        snapCoveCapture_->setDebounceMs(
            snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.clipboard.saveDelayMs"),
                                150)
                .toInt());
        const qint64 maxBytes =
            qint64(snapCoveConfigValue(snapCoveConfig_,
                                       QStringLiteral("snapcove.clipboard.maxClipBytes"), 10485760)
                       .toLongLong());
        snapCoveCapture_->setMaxClipBytes(maxBytes);
        snapCoveCapture_->setCaptureAllFormats(
            snapCoveConfigValue(snapCoveConfig_,
                                QStringLiteral("snapcove.clipboard.captureAllFormats"), true)
                .toBool());
        snapCoveCapture_->setAdjustRtfCrc(
            snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.clipboard.adjustRtfCrc"),
                                true)
                .toBool());
        snapCoveCapture_->setDescriptionMaxChars(
            snapCoveConfigValue(snapCoveConfig_,
                                QStringLiteral("snapcove.clipboard.descriptionLength"), 0)
                .toInt());
        snapCoveCapture_->setIgnoreFormats(snapCoveConfigStringList(
            snapCoveConfig_, QStringLiteral("snapcove.clipboard.ignoreFormats"), {}));
        snapCoveCapture_->setIncludeApplications(snapCoveConfigStringList(
            snapCoveConfig_, QStringLiteral("snapcove.clipboard.includeApps"),
            {QStringLiteral("*")}));
        snapCoveCapture_->setExcludeApplications(snapCoveConfigStringList(
            snapCoveConfig_, QStringLiteral("snapcove.clipboard.excludeApps"), {}));
        snapCoveCapture_->setIgnoreDibApplications(snapCoveConfigStringList(
            snapCoveConfig_, QStringLiteral("snapcove.clipboard.ignoreDibApps"), {}));

        if (enabled && !snapCoveMonitoringPaused_ && !snapCoveCapture_->isRunning())
        {
            QString startError;
            if (!snapCoveCapture_->start(&startError))
            {
                emit snapCoveToast(startError, true);
            }
        }
        else if ((!enabled || snapCoveMonitoringPaused_) && snapCoveCapture_->isRunning())
        {
            snapCoveCapture_->stop();
        }
    }

    if (snapCovePaste_)
    {
        const QString shortcut =
            snapCoveConfigValue(snapCoveConfig_,
                                QStringLiteral("snapcove.clipboard.paste.shortcut"),
                                QStringLiteral("Ctrl+V"))
                .toString();
        snapCovePaste_->setPasteShortcut(
            QKeySequence::fromString(shortcut, QKeySequence::PortableText));
        snapCovePaste_->setPasteDelayMs(
            snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.clipboard.paste.delayMs"),
                                80)
                .toInt());
        const QString anchor =
            snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.clipboard.paste.anchor"),
                                QStringLiteral("target"))
                .toString()
                .toLower();
        snapCovePaste_->setPasteAnchor(anchor == QStringLiteral("cursor")
                                           ? SnapCoveClipboardPasteAnchor::Cursor
                                           : (anchor == QStringLiteral("caret")
                                                  ? SnapCoveClipboardPasteAnchor::Caret
                                                  : SnapCoveClipboardPasteAnchor::Target));
        snapCovePaste_->setCopyShortcut(QKeySequence::fromString(
            snapCoveConfigValue(snapCoveConfig_,
                                QStringLiteral("snapcove.clipboard.paste.copyShortcut"),
                                QStringLiteral("Ctrl+C"))
                .toString(),
            QKeySequence::PortableText));
        snapCovePaste_->setCutShortcut(QKeySequence::fromString(
            snapCoveConfigValue(snapCoveConfig_,
                                QStringLiteral("snapcove.clipboard.paste.cutShortcut"),
                                QStringLiteral("Ctrl+X"))
                .toString(),
            QKeySequence::PortableText));
        QHash<QString, QKeySequence> applicationShortcuts;
        for (const QString& rule : snapCoveConfigStringList(
                 snapCoveConfig_, QStringLiteral("snapcove.clipboard.paste.appShortcuts"), {}))
        {
            const int separator = rule.indexOf(QLatin1Char('='));
            if (separator <= 0)
            {
                continue;
            }
            const QString process = rule.left(separator).trimmed();
            const QString sequenceText = rule.mid(separator + 1).trimmed();
            const QKeySequence sequence =
                QKeySequence::fromString(sequenceText, QKeySequence::PortableText);
            if (!process.isEmpty() && !sequence.isEmpty())
            {
                applicationShortcuts.insert(process, sequence);
            }
        }
#if defined(Q_OS_LINUX)

        const QHash<QString, QKeySequence> terminalDefaults{
            {QStringLiteral("gnome-terminal*"), QKeySequence(QStringLiteral("Shift+Insert"))},
            {QStringLiteral("kgx"), QKeySequence(QStringLiteral("Shift+Insert"))},
            {QStringLiteral("konsole"), QKeySequence(QStringLiteral("Shift+Insert"))},
            {QStringLiteral("xfce4-terminal"), QKeySequence(QStringLiteral("Shift+Insert"))},
            {QStringLiteral("tilix"), QKeySequence(QStringLiteral("Shift+Insert"))},
            {QStringLiteral("terminator"), QKeySequence(QStringLiteral("Shift+Insert"))},
            {QStringLiteral("alacritty"), QKeySequence(QStringLiteral("Shift+Insert"))},
            {QStringLiteral("kitty"), QKeySequence(QStringLiteral("Shift+Insert"))},
            {QStringLiteral("wezterm*"), QKeySequence(QStringLiteral("Shift+Insert"))},
            {QStringLiteral("xterm"), QKeySequence(QStringLiteral("Shift+Insert"))},
            {QStringLiteral("urxvt"), QKeySequence(QStringLiteral("Shift+Insert"))},
        };
        for (auto it = terminalDefaults.cbegin(); it != terminalDefaults.cend(); ++it)
        {
            if (!applicationShortcuts.contains(it.key()))
            {
                applicationShortcuts.insert(it.key(), it.value());
            }
        }
#endif
        snapCovePaste_->setApplicationPasteShortcuts(applicationShortcuts);
    }

    if (snapCoveScripts_)
    {
        const bool scriptsEnabled =
            snapCoveConfigValue(snapCoveConfig_,
                                QStringLiteral("snapcove.clipboard.scripts.enabled"), false)
                .toBool();
        const QStringList onCopy =
            scriptsEnabled
                ? snapCoveConfigStringList(snapCoveConfig_,
                                           QStringLiteral("snapcove.clipboard.scripts.onCopy"), {})
                : QStringList();
        const QStringList onPaste =
            scriptsEnabled
                ? snapCoveConfigStringList(snapCoveConfig_,
                                           QStringLiteral("snapcove.clipboard.scripts.onPaste"), {})
                : QStringList();
        QString scriptError;
        snapCoveScripts_->setScripts(onCopy, onPaste, &scriptError);
    }
}

void SnapCoveClipboardService::refreshHotkeys()
{
    if (!snapCoveHotkeys_)
    {
        return;
    }
    snapCoveHotkeys_->unregisterAll();
    if (!snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.app.shortcutsEnabled"), true)
             .toBool())
    {
        return;
    }

    const auto registerOne = [this](int id, const QString& key, const QString& fallback)
    {
        const QString text = snapCoveConfigValue(snapCoveConfig_, key, fallback).toString();
        if (text.trimmed().isEmpty())
        {
            return;
        }
        const QKeySequence sequence = QKeySequence::fromString(text, QKeySequence::PortableText);
        if (sequence.isEmpty())
        {
            return;
        }
        QString error;
        if (!snapCoveHotkeys_->registerHotkey(id, sequence, &error) && !error.isEmpty())
        {
            SNAPCOVE_LOG_WARN(logcategory::Platform, error);
            emit snapCoveToast(error, true);
        }
    };

    registerOne(snapCoveQuickPasteHotkey, QStringLiteral("snapcove.clipboard.hotkey.quickPaste"),
                QStringLiteral("Ctrl+`"));

    for (int position = 1; position <= 10; ++position)
    {
        registerOne(positionHotkeyId(position),
                    QStringLiteral("snapcove.clipboard.hotkey.position.%1").arg(position),
                    QString());
    }

    const int bufferCount =
        std::clamp(snapCoveConfigValue(snapCoveConfig_,
                                       QStringLiteral("snapcove.clipboard.copyBuffers.count"), 5)
                       .toInt(),
                   1, 5);
    for (int slot = 0; slot < bufferCount; ++slot)
    {
        registerOne(copyBufferHotkeyId(slot, 0),
                    QStringLiteral("snapcove.clipboard.hotkey.buffer.copy.%1").arg(slot + 1),
                    QString());
        registerOne(copyBufferHotkeyId(slot, 1),
                    QStringLiteral("snapcove.clipboard.hotkey.buffer.paste.%1").arg(slot + 1),
                    QString());
        registerOne(copyBufferHotkeyId(slot, 2),
                    QStringLiteral("snapcove.clipboard.hotkey.buffer.cut.%1").arg(slot + 1),
                    QString());
    }
}

void SnapCoveClipboardService::rememberTargetWindow()
{
    if (snapCovePaste_)
    {
        snapCovePaste_->rememberForegroundWindow();
    }
}

qint64 SnapCoveClipboardService::captureNow(QString* error)
{
    if (!snapCoveCapture_ || !snapCoveStorage_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板服务未初始化");
        }
        return -1;
    }
    const qint64 before = snapCoveLastCapturedId_;
    snapCoveCapture_->requestCaptureNow();
    Q_UNUSED(before)
    return snapCoveLastCapturedId_;
}

qint64 SnapCoveClipboardService::createTextClip(const QString& text, const QString& quickPasteText,
                                                QString* error)
{
    if (!snapCoveStorage_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未初始化");
        }
        return -1;
    }
    SnapCoveClipboardItem item;
    item.created = QDateTime::currentDateTime();
    item.text = text;
    item.quickPasteText = quickPasteText;
    item.sourceApp = QStringLiteral("SnapCove");
    item.sourceTitle = QStringLiteral("手动新建");
    if (!text.isEmpty())
    {
        item.formats.append({QStringLiteral("CF_UNICODETEXT"), snapCoveUtf16Data(text)});
        item.formats.append({QStringLiteral("CF_TEXT"), snapCoveAnsiData(text)});
    }
    bool duplicate = false;
    const qint64 id = snapCoveStorage_->addClip(item, false, &duplicate, error);
    if (id > 0)
    {
        emit snapCoveClipAdded(id);
        emit snapCoveClipChanged();
    }
    return id;
}

qint64 SnapCoveClipboardService::createImageClip(const QImage& image, QString* error)
{
    if (!snapCoveStorage_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未初始化");
        }
        return -1;
    }
    if (image.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("图像为空");
        }
        return -1;
    }

    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");

    SnapCoveClipboardItem item;
    item.created = QDateTime::currentDateTime();
    item.text = QStringLiteral("<图片 %1×%2>").arg(image.width()).arg(image.height());
    item.sourceApp = QStringLiteral("SnapCove");
    item.sourceTitle = QStringLiteral("手动新建");
    item.formats.append({QStringLiteral("image/png"), png});
    item.formats.append({QStringLiteral("CF_DIB"), snapCoveDibData(image)});
    bool duplicate = false;
    const qint64 id = snapCoveStorage_->addClip(item, false, &duplicate, error);
    if (id > 0)
    {
        emit snapCoveClipAdded(id);
        emit snapCoveClipChanged();
    }
    return id;
}

bool SnapCoveClipboardService::pasteClip(qint64 id, SnapCoveClipboardPasteMode mode, QString* error)
{
    return pasteClipWithText(id, mode, QString(), error);
}

bool SnapCoveClipboardService::pasteClipWithText(qint64 id, SnapCoveClipboardPasteMode mode,
                                                 const QString& overrideText, QString* error)
{
    if (!snapCoveStorage_ || !snapCovePaste_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板服务未初始化");
        }
        return false;
    }

    QString loadError;
    const auto item = snapCoveStorage_->item(id, true, &loadError);
    if (!item)
    {
        if (error)
        {
            *error = loadError.isEmpty() ? QStringLiteral("找不到剪贴项") : loadError;
        }
        return false;
    }

    QString effectiveOverride = overrideText;
    SnapCoveClipboardPasteMode effectiveMode = mode;
    bool scriptChangedText = false;
    if (overrideText.isNull() && snapCoveScripts_ && snapCoveScripts_->hasPasteScripts())
    {
        const SnapCoveClipboardScripts::Result scriptResult = snapCoveScripts_->processPaste(*item);
        if (!scriptResult.error.isEmpty())
        {
            emit snapCoveToast(QStringLiteral("剪贴板脚本错误: %1").arg(scriptResult.error), true);
        }
        if (scriptResult.cancel)
        {
            if (error)
            {
                *error = QStringLiteral("剪贴板脚本取消了本次粘贴");
            }
            return false;
        }
        if (scriptResult.text != item->text)
        {
            effectiveOverride = scriptResult.text;
            scriptChangedText = true;
            if (effectiveMode != SnapCoveClipboardPasteMode::CopyOnly)
            {
                effectiveMode = SnapCoveClipboardPasteMode::PastePlainText;
            }
        }
    }

    QVector<SnapCoveClipboardFormat> formats = item->formats;
    if (!effectiveOverride.isNull())
    {
        formats.erase(std::remove_if(formats.begin(), formats.end(),
                                     [](const SnapCoveClipboardFormat& format)
                                     {
                                         return format.name == QStringLiteral("CF_UNICODETEXT") ||
                                                format.name == QStringLiteral("CF_TEXT");
                                     }),
                      formats.end());
        formats.prepend({QStringLiteral("CF_TEXT"), snapCoveAnsiData(effectiveOverride)});
        formats.prepend({QStringLiteral("CF_UNICODETEXT"), snapCoveUtf16Data(effectiveOverride)});
    }

    const bool plainOnly =
        effectiveMode == SnapCoveClipboardPasteMode::PastePlainText ||
        (scriptChangedText && effectiveMode == SnapCoveClipboardPasteMode::CopyOnly);
    QString clipboardError;
    if (!snapCovePaste_->writeToClipboard(formats, plainOnly, &clipboardError))
    {
        if (error)
        {
            *error = clipboardError;
        }
        return false;
    }

    if (effectiveMode != SnapCoveClipboardPasteMode::CopyOnly)
    {
        if (snapCovePaste_->targetWindow() == 0)
        {
            snapCovePaste_->rememberForegroundWindow();
        }
        QString pasteError;
        if (!snapCovePaste_->pasteToRememberedTarget(true, &pasteError))
        {
            if (error)
            {
                *error = pasteError;
            }
            emit snapCovePasteFailed(pasteError);
            return false;
        }
    }

    if (effectiveMode != SnapCoveClipboardPasteMode::CopyOnly)
    {
        QString markError;
        snapCoveStorage_->markPasted(
            id, effectiveMode != SnapCoveClipboardPasteMode::PasteKeepOrder, &markError);
        ++snapCoveTripPastes_;
        emit snapCoveClipChanged();
    }
    return true;
}

bool SnapCoveClipboardService::copyClip(qint64 id, QString* error)
{
    return pasteClip(id, SnapCoveClipboardPasteMode::CopyOnly, error);
}

bool SnapCoveClipboardService::copyTextToClipboard(const QString& text, QString* error) const
{
    if (!snapCovePaste_ || text.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("没有可复制的内容");
        }
        return false;
    }
    return snapCovePaste_->writeToClipboard(
        {{QStringLiteral("CF_UNICODETEXT"), snapCoveUtf16Data(text)},
         {QStringLiteral("CF_TEXT"), snapCoveAnsiData(text)}},
        false, error);
}

bool SnapCoveClipboardService::deleteClip(qint64 id, QString* error)
{
    if (!snapCoveStorage_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未初始化");
        }
        return false;
    }
    const bool removed = snapCoveStorage_->removeClip(id, error);
    if (removed)
    {
        emit snapCoveClipChanged();
    }
    return removed;
}

bool SnapCoveClipboardService::updateClip(qint64 id, const QString& text,
                                          const QString& quickPasteText, QString* error)
{
    if (!snapCoveStorage_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未初始化");
        }
        return false;
    }
    QString loadError;
    const auto item = snapCoveStorage_->item(id, true, &loadError);
    if (!item)
    {
        if (error)
        {
            *error = loadError.isEmpty() ? QStringLiteral("找不到剪贴项") : loadError;
        }
        return false;
    }
    QVector<SnapCoveClipboardFormat> formats = item->formats;
    formats.erase(std::remove_if(formats.begin(), formats.end(),
                                 [](const SnapCoveClipboardFormat& format)
                                 {
                                     return format.name == QStringLiteral("CF_UNICODETEXT") ||
                                            format.name == QStringLiteral("CF_TEXT");
                                 }),
                  formats.end());
    if (!text.isEmpty())
    {
        formats.prepend({QStringLiteral("CF_TEXT"), snapCoveAnsiData(text)});
        formats.prepend({QStringLiteral("CF_UNICODETEXT"), snapCoveUtf16Data(text)});
    }
    const bool updated = snapCoveStorage_->updateClip(id, text, quickPasteText, formats, error);
    if (updated)
    {
        emit snapCoveClipChanged();
    }
    return updated;
}

QString SnapCoveClipboardService::plainText(qint64 id) const
{
    if (!snapCoveStorage_)
    {
        return {};
    }
    QString error;
    const auto formats = snapCoveStorage_->formats(id, &error);
    return snapCoveClipboardTextFromFormats(formats);
}

bool SnapCoveClipboardService::registerClipHotkey(qint64 id, const QKeySequence& sequence,
                                                  QString* error)
{
    if (!snapCoveHotkeys_ || id <= 0)
    {
        if (error)
        {
            *error = QStringLiteral("剪贴项或热键服务无效");
        }
        return false;
    }
    if (sequence.isEmpty())
    {
        unregisterClipHotkey(id);
        return true;
    }
    const auto existing = snapCoveClipHotkeys_.constFind(id);
    if (existing != snapCoveClipHotkeys_.constEnd())
    {
        snapCoveHotkeys_->unregisterHotkey(existing.value());
        snapCoveClipHotkeys_.erase(existing);
    }
    const int hotkeyId = snapCoveNextClipHotkeyId_++;
    QString registerError;
    if (!snapCoveHotkeys_->registerHotkey(hotkeyId, sequence, &registerError))
    {
        if (snapCoveStorage_)
        {
            snapCoveStorage_->setClipShortcut(id, 0, false, nullptr);
        }
        if (error)
        {
            *error = registerError;
        }
        return false;
    }
    snapCoveClipHotkeys_.insert(id, hotkeyId);
    if (snapCoveStorage_)
    {
        QString storageError;
        snapCoveStorage_->setClipShortcut(id, snapCoveEncodeHotkey(sequence), true, &storageError);
    }
    return true;
}

void SnapCoveClipboardService::unregisterClipHotkey(qint64 id)
{
    if (id <= 0)
    {
        return;
    }
    const auto it = snapCoveClipHotkeys_.find(id);
    if (it != snapCoveClipHotkeys_.end())
    {
        if (snapCoveHotkeys_)
        {
            snapCoveHotkeys_->unregisterHotkey(it.value());
        }
        snapCoveClipHotkeys_.erase(it);
    }
    if (snapCoveStorage_)
    {
        snapCoveStorage_->setClipShortcut(id, 0, false, nullptr);
    }
}

void SnapCoveClipboardService::reloadClipHotkeys()
{
    if (!snapCoveHotkeys_ || !snapCoveStorage_)
    {
        return;
    }
    for (auto it = snapCoveClipHotkeys_.cbegin(); it != snapCoveClipHotkeys_.cend(); ++it)
    {
        snapCoveHotkeys_->unregisterHotkey(it.value());
    }
    snapCoveClipHotkeys_.clear();
    snapCoveNextClipHotkeyId_ = 10000;

    SnapCoveClipboardQuery query;
    query.limit = -1;
    query.includeGroups = false;
    QString error;
    const QVector<SnapCoveClipboardItem> items = snapCoveStorage_->items(query, &error);
    for (const SnapCoveClipboardItem& item : items)
    {
        if (item.shortcut == 0)
        {
            continue;
        }
        const QKeySequence sequence = snapCoveDecodeHotkey(item.shortcut);
        if (sequence.isEmpty())
        {
            continue;
        }
        const int hotkeyId = snapCoveNextClipHotkeyId_++;
        QString registerError;
        if (snapCoveHotkeys_->registerHotkey(hotkeyId, sequence, &registerError))
        {
            snapCoveClipHotkeys_.insert(item.id, hotkeyId);
        }
    }
}

bool SnapCoveClipboardService::copyBufferToSlot(int slot, bool cut, QString* error)
{
    if (!snapCovePaste_)
    {
        if (error)
        {
            *error = QStringLiteral("剪贴板服务未初始化");
        }
        return false;
    }
    if (snapCovePaste_->targetWindow() == 0)
    {
        snapCovePaste_->rememberForegroundWindow();
    }
    if (snapCovePaste_->targetWindow() == 0)
    {
        if (error)
        {
            *error = QStringLiteral("没有可复制的目标窗口");
        }
        return false;
    }
    QString sendError;
    const bool sent =
        cut ? snapCovePaste_->sendCut(&sendError) : snapCovePaste_->sendCopy(&sendError);
    if (!sent)
    {
        if (error)
        {
            *error = sendError;
        }
        return false;
    }
    const int targetSlot = std::clamp(slot, 1, 5);
    QTimer::singleShot(
        220, this,
        [this, targetSlot]
        {
            if (snapCoveCapture_)
            {
                snapCoveCapture_->requestCaptureNow();
            }
            QTimer::singleShot(
                280, this,
                [this, targetSlot]
                {
                    if (snapCoveLastCapturedId_ > 0 && snapCoveStorage_)
                    {
                        QString assignError;
                        snapCoveStorage_->assignCopyBuffer(targetSlot, snapCoveLastCapturedId_,
                                                           &assignError);
                        emit snapCoveToast(QStringLiteral("已复制到缓冲区 %1").arg(targetSlot),
                                           false);
                    }
                });
        });
    return true;
}

void SnapCoveClipboardService::showQuickPaste()
{
    if (snapCoveQuickPasteVisible_)
    {
        return;
    }
    snapCoveQuickPasteVisible_ = true;
    emit snapCoveQuickPasteRequested();
}

void SnapCoveClipboardService::hideQuickPaste()
{
    if (!snapCoveQuickPasteVisible_)
    {
        return;
    }
    snapCoveQuickPasteVisible_ = false;
    emit snapCoveQuickPasteHideRequested();
}

void SnapCoveClipboardService::toggleQuickPaste()
{
    if (snapCoveQuickPasteVisible_)
    {
        hideQuickPaste();
    }
    else
    {
        showQuickPaste();
    }
}

bool SnapCoveClipboardService::isQuickPasteVisible() const
{
    return snapCoveQuickPasteVisible_;
}

void SnapCoveClipboardService::setQuickPasteVisible(bool visible)
{
    snapCoveQuickPasteVisible_ = visible;
}

int SnapCoveClipboardService::quickPasteHotkeyId()
{
    return snapCoveQuickPasteHotkey;
}

int SnapCoveClipboardService::positionHotkeyId(int position)
{
    return snapCovePositionHotkeyBase + std::clamp(position, 1, 10);
}

int SnapCoveClipboardService::copyBufferHotkeyId(int slot, int action)
{
    return snapCoveCopyBufferHotkeyBase + std::clamp(slot, 0, 4) * 3 + std::clamp(action, 0, 2);
}

int SnapCoveClipboardService::clipHotkeyId(int index)
{
    return snapCoveClipHotkeyBase + std::clamp(index, 0, 4000);
}

qint64 SnapCoveClipboardService::encodeClipHotkey(const QKeySequence& sequence)
{
    return snapCoveEncodeHotkey(sequence);
}

QKeySequence SnapCoveClipboardService::decodeClipHotkey(qint64 encoded)
{
    return snapCoveDecodeHotkey(encoded);
}

void SnapCoveClipboardService::snapCoveHandleHotkey(int id)
{
    if (id == snapCoveQuickPasteHotkey)
    {
        if (snapCoveQuickPasteVisible_)
        {
            hideQuickPaste();
        }
        else
        {
            rememberTargetWindow();
            showQuickPaste();
        }
        return;
    }

    if (id >= snapCovePositionHotkeyBase && id < snapCovePositionHotkeyBase + 20)
    {
        const int position = id - snapCovePositionHotkeyBase;
        SnapCoveClipboardQuery query;
        query.limit = position;
        query.includeGroups = false;
        query.sort = QStringLiteral("newest");
        QString error;
        const QVector<SnapCoveClipboardItem> items = snapCoveStorage_->items(query, &error);
        if (items.size() >= position && position > 0)
        {
            rememberTargetWindow();
            QString pasteError;
            if (!pasteClip(items.at(position - 1).id, SnapCoveClipboardPasteMode::Paste,
                           &pasteError))
            {
                emit snapCoveToast(pasteError, true);
            }
        }
        return;
    }

    if (id >= snapCoveCopyBufferHotkeyBase && id < snapCoveCopyBufferHotkeyBase + 15)
    {
        const int offset = id - snapCoveCopyBufferHotkeyBase;
        const int slot = offset / 3;
        const int action = offset % 3;
        if (action == 1)
        {
            QString error;
            const qint64 clipId = snapCoveStorage_->copyBufferClip(slot, &error);
            if (clipId > 0)
            {
                rememberTargetWindow();
                QString pasteError;
                if (!pasteClip(clipId, SnapCoveClipboardPasteMode::Paste, &pasteError))
                {
                    emit snapCoveToast(pasteError, true);
                }
            }
        }
        else
        {
            QString copyError;
            if (!copyBufferToSlot(slot, action == 2, &copyError) && !copyError.isEmpty())
            {
                emit snapCoveToast(copyError, true);
            }
        }
        return;
    }

    if (id >= snapCoveClipHotkeyBase)
    {
        qint64 clipId = -1;
        for (auto it = snapCoveClipHotkeys_.cbegin(); it != snapCoveClipHotkeys_.cend(); ++it)
        {
            if (it.value() == id)
            {
                clipId = it.key();
                break;
            }
        }
        if (clipId > 0)
        {
            rememberTargetWindow();
            QString pasteError;
            if (!pasteClip(clipId, SnapCoveClipboardPasteMode::Paste, &pasteError))
            {
                emit snapCoveToast(pasteError, true);
            }
        }
    }
}

void SnapCoveClipboardService::snapCoveCaptureClip(const SnapCoveClipboardItem& item)
{
    if (!snapCoveStorage_ || !snapCoveMonitoringEnabled_)
    {
        return;
    }
    SnapCoveClipboardItem processed = item;
    if (snapCoveScripts_ && snapCoveScripts_->hasCopyScripts())
    {
        const SnapCoveClipboardScripts::Result scriptResult = snapCoveScripts_->processCopy(item);
        if (!scriptResult.error.isEmpty())
        {
            emit snapCoveToast(QStringLiteral("剪贴板脚本错误: %1").arg(scriptResult.error), true);
        }
        if (scriptResult.cancel)
        {
            return;
        }
        if (!scriptResult.text.isNull() || !scriptResult.quickPasteText.isNull())
        {
            if (scriptResult.text != item.text)
            {
                snapCoveReplaceTextFormats(&processed, scriptResult.text);
            }
            processed.text = scriptResult.text;
            processed.quickPasteText = scriptResult.quickPasteText;
        }
    }
    bool duplicate = false;
    QString error;
    const bool dedupe =
        snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.clipboard.dedupe"), true)
            .toBool();
    const qint64 id = snapCoveStorage_->addClip(processed, !dedupe, &duplicate, &error);
    if (id <= 0)
    {
        if (!error.isEmpty())
        {
            SNAPCOVE_LOG_WARN(logcategory::Storage,
                              QStringLiteral("剪贴项入库失败: %1").arg(error));
            emit snapCoveToast(error, true);
        }
        return;
    }
    snapCoveLastCapturedId_ = id;
    ++snapCoveTripCopies_;

    if (snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.clipboard.copySound"), false)
            .toBool())
    {
#if defined(Q_OS_WIN)
        ::MessageBeep(MB_OK);
#else
        QApplication::beep();
#endif
    }

    const int maxEntries =
        snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.clipboard.maxEntries"), 2000)
            .toInt();
    if (maxEntries > 0)
    {
        QString pruneError;
        const int maxAgeDays =
            snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.clipboard.maxAgeDays"), 0)
                .toInt();
        snapCoveStorage_->prune(maxEntries, maxAgeDays, &pruneError);
    }

    emit snapCoveClipboardCaptured(processed);
    emit snapCoveClipAdded(id);
    emit snapCoveClipChanged();
}

}
