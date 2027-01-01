#include "builtins.hpp"
#include "winutil.hpp"

#include <qclipboard.h>
#include <qdir.h>
#include <qfileinfo.h>
#include <qguiapplication.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qjsonarray.h>
#include <qprocess.h>
#include <qregularexpression.h>
#include <qthread.h>
#include <qthreadpool.h>

#include <windows.h>

#include <algorithm>

#include "browser.hpp"
#include "desktop.hpp"
#include "icons.hpp"
#include "input.hpp"
#include "notifications.hpp"
#include "power.hpp"

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;
using qs::service::notifications::NotificationServer;
using qs::service::notifications::NotificationUrgency::Enum;

namespace {

/// The browser window whose tab has this title, or else the one on top. Those on a hidden workspace count too.
quintptr browserWindow(DWORD process, const QString& title) {
    struct Search {
        DWORD process;
        QString title;
        quintptr top = 0;
        quintptr match = 0;
    } search{ process, title };
    EnumWindows(
        [](HWND window, LPARAM param) -> BOOL {
            auto& search = *reinterpret_cast<Search*>(param);
            DWORD process = 0;
            GetWindowThreadProcessId(window, &process);
            wchar_t text[512];
            const auto length = GetWindowTextW(window, text, std::size(text));
            if (process != search.process || length == 0 || !IsWindowVisible(window) || GetWindow(window, GW_OWNER) ||
                (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW))
                return TRUE;
            if (!search.top)
                search.top = reinterpret_cast<quintptr>(window);
            if (!search.title.isEmpty() && QString::fromWCharArray(text, length).startsWith(search.title)) {
                search.match = reinterpret_cast<quintptr>(window);
                return FALSE;
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&search));
    return search.match ? search.match : search.top;
}

/// Switches to a tab that has the page already. Without the extension, or for a new page, it opens in a new one.
void openPage(const QString& url) {
    if (!url.startsWith(u"https://") && !url.startsWith(u"http://"))
        return;
    allowForeground();
    QThreadPool::globalInstance()->start([url] {
        const auto answer = askBrowser({ { u"type"_s, u"open"_s }, { u"url"_s, url } }, 4000);
        const bool done = answer && !answer->contains(u"error"_s);
        if (done)
            QThread::msleep(150); // The window gets the title of the tab a moment later
        QMetaObject::invokeMethod(
            qApp,
            [=] {
                if (!done) {
                    openUrl(url);
                    return;
                }
                const auto window = browserWindow(static_cast<DWORD>(answer->value(u"browser"_s).toInteger()),
                    answer->value(u"title"_s).toString());
                if (!window)
                    return;
                Desktop::instance()->reveal(window);
                takeForeground(window);
            },
            Qt::QueuedConnection);
    });
}

/// The scripts passed to sh are few and always the same, so each is answered here. Any
/// other one still goes to a real bash.
Job* shell(const QStringList& argv) {
    if (argv.value(1) != u"-c")
        return nullptr;
    const auto script = argv.value(2);
    if (script.contains(u"brightnessctl g"))
        return builtin({ u"brightnessctl"_s, u"g"_s });
    if (script.contains(u"asdbctl"))
        return reply({});
    if (script.contains(u"brave-open")) {
        openPage(argv.value(4));
        return reply({});
    }
    if (script.contains(u" gcal ")) {
        runDetached(QStringList{ u"caelestia"_s, u"gcal"_s } + argv.sliced(std::min<qsizetype>(4, argv.size())));
        return reply({});
    }
    if (script.contains(u" ysws-reviews ")) {
        runDetached(QStringList{ u"caelestia"_s, u"reviews"_s } +
                    (argv.size() > 4 ? QStringList{ u"site"_s, argv[4] } : QStringList()));
        return reply({});
    }
    if (script.startsWith(u"test -d /sys/class/net")) {
        return work([names = argv.sliced(4)] {
            QByteArray out;
            for (const auto& name : names) {
                if (isPhysicalInterface(name))
                    out += name.toUtf8() + '\n';
            }
            return Result{ .output = out };
        });
    }
    static const QRegularExpression k_interface(u"/sys/class/net/(.+?)/(speed|statistics/[rt]x_bytes)"_s);
    if (script.startsWith(u"cat /sys/class/net/")) {
        return work([script] {
            QByteArray out;
            for (auto it = k_interface.globalMatch(script); it.hasNext();) {
                const auto match = it.next();
                out += interfaceValue(match.captured(1), match.captured(2)) + '\n';
            }
            return Result{ .output = out };
        });
    }
    if (script.startsWith(u"ping ")) {
        return work([] {
            QProcess ping;
            ping.setCreateProcessArgumentsModifier([](auto* args) { args->flags |= CREATE_NO_WINDOW; });
            ping.start(u"ping.exe"_s, { u"-n"_s, u"1"_s, u"-w"_s, u"2000"_s, u"1.1.1.1"_s });
            ping.waitForFinished(5000);
            static const QRegularExpression k_time(u"[=<](\\d+) ?ms"_s);
            const auto match = k_time.match(QString::fromLocal8Bit(ping.readAllStandardOutput()));
            return match.hasMatch() ? Result{ .output = "time=" + match.captured(1).toUtf8() + " ms\n" }
                                    : Result{ .output = {}, .code = 1 };
        });
    }
    if (script.contains(u"caelestia shell restart")) {
        runDetached({ u"caelestia"_s, u"shell"_s, u"restart"_s, u"-d"_s });
        return reply({});
    }
    return nullptr;
}

/// Reads the image from its input.
class CopyJob : public Job {
public:
    void start() override {}
    void write(const QByteArray& data) override { m_data += data; }
    ~CopyJob() override {
        const auto image = QImage::fromData(m_data);
        if (!image.isNull())
            QGuiApplication::clipboard()->setImage(image);
    }

private:
    QByteArray m_data;
};

Job* copy(const QStringList& argv) {
    if (argv.value(1) == u"--type")
        return new CopyJob;
    QGuiApplication::clipboard()->setText(argv.sliced(1).join(u' '));
    return reply({});
}

Job* notify(const QStringList& argv) {
    auto* const server = NotificationServer::instance();
    if (!server)
        return reply({}, 1);
    auto* const item = server->create();
    QStringList texts;
    QVariantMap hints;
    for (qsizetype i = 1; i < argv.size(); ++i) {
        const auto& option = argv[i];
        if (!option.startsWith(u'-')) {
            texts << option;
            continue;
        }
        const auto value = argv.value(++i);
        if (option == u"-a") {
            item->update_appName(value);
        } else if (option == u"-i") {
            item->update_appIcon(value);
        } else if (option == u"-u") {
            item->update_urgency(value == u"critical" ? Enum::Critical : value == u"low" ? Enum::Low : Enum::Normal);
        } else if (option == u"-t") {
            item->update_expireTimeout(value.toDouble());
        } else if (option == u"-h") {
            const auto name = value.section(u':', 1, 1);
            const auto content = value.section(u':', 2);
            hints[name] = content;
            if (name == u"image-path")
                item->update_image(QUrl::fromLocalFile(content).toString());
        }
    }
    item->update_hints(hints);
    item->update_summary(texts.value(0));
    item->update_body(texts.value(1));
    server->send(item);
    return reply({});
}

Job* hyprctl(const QStringList& argv) {
    auto* const desktop = Desktop::instance();
    if (argv.contains(u"switchxkblayout"_s)) {
        HKL list[16];
        const int count = GetKeyboardLayoutList(std::size(list), list);
        const auto index = argv.last().toInt();
        if (index >= 0 && index < count)
            PostMessageW(GetForegroundWindow(), WM_INPUTLANGCHANGEREQUEST, 0, reinterpret_cast<LPARAM>(list[index]));
        return reply("ok\n");
    }
    const auto devices = desktop->devices();
    if (argv.contains(u"devices"_s))
        return reply(QJsonDocument(devices).toJson(QJsonDocument::Compact));
    if (argv.contains(u"input:kb_layout"_s)) {
        const auto layouts = devices.value(u"keyboards"_s).toArray().at(0).toObject().value(u"layout"_s).toString();
        return reply(QJsonDocument(QJsonObject{ { u"str"_s, layouts } }).toJson(QJsonDocument::Compact));
    }
    return reply("ok\n");
}

/// Layout names for the keyboard popout, in the form of xkb's base.xml.
Job* layoutNames(const QStringList&) {
    HKL list[16];
    const int count = GetKeyboardLayoutList(std::size(list), list);
    QString out;
    for (int i = 0; i < count; ++i) {
        const auto locale = MAKELCID(LOWORD(list[i]), SORT_DEFAULT);
        wchar_t country[16];
        wchar_t name[128];
        GetLocaleInfoW(locale, LOCALE_SISO3166CTRYNAME, country, std::size(country));
        GetLocaleInfoW(locale, LOCALE_SLOCALIZEDDISPLAYNAME, name, std::size(name));
        out += u"<configItem><name>%1</name><description>%2</description></configItem>\n"_s.arg(
            QString::fromWCharArray(country).toLower(), QString::fromWCharArray(name).toHtmlEscaped());
    }
    return reply(out.toUtf8());
}

Job* systemctl(const QStringList& argv) {
    const auto verb = argv.value(1);
    if (verb == u"poweroff")
        shutDown(false);
    else if (verb == u"reboot")
        shutDown(true);
    else if (verb == u"suspend" || verb == u"suspend-then-hibernate")
        suspend(false);
    else if (verb == u"hibernate")
        suspend(true);
    else
        return reply("Not available on Windows\n", 1);
    return reply({});
}

Job* updater(const QStringList& argv) {
    if (argv.value(0).endsWith(u"caelestia-updates"))
        QProcess::startDetached(cliPath(), QStringList{ u"updates"_s } + argv.sliced(1));
    return reply({});
}

} // namespace

void registerBuiltins() {
    // Its state file can only be watched in a folder that exists
    QDir().mkpath(qEnvironmentVariable("HOME") + u"/.cache/caelestia-updates"_s);

    registerNetwork();
    registerBrightness();
    registerCommand(u"sh"_s, shell);
    registerCommand(u"wl-copy"_s, copy);
    registerCommand(u"notify-send"_s, notify);
    registerCommand(u"hyprctl"_s, hyprctl);
    registerCommand(u"xmllint"_s, layoutNames);
    registerCommand(u"systemctl"_s, systemctl);
    registerCommand(u"loginctl"_s, [](const QStringList& argv) {
        if (argv.value(1).startsWith(u"lock"))
            lock();
        else if (argv.value(1).startsWith(u"terminate"))
            logOff();
        return reply({});
    });
    // These outlive the shell, as they do on Linux
    registerCommand(u"caelestia-updates"_s, updater);
    registerCommand(u"systemd-run"_s, [](const QStringList& argv) {
        qsizetype i = 1;
        while (i < argv.size() && argv[i].startsWith(u'-'))
            ++i;
        return updater(argv.sliced(std::min(i, argv.size())));
    });
    registerCommand(u"caelestia-uninstall"_s, [](const QStringList&) {
        return reply(R"({"kind":"","package":"","removes":[],"apps":[],"size":0,"blocked":"Uninstall it in Windows Settings > Apps > Installed apps"})");
    });
    registerCommand(u"asdbctl"_s, [](const QStringList&) { return reply({}, 1); });
}

} // namespace caelestia::win
