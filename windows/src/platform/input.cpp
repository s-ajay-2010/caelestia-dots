#include "input.hpp"

#include <qcoreapplication.h>
#include <qthread.h>

#include <windows.h>

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;

namespace {

// Unassigned key. Sending it makes Windows think the Windows key was part of a shortcut
constexpr WORD k_dummyKey = 0xE8;
constexpr ULONG_PTR k_ownInput = 0xCAE1E57;
constexpr ULONG_PTR k_heldInput = 0xCAE1E58; // Typed before, and now on its way
constexpr UINT k_sendDummy = WM_APP;
constexpr UINT k_releaseSuper = WM_APP + 1;

void sendDummy() {
    INPUT inputs[2]{};
    for (auto& input : inputs) {
        input.type = INPUT_KEYBOARD;
        input.ki.wVk = k_dummyKey;
        input.ki.dwExtraInfo = k_ownInput;
    }
    inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, inputs, sizeof(INPUT));
}

/// Lets go of Win so that the Start menu stays closed. The unassigned key has to arrive first, which only a
/// single SendInput guarantees: the real key-up would overtake keys sent from the hook.
void releaseSuper(int vk) {
    INPUT inputs[3]{};
    for (auto& input : inputs) {
        input.type = INPUT_KEYBOARD;
        input.ki.wVk = k_dummyKey;
        input.ki.dwExtraInfo = k_ownInput;
    }
    inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[2].ki.wVk = static_cast<WORD>(vk);
    inputs[2].ki.dwFlags = KEYEVENTF_KEYUP | KEYEVENTF_EXTENDEDKEY;
    SendInput(3, inputs, sizeof(INPUT));
}

/// Has the current hook thread send keys once the hook is done. Never send them from inside a hook: Windows
/// delivers the next event during SendInput, on the same thread, so any lock held there is waited for forever
/// and the shell gets no more input.
void sendLater(UINT what, int vk = 0) {
    PostThreadMessageW(GetCurrentThreadId(), what, static_cast<WPARAM>(vk), 0);
}

bool held(int vk) {
    return GetAsyncKeyState(vk) & 0x8000;
}

LRESULT CALLBACK mouseProc(int code, WPARAM message, LPARAM param) {
    if (code == HC_ACTION) {
        const auto* const info = reinterpret_cast<const MSLLHOOKSTRUCT*>(param);
        const QPoint pos(info->pt.x, info->pt.y);
        auto* const hook = MouseHook::instance();
        switch (message) {
        case WM_MOUSEMOVE:
            hook->moved(pos);
            break;
        case WM_MOUSEWHEEL: {
            auto* const keys = KeyboardHook::instance();
            const int key = static_cast<short>(HIWORD(info->mouseData)) > 0 ? KeyboardHook::k_wheelUp : KeyboardHook::k_wheelDown;
            if ((held(VK_LWIN) || held(VK_RWIN)) && keys->key(key, true)) {
                keys->key(key, false);
                return 1;
            }
            break;
        }
        case WM_LBUTTONDOWN:
        case WM_RBUTTONDOWN:
            if (hook->takePick(pos, true) || hook->drag(pos, true, message == WM_RBUTTONDOWN))
                return 1;
            hook->button(pos, true);
            break;
        case WM_MBUTTONDOWN:
        case WM_XBUTTONDOWN:
            hook->button(pos, true);
            break;
        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
            if (hook->takePick(pos, false) || hook->drag(pos, false, false))
                return 1;
            hook->button(pos, false);
            break;
        case WM_MBUTTONUP:
        case WM_XBUTTONUP:
            hook->button(pos, false);
            break;
        default:
            break;
        }
    }
    return CallNextHookEx(nullptr, code, message, param);
}

LRESULT CALLBACK keyboardProc(int code, WPARAM message, LPARAM param) {
    if (code == HC_ACTION) {
        const auto* const info = reinterpret_cast<const KBDLLHOOKSTRUCT*>(param);
        const bool down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
        const int vk = static_cast<int>(info->vkCode);
        auto* const hook = KeyboardHook::instance();
        if (info->dwExtraInfo != k_ownInput && info->dwExtraInfo != k_heldInput &&
            hook->holdBack(vk, static_cast<int>(info->scanCode), info->flags & LLKHF_EXTENDED, down))
            return 1;
        if (info->dwExtraInfo != k_ownInput && hook->key(vk, down))
            return 1;
    }
    return CallNextHookEx(nullptr, code, message, param);
}

// Hooks live on their own thread, so a busy interface never slows the whole system's input
void runHook(int type, HOOKPROC proc) {
    auto* const thread = QThread::create([type, proc] {
        auto* const hook = SetWindowsHookExW(type, proc, GetModuleHandleW(nullptr), 0);
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            if (msg.message == k_sendDummy)
                sendDummy();
            else if (msg.message == k_releaseSuper)
                releaseSuper(static_cast<int>(msg.wParam));
            DispatchMessageW(&msg);
        }
        UnhookWindowsHookEx(hook);
    });
    thread->start(QThread::TimeCriticalPriority);
}

} // namespace

