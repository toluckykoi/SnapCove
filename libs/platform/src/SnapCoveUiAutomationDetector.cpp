// @Author      ：幸运锦鲤
// @Time        : 2026-11-19
// @version     : C++
// @Update time : 2026-12-23
// @Description : UI 自动化元素检测实现

#include <snapcove/SnapCoveUiAutomationDetector.h>

#include <QDateTime>
#include <QHash>
#include <QVector>

#if defined(Q_OS_WIN)
#include <objbase.h>
#include <oleauto.h>
#include <windows.h>
#include <UIAutomation.h>

#include <atomic>
#include <condition_variable>
#include <limits>
#include <mutex>
#include <thread>

#elif defined(Q_OS_LINUX)
#include <snapcove/SnapCoveLinuxSession.h>
#include <snapcove/SnapCoveX11Support.h>

#include <QCoreApplication>
#include <QPoint>
#include <QRect>
#include <QThread>
#include <QTimer>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <limits>
#include <mutex>
#include <thread>
#include <vector>

#if defined(SNAPCOVE_HAVE_ATSPI)
#include <atspi/atspi.h>
#endif
#elif defined(Q_OS_MACOS)
#include <snapcove/SnapCoveMacSupport.h>

#include <ApplicationServices/ApplicationServices.h>

#include <QPoint>
#include <QRect>

#include <atomic>
#include <condition_variable>
#include <limits>
#include <mutex>
#include <thread>
#else
#include <mutex>
#endif

#include <algorithm>

