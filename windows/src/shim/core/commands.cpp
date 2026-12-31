#include "commands.hpp"

#include <qcoreapplication.h>
#include <qdir.h>
#include <qfileinfo.h>
#include <qhash.h>
#include <qloggingcategory.h>
#include <qpointer.h>
#include <qprocess.h>
#include <qstandardpaths.h>
#include <qthreadpool.h>
#include <qtimer.h>
#include <qurl.h>

#include <windows.h>
#include <shellapi.h>

#include "winutil.hpp"

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;

namespace {

Q_LOGGING_CATEGORY(lcCommand, "caelestia.win.command", QtInfoMsg)

QHash<QString, JobFactory>& factories() {
    static QHash<QString, JobFactory> s_factories;
    return s_factories;
}

class ReplyJob : public Job {
public:
    ReplyJob(QByteArray output, int code)
        : m_output(std::move(output))
        , m_code(code) {}
    void start() override {
        QTimer::singleShot(0, this, [this] {
            if (!m_output.isEmpty())
                emit output(m_output);
            emit finished(m_code);
        });
    }

private:
    QByteArray m_output;
    int m_code;
};

class WorkJob : public Job {
public:
    explicit WorkJob(std::function<Result()> function)
        : m_function(std::move(function)) {}
    void start() override {
        const QPointer<Job> self(this);
        QThreadPool::globalInstance()->start([self, function = m_function] {
            const auto result = function();
            QMetaObject::invokeMethod(
                qApp,
                [self, result] {
                    if (!self)
                        return;
                    if (!result.output.isEmpty())
                        emit self->output(result.output);
                    if (self && !result.error.isEmpty())
                        emit self->error(result.error);
                    if (self)
                        emit self->finished(result.code);
                },
                Qt::QueuedConnection);
        });
    }

private:
    std::function<Result()> m_function;
};

/// A bash to run small scripts with: MSYS2's or the one that comes with Git
QString findShell() {
    static const auto s_shell = [] {
        for (const auto& path : { u"C:/msys64/usr/bin/bash.exe"_s, u"C:/Program Files/Git/bin/bash.exe"_s,
                 QDir::homePath() + u"/AppData/Local/Programs/Git/bin/bash.exe"_s }) {
            if (QFileInfo::exists(path))
                return path;
        }
        return QString();
    }();
    return s_shell;
}

QString programName(const QString& program) {
    auto name = QDir::fromNativeSeparators(program).section(u'/', -1).toLower();
    if (name.endsWith(u".exe"))
        name.chop(4);
    return name;
}

} // namespace

Job* reply(const QByteArray& output, int code) {
    return new ReplyJob(output, code);
}

Job* work(std::function<Result()> function) {
    return new WorkJob(std::move(function));
}

void registerCommand(const QString& program, JobFactory factory) {
    factories().insert(program, std::move(factory));
}

Job* builtin(const QStringList& argv) {
    if (argv.isEmpty())
        return nullptr;
    const auto factory = factories().constFind(programName(argv.first()));
    return factory == factories().cend() ? nullptr : (*factory)(argv);
}

NativeCommand nativeCommand(const QStringList& argv) {
    NativeCommand out{ .program = argv.first(), .arguments = argv.sliced(1) };
    const auto name = programName(out.program);

    if (name == u"caelestia") {
        out.program = cliPath();
    } else if (name == u"sh" || name == u"bash") {
        if (const auto shell = findShell(); !shell.isEmpty())
            out.program = shell;
    } else if (name == u"wt" || name == u"windowsterminal" || name == u"foot" || name == u"kitty") {
        // Terminals of the Linux config
        out.program = u"wt.exe"_s;
        out.console = true;
    } else if (name == u"explorer" || name == u"hyprfm" || name == u"thunar" || name == u"nautilus" || name == u"dolphin") {
        out.program = u"explorer.exe"_s;
        for (auto& argument : out.arguments) {
            // A file manager shows files, while Explorer alone would open them
            const QFileInfo info(argument);
            if (info.exists())
                argument = (info.isFile() ? u"/select,"_s : QString()) + QDir::toNativeSeparators(argument);
        }
    } else {
        // A script next to its interpreter's file type
        const QFileInfo info(out.program);
        const auto suffix = info.suffix().toLower();
        if (suffix == u"ps1") {
            out.arguments = QStringList{ u"-NoProfile"_s, u"-ExecutionPolicy"_s, u"Bypass"_s, u"-File"_s, out.program } +
                            out.arguments;
            out.program = QStandardPaths::findExecutable(u"pwsh"_s);
            if (out.program.isEmpty())
                out.program = u"powershell.exe"_s;
        }
    }
    return out;
}

void setupProcess(QProcess& process, const QString& directory, const QVariantHash& environment, bool clear) {
    const auto system = QProcessEnvironment::systemEnvironment();
    auto env = clear ? QProcessEnvironment() : system;
    if (clear) {
        // Without these almost nothing starts
        for (const auto& name : { u"SystemRoot"_s, u"PATH"_s, u"TEMP"_s, u"USERPROFILE"_s })
            env.insert(name, system.value(name));
    }
    for (auto it = environment.cbegin(); it != environment.cend(); ++it) {
        if (it->isNull())
            env.remove(it.key());
        else
            env.insert(it.key(), it->toString());
    }
    process.setProcessEnvironment(env);
    if (!directory.isEmpty())
        process.setWorkingDirectory(directory);
}

void openUrl(const QString& target) {
    const auto native = target.startsWith(u"file:") ? QDir::toNativeSeparators(QUrl(target).toLocalFile()) : target;
    ShellExecuteW(
        nullptr, nullptr, reinterpret_cast<const wchar_t*>(native.utf16()), nullptr, nullptr, SW_SHOWNORMAL);
}

void runDetached(const QStringList& argv, const QString& directory, const QVariantHash& environment, bool clear) {
    if (argv.isEmpty())
        return;
    if (auto* const job = builtin(argv)) {
        job->setParent(qApp);
        QObject::connect(job, &Job::finished, job, [job, argv](int code) {
            if (code != 0)
                qCWarning(lcCommand) << argv.first() << "failed with" << code;
            job->deleteLater();
        });
        job->start();
        return;
    }

    if (argv.size() > 1 && programName(argv.first()) == u"xdg-open") {
        openUrl(argv[1].contains(u"://") || argv[1].startsWith(u"file:") ? argv[1] : QDir::toNativeSeparators(argv[1]));
        return;
    }

    const auto command = nativeCommand(argv);
    QProcess process;
    process.setProgram(command.program);
    process.setArguments(command.arguments);
    if (!command.console)
        hideConsole(process);
    setupProcess(process, directory.isEmpty() ? QDir::homePath() : directory, environment, clear);
    process.setStandardInputFile(QProcess::nullDevice());
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    if (process.startDetached())
        return;

    // App aliases, store apps and anything else only the Windows shell can find
    QStringList quoted;
    for (const auto& argument : command.arguments)
        quoted << (argument.contains(u' ') ? u'"' + argument + u'"' : argument);
    const auto arguments = quoted.join(u' ');
    const auto result = reinterpret_cast<INT_PTR>(
        ShellExecuteW(nullptr, nullptr, reinterpret_cast<const wchar_t*>(command.program.utf16()),
            reinterpret_cast<const wchar_t*>(arguments.utf16()), nullptr, SW_SHOWNORMAL));
    if (result <= 32)
        qCWarning(lcCommand) << "Unable to start" << argv;
}

} // namespace caelestia::win
