#include "sensorslib.hpp"

#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>

#include <memory>
#include <mutex>

#include "latest.hpp"

namespace caelestia::shell::services::sensorslib {

namespace {

// ACPI thermal zones are the only temperatures Windows gives out without a driver
class ThermalZones {
public:
    ThermalZones() {
        if (PdhOpenQueryW(nullptr, 0, &m_query) != ERROR_SUCCESS)
            return;
        if (PdhAddEnglishCounterW(m_query, L"\\Thermal Zone Information(*)\\Temperature", 0, &m_counter) !=
            ERROR_SUCCESS)
            m_counter = nullptr;
    }

    std::optional<double> hottest() {
        const std::scoped_lock lock(m_mutex);
        if (!m_counter || PdhCollectQueryData(m_query) != ERROR_SUCCESS)
            return std::nullopt;
        DWORD bytes = 0;
        DWORD count = 0;
        if (PdhGetFormattedCounterArrayW(m_counter, PDH_FMT_DOUBLE, &bytes, &count, nullptr) != PDH_MORE_DATA)
            return std::nullopt;
        const auto buffer = std::make_unique<char[]>(bytes);
        auto* const items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buffer.get());
        if (PdhGetFormattedCounterArrayW(m_counter, PDH_FMT_DOUBLE, &bytes, &count, items) != ERROR_SUCCESS)
            return std::nullopt;
        std::optional<double> best;
        for (DWORD i = 0; i < count; ++i) {
            const double celsius = items[i].FmtValue.doubleValue - 273.15;
            if (celsius > 0 && celsius < 130 && (!best || celsius > *best))
                best = celsius;
        }
        return best;
    }

private:
    std::mutex m_mutex;
    PDH_HQUERY m_query = nullptr;
    PDH_HCOUNTER m_counter = nullptr;
};

} // namespace

void ensureInit() {}

std::optional<double> cpuPackageTemp() {
    static win::Latest<std::optional<double>> s_hottest([] {
        static ThermalZones s_zones;
        return s_zones.hottest();
    });
    return s_hottest.get();
}

std::optional<double> gpuPciAverageTemp() {
    return std::nullopt;
}

} // namespace caelestia::shell::services::sensorslib
