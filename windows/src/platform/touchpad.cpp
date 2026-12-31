#include "touchpad.hpp"

#include <algorithm>
#include <cmath>
#include <memory>

#include <qdeadlinetimer.h>
#include <qdir.h>
#include <qfile.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qloggingcategory.h>
#include <qset.h>
#include <qthread.h>

#include <windows.h>
#include <servprov.h>
extern "C" {
#include <hidsdi.h>
}

Q_LOGGING_CATEGORY(lcTouchpad, "caelestia.touchpad", QtInfoMsg)

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;

namespace {

constexpr double k_lock = 2.5;     // mm until the direction is clear
constexpr double k_settle = 40;    // ms for all fingers to arrive
constexpr double k_lost = 120;     // ms without a report. Touchpads send more than 60 a second
constexpr double k_speedTime = 60; // ms to take the speed from
constexpr USAGE k_digitizer = 0x0D;
constexpr USAGE k_touchpad = 0x05;
constexpr USAGE k_tip = 0x42;
constexpr USAGE k_confidence = 0x47;
constexpr USAGE k_contactId = 0x51;
constexpr USAGE k_contactCount = 0x54;
constexpr USAGE k_genericDesktop = 0x01;
constexpr USAGE k_x = 0x30;
constexpr USAGE k_y = 0x31;
constexpr auto k_class = L"CaelestiaTouchpad";
constexpr ULONG_PTR k_testFrame = 0xCAE1; // tools/swipe.ps1 stands in for fingers

double now() {
    return static_cast<double>(QDeadlineTimer::current().deadlineNSecs()) / 1e6;
}

} // namespace

void SwipeFinder::frame(double time, const QList<Finger>& fingers) {
    if (m_count > 0 && time - m_lastTime > k_lost)
        timeout(time);
    QPointF step;
    int same = 0;
    QHash<int, QPointF> positions;
    for (const auto& finger : fingers) {
        positions.insert(finger.id, finger.pos);
        if (const auto it = m_last.constFind(finger.id); it != m_last.cend()) {
            step += finger.pos - *it;
            ++same;
        }
    }
    const int count = static_cast<int>(positions.size());
    m_last = positions;
    m_lastTime = time;

    if (count != m_count) {
        if (count < m_count && m_state == State::Swiping)
            finish(time);
        if (count == 0)
            m_state = State::Waiting;
        else if (count < m_count)
            m_state = State::Ignored; // Until all are up, so that lifting them one by one is no swipe
        m_count = count;
        if (m_state != State::Swiping) {
            m_way = {};
            m_countSince = time;
        }
        return;
    }
    if (same == 0 || m_state == State::Ignored)
        return;
    m_way += step / same;

    if (m_state == State::Waiting) {
        const bool horizontal = std::abs(m_way.x()) > std::abs(m_way.y());
        const double length = std::max(std::abs(m_way.x()), std::abs(m_way.y()));
        if (count < 3 || length < k_lock || time - m_countSince < k_settle)
            return;
        m_horizontal = horizontal;
        if (!began || !began(count, horizontal)) {
            m_state = State::Ignored;
            return;
        }
        m_state = State::Swiping;
        // From here on, or it would start with a jump
        m_way = {};
        m_steps.clear();
    }
    const double way = m_horizontal ? m_way.x() : m_way.y();
    m_steps << Step{ time, way };
    while (m_steps.size() > 2 && time - m_steps.first().time > k_speedTime)
        m_steps.removeFirst();
    if (moved)
        moved(way);
}

void SwipeFinder::timeout(double time) {
    if (m_state == State::Swiping)
        finish(time);
    m_state = State::Waiting;
    m_last.clear();
    m_count = 0;
}

void SwipeFinder::finish(double time) {
    double speed = 0;
    if (m_steps.size() > 1) {
        // Fingers that rest before they lift count as slow
        const double span = std::max(time, m_steps.last().time) - m_steps.first().time;
        speed = (m_steps.last().way - m_steps.first().way) / std::max(span, 1.0) * 1000;
    }
    m_state = State::Ignored;
    if (ended)
        ended(speed);
}

