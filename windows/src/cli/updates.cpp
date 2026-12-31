#include "updates.hpp"

#include <functional>

#include <qdatetime.h>
#include <qdir.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qlockfile.h>
#include <qprocess.h>
#include <qregularexpression.h>
#include <qsavefile.h>

#include <windows.h>

using namespace Qt::StringLiterals;

namespace {

QString folder() {
    const auto path = qEnvironmentVariable("HOME") + u"/.cache/caelestia-updates"_s;
    QDir().mkpath(path);
    return path;
}

class State {
public:
    State() {
        QFile file(m_path);
        if (file.open(QIODevice::ReadOnly))
            m_data = QJsonDocument::fromJson(file.readAll()).object();
        const QJsonObject empty{ { u"phase"_s, u"idle"_s }, { u"current"_s, QJsonArray() }, { u"message"_s, QString() },
            { u"progress"_s, -1 }, { u"updates"_s, QJsonArray() }, { u"checkedAt"_s, 0 }, { u"error"_s, QString() },
            { u"result"_s, QString() }, { u"restarts"_s, QJsonArray() }, { u"reboot"_s, false } };
        for (auto it = empty.begin(); it != empty.end(); ++it) {
            if (!m_data.contains(it.key()))
                m_data.insert(it.key(), it.value());
        }
    }

    void save(const QJsonObject& changes) {
        for (auto it = changes.begin(); it != changes.end(); ++it)
            m_data.insert(it.key(), it.value());
        QSaveFile file(m_path);
        file.setDirectWriteFallback(true);
        if (file.open(QIODevice::WriteOnly)) {
            file.write(QJsonDocument(m_data).toJson(QJsonDocument::Compact));
            file.commit();
        }
    }

    [[nodiscard]] QJsonArray updates() const { return m_data.value("updates"_L1).toArray(); }

private:
    QString m_path = folder() + u"/state.json"_s;
    QJsonObject m_data;
};

int winget(const QStringList& args, const std::function<void(const QString&)>& read) {
    QProcess process;
    process.setProcessChannelMode(QProcess::MergedChannels);
    process.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* a) { a->flags |= CREATE_NO_WINDOW; });
    process.start(u"winget.exe"_s, args);
    if (!process.waitForStarted())
        return -1;
    while (process.state() != QProcess::NotRunning || process.bytesAvailable()) {
        if (!process.bytesAvailable())
            process.waitForReadyRead(1000);
        read(QString::fromUtf8(process.readAll()));
    }
    return process.exitCode();
}

/// winget only prints a table. Its columns start where the words of the header do, whatever
/// the language: name, id, installed version, new version, source.
QJsonArray parse(const QString& text) {
    static const QRegularExpression k_word(u"\\S+(?: \\S+)*"_s);
    static const QRegularExpression k_newline(u"[\\r\\n]+"_s);
    QJsonArray out;
    const auto lines = text.split(k_newline, Qt::SkipEmptyParts);
    QList<qsizetype> columns;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        if (i + 1 < lines.size() && lines[i + 1].startsWith(u"-----")) {
            // Progress spinners come before the header on the same line
            columns.clear();
            for (auto match = k_word.globalMatch(lines[i]); match.hasNext();)
                columns << match.next().capturedStart();
            ++i;
            continue;
        }
        if (columns.size() < 5)
            continue;
        const auto cell = [&](int n) {
            const auto end = n + 1 < columns.size() ? columns[n + 1] - columns[n] : -1;
            return lines[i].mid(columns[n], end).trimmed();
        };
        const auto id = cell(1);
        if (lines[i].size() < columns[3] || id.isEmpty() || id.contains(u' ') || cell(3).isEmpty())
            continue;
        out << QJsonObject{ { u"name"_s, id }, { u"old"_s, cell(2) }, { u"new"_s, cell(3) }, { u"size"_s, 0 },
            { u"repo"_s, cell(4) }, { u"aur"_s, false }, { u"desc"_s, cell(0) } };
    }
    return out;
}

bool refresh(State& state) {
    QString text;
    winget({ u"upgrade"_s, u"--accept-source-agreements"_s, u"--disable-interactivity"_s },
        [&](const QString& part) { text += part; });
    // The exit code is not 0 when there is nothing to update either
    const bool ok = !text.isEmpty();
    state.save({ { u"updates"_s, ok ? parse(text) : state.updates() },
        { u"error"_s, ok ? QString() : u"Couldn't start winget"_s },
        { u"checkedAt"_s, QDateTime::currentSecsSinceEpoch() } });
    return ok;
}