void takeForeground(quintptr handle) {
    auto* const window = reinterpret_cast<HWND>(handle);
    if (GetForegroundWindow() == window)
        return;
    sendDummy();
    if (SetForegroundWindow(window))
        return;
    const auto other = GetWindowThreadProcessId(GetForegroundWindow(), nullptr);
    const auto self = GetCurrentThreadId();
    AttachThreadInput(self, other, TRUE);
    SetForegroundWindow(window);
    AttachThreadInput(self, other, FALSE);
}

bool allowForeground() {
    return AllowSetForegroundWindow(ASFW_ANY) != FALSE;
}

void claimInput() {
    sendDummy();
}

void sendKeys(const QString& keys) {
    const auto binding = KeyboardHook::parse(keys);
    QList<INPUT> inputs;
    const auto add = [&](int vk, bool up) {
        INPUT input{};
        input.type = INPUT_KEYBOARD;
        input.ki.wVk = static_cast<WORD>(vk);
        input.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
        input.ki.dwExtraInfo = k_ownInput;
        inputs << input;
    };
    const std::pair<int, int> modifiers[] = { { MOD_WIN, VK_LWIN }, { MOD_CONTROL, VK_CONTROL }, { MOD_ALT, VK_MENU },
        { MOD_SHIFT, VK_SHIFT } };
    QList<int> pressed;
    add(k_dummyKey, false); // Letting go of Win or Alt alone would open a menu
    add(k_dummyKey, true);
    for (const auto& [flag, vk] : modifiers) {
        const bool wanted = binding.modifiers & flag;
        const bool down = held(vk) || (vk == VK_LWIN && held(VK_RWIN));
        if (down && !wanted)
            add(vk, true);
        if (!down && wanted) {
            add(vk, false);
            pressed << vk;
        }
    }
    if (binding.modifiers & MOD_WIN)
        KeyboardHook::instance()->passOn();
    add(binding.key, false);
    add(binding.key, true);
    for (const int vk : std::as_const(pressed))
        add(vk, true);
    SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
}

MouseHook* MouseHook::instance() {
    static auto* const s_instance = new MouseHook;
    return s_instance;
}

MouseHook::MouseHook() {
    runHook(WH_MOUSE_LL, mouseProc);
}

void MouseHook::set(const QWindow* window, const QRegion& region) {
    POINT pos{};
    GetCursorPos(&pos);
    const QMutexLocker lock(&m_mutex);
    m_entries[window].region = region;
    evaluate({ pos.x, pos.y });
}

void MouseHook::remove(const QWindow* window) {
    const QMutexLocker lock(&m_mutex);
    m_entries.remove(window);
}

bool MouseHook::over(const QWindow* window) const {
    const QMutexLocker lock(&m_mutex);
    const auto entry = m_entries.constFind(window);
    return entry != m_entries.cend() && entry->inside;
}

bool MouseHook::takes(const QWindow* window, QPoint pos) const {
    const QMutexLocker lock(&m_mutex);
    const auto entry = m_entries.constFind(window);
    return entry == m_entries.cend() || entry->region.contains(pos);
}

bool MouseHook::takePick(QPoint pos, bool down) {
    if (down) {
        m_pickDown = m_picking.exchange(false);
        if (m_pickDown)
            QMetaObject::invokeMethod(this, [this, pos] { emit picked(pos); }, Qt::QueuedConnection);
        return m_pickDown;
    }
    return std::exchange(m_pickDown, false);
}

bool MouseHook::drag(QPoint pos, bool down, bool resize) {
    if (down) {
        if (m_dragging || !(held(VK_LWIN) || held(VK_RWIN)) || !KeyboardHook::instance()->enabled())
            return m_dragging;
        KeyboardHook::instance()->key(k_dummyKey, true); // No longer a lone tap of Win
        sendLater(k_sendDummy);
        m_dragging = true;
        QMetaObject::invokeMethod(this, [this, pos, resize] { emit dragStarted(pos, resize); }, Qt::QueuedConnection);
        return true;
    }
    if (!m_dragging)
        return false;
    m_dragging = false;
    QMetaObject::invokeMethod(this, [this] { emit dragEnded(); }, Qt::QueuedConnection);
    return true;
}

void MouseHook::moved(QPoint pos) {
    if (m_dragging) {
        m_dragPos = pos;
        if (!m_movePending.exchange(true)) {
            QMetaObject::invokeMethod(
                this,
                [this] {
                    m_movePending = false;
                    emit dragMoved(m_dragPos);
                },
                Qt::QueuedConnection);
        }
    }
    const QMutexLocker lock(&m_mutex);
    evaluate(pos);
}

