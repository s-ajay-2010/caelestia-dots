#include "hyprland.hpp"

#include <qwindow.h>

#include "desktop.hpp"
#include "input.hpp"
#include "window.hpp"

namespace qs::hyprland {

using caelestia::win::Desktop;
using caelestia::win::MouseHook;
using Qt::StringLiterals::operator""_s;

namespace {

QList<GlobalShortcut*> s_shortcuts;

template <typename T> T* find(const ObjectModel<T>& model, const QString& key, QString T::*field) {
    if (key.isEmpty())
        return nullptr;
    for (auto* const item : model.valueList()) {
        if (item->*field == key)
            return item;
    }
    return nullptr;
}

/// Objects for the current list, reusing those that are already there.
template <typename T, typename Make>
QList<T*> match(const ObjectModel<T>& model, const QList<QVariantMap>& data, const QString& key, QString T::*field,
    Make&& make) {
    QList<T*> out;
    for (const auto& entry : data) {
        const auto id = entry.value(key).toString();
        auto* item = find(model, id, field);
        out << (item ? item : make(id));
    }
    return out;
}

template <typename T> void commit(ObjectModel<T>& model, const QList<T*>& next) {
    const auto old = model.valueList();
    model.diffUpdate(next);
    for (auto* const item : old) {
        if (!next.contains(item))
            item->deleteLater();
    }
}

QString shortAddress(const QString& address) {
    return address.startsWith(u"0x") ? address.sliced(2) : address;
}

} // namespace

void HyprlandWorkspace::activate() {
    Desktop::instance()->dispatch(u"hl.dsp.focus({ workspace = \"%1\" })"_s.arg(name));
}

HyprlandToplevel::HyprlandToplevel(const QString& address, QObject* parent)
    : QObject(parent)
    , address(address)
    , m_wayland(new qs::wayland::Toplevel(address.toULongLong(nullptr, 16), this)) {}

QStringList HyprlandEvent::parse(int count) const {
    auto parts = data.split(u',');
    while (parts.size() > count) {
        const auto last = parts.takeLast();
        parts.last() += u',' + last;
    }
    while (parts.size() < count)
        parts << QString();
    return parts;
}

Hyprland::Hyprland(QObject* parent)
    : QObject(parent) {
    auto* const desktop = Desktop::instance();
    connect(desktop, &Desktop::changed, this, &Hyprland::sync);
    connect(desktop, &Desktop::rawEvent, this, [this](const QString& name, const QString& data) {
        auto* const event = new HyprlandEvent(this);
        event->name = name;
        event->data = data;
        emit rawEvent(event);
        event->deleteLater();
    });
    sync();
}

void Hyprland::sync() {
    auto* const desktop = Desktop::instance();

    const auto monitors = match(m_monitors, desktop->monitors(), u"name"_s, &HyprlandMonitor::name,
        [this](const QString& name) {
            auto* const item = new HyprlandMonitor(this);
            QQmlEngine::setObjectOwnership(item, QQmlEngine::CppOwnership);
            item->name = name;
            return item;
        });
    const auto workspaces = match(m_workspaces, desktop->workspaces(), u"address"_s, &HyprlandWorkspace::address,
        [this](const QString& address) {
            auto* const item = new HyprlandWorkspace(this);
            QQmlEngine::setObjectOwnership(item, QQmlEngine::CppOwnership);
            item->address = address;
            return item;
        });
    QList<QVariantMap> clients;
    for (auto client : desktop->clients()) {
        client[u"short"_s] = shortAddress(client.value(u"address"_s).toString());
        clients << client;
    }
    const auto toplevels = match(m_toplevels, clients, u"short"_s, &HyprlandToplevel::address,
        [this](const QString& address) {
            auto* const item = new HyprlandToplevel(address, this);
            QQmlEngine::setObjectOwnership(item, QQmlEngine::CppOwnership);
            return item;
        });

    const auto byKey = []<typename T>(const QList<T*>& list, const QString& key, QString T::*field) -> T* {
        for (auto* const item : list) {
            if (item->*field == key)
                return item;
        }
        return nullptr;
    };

    HyprlandMonitor* focusedMonitor = nullptr;
    for (qsizetype i = 0; i < monitors.size(); ++i) {
        auto* const item = monitors[i];
        const auto& data = desktop->monitors()[i];
        auto* const active = byKey(workspaces, data.value(u"activeWorkspace"_s).toMap().value(u"address"_s).toString(),
            &HyprlandWorkspace::address);
        if (data.value(u"focused"_s).toBool())
            focusedMonitor = item;
        if (item->ipc == data && item->activeWorkspace == active)
            continue;
        item->ipc = data;
        item->id = data.value(u"id"_s).toInt();
        item->description = data.value(u"description"_s).toString();
        item->x = data.value(u"x"_s).toInt();
        item->y = data.value(u"y"_s).toInt();
        item->width = data.value(u"width"_s).toInt();
        item->height = data.value(u"height"_s).toInt();
        item->scale = data.value(u"scale"_s).toReal();
        item->focused = data.value(u"focused"_s).toBool();
        item->activeWorkspace = active;
    }
    if (!focusedMonitor && !monitors.isEmpty())
        focusedMonitor = monitors.first();

    for (qsizetype i = 0; i < workspaces.size(); ++i) {
        auto* const item = workspaces[i];
        const auto& data = desktop->workspaces()[i];
        item->ipc = data;
        item->id = data.value(u"id"_s).toInt();
        item->name = data.value(u"name"_s).toString();
        item->hasFullscreen = data.value(u"hasfullscreen"_s).toBool();
        item->monitor = byKey(monitors, data.value(u"monitor"_s).toString(), &HyprlandMonitor::name);
        item->active = item->monitor && item->monitor->activeWorkspace == item;
        item->focused = item->active && item->monitor == focusedMonitor;
    }

    HyprlandToplevel* active = nullptr;
    QHash<HyprlandWorkspace*, QList<HyprlandToplevel*>> members;
    QList<HyprlandToplevel*> changedToplevels;
    for (qsizetype i = 0; i < toplevels.size(); ++i) {
        auto* const item = toplevels[i];
        const auto& data = desktop->clients()[i];
        auto* const workspace = byKey(workspaces, data.value(u"workspace"_s).toMap().value(u"address"_s).toString(),
            &HyprlandWorkspace::address);
        const bool activated = item->address == desktop->activeAddress();
        if (activated)
            active = item;
        if (workspace)
            members[workspace] << item;
        if (item->ipc == data && item->workspace == workspace && item->activated == activated)
            continue;
        item->ipc = data;
        item->title = data.value(u"title"_s).toString();
        item->activated = activated;
        item->workspace = workspace;
        item->monitor = workspace ? workspace->monitor : nullptr;
        item->wayland()->title = item->title;
        item->wayland()->appId = data.value(u"class"_s).toString();
        item->wayland()->activated = activated;
        changedToplevels << item;
    }

    // Everything is in place before anything is announced, so no binding sees half of it
    for (auto* const workspace : workspaces)
        workspace->toplevels.diffUpdate(members.value(workspace));
    commit(m_monitors, monitors);
    commit(m_workspaces, workspaces);
    const auto gone = m_activeToplevel && !toplevels.contains(m_activeToplevel);
    if (gone)
        m_activeToplevel = nullptr;
    commit(m_toplevels, toplevels);

    const bool monitorChanged = std::exchange(m_focusedMonitor, focusedMonitor) != focusedMonitor;
    auto* const focusedWorkspace = focusedMonitor ? focusedMonitor->activeWorkspace : nullptr;
    const bool workspaceChanged = std::exchange(m_focusedWorkspace, focusedWorkspace) != focusedWorkspace;
    const bool activeChanged = std::exchange(m_activeToplevel, active) != active || gone;

    for (auto* const item : monitors)
        emit item->changed();
    for (auto* const item : workspaces)
        emit item->changed();
    for (auto* const item : std::as_const(changedToplevels)) {
        emit item->changed();
        emit item->wayland()->changed();
    }
    if (monitorChanged)
        emit focusedMonitorChanged();
    if (workspaceChanged)
        emit focusedWorkspaceChanged();
    if (activeChanged)
        emit activeToplevelChanged();
}

void Hyprland::dispatch(const QString& request) {
    Desktop::instance()->dispatch(request);
}

HyprlandMonitor* Hyprland::monitorFor(QuickshellScreenInfo* screen) const {
    return screen ? find(m_monitors, screen->name(), &HyprlandMonitor::name) : nullptr;
}

HyprlandFocusGrab::HyprlandFocusGrab(QObject* parent)
    : QObject(parent) {
    connect(MouseHook::instance(), &MouseHook::pressed, this, [this] {
        if (!m_active)
            return;
        for (const auto* const object : std::as_const(m_windows)) {
            const auto* const window = qobject_cast<const QsWindow*>(object);
            if (window && MouseHook::instance()->over(window->window()))
                return;
        }
        m_active = false;
        emit activeChanged();
        emit cleared();
    });
}

void HyprlandFocusGrab::setActive(bool active) {
    if (active == m_active)
        return;
    m_active = active;
    emit activeChanged();
}

void HyprlandFocusGrab::setWindows(const QList<QObject*>& windows) {
    if (windows == m_windows)
        return;
    m_windows = windows;
    emit windowsChanged();
}

GlobalShortcut::GlobalShortcut(QObject* parent)
    : PostReloadHook(parent) {
    s_shortcuts << this;
}

GlobalShortcut::~GlobalShortcut() {
    s_shortcuts.removeOne(this);
}

bool GlobalShortcut::trigger(const QString& id, bool pressed) {
    bool found = false;
    const auto shortcuts = s_shortcuts;
    for (auto* const shortcut : shortcuts) {
        if (shortcut->m_appid + u':' + shortcut->m_name != id)
            continue;
        found = true;
        if (shortcut->m_pressed != pressed) {
            shortcut->m_pressed = pressed;
            emit shortcut->pressedChanged();
        }
        if (pressed)
            emit shortcut->pressed();
        else
            emit shortcut->released();
    }
    return found;
}

} // namespace qs::hyprland
