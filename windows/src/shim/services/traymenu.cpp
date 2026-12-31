#include "traymenu.hpp"

#include <algorithm>
#include <deque>

#include <qabstractnativeeventfilter.h>
#include <qcoreapplication.h>
#include <qdatetime.h>
#include <qloggingcategory.h>
#include <qmutex.h>
#include <qregularexpression.h>
#include <qsemaphore.h>
#include <qset.h>
#include <qthread.h>

#include <windows.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <uiautomation.h>
#include <wrl/client.h>

#include "input.hpp"
#include "value.hpp"
#include "winrtthread.hpp"

Q_LOGGING_CATEGORY(lcMenu, "caelestia.traymenu", QtInfoMsg)

namespace qs::service::sni {

using Qt::StringLiterals::operator""_s;
using Microsoft::WRL::ComPtr;

namespace {

constexpr UINT k_work = WM_APP;
constexpr double k_openTime = 1500;    // ms for the menu to appear. Steam may have to start a page for it
constexpr double k_openAnyway = 700;   // ms at most while something is being typed
constexpr double k_submenuTime = 400;  // ms for each submenu
constexpr double k_submenusTime = 1500; // ms for all of them
constexpr double k_closeTime = 400;
constexpr double k_moveTime = 250; // ms in which a menu shown elsewhere comes to the pointer

double now() {
    return static_cast<double>(QDeadlineTimer::current().deadlineNSecs()) / 1e6;
}

DWORD processOf(HWND window) {
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    return process;
}

/// The process and all that it started. Steam's menu belongs to a helper.
QSet<DWORD> family(DWORD process) {
    QHash<DWORD, QList<DWORD>> children;
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    for (BOOL ok = Process32FirstW(snapshot, &entry); ok; ok = Process32NextW(snapshot, &entry))
        children[entry.th32ParentProcessID] << entry.th32ProcessID;
    CloseHandle(snapshot);
    QSet<DWORD> found{ process };
    QList<DWORD> left{ process };
    while (!left.isEmpty()) {
        for (const auto child : children.value(left.takeLast())) {
            if (!found.contains(child)) {
                found << child;
                left << child;
            }
        }
    }
    return found;
}

struct Element {
    TrayMenuItem item;
    ComPtr<IUIAutomationElement> element;
    HWND classic = nullptr; // Window of a menu made with TrackPopupMenu, which has no element
    int position = 0;
};

// What such windows understand. Accessibility would use the mouse, which a concealed one does not notice
constexpr UINT k_getMenu = 0x01E1;       // MN_GETHMENU
constexpr UINT k_openSubmenu = 0x01E3;   // MN_OPENHIERARCHY
constexpr UINT k_closeSubmenu = 0x01E4;  // MN_CLOSEHIERARCHY
constexpr UINT k_selectItem = 0x01E5;    // MN_SELECTITEM

LRESULT ask(HWND window, UINT message, WPARAM param = 0) {
    DWORD_PTR result = 0;
    SendMessageTimeoutW(window, message, param, 0, SMTO_ABORTIFHUNG, 500, &result);
    return static_cast<LRESULT>(result);
}

bool isClassic(HWND window) {
    wchar_t name[16]{};
    GetClassNameW(window, name, 16);
    return !wcscmp(name, L"#32768");
}

QString property(IUIAutomationElement* element, PROPERTYID id) {
    VARIANT value{};
    QString text;
    if (SUCCEEDED(element->GetCachedPropertyValue(id, &value)) && value.vt == VT_BSTR)
        text = QString::fromWCharArray(value.bstrVal, static_cast<qsizetype>(SysStringLen(value.bstrVal)));
    VariantClear(&value);
    return text;
}

int number(IUIAutomationElement* element, PROPERTYID id, int fallback) {
    VARIANT value{};
    if (FAILED(element->GetCachedPropertyValue(id, &value)))
        return fallback;
    const int result = value.vt == VT_I4 ? value.lVal : value.vt == VT_BOOL ? value.boolVal != VARIANT_FALSE : fallback;
    VariantClear(&value);
    return result;
}

/// Without the shortcut, which some append with a tab and others with a space
QString label(const QString& name) {
    static const QRegularExpression k_shortcut(u"\\s+(?:(?:Ctrl|Alt|Shift|Win)\\+)+\\S+$"_s);
    return name.section(u'\t', 0, 0).remove(k_shortcut).simplified();
}

/// Belongs to one thread, as window events only reach the one that asked for them.
class Worker {
public:
    static Worker& instance() {
        static auto* const s_worker = new Worker;
        return *s_worker;
    }