void MouseHook::button(QPoint pos, bool down) {
    const QMutexLocker lock(&m_mutex);
    if (down) {
        // The state must be right for this very click
        if (m_buttons == 0)
            evaluate(pos);
        ++m_buttons;
        QMetaObject::invokeMethod(this, [this, pos] { emit pressed(pos); }, Qt::QueuedConnection);
    } else {
        m_buttons = std::max(0, m_buttons - 1);
        evaluate(pos);
    }
}

void MouseHook::evaluate(QPoint pos) {
    if (m_buttons > 0) {
        // A drag stays with the window it started in. Checked against the real state
        // since a release can go missing, for example on the secure desktop
        if (held(VK_LBUTTON) || held(VK_RBUTTON) || held(VK_MBUTTON) || held(VK_XBUTTON1) || held(VK_XBUTTON2))
            return;
        m_buttons = 0;
    }
    for (auto it = m_entries.begin(); it != m_entries.end(); ++it) {
        const bool inside = it->region.contains(pos);
        if (inside == it->inside)
            continue;
        it->inside = inside;
        QMetaObject::invokeMethod(
            this, [this, window = it.key(), inside] { emit hoverChanged(window, inside); }, Qt::QueuedConnection);
    }
}

KeyboardHook* KeyboardHook::instance() {
    static auto* const s_instance = new KeyboardHook;
    return s_instance;
}

KeyboardHook::Binding KeyboardHook::parse(const QString& keys) {
    static const QHash<QString, int> k_keys{
        { u"left"_s, VK_LEFT },
        { u"right"_s, VK_RIGHT },
        { u"up"_s, VK_UP },
        { u"down"_s, VK_DOWN },
        { u"enter"_s, VK_RETURN },
        { u"return"_s, VK_RETURN },
        { u"tab"_s, VK_TAB },
        { u"space"_s, VK_SPACE },
        { u"escape"_s, VK_ESCAPE },
        { u"backspace"_s, VK_BACK },
        { u"delete"_s, VK_DELETE },
        { u"insert"_s, VK_INSERT },
        { u"home"_s, VK_HOME },
        { u"end"_s, VK_END },
        { u"pageup"_s, VK_PRIOR },
        { u"pagedown"_s, VK_NEXT },
        { u"print"_s, VK_SNAPSHOT },
        { u"minus"_s, VK_OEM_MINUS },
        { u"equal"_s, VK_OEM_PLUS },
        { u"comma"_s, VK_OEM_COMMA },
        { u"period"_s, VK_OEM_PERIOD },
        { u"slash"_s, VK_OEM_2 },
        { u"semicolon"_s, VK_OEM_1 },
        { u"backtick"_s, VK_OEM_3 },
        { u"bracketleft"_s, VK_OEM_4 },
        { u"backslash"_s, VK_OEM_5 },
        { u"bracketright"_s, VK_OEM_6 },
        { u"apostrophe"_s, VK_OEM_7 },
        { u"mediaplay"_s, VK_MEDIA_PLAY_PAUSE },
        { u"medianext"_s, VK_MEDIA_NEXT_TRACK },
        { u"mediaprev"_s, VK_MEDIA_PREV_TRACK },
        { u"mediastop"_s, VK_MEDIA_STOP },
        { u"wheelup"_s, k_wheelUp },
        { u"wheeldown"_s, k_wheelDown },
        { u"volumeup"_s, VK_VOLUME_UP },
        { u"volumedown"_s, VK_VOLUME_DOWN },
        { u"volumemute"_s, VK_VOLUME_MUTE },
    };
    Binding binding;
    const auto parts = keys.toLower().split(u'+', Qt::SkipEmptyParts);
    for (const auto& raw : parts) {
        const auto part = raw.trimmed();
        if (part == u"win" || part == u"super")
            binding.modifiers |= MOD_WIN;
        else if (part == u"ctrl")
            binding.modifiers |= MOD_CONTROL;
        else if (part == u"alt")
            binding.modifiers |= MOD_ALT;
        else if (part == u"shift")
            binding.modifiers |= MOD_SHIFT;
        else if (part.size() == 1 && part[0].isLetterOrNumber())
            binding.key = part[0].toUpper().unicode();
        else if (part.startsWith(u'f') && part.sliced(1).toInt() > 0)
            binding.key = VK_F1 + part.sliced(1).toInt() - 1;
        else
            binding.key = k_keys.value(part);
    }
    return binding;
}

void KeyboardHook::start() {
    if (m_started)
        return;
    m_started = true;
    runHook(WH_KEYBOARD_LL, keyboardProc);
}

