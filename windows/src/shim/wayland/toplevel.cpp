#include "toplevel.hpp"

#include <windows.h>

#include "desktop.hpp"
#include "input.hpp"

namespace qs::wayland {

void Toplevel::activate() {
    auto* const window = reinterpret_cast<HWND>(handle);
    if (IsIconic(window))
        ShowWindowAsync(window, SW_RESTORE);
    caelestia::win::Desktop::instance()->reveal(handle);
    caelestia::win::takeForeground(handle);
}

void Toplevel::close() {
    PostMessageW(reinterpret_cast<HWND>(handle), WM_CLOSE, 0, 0);
}

} // namespace qs::wayland
