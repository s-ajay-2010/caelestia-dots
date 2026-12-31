#include <qabstractnativeeventfilter.h>
#include <qdir.h>
#include <qfontdatabase.h>
#include <qfontmetrics.h>
#include <qguiapplication.h>
#include <qloggingcategory.h>
#include <qprocess.h>
#include <qqmlapplicationengine.h>
#include <qqmlcomponent.h>
#include <qqmlcontext.h>
#include <qquickstyle.h>
#include <qquickwindow.h>
#include <qtimer.h>

#include <windows.h>

#include "blur.hpp"
#include "browser.hpp"
#include "builtins.hpp"
#include "generation.hpp"
#include "icons.hpp"
#include "input.hpp"
#include "ipchandler.hpp"
#include "keybinds.hpp"
#include "power.hpp"
#include "procfs.hpp"
#include "reserve.hpp"
#include "testing.hpp"
#include "touchpad.hpp"
#include "windowblur.hpp"
#include "winutil.hpp"
#include "workspaceslide.hpp"

namespace win = caelestia::win;
using namespace Qt::StringLiterals;

namespace {

/// Paths like "C:/x" reach Image and Loader as they are, and look like a URL with the scheme "c".
class LocalPaths : public QQmlAbstractUrlInterceptor {
public:
    QUrl intercept(const QUrl& url, DataType) override { return win::localUrl(url); }
};

/// Qt looks up every monitor again, colour profile included, for each window that hears of a new work area.
/// That adds up to seconds, and nothing here uses Qt's idea of it: see win::workArea().
class IgnoreWorkArea : public QAbstractNativeEventFilter {
public:
    bool nativeEventFilter(const QByteArray&, void* message, qintptr*) override {
        const auto* const msg = static_cast<const MSG*>(message);
        return msg->message == WM_SETTINGCHANGE && msg->wParam == SPI_SETWORKAREA;
    }
};

void setDefault(const char* name, const char* value) {
    if (!qEnvironmentVariableIsSet(name))
        qputenv(name, value);
}

FILE* s_log = nullptr;

void logMessage(QtMsgType type, const QMessageLogContext& context, const QString& text) {
    static const char* const k_names[] = { "DEBUG", "WARN", "ERROR", "FATAL", "INFO" };
    const auto line = u"%1 %2 %3: %4\n"_s
                          .arg(QTime::currentTime().toString(u"HH:mm:ss.zzz"),
                              QString::fromLatin1(k_names[type]).leftJustified(5), QLatin1StringView(context.category), text)
                          .toUtf8();
    fwrite(line.constData(), 1, static_cast<size_t>(line.size()), stderr);
    if (s_log) {
        fwrite(line.constData(), 1, static_cast<size_t>(line.size()), s_log);
        fflush(s_log);
    }
}

} // namespace

