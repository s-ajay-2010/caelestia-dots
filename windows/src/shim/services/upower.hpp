#pragma once

#include <qqmlintegration.h>
#include <qtimer.h>

#include "model.hpp"
#include "value.hpp"

namespace qs::service::upower {

namespace UPowerDeviceState {
Q_NAMESPACE
QML_ELEMENT
enum Enum : quint8 {
    Unknown = 0,
    Charging = 1,
    Discharging = 2,
    Empty = 3,
    FullyCharged = 4,
    PendingCharge = 5,
    PendingDischarge = 6,
};
Q_ENUM_NS(Enum)
} // namespace UPowerDeviceState

namespace PowerProfile {
Q_NAMESPACE
QML_ELEMENT
enum Enum : quint8 { PowerSaver = 0, Balanced = 1, Performance = 2 };
Q_ENUM_NS(Enum)
} // namespace PowerProfile

namespace PerformanceDegradationReason {
Q_NAMESPACE
QML_ELEMENT
enum Enum : quint8 { None = 0, LapDetected = 1, HighTemperature = 2 };
Q_ENUM_NS(Enum)
} // namespace PerformanceDegradationReason

class UPowerDevice : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("UPowerDevices can only be acquired from UPower")
    QS_VALUE(bool, ready, false)
    QS_VALUE(bool, isLaptopBattery, false)
    QS_VALUE(bool, isPresent, false)
    QS_VALUE(bool, powerSupply, true)
    QS_VALUE(qreal, energy, 0)
    QS_VALUE(qreal, energyCapacity, 0)
    QS_VALUE(qreal, changeRate, 0)
    QS_VALUE(qreal, timeToEmpty, 0)
    QS_VALUE(qreal, timeToFull, 0)
    QS_VALUE(qreal, percentage, 0)
    QS_VALUE(qreal, healthPercentage, 0)
    QS_VALUE(bool, healthSupported, false)
    QS_VALUE(qs::service::upower::UPowerDeviceState::Enum, state, UPowerDeviceState::Unknown)

public:
    using QObject::QObject;
};

/// Battery and charger, from the Windows power manager.
class UPower : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(qs::service::upower::UPowerDevice* displayDevice READ displayDevice CONSTANT)
    Q_PROPERTY(UntypedObjectModel* devices READ devices CONSTANT)
    QS_VALUE(bool, onBattery, false)

public:
    explicit UPower(QObject* parent = nullptr);
    [[nodiscard]] UPowerDevice* displayDevice() const { return m_device; }
    [[nodiscard]] UntypedObjectModel* devices() { return &m_devices; }

private:
    void update();

    UPowerDevice* m_device;
    ObjectModel<UPowerDevice> m_devices{ this };
    QTimer m_timer;
};

/// The power mode from Windows' settings.
class PowerProfiles : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(qs::service::upower::PowerProfile::Enum profile READ profile WRITE setProfile NOTIFY profileChanged)
    Q_PROPERTY(bool hasPerformanceProfile READ hasPerformanceProfile CONSTANT)
    Q_PROPERTY(qs::service::upower::PerformanceDegradationReason::Enum degradationReason READ degradationReason CONSTANT)

public:
    explicit PowerProfiles(QObject* parent = nullptr);
    [[nodiscard]] PowerProfile::Enum profile() const { return m_profile; }
    void setProfile(PowerProfile::Enum profile);
    [[nodiscard]] bool hasPerformanceProfile() const { return true; }
    [[nodiscard]] PerformanceDegradationReason::Enum degradationReason() const {
        return PerformanceDegradationReason::None;
    }

signals:
    void profileChanged();

private:
    void update();
    PowerProfile::Enum m_profile = PowerProfile::Balanced;
    QTimer m_timer;
};

} // namespace qs::service::upower
