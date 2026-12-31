#include "builtins.hpp"
#include "winutil.hpp"

#include <qloggingcategory.h>
#include <qpointer.h>
#include <qset.h>

#include <initguid.h>
#include <windows.h>
#include <oleauto.h>
#include <highlevelmonitorconfigurationapi.h>
#include <lowlevelmonitorconfigurationapi.h>
#include <physicalmonitorenumerationapi.h>
#include <wbemidl.h>
#include <wrl/client.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <thread>

#include "winrtthread.hpp"

Q_LOGGING_CATEGORY(lcBrightness, "caelestia.brightness", QtInfoMsg)

namespace caelestia::win {

using Microsoft::WRL::ComPtr;
using Qt::StringLiterals::operator""_s;

namespace {

struct Text {
    explicit Text(const wchar_t* text)
        : value(SysAllocString(text)) {}
    ~Text() { SysFreeString(value); }
    Q_DISABLE_COPY_MOVE(Text)
    operator BSTR() const { return value; } // NOLINT(google-explicit-constructor)
    BSTR value;
};

/// Laptop panels, through WMI. Only used on the WinRT thread, as it is slow to answer.
IWbemServices* service() {
    static const auto s_service = [] {
        ComPtr<IWbemServices> out;
        ComPtr<IWbemLocator> locator;
        if (FAILED(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&locator))) ||
            FAILED(locator->ConnectServer(Text(L"ROOT\\WMI"), nullptr, nullptr, nullptr, 0, nullptr, nullptr, &out)))
            return ComPtr<IWbemServices>();
        CoSetProxyBlanket(out.Get(), RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL,
            RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
        return out;
    }();
    return s_service.Get();
}

ComPtr<IWbemClassObject> first(const wchar_t* query) {
    ComPtr<IEnumWbemClassObject> results;
    ComPtr<IWbemClassObject> out;
    ULONG count = 0;
    if (service() && SUCCEEDED(service()->ExecQuery(Text(L"WQL"), Text(query),
                         WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &results)))
        results->Next(3000, 1, &out, &count);
    return count ? out : nullptr;
}

int number(IWbemClassObject* object, const wchar_t* name) {
    VARIANT value;
    VariantInit(&value);
    int out = -1;
    if (object && SUCCEEDED(object->Get(name, 0, &value, nullptr, nullptr))) {
        if (SUCCEEDED(VariantChangeType(&value, &value, 0, VT_I4)))
            out = value.lVal;
    }
    VariantClear(&value);
    return out;
}

int panelBrightness() {
    return number(first(L"SELECT CurrentBrightness FROM WmiMonitorBrightness WHERE Active=TRUE").Get(), L"CurrentBrightness");
}

bool setPanelBrightness(int percent) {
    const auto target = first(L"SELECT * FROM WmiMonitorBrightnessMethods WHERE Active=TRUE");
    ComPtr<IWbemClassObject> type;
    ComPtr<IWbemClassObject> signature;
    ComPtr<IWbemClassObject> arguments;
    if (!target || FAILED(service()->GetObject(Text(L"WmiMonitorBrightnessMethods"), 0, nullptr, &type, nullptr)) ||
        FAILED(type->GetMethod(L"WmiSetBrightness", 0, &signature, nullptr)) ||
        FAILED(signature->SpawnInstance(0, &arguments)))
        return false;
    VARIANT value;
    VariantInit(&value);
    value.vt = VT_I4;
    value.lVal = 0;
    arguments->Put(L"Timeout", 0, &value, 0);
    value.vt = VT_UI1;
    value.bVal = static_cast<BYTE>(std::clamp(percent, 0, 100));
    arguments->Put(L"Brightness", 0, &value, 0);
    VARIANT path;
    VariantInit(&path);
    target->Get(L"__PATH", 0, &path, nullptr, nullptr);
    const auto result = path.vt == VT_BSTR ? service()->ExecMethod(path.bstrVal, Text(L"WmiSetBrightness"), 0, nullptr,
                                                 arguments.Get(), nullptr, nullptr)
                                           : E_FAIL;
    VariantClear(&path);
    return SUCCEEDED(result);
}

/// Runs on the WinRT thread and answers with the result.
class PanelJob : public Job {
public:
    explicit PanelJob(std::function<Result()> function)
        : m_function(std::move(function)) {}
    void start() override {
        qs::service::onWinrtThread("Panel brightness", [this, self = QPointer<QObject>(this), function = m_function] {
            const auto result = function();
            qs::service::onMainThread(self, [this, result] {
                if (!result.output.isEmpty())
                    emit output(result.output);
                emit finished(result.code);
            });
        });
    }

private:
    std::function<Result()> m_function;
};

/// Prints the panel's brightness each time it changes, e.g. from the keyboard.
class WatchJob : public Job {
public:
    void start() override {
        m_link->job = this;
        std::thread(&WatchJob::run, m_link).detach();
    }
    /// The thread notices within half a second and ends by itself. Nobody has to wait for that
    ~WatchJob() override {
        const std::scoped_lock lock(m_link->mutex);
        m_link->job = nullptr;
    }

private:
    struct Link {
        std::mutex mutex;
        std::atomic<WatchJob*> job = nullptr;
    };

