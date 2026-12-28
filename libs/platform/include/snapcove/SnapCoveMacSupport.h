// @Author      ：幸运锦鲤
// @Time        : 2026-12-01
// @version     : C++
// @Update time : 2026-12-23
// @Description : macOS 权限与系统能力检查

#pragma once

#include <QImage>
#include <QKeySequence>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>

#if defined(Q_OS_MACOS)

namespace snapcove::mac
{

constexpr int floatingWindowLevel = 3;
constexpr int statusWindowLevel = 25;
constexpr int overlayChromeWindowLevel = 26;

void setOverlayChromeGuard(bool active);
int topmostWindowLevel();
bool promoteOverlayWindow(quintptr windowNumber);
bool setTopmostWindowLevel(quintptr windowNumber);

bool available();
QString lastError();

bool screenCaptureAuthorized();
bool requestScreenCaptureAccess();
bool openScreenCapturePrivacySettings();
bool accessibilityAuthorized();
bool promptAccessibilityAccess();

QPoint physicalToDip(const QPoint& physical);
QRect physicalToDip(const QRect& physical);
QPoint dipToPhysical(const QPoint& dip);
QRect dipToPhysical(const QRect& dip);

QVector<quintptr> displayIds();
quintptr displayIdAtDipPoint(const QPoint& dipPoint);
quint64 clipboardChangeCount();

quintptr windowAt(const QPoint& physicalPoint, bool includeOwn);
QVector<quintptr> windowsIntersecting(const QRect& physicalRect, bool ownOnly);
QString windowTitle(quintptr window);
QString windowClassName(quintptr window);
QString processName(quintptr window);
quint32 processId(quintptr window);
bool isMapped(quintptr window);
bool isOwnWindow(quintptr window);
bool isShellLikeWindow(quintptr window);
QRect frameRect(quintptr window);
QRect clientRect(quintptr window);
quintptr topLevelAncestor(quintptr window);
quintptr childAt(quintptr window, const QPoint& physicalPoint, int maxDepth);
quintptr activeWindow();
bool activateWindow(quintptr window);
bool raiseWindow(quintptr window);
bool setWindowMapped(quintptr window, bool mapped);
QPoint cursorPosition();

quintptr windowNumberForNativeView(quintptr nativeView);

bool setWindowLevel(quintptr window, int level);

bool setWindowSharingNone(quintptr window, bool excludeFromCapture);
bool setWindowIgnoresMouseEvents(quintptr window, bool ignores);
bool bringApplicationToFront();

bool warpCursor(const QPoint& physicalPoint);
bool sendWheelAt(const QPoint& physicalPoint, int notches, bool horizontal, QString* error);
bool sendLeftClick(const QPoint& physicalPoint, QString* error);
bool sendRightClick(const QPoint& physicalPoint, QString* error);
bool sendKeySequence(const QKeySequence& sequence, QString* error);

bool keyCodeForQtKey(int qtKey, unsigned short* keyCode);
unsigned long long eventFlagsForQtKey(int qtKey);

using MacHotkeyHandler = void (*)(void* context, int id);
bool hotkeyInitialize(void* context, MacHotkeyHandler handler, QString* error);
void hotkeyShutdown();
bool hotkeyRegister(int id, const QKeySequence& sequence, QString* error);
void hotkeyUnregister(int id);
void hotkeyUnregisterAll();

void hotkeySetHandler(int id, void* context, MacHotkeyHandler handler);

enum class MacInputKind
{
    MouseMove,
    MouseDown,
    MouseUp,
    Wheel,
    KeyDown,
    KeyUp
};

struct MacInputEvent
{
    MacInputKind kind = MacInputKind::MouseMove;
    qint64 timestampMs = 0;

    int x = 0;
    int y = 0;

    int detail = 0;

    bool horizontal = false;
};

using MacInputHandler = void (*)(void* context, const MacInputEvent& event);

bool inputMonitorAddMouse(void* token, void* context, MacInputHandler handler, QString* error);
void inputMonitorRemoveMouse(void* token);
bool inputMonitorAddKeyboard(void* token, void* context, MacInputHandler handler, QString* error);
void inputMonitorRemoveKeyboard(void* token);

using MacAudioSampleHandler = void (*)(void* context, const qint16* samples, int frames,
                                       int channels);
bool audioHasDevice(bool systemAudio, QString* error);
bool audioStart(bool systemAudio, void* context, MacAudioSampleHandler handler, int* sampleRate,
                int* channels, QString* error);
void audioStop(void* context);
bool audioSaveAndBoostMicrophoneVolume(QString* error);
void audioRestoreMicrophoneVolume();

using MacCameraFrameHandler = void (*)(void* context);
QStringList cameraDevices(QString* error);
bool cameraStart(int deviceIndex, const QSize& requestedSize, QSize* actualSize, void* context,
                 MacCameraFrameHandler frameHandler, QString* error);
void cameraStop(void* context);
bool cameraLatestFrame(void* context, QImage* frame, qint64* timestampMs);

}

#endif