/// Explorer's service for the touchpad settings. The Settings app tells it about each change; Explorer does not look at the
/// registry again otherwise, whatever is broadcast. Not documented, found in SettingsHandlers_nt.dll.
/// Must not move into the unnamed namespace: GCC would see that nothing here implements it and drop the calls.
struct TouchpadSettings : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE changed(DWORD setting) = 0;
    virtual HRESULT STDMETHODCALLTYPE reserved(DWORD setting, DWORD value) = 0;
    virtual HRESULT STDMETHODCALLTYPE value(DWORD setting, DWORD* result) = 0;
};

namespace {

/// What one touchpad's reports look like
struct Pad {
    QByteArray data;
    struct Slot {
        USHORT collection;
        double scaleX; // mm per unit
        double scaleY;
    };
    QList<Slot> places;
    // A frame can come in several reports
    QList<SwipeFinder::Finger> fingers;
    int left = 0;

    [[nodiscard]] PHIDP_PREPARSED_DATA parsed() const {
        return reinterpret_cast<PHIDP_PREPARSED_DATA>(const_cast<char*>(data.constData()));
    }
};

double millimetres(const HIDP_VALUE_CAPS& caps, double fallback) {
    const double units = caps.LogicalMax - caps.LogicalMin;
    if (units <= 0)
        return 0;
    // Lengths in units of 10^exponent cm (0x11) or inches (0x13). The exponent is a signed half byte
    const int exponent = static_cast<int>(caps.UnitsExp & 0xF) - ((caps.UnitsExp & 0x8) ? 16 : 0);
    const double unit = caps.Units == 0x11 ? 10 : caps.Units == 0x13 ? 25.4 : 0;
    const double length = (caps.PhysicalMax - caps.PhysicalMin) * unit * std::pow(10, exponent);
    return (length > 20 && length < 400 ? length : fallback) / units;
}

std::shared_ptr<Pad> describe(HANDLE device) {
    auto pad = std::make_shared<Pad>();
    UINT size = 0;
    GetRawInputDeviceInfoW(device, RIDI_PREPARSEDDATA, nullptr, &size);
    pad->data.resize(size);
    HIDP_CAPS caps{};
    if (size == 0 || GetRawInputDeviceInfoW(device, RIDI_PREPARSEDDATA, pad->data.data(), &size) == UINT(-1) ||
        HidP_GetCaps(pad->parsed(), &caps) != HIDP_STATUS_SUCCESS)
        return pad;
    USHORT count = caps.NumberInputValueCaps;
    QList<HIDP_VALUE_CAPS> values(count);
    HidP_GetValueCaps(HidP_Input, values.data(), &count, pad->parsed());
    values.resize(count);
    const auto find = [&](USHORT collection, USAGE usage) -> const HIDP_VALUE_CAPS* {
        for (const auto& value : std::as_const(values)) {
            if (value.LinkCollection == collection && value.UsagePage == k_genericDesktop && value.NotRange.Usage == usage)
                return &value;
        }
        return nullptr;
    };
    for (const auto& value : std::as_const(values)) {
        if (value.UsagePage != k_digitizer || value.NotRange.Usage != k_contactId)
            continue;
        const auto* const x = find(value.LinkCollection, k_x);
        const auto* const y = find(value.LinkCollection, k_y);
        if (x && y)
            pad->places << Pad::Slot{ value.LinkCollection, millimetres(*x, 105), millimetres(*y, 65) };
    }
    qCInfo(lcTouchpad) << "Touchpad for up to" << pad->places.size() << "fingers";
    return pad;
}

/// Lives on its own thread
class Reader {
public:
    explicit Reader(const Touchpad::Listener& listener) {
        m_finder.began = listener.began;
        m_finder.moved = listener.moved;
        m_finder.ended = listener.ended;
    }

