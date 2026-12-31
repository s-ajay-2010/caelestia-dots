#pragma once

#include <qjsvalue.h>
#include <qobject.h>
#include <qqmlintegration.h>
#include <qvariant.h>

namespace caelestia::shell::services::hypr {

class HyprDevices;

// Windows version: answers the few Hyprland requests the shell makes from win::Desktop
class HyprExtras : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_MOC_INCLUDE("hyprdevices.hpp")

    Q_PROPERTY(QVariantMap options READ options NOTIFY optionsChanged)
    Q_PROPERTY(caelestia::shell::services::hypr::HyprDevices* devices READ devices CONSTANT)

public:
    explicit HyprExtras(QObject* parent = nullptr);

    [[nodiscard]] QVariantMap options() const;
    [[nodiscard]] HyprDevices* devices() const;

    Q_INVOKABLE void message(const QString& message);
    Q_INVOKABLE void batchMessage(const QStringList& messages);
    Q_INVOKABLE void batchRequest(const QStringList& requests, const QJSValue& callback);
    Q_INVOKABLE void applyOptions(const QVariantMap& options);
    Q_INVOKABLE void registerLayerRule(const QVariantMap& rule);

    Q_INVOKABLE void refreshOptions();
    Q_INVOKABLE void refreshDevices();

signals:
    void optionsChanged();

private:
    [[nodiscard]] QVariant answer(const QString& request) const;

    QVariantMap m_options;
    HyprDevices* const m_devices;
};

} // namespace caelestia::shell::services::hypr
