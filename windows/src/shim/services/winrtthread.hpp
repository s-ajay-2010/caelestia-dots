#pragma once

#include <functional>
#include <qobject.h>

namespace qs::service {

/// Runs `work` on the thread that talks to WinRT, where waiting is fine. Jobs run in order,
/// and errors are logged rather than thrown.
void onWinrtThread(const char* what, std::function<void()> work);
/// Runs `work` on the main thread, unless `context` is gone by then.
void onMainThread(QObject* context, std::function<void()> work);

} // namespace qs::service