    void post(std::function<void()> work) {
        {
            const QMutexLocker lock(&m_mutex);
            m_queue.push_back(std::move(work));
        }
        PostThreadMessageW(m_thread, k_work, 0, 0);
    }

    /// Opens the menu without showing it.
    bool open(const TrayTarget& target) {
        const auto process = processOf(reinterpret_cast<HWND>(target.window));
        if (!process || !m_automation)
            return false;
        m_family = family(process);
        m_before = GetForegroundWindow();
        m_window = nullptr;
        m_level = 0;
        m_away.clear();
        m_key = target.window;
        m_watching = true;
        m_openedAt = now();
        // Steam keeps the window for the next time, so it can be out of sight before it appears
        if (auto* const known = m_known.value(m_key); IsWindow(known)) {
            conceal(known);
            if (IsWindowVisible(known))
                m_away[known] = now(); // Still open, so it only moves
        }
        // Typed letters would choose something in it
        caelestia::win::KeyboardHook::instance()->holdKeys(true);
        // Only who had the last input may pass on the focus, and the key takes a moment to count as that
        const double asked = now();
        caelestia::win::claimInput();
        bool allowed = false;
        while (!(allowed = caelestia::win::allowForeground()) && now() - asked < 100)
            pump(2);
        qCDebug(lcMenu) << "Focus" << (allowed ? "allowed" : "refused") << "after" << now() - asked << "ms, in front" << m_before;
        target.click(true);
        const bool opened = wait(k_openTime);
        if (!opened)
            qCDebug(lcMenu) << "Nothing opened, in front" << GetForegroundWindow();
        return opened;
    }

    /// Items of the window that opened last. Pages may take a moment to describe themselves.
    QList<Element> items() {
        QList<Element> found;
        const double end = now() + 700;
        do {
            const auto last = found.size();
            found = query();
            if (!found.isEmpty() && found.size() == last)
                break;
            pump(8);
        } while (now() < end && IsWindow(m_window));
        while (!found.isEmpty() && found.last().item.separator)
            found.removeLast();
        while (!found.isEmpty() && found.first().item.separator)
            found.removeFirst();
        return found;
    }

    bool expand(const Element& entry) {
        ComPtr<IUIAutomationExpandCollapsePattern> pattern;
        auto* const above = std::exchange(m_window, nullptr);
        ++m_level;
        if (entry.classic) {
            ask(entry.classic, k_selectItem, static_cast<WPARAM>(entry.position));
            PostMessageW(entry.classic, k_openSubmenu, 0, 0);
            if (wait(k_submenuTime))
                return true;
        } else if (SUCCEEDED(entry.element->GetCurrentPatternAs(UIA_ExpandCollapsePatternId, IID_PPV_ARGS(&pattern))) && pattern &&
            SUCCEEDED(pattern->Expand()) && wait(k_submenuTime))
            return true;
        m_window = above;
        return false;
    }

    static void collapse(const Element& entry) {
        if (entry.classic) {
            ask(entry.classic, k_closeSubmenu);
            return;
        }
        ComPtr<IUIAutomationExpandCollapsePattern> pattern;
        if (SUCCEEDED(entry.element->GetCurrentPatternAs(UIA_ExpandCollapsePatternId, IID_PPV_ARGS(&pattern))) && pattern)
            pattern->Collapse();
    }

    static bool press(const Element& entry) {
        if (entry.classic) {
            ask(entry.classic, k_selectItem, static_cast<WPARAM>(entry.position));
            return PostMessageW(entry.classic, WM_KEYDOWN, VK_RETURN, 1) != FALSE;
        }
        ComPtr<IUIAutomationInvokePattern> invoke;
        if (SUCCEEDED(entry.element->GetCurrentPatternAs(UIA_InvokePatternId, IID_PPV_ARGS(&invoke))) && invoke)
            return SUCCEEDED(invoke->Invoke());
        ComPtr<IUIAutomationLegacyIAccessiblePattern> legacy;
        return SUCCEEDED(entry.element->GetCurrentPatternAs(UIA_LegacyIAccessiblePatternId, IID_PPV_ARGS(&legacy))) && legacy &&
               SUCCEEDED(legacy->DoDefaultAction());
    }

