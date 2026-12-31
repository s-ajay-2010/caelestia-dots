#pragma once

#include <qpointer.h>
#include <qprocess.h>
#include <qqmlintegration.h>
#include <qvariant.h>

#include "commands.hpp"
#include "datastream.hpp"
#include "quickshell.hpp"
#include "reload.hpp"

// stdio.h has these as macros, and they are property names here
#undef stdin
#undef stdout
#undef stderr

/// Same interface as Quickshell's Process. Commands with a built-in replacement run inside the shell.
class Process : public PostReloadHook {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(QVariant processId READ processId NOTIFY processIdChanged)
    Q_PROPERTY(QList<QString> command READ command WRITE setCommand NOTIFY commandChanged)
    Q_PROPERTY(QString workingDirectory READ workingDirectory WRITE setWorkingDirectory NOTIFY workingDirectoryChanged)
    Q_PROPERTY(QVariantHash environment READ environment WRITE setEnvironment NOTIFY environmentChanged)
    Q_PROPERTY(bool clearEnvironment READ clearEnvironment WRITE setClearEnvironment NOTIFY environmentChanged)
    Q_PROPERTY(DataStreamParser* stdout READ stdoutParser WRITE setStdoutParser NOTIFY stdoutParserChanged)
    Q_PROPERTY(DataStreamParser* stderr READ stderrParser WRITE setStderrParser NOTIFY stderrParserChanged)
    Q_PROPERTY(bool stdinEnabled READ stdinEnabled WRITE setStdinEnabled NOTIFY stdinEnabledChanged)

public:
    explicit Process(QObject* parent = nullptr)
        : PostReloadHook(parent) {}
    ~Process() override;

    void onPostReload() override { startIfReady(); }

    Q_INVOKABLE void exec(const QList<QString>& command);
    Q_INVOKABLE void exec(const qs::io::process::ProcessContext& context);
    Q_INVOKABLE void signal(int signal);
    Q_INVOKABLE void write(const QString& data);
    Q_INVOKABLE void startDetached();

    [[nodiscard]] bool running() const { return m_process || m_job; }
    void setRunning(bool running);
    [[nodiscard]] QVariant processId() const;
    [[nodiscard]] QStringList command() const { return m_command; }
    void setCommand(const QStringList& command);
    [[nodiscard]] QString workingDirectory() const { return m_directory; }
    void setWorkingDirectory(const QString& directory);
    [[nodiscard]] QVariantHash environment() const { return m_environment; }
    void setEnvironment(const QVariantHash& environment);
    [[nodiscard]] bool clearEnvironment() const { return m_clear; }
    void setClearEnvironment(bool clear);
    [[nodiscard]] DataStreamParser* stdoutParser() const { return m_out.parser; }
    void setStdoutParser(DataStreamParser* parser);
    [[nodiscard]] DataStreamParser* stderrParser() const { return m_err.parser; }
    void setStderrParser(DataStreamParser* parser);
    [[nodiscard]] bool stdinEnabled() const { return m_stdin; }
    void setStdinEnabled(bool enabled);

signals:
    void started();
    void exited(int exitCode, QProcess::ExitStatus exitStatus);
    void runningChanged();
    void processIdChanged();
    void commandChanged();
    void workingDirectoryChanged();
    void environmentChanged();
    void stdoutParserChanged();
    void stderrParserChanged();
    void stdinEnabledChanged();

private:
    struct Stream {
        QPointer<DataStreamParser> parser;
        QByteArray buffer;
    };
    void startIfReady();
    void feed(Stream& stream, QByteArray data);
    void finish(int code, QProcess::ExitStatus status);

    QProcess* m_process = nullptr;
    caelestia::win::Job* m_job = nullptr;
    QStringList m_command;
    QString m_directory;
    QVariantHash m_environment;
    Stream m_out;
    Stream m_err;
    bool m_target = false;
    bool m_stdin = false;
    bool m_clear = false;
};