    void run() {
        WNDCLASSW type{};
        type.lpfnWndProc = proc;
        type.hInstance = GetModuleHandleW(nullptr);
        type.lpszClassName = k_class;
        RegisterClassW(&type);
        auto* const window =
            CreateWindowExW(0, k_class, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, type.hInstance, nullptr);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
        const RAWINPUTDEVICE device{ k_digitizer, k_touchpad, RIDEV_INPUTSINK, window };
        if (!RegisterRawInputDevices(&device, 1, sizeof(device)))
            qCWarning(lcTouchpad) << "Swipes do not work:" << GetLastError();
        MSG msg;
        while (GetMessageW(&msg, nullptr, 0, 0) > 0)
            DispatchMessageW(&msg);
    }

private:
    static LRESULT CALLBACK proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
        if (auto* const self = reinterpret_cast<Reader*>(GetWindowLongPtrW(window, GWLP_USERDATA))) {
            if (message == WM_INPUT) {
                self->input(reinterpret_cast<HRAWINPUT>(lParam));
                SetTimer(window, 1, static_cast<UINT>(k_lost), nullptr);
            } else if (message == WM_TIMER) {
                KillTimer(window, 1);
                self->m_finder.timeout(now());
            } else if (message == WM_COPYDATA) {
                const auto* const copy = reinterpret_cast<const COPYDATASTRUCT*>(lParam);
                if (copy->dwData == k_testFrame)
                    self->test(static_cast<const float*>(copy->lpData), copy->cbData / sizeof(float) / 3);
                SetTimer(window, 1, static_cast<UINT>(k_lost), nullptr);
                return TRUE;
            }
        }
        return DefWindowProcW(window, message, wParam, lParam);
    }

    void test(const float* values, size_t count) {
        QList<SwipeFinder::Finger> fingers;
        for (size_t i = 0; i < std::min<size_t>(count, 10); ++i)
            fingers << SwipeFinder::Finger{ static_cast<int>(values[i * 3]), { values[i * 3 + 1], values[i * 3 + 2] } };
        m_finder.frame(now(), fingers);
    }

    void input(HRAWINPUT handle) {
        UINT size = 0;
        GetRawInputData(handle, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER));
        m_buffer.resize(size);
        if (size == 0 || GetRawInputData(handle, RID_INPUT, m_buffer.data(), &size, sizeof(RAWINPUTHEADER)) != size)
            return;
        auto* const raw = reinterpret_cast<RAWINPUT*>(m_buffer.data());
        if (raw->header.dwType != RIM_TYPEHID)
            return;
        auto& pad = m_pads[raw->header.hDevice];
        if (!pad)
            pad = describe(raw->header.hDevice);
        const auto length = raw->data.hid.dwSizeHid;
        for (DWORD i = 0; i < raw->data.hid.dwCount; ++i)
            report(*pad, reinterpret_cast<PCHAR>(raw->data.hid.bRawData) + i * length, length);
    }

    void report(Pad& pad, PCHAR data, ULONG length) {
        const auto value = [&](USAGE page, USHORT collection, USAGE usage) {
            ULONG result = 0;
            HidP_GetUsageValue(HidP_Input, page, collection, usage, &result, pad.parsed(), data, length);
            return result;
        };
        // Only the first report of a frame has the number of fingers
        if (const auto count = value(k_digitizer, 0, k_contactCount); count > 0) {
            pad.left = static_cast<int>(count);
            pad.fingers.clear();
        }
        for (const auto& place : std::as_const(pad.places)) {
            if (pad.left <= 0)
                break;
            --pad.left;
            USAGE usages[16];
            ULONG count = std::size(usages);
            if (HidP_GetUsages(HidP_Input, k_digitizer, place.collection, usages, &count, pad.parsed(), data, length) !=
                HIDP_STATUS_SUCCESS)
                continue;
            const auto has = [&](USAGE usage) { return std::find(usages, usages + count, usage) != usages + count; };
            // No confidence means a palm
            if (has(k_tip) && has(k_confidence))
                pad.fingers << SwipeFinder::Finger{ static_cast<int>(value(k_digitizer, place.collection, k_contactId)),
                    { value(k_genericDesktop, place.collection, k_x) * place.scaleX,
                        value(k_genericDesktop, place.collection, k_y) * place.scaleY } };
        }
        if (pad.left == 0)
            m_finder.frame(now(), pad.fingers);
    }

    SwipeFinder m_finder;
    QByteArray m_buffer;
    QHash<HANDLE, std::shared_ptr<Pad>> m_pads;
};

constexpr auto k_settings = L"Software\\Microsoft\\Windows\\CurrentVersion\\PrecisionTouchPad";
constexpr const wchar_t* k_swipes[] = { L"ThreeFingerSlideEnabled", L"FourFingerSlideEnabled" };

QString stateFile() {
    return qEnvironmentVariable("XDG_STATE_HOME", QDir::homePath() + u"/.local/state"_s) + u"/caelestia/touchpad-state"_s;
}