    /// Some of them only close with the focus gone, others only on request.
    void close(bool pressed) {
        const auto shown = [this] {
            return std::ranges::any_of(m_concealed, [](const Concealed& entry) { return IsWindowVisible(entry.window) != FALSE; });
        };
        const auto waitGone = [&](double ms) {
            const double end = now() + ms;
            while (shown() && now() < end)
                pump(5);
            return !shown();
        };
        const auto giveBack = [this] {
            if (IsWindow(m_before))
                caelestia::win::takeForeground(reinterpret_cast<quintptr>(m_before));
        };
        if (pressed) {
            // What the item opens may want the focus, but it must not stay with something invisible
            waitGone(k_closeTime);
            const auto stray = [this] {
                auto* const front = GetForegroundWindow();
                return !front || !IsWindowVisible(front) || m_concealed.contains(front);
            };
            const double end = now() + 300;
            while (stray() && now() < end)
                pump(10);
            if (stray())
                giveBack();
        } else {
            giveBack();
        }
        if (!waitGone(k_closeTime)) {
            for (const auto& entry : std::as_const(m_concealed)) {
                PostMessageW(entry.window, WM_KEYDOWN, VK_ESCAPE, 1);
                PostMessageW(entry.window, WM_CANCELMODE, 0, 0);
            }
            PostMessageW(reinterpret_cast<HWND>(m_key), WM_CANCELMODE, 0, 0);
            if (!waitGone(k_closeTime))
                qCWarning(lcMenu) << "A menu stays open out of sight";
        }
        if (!pressed) {
            // Closing its menu makes an app think that its own window is next
            pump(20);
            auto* const front = GetForegroundWindow();
            if (front != m_before && (!front || m_family.contains(processOf(front))))
                giveBack();
        }
        caelestia::win::KeyboardHook::instance()->holdKeys(false);
        m_watching = false;
        for (const auto& entry : std::as_const(m_concealed))
            reveal(entry);
        m_concealed.clear();
    }

    void pump(double ms) {
        const double end = now() + ms;
        MSG msg;
        do {
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT)
                    return;
                DispatchMessageW(&msg);
            }
            for (const auto& entry : std::as_const(m_concealed))
                keepConcealed(entry.window);
            const double left = std::min(end - now(), m_concealed.isEmpty() ? 1000.0 : 3.0);
            if (left > 0)
                MsgWaitForMultipleObjects(0, nullptr, FALSE, static_cast<DWORD>(std::max(1.0, left)), QS_ALLINPUT);
        } while (now() < end);
    }

    [[nodiscard]] static bool typing() { return caelestia::win::KeyboardHook::instance()->holdsKeys(); }

private:
    struct Concealed {
        HWND window;
        LONG_PTR style;
        COLORREF key;
        BYTE alpha;
        DWORD flags;
        bool operator==(HWND other) const { return window == other; }
    };

