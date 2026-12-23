// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : X11 可用性与错误处理辅助

#pragma once

#include <QImage>
#include <QKeySequence>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QVector>

#include <functional>
#include <memory>

namespace snapcove::x11
{

bool available();

bool compositingAvailable();
void flush();
QString lastError();

void installErrorHandler();
void clearLastErrorCode();
int lastErrorCode();

QVector<quintptr> topLevelWindows(bool topMostFirst);

QString windowTitle(quintptr window);
QString windowClassName(quintptr window);
quint32 windowProcessId(quintptr window);
QString processName(quint32 processId);
bool isMapped(quintptr window);
bool isHidden(quintptr window);
bool isOwnWindow(quintptr window);
bool isOverrideRedirect(quintptr window);
bool isShellLikeWindow(quintptr window);

QRect clientRect(quintptr window);

QRect contentRect(quintptr window);
QRect frameRect(quintptr window);
QPoint clientOrigin(quintptr window);

quintptr topLevelAncestor(quintptr window);

quintptr parentWindow(quintptr window);

quintptr childAt(quintptr window, const QPoint& point, int maxDepth = 8);

quintptr windowAt(const QPoint& point, bool includeOwn, bool deepest);

QVector<quintptr> windowsIntersecting(const QRect& rect, bool ownOnly);

quintptr activeWindow();
quintptr selectionOwnerWindow(bool clipboard = true);
bool activateWindow(quintptr window);
bool closeWindow(quintptr window);
void raiseWindow(quintptr window);
bool setWindowAbove(quintptr window, bool above);

bool setWindowInputPassthrough(quintptr window, bool passthrough);

bool windowInputPassthrough(quintptr window);

bool setWindowMapped(quintptr window, bool mapped);

bool setWindowBackgroundImage(quintptr window, const QImage& image);

QPoint cursorPosition();
bool warpCursor(const QPoint& point);
bool sendPointerMove(const QPoint& point, QString* error);

bool sendWheelAt(const QPoint& point, int notches, bool horizontal, QString* error);
bool sendScrollKey(int direction, QString* error);
bool sendLeftClick(QString* error);
bool sendRightClick(QString* error);
bool sendKeySequence(const QKeySequence& sequence, QString* error);

unsigned long keySymbolForQtKey(int key);

enum class RawEventKind
{
    MotionEvent,
    ButtonDown,
    ButtonUp,
    KeyDown,
    KeyUp,
};

class GlobalInputMonitor
{
  public:
    using WheelCallback = std::function<void(int delta, const QPoint& point, bool horizontal)>;
    using KeyCallback = std::function<void(unsigned int keySym, unsigned int state)>;

    using RawCallback = std::function<void(RawEventKind kind, int detail, unsigned int state,
                                           const QPoint& pointer)>;

    GlobalInputMonitor();
    ~GlobalInputMonitor();

    bool start(WheelCallback wheel, KeyCallback key, QString* error);
    bool startRaw(RawCallback callback, QString* error);
    void stop();
    bool isRunning() const;

  private:
    class Impl;
    std::unique_ptr<Impl> snapCoveImpl_;
};

}