int check() {
    QLockFile lock(folder() + u"/lock"_s);
    lock.setStaleLockTime(0);
    if (!lock.tryLock())
        return 0;
    State state;
    state.save({ { u"phase"_s, u"checking"_s }, { u"current"_s, QJsonArray() }, { u"message"_s, QString() },
        { u"progress"_s, -1 }, { u"error"_s, QString() }, { u"result"_s, QString() } });
    const bool ok = refresh(state);
    state.save({ { u"phase"_s, u"idle"_s } });
    return ok ? 0 : 1;
}

int update(const QString& target) {
    QLockFile lock(folder() + u"/lock"_s);
    lock.setStaleLockTime(0);
    if (!lock.tryLock(120000))
        return 1;
    State state;
    QList<std::pair<QString, QString>> wanted;
    for (const auto& value : state.updates()) {
        const auto item = value.toObject();
        if (target == u"--all" || item.value("name"_L1).toString() == target)
            wanted << std::pair(item.value("name"_L1).toString(), item.value("desc"_L1).toString());
    }
    if (wanted.isEmpty()) {
        state.save({ { u"phase"_s, u"idle"_s }, { u"error"_s, u"Nothing to update. Check for updates again"_s } });
        return 1;
    }

    QFile log(folder() + u"/update.log"_s);
    [[maybe_unused]] const bool logging = log.open(QIODevice::WriteOnly);
    QStringList failed;
    bool reboot = false;
    for (qsizetype i = 0; i < wanted.size(); ++i) {
        const auto& [id, name] = wanted[i];
        const double done = static_cast<double>(i) / static_cast<double>(wanted.size());
        state.save({ { u"phase"_s, u"updating"_s }, { u"current"_s, QJsonArray{ id } }, { u"error"_s, QString() },
            { u"result"_s, QString() }, { u"message"_s, u"Updating %1…"_s.arg(name) },
            { u"progress"_s, wanted.size() > 1 ? done : -1 } });
        const int code = winget({ u"upgrade"_s, u"--id"_s, id, u"--exact"_s, u"--silent"_s, u"--accept-package-agreements"_s,
                                    u"--accept-source-agreements"_s, u"--disable-interactivity"_s },
            [&](const QString& part) { log.write(part.toUtf8()); });
        const auto result = static_cast<quint32>(code);
        const bool needsReboot = result == 0x8A150109 || result == 0x8A15010A; // INSTALL_REBOOT_REQUIRED_*
        reboot |= needsReboot;
        if (code != 0 && !needsReboot) {
            log.write(u"%1 failed with 0x%2\n"_s.arg(id).arg(result, 0, 16).toUtf8());
            failed << name;
        }
    }
    refresh(state);
    const auto count = wanted.size() - failed.size();
    const auto result = count == 0                          ? QString()
                        : wanted.size() == 1 ? u"%1 updated"_s.arg(wanted.first().second)
                                             : u"%1 package%2 updated"_s.arg(count).arg(count == 1 ? u""_s : u"s"_s);
    const auto error = failed.isEmpty() ? QString() : u"Couldn't update "_s + failed.join(u", "_s);
    state.save({ { u"phase"_s, u"idle"_s }, { u"current"_s, QJsonArray() }, { u"message"_s, QString() },
        { u"progress"_s, -1 }, { u"result"_s, result }, { u"error"_s, error }, { u"reboot"_s, reboot } });
    return failed.isEmpty() ? 0 : 1;
}

} // namespace

int updates(const QStringList& args) {
    static const QRegularExpression k_package(u"^[A-Za-z0-9][A-Za-z0-9._+-]*$"_s);
    const auto verb = args.value(0);
    const auto package = args.value(1);
    if (verb == u"check")
        return check();
    if (verb == u"update" && (package == u"--all" || k_package.match(package).hasMatch()))
        return update(package);
    if (verb == u"terminal" && (package.isEmpty() || k_package.match(package).hasMatch())) {
        QStringList command{ u"new-tab"_s, u"--title"_s, u"Updates"_s, u"cmd"_s, u"/k"_s, u"winget"_s, u"upgrade"_s };
        command << (package.isEmpty() ? QStringList{ u"--all"_s } : QStringList{ u"--id"_s, package, u"--exact"_s });
        return QProcess::startDetached(u"wt.exe"_s, command) ? 0 : 1;
    }
    fputs("caelestia updates check | update --all | update <package> | terminal [package]\n", stderr);
    return 1;
}
