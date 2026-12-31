#include "winutil.hpp"

#include <qcoreapplication.h>
#include <qdir.h>
#include <qfileinfo.h>
#include <qhash.h>
#include <qmutex.h>
#include <qprocess.h>

#include <algorithm>

#include <windows.h>
#include <winioctl.h>
#include <dxgi.h>
#include <tlhelp32.h>

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;

namespace {

void setDefault(const char* name, const QString& value) {
    if (qEnvironmentVariableIsEmpty(name))
        qputenv(name, value.toUtf8());
}

const wchar_t* wide(const QString& s) {
    return reinterpret_cast<const wchar_t*>(s.utf16());
}

QString exeDir() {
    wchar_t path[MAX_PATH * 4];
    const auto length = GetModuleFileNameW(nullptr, path, std::size(path));
    return QFileInfo(QString::fromWCharArray(path, static_cast<int>(length))).absolutePath();
}

} // namespace

QString processPath(quintptr window) {
    DWORD pid = 0;
    GetWindowThreadProcessId(reinterpret_cast<HWND>(window), &pid);
    auto* const process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process)
        return {};
    wchar_t buffer[MAX_PATH * 4];
    DWORD size = std::size(buffer);
    const auto ok = QueryFullProcessImageNameW(process, 0, buffer, &size);
    CloseHandle(process);
    return ok ? QDir::fromNativeSeparators(QString::fromWCharArray(buffer, static_cast<qsizetype>(size))) : QString();
}

void setupEnvironment() {
    // Test runs have a home of their own
    const auto home = qEnvironmentVariable("CAELESTIA_HOME", QDir::homePath());
    // Git Bash and MSYS2 set HOME to /c/Users/..., which nothing here can open
    qputenv("HOME", home.toUtf8());
    setDefault("USER", qEnvironmentVariable("USERNAME"));
    setDefault("SHELL", u"pwsh"_s);
    setDefault("XDG_CONFIG_HOME", home + u"/.config"_s);
    setDefault("XDG_DATA_HOME", home + u"/.local/share"_s);
    setDefault("XDG_STATE_HOME", home + u"/.local/state"_s);
    setDefault("XDG_CACHE_HOME", home + u"/.cache"_s);
    setDefault("XDG_RUNTIME_DIR", home + u"/.local/state/caelestia-run"_s);
    setDefault("XDG_CURRENT_DESKTOP", u"GlazeWM"_s);
    setDefault("CAELESTIA_DEFAULT_WALLPAPER", shareDir() + u"/assets/wallpaper.webp"_s);

    const auto bin = QDir::toNativeSeparators(exeDir());
    const auto path = qEnvironmentVariable("PATH");
    if (!path.split(u';').contains(bin, Qt::CaseInsensitive))
        qputenv("PATH", (bin + u';' + path).toUtf8());
}

QString shareDir() {
    return exeDir() + u"/qml/qs"_s;
}

QString pipeName(const QString& name) {
    return u"%1-%2"_s.arg(name, qEnvironmentVariable("USERNAME"));
}

const wchar_t* shellMutex() {
    return qEnvironmentVariableIsSet("CAELESTIA_HOME") ? L"Local\\caelestia-shell-test" : L"Local\\caelestia-shell";
}

bool besideShell() {
    static const bool s_beside = [] {
        auto* const other = qEnvironmentVariableIsSet("CAELESTIA_HOME") ? OpenMutexW(SYNCHRONIZE, FALSE, L"Local\\caelestia-shell") : nullptr;
        if (other)
            CloseHandle(other);
        return other != nullptr;
    }();
    return s_beside;
}

QUrl localUrl(const QUrl& url) {
    if (url.scheme() == u"root") // Quickshell's name for the shell's own folder
        return QUrl::fromLocalFile(shareDir() + url.path());
    if (url.scheme().size() != 1)
        return url;
    auto path = QUrl::fromPercentEncoding(url.toEncoded());
    path[0] = path[0].toUpper();
    return QUrl::fromLocalFile(path);
}

QUrl localUrl(const QString& source) {
    if (source.size() > 2 && source[0].isLetter() && source[1] == u':')
        return QUrl::fromLocalFile(source);
    return localUrl(QUrl(source));
}

void hideConsole(QProcess& proc) {
    proc.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
        args->flags &= ~static_cast<unsigned long>(CREATE_NEW_CONSOLE);
        args->flags |= CREATE_NO_WINDOW;
    });
}