namespace snapcove
{

namespace
{

std::atomic<bool> g_snapCoveElementDetectionEnabled{
    !qEnvironmentVariableIsSet("SNAPCOVE_DISABLE_ELEMENT_DETECTION") &&
    !qEnvironmentVariableIsSet("SNAPCOVE_DISABLE_ATSPI")};

constexpr int snapCoveButtonControlTypeId = 50000;
constexpr int snapCoveCalendarControlTypeId = 50001;
constexpr int snapCoveCheckBoxControlTypeId = 50002;
constexpr int snapCoveComboBoxControlTypeId = 50003;
constexpr int snapCoveEditControlTypeId = 50004;
constexpr int snapCoveHyperlinkControlTypeId = 50005;
constexpr int snapCoveImageControlTypeId = 50006;
constexpr int snapCoveListItemControlTypeId = 50007;
constexpr int snapCoveListControlTypeId = 50008;
constexpr int snapCoveMenuControlTypeId = 50009;
constexpr int snapCoveMenuBarControlTypeId = 50010;
constexpr int snapCoveMenuItemControlTypeId = 50011;
constexpr int snapCoveProgressBarControlTypeId = 50012;
constexpr int snapCoveRadioButtonControlTypeId = 50013;
constexpr int snapCoveScrollBarControlTypeId = 50014;
constexpr int snapCoveSliderControlTypeId = 50015;
constexpr int snapCoveSpinnerControlTypeId = 50016;
constexpr int snapCoveStatusBarControlTypeId = 50017;
constexpr int snapCoveTabControlTypeId = 50018;
constexpr int snapCoveTabItemControlTypeId = 50019;
constexpr int snapCoveTextControlTypeId = 50020;
constexpr int snapCoveToolBarControlTypeId = 50021;
constexpr int snapCoveToolTipControlTypeId = 50022;
constexpr int snapCoveTreeControlTypeId = 50023;
constexpr int snapCoveTreeItemControlTypeId = 50024;
constexpr int snapCoveCustomControlTypeId = 50025;
constexpr int snapCoveGroupControlTypeId = 50026;
constexpr int snapCoveThumbControlTypeId = 50027;
constexpr int snapCoveDataGridControlTypeId = 50028;
constexpr int snapCoveDataItemControlTypeId = 50029;
constexpr int snapCoveDocumentControlTypeId = 50030;
constexpr int snapCoveSplitButtonControlTypeId = 50031;
constexpr int snapCoveWindowControlTypeId = 50032;
constexpr int snapCovePaneControlTypeId = 50033;
constexpr int snapCoveHeaderControlTypeId = 50034;
constexpr int snapCoveHeaderItemControlTypeId = 50035;
constexpr int snapCoveTableControlTypeId = 50036;
constexpr int snapCoveTitleBarControlTypeId = 50037;
constexpr int snapCoveSeparatorControlTypeId = 50038;
constexpr int snapCoveSemanticZoomControlTypeId = 50039;
constexpr int snapCoveAppBarControlTypeId = 50040;

constexpr int snapCoveAsyncResultMaxDistance = 3;
constexpr int snapCoveAsyncResultFreshMs = 600;
constexpr int snapCoveAsyncSkipReuseMs = 400;

}

QString SnapCoveUiAutomationDetector::controlTypeName(int controlType)
{
    switch (controlType)
    {
    case snapCoveButtonControlTypeId:
        return QStringLiteral("Button");
    case snapCoveCalendarControlTypeId:
        return QStringLiteral("Calendar");
    case snapCoveCheckBoxControlTypeId:
        return QStringLiteral("CheckBox");
    case snapCoveComboBoxControlTypeId:
        return QStringLiteral("ComboBox");
    case snapCoveEditControlTypeId:
        return QStringLiteral("Edit");
    case snapCoveHyperlinkControlTypeId:
        return QStringLiteral("Hyperlink");
    case snapCoveImageControlTypeId:
        return QStringLiteral("Image");
    case snapCoveListItemControlTypeId:
        return QStringLiteral("ListItem");
    case snapCoveListControlTypeId:
        return QStringLiteral("List");
    case snapCoveMenuControlTypeId:
        return QStringLiteral("Menu");
    case snapCoveMenuBarControlTypeId:
        return QStringLiteral("MenuBar");
    case snapCoveMenuItemControlTypeId:
        return QStringLiteral("MenuItem");
    case snapCoveProgressBarControlTypeId:
        return QStringLiteral("ProgressBar");
    case snapCoveRadioButtonControlTypeId:
        return QStringLiteral("RadioButton");
    case snapCoveScrollBarControlTypeId:
        return QStringLiteral("ScrollBar");
    case snapCoveSliderControlTypeId:
        return QStringLiteral("Slider");
    case snapCoveSpinnerControlTypeId:
        return QStringLiteral("Spinner");
    case snapCoveStatusBarControlTypeId:
        return QStringLiteral("StatusBar");
    case snapCoveTabControlTypeId:
        return QStringLiteral("Tab");
    case snapCoveTabItemControlTypeId:
        return QStringLiteral("TabItem");
    case snapCoveTextControlTypeId:
        return QStringLiteral("Text");
    case snapCoveToolBarControlTypeId:
        return QStringLiteral("ToolBar");
    case snapCoveToolTipControlTypeId:
        return QStringLiteral("ToolTip");
    case snapCoveTreeControlTypeId:
        return QStringLiteral("Tree");
    case snapCoveTreeItemControlTypeId:
        return QStringLiteral("TreeItem");
    case snapCoveCustomControlTypeId:
        return QStringLiteral("Custom");
    case snapCoveGroupControlTypeId:
        return QStringLiteral("Group");
    case snapCoveThumbControlTypeId:
        return QStringLiteral("Thumb");
    case snapCoveDataGridControlTypeId:
        return QStringLiteral("DataGrid");
    case snapCoveDataItemControlTypeId:
        return QStringLiteral("DataItem");
    case snapCoveDocumentControlTypeId:
        return QStringLiteral("Document");
    case snapCoveSplitButtonControlTypeId:
        return QStringLiteral("SplitButton");
    case snapCoveWindowControlTypeId:
        return QStringLiteral("Window");
    case snapCovePaneControlTypeId:
        return QStringLiteral("Pane");
    case snapCoveHeaderControlTypeId:
        return QStringLiteral("Header");
    case snapCoveHeaderItemControlTypeId:
        return QStringLiteral("HeaderItem");
    case snapCoveTableControlTypeId:
        return QStringLiteral("Table");
    case snapCoveTitleBarControlTypeId:
        return QStringLiteral("TitleBar");
    case snapCoveSeparatorControlTypeId:
        return QStringLiteral("Separator");
    case snapCoveSemanticZoomControlTypeId:
        return QStringLiteral("SemanticZoom");
    case snapCoveAppBarControlTypeId:
        return QStringLiteral("AppBar");
    default:
        break;
    }
    return QString();
}

#if defined(Q_OS_WIN)

namespace
{

IUIAutomation* snapCoveCreateAutomation(int connectionTimeoutMs)
{
    IUIAutomation* automation = nullptr;
    const HRESULT created = CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER,
                                             IID_PPV_ARGS(&automation));
    if (FAILED(created) || !automation)
    {
        return nullptr;
    }
    IUIAutomation2* automation2 = nullptr;
    if (SUCCEEDED(automation->QueryInterface(IID_PPV_ARGS(&automation2))) && automation2)
    {
        automation2->put_ConnectionTimeout(connectionTimeoutMs);
        automation2->put_TransactionTimeout(connectionTimeoutMs);
        automation2->Release();
    }
    return automation;
}

constexpr qint64 snapCoveUiaProbeBudgetMs = 150;
constexpr int snapCoveUiaMaxVisitedNodes = 600;

constexpr qint64 snapCoveUiaNegativeReuseMs = 700;

thread_local qint64 g_snapCoveUiaDeadlineMs = 0;

bool snapCoveUiaDeadlineExpired()
{
    return g_snapCoveUiaDeadlineMs > 0 &&
           QDateTime::currentMSecsSinceEpoch() > g_snapCoveUiaDeadlineMs;
}

IUIAutomationCacheRequest* snapCoveCreateCacheRequest(IUIAutomation* automation)
{
    if (!automation)
    {
        return nullptr;
    }
    IUIAutomationCacheRequest* cache = nullptr;
    if (FAILED(automation->CreateCacheRequest(&cache)) || !cache)
    {
        return nullptr;
    }
    cache->AddProperty(UIA_BoundingRectanglePropertyId);
    cache->AddProperty(UIA_ControlTypePropertyId);
    cache->AddProperty(UIA_NativeWindowHandlePropertyId);
    cache->AddProperty(UIA_ProcessIdPropertyId);
    cache->AddProperty(UIA_NamePropertyId);
    return cache;
}

QString snapCoveTakeBstr(BSTR value)
{
    if (!value)
    {
        return QString();
    }
    const QString text = QString::fromWCharArray(value, int(SysStringLen(value))).trimmed();
    SysFreeString(value);
    return text;
}

HWND snapCoveWalkToWindow(IUIAutomationTreeWalker* walker, IUIAutomationElement* start)
{
    if (!walker || !start)
    {
        return nullptr;
    }
    HWND handle = nullptr;
    IUIAutomationElement* current = start;
    for (int depth = 0; depth < 8; ++depth)
    {
        IUIAutomationElement* parent = nullptr;
        if (FAILED(walker->GetParentElement(current, &parent)) || !parent)
        {
            break;
        }
        UIA_HWND parentHandle = nullptr;
        if (SUCCEEDED(parent->get_CurrentNativeWindowHandle(&parentHandle)) && parentHandle)
        {
            handle = reinterpret_cast<HWND>(parentHandle);
        }
        if (current != start)
        {
            current->Release();
        }
        current = parent;
        if (handle)
        {
            break;
        }
    }
    if (current != start)
    {
        current->Release();
    }
    return handle;
}

HWND snapCoveResolveElementRoot(IUIAutomation* automation, IUIAutomationElement* hit, HWND handle)
{
    if (!automation || !hit || handle)
    {
        return handle;
    }
    IUIAutomationTreeWalker* walker = nullptr;
    if (SUCCEEDED(automation->get_ControlViewWalker(&walker)) && walker)
    {
        handle = snapCoveWalkToWindow(walker, hit);
        walker->Release();
    }
    if (!handle && SUCCEEDED(automation->get_RawViewWalker(&walker)) && walker)
    {
        handle = snapCoveWalkToWindow(walker, hit);
        walker->Release();
    }
    return handle;
}

struct SnapCoveElementNode
{
    QRect frame;
    quintptr handle = 0;
    int controlType = 0;
    QString name;
};

bool snapCoveRectToFrame(const RECT& rect, QRect* frame)
{
    if (!frame)
    {
        return false;
    }
    const qint64 width = qint64(rect.right) - qint64(rect.left);
    const qint64 height = qint64(rect.bottom) - qint64(rect.top);
    if (width < 1 || height < 1 || width > std::numeric_limits<int>::max() ||
        height > std::numeric_limits<int>::max())
    {
        return false;
    }
    *frame = QRect(int(rect.left), int(rect.top), int(width), int(height));
    return !frame->isEmpty();
}

bool snapCoveReadElementNode(IUIAutomationElement* node, SnapCoveElementNode* out)
{
    if (!node || !out)
    {
        return false;
    }
    RECT rect{};
    if (FAILED(node->get_CachedBoundingRectangle(&rect)))
    {
        return false;
    }
    if (!snapCoveRectToFrame(rect, &out->frame))
    {
        return false;
    }
    UIA_HWND handle = nullptr;
    if (SUCCEEDED(node->get_CachedNativeWindowHandle(&handle)) && handle)
    {
        out->handle = reinterpret_cast<quintptr>(handle);
    }
    CONTROLTYPEID controlType = 0;
    if (SUCCEEDED(node->get_CachedControlType(&controlType)))
    {
        out->controlType = int(controlType);
    }
    BSTR name = nullptr;
    const HRESULT nameResult = node->get_CachedName(&name);
    if (SUCCEEDED(nameResult))
    {
        out->name = snapCoveTakeBstr(name);
    }
    else if (name)
    {
        SysFreeString(name);
    }
    return true;
}

bool snapCoveFindDeepestElement(IUIAutomationCondition* condition, IUIAutomationCacheRequest* cache,
                                IUIAutomationElement* root, const QPoint& point,
                                SnapCoveElementNode* out)
{
    if (!condition || !cache || !root || !out)
    {
        return false;
    }
    IUIAutomationElementArray* descendants = nullptr;
    if (FAILED(root->FindAllBuildCache(TreeScope_Descendants, condition, cache, &descendants)) ||
        !descendants)
    {
        return false;
    }

    int length = 0;
    descendants->get_Length(&length);
    bool found = false;
    qint64 bestArea = std::numeric_limits<qint64>::max();
    int visited = 0;
    for (int index = 0; index < length; ++index)
    {

        if (visited >= snapCoveUiaMaxVisitedNodes || snapCoveUiaDeadlineExpired())
        {
            break;
        }
        ++visited;
        IUIAutomationElement* candidate = nullptr;
        if (FAILED(descendants->GetElement(index, &candidate)) || !candidate)
        {
            continue;
        }
        SnapCoveElementNode node;
        if (snapCoveReadElementNode(candidate, &node) && node.frame.contains(point))
        {

            const qint64 area = qint64(node.frame.width()) * node.frame.height();
            if (area < bestArea)
            {
                bestArea = area;
                *out = node;
                found = true;
            }
        }
        candidate->Release();
    }
    descendants->Release();
    return found;
}

bool snapCoveProbeElementInWindow(IUIAutomation* automation, IUIAutomationCondition* condition,
                                  IUIAutomationCacheRequest* cache, HWND window,
                                  const QPoint& point, SnapCoveUiAutomationElement* element)
{
    if (!automation || !condition || !cache || !window || !element)
    {
        return false;
    }
    *element = SnapCoveUiAutomationElement{};
    g_snapCoveUiaDeadlineMs = QDateTime::currentMSecsSinceEpoch() + snapCoveUiaProbeBudgetMs;

    const HWND rootWindow = GetAncestor(window, GA_ROOT);
    const HWND owner = rootWindow ? rootWindow : window;

    SnapCoveElementNode node;
    bool found = false;

    IUIAutomationElement* hit = nullptr;
    if (SUCCEEDED(
            automation->ElementFromPointBuildCache(POINT{point.x(), point.y()}, cache, &hit)) &&
        hit)
    {
        UIA_HWND hitWindow = nullptr;
        if (SUCCEEDED(hit->get_CachedNativeWindowHandle(&hitWindow)) && hitWindow)
        {
            const HWND hitRoot = GetAncestor(reinterpret_cast<HWND>(hitWindow), GA_ROOT);
            if ((hitRoot ? hitRoot : reinterpret_cast<HWND>(hitWindow)) == owner)
            {
                found = snapCoveReadElementNode(hit, &node);
            }
        }
        hit->Release();
    }

    if (!found)
    {
        IUIAutomationElement* root = nullptr;
        if (FAILED(automation->ElementFromHandle(window, &root)) || !root)
        {
            return false;
        }
        found = snapCoveFindDeepestElement(condition, cache, root, point, &node);
        root->Release();
    }

    if (!found)
    {
        return false;
    }
    element->framePhysical = node.frame;
    element->nativeHandle = node.handle;
    element->controlType = node.controlType;
    element->name = node.name;
    element->rootHandle = reinterpret_cast<quintptr>(owner);
    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    element->processId = quint32(processId);
    element->valid = true;
    return true;
}

bool snapCoveProbeElement(IUIAutomation* automation, IUIAutomationCondition* condition,
                          IUIAutomationCacheRequest* cache, HWND window, const QPoint& point,
                          SnapCoveUiAutomationElement* element)
{
    if (!automation || !cache || !element)
    {
        return false;
    }
    if (window)
    {
        return snapCoveProbeElementInWindow(automation, condition, cache, window, point, element);
    }
    *element = SnapCoveUiAutomationElement{};
    g_snapCoveUiaDeadlineMs = QDateTime::currentMSecsSinceEpoch() + snapCoveUiaProbeBudgetMs;

    POINT location{point.x(), point.y()};
    IUIAutomationElement* hit = nullptr;
    if (FAILED(automation->ElementFromPointBuildCache(location, cache, &hit)) || !hit)
    {
        return false;
    }

    RECT rect{};
    const HRESULT frameResult = hit->get_CachedBoundingRectangle(&rect);
    UIA_HWND nativeHandle = nullptr;
    const HRESULT handleResult = hit->get_CachedNativeWindowHandle(&nativeHandle);
    int processId = 0;
    const HRESULT processResult = hit->get_CachedProcessId(&processId);
    CONTROLTYPEID controlType = 0;
    const HRESULT controlResult = hit->get_CachedControlType(&controlType);
    BSTR name = nullptr;
    const HRESULT nameResult = hit->get_CachedName(&name);

    HWND elementWindow = reinterpret_cast<HWND>(nativeHandle);
    elementWindow = snapCoveResolveElementRoot(automation, hit, elementWindow);
    hit->Release();

    if (FAILED(frameResult))
    {
        return false;
    }
    QRect frame;
    if (!snapCoveRectToFrame(rect, &frame))
    {
        return false;
    }

    element->framePhysical = frame;
    if (SUCCEEDED(handleResult) && nativeHandle != nullptr)
    {
        element->nativeHandle = reinterpret_cast<quintptr>(nativeHandle);
    }
    if (SUCCEEDED(nameResult))
    {
        element->name = snapCoveTakeBstr(name);
    }
    else if (name)
    {
        SysFreeString(name);
    }
    if (elementWindow)
    {
        const HWND root = GetAncestor(elementWindow, GA_ROOT);
        element->rootHandle = reinterpret_cast<quintptr>(root ? root : elementWindow);
        DWORD windowProcessId = 0;
        GetWindowThreadProcessId(elementWindow, &windowProcessId);
        if (windowProcessId != 0)
        {
            element->processId = quint32(windowProcessId);
        }
    }
    else if (SUCCEEDED(processResult) && processId > 0)
    {
        element->processId = quint32(processId);
    }
    if (SUCCEEDED(controlResult))
    {
        element->controlType = int(controlType);
    }
    element->valid = true;
    return true;
}

bool snapCoveDetectFocusedTextInputUia(IUIAutomation* automation, QRect* rectPhysical)
{
    if (!automation || !rectPhysical)
    {
        return false;
    }
    *rectPhysical = QRect();
    bool found = false;
    bool hasTextPattern = false;
    IUIAutomationElement* focused = nullptr;
    if (SUCCEEDED(automation->GetFocusedElement(&focused)) && focused)
    {
        IUnknown* patternUnknown = nullptr;
        IUIAutomationTextPattern* textPattern = nullptr;
        if (SUCCEEDED(focused->GetCurrentPattern(UIA_TextPatternId, &patternUnknown)) &&
            patternUnknown &&
            SUCCEEDED(patternUnknown->QueryInterface(IID_PPV_ARGS(&textPattern))) && textPattern)
        {
            hasTextPattern = true;
            IUIAutomationTextRangeArray* selection = nullptr;
            if (SUCCEEDED(textPattern->GetSelection(&selection)) && selection)
            {
                int selectionCount = 0;
                if (SUCCEEDED(selection->get_Length(&selectionCount)) && selectionCount > 0)
                {
                    IUIAutomationTextRange* range = nullptr;
                    if (SUCCEEDED(selection->GetElement(0, &range)) && range)
                    {
                        SAFEARRAY* rectangles = nullptr;
                        if (SUCCEEDED(range->GetBoundingRectangles(&rectangles)) && rectangles)
                        {
                            double* values = nullptr;
                            LONG lowerBound = 0;
                            LONG upperBound = -1;
                            if (SUCCEEDED(SafeArrayGetLBound(rectangles, 1, &lowerBound)) &&
                                SUCCEEDED(SafeArrayGetUBound(rectangles, 1, &upperBound)) &&
                                upperBound >= lowerBound + 3 &&
                                SUCCEEDED(SafeArrayAccessData(rectangles,
                                                              reinterpret_cast<void**>(&values))) &&
                                values)
                            {
                                const QRect frame(qRound(values[0]), qRound(values[1]),
                                                  qMax(1, qRound(values[2])),
                                                  qMax(1, qRound(values[3])));
                                SafeArrayUnaccessData(rectangles);
                                if (frame.height() >= 4)
                                {
                                    *rectPhysical = frame;
                                    found = true;
                                }
                            }
                            SafeArrayDestroy(rectangles);
                        }
                        range->Release();
                    }
                }
                selection->Release();
            }
            textPattern->Release();
        }
        if (patternUnknown)
        {
            patternUnknown->Release();
        }
        if (!found && hasTextPattern)
        {
            RECT bounds{};
            if (SUCCEEDED(focused->get_CurrentBoundingRectangle(&bounds)))
            {
                const QRect frame(qRound(double(bounds.left)), qRound(double(bounds.top)),
                                  qMax(1, int(bounds.right - bounds.left)),
                                  qMax(1, int(bounds.bottom - bounds.top)));
                if (frame.height() >= 4 && frame.width() >= 4)
                {
                    *rectPhysical = frame;
                    found = true;
                }
            }
        }
        focused->Release();
    }
    if (found)
    {
        return true;
    }
    GUITHREADINFO threadInfo{};
    threadInfo.cbSize = sizeof(threadInfo);
    const HWND foreground = GetForegroundWindow();
    if (foreground &&
        GetGUIThreadInfo(GetWindowThreadProcessId(foreground, nullptr), &threadInfo) &&
        threadInfo.hwndCaret)
    {
        POINT origin{threadInfo.rcCaret.left, threadInfo.rcCaret.top};
        if (ClientToScreen(threadInfo.hwndCaret, &origin))
        {
            const QRect frame(origin.x, origin.y,
                              qMax(1, int(threadInfo.rcCaret.right - threadInfo.rcCaret.left)),
                              qMax(1, int(threadInfo.rcCaret.bottom - threadInfo.rcCaret.top)));
            if (frame.height() >= 4)
            {
                *rectPhysical = frame;
                return true;
            }
        }
    }
    return false;
}

class SnapCoveFocusedInputProbe final
{
  public:
    static SnapCoveFocusedInputProbe& instance()
    {
        static SnapCoveFocusedInputProbe* probe = new SnapCoveFocusedInputProbe();
        return *probe;
    }

    void request()
    {
        snapCoveStartWorker();
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveRequested_ = true;
        }
        snapCoveWake_.notify_one();
    }

    bool pending()
    {
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        return snapCoveRequested_ || snapCoveBusy_;
    }

