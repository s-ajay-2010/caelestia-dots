#include "procfs.hpp"

#include <QtCore/private/qabstractfileengine_p.h>
#include <qhash.h>
#include <qmutex.h>
#include <qsettings.h>
#include <qstring.h>

// Order matters: winsock2 has to come before windows.h
#include <winsock2.h>
#include <windows.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <pdh.h>
#include <pdhmsg.h>

#include <algorithm>
#include <cstring>
#include <memory>

#include "desktop.hpp"
#include "latest.hpp"

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;

namespace {

quint64 ticks(const FILETIME& time) {
    return (static_cast<quint64>(time.dwHighDateTime) << 32) | time.dwLowDateTime;
}

QString registry(const QString& key, const QString& value) {
    return QSettings(u"HKEY_LOCAL_MACHINE\\"_s + key, QSettings::NativeFormat).value(value).toString().trimmed();
}

QByteArray stat() {
    FILETIME idle{}, kernel{}, user{};
    if (!GetSystemTimes(&idle, &kernel, &user))
        return {};
    // 100 ns units to the 1/100 s units Linux uses. Kernel time includes idle time.
    const auto idleTicks = ticks(idle) / 100000;
    const auto kernelTicks = ticks(kernel) / 100000;
    return "cpu  " + QByteArray::number(ticks(user) / 100000) + " 0 " +
           QByteArray::number(kernelTicks > idleTicks ? kernelTicks - idleTicks : 0) + ' ' +
           QByteArray::number(idleTicks) + " 0 0 0 0 0 0\n";
}

QByteArray meminfo() {
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof(status);
    if (!GlobalMemoryStatusEx(&status))
        return {};
    return "MemTotal:       " + QByteArray::number(status.ullTotalPhys / 1024) + " kB\nMemFree:        " +
           QByteArray::number(status.ullAvailPhys / 1024) + " kB\nMemAvailable:   " +
           QByteArray::number(status.ullAvailPhys / 1024) + " kB\n";
}

QByteArray netDev() {
    QByteArray out = "Inter-|   Receive  |  Transmit\n face |bytes packets errs drop fifo frame compressed "
                     "multicast|bytes packets errs drop fifo colls carrier compressed\n";
    MIB_IF_TABLE2* table = nullptr;
    if (GetIfTable2(&table) != NO_ERROR)
        return out;
    for (ULONG i = 0; i < table->NumEntries; ++i) {
        const auto& row = table->Table[i];
        // Filter drivers and virtual switches repeat the traffic of the adapter below them
        if (!row.InterfaceAndOperStatusFlags.HardwareInterface || row.InterfaceAndOperStatusFlags.FilterInterface ||
            row.OperStatus != IfOperStatusUp)
            continue;
        out += "if" + QByteArray::number(static_cast<uint>(row.InterfaceIndex)) + ": " +
               QByteArray::number(static_cast<quint64>(row.InOctets)) + " 0 0 0 0 0 0 0 " +
               QByteArray::number(static_cast<quint64>(row.OutOctets)) + " 0 0 0 0 0 0 0\n";
    }
    FreeMibTable(table);
    return out;
}

QByteArray cpuinfo() {
    const auto name = registry(u"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0"_s, u"ProcessorNameString"_s);
    return "processor\t: 0\nmodel name\t: " + name.toUtf8() + '\n';
}

QByteArray osRelease() {
    const auto key = u"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion"_s;
    auto product = registry(key, u"ProductName"_s);
    // Windows 11 still calls itself Windows 10 here
    if (registry(key, u"CurrentBuildNumber"_s).toInt() >= 22000)
        product.replace(u"Windows 10"_s, u"Windows 11"_s);
    return "NAME=\"" + product.toUtf8() + "\"\nPRETTY_NAME=\"" + product.toUtf8() +
           "\"\nID=windows\nID_LIKE=windows\nLOGO=windows\n";
}

QByteArray kernel() {
    const auto key = u"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion"_s;
    return u"%1.%2.%3.%4\n"_s
        .arg(registry(key, u"CurrentMajorVersionNumber"_s), registry(key, u"CurrentMinorVersionNumber"_s),
            registry(key, u"CurrentBuildNumber"_s), registry(key, u"UBR"_s))
        .toUtf8();
}

QByteArray bios(const QString& value) {
    return registry(u"HARDWARE\\DESCRIPTION\\System\\BIOS"_s, value).toUtf8() + '\n';
}

QByteArray uptime() {
    return QByteArray::number(static_cast<double>(GetTickCount64()) / 1000.0, 'f', 2) + " 0.00\n";
}

// Busiest engine type summed over processes, the figure Task Manager shows
class GpuLoad {
public:
    GpuLoad() {
        if (PdhOpenQueryW(nullptr, 0, &m_query) != ERROR_SUCCESS)
            return;
        if (PdhAddEnglishCounterW(m_query, L"\\GPU Engine(*)\\Utilization Percentage", 0, &m_counter) != ERROR_SUCCESS)
            m_counter = nullptr;
        else
            PdhCollectQueryData(m_query);
    }

