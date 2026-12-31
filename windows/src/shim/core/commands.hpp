#pragma once

#include <qobject.h>
#include <qstringlist.h>
#include <qvariant.h>

#include <functional>

class QProcess;

namespace caelestia::win {

/// A command the shell answers itself instead of starting a program. The config calls
/// Linux tools like nmcli and brightnessctl, and these stand in for them.
class Job : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;
    /// Called after the receiver has connected its signals.
    virtual void start() = 0;
    virtual void write(const QByteArray&) {}

signals:
    void output(const QByteArray& data);
    void error(const QByteArray& data);
    void finished(int code);
};

/// Finishes right away with this output.
[[nodiscard]] Job* reply(const QByteArray& output, int code = 0);
/// Runs the function on another thread and finishes with what it returns.
struct Result {
    QByteArray output;
    int code = 0;
    QByteArray error = {};
};
[[nodiscard]] Job* work(std::function<Result()> function);

/// argv includes the program name. Return nullptr to leave the command alone.
using JobFactory = std::function<Job*(const QStringList& argv)>;
void registerCommand(const QString& program, JobFactory factory);
[[nodiscard]] Job* builtin(const QStringList& argv);

/// Maps a command to something Windows can start: "xdg-open x" to explorer, sh to an
/// installed bash and so on.
struct NativeCommand {
    QString program;
    QStringList arguments;
    bool console = false; // Wants a window of its own
};
[[nodiscard]] NativeCommand nativeCommand(const QStringList& argv);
void setupProcess(QProcess& process, const QString& directory, const QVariantHash& environment, bool clear);

void runDetached(const QStringList& argv, const QString& directory = {}, const QVariantHash& environment = {},
    bool clear = false);
/// Opens a link or file with its default app.
void openUrl(const QString& target);

} // namespace caelestia::win