    bool take(QRect* rectPhysical, qint64 maxAgeMs)
    {
        if (!rectPhysical)
        {
            return false;
        }
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        if (snapCoveRequested_ || snapCoveBusy_)
        {
            return false;
        }
        if (!snapCoveHasResult_ ||
            QDateTime::currentMSecsSinceEpoch() - snapCoveStampMs_ > maxAgeMs)
        {
            return false;
        }
        *rectPhysical = snapCoveResult_;
        return true;
    }

  private:
    SnapCoveFocusedInputProbe() = default;

    void snapCoveStartWorker()
    {
        if (snapCoveStarted_.exchange(true))
        {
            return;
        }
        snapCoveWorker_ = std::thread([this] { snapCoveRun(); });
        snapCoveWorker_.detach();
    }

    void snapCoveRun()
    {
        const HRESULT initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (FAILED(initialized))
        {
            return;
        }
        IUIAutomation* automation = snapCoveCreateAutomation(150);
        for (;;)
        {
            {
                std::unique_lock<std::mutex> lock(snapCoveMutex_);
                snapCoveWake_.wait(lock, [this] { return snapCoveRequested_; });
                snapCoveRequested_ = false;
                snapCoveBusy_ = true;
            }
            QRect rect;
            const bool found = snapCoveDetectFocusedTextInputUia(automation, &rect);
            {
                std::lock_guard<std::mutex> lock(snapCoveMutex_);
                snapCoveResult_ = rect;
                snapCoveHasResult_ = found;
                snapCoveStampMs_ = QDateTime::currentMSecsSinceEpoch();
                snapCoveBusy_ = false;
            }
        }
    }

    std::atomic<bool> snapCoveStarted_{false};
    std::thread snapCoveWorker_;
    std::mutex snapCoveMutex_;
    std::condition_variable snapCoveWake_;
    bool snapCoveRequested_ = false;
    bool snapCoveBusy_ = false;
    bool snapCoveHasResult_ = false;
    QRect snapCoveResult_;
    qint64 snapCoveStampMs_ = 0;
};

class SnapCoveAsyncUiAutomationProbe final
{
  public:
    static SnapCoveAsyncUiAutomationProbe& instance()
    {
        static SnapCoveAsyncUiAutomationProbe* probe = new SnapCoveAsyncUiAutomationProbe();
        return *probe;
    }

    void request(const QPoint& point, quintptr windowHandle)
    {
        snapCoveStartWorker();
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        std::lock_guard<std::mutex> lock(snapCoveMutex_);

        const qint64 resultAgeMs = now - snapCoveResultStamp_;
        const bool sameResultPoint = std::abs(point.x() - snapCoveResultPoint_.x()) <= 2 &&
                                     std::abs(point.y() - snapCoveResultPoint_.y()) <= 2;
        if (snapCoveResultStamp_ != 0 && snapCoveResultWindow_ == windowHandle &&
            (sameResultPoint ||
             (snapCoveResult_.valid && snapCoveResult_.framePhysical.contains(point))) &&
            resultAgeMs <=
                (snapCoveResult_.valid ? snapCoveAsyncSkipReuseMs : snapCoveUiaNegativeReuseMs))
        {
            return;
        }
        if (snapCoveRequestFresh_ && snapCoveRequestWindow_ == windowHandle &&
            snapCovePointClose(snapCoveRequestPoint_, point))
        {
            return;
        }
        snapCoveRequestWindow_ = windowHandle;
        snapCoveRequestPoint_ = point;
        snapCoveRequestFresh_ = true;
        snapCoveCondition_.notify_one();
    }

    bool take(const QPoint& point, quintptr windowHandle, bool checkWindow, int maxDistancePhysical,
              qint64 maxAgeMs, SnapCoveUiAutomationElement* element)
    {
        if (!element)
        {
            return false;
        }
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        if (!snapCoveResult_.valid)
        {
            return false;
        }
        if (checkWindow && snapCoveResultWindow_ != windowHandle)
        {
            return false;
        }
        const bool pointInside = snapCoveResult_.framePhysical.contains(point);
        if (!pointInside &&
            snapCoveManhattanDistance(snapCoveResultPoint_, point) > maxDistancePhysical)
        {
            return false;
        }
        if (!pointInside && now - snapCoveResultStamp_ > maxAgeMs)
        {
            return false;
        }
        *element = snapCoveResult_;
        return true;
    }

    bool pending()
    {
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        return snapCoveRequestFresh_ || snapCoveBusy_;
    }

  private:
    SnapCoveAsyncUiAutomationProbe() = default;

    static bool snapCovePointClose(const QPoint& first, const QPoint& second)
    {
        return snapCoveManhattanDistance(first, second) <= snapCoveAsyncResultMaxDistance;
    }

    static int snapCoveManhattanDistance(const QPoint& first, const QPoint& second)
    {
        return std::abs(first.x() - second.x()) + std::abs(first.y() - second.y());
    }

    void snapCoveStartWorker()
    {
        if (snapCoveStarted_.exchange(true))
        {
            return;
        }
        snapCoveWorker_ = std::thread([this] { snapCoveRun(); });
        snapCoveWorker_.detach();
        std::atexit(
            []
            {
                auto& probe = instance();
                if (!probe.snapCoveThreadFinished_.load())
                {
                    probe.snapCoveRequestStop();
                    for (int i = 0; i < 200 && !probe.snapCoveThreadFinished_.load(); ++i)
                    {
                        std::this_thread::sleep_for(std::chrono::milliseconds(10));
                    }
                }
            });
    }

    void snapCoveRun()
    {
        const HRESULT initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const bool comInitialized = SUCCEEDED(initialized);
        const bool needsUninit = SUCCEEDED(initialized);

        IUIAutomation* automation = nullptr;
        IUIAutomationCacheRequest* cache = nullptr;
        IUIAutomationCondition* condition = nullptr;

        while (true)
        {
            QPoint point;
            quintptr windowHandle = 0;
            {
                std::unique_lock<std::mutex> lock(snapCoveMutex_);
                snapCoveCondition_.wait(
                    lock, [this] { return snapCoveRequestFresh_ || snapCoveStopRequested_; });
                if (snapCoveStopRequested_)
                {
                    break;
                }
                point = snapCoveRequestPoint_;
                windowHandle = snapCoveRequestWindow_;
                snapCoveRequestFresh_ = false;
                snapCoveBusy_ = true;
            }

            SnapCoveUiAutomationElement element;
            if (!automation)
            {

                automation = snapCoveCreateAutomation(int(snapCoveUiaProbeBudgetMs));
                if (automation)
                {
                    cache = snapCoveCreateCacheRequest(automation);
                }
            }
            if (automation && !condition)
            {
                automation->CreateTrueCondition(&condition);
            }
            if (automation && cache)
            {
                snapCoveProbeElement(automation, condition, cache,
                                     reinterpret_cast<HWND>(windowHandle), point, &element);
            }

            {
                std::lock_guard<std::mutex> lock(snapCoveMutex_);
                snapCoveResult_ = element;
                snapCoveResultWindow_ = windowHandle;
                snapCoveResultPoint_ = point;
                snapCoveResultStamp_ = QDateTime::currentMSecsSinceEpoch();
                snapCoveBusy_ = false;
            }
        }

        if (condition)
        {
            condition->Release();
        }
        if (cache)
        {
            cache->Release();
        }
        if (automation)
        {
            automation->Release();
        }
        if (comInitialized && needsUninit)
        {
            CoUninitialize();
        }
        snapCoveThreadFinished_.store(true);
    }

    void snapCoveRequestStop()
    {
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveStopRequested_ = true;
        }
        snapCoveCondition_.notify_all();
    }

    std::atomic<bool> snapCoveStarted_{false};
    std::atomic<bool> snapCoveThreadFinished_{false};
    std::thread snapCoveWorker_;
    std::mutex snapCoveMutex_;
    std::condition_variable snapCoveCondition_;
    QPoint snapCoveRequestPoint_;
    quintptr snapCoveRequestWindow_ = 0;
    bool snapCoveRequestFresh_ = false;
    bool snapCoveStopRequested_ = false;
    bool snapCoveBusy_ = false;
    SnapCoveUiAutomationElement snapCoveResult_;
    QPoint snapCoveResultPoint_;
    quintptr snapCoveResultWindow_ = 0;
    qint64 snapCoveResultStamp_ = 0;
};

}

bool SnapCoveUiAutomationDetector::isSupported()
{
    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IUIAutomation* automation = snapCoveCreateAutomation(120);
    const bool supported = automation != nullptr;
    if (automation)
    {
        automation->Release();
    }
    if (SUCCEEDED(initialized))
    {
        CoUninitialize();
    }
    return supported;
}

bool SnapCoveUiAutomationDetector::elementAtPhysical(const QPoint& point,
                                                     SnapCoveUiAutomationElement* element,
                                                     int connectionTimeoutMs)
{
    return elementInWindowAtPhysical(0, point, element, connectionTimeoutMs);
}

bool SnapCoveUiAutomationDetector::elementInWindowAtPhysical(quintptr windowHandle,
                                                             const QPoint& point,
                                                             SnapCoveUiAutomationElement* element,
                                                             int connectionTimeoutMs)
{
    if (!element)
    {
        return false;
    }
    *element = SnapCoveUiAutomationElement{};

    const HRESULT initialized = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IUIAutomation* automation = snapCoveCreateAutomation(connectionTimeoutMs);
    bool found = false;
    if (automation)
    {
        IUIAutomationCacheRequest* cache = snapCoveCreateCacheRequest(automation);
        IUIAutomationCondition* condition = nullptr;
        automation->CreateTrueCondition(&condition);
        if (cache)
        {
            found = snapCoveProbeElement(automation, condition, cache,
                                         reinterpret_cast<HWND>(windowHandle), point, element);
            cache->Release();
        }
        if (condition)
        {
            condition->Release();
        }
        automation->Release();
    }
    if (SUCCEEDED(initialized))
    {
        CoUninitialize();
    }
    return found;
}

void SnapCoveUiAutomationDetector::requestAsync(const QPoint& point)
{
    SnapCoveAsyncUiAutomationProbe::instance().request(point, 0);
}

void SnapCoveUiAutomationDetector::requestAsync(const QPoint& point, quintptr windowHandle)
{
    SnapCoveAsyncUiAutomationProbe::instance().request(point, windowHandle);
}

bool SnapCoveUiAutomationDetector::takeAsyncResult(const QPoint& point, int maxDistancePhysical,
                                                   qint64 maxAgeMs,
                                                   SnapCoveUiAutomationElement* element)
{
    return SnapCoveAsyncUiAutomationProbe::instance().take(point, 0, false, maxDistancePhysical,
                                                           maxAgeMs, element);
}

bool SnapCoveUiAutomationDetector::takeAsyncResult(const QPoint& point, quintptr windowHandle,
                                                   int maxDistancePhysical, qint64 maxAgeMs,
                                                   SnapCoveUiAutomationElement* element)
{
    return SnapCoveAsyncUiAutomationProbe::instance().take(point, windowHandle, true,
                                                           maxDistancePhysical, maxAgeMs, element);
}

bool SnapCoveUiAutomationDetector::asyncPending()
{
    return SnapCoveAsyncUiAutomationProbe::instance().pending();
}

void SnapCoveUiAutomationDetector::requestFocusedTextInputProbe()
{
    SnapCoveFocusedInputProbe::instance().request();
}

bool SnapCoveUiAutomationDetector::focusedTextInputProbePending()
{
    return SnapCoveFocusedInputProbe::instance().pending();
}

bool SnapCoveUiAutomationDetector::takeFocusedTextInputRect(QRect* rectPhysical, qint64 maxAgeMs)
{
    return SnapCoveFocusedInputProbe::instance().take(rectPhysical, maxAgeMs);
}

#elif defined(Q_OS_LINUX)