    int percent() {
        const QMutexLocker lock(&m_mutex);
        if (!m_counter || PdhCollectQueryData(m_query) != ERROR_SUCCESS)
            return 0;
        DWORD bytes = 0;
        DWORD count = 0;
        if (PdhGetFormattedCounterArrayW(m_counter, PDH_FMT_DOUBLE, &bytes, &count, nullptr) != PDH_MORE_DATA)
            return 0;
        const auto buffer = std::make_unique<char[]>(bytes);
        auto* const items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.get());
        if (PdhGetFormattedCounterArrayW(m_counter, PDH_FMT_DOUBLE, &bytes, &count, items) != ERROR_SUCCESS)
            return 0;
        QHash<QString, double> engines;
        for (DWORD i = 0; i < count; ++i) {
            const auto name = QString::fromWCharArray(items[i].szName);
            engines[name.mid(name.indexOf(u"_luid_"))] += items[i].FmtValue.doubleValue;
        }
        double busiest = 0;
        for (const double load : std::as_const(engines))
            busiest = std::max(busiest, load);
        return static_cast<int>(std::clamp(busiest, 0.0, 100.0) + 0.5);
    }

private:
    QMutex m_mutex;
    PDH_HQUERY m_query = nullptr;
    PDH_HCOUNTER m_counter = nullptr;
};

QByteArray gpuBusy() {
    // The counters take up to a quarter of a second to answer
    static Latest<int> s_percent([] {
        static GpuLoad s_load;
        return s_load.percent();
    });
    return QByteArray::number(s_percent.get()) + '\n';
}

using Generator = QByteArray (*)();

const QHash<QString, Generator>& files() {
    static const QHash<QString, Generator> k_files = {
        { u"/proc/stat"_s, stat },
        { u"/proc/meminfo"_s, meminfo },
        { u"/proc/net/dev"_s, netDev },
        { u"/proc/cpuinfo"_s, cpuinfo },
        { u"/proc/uptime"_s, uptime },
        { u"/proc/sys/kernel/osrelease"_s, kernel },
        { u"/proc/sys/kernel/hostname"_s,
            [] {
                return qEnvironmentVariable("COMPUTERNAME").toLower().toUtf8() + '\n';
            } },
        { u"/etc/os-release"_s, osRelease },
        { u"/usr/share/X11/xkb/rules/base.lst"_s, Desktop::keyboardLayouts },
        { u"/sys/class/dmi/id/sys_vendor"_s,
            [] {
                return bios(u"SystemManufacturer"_s);
            } },
        { u"/sys/class/dmi/id/product_name"_s,
            [] {
                return bios(u"SystemProductName"_s);
            } },
        { u"/sys/class/dmi/id/bios_version"_s,
            [] {
                return bios(u"BIOSVersion"_s);
            } },
        { u"/sys/class/drm/card0/device/gpu_busy_percent"_s, gpuBusy },
    };
    return k_files;
}

class ProcEngine final : public QAbstractFileEngine {
public:
    ProcEngine(QString name, Generator generate)
        : m_name(std::move(name))
        , m_generate(generate) {}

    bool open(QIODevice::OpenMode mode, std::optional<QFile::Permissions>) override {
        if (mode & QIODevice::WriteOnly)
            return false;
        m_data = m_generate();
        m_pos = 0;
        return true;
    }

    bool close() override { return true; }

    qint64 size() const override {
        if (m_data.isEmpty())
            m_data = m_generate();
        return m_data.size();
    }

    qint64 pos() const override { return m_pos; }

    bool seek(qint64 pos) override {
        m_pos = pos;
        return true;
    }

    bool isSequential() const override { return false; }

    bool isRelativePath() const override { return false; }

    bool caseSensitive() const override { return true; }

    FileFlags fileFlags(FileFlags type) const override {
        return (ExistsFlag | FileType | ReadOwnerPerm | ReadUserPerm | ReadGroupPerm | ReadOtherPerm) & type;
    }

    QString fileName(FileName file) const override {
        const auto slash = m_name.lastIndexOf(u'/');
        switch (file) {
        case BaseName:
            return m_name.mid(slash + 1);
        case PathName:
        case AbsolutePathName:
        case CanonicalPathName:
            return m_name.left(slash);
        case AbsoluteLinkTarget:
        case BundleName:
        case JunctionName:
        case RawLinkPath:
            return {};
        default:
            return m_name;
        }
    }

    qint64 read(char* data, qint64 maxlen) override {
        const auto count = std::min<qint64>(maxlen, m_data.size() - m_pos);
        if (count <= 0)
            return 0;
        std::memcpy(data, m_data.constData() + m_pos, static_cast<size_t>(count));
        m_pos += count;
        return count;
    }

    bool supportsExtension(Extension extension) const override { return extension == AtEndExtension; }

    bool extension(Extension extension, const ExtensionOption*, ExtensionReturn*) override {
        return extension == AtEndExtension && m_pos >= m_data.size();
    }

private:
    QString m_name;
    Generator m_generate;
    mutable QByteArray m_data;
    qint64 m_pos = 0;
};

class ProcHandler final : public QAbstractFileEngineHandler {
public:
    std::unique_ptr<QAbstractFileEngine> create(const QString& fileName) const override {
        // absoluteFilePath() puts a drive letter in front
        const auto name = fileName.size() > 2 && fileName[1] == u':' ? fileName.sliced(2) : fileName;
        if (!name.startsWith(u"/proc/") && !name.startsWith(u"/sys/") && !name.startsWith(u"/etc/") &&
            !name.startsWith(u"/usr/"))
            return {};
        const auto it = files().constFind(name);
        return it == files().cend() ? nullptr : std::make_unique<ProcEngine>(name, *it);
    }
};

} // namespace

void installProcFs() {
    static const ProcHandler s_handler;
}

} // namespace caelestia::win