    Worker() {
        QSemaphore ready;
        auto* const thread = QThread::create([&] {
            CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            m_thread = GetCurrentThreadId();
            MSG msg;
            PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE);
            ready.release();
            run();
        });
        thread->start(QThread::HighPriority);
        ready.acquire();
    }

    void run() {
        CoCreateInstance(__uuidof(CUIAutomation8), nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&m_automation));
        if (m_automation) {
            m_automation->put_ConnectionTimeout(1000);
            m_automation->put_TransactionTimeout(1000);
            ComPtr<IUIAutomationCondition> item;
            ComPtr<IUIAutomationCondition> separator;
            VARIANT type{};
            type.vt = VT_I4;
            type.lVal = UIA_MenuItemControlTypeId;
            m_automation->CreatePropertyCondition(UIA_ControlTypePropertyId, type, &item);
            type.lVal = UIA_SeparatorControlTypeId;
            m_automation->CreatePropertyCondition(UIA_ControlTypePropertyId, type, &separator);
            m_automation->CreateOrCondition(item.Get(), separator.Get(), &m_condition);
            m_automation->CreateCacheRequest(&m_cache);
            for (const auto id : { UIA_NamePropertyId, UIA_ControlTypePropertyId, UIA_IsEnabledPropertyId,
                     UIA_ExpandCollapseExpandCollapseStatePropertyId, UIA_ToggleToggleStatePropertyId,
                     UIA_LegacyIAccessibleStatePropertyId, UIA_IsExpandCollapsePatternAvailablePropertyId })
                m_cache->AddProperty(id);
        }
        const auto watch = [](DWORD first, DWORD last) {
            SetWinEventHook(
                first, last, nullptr,
                [](HWINEVENTHOOK, DWORD event, HWND window, LONG object, LONG, DWORD, DWORD) {
                    if (window && (object == OBJID_WINDOW || event == EVENT_SYSTEM_MENUPOPUPSTART))
                        instance().seen(window, event != EVENT_OBJECT_CREATE);
                },
                0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
        };
        watch(EVENT_OBJECT_CREATE, EVENT_OBJECT_CREATE);
        watch(EVENT_OBJECT_SHOW, EVENT_OBJECT_SHOW);
        watch(EVENT_SYSTEM_MENUPOPUPSTART, EVENT_SYSTEM_MENUPOPUPSTART);

        while (true) {
            std::function<void()> work;
            {
                const QMutexLocker lock(&m_mutex);
                if (!m_queue.empty()) {
                    work = std::move(m_queue.front());
                    m_queue.pop_front();
                }
            }
            if (work) {
                work();
                continue;
            }
            MSG msg;
            if (GetMessageW(&msg, nullptr, 0, 0) <= 0)
                return;
            DispatchMessageW(&msg);
        }
    }

    void seen(HWND window, bool shown) {
        if (!m_watching || !m_family.contains(processOf(window)) || GetAncestor(window, GA_ROOT) != window)
            return;
        const auto style = GetWindowLongPtrW(window, GWL_STYLE);
        if (lcMenu().isDebugEnabled()) {
            RECT rect{};
            wchar_t name[64]{};
            GetWindowRect(window, &rect);
            GetClassNameW(window, name, 64);
            qCDebug(lcMenu) << qRound(now() - m_openedAt) << "ms" << window << QString::fromWCharArray(name) << (shown ? "shown" : "created")
                            << Qt::hex << static_cast<quint32>(style) << Qt::dec << rect.left << rect.top << rect.right << rect.bottom;
        }
        if (!(style & WS_POPUP) || (style & (WS_CAPTION | WS_THICKFRAME)) == (WS_CAPTION | WS_THICKFRAME))
            return;
        RECT rect{};
        GetWindowRect(window, &rect);
        if (shown && (!IsWindowVisible(window) || rect.right - rect.left < 24 || rect.bottom - rect.top < 16))
            return;
        conceal(window);
        if (!shown || m_seen.contains(window))
            return;
        // Other windows of the app may appear just then, but a menu does so at the pointer. Steam shows it where it was
        // the last time and moves it afterwards
        if (m_level == 0 && !atPointer(window)) {
            if (!m_away.contains(window))
                m_away[window] = now();
            return;
        }
        accept(window);
    }

    void accept(HWND window) {
        m_seen << window;
        m_window = window;
        if (m_level == 0)
            m_known[m_key] = window;
    }

    static bool atPointer(HWND window) {
        POINT pos{};
        RECT rect{};
        GetCursorPos(&pos);
        GetWindowRect(window, &rect);
        InflateRect(&rect, 40, 40);
        return PtInRect(&rect, pos);
    }

    void checkAway() {
        for (auto it = m_away.begin(); it != m_away.end();) {
            if (IsWindowVisible(it.key()) && atPointer(it.key())) {
                accept(it.key());
            } else if (now() - it.value() > k_moveTime) {
                restore(it.key()); // Something else
            } else {
                ++it;
                continue;
            }
            it = m_away.erase(it);
        }
    }

    bool wait(double ms) {
        m_seen.clear();
        for (const auto& entry : std::as_const(m_concealed)) {
            if (m_level > 0 && IsWindowVisible(entry.window))
                m_seen << entry.window;
        }
        double end = now() + ms;
        while (!m_window && now() < end) {
            // The menu itself has to open first, or it would do so after it was closed
            if (typing())
                end = m_level > 0 ? 0 : std::min(end, now() + k_openAnyway);
            pump(4);
            checkAway();
        }
        return m_window != nullptr;
    }

    /// Transparent for the eye and for the mouse
    void conceal(HWND window) {
        if (m_concealed.contains(window)) {
            keepConcealed(window);
            return;
        }
        Concealed entry{ window, GetWindowLongPtrW(window, GWL_EXSTYLE), 0, 255, 0 };
        if (entry.style & WS_EX_LAYERED)
            GetLayeredWindowAttributes(window, &entry.key, &entry.alpha, &entry.flags);
        m_concealed << entry;
        makeInvisible(window);
    }

    /// Menus become topmost while they open. When that happens between reading and writing the style, the mark gets lost,
    /// while the window stays among the topmost ones. Other apps would then come in front of the shell's panels
    static void makeInvisible(HWND window) {
        SetWindowLongPtrW(window, GWL_EXSTYLE, GetWindowLongPtrW(window, GWL_EXSTYLE) | WS_EX_LAYERED | WS_EX_TRANSPARENT);
        SetLayeredWindowAttributes(window, 0, 0, LWA_ALPHA);
        if (IsWindowVisible(window) && !(GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST))
            SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    }

    /// Windows makes it opaque step by step where menus fade in
    static void keepConcealed(HWND window) {
        if (!IsWindow(window))
            return;
        BYTE alpha = 255;
        DWORD flags = 0;
        const auto style = GetWindowLongPtrW(window, GWL_EXSTYLE);
        if ((style & (WS_EX_LAYERED | WS_EX_TRANSPARENT)) == (WS_EX_LAYERED | WS_EX_TRANSPARENT) &&
            GetLayeredWindowAttributes(window, nullptr, &alpha, &flags) && alpha == 0 && (flags & LWA_ALPHA))
            return;
        qCDebug(lcMenu) << window << "had become visible" << Qt::hex << static_cast<quint32>(style) << alpha << flags;
        makeInvisible(window);
    }

    static void reveal(const Concealed& entry) {
        if (!IsWindow(entry.window))
            return;
        SetLayeredWindowAttributes(entry.window, entry.key, entry.alpha, entry.flags ? entry.flags : LWA_ALPHA);
        // Only what conceal() changed. The menu became topmost after that, and without this mark while still among the
        // topmost ones, it would make Windows put other apps in front of the panels
        constexpr LONG_PTR k_ours = WS_EX_LAYERED | WS_EX_TRANSPARENT;
        SetWindowLongPtrW(entry.window, GWL_EXSTYLE, (GetWindowLongPtrW(entry.window, GWL_EXSTYLE) & ~k_ours) | (entry.style & k_ours));
    }

    void restore(HWND window) {
        if (const auto i = m_concealed.indexOf(window); i >= 0)
            reveal(m_concealed.takeAt(i));
    }

    [[nodiscard]] QList<Element> queryClassic() const {
        QList<Element> found;
        auto* const menu = reinterpret_cast<HMENU>(ask(m_window, k_getMenu));
        ComPtr<IAccessible> accessible;
        for (int i = 0; i < GetMenuItemCount(menu); ++i) {
            const auto state = GetMenuState(menu, static_cast<UINT>(i), MF_BYPOSITION);
            Element entry;
            entry.classic = m_window;
            entry.position = i;
            entry.item.submenu = state & MF_POPUP;
            const auto flags = entry.item.submenu ? LOBYTE(state) : state; // The rest is then the number of its items
            entry.item.separator = !entry.item.submenu && (flags & MF_SEPARATOR);
            if (entry.item.separator) {
                if (found.isEmpty() || !found.last().item.separator)
                    found << entry;
                continue;
            }
            wchar_t text[256]{};
            GetMenuStringW(menu, static_cast<UINT>(i), text, 256, MF_BYPOSITION);
            auto name = QString::fromWCharArray(text);
            if (name.isEmpty()) {
                // The app draws it itself, but may still tell screen readers
                VARIANT child{};
                child.vt = VT_I4;
                child.lVal = i + 1;
                BSTR told = nullptr;
                if ((accessible || SUCCEEDED(AccessibleObjectFromWindow(
                                       m_window, static_cast<DWORD>(OBJID_CLIENT), IID_PPV_ARGS(&accessible)))) &&
                    accessible->get_accName(child, &told) == S_OK)
                    name = QString::fromWCharArray(told);
                SysFreeString(told);
            }
            static const QRegularExpression k_mnemonic(u"&(.)"_s);
            entry.item.text = label(name.replace(k_mnemonic, u"\\1"_s));
            if (entry.item.text.isEmpty())
                continue;
            entry.item.enabled = !(flags & (MF_GRAYED | MF_DISABLED));
            entry.item.checked = flags & MF_CHECKED;
            entry.item.checkable = entry.item.checked;
            found << entry;
        }
        return found;
    }

    QList<Element> query() {
        if (isClassic(m_window))
            return queryClassic();
        QList<Element> found;
        ComPtr<IUIAutomationElement> root;
        ComPtr<IUIAutomationElementArray> list;
        int count = 0;
        if (FAILED(m_automation->ElementFromHandle(m_window, &root)) || !root ||
            FAILED(root->FindAllBuildCache(TreeScope_Descendants, m_condition.Get(), m_cache.Get(), &list)) || !list)
            return found;
        list->get_Length(&count);
        for (int i = 0; i < count; ++i) {
            Element entry;
            if (FAILED(list->GetElement(i, &entry.element)))
                continue;
            auto* const element = entry.element.Get();
            auto& item = entry.item;
            if (number(element, UIA_ControlTypePropertyId, 0) == UIA_SeparatorControlTypeId) {
                item.separator = true;
                if (!found.isEmpty() && found.last().item.separator)
                    continue;
            } else {
                item.text = label(property(element, UIA_NamePropertyId));
                if (item.text.isEmpty())
                    continue;
                const int state = number(element, UIA_LegacyIAccessibleStatePropertyId, 0);
                const int toggle = number(element, UIA_ToggleToggleStatePropertyId, -1);
                item.enabled = number(element, UIA_IsEnabledPropertyId, 1) && !(state & STATE_SYSTEM_UNAVAILABLE);
                item.checked = (state & STATE_SYSTEM_CHECKED) || toggle == ToggleState_On;
                item.checkable = item.checked;
                item.submenu = number(element, UIA_IsExpandCollapsePatternAvailablePropertyId, 0) &&
                               number(element, UIA_ExpandCollapseExpandCollapseStatePropertyId, ExpandCollapseState_LeafNode) !=
                                   ExpandCollapseState_LeafNode;
            }
            found << entry;
        }
        return found;
    }

    DWORD m_thread = 0;
    QMutex m_mutex;
    std::deque<std::function<void()>> m_queue;
    ComPtr<IUIAutomation2> m_automation;
    ComPtr<IUIAutomationCondition> m_condition;
    ComPtr<IUIAutomationCacheRequest> m_cache;

    bool m_watching = false;
    double m_openedAt = 0;
    int m_level = 0;
    quintptr m_key = 0;
    HWND m_window = nullptr;
    HWND m_before = nullptr;
    QSet<DWORD> m_family;
    QSet<HWND> m_seen;
    QHash<HWND, double> m_away; // Shown somewhere else, and when
    QList<Concealed> m_concealed;
    QHash<quintptr, HWND> m_known;
};

