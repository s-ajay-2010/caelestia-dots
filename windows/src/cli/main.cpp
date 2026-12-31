#include <qclipboard.h>
#include <qdatetime.h>
#include <qdir.h>
#include <qfileinfo.h>
#include <qguiapplication.h>
#include <qimage.h>
#include <qjsonarray.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qlocalsocket.h>
#include <qprocess.h>
#include <qscreen.h>
#include <qstandardpaths.h>
#include <qthread.h>

#include <windows.h>
#include <tlhelp32.h>

#include <caelestia/screenshot/screenshot.hpp>
#include <caelestia/config/config.hpp>
#include <caelestia/ipc/client.hpp>
#include <caelestia/record/record.hpp>
#include <caelestia/scheme/scheme.hpp>
#include <caelestia/theme/theme.hpp>
#include <caelestia/wallpaper/wallpaper.hpp>

#include <cstdio>
#include <functional>

#include "browser.hpp"
#include "browserhost.hpp"
#include "gcal.hpp"
#include "recordhost.hpp"
#include "reserve.hpp"
#include "reviews.hpp"
#include "touchpad.hpp"
#include "updates.hpp"
#include "winutil.hpp"

using namespace Qt::StringLiterals;
using namespace caelestia;

namespace {

constexpr auto k_usage = R"(Usage: caelestia <command>

  shell [start|stop|-r]                 start, stop or restart the shell
  shell ipc list                        list what the shell can be told to do
  shell ipc <target> <function> [args]  e.g. shell ipc drawers toggle dashboard
  scheme [get|list|set <name> [flavour] [light|dark]]
  wallpaper [get|set <file>]
  screenshot [region] [-e]              -e opens the editor
  gcal [auth|sync]                      sign in to Google Calendar, or fetch it now
  reviews                               count the reviews that are waiting
  browser [register|stop]               the connection to the browser extension
  record [start|stop|toggle|toggle-pause] [region] [-s]   -s records the sound too
)";

int print(const QString& text, int code = 0) {
    auto* const stream = code == 0 ? stdout : stderr;
    fputs((text.endsWith(u'\n') || text.isEmpty() ? text : text + u'\n').toUtf8().constData(), stream);
    return code;
}

/// Asks the running shell. Nothing if there is none.
std::optional<QJsonObject> ask(const QJsonObject& request) {
    QLocalSocket socket;
    socket.connectToServer(win::pipeName(u"caelestia-ipc"_s));
    if (!socket.waitForConnected(1000))
        return {};
    socket.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
    QByteArray answer;
    while (!answer.contains('\n') && socket.waitForReadyRead(5000))
        answer += socket.readAll();
    return QJsonDocument::fromJson(answer).object();
}

void notify(const QString& summary, const QString& body, const QString& icon = {}) {
    ask({ { u"notify"_s, QJsonObject{ { u"summary"_s, summary }, { u"body"_s, body }, { u"icon"_s, icon } } } });
}

bool shellRunning() {
    HANDLE mutex = OpenMutexW(SYNCHRONIZE, FALSE, win::shellMutex());
    if (mutex)
        CloseHandle(mutex);
    return mutex;
}

QString shellPath() {
    return QCoreApplication::applicationDirPath() + u"/caelestia-shell.exe"_s;
}

int stopShell() {
    if (!shellRunning())
        return 0;
    ask({ { u"quit"_s, true } });
    for (int i = 0; i < 50 && shellRunning(); ++i)
        QThread::msleep(100);
    if (!shellRunning())
        return 0;
    // It hangs, so end the process. Only ours, by its full path
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    for (BOOL ok = Process32FirstW(snapshot, &entry); ok; ok = Process32NextW(snapshot, &entry)) {
        HANDLE process = OpenProcess(PROCESS_TERMINATE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, entry.th32ProcessID);
        if (!process)
            continue;
        wchar_t path[MAX_PATH * 2];
        DWORD size = std::size(path);
        if (QueryFullProcessImageNameW(process, 0, path, &size) &&
            QDir::fromNativeSeparators(QString::fromWCharArray(path)).compare(shellPath(), Qt::CaseInsensitive) == 0)
            TerminateProcess(process, 1);
        CloseHandle(process);
    }
    CloseHandle(snapshot);
    QThread::msleep(300);
    win::restoreTaskbar();
    win::restoreWindowsSwipes();
    return shellRunning() ? 1 : 0;
}

int startShell() {
    if (shellRunning())
        return print(u"The shell is already running"_s, 1);
    return QProcess::startDetached(shellPath(), {}, QDir::homePath()) ? 0 : 1;
}

