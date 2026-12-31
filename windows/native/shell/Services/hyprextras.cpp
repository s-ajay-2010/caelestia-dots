#include "hyprextras.hpp"

#include <qcursor.h>
#include <qqmlengine.h>
#include <qtimer.h>

#include "desktop.hpp"
#include "hyprdevices.hpp"

namespace caelestia::shell::services::hypr {

using Qt::StringLiterals::operator""_s;

HyprExtras::HyprExtras(QObject* parent)
    : QObject(parent)
    // What GlazeWM and Windows draw around windows: no border, the Windows 11 corner
    , m_options({
          { u"general:border_size"_s, 0 },
          { u"decoration:rounding"_s, 8 },
          { u"decoration:rounding_power"_s, 2.0 },
          { u"misc:allow_session_lock_restore"_s, false },
      })
    , m_devices(new HyprDevices(this)) {
    refreshDevices();
    connect(win::Desktop::instance(), &win::Desktop::devicesChanged, this, &HyprExtras::refreshDevices);
}

QVariantMap HyprExtras::options() const {
    return m_options;
}

HyprDevices* HyprExtras::devices() const {
    return m_devices;
}

// Only layer rules, binds and reloads are sent this way, none of which exist here
void HyprExtras::message(const QString&) {}

void HyprExtras::batchMessage(const QStringList&) {}

void HyprExtras::applyOptions(const QVariantMap&) {}

void HyprExtras::registerLayerRule(const QVariantMap&) {}

void HyprExtras::refreshOptions() {}

void HyprExtras::refreshDevices() {
    m_devices->updateLastIpcObject(win::Desktop::instance()->devices());
}

QVariant HyprExtras::answer(const QString& request) const {
    const auto parts = request.split(u' ');
    const auto name = parts.first().section(u'/', -1);
    if (name == u"clients") {
        QVariantList list;
        const auto clients = win::Desktop::instance()->stackedClients();
        for (const auto& client : clients)
            list << client;
        return list;
    }
    if (name == u"cursorpos") {
        const auto pos = QCursor::pos();
        return QVariantMap{ { u"x"_s, pos.x() }, { u"y"_s, pos.y() } };
    }
    if (name == u"locked")
        return QVariantMap{ { u"locked"_s, false } };
    if (name == u"getoption")
        return QVariantMap{ { u"option"_s, parts.value(1) }, { u"bool"_s, false }, { u"int"_s, 0 }, { u"set"_s, false } };
    if (name == u"getprop") {
        const auto prop = parts.value(2);
        const auto key = prop == u"border_size" ? u"general:border_size"_s : u"decoration:"_s + prop;
        return QVariantMap{ { prop, m_options.value(key) } };
    }
    return u"unknown request"_s;
}

void HyprExtras::batchRequest(const QStringList& requests, const QJSValue& callback) {
    QTimer::singleShot(0, this, [this, requests, callback] {
        auto* const engine = qmlEngine(this);
        if (!engine)
            return;
        QJSValueList args;
        for (const auto& request : requests)
            args << engine->toScriptValue(answer(request));
        callback.call(args);
    });
}

} // namespace caelestia::shell::services::hypr