namespace
{

#if defined(SNAPCOVE_HAVE_ATSPI)

std::mutex& snapCoveAtspiMutex()
{
    static std::mutex mutex;
    return mutex;
}

thread_local qint64 g_snapCoveAtspiDeadlineMs = 0;

constexpr qint64 snapCoveAtspiProbeBudgetMs = 150;
constexpr int snapCoveAtspiMaxVisitedNodes = 600;
constexpr int snapCoveAtspiMaxAppsScanned = 128;
constexpr qint64 snapCoveAtspiStaleAppCooldownMs = 5000;

bool snapCoveAtspiDeadlineExpired()
{
    return g_snapCoveAtspiDeadlineMs > 0 &&
           QDateTime::currentMSecsSinceEpoch() > g_snapCoveAtspiDeadlineMs;
}

bool snapCoveEnsureAtspiLocked()
{
    static bool initialized = false;
    static bool available = false;
    if (!initialized)
    {
        initialized = true;
        available = atspi_init() == 0;
        if (available)
        {

            atspi_set_timeout(150, 400);
        }
    }
    return available;
}

int snapCoveRoleToControlType(AtspiRole role)
{
    switch (role)
    {
    case ATSPI_ROLE_PUSH_BUTTON:
        return snapCoveButtonControlTypeId;
    case ATSPI_ROLE_CHECK_BOX:
        return snapCoveCheckBoxControlTypeId;
    case ATSPI_ROLE_COMBO_BOX:
        return snapCoveComboBoxControlTypeId;
    case ATSPI_ROLE_TEXT:
    case ATSPI_ROLE_ENTRY:
    case ATSPI_ROLE_PASSWORD_TEXT:
        return snapCoveEditControlTypeId;
    case ATSPI_ROLE_LINK:
        return snapCoveHyperlinkControlTypeId;
    case ATSPI_ROLE_IMAGE:
    case ATSPI_ROLE_ICON:
    case ATSPI_ROLE_DESKTOP_ICON:
        return snapCoveImageControlTypeId;
    case ATSPI_ROLE_LIST:
        return snapCoveListControlTypeId;
    case ATSPI_ROLE_LIST_ITEM:
        return snapCoveListItemControlTypeId;
    case ATSPI_ROLE_MENU:
        return snapCoveMenuControlTypeId;
    case ATSPI_ROLE_MENU_BAR:
        return snapCoveMenuBarControlTypeId;
    case ATSPI_ROLE_MENU_ITEM:
        return snapCoveMenuItemControlTypeId;
    case ATSPI_ROLE_PROGRESS_BAR:
        return snapCoveProgressBarControlTypeId;
    case ATSPI_ROLE_RADIO_BUTTON:
        return snapCoveRadioButtonControlTypeId;
    case ATSPI_ROLE_SCROLL_BAR:
        return snapCoveScrollBarControlTypeId;
    case ATSPI_ROLE_SLIDER:
        return snapCoveSliderControlTypeId;
    case ATSPI_ROLE_SPIN_BUTTON:
        return snapCoveSpinnerControlTypeId;
    case ATSPI_ROLE_STATUS_BAR:
        return snapCoveStatusBarControlTypeId;
    case ATSPI_ROLE_PAGE_TAB:
        return snapCoveTabControlTypeId;
    case ATSPI_ROLE_PAGE_TAB_LIST:
        return snapCoveTabItemControlTypeId;
    case ATSPI_ROLE_TOOL_BAR:
        return snapCoveToolBarControlTypeId;
    case ATSPI_ROLE_TOOL_TIP:
        return snapCoveToolTipControlTypeId;
    case ATSPI_ROLE_TREE:
        return snapCoveTreeControlTypeId;
    case ATSPI_ROLE_TREE_ITEM:
        return snapCoveTreeItemControlTypeId;
    case ATSPI_ROLE_PANEL:
    case ATSPI_ROLE_FILLER:
    case ATSPI_ROLE_SCROLL_PANE:
    case ATSPI_ROLE_VIEWPORT:
    case ATSPI_ROLE_LAYERED_PANE:
    case ATSPI_ROLE_SPLIT_PANE:
    case ATSPI_ROLE_OPTION_PANE:
    case ATSPI_ROLE_ROOT_PANE:
    case ATSPI_ROLE_GLASS_PANE:
    case ATSPI_ROLE_HTML_CONTAINER:
    case ATSPI_ROLE_EMBEDDED:
    case ATSPI_ROLE_GROUPING:
        return snapCovePaneControlTypeId;
    case ATSPI_ROLE_FRAME:
    case ATSPI_ROLE_WINDOW:
    case ATSPI_ROLE_DIALOG:
    case ATSPI_ROLE_DESKTOP_FRAME:
    case ATSPI_ROLE_INTERNAL_FRAME:
    case ATSPI_ROLE_FILE_CHOOSER:
    case ATSPI_ROLE_COLOR_CHOOSER:
    case ATSPI_ROLE_FONT_CHOOSER:
        return snapCoveWindowControlTypeId;
    case ATSPI_ROLE_TABLE:
    case ATSPI_ROLE_TREE_TABLE:
        return snapCoveTableControlTypeId;
    case ATSPI_ROLE_TABLE_CELL:
    case ATSPI_ROLE_TABLE_ROW:
        return snapCoveDataItemControlTypeId;
    case ATSPI_ROLE_TABLE_COLUMN_HEADER:
    case ATSPI_ROLE_TABLE_ROW_HEADER:
    case ATSPI_ROLE_COLUMN_HEADER:
    case ATSPI_ROLE_ROW_HEADER:
        return snapCoveHeaderItemControlTypeId;
    case ATSPI_ROLE_SEPARATOR:
        return snapCoveSeparatorControlTypeId;
    case ATSPI_ROLE_ALERT:
    case ATSPI_ROLE_NOTIFICATION:
    case ATSPI_ROLE_STATIC:
    case ATSPI_ROLE_LABEL:
    case ATSPI_ROLE_CAPTION:
    case ATSPI_ROLE_HEADING:
    case ATSPI_ROLE_PARAGRAPH:
    case ATSPI_ROLE_INFO_BAR:
    case ATSPI_ROLE_COMMENT:
        return snapCoveTextControlTypeId;
    case ATSPI_ROLE_TERMINAL:
    case ATSPI_ROLE_EDITBAR:
    case ATSPI_ROLE_AUTOCOMPLETE:
        return snapCoveEditControlTypeId;
    case ATSPI_ROLE_DOCUMENT_FRAME:
    case ATSPI_ROLE_DOCUMENT_TEXT:
    case ATSPI_ROLE_DOCUMENT_WEB:
    case ATSPI_ROLE_DOCUMENT_SPREADSHEET:
    case ATSPI_ROLE_DOCUMENT_PRESENTATION:
    case ATSPI_ROLE_DOCUMENT_EMAIL:
    case ATSPI_ROLE_PAGE:
    case ATSPI_ROLE_SECTION:
    case ATSPI_ROLE_FORM:
        return snapCoveDocumentControlTypeId;
    case ATSPI_ROLE_LIST_BOX:
        return snapCoveListControlTypeId;
    case ATSPI_ROLE_TOGGLE_BUTTON:
        return snapCoveButtonControlTypeId;
    case ATSPI_ROLE_CHECK_MENU_ITEM:
    case ATSPI_ROLE_RADIO_MENU_ITEM:
    case ATSPI_ROLE_TEAROFF_MENU_ITEM:
        return snapCoveMenuItemControlTypeId;
    case ATSPI_ROLE_TITLE_BAR:
        return snapCoveTitleBarControlTypeId;
    case ATSPI_ROLE_LEVEL_BAR:
        return snapCoveProgressBarControlTypeId;
    case ATSPI_ROLE_DRAWING_AREA:
    case ATSPI_ROLE_CANVAS:
    case ATSPI_ROLE_CHART:
    case ATSPI_ROLE_IMAGE_MAP:
    case ATSPI_ROLE_VIDEO:
    case ATSPI_ROLE_ANIMATION:
    case ATSPI_ROLE_DIAL:
    case ATSPI_ROLE_ARROW:
    case ATSPI_ROLE_RULER:
    case ATSPI_ROLE_INPUT_METHOD_WINDOW:
        return snapCoveCustomControlTypeId;
    case ATSPI_ROLE_UNKNOWN:
    case ATSPI_ROLE_INVALID:
    default:
        return snapCoveCustomControlTypeId;
    }
}

struct SnapCoveAtspiHit
{
    QRect frame;
    QString name;
    quint32 pid = 0;
    AtspiRole role = ATSPI_ROLE_INVALID;
    int depth = -1;
};

void snapCoveCollectAtspi(AtspiAccessible* accessible, const QPoint& point, int depth, int* visited,
                          SnapCoveAtspiHit* best)
{
    if (!accessible || depth > 10 || *visited > snapCoveAtspiMaxVisitedNodes ||
        snapCoveAtspiDeadlineExpired())
    {
        return;
    }
    ++(*visited);
    GError* error = nullptr;
    AtspiComponent* component = atspi_accessible_get_component_iface(accessible);
    if (component)
    {
        AtspiRect* rect = atspi_component_get_extents(component, ATSPI_COORD_TYPE_SCREEN, &error);
        if (error)
        {
            g_error_free(error);
            error = nullptr;
        }
        if (rect && rect->width >= 2 && rect->height >= 2 && point.x() >= rect->x &&
            point.y() >= rect->y && point.x() < rect->x + rect->width &&
            point.y() < rect->y + rect->height)
        {
            gchar* name = atspi_accessible_get_name(accessible, &error);
            if (error)
            {
                g_error_free(error);
                error = nullptr;
            }
            const AtspiRole role = atspi_accessible_get_role(accessible, &error);
            if (error)
            {
                g_error_free(error);
                error = nullptr;
            }
            const qint64 area = qint64(rect->width) * qint64(rect->height);
            const qint64 bestArea = best->frame.isValid()
                                        ? qint64(best->frame.width()) * best->frame.height()
                                        : std::numeric_limits<qint64>::max();
            if (depth >= best->depth || area <= bestArea)
            {
                best->frame = QRect(rect->x, rect->y, rect->width, rect->height);
                best->name = name ? QString::fromUtf8(name).trimmed() : QString();
                best->pid = atspi_accessible_get_process_id(accessible, &error);
                if (error)
                {
                    g_error_free(error);
                    error = nullptr;
                }
                best->role = role;
                best->depth = depth;
            }
            if (name)
            {
                g_free(name);
            }
        }
        if (rect)
        {
            g_free(rect);
        }
        g_object_unref(component);
    }
    const int childCount = atspi_accessible_get_child_count(accessible, &error);
    if (error)
    {
        g_error_free(error);
        error = nullptr;
    }
    for (int index = 0; index < childCount && index < 128; ++index)
    {
        GError* childError = nullptr;
        AtspiAccessible* child =
            atspi_accessible_get_child_at_index(accessible, index, &childError);
        if (childError)
        {
            g_error_free(childError);
        }
        if (!child)
        {
            continue;
        }
        snapCoveCollectAtspi(child, point, depth + 1, visited, best);
        g_object_unref(child);
    }
}

quintptr snapCoveTopLevelForPid(quint32 pid, const QPoint& point, const QRect& preferred)
{
    if (pid == 0)
    {
        return 0;
    }
    const QVector<quintptr> windows = x11::topLevelWindows(true);
    quintptr best = 0;
    qint64 bestArea = std::numeric_limits<qint64>::max();
    for (quintptr handle : windows)
    {
        if (x11::windowProcessId(handle) != pid)
        {
            continue;
        }
        const QRect frame = x11::frameRect(handle);
        if (!frame.contains(point))
        {
            continue;
        }
        if (preferred.isValid() &&
            frame.width() * frame.height() < preferred.width() * preferred.height())
        {
            continue;
        }
        const qint64 area = qint64(frame.width()) * frame.height();
        if (best == 0 || area < bestArea)
        {
            best = handle;
            bestArea = area;
        }
    }
    return best;
}

struct SnapCoveAtspiAppCache
{
    int appCount = -1;
    QHash<quint32, int> pidToIndex;
    QHash<int, qint64> deadUntilMs;
};

SnapCoveAtspiAppCache& snapCoveAtspiAppCache()
{
    static SnapCoveAtspiAppCache cache;
    return cache;
}

void snapCoveSyncAtspiAppCache(SnapCoveAtspiAppCache& cache, int appCount)
{
    if (cache.appCount == appCount)
    {
        return;
    }
    cache.appCount = appCount;
    cache.pidToIndex.clear();
    cache.deadUntilMs.clear();
}

AtspiAccessible* snapCoveAtspiWindowSubtree(AtspiAccessible* app, const QPoint& point,
                                            const QRect& windowFrame)
{
    if (!app)
    {
        return nullptr;
    }
    GError* error = nullptr;
    const int childCount = atspi_accessible_get_child_count(app, &error);
    if (error)
    {
        g_error_free(error);
        error = nullptr;
    }
    if (childCount <= 1)
    {

        return nullptr;
    }
    AtspiAccessible* best = nullptr;
    qint64 bestScore = std::numeric_limits<qint64>::max();
    for (int index = 0; index < childCount && index < 64; ++index)
    {
        if (snapCoveAtspiDeadlineExpired())
        {
            break;
        }
        GError* childError = nullptr;
        AtspiAccessible* child = atspi_accessible_get_child_at_index(app, index, &childError);
        if (childError)
        {
            g_error_free(childError);
        }
        if (!child)
        {
            continue;
        }
        AtspiComponent* component = atspi_accessible_get_component_iface(child);
        AtspiRect* rect = nullptr;
        if (component)
        {
            GError* rectError = nullptr;
            rect = atspi_component_get_extents(component, ATSPI_COORD_TYPE_SCREEN, &rectError);
            if (rectError)
            {
                g_error_free(rectError);
            }
        }
        bool matches = false;
        qint64 score = 0;
        if (rect && rect->width >= 2 && rect->height >= 2 && point.x() >= rect->x &&
            point.y() >= rect->y && point.x() < rect->x + rect->width &&
            point.y() < rect->y + rect->height)
        {
            matches = true;
            if (windowFrame.isValid())
            {

                const qint64 childArea = qint64(rect->width) * qint64(rect->height);
                const qint64 windowArea =
                    qint64(windowFrame.width()) * qint64(windowFrame.height());
                score = std::llabs(childArea - windowArea);
            }
        }
        if (rect)
        {
            g_free(rect);
        }
        if (component)
        {
            g_object_unref(component);
        }
        if (matches && score < bestScore)
        {
            if (best)
            {
                g_object_unref(best);
            }
            best = child;
            bestScore = score;
            continue;
        }
        g_object_unref(child);
    }
    return best;
}

bool snapCoveDetectAtspi(const QPoint& point, quintptr windowHandle,
                         SnapCoveUiAutomationElement* element)
{
    if (element)
    {
        *element = SnapCoveUiAutomationElement{};
    }
    if (snapcove::snapCoveIsWaylandSession())
    {
        return false;
    }
    if (QCoreApplication::instance() &&
        QThread::currentThread() != QCoreApplication::instance()->thread())
    {

        return false;
    }
    std::lock_guard<std::mutex> lock(snapCoveAtspiMutex());
    if (!snapCoveEnsureAtspiLocked())
    {
        return false;
    }

    g_snapCoveAtspiDeadlineMs = QDateTime::currentMSecsSinceEpoch() + snapCoveAtspiProbeBudgetMs;

    const bool inferredWindow = windowHandle == 0;
    if (inferredWindow)
    {
        windowHandle = x11::windowAt(point, false, false);
        if (windowHandle == 0)
        {
            return false;
        }
    }
    quint32 requiredPid = x11::windowProcessId(windowHandle);
    if (inferredWindow && requiredPid == 0)
    {
        return false;
    }
    QRect windowFrame = x11::frameRect(windowHandle);
    if (!windowFrame.isValid())
    {
        return false;
    }
    AtspiAccessible* desktop = atspi_get_desktop(0);
    if (!desktop)
    {
        return false;
    }
    SnapCoveAtspiHit best;
    int visited = 0;
    GError* error = nullptr;
    const int appCount = atspi_accessible_get_child_count(desktop, &error);
    if (error)
    {
        g_error_free(error);
        error = nullptr;
    }

    SnapCoveAtspiAppCache& cache = snapCoveAtspiAppCache();
    snapCoveSyncAtspiAppCache(cache, appCount);
    if (cache.pidToIndex.size() > 32)
    {
        cache.pidToIndex.clear();
    }
    if (cache.deadUntilMs.size() > 32)
    {
        cache.deadUntilMs.clear();
    }

    QVector<int> scanOrder;
    scanOrder.reserve(qMin(appCount, snapCoveAtspiMaxAppsScanned));
    int cachedIndex = -1;
    if (requiredPid != 0)
    {
        const auto cached = cache.pidToIndex.constFind(requiredPid);
        if (cached != cache.pidToIndex.constEnd() && cached.value() >= 0 &&
            cached.value() < appCount)
        {
            cachedIndex = cached.value();
            scanOrder.append(cachedIndex);
        }
    }
    for (int index = 0; index < appCount && index < snapCoveAtspiMaxAppsScanned; ++index)
    {
        if (index != cachedIndex)
        {
            scanOrder.append(index);
        }
    }

    const qint64 scanStartedMs = QDateTime::currentMSecsSinceEpoch();
    for (int index : scanOrder)
    {
        if (snapCoveAtspiDeadlineExpired())
        {
            break;
        }
        const auto dead = cache.deadUntilMs.constFind(index);
        if (dead != cache.deadUntilMs.constEnd() && dead.value() > scanStartedMs)
        {
            continue;
        }
        GError* appError = nullptr;
        AtspiAccessible* app = atspi_accessible_get_child_at_index(desktop, index, &appError);
        if (appError)
        {
            g_error_free(appError);
        }
        if (!app)
        {
            continue;
        }
        if (requiredPid != 0)
        {
            GError* pidError = nullptr;
            const qint64 pidStartedMs = QDateTime::currentMSecsSinceEpoch();
            const quint32 appPid = atspi_accessible_get_process_id(app, &pidError);
            const qint64 pidCostMs = QDateTime::currentMSecsSinceEpoch() - pidStartedMs;
            if (pidError)
            {
                g_error_free(pidError);
            }
            if (appPid != requiredPid)
            {
                if (cachedIndex == index)
                {

                    cache.pidToIndex.remove(requiredPid);
                }
                if (pidCostMs >= snapCoveAtspiProbeBudgetMs)
                {

                    cache.deadUntilMs.insert(index,
                                             scanStartedMs + snapCoveAtspiStaleAppCooldownMs);
                }
                g_object_unref(app);
                continue;
            }
        }

        const qint64 appStartedMs = QDateTime::currentMSecsSinceEpoch();
        const int visitedBefore = visited;
        AtspiAccessible* scope = snapCoveAtspiWindowSubtree(app, point, windowFrame);
        if (scope)
        {
            snapCoveCollectAtspi(scope, point, 0, &visited, &best);
            g_object_unref(scope);
        }
        else
        {
            snapCoveCollectAtspi(app, point, 0, &visited, &best);
        }
        const qint64 appCostMs = QDateTime::currentMSecsSinceEpoch() - appStartedMs;
        g_object_unref(app);
        if (requiredPid != 0 && appCostMs < snapCoveAtspiProbeBudgetMs)
        {

            cache.pidToIndex.insert(requiredPid, index);
        }
        if (best.depth >= 0)
        {
            break;
        }
        if (requiredPid != 0 && appCostMs >= snapCoveAtspiProbeBudgetMs &&
            visited - visitedBefore <= 4)
        {

            cache.deadUntilMs.insert(index, scanStartedMs + snapCoveAtspiStaleAppCooldownMs);
        }
    }
    g_object_unref(desktop);
    if (best.depth < 0 || !best.frame.isValid())
    {
        return false;
    }
    if (windowHandle)
    {
        if (!windowFrame.contains(point) ||
            (requiredPid != 0 && best.pid != 0 && best.pid != requiredPid))
        {
            return false;
        }
    }
    quintptr root = windowHandle;
    if (root == 0)
    {
        root = snapCoveTopLevelForPid(best.pid, point, best.frame);
    }
    if (element)
    {
        element->framePhysical = best.frame;
        element->nativeHandle = 0;
        element->rootHandle = root;
        element->name = best.name;
        element->processId = best.pid;
        element->controlType = snapCoveRoleToControlType(best.role);
        element->valid = true;
    }
    return true;
}

bool snapCoveIsTextInputRole(AtspiRole role)
{
    switch (role)
    {
    case ATSPI_ROLE_ENTRY:
    case ATSPI_ROLE_PASSWORD_TEXT:
    case ATSPI_ROLE_TERMINAL:
    case ATSPI_ROLE_TEXT:
    case ATSPI_ROLE_EDITBAR:
    case ATSPI_ROLE_AUTOCOMPLETE:
    case ATSPI_ROLE_DOCUMENT_TEXT:
    case ATSPI_ROLE_DOCUMENT_FRAME:
        return true;
    default:
        return false;
    }
}

bool snapCoveTextInputCaretRect(AtspiAccessible* accessible, QRect* rect)
{
    GError* error = nullptr;
    AtspiText* text = atspi_accessible_get_text_iface(accessible);
    if (text)
    {
        const int caret = atspi_text_get_caret_offset(text, &error);
        if (error)
        {
            g_error_free(error);
            error = nullptr;
        }
        if (caret >= 0)
        {
            AtspiRect* caretRect =
                atspi_text_get_character_extents(text, caret, ATSPI_COORD_TYPE_SCREEN, &error);
            if (error)
            {
                g_error_free(error);
                error = nullptr;
            }
            bool ok = false;
            if (caretRect && caretRect->width >= 1 && caretRect->height >= 1)
            {
                *rect = QRect(caretRect->x, caretRect->y, caretRect->width, caretRect->height);
                ok = true;
            }
            if (caretRect)
            {
                g_free(caretRect);
            }
            if (ok)
            {
                g_object_unref(text);
                return true;
            }
        }
        g_object_unref(text);
    }

    AtspiComponent* component = atspi_accessible_get_component_iface(accessible);
    if (!component)
    {
        return false;
    }
    AtspiRect* extents = atspi_component_get_extents(component, ATSPI_COORD_TYPE_SCREEN, &error);
    if (error)
    {
        g_error_free(error);
        error = nullptr;
    }
    bool ok = false;
    if (extents && extents->width >= 8 && extents->height >= 8 && extents->height <= 200)
    {
        *rect = QRect(extents->x, extents->y, extents->width, extents->height);
        ok = true;
    }
    if (extents)
    {
        g_free(extents);
    }
    g_object_unref(component);
    return ok;
}

void snapCoveCollectFocusedTextInput(AtspiAccessible* accessible, int depth, int* visited,
                                     QRect* rect, bool* found)
{
    if (!accessible || *found || depth > 12 || *visited > 400 || snapCoveAtspiDeadlineExpired())
    {
        return;
    }
    ++(*visited);
    GError* error = nullptr;
    AtspiStateSet* states = atspi_accessible_get_state_set(accessible);
    bool focused = false;
    if (states)
    {
        focused = atspi_state_set_contains(states, ATSPI_STATE_FOCUSED);
        g_object_unref(states);
    }
    if (focused)
    {
        const AtspiRole role = atspi_accessible_get_role(accessible, &error);
        if (error)
        {
            g_error_free(error);
            error = nullptr;
        }
        if (snapCoveIsTextInputRole(role) && snapCoveTextInputCaretRect(accessible, rect))
        {
            *found = true;
            return;
        }
    }
    const int childCount = atspi_accessible_get_child_count(accessible, &error);
    if (error)
    {
        g_error_free(error);
        error = nullptr;
    }
    for (int index = 0; index < childCount && index < 128 && !*found; ++index)
    {
        GError* childError = nullptr;
        AtspiAccessible* child =
            atspi_accessible_get_child_at_index(accessible, index, &childError);
        if (childError)
        {
            g_error_free(childError);
        }
        if (!child)
        {
            continue;
        }
        snapCoveCollectFocusedTextInput(child, depth + 1, visited, rect, found);
        g_object_unref(child);
        if (*visited > 400)
        {
            break;
        }
    }
}

bool snapCoveDetectFocusedTextInputAtspi(QRect* rect)
{
    if (rect)
    {
        *rect = QRect();
    }
    if (snapcove::snapCoveIsWaylandSession())
    {
        return false;
    }
    if (QCoreApplication::instance() &&
        QThread::currentThread() != QCoreApplication::instance()->thread())
    {
        return false;
    }
    std::lock_guard<std::mutex> lock(snapCoveAtspiMutex());
    if (!snapCoveEnsureAtspiLocked())
    {
        return false;
    }
    g_snapCoveAtspiDeadlineMs = QDateTime::currentMSecsSinceEpoch() + snapCoveAtspiProbeBudgetMs;

    const quintptr active = x11::activeWindow();
    if (active == 0)
    {
        return false;
    }
    const quint32 requiredPid = x11::windowProcessId(active);
    if (requiredPid == 0)
    {
        return false;
    }
    AtspiAccessible* desktop = atspi_get_desktop(0);
    if (!desktop)
    {
        return false;
    }
    bool found = false;
    GError* error = nullptr;
    const int appCount = atspi_accessible_get_child_count(desktop, &error);
    if (error)
    {
        g_error_free(error);
        error = nullptr;
    }
    for (int index = 0; index < appCount && index < 256 && !found; ++index)
    {
        GError* appError = nullptr;
        AtspiAccessible* app = atspi_accessible_get_child_at_index(desktop, index, &appError);
        if (appError)
        {
            g_error_free(appError);
        }
        if (!app)
        {
            continue;
        }
        GError* pidError = nullptr;
        const quint32 appPid = atspi_accessible_get_process_id(app, &pidError);
        if (pidError)
        {
            g_error_free(pidError);
        }
        if (appPid != requiredPid)
        {
            g_object_unref(app);
            continue;
        }
        int visited = 0;
        snapCoveCollectFocusedTextInput(app, 0, &visited, rect, &found);
        g_object_unref(app);
    }
    g_object_unref(desktop);
    return found;
}

#else

bool snapCoveDetectAtspi(const QPoint&, quintptr, SnapCoveUiAutomationElement* element)
{
    if (element)
    {
        *element = SnapCoveUiAutomationElement{};
    }
    return false;
}

bool snapCoveDetectFocusedTextInputAtspi(QRect* rect)
{
    if (rect)
    {
        *rect = QRect();
    }
    return false;
}

#endif

qint64 snapCoveNowMs()
{
    return QDateTime::currentMSecsSinceEpoch();
}

constexpr qint64 snapCoveNegativeResultReuseMs = 700;

constexpr int snapCoveResultAcceptDistance = 24;

class SnapCoveAtspiMainThreadProbe final
{
  public:
    static SnapCoveAtspiMainThreadProbe& instance()
    {
        static SnapCoveAtspiMainThreadProbe probe;
        return probe;
    }