void KeyboardHook::setBindings(const QList<Binding>& bindings) {
    {
        const QMutexLocker lock(&m_mutex);
        m_bindings = bindings;
    }
    start();
}

void KeyboardHook::setEnabled(bool enabled) {
    const QMutexLocker lock(&m_mutex);
    m_enabled = enabled;
}

bool KeyboardHook::enabled() const {
    const QMutexLocker lock(&m_mutex);
    return m_enabled && m_started;
}

void KeyboardHook::holdKeys(bool hold) {
    if (hold) {
        const QMutexLocker lock(&m_holdMutex);
        m_holdUntil = GetTickCount64() + 5000;
        return;
    }
    while (true) {
        QList<Key> keys;
        {
            const QMutexLocker lock(&m_holdMutex);
            keys = std::exchange(m_heldBack, {});
            if (keys.isEmpty()) {
                m_holdUntil = 0;
                return;
            }
        }
        // Without the lock, as each one passes through the hook
        for (const auto& key : std::as_const(keys)) {
            INPUT input{};
            input.type = INPUT_KEYBOARD;
            input.ki.wVk = static_cast<WORD>(key.vk);
            input.ki.wScan = static_cast<WORD>(key.scan);
            input.ki.dwFlags = (key.down ? 0 : KEYEVENTF_KEYUP) | (key.extended ? KEYEVENTF_EXTENDEDKEY : 0);
            input.ki.dwExtraInfo = k_heldInput;
            SendInput(1, &input, sizeof(INPUT));
        }
    }
}

bool KeyboardHook::holdsKeys() const {
    const QMutexLocker lock(&m_holdMutex);
    return !m_heldBack.isEmpty();
}

bool KeyboardHook::holdBack(int vk, int scan, bool extended, bool down) {
    const QMutexLocker lock(&m_holdMutex);
    if (GetTickCount64() >= m_holdUntil || vk == k_dummyKey)
        return false;
    m_heldBack << Key{ vk, scan, extended, down };
    return true;
}

bool KeyboardHook::key(int vk, bool down) {
    const QMutexLocker lock(&m_mutex);

    if (vk == VK_CAPITAL || vk == VK_NUMLOCK) {
        if (!down)
            QMetaObject::invokeMethod(this, [this] { emit lockKeys(); }, Qt::QueuedConnection);
        return false;
    }

    const bool isSuper = vk == VK_LWIN || vk == VK_RWIN;
    if (isSuper) {
        if (down) {
            if (!held(vk)) {
                m_superAlone = m_enabled;
                m_passedOn = false;
            }
            // Rules out the Start menu well before the key is let go. By then this hook may be too slow, and
            // Windows would handle the key without it
            if (m_enabled)
                sendLater(k_sendDummy);
        } else if (m_superAlone) {
            m_superAlone = false;
            sendLater(k_releaseSuper, vk);
            QMetaObject::invokeMethod(this, [this] { emit superTapped(); }, Qt::QueuedConnection);
            return true;
        } else if (m_passedOn) {
            // No unassigned key now: Windows' clipboard and emoji panels take it for typing, and close
            return false;
        } else if (m_enabled) {
            // After a shortcut the unassigned key may still be on its way
            sendLater(k_releaseSuper, vk);
            return true;
        }
        return false;
    }

    if (!down) {
        const auto actions = m_held.take(vk);
        if (actions.isEmpty())
            return false;
        QMetaObject::invokeMethod(this, [this, actions] { emit released(actions); }, Qt::QueuedConnection);
        return true;
    }

    const bool modifier = (vk >= VK_LSHIFT && vk <= VK_RMENU) || vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU;
    if (vk == k_dummyKey)
        m_superAlone = false;
    if (modifier || vk == k_dummyKey)
        return false;

    int modifiers = 0;
    if (held(VK_LWIN) || held(VK_RWIN))
        modifiers |= MOD_WIN;
    if (held(VK_CONTROL))
        modifiers |= MOD_CONTROL;
    if (held(VK_MENU))
        modifiers |= MOD_ALT;
    if (held(VK_SHIFT))
        modifiers |= MOD_SHIFT;
    m_superAlone = false;
    if (!m_enabled)
        return false;

    for (const auto& binding : std::as_const(m_bindings)) {
        if (binding.key != vk || binding.modifiers != modifiers)
            continue;
        const bool repeated = m_held.contains(vk);
        m_held.insert(vk, binding.actions);
        if (!repeated && (modifiers & MOD_WIN))
            sendLater(k_sendDummy); // Windows never sees the key, so it would take Win for a lone tap
        if (!repeated || binding.repeat) {
            QMetaObject::invokeMethod(
                this, [this, actions = binding.actions] { emit triggered(actions); }, Qt::QueuedConnection);
        }
        return true;
    }
    if (modifiers & MOD_WIN)
        m_passedOn = true;
    return false;
}

} // namespace caelestia::win
