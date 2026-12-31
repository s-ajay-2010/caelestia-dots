#pragma once

#include <qqmlintegration.h>
#include <qtimer.h>
#include <qvariant.h>

#include "model.hpp"
#include "reload.hpp"
#include "value.hpp"

namespace qs::service::notifications {

namespace NotificationUrgency {
Q_NAMESPACE
QML_ELEMENT
enum Enum : quint8 { Low = 0, Normal = 1, Critical = 2 };
Q_ENUM_NS(Enum)
} // namespace NotificationUrgency

namespace NotificationCloseReason {
Q_NAMESPACE
QML_ELEMENT
enum Enum : quint8 { Expired = 1, Dismissed = 2, CloseRequested = 3 };
Q_ENUM_NS(Enum)
} // namespace NotificationCloseReason

class NotificationAction : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("NotificationActions can only be acquired from a Notification")
    Q_PROPERTY(QString identifier MEMBER identifier CONSTANT)
    Q_PROPERTY(QString text MEMBER text NOTIFY textChanged)

public:
    using QObject::QObject;
    Q_INVOKABLE void invoke() { emit invoked(); }
    QString identifier;
    QString text;

signals:
    void textChanged();
    void invoked();
};

class Notification : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Notifications must be acquired from a NotificationServer")
    Q_PROPERTY(quint32 id MEMBER id CONSTANT)
    Q_PROPERTY(bool lastGeneration READ lastGeneration CONSTANT)
    Q_PROPERTY(bool tracked READ tracked WRITE setTracked NOTIFY trackedChanged)
    Q_PROPERTY(QList<qs::service::notifications::NotificationAction*> actions MEMBER actions NOTIFY actionsChanged)
    QS_VALUE(qreal, expireTimeout, -1)
    QS_VALUE(QString, appName, {})
    QS_VALUE(QString, appIcon, {})
    QS_VALUE(QString, summary, {})
    QS_VALUE(QString, body, {})
    QS_VALUE(qs::service::notifications::NotificationUrgency::Enum, urgency, NotificationUrgency::Normal)
    QS_VALUE(bool, hasActionIcons, false)
    QS_VALUE(bool, resident, false)
    QS_VALUE(bool, transient, false)
    QS_VALUE(QString, desktopEntry, {})
    QS_VALUE(QString, image, {})
    QS_VALUE(bool, hasInlineReply, false)
    QS_VALUE(QVariantMap, hints, {})

public:
    using QObject::QObject;
    [[nodiscard]] bool lastGeneration() const { return false; }
    [[nodiscard]] bool tracked() const { return m_tracked; }
    void setTracked(bool tracked);
    Q_INVOKABLE void expire() { close(NotificationCloseReason::Expired); }
    Q_INVOKABLE void dismiss() { close(NotificationCloseReason::Dismissed); }
    void close(NotificationCloseReason::Enum reason);
    NotificationAction* addAction(const QString& identifier, const QString& text);

    quint32 id = 0;
    /// Set for one that is in Windows' notification centre.
    quint32 windowsId = 0;
    QList<NotificationAction*> actions;

signals:
    void closed(qs::service::notifications::NotificationCloseReason::Enum reason);
    void trackedChanged();
    void actionsChanged();

private:
    bool m_tracked = false;
    bool m_closed = false;
};

/// Notifications that apps send to Windows, plus our own from notify-send.
class NotificationServer : public PostReloadHook {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(UntypedObjectModel* trackedNotifications READ trackedNotifications CONSTANT)
    Q_PROPERTY(QStringList extraHints MEMBER extraHints NOTIFY optionsChanged)
#define QS_OPTION(name) Q_PROPERTY(bool name MEMBER name NOTIFY optionsChanged)
    QS_OPTION(keepOnReload)
    QS_OPTION(persistenceSupported)
    QS_OPTION(bodySupported)
    QS_OPTION(bodyMarkupSupported)
    QS_OPTION(bodyHyperlinksSupported)
    QS_OPTION(bodyImagesSupported)
    QS_OPTION(actionsSupported)
    QS_OPTION(actionIconsSupported)
    QS_OPTION(imageSupported)
    QS_OPTION(inlineReplySupported)
#undef QS_OPTION

public:
    explicit NotificationServer(QObject* parent = nullptr);
    ~NotificationServer() override;
    void onPostReload() override;

    [[nodiscard]] UntypedObjectModel* trackedNotifications() { return &m_tracked; }
    static NotificationServer* instance();
    /// Fill in the result, then pass it to send().
    [[nodiscard]] Notification* create();
    void send(Notification* notification);

    QStringList extraHints;
    bool keepOnReload = true;
    bool persistenceSupported = false;
    bool bodySupported = true;
    bool bodyMarkupSupported = false;
    bool bodyHyperlinksSupported = false;
    bool bodyImagesSupported = false;
    bool actionsSupported = false;
    bool actionIconsSupported = false;
    bool imageSupported = false;
    bool inlineReplySupported = false;

signals:
    void optionsChanged();
    void notification(qs::service::notifications::Notification* notification);

private:
    struct Toast {
        quint32 id = 0;
        QString appId;
        QString appName;
        QString title;
        QString body;
        QString icon;
    };
    void poll();
    void receive(const QList<Toast>& added, const QList<quint32>& removed);

    ObjectModel<Notification> m_tracked{ this };
    QTimer m_timer;
    quint32 m_nextId = 1;
    bool m_busy = false;
};

} // namespace qs::service::notifications
