#include "upower.hpp"

#include <qloggingcategory.h>

#include <windows.h>

#include "power.hpp"

Q_LOGGING_CATEGORY(lcPower, "caelestia.power", QtInfoMsg)

namespace qs::service::upower {

using caelestia::win::SessionEvents;

namespace {

// powrprof.dll has these without a header. They are what the power mode setting uses
constexpr GUID k_efficiency = { 0x961cc777, 0x2547, 0x4f9d, { 0x81, 0x74, 0x7d, 0x86, 0x18, 0x1b, 0x8a, 0x7a } };
constexpr GUID k_balanced = {};
constexpr GUID k_performance = { 0xded574b5, 0x45a0, 0x4f42, { 0x87, 0x37, 0x46, 0x34, 0x5c, 0x09, 0xc2, 0x38 } };
constexpr GUID k_better = { 0x3af9b8d9, 0x7c97, 0x431d, { 0xad, 0x78, 0x34, 0xa8, 0xbf, 0xea, 0x43, 0x9f } };

FARPROC powerFunction(const char* name) {
    static auto* const s_library = LoadLibraryExW(L"powrprof.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    return s_library ? GetProcAddress(s_library, name) : nullptr;
}

} // namespace

UPower::UPower(QObject* parent)
    : QObject(parent)
    , m_device(owned(new UPowerDevice(this))) {
    connect(SessionEvents::instance(), &SessionEvents::powerChanged, this, &UPower::update);
    connect(SessionEvents::instance(), &SessionEvents::resumed, this, &UPower::update);
    connect(&m_timer, &QTimer::timeout, this, &UPower::update);
    m_timer.start(20000);
    update();
    m_devices.insertObject(m_device);
}

void UPower::update() {
    SYSTEM_POWER_STATUS status{};
    if (!GetSystemPowerStatus(&status))
        return;
    const bool present = !(status.BatteryFlag & 128) && status.BatteryFlag != 255;
    const bool plugged = status.ACLineStatus != 0;

    // Rate and capacity in mW and mWh, which the call above does not have
    SYSTEM_BATTERY_STATE battery{};
    constexpr int k_systemBatteryState = 5;
    using PowerInformation = LONG(WINAPI*)(int, PVOID, ULONG, PVOID, ULONG);
    static const auto s_information =
        reinterpret_cast<PowerInformation>(reinterpret_cast<void*>(powerFunction("CallNtPowerInformation")));
    if (s_information)
        s_information(k_systemBatteryState, nullptr, 0, &battery, sizeof(battery));

    const auto rate = static_cast<LONG>(battery.Rate) / 1000.0;
    const auto energy = battery.RemainingCapacity / 1000.0;
    const auto capacity = battery.MaxCapacity / 1000.0;

    m_device->update_isLaptopBattery(present);
    m_device->update_isPresent(present);
    m_device->update_energy(energy);
    m_device->update_energyCapacity(capacity);
    m_device->update_changeRate(std::abs(rate));
    // Windows sends all ones while it is still working out the time left
    const auto left = status.BatteryLifeTime == DWORD(-1) ? 0.0 : status.BatteryLifeTime;
    m_device->update_timeToEmpty(plugged ? 0 : left > 0 ? left : rate < 0 ? energy / -rate * 3600 : 0);
    m_device->update_timeToFull(rate > 0 && capacity > energy ? (capacity - energy) / rate * 3600 : 0);
    if (present) {
        const bool full = status.BatteryLifePercent >= 100;
        m_device->update_state(!plugged ? UPowerDeviceState::Discharging
            : full                      ? UPowerDeviceState::FullyCharged
            : status.BatteryFlag & 8    ? UPowerDeviceState::Charging
                                        : UPowerDeviceState::PendingCharge);
        m_device->update_percentage(std::min<int>(status.BatteryLifePercent, 100) / 100.0);
    }
    update_onBattery(present && !plugged);
    m_device->update_ready(true);
}

PowerProfiles::PowerProfiles(QObject* parent)
    : QObject(parent) {
    connect(SessionEvents::instance(), &SessionEvents::powerChanged, this, &PowerProfiles::update);
    connect(&m_timer, &QTimer::timeout, this, &PowerProfiles::update);
    m_timer.start(5000);
    update();
}

void PowerProfiles::update() {
    using Get = DWORD(WINAPI*)(GUID*);
    static const auto s_get =
        reinterpret_cast<Get>(reinterpret_cast<void*>(powerFunction("PowerGetEffectiveOverlayScheme")));
    GUID scheme{};
    if (!s_get || s_get(&scheme) != ERROR_SUCCESS)
        return;
    const auto profile = IsEqualGUID(scheme, k_efficiency)                          ? PowerProfile::PowerSaver
                         : IsEqualGUID(scheme, k_performance) || IsEqualGUID(scheme, k_better) ? PowerProfile::Performance
                                                                                    : PowerProfile::Balanced;
    if (profile == m_profile)
        return;
    m_profile = profile;
    emit profileChanged();
}

void PowerProfiles::setProfile(PowerProfile::Enum profile) {
    using Set = DWORD(WINAPI*)(GUID);
    static const auto s_set =
        reinterpret_cast<Set>(reinterpret_cast<void*>(powerFunction("PowerSetActiveOverlayScheme")));
    const auto& scheme = profile == PowerProfile::PowerSaver    ? k_efficiency
                         : profile == PowerProfile::Performance ? k_performance
                                                                : k_balanced;
    if (const auto result = s_set ? s_set(scheme) : DWORD(ERROR_PROC_NOT_FOUND); result != ERROR_SUCCESS)
        qCWarning(lcPower) << "Could not change the power mode:" << result;
    update();
}

} // namespace qs::service::upower
