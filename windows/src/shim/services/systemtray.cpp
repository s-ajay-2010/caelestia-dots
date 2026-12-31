#include "systemtray.hpp"

#include <qfileinfo.h>
#include <qhash.h>
#include <qimage.h>
#include <qloggingcategory.h>
#include <qtimer.h>

#include <windows.h>
#include <shellapi.h>

#include <atomic>
#include <optional>

#include "icons.hpp"
#include "power.hpp"
#include "reserve.hpp"
#include "trayicon.hpp"
#include "winutil.hpp"

Q_LOGGING_CATEGORY(lcTray, "caelestia.tray", QtInfoMsg)

namespace qs::service::sni {

using Qt::StringLiterals::operator""_s;

namespace {

constexpr auto k_class = L"Shell_TrayWnd";
constexpr DWORD k_signature = 0x34753423;
constexpr UINT_PTR k_keepFront = 1;
constexpr UINT_PTR k_announce = 2;
constexpr UINT_PTR k_settle = 3;
constexpr UINT k_settleTime = 4500; // ms
std::atomic<HWND> s_window = nullptr;
SystemTray* s_tray = nullptr; // Lives on the main thread

#pragma pack(push, 1)
/// NOTIFYICONDATA as shell32 sends it. Handles are 32 bits wide, also between 64-bit programs.
struct IconData {
    DWORD size;
    DWORD window;
    DWORD id;
    DWORD flags;
    DWORD message;
    DWORD icon;
    WCHAR tip[128];
    DWORD state;
    DWORD stateMask;
    WCHAR info[256];
    DWORD version;
    WCHAR infoTitle[64];
    DWORD infoFlags;
    GUID guid;
    DWORD balloonIcon;
};
struct TrayMessage {
    DWORD signature;
    DWORD message;
    IconData data;
};
#pragma pack(pop)

/// The taskbar that apps would have reached without us.
HWND realTray() {
    HWND window = nullptr;
    while ((window = FindWindowExW(nullptr, window, k_class, nullptr))) {
        if (window != s_window)
            return window;
    }
    return nullptr;
}

/// Takes everything out of the message, as the app may destroy the icon as soon as it has its answer. Nothing for
/// messages that are not about an icon the bar shows.
std::optional<SystemTray::Change> parse(const void* bytes, size_t size) {
    TrayMessage request{};
    if (size < offsetof(TrayMessage, data) + offsetof(IconData, tip))
        return {};
    memcpy(&request, bytes, std::min(size, sizeof(request)));
    if (request.signature != k_signature || (request.message != NIM_ADD && request.message != NIM_MODIFY &&
                                                request.message != NIM_DELETE && request.message != NIM_SETVERSION))
        return {};
    const auto& data = request.data;
    const auto window = static_cast<quintptr>(data.window);
    SystemTray::Change change{ .what = request.message, .flags = data.flags,
        .target = { .window = window, .uid = data.id, .message = data.message, .version = data.version } };
    if (data.flags & NIF_GUID)
        change.guid = QByteArray(reinterpret_cast<const char*>(&data.guid), sizeof(data.guid));
    const auto path = caelestia::win::processPath(window);
    change.program = QFileInfo(path).completeBaseName();
    // Windows' own icons are in the bar already, and GlazeWM is a part of the shell
    if (change.program.compare(u"explorer", Qt::CaseInsensitive) == 0 || change.program.compare(u"glazewm", Qt::CaseInsensitive) == 0)
        return {};
    if (request.message != NIM_ADD && request.message != NIM_MODIFY)
        return change;
    if (change.program.isEmpty())
        return {};
    if (data.flags & NIF_TIP)
        change.tip = QString::fromWCharArray(data.tip, static_cast<qsizetype>(wcsnlen(data.tip, 128)));
    if ((data.flags & NIF_ICON) && data.icon)
        change.icon = sharpTrayIcon(reinterpret_cast<HICON>(static_cast<quintptr>(data.icon)), path);
    change.hasIcon = data.flags & NIF_ICON;
    change.changesHidden = (data.flags & NIF_STATE) && (data.stateMask & NIS_HIDDEN);
    change.hidden = data.state & NIS_HIDDEN;
    change.outOfReach = traymenu::outOfReach(window);
    return change;
}

QHash<DWORD, quintptr> s_gone; // Programs that took their icon away, and its window. On the thread of the tray

DWORD processOf(quintptr window) {
    DWORD process = 0;
    GetWindowThreadProcessId(reinterpret_cast<HWND>(window), &process);
    return process;
}

void bringToFront() {
    // It comes back by itself afterwards
    if (caelestia::win::asksExplorer())
        return;
    // FindWindow returns the first in z-order
    SetWindowPos(s_window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

/// On a thread of its own, as Explorer can take its time and the interface would stand still meanwhile.
LRESULT CALLBACK trayProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_COPYDATA) {
        // The interface hears of it later. It can be busy for seconds, above all when it starts
        const auto* const copy = reinterpret_cast<const COPYDATASTRUCT*>(lParam);
        const auto change = copy->dwData == 1 ? parse(copy->lpData, copy->cbData) : std::nullopt;
        if (change)
            qCDebug(lcTray) << (change->what == NIM_ADD ? "Add" : change->what == NIM_DELETE ? "Delete" : change->what == NIM_MODIFY ? "Modify" : "Version")
                            << change->program << change->target.uid << "flags" << Qt::hex << change->flags << "icon" << change->icon.size();
        if (change && change->what == NIM_DELETE)
            s_gone[processOf(change->target.window)] = change->target.window;
        else if (change && change->what == NIM_ADD)
            s_gone.remove(processOf(change->target.window));
        if (change)
            QMetaObject::invokeMethod(s_tray, [change = *change] { s_tray->handle(change); }, Qt::QueuedConnection);
        // The answer to "where is the icon" and "add a taskbar" can only come from the real one.
        // A hung Explorer must not hang every app with an icon, hence the timeout
        DWORD_PTR result = 0;
        if (auto* const real = realTray())
            SendMessageTimeoutW(real, message, wParam, lParam, SMTO_ABORTIFHUNG, 2000, &result);
        // The real one can come to the front with that, and would then get what the app says next. Steam takes its
        // icon away and adds it again
        if (FindWindowW(k_class, nullptr) != window)
            bringToFront();
        return change ? TRUE : static_cast<LRESULT>(result);
    }
    if (message >= WM_USER && message < 0xC000) {
        // Programs also use the taskbar's own messages
        if (auto* const real = realTray())
            return SendMessageW(real, message, wParam, lParam);
    }
    if (message == WM_TIMER) {
        if (wParam == k_announce) {
            // Apps add their icon again when the taskbar comes back, which is how we learn of existing ones
            KillTimer(window, k_announce);
            bringToFront();
            s_gone.clear();
            SendNotifyMessageW(
                HWND_BROADCAST, RegisterWindowMessageW(L"TaskbarCreated"), caelestia::win::k_ownTaskbar, 0);
            SetTimer(window, k_settle, k_settleTime, nullptr);
        } else if (wParam == k_settle) {
            // Steam takes its icon away and adds it again up to three seconds later. If only Explorer heard of the latter,
            // ask once more
            static int s_asked = 0;
            if (s_gone.isEmpty() || ++s_asked > 4)
                KillTimer(window, k_settle);
            for (const auto icon : std::as_const(s_gone))
                SendNotifyMessageW(reinterpret_cast<HWND>(icon), RegisterWindowMessageW(L"TaskbarCreated"), 0, 0);
        } else if (FindWindowW(k_class, nullptr) != window) {
            bringToFront();
        }
        return 0;
    }
    if (message == WM_CLOSE) {
        DestroyWindow(window);
        return 0;
    }
    if (message == WM_DESTROY)
        PostQuitMessage(0);
    return DefWindowProcW(window, message, wParam, lParam);
}

void runTray() {
    if (caelestia::win::besideShell())
        return;
    WNDCLASSW type{};
    type.lpfnWndProc = trayProc;
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpszClassName = k_class;
    RegisterClassW(&type);
    s_window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, k_class, L"", WS_POPUP, 0, 0, 0, 0,
        nullptr, nullptr, type.hInstance, nullptr);
    if (!s_window) {
        qCWarning(lcTray) << "Could not create the tray window:" << GetLastError();
        return;
    }
    // Some programs look up this child to find out whether there is a tray
    CreateWindowExW(0, L"Static", L"", WS_CHILD, 0, 0, 0, 0, s_window, nullptr, type.hInstance, nullptr);
    bringToFront();
    SetTimer(s_window, k_keepFront, 250, nullptr);
    SetTimer(s_window, k_announce, 500, nullptr);
    // Explorer brings its taskbar to the front again and again, above all while the shell starts and hides it. Whatever an
    // app says in that moment would be lost, so do not wait for the timer
    if (DWORD explorer = 0; auto* const real = realTray()) {
        GetWindowThreadProcessId(real, &explorer);
        SetWinEventHook(
            EVENT_OBJECT_SHOW, EVENT_OBJECT_REORDER, nullptr,
            [](HWINEVENTHOOK, DWORD, HWND, LONG object, LONG, DWORD, DWORD) {
                if ((object == OBJID_WINDOW || object == OBJID_CLIENT) && FindWindowW(k_class, nullptr) != s_window)
                    bringToFront();
            },
            explorer, 0, WINEVENT_OUTOFCONTEXT);
    }
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0)
        DispatchMessageW(&msg);
    s_window = nullptr;
}

} // namespace

