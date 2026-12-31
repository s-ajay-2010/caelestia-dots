#include "power.hpp"

#include <qcoreapplication.h>
#include <qloggingcategory.h>

#include <windows.h>
#include <powrprof.h>
#include <wtsapi32.h>

namespace caelestia::win {

namespace {

Q_LOGGING_CATEGORY(lcPower, "caelestia.win.power", QtInfoMsg)

UINT s_taskbarCreated = 0;
bool s_allowed = true;

LRESULT CALLBACK handle(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    auto* const events = SessionEvents::instance();
    switch (message) {
    case WM_POWERBROADCAST:
        if (wparam == PBT_APMSUSPEND)
            emit events->aboutToSleep();
        else if (wparam == PBT_APMRESUMEAUTOMATIC)
            emit events->resumed();
        else if (wparam == PBT_APMPOWERSTATUSCHANGE || wparam == PBT_POWERSETTINGCHANGE)
            emit events->powerChanged();
        return TRUE;
    case WM_WTSSESSION_CHANGE:
        if (wparam == WTS_SESSION_LOCK)
            emit events->locked();
        else if (wparam == WTS_SESSION_UNLOCK)
            emit events->unlocked();
        return 0;
    case WM_DISPLAYCHANGE:
        emit events->displayChanged();
        return 0;
    default:
        if (message == s_taskbarCreated && s_taskbarCreated && wparam != k_ownTaskbar)
            emit events->taskbarCreated();
        return DefWindowProcW(window, message, wparam, lparam);
    }
}

bool enableShutdown() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &token))
        return false;
    TOKEN_PRIVILEGES privileges{};
    privileges.PrivilegeCount = 1;
    privileges.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    LookupPrivilegeValueW(nullptr, SE_SHUTDOWN_NAME, &privileges.Privileges[0].Luid);
    const bool ok = AdjustTokenPrivileges(token, FALSE, &privileges, 0, nullptr, nullptr) && GetLastError() == 0;
    CloseHandle(token);
    return ok;
}

} // namespace

SessionEvents* SessionEvents::instance() {
    static auto* const s_instance = new SessionEvents;
    return s_instance;
}

SessionEvents::SessionEvents()
    : QObject(qApp) {
    s_taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW cls{};
    cls.lpfnWndProc = DefWindowProcW;
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpszClassName = L"CaelestiaEvents";
    RegisterClassW(&cls);
    // A real hidden window: message-only ones get no broadcasts
    HWND window = CreateWindowExW(
        WS_EX_TOOLWINDOW, cls.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, cls.hInstance, nullptr);
    SetWindowLongPtrW(window, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(handle));
    WTSRegisterSessionNotification(window, NOTIFY_FOR_THIS_SESSION);
    RegisterPowerSettingNotification(window, &GUID_BATTERY_PERCENTAGE_REMAINING, DEVICE_NOTIFY_WINDOW_HANDLE);
    RegisterPowerSettingNotification(window, &GUID_ACDC_POWER_SOURCE, DEVICE_NOTIFY_WINDOW_HANDLE);
}

void setPowerActions(bool allowed) {
    s_allowed = allowed;
}

bool powerActionAllowed(const char* what) {
    if (!s_allowed)
        qCInfo(lcPower) << "Test run, so not doing:" << what;
    return s_allowed;
}

void logOff() {
    if (!powerActionAllowed("log off"))
        return;
    ExitWindowsEx(EWX_LOGOFF, SHTDN_REASON_FLAG_PLANNED);
}

void lock() {
    if (!powerActionAllowed("lock"))
        return;
    LockWorkStation();
}

void suspend(bool hibernate) {
    if (!powerActionAllowed(hibernate ? "hibernate" : "sleep"))
        return;
    enableShutdown();
    if (!SetSuspendState(hibernate, FALSE, FALSE))
        qCWarning(lcPower) << "Unable to" << (hibernate ? "hibernate:" : "sleep:") << GetLastError();
}

bool canHibernate() {
    return IsPwrHibernateAllowed();
}

void shutDown(bool restart) {
    if (!powerActionAllowed(restart ? "restart" : "shut down"))
        return;
    if (!enableShutdown() ||
        !ExitWindowsEx(restart ? EWX_REBOOT : EWX_POWEROFF, SHTDN_REASON_MAJOR_OTHER | SHTDN_REASON_FLAG_PLANNED))
        qCWarning(lcPower) << "Unable to" << (restart ? "restart:" : "shut down:") << GetLastError();
}

} // namespace caelestia::win