    void request(const QPoint& point, quintptr window)
    {
        if (QCoreApplication::instance() &&
            QThread::currentThread() != QCoreApplication::instance()->thread())
        {
            QMetaObject::invokeMethod(
                QCoreApplication::instance(), [this, point, window] { request(point, window); },
                Qt::QueuedConnection);
            return;
        }

        bool startTimer = false;
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            const int dx = std::abs(point.x() - snapCovePoint_.x());
            const int dy = std::abs(point.y() - snapCovePoint_.y());

            if (snapCoveRequested_ && snapCoveRequestWindow_ == window && dx <= 2 && dy <= 2)
            {
                return;
            }

            const qint64 resultAgeMs = snapCoveNowMs() - snapCoveResultStampMs_;
            const bool sameResultPoint = std::abs(point.x() - snapCoveResultPoint_.x()) <= 2 &&
                                         std::abs(point.y() - snapCoveResultPoint_.y()) <= 2;
            if (snapCoveHasResult_ && snapCoveResultWindow_ == window &&
                (sameResultPoint ||
                 (snapCoveResult_.valid && snapCoveResult_.framePhysical.contains(point))) &&
                resultAgeMs <= (snapCoveResult_.valid ? 500 : snapCoveNegativeResultReuseMs))
            {
                return;
            }
            const bool windowChanged = snapCoveRequestWindow_ != window;
            snapCovePoint_ = point;
            snapCoveWindow_ = window;
            snapCoveRequestWindow_ = window;
            snapCoveGeneration_ += 1;
            snapCoveRequested_ = true;
            snapCovePending_ = true;

            if (windowChanged || dx > 2 || dy > 2)
            {
                snapCoveLastRequestMs_ = snapCoveNowMs();
            }
            if (!snapCoveTimer_.isActive())
            {
                snapCoveTimer_.start();
                startTimer = true;
            }
        }
        Q_UNUSED(startTimer)
    }