SystemTrayItem::SystemTrayItem(QObject* parent)
    : QObject(parent)
    , m_menu(this, [this] { return target; }) {
    owned(&m_menu);
    connect(&m_menu, &TrayMenu::failed, this, [this] { setHasMenu(false); });
}

void SystemTrayItem::setHasMenu(bool hasMenu) {
    if (m_hasMenu == hasMenu)
        return;
    m_hasMenu = hasMenu;
    emit hasMenuChanged();
}

void SystemTrayItem::click(bool right) const {
    DWORD pid = 0;
    GetWindowThreadProcessId(reinterpret_cast<HWND>(target.window), &pid);
    AllowSetForegroundWindow(pid);
    target.click(right);
}

void SystemTrayItem::activate() {
    click(false);
}

void SystemTrayItem::secondaryActivate() {
    // The popout has the menu already
    if (!m_hasMenu)
        click(true);
}

SystemTray::SystemTray(QObject* parent)
    : QObject(parent) {
    s_tray = this;
    m_thread = std::thread(runTray);

    auto* const timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &SystemTray::prune);
    timer->start(1000);
}

SystemTray::~SystemTray() {
    if (auto* const window = s_window.load())
        PostMessageW(window, WM_CLOSE, 0, 0);
    m_thread.join();
}