/// Puts the taskbar back once the shell is gone, however it went.
int watch(qint64 pid) {
    HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    if (process) {
        WaitForSingleObject(process, INFINITE);
        CloseHandle(process);
    }
    // Long enough for a restart
    QThread::msleep(1500);
    if (!shellRunning()) {
        win::restoreTaskbar();
        win::restoreWindowsSwipes();
        win::stopTiler();
    }
    return 0;
}

int shell(const QStringList& args) {
    const auto verb = args.value(0);
    if (verb == u"ipc") {
        const bool list = args.size() < 2 || args.value(1) == u"list";
        const auto answer = ask(list ? QJsonObject{ { u"list"_s, true } }
                                     : QJsonObject{ { u"target"_s, args.value(1) }, { u"function"_s, args.value(2) },
                                           { u"args"_s, QJsonArray::fromStringList(args.sliced(std::min<qsizetype>(3, args.size()))) } });
        if (!answer)
            return print(u"The shell is not running"_s, 1);
        return print(answer->value(u"text"_s).toString(), answer->value(u"ok"_s).toBool() ? 0 : 1);
    }
    if (args.contains(u"-r"_s) || verb == u"restart") {
        stopShell();
        return startShell();
    }
    if (verb == u"stop" || verb == u"kill" || args.contains(u"-k"_s))
        return stopShell();
    return startShell();
}

QString recordingPath() {
    return config::Config::instance().paths().recordingsDir() + u"/recording_"_s +
           QDateTime::currentDateTime().toString(u"yyyyMMdd_HH-mm-ss"_s) + u".mp4"_s;
}

int startRecording(const QStringList& args) {
    record::Options options;
    options.output = recordingPath();
    options.audio = args.contains(u"-s"_s) || args.contains(u"--sound"_s);
    if (args.contains(u"region"_s)) {
        const auto picked = ipc::pickRegion();
        const auto* const area = std::get_if<QRect>(&picked);
        if (!area)
            return std::get<ipc::Error>(picked) == ipc::Error::Cancelled ? 0 : print(u"Could not select a region"_s, 1);
        options.region = u"%1x%2+%3+%4"_s.arg(area->width()).arg(area->height()).arg(area->x()).arg(area->y());
    }
    if (!record::start(options)) {
        notify(u"Recording failed"_s, u"The recorder did not start."_s);
        return 1;
    }
    return 0;
}

int stopRecording() {
    const auto file = record::stop();
    if (!file)
        return 1;
    notify(u"Recording saved"_s, QDir::toNativeSeparators(*file));
    return print(*file);
}

int recording(const QStringList& args) {
    const auto verb = args.value(0);
    if (verb == u"stop")
        return stopRecording();
    if (verb == u"toggle-pause" || verb == u"pause" || verb == u"resume")
        return record::togglePause() ? 0 : 1;
    if (verb == u"start")
        return startRecording(args);
    return record::state().running ? stopRecording() : startRecording(args);
}

/// Into the screenshots folder, and unless it's there already into the clipboard.
int keepScreenshot(const QString& cached, bool copied) {
    const auto dir = config::Config::instance().paths().screenshotsDir();
    const auto file = dir + u"/screenshot_"_s + QDateTime::currentDateTime().toString(u"yyyyMMdd_HH-mm-ss"_s) + u".png"_s;
    if (!QDir().mkpath(dir) || !QFile::copy(cached, file))
        return print(u"Could not save to %1"_s.arg(QDir::toNativeSeparators(dir)), 1);
    if (!copied)
        QGuiApplication::clipboard()->setImage(QImage(cached));
    notify(u"Screenshot saved"_s, QDir::toNativeSeparators(file), file);
    return print(QDir::toNativeSeparators(file));
}

int takeScreenshot(const QStringList& args) {
    const bool edit = args.contains(u"-e"_s) || args.contains(u"--edit"_s);
    if (!edit && !args.contains(u"region"_s)) {
        // Nothing to choose, so the shell isn't needed
        const auto image = screenshot::capture(QGuiApplication::primaryScreen()).result();
        const auto file = image.isNull() ? QString() : screenshot::cache(image).result();
        if (file.isEmpty())
            return print(u"The screenshot failed"_s, 1);
        return keepScreenshot(file, false);
    }
    const auto result = args.contains(u"region"_s) ? ipc::screenshot(edit)
                                                   : ipc::screenshot(QGuiApplication::primaryScreen()->geometry(), edit);
    if (const auto* const saved = std::get_if<ipc::SaveResult>(&result))
        return keepScreenshot(saved->file, saved->copied);
    switch (std::get<ipc::Error>(result)) {
    case ipc::Error::Cancelled:
        return 0;
    case ipc::Error::NotRunning:
        return print(u"The shell is not running"_s, 1);
    case ipc::Error::Busy:
        return print(u"Another selection is open"_s, 1);
    default:
        return print(u"The screenshot failed"_s, 1);
    }
}

