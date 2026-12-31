# Win32 and WinRT code with no QML in it
add_library(caelestia-win STATIC
    browser.cpp browser.hpp
    desktop.cpp desktop.hpp
    input.cpp input.hpp
    power.cpp power.hpp
    reserve.cpp reserve.hpp
    procfs.cpp
    touchpad.cpp touchpad.hpp
    terminalscheme.cpp
    winpaths.cpp
    winutil.cpp
)
target_include_directories(caelestia-win PUBLIC .)
target_link_libraries(caelestia-win
    PUBLIC Qt::Core Qt::Gui
    PRIVATE Qt::CorePrivate Qt::Network Qt::WebSockets
        dwmapi dxgi iphlpapi pdh powrprof wtsapi32 user32 advapi32 shell32 ole32 uuid hid
)
target_compile_options(caelestia-win INTERFACE
    "$<$<COMPILE_LANGUAGE:CXX>:-include;${CMAKE_CURRENT_SOURCE_DIR}/winpaths.hpp>")
