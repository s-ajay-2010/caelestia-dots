#pragma once

#include <qrect.h>
#include <qstring.h>
#include <qstringlist.h>
#include <qurl.h>

class QProcess;

#ifndef SIGINT
#define SIGINT 2
#endif
#ifndef SIGUSR2
#define SIGUSR2 12
#endif

namespace caelestia::win {

/// HOME and the XDG folders, the app's own bin folder on PATH, and the default wallpaper.
/// Shared by the shell and the command line tool.
void setupEnvironment();
/// Folder with the shell's QML, icons and wallpaper, next to the executable.
[[nodiscard]] QString shareDir();
/// The program a window belongs to, empty when Windows does not tell
[[nodiscard]] QString processPath(quintptr window);
/// Pipe name for a local server, unique to this user session.
[[nodiscard]] QString pipeName(const QString& name);

/// Held by the running shell. Test runs have one of their own, so that they can run next to it.
[[nodiscard]] const wchar_t* shellMutex();
/// Is this a test run while the installed shell is there? The tray and the edges of the screen stay with that one then
[[nodiscard]] bool besideShell();

/// "C:/x" parses as a URL with the scheme "c". This gives file:///C:/x instead and
/// leaves every other URL alone.
[[nodiscard]] QUrl localUrl(const QUrl& url);
[[nodiscard]] QUrl localUrl(const QString& source);

/// Hides the console window that a detached console program would open.
void hideConsole(QProcess& proc);

/// Start time of a running process, or -1. Pairs with the pid to spot reused ids.
[[nodiscard]] qint64 processStart(qint64 pid);

/// The recorder runs inside `caelestia record-host`, which these control by event.
[[nodiscard]] QString cliPath();
[[nodiscard]] bool signalRecorder(qint64 pid, bool stop);
[[nodiscard]] QString recorderEvent(qint64 pid, bool stop);

/// Physical disk behind a volume, e.g. "Disk 0"; empty for network drives and the like.
[[nodiscard]] QString physicalDisk(const QString& rootPath);

[[nodiscard]] QString gpuName();
/// The part of a monitor that is left for windows
[[nodiscard]] QRect workArea(const QRect& screen);

/// The connector's name as on Linux ("eDP-1", "HDMI-A-1") for "\\\\.\\DISPLAY1". Unlike the
/// number of the display, it stays the same when screens come and go.
QString connectorName(const QString& device);

} // namespace caelestia::win
