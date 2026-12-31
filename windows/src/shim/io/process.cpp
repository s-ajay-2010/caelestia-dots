#include "process.hpp"

#include <qqmlinfo.h>

#include <windows.h>

#include "winutil.hpp"

namespace win = caelestia::win;

Process::~Process() {
    delete m_job;
    if (m_process) {
        disconnect(m_process, nullptr, this, nullptr);
        connect(m_process, &QProcess::finished, m_process, &QObject::deleteLater);
        m_process->setParent(nullptr);
        m_process->kill();
    }
}

void Process::exec(const QList<QString>& command) {
    qs::io::process::ProcessContext context;
    context.setCommand(command);
    exec(context);
}

void Process::exec(const qs::io::process::ProcessContext& context) {
    setRunning(false);
    if (context.commandSet)
        setCommand(context.command);
    if (context.environmentSet)
        setEnvironment(context.environment);
    if (context.clearEnvironmentSet)
        setClearEnvironment(context.clearEnvironment);
    if (context.workingDirectorySet)
        setWorkingDirectory(context.workingDirectory);
    if (m_command.isEmpty()) {
        qmlWarning(this) << "Cannot start process as command is empty.";
        return;
    }
    setRunning(true);
}

void Process::setRunning(bool running) {
    m_target = running;
    if (running) {
        startIfReady();
    } else if (m_job) {
        m_job->deleteLater();
        disconnect(m_job, nullptr, this, nullptr);
        QMetaObject::invokeMethod(this, [this] { finish(15, QProcess::CrashExit); }, Qt::QueuedConnection);
    } else if (m_process) {
        // Console programs have no window to ask politely
        m_process->terminate();
        m_process->kill();
    }
}

void Process::startIfReady() {
    if (running() || !isPostReload || !m_target || m_command.isEmpty())
        return;
    m_target = false;
    m_out.buffer.clear();
    m_err.buffer.clear();

    if ((m_job = win::builtin(m_command))) {
        m_job->setParent(this);
        connect(m_job, &win::Job::output, this, [this](const QByteArray& data) { feed(m_out, data); });
        connect(m_job, &win::Job::error, this, [this](const QByteArray& data) { feed(m_err, data); });
        connect(m_job, &win::Job::finished, this, [this](int code) { finish(code, QProcess::NormalExit); });
        m_job->start();
        emit runningChanged();
        emit started();
        return;
    }

    const auto command = win::nativeCommand(m_command);
    m_process = new QProcess(this);
    connect(m_process, &QProcess::started, this, [this] {
        emit processIdChanged();
        emit runningChanged();
        emit started();
    });
    connect(m_process, &QProcess::finished, this, &Process::finish);
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        qWarning() << "Process failed to start:" << m_command;
        m_process->deleteLater();
        m_process = nullptr;
        emit runningChanged();
    });
    connect(m_process, &QProcess::readyReadStandardOutput, this,
        [this] { feed(m_out, m_process->readAllStandardOutput()); });
    connect(m_process, &QProcess::readyReadStandardError, this,
        [this] { feed(m_err, m_process->readAllStandardError()); });
    if (!m_out.parser)
        m_process->setStandardOutputFile(QProcess::nullDevice());
    if (!m_err.parser)
        m_process->setStandardErrorFile(QProcess::nullDevice());
    if (!m_stdin)
        m_process->setStandardInputFile(QProcess::nullDevice());
    win::hideConsole(*m_process);
    win::setupProcess(*m_process, m_directory, m_environment, m_clear);
    m_process->start(command.program, command.arguments);
}

void Process::feed(Stream& stream, QByteArray data) {
    if (stream.parser)
        stream.parser->parseBytes(data, stream.buffer);
}

void Process::finish(int code, QProcess::ExitStatus status) {
    if (m_process) {
        disconnect(m_process, nullptr, this, nullptr);
        feed(m_out, m_process->readAllStandardOutput());
        feed(m_err, m_process->readAllStandardError());
        m_process->deleteLater();
        m_process = nullptr;
    }
    if (m_job) {
        disconnect(m_job, nullptr, this, nullptr);
        m_job->deleteLater();
        m_job = nullptr;
    }
    for (auto* const stream : { &m_out, &m_err }) {
        if (stream->parser)
            stream->parser->streamEnded(stream->buffer);
        stream->buffer.clear();
    }
    emit exited(code, status);
    emit runningChanged();
    emit processIdChanged();
    startIfReady();
}

void Process::signal(int signal) {
    if (signal == 2 || signal == 9 || signal == 15)
        setRunning(false);
}

void Process::write(const QString& data) {
    if (m_process)
        m_process->write(data.toUtf8());
    else if (m_job)
        m_job->write(data.toUtf8());
}

void Process::startDetached() {
    win::runDetached(m_command, m_directory, m_environment, m_clear);
}

QVariant Process::processId() const {
    return m_process ? QVariant::fromValue(m_process->processId()) : QVariant::fromValue(nullptr);
}

void Process::setCommand(const QStringList& command) {
    if (command == m_command)
        return;
    m_command = command;
    emit commandChanged();
    startIfReady();
}

void Process::setWorkingDirectory(const QString& directory) {
    if (directory == m_directory)
        return;
    m_directory = directory;
    emit workingDirectoryChanged();
}

void Process::setEnvironment(const QVariantHash& environment) {
    if (environment == m_environment)
        return;
    m_environment = environment;
    emit environmentChanged();
}

void Process::setClearEnvironment(bool clear) {
    if (clear == m_clear)
        return;
    m_clear = clear;
    emit environmentChanged();
}

void Process::setStdoutParser(DataStreamParser* parser) {
    if (parser == m_out.parser)
        return;
    m_out.parser = parser;
    emit stdoutParserChanged();
}

void Process::setStderrParser(DataStreamParser* parser) {
    if (parser == m_err.parser)
        return;
    m_err.parser = parser;
    emit stderrParserChanged();
}

void Process::setStdinEnabled(bool enabled) {
    if (enabled == m_stdin)
        return;
    m_stdin = enabled;
    if (!enabled && m_process)
        m_process->closeWriteChannel();
    emit stdinEnabledChanged();
}
