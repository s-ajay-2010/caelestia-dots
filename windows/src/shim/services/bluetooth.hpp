#pragma once

#include <qqmlintegration.h>
#include <qtimer.h>

#include "model.hpp"
#include "value.hpp"

namespace qs::bluetooth {

namespace BluetoothAdapterState {
Q_NAMESPACE
QML_ELEMENT
enum Enum : quint8 { Disabled = 0, Enabled = 1, Enabling = 2, Disabling = 3, Blocked = 4 };
Q_ENUM_NS(Enum)
} // namespace BluetoothAdapterState

namespace BluetoothDeviceState {
Q_NAMESPACE
QML_ELEMENT
enum Enum : quint8 { Disconnected = 0, Connected = 1, Disconnecting = 2, Connecting = 3 };
Q_ENUM_NS(Enum)
} // namespace BluetoothDeviceState

class BluetoothAdapter;

/// One device as Windows describes it.
struct DeviceInfo {
    QString id;
    QString address;
    QString name;
    QString icon;
    QString container;
    bool paired = false;
    bool connected = false;
    qreal battery = -1;
};

class BluetoothDevice : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("BluetoothDevices can only be acquired from Bluetooth")
    Q_PROPERTY(QString address MEMBER address CONSTANT)
    Q_PROPERTY(QString name READ deviceName WRITE setName NOTIFY deviceNameChanged)
    Q_PROPERTY(bool connected READ connected WRITE setConnected NOTIFY stateChanged)
    // Windows trusts every paired device and has no other setting for these
    Q_PROPERTY(bool trusted READ paired WRITE ignore NOTIFY pairedChanged)
    Q_PROPERTY(bool bonded READ paired NOTIFY pairedChanged)
    Q_PROPERTY(bool blocked READ no WRITE ignore CONSTANT)
    Q_PROPERTY(bool wakeAllowed READ no WRITE ignore CONSTANT)
    QS_VALUE(QString, deviceName, {})
    QS_VALUE(QString, icon, {})
    QS_VALUE(bool, paired, false)
    QS_VALUE(bool, pairing, false)
    QS_VALUE(bool, batteryAvailable, false)
    QS_VALUE(qreal, battery, 0)
    QS_VALUE(qs::bluetooth::BluetoothDeviceState::Enum, state, BluetoothDeviceState::Disconnected)

public:
    using QObject::QObject;
    [[nodiscard]] bool connected() const { return state() == BluetoothDeviceState::Connected; }
    void setConnected(bool connected) { connected ? this->connect() : this->disconnect(); }
    [[nodiscard]] bool no() const { return false; }
    void ignore(bool) {}
    void setName(const QString&) {}

    Q_INVOKABLE void connect();
    Q_INVOKABLE void disconnect();
    Q_INVOKABLE void pair();
    Q_INVOKABLE void cancelPair() {}
    Q_INVOKABLE void forget();
    void apply(const DeviceInfo& info);

    QString id;
    QString address;
    QString container;

private:
    void changeConnection(bool connect);
};

class BluetoothAdapter : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("BluetoothAdapters can only be acquired from Bluetooth")
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY stateChanged)
    Q_PROPERTY(bool discovering READ discovering WRITE setDiscovering NOTIFY discoveringChanged)
    Q_PROPERTY(bool discoverable READ no WRITE openSettings NOTIFY neverChanged)
    Q_PROPERTY(bool pairable READ enabled WRITE openSettings NOTIFY stateChanged)
    Q_PROPERTY(QString adapterId READ name CONSTANT)
    Q_PROPERTY(UntypedObjectModel* devices READ devices CONSTANT)
    QS_VALUE(QString, name, {})
    QS_VALUE(qs::bluetooth::BluetoothAdapterState::Enum, state, BluetoothAdapterState::Disabled)

public:
    explicit BluetoothAdapter(QObject* parent);
    [[nodiscard]] bool enabled() const { return state() == BluetoothAdapterState::Enabled; }
    void setEnabled(bool enabled);
    [[nodiscard]] bool discovering() const { return m_discovering; }
    void setDiscovering(bool discovering);
    [[nodiscard]] bool no() const { return false; }
    void openSettings(bool);
    [[nodiscard]] UntypedObjectModel* devices();

signals:
    void discoveringChanged();
    void neverChanged();

private:
    bool m_discovering = false;
    QTimer m_stopDiscovery;
};

class Bluetooth : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    QS_VALUE(qs::bluetooth::BluetoothAdapter*, defaultAdapter, nullptr)
    Q_PROPERTY(UntypedObjectModel* adapters READ adapters CONSTANT)
    Q_PROPERTY(UntypedObjectModel* devices READ devices CONSTANT)

public:
    explicit Bluetooth(QObject* parent = nullptr);
    static Bluetooth* instance();
    [[nodiscard]] UntypedObjectModel* adapters() { return &m_adapters; }
    [[nodiscard]] UntypedObjectModel* devices() { return &m_devices; }
    /// Reads the device list again soon.
    void refresh();

private:
    void readRadio();
    void readDevices();
    void apply(const QList<DeviceInfo>& devices);

    ObjectModel<BluetoothAdapter> m_adapters{ this };
    ObjectModel<BluetoothDevice> m_devices{ this };
    QTimer m_refresh;
    QTimer m_poll;
    bool m_busy = false;
};

} // namespace qs::bluetooth
