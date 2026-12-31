#pragma once

#include <qobject.h>
#include <qqmlintegration.h>

namespace qs::wayland {

/// A window of another program, by its handle.
class Toplevel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Toplevels must be acquired from Hyprland.toplevels")
    Q_PROPERTY(QString appId MEMBER appId NOTIFY changed)
    Q_PROPERTY(QString title MEMBER title NOTIFY changed)
    Q_PROPERTY(bool activated MEMBER activated NOTIFY changed)

public:
    Toplevel(quintptr handle, QObject* parent)
        : QObject(parent)
        , handle(handle) {}

    Q_INVOKABLE void activate();
    Q_INVOKABLE void close();

    const quintptr handle;
    QString appId;
    QString title;
    bool activated = false;

signals:
    void changed();
};

} // namespace qs::wayland
