#include "notifications.hpp"

#include <qimage.h>
#include <qloggingcategory.h>
#include <qset.h>

#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.Notifications.h>
#include <winrt/Windows.UI.Notifications.Management.h>

#include "desktopentry.hpp"
#include "icons.hpp"
#include "winrtthread.hpp"

Q_LOGGING_CATEGORY(lcNotifs, "caelestia.notifications", QtInfoMsg)

namespace qs::service::notifications {

using Qt::StringLiterals::operator""_s;
using winrt::Windows::UI::Notifications::KnownNotificationBindings;
using winrt::Windows::UI::Notifications::NotificationKinds;
using winrt::Windows::UI::Notifications::Management::UserNotificationListener;
using winrt::Windows::UI::Notifications::Management::UserNotificationListenerAccessStatus;

namespace {

NotificationServer* s_instance = nullptr;

QString toQString(const winrt::hstring& text) {
    return QString::fromWCharArray(text.data(), static_cast<qsizetype>(text.size()));
}

QString readLogo(const winrt::Windows::ApplicationModel::AppInfo& app, const QString& appId) {
    try {
        using namespace winrt::Windows::Storage::Streams;
        const auto logo = app.DisplayInfo().GetLogo({ 64, 64 });
        if (!logo)
            return {};
        const auto stream = logo.OpenReadAsync().get();
        const auto size = static_cast<uint32_t>(std::min<uint64_t>(stream.Size(), 4U << 20U));
        const auto buffer = stream.ReadAsync(Buffer(size), size, InputStreamOptions::None).get();
        const auto image = QImage::fromData(buffer.data(), static_cast<int>(buffer.Length()));
        return image.isNull() ? QString() : caelestia::win::storeImage(u"logo-"_s + appId, image);
    } catch (const winrt::hresult_error&) {
        return {};
    }
}

} // namespace

void Notification::setTracked(bool tracked) {
    if (tracked == m_tracked)
        return;
    m_tracked = tracked;
    emit trackedChanged();
    if (!tracked)
        close(NotificationCloseReason::Dismissed);
}

void Notification::close(NotificationCloseReason::Enum reason) {
    if (std::exchange(m_closed, true))
        return;
    // Expiring only hides the popup, it stays in the notification centre
    if (windowsId != 0 && reason == NotificationCloseReason::Dismissed) {
        onWinrtThread("Removing a notification",
            [id = windowsId] { UserNotificationListener::Current().RemoveNotification(id); });
    }
    emit closed(reason);
    deleteLater();
}

NotificationAction* Notification::addAction(const QString& identifier, const QString& text) {
    auto* const action = owned(new NotificationAction(this));
    action->identifier = identifier;
    action->text = text;
    actions << action;
    emit actionsChanged();
    return action;
}

NotificationServer::NotificationServer(QObject* parent)
    : PostReloadHook(parent) {
    s_instance = this;
    // Only packaged apps get told about new notifications
    m_timer.setInterval(700);
    connect(&m_timer, &QTimer::timeout, this, &NotificationServer::poll);
}

NotificationServer::~NotificationServer() {
    if (s_instance == this)
        s_instance = nullptr;
}

NotificationServer* NotificationServer::instance() {
    return s_instance;
}

void NotificationServer::onPostReload() {
    m_timer.start();
}

Notification* NotificationServer::create() {
    auto* const item = owned(new Notification(this));
    item->id = m_nextId++;
    return item;
}

void NotificationServer::send(Notification* item) {
    connect(item, &Notification::closed, this, [this, item] { m_tracked.removeObject(item); });
    emit notification(item);
    if (item->tracked())
        m_tracked.insertObject(item);
    else
        item->deleteLater();
}

void NotificationServer::poll() {
    if (std::exchange(m_busy, true))
        return;
    onWinrtThread("Reading notifications", [this] {
        // m_busy must not stay set if something throws
        const auto done = qScopeGuard([this] { onMainThread(this, [this] { m_busy = false; }); });
        const auto listener = UserNotificationListener::Current();
        if (listener.GetAccessStatus() != UserNotificationListenerAccessStatus::Allowed) {
            static bool s_asked = false;
            if (!std::exchange(s_asked, true) &&
                listener.RequestAccessAsync().get() != UserNotificationListenerAccessStatus::Allowed)
                qCWarning(lcNotifs) << "Windows does not let apps read notifications. Turn it on in Settings > "
                                       "Privacy & security > Notifications";
            return;
        }

        static QSet<quint32> s_seen;
        static bool s_first = true;
        const auto current = listener.GetNotificationsAsync(NotificationKinds::Toast).get();
        QSet<quint32> ids;
        QList<Toast> added;
        for (const auto& item : current) {
            const auto id = item.Id();
            ids << id;
            // What came before the shell started is old news
            if (s_first || s_seen.contains(id))
                continue;
            Toast toast;
            toast.id = id;
            try {
                if (const auto app = item.AppInfo()) {
                    toast.appId = toQString(app.AppUserModelId());
                    toast.appName = toQString(app.DisplayInfo().DisplayName());
                    toast.icon = readLogo(app, toast.appId);
                }
            } catch (const winrt::hresult_error&) {
                // The app was removed, or never registered itself
            }
            const auto binding = item.Notification().Visual().GetBinding(KnownNotificationBindings::ToastGeneric());
            if (!binding)
                continue;
            QStringList lines;
            for (const auto& text : binding.GetTextElements())
                lines << toQString(text.Text());
            if (lines.isEmpty())
                continue;
            toast.title = lines.takeFirst();
            // Bodies are shown as rich text
            toast.body = lines.join(u'\n').toHtmlEscaped();
            added << toast;
        }
        const auto removed = (s_seen - ids).values();
        s_seen = ids;
        s_first = false;
        if (!added.isEmpty() || !removed.isEmpty())
            onMainThread(this, [this, added, removed] { receive(added, removed); });
    });
}

void NotificationServer::receive(const QList<Toast>& added, const QList<quint32>& removed) {
    const auto tracked = m_tracked.valueList();
    for (auto* const item : tracked) {
        // Dismissed in Windows' notification centre or by the app
        if (item->windowsId != 0 && removed.contains(item->windowsId))
            item->close(NotificationCloseReason::CloseRequested);
    }
    for (const auto& toast : added) {
        auto* const item = create();
        item->windowsId = toast.id;
        item->update_appName(toast.appName);
        item->update_appIcon(toast.icon);
        item->update_summary(toast.title);
        item->update_body(toast.body);
        item->update_desktopEntry(toast.appId);
        item->update_hints({ { u"desktop-entry"_s, toast.appId } });
        if (auto* const entry = DesktopEntries::heuristicLookup(toast.appId)) {
            // The buttons of a toast only work for Windows itself, but opening the app is possible
            auto* const action = item->addAction(u"default"_s, tr("Open"));
            connect(action, &NotificationAction::invoked, entry, [entry] { QMetaObject::invokeMethod(entry, "execute"); });
            connect(action, &NotificationAction::invoked, item, &Notification::dismiss);
        }
        send(item);
    }
}

} // namespace qs::service::notifications