    void requestFocus()
    {
        if (QCoreApplication::instance() &&
            QThread::currentThread() != QCoreApplication::instance()->thread())
        {
            QMetaObject::invokeMethod(
                QCoreApplication::instance(), [this] { requestFocus(); }, Qt::QueuedConnection);
            return;
        }

        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveFocusRequested_ = true;
            snapCoveFocusPending_ = true;
            snapCoveLastFocusRequestMs_ = snapCoveNowMs();
            if (!snapCoveTimer_.isActive())
            {
                snapCoveTimer_.start();
            }
        }
    }

    bool pending()
    {
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        return snapCovePending_ || snapCoveRequested_ || snapCoveInFlight_;
    }

    bool focusPending()
    {
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        return snapCoveFocusPending_ || snapCoveFocusRequested_ || snapCoveFocusInFlight_;
    }

    bool take(const QPoint& point, quintptr window, int maxDistance, qint64 maxAgeMs,
              SnapCoveUiAutomationElement* element)
    {
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        if (!snapCoveHasResult_)
        {
            return false;
        }
        if (window != 0 && snapCoveResultWindow_ != window)
        {
            return false;
        }
        const int dx = std::abs(snapCoveResultPoint_.x() - point.x());
        const int dy = std::abs(snapCoveResultPoint_.y() - point.y());
        const qint64 age = snapCoveNowMs() - snapCoveResultStampMs_;
        const bool pointInside = snapCoveResult_.framePhysical.contains(point);
        if ((!pointInside && (dx > maxDistance || dy > maxDistance)) || age > maxAgeMs)
        {
            return false;
        }
        if (element)
        {
            *element = snapCoveResult_;
        }
        return snapCoveResult_.valid;
    }

    bool takeFocus(QRect* rect, qint64 maxAgeMs)
    {
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        if (snapCoveFocusPending_ || snapCoveFocusRequested_ || snapCoveFocusInFlight_)
        {
            return false;
        }
        if (snapCoveFocusStampMs_ == 0 || snapCoveNowMs() - snapCoveFocusStampMs_ > maxAgeMs)
        {
            return false;
        }
        if (!snapCoveFocusRect_.isValid())
        {
            return false;
        }
        if (rect)
        {
            *rect = snapCoveFocusRect_;
        }
        return true;
    }

  private:
    SnapCoveAtspiMainThreadProbe()
    {
        snapCoveTimer_.setInterval(50);
        QObject::connect(&snapCoveTimer_, &QTimer::timeout, &snapCoveTimer_,
                         [this] { snapCoveTick(); });
    }

    void snapCoveTick()
    {
        const qint64 now = snapCoveNowMs();
        QPoint point;
        quintptr window = 0;
        quint64 generation = 0;
        bool runElement = false;
        bool runFocus = false;
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            if (snapCoveRequested_ && !snapCoveInFlight_ && now - snapCoveLastRequestMs_ >= 70)
            {
                point = snapCovePoint_;
                window = snapCoveWindow_;
                generation = snapCoveGeneration_;
                snapCoveRequested_ = false;
                snapCoveInFlight_ = true;
                runElement = true;
            }
            if (snapCoveFocusRequested_ && !snapCoveFocusInFlight_ &&
                now - snapCoveLastFocusRequestMs_ >= 70)
            {
                snapCoveFocusRequested_ = false;
                snapCoveFocusInFlight_ = true;
                runFocus = true;
            }
            if (!snapCoveRequested_ && !snapCoveFocusRequested_ && !snapCoveInFlight_ &&
                !snapCoveFocusInFlight_)
            {
                snapCoveTimer_.stop();
            }
        }

        if (runElement)
        {
            SnapCoveUiAutomationElement result;
            try
            {
                snapCoveDetectAtspi(point, window, &result);
            }
            catch (...)
            {

                result = SnapCoveUiAutomationElement{};
            }
            std::lock_guard<std::mutex> lock(snapCoveMutex_);

            const int movedX = std::abs(snapCovePoint_.x() - point.x());
            const int movedY = std::abs(snapCovePoint_.y() - point.y());
            const bool stillRelevant = snapCoveRequestWindow_ == window &&
                                       movedX <= snapCoveResultAcceptDistance &&
                                       movedY <= snapCoveResultAcceptDistance;
            if (generation == snapCoveGeneration_ || stillRelevant)
            {
                snapCoveResult_ = result;
                snapCoveResultPoint_ = point;
                snapCoveResultWindow_ = window;
                snapCoveResultStampMs_ = snapCoveNowMs();
                snapCoveHasResult_ = true;
            }
            snapCovePending_ = snapCoveRequested_;
            snapCoveInFlight_ = false;
        }

        if (runFocus)
        {
            QRect rect;
            try
            {
                snapCoveDetectFocusedTextInputAtspi(&rect);
            }
            catch (...)
            {
                rect = QRect();
            }
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveFocusRect_ = rect;
            snapCoveFocusStampMs_ = snapCoveNowMs();
            snapCoveFocusPending_ = false;
            snapCoveFocusInFlight_ = false;
        }

        bool restart = false;
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            if (!snapCoveTimer_.isActive() && (snapCoveRequested_ || snapCoveFocusRequested_))
            {
                snapCoveTimer_.start();
                restart = true;
            }
        }
        Q_UNUSED(restart)
    }

    QTimer snapCoveTimer_;
    std::mutex snapCoveMutex_;
    QPoint snapCovePoint_;
    quintptr snapCoveWindow_ = 0;
    quintptr snapCoveRequestWindow_ = 0;
    quint64 snapCoveGeneration_ = 0;
    bool snapCoveRequested_ = false;
    bool snapCovePending_ = false;
    bool snapCoveInFlight_ = false;
    bool snapCoveHasResult_ = false;
    SnapCoveUiAutomationElement snapCoveResult_;
    QPoint snapCoveResultPoint_;
    quintptr snapCoveResultWindow_ = 0;
    qint64 snapCoveResultStampMs_ = 0;
    qint64 snapCoveLastRequestMs_ = 0;
    bool snapCoveFocusRequested_ = false;
    bool snapCoveFocusPending_ = false;
    bool snapCoveFocusInFlight_ = false;
    QRect snapCoveFocusRect_;
    qint64 snapCoveFocusStampMs_ = 0;
    qint64 snapCoveLastFocusRequestMs_ = 0;
};

}

bool SnapCoveUiAutomationDetector::isSupported()
{
#if defined(SNAPCOVE_HAVE_ATSPI)
    std::lock_guard<std::mutex> lock(snapCoveAtspiMutex());
    return snapCoveEnsureAtspiLocked();
#else
    return false;
#endif
}

bool SnapCoveUiAutomationDetector::elementAtPhysical(const QPoint& point,
                                                     SnapCoveUiAutomationElement* element, int)
{
    if (!enabled())
    {
        if (element)
        {
            *element = SnapCoveUiAutomationElement{};
        }
        return false;
    }
    try
    {
        return snapCoveDetectAtspi(point, 0, element);
    }
    catch (...)
    {
        if (element)
        {
            *element = SnapCoveUiAutomationElement{};
        }
        return false;
    }
}

bool SnapCoveUiAutomationDetector::elementInWindowAtPhysical(quintptr windowHandle,
                                                             const QPoint& point,
                                                             SnapCoveUiAutomationElement* element,
                                                             int)
{
    if (windowHandle == 0 || !enabled())
    {
        if (element)
        {
            *element = SnapCoveUiAutomationElement{};
        }
        return false;
    }
    try
    {
        return snapCoveDetectAtspi(point, windowHandle, element);
    }
    catch (...)
    {
        if (element)
        {
            *element = SnapCoveUiAutomationElement{};
        }
        return false;
    }
}

void SnapCoveUiAutomationDetector::requestAsync(const QPoint& point)
{
    if (!enabled())
    {
        return;
    }
    SnapCoveAtspiMainThreadProbe::instance().request(point, 0);
}

void SnapCoveUiAutomationDetector::requestAsync(const QPoint& point, quintptr windowHandle)
{
    if (!enabled())
    {
        return;
    }
    SnapCoveAtspiMainThreadProbe::instance().request(point, windowHandle);
}

