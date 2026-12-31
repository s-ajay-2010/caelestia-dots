#include "desktopentry.hpp"

#include <qdir.h>
#include <qfilesystemwatcher.h>
#include <qpointer.h>
#include <qregularexpression.h>
#include <qstandardpaths.h>
#include <qthreadpool.h>

#include <windows.h>
#include <initguid.h>
#include <propsys.h>
#include <propkey.h>
#include <propvarutil.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include "commands.hpp"
#include "desktop.hpp"
#include "icons.hpp"

using Microsoft::WRL::ComPtr;
using Qt::StringLiterals::operator""_s;

namespace {

struct AppData {
    QString id;
    QString name;
    QString target;
    QString arguments;
    QString comment;
    bool operator==(const AppData&) const = default;
};

QString stringProperty(IShellItem2* item, REFPROPERTYKEY key) {
    LPWSTR text = nullptr;
    if (FAILED(item->GetString(key, &text)))
        return {};
    const auto out = QString::fromWCharArray(text);
    CoTaskMemFree(text);
    return out;
}

// Missing from MinGW's headers
constexpr GUID k_appsFolder = { 0x1E87508D, 0x89C2, 0x42F0, { 0x8A, 0x7E, 0x64, 0x5A, 0x0F, 0x50, 0xCA, 0x58 } };
constexpr GUID k_enumItems = { 0x94F60519, 0x2850, 0x4924, { 0xAA, 0x5A, 0xD1, 0x5E, 0x84, 0x86, 0x80, 0x39 } };

QList<AppData> readApps() {
    // propkey.h of MinGW does not have these two
    static const PROPERTYKEY k_target = { { 0xB9B4B3FC, 0x2B51, 0x4A42, { 0xB5, 0xD8, 0x32, 0x41, 0x46, 0xAF, 0xCF, 0x25 } },
        2 };
    static const PROPERTYKEY k_arguments = { { 0x436F2667, 0x14E2, 0x4FEB, { 0xB3, 0x0A, 0x14, 0x6C, 0x53, 0xB5, 0xB6, 0x74 } },
        100 };

    QList<AppData> apps;
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    {
        ComPtr<IShellItem> folder;
        ComPtr<IEnumShellItems> items;
        if (SUCCEEDED(SHGetKnownFolderItem(k_appsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&folder))) &&
            SUCCEEDED(folder->BindToHandler(nullptr, k_enumItems, IID_PPV_ARGS(&items)))) {
            ComPtr<IShellItem> item;
            while (items->Next(1, item.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
                ComPtr<IShellItem2> full;
                if (FAILED(item.As(&full)))
                    continue;
                AppData app;
                LPWSTR text = nullptr;
                if (SUCCEEDED(item->GetDisplayName(SIGDN_NORMALDISPLAY, &text))) {
                    app.name = QString::fromWCharArray(text);
                    CoTaskMemFree(text);
                }
                if (SUCCEEDED(item->GetDisplayName(SIGDN_PARENTRELATIVEPARSING, &text))) {
                    app.id = QString::fromWCharArray(text);
                    CoTaskMemFree(text);
                }
                app.target = stringProperty(full.Get(), k_target);
                app.arguments = stringProperty(full.Get(), k_arguments);
                app.comment = stringProperty(full.Get(), PKEY_Comment);
                if (!app.name.isEmpty() && !app.id.isEmpty())
                    apps << app;
            }
        }
    }
    if (com)
        CoUninitialize();
    return apps;
}

/// Start menu entries that are not apps: uninstallers, manuals and web links
bool isClutter(const AppData& app) {
    static const QRegularExpression k_name(
        u"^(uninstall|readme|read me|release notes|what's new)|\\b(uninstall|manual|documentation|website|faq|license)$"_s,
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression k_target(
        u"\\.(chm|html?|url|txt|pdf|rtf|ini|md)$|^https?:"_s, QRegularExpression::CaseInsensitiveOption);
    return k_name.match(app.name).hasMatch() || k_target.match(app.target).hasMatch() ||
           k_target.match(app.id).hasMatch();
}

QString exeName(const QString& path) {
    auto name = path.section(u'\\', -1).section(u'/', -1);
    if (name.endsWith(u".exe", Qt::CaseInsensitive))
        name.chop(4);
    return name;
}

/// Start menu apps carry no categories. These decide the icon of a window in the bar.
QStringList categoriesFor(const AppData& app) {
    static const QList<std::pair<QRegularExpression, QStringList>> k_rules = [] {
        const auto rule = [](const QString& pattern, const QStringList& categories) {
            return std::pair(QRegularExpression(pattern, QRegularExpression::CaseInsensitiveOption), categories);
        };
        return QList{
            rule(u"brave|chrome|firefox|edge|opera|vivaldi|zen browser"_s, { u"WebBrowser"_s, u"Network"_s }),
            rule(u"visual studio|vs ?code|jetbrains|intellij|pycharm|clion|android studio|sublime|neovim|\\bzed\\b"_s,
                { u"Development"_s, u"IDE"_s }),
            rule(u"terminal|powershell|command prompt|\\bbash\\b|\\bmsys2\\b|ucrt64|mingw|wezterm|alacritty"_s,
                { u"TerminalEmulator"_s, u"System"_s }),
            rule(u"slack|slick|discord|vesktop|equibop|telegram|whatsapp|teams|signal|zoom"_s, { u"Chat"_s, u"Network"_s }),
            rule(u"cider|spotify|music|media player|vlc|\\bmpv\\b|foobar"_s, { u"AudioVideo"_s, u"Audio"_s, u"Player"_s }),
            rule(u"steam|epic games|xbox|minecraft|roblox|counter-strike"_s, { u"Game"_s }),
            rule(u"kicad|fusion|freecad|blender|\\bcad\\b"_s, { u"Engineering"_s, u"Graphics"_s }),
            rule(u"photos|paint|gimp|krita|inkscape|snipping"_s, { u"Graphics"_s }),
            rule(u"word|excel|powerpoint|onenote|libreoffice|notion|outlook"_s, { u"Office"_s }),
            rule(u"settings|control panel|task manager"_s, { u"Settings"_s }),
            rule(u"explorer|files"_s, { u"FileManager"_s, u"System"_s }),
        };
    }();
    for (const auto& [pattern, categories] : k_rules) {
        if (pattern.match(app.name).hasMatch())
            return categories;
    }
    return {};
}

class Manager : public QObject {
public:
    static Manager* instance() {
        static auto* const s_instance = new Manager;
        return s_instance;
    }

    Manager() {
        // Entries of new apps show up here before the Apps folder lists them
        const auto menus = QStringList{ qEnvironmentVariable("ProgramData"), qEnvironmentVariable("APPDATA") };
        for (const auto& base : menus) {
            const auto path = QDir::fromNativeSeparators(base) + u"/Microsoft/Windows/Start Menu/Programs"_s;
            if (QFileInfo::exists(path))
                m_watcher.addPath(path);
        }
        m_delay.setSingleShot(true);
        m_delay.setInterval(2000);
        connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_delay, qOverload<>(&QTimer::start));
        connect(&m_delay, &QTimer::timeout, this, &Manager::scan);
        // Store apps leave no trace in those folders
        m_slow.setInterval(10 * 60 * 1000);
        connect(&m_slow, &QTimer::timeout, this, &Manager::scan);
        m_slow.start();
        scan();
    }

    void scan() {
        QThreadPool::globalInstance()->start([this] {
            const auto apps = readApps();
            QMetaObject::invokeMethod(this, [this, apps] { apply(apps); }, Qt::QueuedConnection);
        });
    }

    void apply(const QList<AppData>& apps) {
        if (apps == m_data)
            return;
        m_data = apps;
        const auto old = model.valueList();
        QList<DesktopEntry*> next;
        for (const auto& app : apps) {
            auto* const entry = new DesktopEntry(this);
            QQmlEngine::setObjectOwnership(entry, QQmlEngine::CppOwnership);
            entry->id = app.id;
            entry->name = app.name;
            entry->target = app.target;
            entry->startupClass = exeName(app.target);
            entry->comment = app.comment == app.name ? QString() : app.comment;
            entry->icon = caelestia::win::appIcon(app.id);
            entry->command = { u"explorer.exe"_s, u"shell:AppsFolder\\"_s + app.id };
            entry->categories = categoriesFor(app);
            entry->noDisplay = isClutter(app);
            if (!entry->noDisplay)
                next << entry;
            else
                entry->deleteLater();
        }
        for (auto* const entry : old) {
            model.removeObject(entry);
            entry->deleteLater();
        }
        m_extra.clear();
        for (auto* const entry : std::as_const(next))
            model.insertObject(entry);
        if (onChanged)
            onChanged();
    }

    DesktopEntry* lookup(const QString& name) {
        if (name.isEmpty())
            return nullptr;
        const auto& entries = model.valueList();
        const auto match = [&](auto&& test) -> DesktopEntry* {
            // The shortest name wins: "Brave Beta" over "Brave Beta (Work profile)"
            DesktopEntry* best = nullptr;
            for (auto* const entry : entries) {
                if (test(entry) && (!best || entry->name.size() < best->name.size()))
                    best = entry;
            }
            return best;
        };
        const auto is = [&](const QString& a, const QString& b) { return a.compare(b, Qt::CaseInsensitive) == 0; };
        if (auto* const e = match([&](auto* entry) { return is(entry->id, name); }))
            return e;
        if (auto* const e = match([&](auto* entry) { return is(entry->name, name); }))
            return e;

        // A window's class is the name of its exe. The path of the running program tells
        // apart programs that share one, like the release and beta channel of a browser
        const auto path = m_paths.contains(name) ? m_paths.value(name) : pathOf(name);
        if (!path.isEmpty()) {
            m_paths.insert(name, path);
            if (auto* const e = match([&](auto* entry) { return is(QDir::fromNativeSeparators(entry->target), path); }))
                return e;
        }
        if (auto* const e = match([&](auto* entry) { return is(entry->startupClass, name); }))
            return e;
        if (name.size() > 3) {
            const auto packaged = u'.' + name;
            if (auto* const e = match([&](auto* entry) {
                    return entry->id.contains(u'!') && entry->id.section(u'_', 0, 0).endsWith(packaged, Qt::CaseInsensitive);
                }))
                return e;
        }
        if (path.isEmpty())
            return nullptr;
        // Not in the Start menu at all: the exe itself still has an icon
        auto*& extra = m_extra[name];
        if (!extra) {
            extra = new DesktopEntry(this);
            QQmlEngine::setObjectOwnership(extra, QQmlEngine::CppOwnership);
            extra->id = name;
            extra->name = name;
            extra->startupClass = name;
            extra->target = path;
            extra->command = { path };
            extra->icon = caelestia::win::fileIcon(path);
            extra->categories = categoriesFor({ .id = name, .name = name });
        }
        return extra;
    }

    ObjectModel<DesktopEntry> model{ this };
    std::function<void()> onChanged;

private:
    static QString pathOf(const QString& cls) {
        for (const auto& client : caelestia::win::Desktop::instance()->clients()) {
            if (client.value(u"class"_s).toString() != cls)
                continue;
            auto* const process = OpenProcess(
                PROCESS_QUERY_LIMITED_INFORMATION, FALSE, client.value(u"pid"_s).toUInt());
            if (!process)
                return {};
            wchar_t path[1024];
            DWORD size = std::size(path);
            const bool ok = QueryFullProcessImageNameW(process, 0, path, &size);
            CloseHandle(process);
            return ok ? QDir::fromNativeSeparators(QString::fromWCharArray(path, static_cast<int>(size))) : QString();
        }
        return {};
    }

    QFileSystemWatcher m_watcher;
    QTimer m_delay;
    QTimer m_slow;
    QList<AppData> m_data;
    QHash<QString, DesktopEntry*> m_extra;
    QHash<QString, QString> m_paths;
};

} // namespace

void DesktopAction::execute() const {
    caelestia::win::runDetached(command);
}

void DesktopEntry::execute() const {
    caelestia::win::runDetached(command, workingDirectory);
}

DesktopEntries::DesktopEntries(QObject* parent)
    : QObject(parent) {
    Manager::instance()->onChanged = [self = QPointer(this)] {
        if (self)
            emit self->applicationsChanged();
    };
}

UntypedObjectModel* DesktopEntries::applications() {
    return &Manager::instance()->model;
}

DesktopEntry* DesktopEntries::byId(const QString& id) {
    for (auto* const entry : Manager::instance()->model.valueList()) {
        if (entry->id == id)
            return entry;
    }
    return nullptr;
}

DesktopEntry* DesktopEntries::heuristicLookup(const QString& name) {
    return Manager::instance()->lookup(name);
}
