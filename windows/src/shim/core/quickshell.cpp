#include "quickshell.hpp"

#include <qclipboard.h>
#include <qcoreapplication.h>
#include <qguiapplication.h>

#include "commands.hpp"
#include "generation.hpp"
#include "icons.hpp"
#include "winutil.hpp"

QuickshellSettings* QuickshellSettings::instance() {
    static auto* const s_instance = new QuickshellSettings;
    return s_instance;
}

QuickshellGlobal::QuickshellGlobal(QObject* parent)
    : QObject(parent) {
    connect(ScreenTracker::instance(), &ScreenTracker::screensChanged, this, &QuickshellGlobal::screensChanged);
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &QuickshellGlobal::clipboardTextChanged);
}

int QuickshellGlobal::processId() {
    return static_cast<int>(QCoreApplication::applicationPid());
}

QQmlListProperty<QuickshellScreenInfo> QuickshellGlobal::screens() {
    using List = QQmlListProperty<QuickshellScreenInfo>;
    return List(
        this, nullptr, [](List*) { return ScreenTracker::instance()->screens.size(); },
        [](List*, qsizetype index) { return ScreenTracker::instance()->screens.at(index); });
}

QString QuickshellGlobal::shellDir() {
    return caelestia::win::shareDir();
}

QString QuickshellGlobal::clipboardText() {
    return QGuiApplication::clipboard()->text();
}

void QuickshellGlobal::setClipboardText(const QString& text) {
    QGuiApplication::clipboard()->setText(text);
}

void QuickshellGlobal::reload(bool) {
    execDetached({ caelestia::win::cliPath(), QStringLiteral("shell"), QStringLiteral("-r"), QStringLiteral("-d") });
}

QVariant QuickshellGlobal::env(const QString& variable) {
    if (!qEnvironmentVariableIsSet(qUtf8Printable(variable)))
        return QVariant::fromValue(nullptr);
    return qEnvironmentVariable(qUtf8Printable(variable));
}

void QuickshellGlobal::execDetached(const QList<QString>& command) {
    qs::io::process::ProcessContext context;
    context.setCommand(command);
    execDetached(context);
}

void QuickshellGlobal::execDetached(const qs::io::process::ProcessContext& context) {
    caelestia::win::runDetached(
        context.command, context.workingDirectory, context.environment, context.clearEnvironment);
}

QString QuickshellGlobal::iconPath(const QString& icon) {
    return icon.isEmpty() ? QString() : caelestia::win::iconUrl(icon);
}

QString QuickshellGlobal::iconPath(const QString& icon, bool check) {
    return check && !hasThemeIcon(icon) ? QString() : iconPath(icon);
}

QString QuickshellGlobal::iconPath(const QString& icon, const QString& fallback) {
    return iconPath(hasThemeIcon(icon) ? icon : fallback);
}

bool QuickshellGlobal::hasThemeIcon(const QString& icon) {
    return caelestia::win::hasIcon(icon);
}

QString QuickshellGlobal::shellPath(const QString& path) {
    return shellDir() + u'/' + path;
}