/// A menu takes the mouse for itself while it is open, which would look like the pointer leaving the bar, and close the
/// popout that is about to show it. On the main thread
class PointerHold : public QAbstractNativeEventFilter {
public:
    static PointerHold& instance() {
        static auto* const s_hold = new PointerHold;
        return *s_hold;
    }

    void begin() {
        if (m_count++ == 0)
            qApp->installNativeEventFilter(this);
    }

    void end() {
        // The message can still be on its way
        QTimer::singleShot(60, qApp, [this] {
            if (--m_count > 0)
                return;
            qApp->removeNativeEventFilter(this);
            // Windows tells at once if the pointer really is somewhere else
            for (auto* const window : std::as_const(m_left)) {
                TRACKMOUSEEVENT track{ .cbSize = sizeof(track), .dwFlags = TME_LEAVE, .hwndTrack = window, .dwHoverTime = 0 };
                TrackMouseEvent(&track);
            }
            m_left.clear();
        });
    }

    bool nativeEventFilter(const QByteArray&, void* message, qintptr* result) override {
        const auto* const msg = static_cast<const MSG*>(message);
        if (msg->message != WM_MOUSELEAVE)
            return false;
        m_left << msg->hwnd;
        if (result) // Messages from the queue come without
            *result = 0;
        return true;
    }

private:
    int m_count = 0;
    QSet<HWND> m_left;
};