bool SnapCoveUiAutomationDetector::takeAsyncResult(const QPoint& point, int maxDistancePhysical,
                                                   qint64 maxAgeMs,
                                                   SnapCoveUiAutomationElement* element)
{
    if (element)
    {
        *element = SnapCoveUiAutomationElement{};
    }
    return SnapCoveAtspiMainThreadProbe::instance().take(point, 0, maxDistancePhysical, maxAgeMs,
                                                         element);
}

bool SnapCoveUiAutomationDetector::takeAsyncResult(const QPoint& point, quintptr windowHandle,
                                                   int maxDistancePhysical, qint64 maxAgeMs,
                                                   SnapCoveUiAutomationElement* element)
{
    if (element)
    {
        *element = SnapCoveUiAutomationElement{};
    }
    return SnapCoveAtspiMainThreadProbe::instance().take(point, windowHandle, maxDistancePhysical,
                                                         maxAgeMs, element);
}

bool SnapCoveUiAutomationDetector::asyncPending()
{
    return SnapCoveAtspiMainThreadProbe::instance().pending();
}

void SnapCoveUiAutomationDetector::requestFocusedTextInputProbe()
{
    if (!enabled())
    {
        return;
    }
    SnapCoveAtspiMainThreadProbe::instance().requestFocus();
}

bool SnapCoveUiAutomationDetector::focusedTextInputProbePending()
{
    return SnapCoveAtspiMainThreadProbe::instance().focusPending();
}

bool SnapCoveUiAutomationDetector::takeFocusedTextInputRect(QRect* rectPhysical, qint64 maxAgeMs)
{
    if (rectPhysical)
    {
        *rectPhysical = QRect();
    }
    return SnapCoveAtspiMainThreadProbe::instance().takeFocus(rectPhysical, maxAgeMs);
}

#elif defined(Q_OS_MACOS)

namespace
{

qint64 snapCoveAxNowMs()
{
    return QDateTime::currentMSecsSinceEpoch();
}

constexpr qint64 snapCoveAxProbeBudgetMs = 150;
constexpr qint64 snapCoveAxNegativeReuseMs = 700;
constexpr int snapCoveAxResultAcceptDistance = 24;
constexpr float snapCoveAxMessagingTimeoutSeconds = 0.15f;

int snapCoveAxRoleToControlType(const QString& role)
{
    static const QHash<QString, int> map = {
        {QStringLiteral("AXButton"), snapCoveButtonControlTypeId},
        {QStringLiteral("AXCheckBox"), snapCoveCheckBoxControlTypeId},
        {QStringLiteral("AXPopUpButton"), snapCoveComboBoxControlTypeId},
        {QStringLiteral("AXComboBox"), snapCoveComboBoxControlTypeId},
        {QStringLiteral("AXTextField"), snapCoveEditControlTypeId},
        {QStringLiteral("AXTextArea"), snapCoveEditControlTypeId},
        {QStringLiteral("AXSearchField"), snapCoveEditControlTypeId},
        {QStringLiteral("AXLink"), snapCoveHyperlinkControlTypeId},
        {QStringLiteral("AXImage"), snapCoveImageControlTypeId},
        {QStringLiteral("AXList"), snapCoveListControlTypeId},
        {QStringLiteral("AXOutline"), snapCoveTreeControlTypeId},
        {QStringLiteral("AXRow"), snapCoveDataItemControlTypeId},
        {QStringLiteral("AXMenu"), snapCoveMenuControlTypeId},
        {QStringLiteral("AXMenuBar"), snapCoveMenuBarControlTypeId},
        {QStringLiteral("AXMenuItem"), snapCoveMenuItemControlTypeId},
        {QStringLiteral("AXProgressIndicator"), snapCoveProgressBarControlTypeId},
        {QStringLiteral("AXRadioButton"), snapCoveRadioButtonControlTypeId},
        {QStringLiteral("AXScrollBar"), snapCoveScrollBarControlTypeId},
        {QStringLiteral("AXSlider"), snapCoveSliderControlTypeId},
        {QStringLiteral("AXStaticText"), snapCoveTextControlTypeId},
        {QStringLiteral("AXToolbar"), snapCoveToolBarControlTypeId},
        {QStringLiteral("AXGroup"), snapCoveGroupControlTypeId},
        {QStringLiteral("AXTabGroup"), snapCoveTabControlTypeId},
        {QStringLiteral("AXTable"), snapCoveTableControlTypeId},
        {QStringLiteral("AXWindow"), snapCoveWindowControlTypeId},
        {QStringLiteral("AXSheet"), snapCovePaneControlTypeId},
        {QStringLiteral("AXDrawer"), snapCovePaneControlTypeId},
        {QStringLiteral("AXSplitGroup"), snapCovePaneControlTypeId},
        {QStringLiteral("AXUnknown"), snapCoveCustomControlTypeId},
    };
    return map.value(role, snapCoveCustomControlTypeId);
}

QString snapCoveAxStringAttribute(AXUIElementRef element, CFStringRef attribute)
{
    if (!element || !attribute)
    {
        return QString();
    }
    CFTypeRef value = nullptr;
    if (AXUIElementCopyAttributeValue(element, attribute, &value) != kAXErrorSuccess ||
        value == nullptr)
    {
        return QString();
    }
    QString text;
    if (CFGetTypeID(value) == CFStringGetTypeID())
    {
        const auto string = static_cast<CFStringRef>(value);
        const CFIndex length = CFStringGetLength(string);
        if (length > 0)
        {
            QVector<UniChar> buffer(static_cast<int>(length), UniChar(0));
            CFStringGetCharacters(string, CFRangeMake(0, length), buffer.data());
            text = QString::fromUtf16(reinterpret_cast<const char16_t*>(buffer.constData()),
                                      int(length));
        }
    }
    CFRelease(value);
    return text.trimmed();
}

bool snapCoveAxFrameAttribute(AXUIElementRef element, QRect* frameDip)
{
    if (!element || !frameDip)
    {
        return false;
    }
    CGPoint position{};
    CGSize size{};
    bool havePosition = false;
    bool haveSize = false;

    CFTypeRef value = nullptr;
    if (AXUIElementCopyAttributeValue(element, kAXPositionAttribute, &value) == kAXErrorSuccess &&
        value != nullptr)
    {
        havePosition =
            AXValueGetValue(static_cast<AXValueRef>(value),
                            static_cast<AXValueType>(kAXValueCGPointType), &position) != false;
        CFRelease(value);
    }
    value = nullptr;
    if (AXUIElementCopyAttributeValue(element, kAXSizeAttribute, &value) == kAXErrorSuccess &&
        value != nullptr)
    {
        haveSize = AXValueGetValue(static_cast<AXValueRef>(value),
                                   static_cast<AXValueType>(kAXValueCGSizeType), &size) != false;
        CFRelease(value);
    }
    if (!havePosition || !haveSize)
    {
        return false;
    }
    *frameDip =
        QRect(qRound(position.x), qRound(position.y), qRound(size.width), qRound(size.height));
    return true;
}

bool snapCoveDetectAx(const QPoint& point, quintptr windowHandle,
                      SnapCoveUiAutomationElement* element)
{
    if (element)
    {
        *element = SnapCoveUiAutomationElement{};
    }

    if (!mac::accessibilityAuthorized())
    {
        return false;
    }

    const QPoint dipPoint = mac::physicalToDip(point);
    const qint64 deadlineMs = snapCoveAxNowMs() + snapCoveAxProbeBudgetMs;
    const auto expired = [deadlineMs] { return snapCoveAxNowMs() > deadlineMs; };
    AXUIElementRef systemWide = AXUIElementCreateSystemWide();
    if (!systemWide)
    {
        return false;
    }

    AXUIElementSetMessagingTimeout(systemWide, snapCoveAxMessagingTimeoutSeconds);

    AXUIElementRef hit = nullptr;
    const AXError error = AXUIElementCopyElementAtPosition(systemWide, Float32(dipPoint.x()),
                                                           Float32(dipPoint.y()), &hit);
    CFRelease(systemWide);
    if (error != kAXErrorSuccess || !hit)
    {
        return false;
    }

    AXUIElementSetMessagingTimeout(hit, snapCoveAxMessagingTimeoutSeconds);
    if (expired())
    {
        CFRelease(hit);
        return false;
    }

    pid_t hitPid = 0;
    if (AXUIElementGetPid(hit, &hitPid) != kAXErrorSuccess)
    {
        hitPid = 0;
    }
    const quint32 hitPidValue = hitPid > 0 ? quint32(hitPid) : 0;
    const quint32 windowPid = windowHandle != 0 ? mac::processId(windowHandle) : 0;
    if (windowHandle != 0 && windowPid != 0 && hitPidValue != 0 && hitPidValue != windowPid)
    {
        CFRelease(hit);
        return false;
    }

    QRect frameDip;
    const bool haveFrame = snapCoveAxFrameAttribute(hit, &frameDip);
    if (expired())
    {
        CFRelease(hit);
        return false;
    }
    const QString role = snapCoveAxStringAttribute(hit, kAXRoleAttribute);
    QString name = snapCoveAxStringAttribute(hit, kAXTitleAttribute);
    if (name.isEmpty())
    {
        name = snapCoveAxStringAttribute(hit, kAXDescriptionAttribute);
    }
    if (name.isEmpty())
    {
        name = snapCoveAxStringAttribute(hit, kAXValueAttribute);
    }
    CFRelease(hit);

    if (!haveFrame || frameDip.width() < 2 || frameDip.height() < 2)
    {
        return false;
    }
    const QRect framePhysical = mac::dipToPhysical(frameDip);
    if (!framePhysical.contains(point))
    {
        return false;
    }

    if (element)
    {
        element->framePhysical = framePhysical;
        element->nativeHandle = 0;
        element->rootHandle = windowHandle;
        element->name = name;
        element->processId = hitPid;
        element->controlType = snapCoveAxRoleToControlType(role);
        element->valid = true;
    }
    return true;
}

class SnapCoveAxAsyncWorker
{
  public:
    static SnapCoveAxAsyncWorker& instance()
    {
        static SnapCoveAxAsyncWorker worker;
        return worker;
    }

    void request(const QPoint& point, quintptr window)
    {
        const qint64 now = snapCoveAxNowMs();
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);

            const int dx = std::abs(point.x() - snapCovePoint_.x());
            const int dy = std::abs(point.y() - snapCovePoint_.y());
            if (snapCoveRequested_ && snapCoveWindow_ == window && dx <= 2 && dy <= 2)
            {
                return;
            }

