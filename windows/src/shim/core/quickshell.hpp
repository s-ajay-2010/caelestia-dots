#pragma once

#include <qobject.h>
#include <qprocess.h>
#include <qqmlintegration.h>
#include <qqmllist.h>
#include <qvariant.h>

#include "reload.hpp"
#include "screen.hpp"

namespace qs::io::process {

class ProcessContext {
    Q_GADGET
    QML_STRUCTURED_VALUE
    QML_VALUE_TYPE(processContext)
    Q_PROPERTY(QList<QString> command MEMBER command WRITE setCommand)
    Q_PROPERTY(QVariantHash environment MEMBER environment WRITE setEnvironment)
    Q_PROPERTY(bool clearEnvironment MEMBER clearEnvironment WRITE setClearEnvironment)
    Q_PROPERTY(QString workingDirectory MEMBER workingDirectory WRITE setWorkingDirectory)
    Q_PROPERTY(bool unbindStdout MEMBER unbindStdout)

public:
    void setCommand(const QStringList& value) {
        command = value;
        commandSet = true;
    }
    void setEnvironment(const QVariantHash& value) {
        environment = value;
        environmentSet = true;
    }
    void setClearEnvironment(bool value) {
        clearEnvironment = value;
        clearEnvironmentSet = true;
    }
    void setWorkingDirectory(const QString& value) {
        workingDirectory = value;
        workingDirectorySet = true;
    }

    QStringList command;
    QVariantHash environment;
    bool clearEnvironment = false;
    QString workingDirectory;
    bool unbindStdout = true;
    bool commandSet = false;
    bool environmentSet = false;
    bool clearEnvironmentSet = false;
    bool workingDirectorySet = false;
};

} // namespace qs::io::process

class QuickshellSettings : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("singleton")
    Q_PROPERTY(QString workingDirectory MEMBER workingDirectory NOTIFY changed)
    Q_PROPERTY(bool watchFiles MEMBER watchFiles NOTIFY changed)

public:
    static QuickshellSettings* instance();
    QString workingDirectory;
    bool watchFiles = false;

signals:
    void changed();
};

class QuickshellGlobal : public QObject {
    Q_OBJECT
    QML_SINGLETON
    QML_NAMED_ELEMENT(Quickshell)

    Q_PROPERTY(int processId READ processId CONSTANT)
    Q_PROPERTY(QQmlListProperty<QuickshellScreenInfo> screens READ screens NOTIFY screensChanged)
    Q_PROPERTY(QString shellDir READ shellDir CONSTANT)
    Q_PROPERTY(QString shellRoot READ shellDir CONSTANT)
    Q_PROPERTY(QString configDir READ shellDir CONSTANT)
    Q_PROPERTY(QString clipboardText READ clipboardText WRITE setClipboardText NOTIFY clipboardTextChanged)

public:
    explicit QuickshellGlobal(QObject* parent = nullptr);

    [[nodiscard]] static int processId();
    QQmlListProperty<QuickshellScreenInfo> screens();
    [[nodiscard]] static QString shellDir();
    [[nodiscard]] static QString clipboardText();
    static void setClipboardText(const QString& text);

    Q_INVOKABLE void reload(bool hard);
    Q_INVOKABLE static QVariant env(const QString& variable);
    // The list overload has to come first, or QML converts lists to an empty context
    Q_INVOKABLE static void execDetached(const QList<QString>& command);
    Q_INVOKABLE static void execDetached(const qs::io::process::ProcessContext& context);
    Q_INVOKABLE static QString iconPath(const QString& icon);
    Q_INVOKABLE static QString iconPath(const QString& icon, bool check);
    Q_INVOKABLE static QString iconPath(const QString& icon, const QString& fallback);
    Q_INVOKABLE static bool hasThemeIcon(const QString& icon);
    Q_INVOKABLE static QString shellPath(const QString& path);
    Q_INVOKABLE void inhibitReloadPopup() {}

signals:
    void lastWindowClosed();
    void reloadCompleted();
    void reloadFailed(const QString& errorString);
    void screensChanged();
    void clipboardTextChanged();
};

class ShellRoot : public ReloadPropagator {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QuickshellSettings* settings READ settings CONSTANT)

public:
    explicit ShellRoot(QObject* parent = nullptr)
        : ReloadPropagator(parent) {}
    [[nodiscard]] static QuickshellSettings* settings() { return QuickshellSettings::instance(); }
};