int schemes(const QStringList& args) {
    const auto verb = args.value(0, u"get"_s);
    if (verb == u"list") {
        for (const auto& scheme : scheme::Scheme::all().result()) {
            QStringList flavours;
            for (const auto& flavour : scheme->flavours())
                flavours << flavour.name();
            print(scheme->name() + u": "_s + flavours.join(u", "_s));
        }
        return 0;
    }
    if (verb == u"get") {
        const auto current = scheme::loadStateRef();
        return current ? print(u"%1 %2 %3"_s.arg(current->name, current->flavour, scheme::modeName(current->mode)))
                       : print(u"No scheme set"_s, 1);
    }
    if (verb != u"set")
        return print(QString::fromLatin1(k_usage), 1);

    auto rest = args.sliced(1);
    const auto current = scheme::loadStateRef();
    auto mode = current ? current->mode : scheme::Mode::Dark;
    if (rest.contains(u"light"_s) || rest.contains(u"dark"_s))
        mode = rest.contains(u"light"_s) ? scheme::Mode::Light : scheme::Mode::Dark;
    rest.removeAll(u"light"_s);
    rest.removeAll(u"dark"_s);
    const auto name = rest.value(0, current ? current->name : u"dynamic"_s);

    std::shared_ptr<scheme::Scheme> scheme;
    if (scheme::Scheme::dynamicNames().contains(name))
        scheme = scheme::Scheme::forMedia(name, wallpaper::currentWallpaper()).result();
    else
        scheme = scheme::Scheme::forName(name).result();
    if (!scheme)
        return print(u"There is no scheme \"%1\""_s.arg(name), 1);
    const auto flavour = rest.size() > 1 ? scheme->flavour(rest[1]) : std::optional(scheme->defaultFlavour());
    if (!flavour)
        return print(u"\"%1\" has no flavour \"%2\""_s.arg(name, rest[1]), 1);
    if (!flavour->modes().contains(mode))
        mode = flavour->defaultMode();
    const auto data = flavour->data(mode).result();
    if (!scheme::saveState(data))
        return 1;
    theme::Theme(data).apply().waitForFinished();
    return 0;
}

int wallpapers(const QStringList& args) {
    if (args.value(0) != u"set")
        return print(wallpaper::currentWallpaper());
    const QFileInfo file(args.value(1));
    if (!file.isFile())
        return print(u"There is no file \"%1\""_s.arg(args.value(1)), 1);
    wallpaper::set(file.absoluteFilePath(), config::Config::instance().scheme().smart()).waitForFinished();
    return 0;
}

} // namespace

int main(int argc, char* argv[]) {
    win::setupEnvironment();
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    qputenv("QT_ENABLE_HIGHDPI_SCALING", "0");
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"caelestia"_s);

    const auto args = QGuiApplication::arguments().sliced(1);
    const auto command = args.value(0);
    const auto rest = args.sliced(std::min<qsizetype>(1, args.size()));
    if (command.startsWith(u"chrome-extension://"))
        return browserHost();
    if (command == u"shell")
        return shell(rest);
    if (command == u"record")
        return recording(rest);
    if (command == u"record-host")
        return recordHost(rest);
    if (command == u"screenshot")
        return takeScreenshot(rest);
    if (command == u"scheme")
        return schemes(rest);
    if (command == u"wallpaper")
        return wallpapers(rest);
    if (command == u"updates")
        return updates(rest);
    if (command == u"gcal")
        return gcal(rest);
    if (command == u"reviews")
        return reviews(rest);
    if (command == u"browser") {
        if (rest.value(0) == u"register")
            return win::registerBrowserHost() ? 0 : 1;
        // The browser starts it again after half a minute
        if (rest.value(0) == u"stop")
            return static_cast<void>(win::askBrowser({ { u"type"_s, u"quit"_s } }, 2000)), 0;
    }
    if (command == u"watch")
        return watch(rest.value(0).toLongLong());
    if (command == u"restore-taskbar") {
        win::restoreTaskbar();
        win::restoreWindowsSwipes();
        return 0;
    }
    return print(QString::fromLatin1(k_usage), command.isEmpty() || command == u"help" || command == u"--help" ? 0 : 1);
}