QList<TrayMenuItem> plain(const QList<Element>& elements) {
    QList<TrayMenuItem> items;
    for (const auto& entry : elements)
        items << entry.item;
    return items;
}

const Element* findItem(const QList<Element>& elements, const QString& text, int index) {
    // The nth one of that text, as a menu can repeat itself
    for (const auto& entry : elements) {
        if (!entry.item.separator && entry.item.text == text && index-- == 0)
            return &entry;
    }
    return nullptr;
}

} // namespace

void TrayTarget::send(quint32 event) const {
    auto* const target = reinterpret_cast<HWND>(window);
    if (version >= NOTIFYICON_VERSION_4) {
        POINT cursor{};
        GetCursorPos(&cursor);
        PostMessageW(target, message, MAKEWPARAM(cursor.x, cursor.y), MAKELPARAM(event, uid));
    } else {
        PostMessageW(target, message, uid, static_cast<LPARAM>(event));
    }
}

void TrayTarget::click(bool right) const {
    send(right ? WM_RBUTTONDOWN : WM_LBUTTONDOWN);
    send(right ? WM_RBUTTONUP : WM_LBUTTONUP);
    if (version >= NOTIFYICON_VERSION)
        send(right ? static_cast<quint32>(WM_CONTEXTMENU) : static_cast<quint32>(NIN_SELECT));
}

