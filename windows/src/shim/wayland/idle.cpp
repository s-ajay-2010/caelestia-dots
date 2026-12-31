#include "idle.hpp"

#include <qcoreapplication.h>
#include <qtimer.h>

#include <windows.h>

#include "power.hpp"

namespace qs::wayland {

namespace {

int s_inhibitors = 0;

/// One timer for every monitor. Windows has no event for "no input for a while".
QTimer* ticker() {
    static auto* const s_timer = [] {
        auto* const timer = new QTimer(qApp);
        timer->setInterval(1000);
        timer->start();
        return timer;
    }();
    return s_timer;
}

} // namespace

IdleMonitor::IdleMonitor(QObject* parent)
    : QObject(parent)
    , m_since(GetTickCount()) {
    connect(ticker(), &QTimer::timeout, this, &IdleMonitor::check);
    connect(caelestia::win::SessionEvents::instance(), &caelestia::win::SessionEvents::resumed, this,
        [this] { m_since = GetTickCount(); });
}

void IdleMonitor::check() {
    LASTINPUTINFO info{ .cbSize = sizeof(info), .dwTime = 0 };
    GetLastInputInfo(&info);
    // Time from before the shell started, or spent asleep, does not count
    const auto now = GetTickCount();
    const auto idleMs = std::min<DWORD>(now - info.dwTime, now - m_since);
    bool idle = m_enabled && m_timeout > 0 && idleMs >= m_timeout * 1000 && !(m_respect && s_inhibitors > 0);
    if (idle && !m_idle && m_respect) {
        // A video player or a presentation asked for the screen to stay on
        ULONG state = 0;
        constexpr int k_systemExecutionState = 16;
        using Query = LONG(WINAPI*)(int, PVOID, ULONG, PVOID, ULONG);
        static const auto s_query = reinterpret_cast<Query>(
            reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtPowerInformation")));
        if (s_query && s_query(k_systemExecutionState, nullptr, 0, &state, sizeof(state)) == 0 &&
            (state & ES_DISPLAY_REQUIRED))
            idle = false;
    }
    if (idle == m_idle)
        return;
    m_idle = idle;
    emit isIdleChanged();
}

void IdleMonitor::setEnabled(bool enabled) {
    if (enabled == m_enabled)
        return;
    m_enabled = enabled;
    m_since = GetTickCount();
    emit enabledChanged();
    check();
}

void IdleMonitor::setTimeout(qreal timeout) {
    if (timeout == m_timeout)
        return;
    m_timeout = timeout;
    emit timeoutChanged();
}

void IdleMonitor::setRespectInhibitors(bool respect) {
    if (respect == m_respect)
        return;
    m_respect = respect;
    emit respectInhibitorsChanged();
}

IdleInhibitor::~IdleInhibitor() {
    setEnabled(false);
}

void IdleInhibitor::setEnabled(bool enabled) {
    if (enabled == m_enabled)
        return;
    m_enabled = enabled;
    s_inhibitors += enabled ? 1 : -1;
    SetThreadExecutionState(
        s_inhibitors > 0 ? ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED : ES_CONTINUOUS);
    emit enabledChanged();
}

void IdleInhibitor::setWindow(QObject* window) {
    if (window == m_window)
        return;
    m_window = window;
    emit windowChanged();
}

WlSessionLock::WlSessionLock(QObject* parent)
    : QObject(parent) {
    auto* const events = caelestia::win::SessionEvents::instance();
    connect(events, &caelestia::win::SessionEvents::locked, this, [this] { apply(true); });
    connect(events, &caelestia::win::SessionEvents::unlocked, this, [this] { apply(false); });
}

void WlSessionLock::setLocked(bool locked) {
    // Only Windows can unlock
    if (locked && !m_locked)
        caelestia::win::lock();
}

void WlSessionLock::apply(bool locked) {
    if (locked == m_locked)
        return;
    m_locked = locked;
    emit lockStateChanged();
    emit secureStateChanged();
}

} // namespace qs::wayland