            const qint64 resultAgeMs = now - snapCoveResultStampMs_;
            const bool sameResultPoint = std::abs(point.x() - snapCoveResultPoint_.x()) <= 2 &&
                                         std::abs(point.y() - snapCoveResultPoint_.y()) <= 2;
            if (snapCoveHasResult_ && snapCoveResultStampMs_ != 0 &&
                snapCoveResultWindow_ == window &&
                (sameResultPoint ||
                 (snapCoveResult_.valid && snapCoveResult_.framePhysical.contains(point))) &&
                resultAgeMs <= (snapCoveResult_.valid ? 500 : snapCoveAxNegativeReuseMs))
            {
                return;
            }
            snapCovePoint_ = point;
            snapCoveWindow_ = window;
            snapCoveGeneration_ += 1;
            snapCoveRequested_ = true;
            snapCovePending_ = true;
        }
        snapCoveWake_.notify_one();
        ensureStarted();
    }

    bool pending()
    {
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        return snapCovePending_ || snapCoveRequested_;
    }

    bool take(const QPoint& point, quintptr window, int maxDistance, qint64 maxAgeMs,
              SnapCoveUiAutomationElement* element)
    {
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        if (!snapCoveHasResult_)
        {
            return false;
        }
        if (window != 0 && snapCoveResultWindow_ != window)
        {
            return false;
        }
        const int dx = std::abs(snapCoveResultPoint_.x() - point.x());
        const int dy = std::abs(snapCoveResultPoint_.y() - point.y());
        const qint64 age = snapCoveAxNowMs() - snapCoveResultStampMs_;
        const bool pointInside = snapCoveResult_.framePhysical.contains(point);
        if ((!pointInside && (dx > maxDistance || dy > maxDistance)) || age > maxAgeMs)
        {
            return false;
        }
        if (element)
        {
            *element = snapCoveResult_;
        }
        return snapCoveResult_.valid;
    }

  private:
    SnapCoveAxAsyncWorker() = default;

    ~SnapCoveAxAsyncWorker()
    {
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveStopping_ = true;
        }
        snapCoveWake_.notify_one();
        if (snapCoveThread_.joinable())
        {
            snapCoveThread_.join();
        }
    }

    void ensureStarted()
    {
        std::lock_guard<std::mutex> lock(snapCoveStartMutex_);
        if (!snapCoveThread_.joinable())
        {
            snapCoveThread_ = std::thread([this] { run(); });
        }
    }

    void run()
    {
        for (;;)
        {
            QPoint point;
            quintptr window = 0;
            quint64 generation = 0;
            {
                std::unique_lock<std::mutex> lock(snapCoveMutex_);
                snapCoveWake_.wait(lock,
                                   [this] { return snapCoveStopping_ || snapCoveRequested_; });
                if (snapCoveStopping_)
                {
                    return;
                }
                point = snapCovePoint_;
                window = snapCoveWindow_;
                generation = snapCoveGeneration_;
                snapCoveRequested_ = false;
            }
            SnapCoveUiAutomationElement result;
            snapCoveDetectAx(point, window, &result);
            {
                std::lock_guard<std::mutex> lock(snapCoveMutex_);

                const int movedX = std::abs(snapCovePoint_.x() - point.x());
                const int movedY = std::abs(snapCovePoint_.y() - point.y());
                const bool stillRelevant = snapCoveWindow_ == window &&
                                           movedX <= snapCoveAxResultAcceptDistance &&
                                           movedY <= snapCoveAxResultAcceptDistance;
                if (generation == snapCoveGeneration_ || stillRelevant)
                {
                    snapCoveResult_ = result;
                    snapCoveResultPoint_ = point;
                    snapCoveResultWindow_ = window;
                    snapCoveResultStampMs_ = snapCoveAxNowMs();
                    snapCoveHasResult_ = true;
                }
                snapCovePending_ = snapCoveRequested_;
            }
        }
    }

    std::mutex snapCoveStartMutex_;
    std::mutex snapCoveMutex_;
    std::condition_variable snapCoveWake_;
    std::thread snapCoveThread_;
    QPoint snapCovePoint_;
    quintptr snapCoveWindow_ = 0;
    quint64 snapCoveGeneration_ = 0;
    bool snapCoveRequested_ = false;
    bool snapCovePending_ = false;
    bool snapCoveStopping_ = false;
    bool snapCoveHasResult_ = false;
    SnapCoveUiAutomationElement snapCoveResult_;
    QPoint snapCoveResultPoint_;
    quintptr snapCoveResultWindow_ = 0;
    qint64 snapCoveResultStampMs_ = 0;
};

bool snapCoveDetectFocusedTextInputAx(QRect* rectPhysical)
{
    if (!rectPhysical)
    {
        return false;
    }
    *rectPhysical = QRect();
    if (!mac::accessibilityAuthorized())
    {
        return false;
    }
    AXUIElementRef systemWide = AXUIElementCreateSystemWide();
    if (!systemWide)
    {
        return false;
    }
    AXUIElementSetMessagingTimeout(systemWide, 0.5f);
    bool found = false;
    QRect frame;
    CFTypeRef focusedValue = nullptr;
    if (AXUIElementCopyAttributeValue(systemWide, kAXFocusedUIElementAttribute, &focusedValue) ==
            kAXErrorSuccess &&
        focusedValue)
    {
        AXUIElementRef focused = static_cast<AXUIElementRef>(const_cast<void*>(focusedValue));
        AXUIElementSetMessagingTimeout(focused, 0.5f);
        CFTypeRef rangeValue = nullptr;
        if (AXUIElementCopyAttributeValue(focused, kAXSelectedTextRangeAttribute, &rangeValue) ==
                kAXErrorSuccess &&
            rangeValue)
        {
            CFTypeRef boundsValue = nullptr;
            if (AXUIElementCopyParameterizedAttributeValue(
                    focused, kAXBoundsForRangeParameterizedAttribute, rangeValue, &boundsValue) ==
                    kAXErrorSuccess &&
                boundsValue)
            {
                CGRect bounds{};
                if (AXValueGetValue(static_cast<AXValueRef>(boundsValue),
                                    static_cast<AXValueType>(kAXValueCGRectType), &bounds))
                {
                    frame = QRect(qRound(bounds.origin.x), qRound(bounds.origin.y),
                                  qMax(1, qRound(bounds.size.width)),
                                  qMax(1, qRound(bounds.size.height)));
                    found = frame.height() >= 4;
                }
                CFRelease(boundsValue);
            }
            CFRelease(rangeValue);
        }
        if (!found)
        {
            const QString role = snapCoveAxStringAttribute(focused, kAXRoleAttribute);
            if (role == QStringLiteral("AXTextField") || role == QStringLiteral("AXTextArea") ||
                role == QStringLiteral("AXSearchField") || role == QStringLiteral("AXComboBox"))
            {
                found = snapCoveAxFrameAttribute(focused, &frame);
            }
        }
        CFRelease(focusedValue);
    }
    CFRelease(systemWide);
    if (!found)
    {
        return false;
    }
    *rectPhysical = mac::dipToPhysical(frame);
    return true;
}

class SnapCoveAxFocusProbe final
{
  public:
    static SnapCoveAxFocusProbe& instance()
    {
        static SnapCoveAxFocusProbe* probe = new SnapCoveAxFocusProbe();
        return *probe;
    }

    void request()
    {
        snapCoveStartWorker();
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveRequested_ = true;
        }
        snapCoveWake_.notify_one();
    }

    bool pending()
    {
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        return snapCoveRequested_ || snapCoveBusy_;
    }

    bool take(QRect* rectPhysical, qint64 maxAgeMs)
    {
        if (!rectPhysical)
        {
            return false;
        }
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        if (snapCoveRequested_ || snapCoveBusy_)
        {
            return false;
        }
        if (!snapCoveHasResult_ || snapCoveAxNowMs() - snapCoveStampMs_ > maxAgeMs)
        {
            return false;
        }
        *rectPhysical = snapCoveResult_;
        return true;
    }

  private:
    SnapCoveAxFocusProbe() = default;

    void snapCoveStartWorker()
    {
        if (snapCoveStarted_.exchange(true))
        {
            return;
        }
        snapCoveWorker_ = std::thread([this] { snapCoveRun(); });
        snapCoveWorker_.detach();
    }

    void snapCoveRun()
    {
        for (;;)
        {
            {
                std::unique_lock<std::mutex> lock(snapCoveMutex_);
                snapCoveWake_.wait(lock, [this] { return snapCoveRequested_; });
                snapCoveRequested_ = false;
                snapCoveBusy_ = true;
            }
            QRect rect;
            const bool found = snapCoveDetectFocusedTextInputAx(&rect);
            {
                std::lock_guard<std::mutex> lock(snapCoveMutex_);
                snapCoveResult_ = rect;
                snapCoveHasResult_ = found;
                snapCoveStampMs_ = snapCoveAxNowMs();
                snapCoveBusy_ = false;
            }
        }
    }

    std::atomic<bool> snapCoveStarted_{false};
    std::thread snapCoveWorker_;
    std::mutex snapCoveMutex_;
    std::condition_variable snapCoveWake_;
    bool snapCoveRequested_ = false;
    bool snapCoveBusy_ = false;
    bool snapCoveHasResult_ = false;
    QRect snapCoveResult_;
    qint64 snapCoveStampMs_ = 0;
};

}

bool SnapCoveUiAutomationDetector::isSupported()
{
    return mac::accessibilityAuthorized();
}

bool SnapCoveUiAutomationDetector::elementAtPhysical(const QPoint& point,
                                                     SnapCoveUiAutomationElement* element, int)
{
    return snapCoveDetectAx(point, 0, element);
}

bool SnapCoveUiAutomationDetector::elementInWindowAtPhysical(quintptr windowHandle,
                                                             const QPoint& point,
                                                             SnapCoveUiAutomationElement* element,
                                                             int)
{
    if (windowHandle == 0)
    {
        if (element)
        {
            *element = SnapCoveUiAutomationElement{};
        }
        return false;
    }
    return snapCoveDetectAx(point, windowHandle, element);
}

void SnapCoveUiAutomationDetector::requestAsync(const QPoint& point)
{
    SnapCoveAxAsyncWorker::instance().request(point, 0);
}

void SnapCoveUiAutomationDetector::requestAsync(const QPoint& point, quintptr windowHandle)
{
    SnapCoveAxAsyncWorker::instance().request(point, windowHandle);
}

bool SnapCoveUiAutomationDetector::takeAsyncResult(const QPoint& point, int maxDistancePhysical,
                                                   qint64 maxAgeMs,
                                                   SnapCoveUiAutomationElement* element)
{
    if (element)
    {
        *element = SnapCoveUiAutomationElement{};
    }
    return SnapCoveAxAsyncWorker::instance().take(point, 0, maxDistancePhysical, maxAgeMs, element);
}

bool SnapCoveUiAutomationDetector::takeAsyncResult(const QPoint& point, quintptr windowHandle,
                                                   int maxDistancePhysical, qint64 maxAgeMs,
                                                   SnapCoveUiAutomationElement* element)
{
    if (element)
    {
        *element = SnapCoveUiAutomationElement{};
    }
    return SnapCoveAxAsyncWorker::instance().take(point, windowHandle, maxDistancePhysical,
                                                  maxAgeMs, element);
}

bool SnapCoveUiAutomationDetector::asyncPending()
{
    return SnapCoveAxAsyncWorker::instance().pending();
}

void SnapCoveUiAutomationDetector::requestFocusedTextInputProbe()
{
    SnapCoveAxFocusProbe::instance().request();
}

bool SnapCoveUiAutomationDetector::focusedTextInputProbePending()
{
    return SnapCoveAxFocusProbe::instance().pending();
}

bool SnapCoveUiAutomationDetector::takeFocusedTextInputRect(QRect* rectPhysical, qint64 maxAgeMs)
{
    return SnapCoveAxFocusProbe::instance().take(rectPhysical, maxAgeMs);
}

#else

bool SnapCoveUiAutomationDetector::isSupported()
{
    return false;
}

bool SnapCoveUiAutomationDetector::elementAtPhysical(const QPoint&,
                                                     SnapCoveUiAutomationElement* element, int)
{
    if (element)
    {
        *element = SnapCoveUiAutomationElement{};
    }
    return false;
}

bool SnapCoveUiAutomationDetector::elementInWindowAtPhysical(quintptr, const QPoint&,
                                                             SnapCoveUiAutomationElement* element,
                                                             int)
{
    if (element)
    {
        *element = SnapCoveUiAutomationElement{};
    }
    return false;
}

void SnapCoveUiAutomationDetector::requestAsync(const QPoint&) {}

void SnapCoveUiAutomationDetector::requestAsync(const QPoint&, quintptr) {}

bool SnapCoveUiAutomationDetector::takeAsyncResult(const QPoint&, int, qint64,
                                                   SnapCoveUiAutomationElement* element)
{
    if (element)
    {
        *element = SnapCoveUiAutomationElement{};
    }
    return false;
}

bool SnapCoveUiAutomationDetector::takeAsyncResult(const QPoint&, quintptr, int, qint64,
                                                   SnapCoveUiAutomationElement* element)
{
    if (element)
    {
        *element = SnapCoveUiAutomationElement{};
    }
    return false;
}

bool SnapCoveUiAutomationDetector::asyncPending()
{
    return false;
}

void SnapCoveUiAutomationDetector::requestFocusedTextInputProbe() {}

bool SnapCoveUiAutomationDetector::focusedTextInputProbePending()
{
    return false;
}

bool SnapCoveUiAutomationDetector::takeFocusedTextInputRect(QRect* rectPhysical, qint64)
{
    if (rectPhysical)
    {
        *rectPhysical = QRect();
    }
    return false;
}

#endif

bool SnapCoveUiAutomationDetector::initialize()
{
    return enabled() && isSupported();
}

void SnapCoveUiAutomationDetector::setEnabled(bool enabled)
{
    g_snapCoveElementDetectionEnabled.store(enabled, std::memory_order_release);
}

bool SnapCoveUiAutomationDetector::enabled()
{
    return g_snapCoveElementDetectionEnabled.load(std::memory_order_acquire);
}

}
