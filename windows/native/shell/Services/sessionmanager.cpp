#include "sessionmanager.hpp"

#include <qhash.h>
#include <qloggingcategory.h>

#include "core/toaster.hpp"
#include "power.hpp"
#include "util/i18n.hpp"

namespace {

Q_LOGGING_CATEGORY(lcSessionManager, "caelestia.services.sessionmanager", QtInfoMsg)

} // namespace

namespace caelestia::shell::services {

using Qt::StringLiterals::operator""_s;
using util::i18n::mark;

SessionManager::SessionManager(QObject* parent)
    : QObject(parent) {
    auto* const events = win::SessionEvents::instance();
    connect(events, &win::SessionEvents::aboutToSleep, this, &SessionManager::aboutToSleep);
    connect(events, &win::SessionEvents::resumed, this, &SessionManager::resumed);
    // Windows owns the lock screen, so this follows it
    connect(events, &win::SessionEvents::locked, this, [this] {
        setLocked(true);
        emit lockRequested();
    });
    connect(events, &win::SessionEvents::unlocked, this, [this] {
        setLocked(false);
        emit unlockRequested();
    });
}

bool SessionManager::locked() const {
    return m_locked;
}

void SessionManager::setLocked(bool locked) {
    if (m_locked == locked)
        return;

    m_locked = locked;
    emit lockedChanged();
}

bool SessionManager::exec(const QStringList& command) {
    if (command.isEmpty()) {
        return false;
    }

    static const QHash<QString, void (SessionManager::*)()> k_cmds = {
        { u"logout"_s, &SessionManager::logout },
        { u"suspend"_s, &SessionManager::suspend },
        { u"suspendthenhibernate"_s, &SessionManager::suspendThenHibernate },
        { u"hibernate"_s, &SessionManager::hibernate },
        { u"poweroff"_s, &SessionManager::poweroff },
        { u"reboot"_s, &SessionManager::reboot },
    };

    auto cmd = command.first();
    // Alias systemctl and loginctl to raw dbus calls (only match exact command)
    if ((cmd == u"systemctl" || cmd == u"loginctl") && command.size() == 2)
        cmd = command.at(1);
    if (cmd == u"loginctl" && command.size() == 3 && command.at(1) == u"terminate-user" && command.at(2).isEmpty())
        cmd = u"logout"_s; // Manual alias `loginctl terminate-user ''` -> logout

    // Normalise command
    cmd = cmd.remove(u'-').remove(u'_').toLower();

    const auto methodPtr = k_cmds.value(cmd, nullptr);
    if (methodPtr) {
        (this->*methodPtr)();
        return true;
    }

    return false;
}

void SessionManager::logout() {
    win::logOff();
}

void SessionManager::suspend() {
    win::suspend(false);
}

void SessionManager::suspendThenHibernate() {
    // Windows hibernates a sleeping laptop by itself, after the time in its power settings
    win::suspend(false);
}

void SessionManager::hibernate() {
    if (win::canHibernate()) {
        win::suspend(true);
        return;
    }
    qCWarning(lcSessionManager) << "Hibernate unavailable, ignoring hibernate request";
    Toaster::instance()->toast(mark(u"Hibernate failed"_s), mark(u"Enable hibernation to use this feature."_s),
        u"warning"_s, Toast::Type::Warning);
}

void SessionManager::poweroff() {
    win::shutDown(false);
}

void SessionManager::reboot() {
    win::shutDown(true);
}

} // namespace caelestia::shell::services