void SystemTray::prune() {
    const auto items = m_items.valueList();
    for (auto* const item : items) {
        // Crashed, or closed without removing its icon
        if (!IsWindow(reinterpret_cast<HWND>(item->target.window))) {
            m_items.removeObject(item);
            item->deleteLater();
        }
    }
}

void SystemTray::handle(const Change& change) {
    SystemTrayItem* item = nullptr;
    for (auto* const known : m_items.valueList()) {
        if (change.guid.isEmpty() ? known->target.window == change.target.window && known->target.uid == change.target.uid
                                  : known->guid == change.guid)
            item = known;
    }

    if (change.what == NIM_DELETE) {
        if (item) {
            m_items.removeObject(item);
            item->deleteLater();
        }
        return;
    }
    if (change.what == NIM_SETVERSION) {
        if (item)
            item->target.version = change.target.version;
        return;
    }

    // An icon from before we started may first show up as a change
    const bool isNew = !item;
    if (isNew) {
        const auto& name = change.program;
        item = owned(new SystemTrayItem(this));
        item->id = name;
        for (int i = 2; std::ranges::any_of(m_items.valueList(), [&](auto* other) { return other->id == item->id; }); ++i)
            item->id = u"%1-%2"_s.arg(name).arg(i);
        item->update_title(name);
        item->setHasMenu(!change.outOfReach);
    }
    item->target.window = change.target.window;
    item->target.uid = change.target.uid;
    item->guid = change.guid;
    if (change.flags & NIF_MESSAGE)
        item->target.message = change.target.message;
    if (change.flags & NIF_TIP)
        item->update_tooltipTitle(change.tip);
    if (!change.icon.isNull())
        item->update_icon(caelestia::win::storeImage(u"tray-"_s + item->id, change.icon));
    if (change.changesHidden)
        item->update_status(change.hidden ? Status::Passive : Status::Active);
    else if (isNew && item->icon().isEmpty())
        item->update_status(Status::Passive);
    else if (!item->icon().isEmpty() && change.hasIcon)
        item->update_status(Status::Active);
    if (isNew)
        m_items.insertObject(item);
}

} // namespace qs::service::sni