constexpr CLSID k_immersiveShell{ 0xC2F03A33, 0x21F5, 0x47FA, { 0xB4, 0xBB, 0x15, 0x63, 0x62, 0xA2, 0xF2, 0x39 } };
constexpr GUID k_settingsService{ 0x53660488, 0x8855, 0x460B, { 0xA9, 0xAB, 0x5C, 0xFC, 0x6B, 0x50, 0x12, 0xCA } };
constexpr IID k_settingsInterface{ 0x4214F6FA, 0xEB36, 0x4E2F, { 0x9C, 0xA2, 0x23, 0xFD, 0xC1, 0x83, 0x2D, 0xF7 } };
constexpr DWORD k_threeFingerSlide = 0x11;
constexpr DWORD k_fourFingerSlide = 0x12;

bool tellExplorer() {
    IServiceProvider* shell = nullptr;
    if (FAILED(CoCreateInstance(k_immersiveShell, nullptr, CLSCTX_LOCAL_SERVER, IID_IServiceProvider,
            reinterpret_cast<void**>(&shell))))
        return false;
    TouchpadSettings* settings = nullptr;
    bool told = false;
    if (SUCCEEDED(shell->QueryService(k_settingsService, k_settingsInterface, reinterpret_cast<void**>(&settings)))) {
        told = SUCCEEDED(settings->changed(k_threeFingerSlide)) && SUCCEEDED(settings->changed(k_fourFingerSlide));
        DWORD three = 0;
        DWORD four = 0;
        if (told && SUCCEEDED(settings->value(k_threeFingerSlide, &three)) &&
            SUCCEEDED(settings->value(k_fourFingerSlide, &four)))
            qCInfo(lcTouchpad) << "Windows' own swipes are now" << three << four;
        settings->Release();
    }
    shell->Release();
    return told;
}

/// Makes Explorer read the settings again. It can be slow, and is not there yet right after signing in, so this happens on
/// a thread of its own.
QThread* announce(int patience) {
    auto* const thread = QThread::create([patience] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        const QDeadlineTimer deadline(patience);
        bool told = tellExplorer();
        while (!told && !deadline.hasExpired()) {
            Sleep(500);
            told = tellExplorer();
        }
        if (!told)
            qCWarning(lcTouchpad) << "Explorer did not take the settings, so its swipes change after the next sign-in";
        CoUninitialize();
    });
    thread->start();
    return thread;
}

} // namespace

void Touchpad::listen(const Listener& listener) {
    auto* const thread = QThread::create([listener] { Reader(listener).run(); });
    thread->start(QThread::TimeCriticalPriority);
}

void disableWindowsSwipes() {
    QJsonObject before;
    for (const auto* const name : k_swipes) {
        DWORD value = 0;
        DWORD size = sizeof(value);
        // null when Windows uses its default
        before[QString::fromWCharArray(name)] =
            RegGetValueW(HKEY_CURRENT_USER, k_settings, name, RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS
                ? QJsonValue(static_cast<qint64>(value))
                : QJsonValue();
    }
    // One from before a crash has the real settings
    if (!QFile::exists(stateFile())) {
        QFile file(stateFile());
        if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(before).toJson()) < 0) {
            qCWarning(lcTouchpad) << "Windows keeps its swipes, as" << file.fileName() << "can't be written";
            return;
        }
    }
    const DWORD off = 0;
    for (const auto* const name : k_swipes)
        RegSetKeyValueW(HKEY_CURRENT_USER, k_settings, name, REG_DWORD, &off, sizeof(off));
    auto* const thread = announce(60000);
    QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
}

void restoreWindowsSwipes() {
    QFile file(stateFile());
    if (!file.open(QIODevice::ReadOnly))
        return;
    const auto before = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    for (const auto* const name : k_swipes) {
        const auto value = before[QString::fromWCharArray(name)];
        const auto number = static_cast<DWORD>(value.toInteger());
        if (value.isDouble())
            RegSetKeyValueW(HKEY_CURRENT_USER, k_settings, name, REG_DWORD, &number, sizeof(number));
        else
            RegDeleteKeyValueW(HKEY_CURRENT_USER, k_settings, name);
    }
    // Left alone if Explorer hangs
    if (auto* const thread = announce(1000); thread->wait(2000))
        delete thread;
    file.remove();
}

} // namespace caelestia::win