namespace traymenu {

void read(const TrayTarget& target, QObject* context, std::function<void(bool, const QList<TrayMenuItem>&, bool)> done,
    std::shared_ptr<const std::atomic_bool> wanted) {
    const auto answer = [context, done = std::move(done)](bool ok, const QList<TrayMenuItem>& items, bool last) {
        onMainThread(context, [=] { done(ok, items, last); });
    };
    Worker::instance().post([target, answer, wanted] {
        // The pointer can have gone on while another menu was read
        const auto dropped = [&wanted] { return wanted && !*wanted; };
        if (dropped()) {
            answer(true, {}, true);
            return;
        }
        auto& worker = Worker::instance();
        const double start = now();
        QList<TrayMenuItem> items;
        bool interrupted = false;
        if (worker.open(target)) {
            const auto elements = worker.items();
            items = plain(elements);
            const double opened = now();
            if (!items.isEmpty())
                answer(true, items, false);
            for (qsizetype i = 0; i < elements.size(); ++i) {
                if (!elements[i].item.submenu || !elements[i].item.enabled || Worker::typing() || dropped() || now() - opened > k_submenusTime)
                    continue;
                if (worker.expand(elements[i])) {
                    items[i].children = plain(worker.items());
                    // Those further down are left out
                    items[i].children.removeIf([](const TrayMenuItem& item) { return item.submenu; });
                    Worker::collapse(elements[i]);
                }
            }
        }
        interrupted = Worker::typing() || dropped();
        worker.close(false);
        qCInfo(lcMenu) << "Read" << items.size() << "items in" << qRound(now() - start) << "ms" << (interrupted ? "until interrupted" : "");
        if (interrupted)
            answer(true, {}, true); // Submenus may be missing
        else
            answer(!items.isEmpty(), items, true);
    });
}

void press(const TrayTarget& target, const QStringList& path, const QList<int>& index) {
    Worker::instance().post([target, path, index] {
        auto& worker = Worker::instance();
        bool pressed = false;
        if (worker.open(target)) {
            for (qsizetype i = 0; i < path.size(); ++i) {
                const auto elements = worker.items();
                const auto* const entry = findItem(elements, path[i], index.value(i));
                if (!entry || !entry->item.enabled)
                    break;
                if (i + 1 == path.size())
                    pressed = Worker::press(*entry);
                else if (!worker.expand(*entry))
                    break;
            }
        }
        worker.close(pressed);
        if (!pressed)
            qCWarning(lcMenu) << "The menu no longer has the chosen item";
    });
}

bool outOfReach(quintptr window) {
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processOf(reinterpret_cast<HWND>(window)));
    if (!process)
        return true;
    const auto level = [](HANDLE of) -> DWORD {
        HANDLE token = nullptr;
        if (!OpenProcessToken(of, TOKEN_QUERY, &token))
            return MAXDWORD;
        alignas(TOKEN_MANDATORY_LABEL) BYTE buffer[128];
        DWORD size = 0;
        DWORD result = MAXDWORD;
        if (GetTokenInformation(token, TokenIntegrityLevel, buffer, sizeof(buffer), &size)) {
            auto* const sid = reinterpret_cast<TOKEN_MANDATORY_LABEL*>(buffer)->Label.Sid;
            result = *GetSidSubAuthority(sid, static_cast<DWORD>(*GetSidSubAuthorityCount(sid) - 1));
        }
        CloseHandle(token);
        return result;
    };
    const bool above = level(process) > level(GetCurrentProcess());
    CloseHandle(process);
    return above;
}

} // namespace traymenu

TrayMenuEntry::TrayMenuEntry(QObject* parent, TrayMenuItem item, TrayMenuEntry* above)
    : QsMenuEntry(parent)
    , m_item(std::move(item))
    , m_above(above) {
    connect(this, &QsMenuEntry::triggered, this, [this] {
        if (enabled() && !hasChildren())
            press({}, {});
    });
    const auto children = m_item.children;
    m_item.children.clear();
    setItems(children);
}