int main(int argc, char* argv[]) {
    win::setupEnvironment();

    // One per user session. A second one only reports that
    CreateMutexW(nullptr, FALSE, win::shellMutex());
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        fputs("The shell is already running\n", stderr);
        return 1;
    }

    const auto logDir = qEnvironmentVariable("XDG_STATE_HOME") + u"/caelestia"_s;
    QDir().mkpath(logDir);
    s_log = _wfopen(reinterpret_cast<const wchar_t*>((logDir + u"/shell.log"_s).utf16()), L"wb");
    qInstallMessageHandler(logMessage);

    // The layout is in physical pixels, the same as on Linux at scale 1
    if (const auto scale = qEnvironmentVariable("CAELESTIA_SCALE"); !scale.isEmpty())
        qputenv("QT_SCALE_FACTOR", scale.toUtf8());
    setDefault("QT_ENABLE_HIGHDPI_SCALING", "0");
    setDefault("QT_FONT_DPI", "96");
    // The same text renderer as on Linux. DirectWrite ignores the axes of variable fonts,
    // which the filled icons and the rounded text need
    setDefault("QT_QPA_PLATFORM", "windows:fontengine=freetype");
    setDefault("QSG_RENDER_LOOP", "threaded");
    setDefault("QT_QUICK_FLICKABLE_WHEEL_DECELERATION", "10000");
    setDefault("QSG_RHI_BACKEND", "d3d11");

    QQuickWindow::setDefaultAlphaBuffer(true);
    QQuickStyle::setStyle(u"Basic"_s);
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(u"caelestia-shell"_s);
    QGuiApplication::setDesktopFileName(u"caelestia-shell"_s);
    QGuiApplication::setQuitOnLastWindowClosed(false);
    IgnoreWorkArea ignoreWorkArea;
    app.installNativeEventFilter(&ignoreWorkArea);
    win::installProcFs();
    // Only for this process, so nothing has to be installed
    for (const auto* const folder : { u"/fonts", u"/assets/google-sans-flex" }) {
        for (const auto& font : QDir(win::shareDir() + QString(folder)).entryInfoList({ u"*.ttf"_s })) {
            if (QFontDatabase::addApplicationFont(font.filePath()) < 0)
                qWarning() << "Unable to load" << font.filePath();
        }
    }

    QFont font(u"Google Sans Flex"_s, 12);
    font.setHintingPreference(QFont::PreferVerticalHinting);
    QGuiApplication::setFont(font);
    // Qt goes through all installed fonts at the first character that a font lacks, and again at the first font that
    // does not exist. Each takes up to a second, and better now than halfway through an animation
    QFontMetrics(font).horizontalAdvance(QChar(0x2192));
    QFontMetrics(QFont(u"No such font"_s)).horizontalAdvance(u'a');

    const bool preview = app.arguments().contains(u"--preview"_s);
    win::setPowerActions(!preview);
    if (!preview) {
        QObject::connect(&app, &QCoreApplication::aboutToQuit, &app, [] {
            win::restoreTaskbar();
            win::restoreWindowsSwipes();
        });
    }

    QQmlEngine engine;
    LocalPaths paths;
    engine.addUrlInterceptor(&paths);
    engine.addImageProvider(u"icon"_s, new win::IconProvider);
    engine.addImageProvider(u"blur"_s, new win::BlurProvider);
    engine.addImportPath(QCoreApplication::applicationDirPath() + u"/qml"_s);
    QObject::connect(&engine, &QQmlEngine::quit, &app, &QCoreApplication::quit);

    win::WindowBlur windowBlur(!preview);
    engine.rootContext()->setContextProperty(u"windowBlur"_s, &windowBlur);

    std::optional<win::WorkspaceSlide> slide;
    if (!preview) {
        slide.emplace();
        QObject::connect(&windowBlur, &win::WindowBlur::changed, &*slide,
            [&] { slide->setBlur(windowBlur.enabled() ? windowBlur.wallpaper() : QString()); });
        win::Desktop::instance()->setAnimation([&](const win::WorkspaceSwitch& request) { slide->start(request); });
        win::Desktop::instance()->setRearranging([&](const win::Rearrangement& request) { slide->rearrange(request); });
    }

    win::registerBuiltins();

    auto* const generation = EngineGeneration::instance();
    generation->rootPath = QDir(win::shareDir());

    QQmlComponent component(&engine, QUrl::fromLocalFile(win::shareDir() + u"/shell.qml"_s));
    if (component.isError()) {
        for (const auto& error : component.errors())
            qCritical().noquote() << error.toString();
        return 2;
    }
    auto* const root = component.beginCreate(engine.rootContext());
    if (!root) {
        for (const auto& error : component.errors())
            qCritical().noquote() << error.toString();
        return 2;
    }
    component.completeCreate();
    for (const auto& error : component.errors())
        qWarning().noquote() << error.toString();
    generation->finish(root);
    IpcHandler::listen();
    if (preview) {
        win::startTesting(&engine);
    } else {
        // Brings the taskbar back should this process be killed
        QProcess::startDetached(QCoreApplication::applicationDirPath() + u"/caelestia.exe"_s,
            { u"watch"_s, QString::number(QCoreApplication::applicationPid()) });
        if (!win::registerBrowserHost())
            qWarning() << "The browser extension will not find the shell";
        win::hideTaskbar();
        if (!app.arguments().contains(u"--no-keybinds"_s))
            win::disableWindowsSwipes();
        win::startTiler();
    }
    if (!app.arguments().contains(u"--no-keybinds"_s))
        win::startKeybinds(slide ? &*slide : nullptr);

    const int code = QGuiApplication::exec();
    delete root;
    return code;
}
