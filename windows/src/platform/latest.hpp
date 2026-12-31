#pragma once

#include <atomic>
#include <functional>
#include <mutex>

#include <qthreadpool.h>

namespace caelestia::win {

/// The last known value of something that is slow to read. Each get() has the next one read on another thread,
/// so the interface never waits. Must outlive the program's threads, so make it static.
template <typename T> class Latest {
public:
    explicit Latest(std::function<T()> read)
        : m_read(std::move(read)) {}

    T get() {
        if (!m_busy.exchange(true)) {
            QThreadPool::globalInstance()->start([this] {
                auto value = m_read();
                {
                    const std::scoped_lock lock(m_mutex);
                    m_value = std::move(value);
                }
                m_busy = false;
            });
        }
        const std::scoped_lock lock(m_mutex);
        return m_value;
    }

private:
    std::function<T()> m_read;
    std::mutex m_mutex;
    T m_value{};
    std::atomic_bool m_busy = false;
};

} // namespace caelestia::win