qint64 processStart(qint64 pid) {
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    if (!process)
        return -1;
    FILETIME created{}, exited{}, kernel{}, user{};
    const bool running = WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
    const bool ok = running && GetProcessTimes(process, &created, &exited, &kernel, &user);
    CloseHandle(process);
    // Trimmed to what survives a trip through a JSON number
    return ok ? ((static_cast<qint64>(created.dwHighDateTime) << 32) | created.dwLowDateTime) / 10000 : -1;
}

QString cliPath() {
    return exeDir() + u"/caelestia.exe"_s;
}

QString recorderEvent(qint64 pid, bool stop) {
    return u"Local\\caelestia-record-%1-%2"_s.arg(pid).arg(stop ? u"stop"_s : u"pause"_s);
}

bool signalRecorder(qint64 pid, bool stop) {
    HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, wide(recorderEvent(pid, stop)));
    if (!event)
        return false;
    const bool ok = SetEvent(event);
    CloseHandle(event);
    return ok;
}

QString physicalDisk(const QString& rootPath) {
    if (rootPath.size() < 2 || rootPath[1] != u':')
        return {};
    const auto volume = u"\\\\.\\%1:"_s.arg(rootPath[0]);
    HANDLE handle = CreateFileW(
        wide(volume), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return {};
    STORAGE_DEVICE_NUMBER number{};
    DWORD bytes = 0;
    const bool ok = DeviceIoControl(
        handle, IOCTL_STORAGE_GET_DEVICE_NUMBER, nullptr, 0, &number, sizeof(number), &bytes, nullptr);
    CloseHandle(handle);
    return ok && number.DeviceType == FILE_DEVICE_DISK ? u"Disk %1"_s.arg(number.DeviceNumber) : QString();
}

QString gpuName() {
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory))))
        return {};
    QString name;
    IDXGIAdapter1* adapter = nullptr;
    if (SUCCEEDED(factory->EnumAdapters1(0, &adapter))) {
        DXGI_ADAPTER_DESC1 desc{};
        if (SUCCEEDED(adapter->GetDesc1(&desc)))
            name = QString::fromWCharArray(desc.Description);
        adapter->Release();
    }
    factory->Release();
    return name;
}

QRect workArea(const QRect& screen) {
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    const auto center = screen.center();
    if (!GetMonitorInfoW(MonitorFromPoint({ center.x(), center.y() }, MONITOR_DEFAULTTONEAREST), &info))
        return screen;
    const auto& r = info.rcWork;
    return { r.left, r.top, r.right - r.left, r.bottom - r.top };
}

QString connectorName(const QString& device) {
    const auto name = device.section(u'\\', -1);
    static QMutex s_mutex;
    static QHash<QString, QString> s_names;
    static int s_monitors = -1;
    const QMutexLocker lock(&s_mutex);
    if (const int monitors = GetSystemMetrics(SM_CMONITORS); monitors != s_monitors || !s_names.contains(name)) {
        s_monitors = monitors;
        s_names.clear();
        UINT32 paths = 0;
        UINT32 modes = 0;
        GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &paths, &modes);
        QList<DISPLAYCONFIG_PATH_INFO> path(paths);
        QList<DISPLAYCONFIG_MODE_INFO> mode(modes);
        if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &paths, path.data(), &modes, mode.data(), nullptr) == ERROR_SUCCESS) {
            path.resize(paths);
            // The number of a connector must not depend on the order Windows lists them in
            std::ranges::sort(path, {}, [](const auto& p) { return p.targetInfo.id; });
            QHash<QString, int> counts;
            for (const auto& p : std::as_const(path)) {
                DISPLAYCONFIG_SOURCE_DEVICE_NAME source{};
                source.header = { DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME, sizeof(source), p.sourceInfo.adapterId,
                    p.sourceInfo.id };
                if (DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS)
                    continue;
                QString kind;
                switch (static_cast<quint32>(p.targetInfo.outputTechnology)) {
                case 0x80000000: // Internal
                case 6:          // LVDS
                case 11:         // Embedded DisplayPort
                    kind = u"eDP"_s;
                    break;
                case 5:
                    kind = u"HDMI-A"_s;
                    break;
                case 4:
                    kind = u"DVI-D"_s;
                    break;
                case 0:
                    kind = u"VGA"_s;
                    break;
                case 10:
                    kind = u"DP"_s;
                    break;
                default:
                    kind = u"Virtual"_s;
                }
                s_names.insert(QString::fromWCharArray(source.viewGdiDeviceName).section(u'\\', -1),
                    u"%1-%2"_s.arg(kind).arg(++counts[kind]));
            }
        }
        if (!s_names.contains(name))
            s_names.insert(name, name);
    }
    return s_names.value(name);
}

} // namespace caelestia::win