qs::menu::QsMenuButtonType::Enum TrayMenuEntry::buttonType() const {
    return m_item.checkable ? qs::menu::QsMenuButtonType::CheckBox : qs::menu::QsMenuButtonType::None;
}

void TrayMenuEntry::press(QStringList path, QList<int> index) {
    if (!m_above) {
        emit pressed(path, index);
        return;
    }
    int before = 0;
    for (const auto* const other : m_above->m_children.valueList()) {
        if (other == this)
            break;
        before += !other->isSeparator() && other->text() == text();
    }
    path.prepend(m_item.text);
    index.prepend(before);
    m_above->press(path, index);
}

void TrayMenuEntry::setItem(const TrayMenuItem& item) {
    const auto old = m_item;
    const bool wasEnabled = enabled();
    m_item = item;
    m_item.children = old.children;
    if (old.text != item.text)
        emit textChanged();
    if (old.checkable != item.checkable)
        emit buttonTypeChanged();
    if (old.checked != item.checked)
        emit checkStateChanged();
    setItems(item.children);
    if (wasEnabled != enabled())
        emit enabledChanged();
}

void TrayMenuEntry::setItems(const QList<TrayMenuItem>& items) {
    if (m_item.children == items)
        return;
    const bool had = hasChildren();
    m_item.children = items;
    auto& list = m_children.valueList();
    for (qsizetype i = 0; i < items.size(); ++i) {
        if (i < list.size() && list[i]->isSeparator() == items[i].separator) {
            static_cast<TrayMenuEntry*>(list[i])->setItem(items[i]);
            continue;
        }
        while (i < list.size()) {
            auto* const old = list.last();
            m_children.removeAt(list.size() - 1);
            old->deleteLater();
        }
        m_children.insertObject(owned(new TrayMenuEntry(this, items[i], this)));
    }
    while (list.size() > items.size()) {
        auto* const old = list.last();
        m_children.removeAt(list.size() - 1);
        old->deleteLater();
    }
    if (had != hasChildren())
        emit hasChildrenChanged();
}

TrayMenu::TrayMenu(QObject* parent, std::function<TrayTarget()> target)
    : QsMenuHandle(parent)
    , m_target(std::move(target)) {
    owned(&m_root);
    // Not for every icon that the pointer passes over
    m_delay.setSingleShot(true);
    m_delay.setInterval(120);
    connect(&m_delay, &QTimer::timeout, this, [this] {
        // Late means that the pointer may have gone on without us having heard of it yet
        if (m_waiting.elapsed() > m_delay.interval() + 30)
            wait();
        else
            read();
    });
    connect(&m_root, &TrayMenuEntry::opened, this, [this] {
        m_open = true;
        // What was read just before is still right, and reading takes the focus for a moment
        if (QDateTime::currentMSecsSinceEpoch() - m_readAt > 5000)
            wait();
    });
    connect(&m_root, &TrayMenuEntry::closed, this, [this] {
        m_open = false;
        m_delay.stop();
        if (m_wanted)
            *m_wanted = false;
    });
    connect(&m_root, &TrayMenuEntry::pressed, this, [this](const QStringList& path, const QList<int>& index) {
        m_readAt = 0; // It may look different afterwards
        traymenu::press(m_target(), path, index);
    });
}

void TrayMenu::wait() {
    m_waiting.start();
    m_delay.start();
}

void TrayMenu::read() {
    if (m_reading)
        return;
    m_reading = true;
    m_wanted = std::make_shared<std::atomic_bool>(true);
    PointerHold::instance().begin();
    const auto done = [this](bool ok, const QList<TrayMenuItem>& items, bool last) {
        if (last) {
            m_reading = false;
            PointerHold::instance().end();
            if (m_open && !*m_wanted)
                wait(); // Closed and opened again meanwhile
        }
        if (!ok) {
            // Once can be bad luck, but some have no menu, or one that cannot be read
            if (++m_failures == 3 && !m_worked)
                emit failed();
            return;
        }
        if (items.isEmpty())
            return;
        m_worked = true;
        m_failures = 0;
        if (last) {
            m_readAt = QDateTime::currentMSecsSinceEpoch();
            m_root.setItems(items);
        } else if (!m_root.hasChildren()) {
            m_root.setItems(items); // Submenus follow. A menu shown before keeps them until then
        }
    };
    traymenu::read(m_target(), this, done, m_wanted);
}

} // namespace qs::service::sni