    static void run(const std::shared_ptr<Link>& link) {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        {
            ComPtr<IWbemLocator> locator;
            ComPtr<IWbemServices> services;
            ComPtr<IEnumWbemClassObject> events;
            if (SUCCEEDED(CoCreateInstance(CLSID_WbemLocator, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&locator))) &&
                SUCCEEDED(locator->ConnectServer(
                    Text(L"ROOT\\WMI"), nullptr, nullptr, nullptr, 0, nullptr, nullptr, &services))) {
                CoSetProxyBlanket(services.Get(), RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL,
                    RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE);
                services->ExecNotificationQuery(Text(L"WQL"), Text(L"SELECT * FROM WmiMonitorBrightnessEvent"),
                    WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &events);
            }
            while (events && link->job) {
                ComPtr<IWbemClassObject> event;
                ULONG count = 0;
                const auto result = events->Next(500, 1, &event, &count);
                if (count) {
                    const auto line = QByteArray::number(number(event.Get(), L"Brightness")) + '\n';
                    const std::scoped_lock lock(link->mutex);
                    if (auto* const job = link->job.load())
                        QMetaObject::invokeMethod(job, [job, line] { emit job->output(line); }, Qt::QueuedConnection);
                } else if (result != WBEM_S_TIMEDOUT) {
                    break;
                }
            }
        }
        CoUninitialize();
    }

    std::shared_ptr<Link> m_link = std::make_shared<Link>();
};

Job* brightnessctl(const QStringList& argv) {
    if (argv.value(1) == u"watch")
        return new WatchJob;
    if (argv.value(1) == u"s") {
        auto text = argv.value(2);
        const auto percent = text.remove(u'%').toInt();
        // Only the last of a dragged slider's values matters
        static std::atomic_int s_wanted = -1;
        s_wanted = percent;
        return new PanelJob([] {
            const int value = s_wanted.exchange(-1);
            return Result{ .output = {}, .code = value < 0 || setPanelBrightness(value) ? 0 : 1 };
        });
    }
    return new PanelJob([] { return Result{ .output = "a b c " + QByteArray::number(panelBrightness()) + " 100\n" }; });
}

struct External {
    QString name;
    PHYSICAL_MONITOR monitor{};
};

/// Monitors that answer to DDC/CI. The laptop panel does not.
template <typename F> void eachMonitor(F&& use) {
    struct Entry {
        HMONITOR handle;
        QString name;
    };
    QList<Entry> list;
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR handle, HDC, LPRECT, LPARAM context) -> BOOL {
            MONITORINFOEXW info{};
            info.cbSize = sizeof(info);
            GetMonitorInfoW(handle, &info);
            reinterpret_cast<QList<Entry>*>(context)->append(
                { handle, QString::fromWCharArray(info.szDevice).section(u'\\', -1) });
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&list));
    for (const auto& entry : std::as_const(list)) {
        DWORD count = 0;
        if (!GetNumberOfPhysicalMonitorsFromHMONITOR(entry.handle, &count) || count == 0)
            continue;
        QList<PHYSICAL_MONITOR> monitors(static_cast<qsizetype>(count));
        if (!GetPhysicalMonitorsFromHMONITOR(entry.handle, count, monitors.data()))
            continue;
        use(entry.name, monitors.first().hPhysicalMonitor);
        DestroyPhysicalMonitors(count, monitors.data());
    }
}

/// The bus number is the one in DISPLAY<n>.
Job* ddcutil(const QStringList& argv) {
    constexpr BYTE k_brightness = 0x10;
    if (argv.contains(u"detect"_s)) {
        return work([] {
            QString out;
            eachMonitor([&](const QString& name, HANDLE monitor) {
                DWORD current = 0;
                DWORD maximum = 0;
                if (GetVCPFeatureAndVCPFeatureReply(monitor, k_brightness, nullptr, &current, &maximum) && maximum > 0)
                    out += u"Display %1\n   I2C bus:  /dev/i2c-%1\n   DRM connector:  card1-%2\n\n"_s.arg(
                        QString(name).remove(u"DISPLAY"_s), connectorName(name));
            });
            return Result{ .output = out.toUtf8() };
        });
    }
    const auto bus = u"DISPLAY"_s + argv.value(argv.indexOf(u"-b"_s) + 1);
    if (const auto i = argv.indexOf(u"setvcp"_s); i >= 0) {
        return work([bus, value = argv.value(i + 2).toUInt()] {
            eachMonitor([&](const QString& name, HANDLE monitor) {
                DWORD current = 0;
                DWORD maximum = 0;
                if (name == bus && GetVCPFeatureAndVCPFeatureReply(monitor, k_brightness, nullptr, &current, &maximum))
                    SetVCPFeature(monitor, k_brightness, value * maximum / 100);
            });
            return Result{};
        });
    }
    return work([bus] {
        Result result{ .output = {}, .code = 1 };
        eachMonitor([&](const QString& name, HANDLE monitor) {
            DWORD current = 0;
            DWORD maximum = 0;
            if (name == bus && GetVCPFeatureAndVCPFeatureReply(monitor, k_brightness, nullptr, &current, &maximum))
                result = { .output = "VCP 10 C " + QByteArray::number(static_cast<uint>(current)) + ' ' +
                                     QByteArray::number(static_cast<uint>(maximum)) + '\n' };
        });
        return result;
    });
}

} // namespace

void registerBrightness() {
    registerCommand(u"brightnessctl"_s, brightnessctl);
    registerCommand(u"ddcutil"_s, ddcutil);
}

} // namespace caelestia::win
