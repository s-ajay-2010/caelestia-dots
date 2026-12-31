# Quickshell's QML modules for Windows. third_party/quickshell has the parts of the original
# that work as they are, the folders here have what talks to the system.
set(QS "${CMAKE_SOURCE_DIR}/third_party/quickshell")

function(qs_module target)
    qml_module(${target} ${ARGN})
    target_include_directories(${target} PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/core"
        "${CMAKE_CURRENT_SOURCE_DIR}/io" "${CMAKE_CURRENT_SOURCE_DIR}/wayland" "${CMAKE_CURRENT_SOURCE_DIR}/hyprland"
        "${CMAKE_CURRENT_SOURCE_DIR}/services" "${QS}/core" "${QS}/io" "${QS}/widgets")
    target_link_libraries(${target} PUBLIC caelestia-win)
endfunction()

file(GLOB core_sources CONFIGURE_DEPENDS "${QS}/core/*.cpp" "${QS}/core/*.hpp" core/*.cpp core/*.hpp)
qs_module(quickshell-core
    URI Quickshell
    SOURCES ${core_sources}
    LIBRARIES Qt::Quick Qt::QuickPrivate Qt::GuiPrivate ole32 oleaut32 shell32 dwmapi uuid gdi32 comctl32
)

file(GLOB io_sources CONFIGURE_DEPENDS "${QS}/io/*.cpp" "${QS}/io/*.hpp" io/*.cpp io/*.hpp)
set_source_files_properties("${QS}/io/FileView.qml" PROPERTIES QT_RESOURCE_ALIAS FileView.qml)
qs_module(quickshell-io
    URI Quickshell.Io
    SOURCES ${io_sources}
    QML_FILES "${QS}/io/FileView.qml"
    LIBRARIES quickshell-core Qt::Network
    DEPENDENCIES Quickshell
)

file(GLOB widget_sources CONFIGURE_DEPENDS "${QS}/widgets/*.cpp" "${QS}/widgets/*.hpp")
file(GLOB widget_qml CONFIGURE_DEPENDS "${QS}/widgets/*.qml")
foreach(file ${widget_qml})
    get_filename_component(name "${file}" NAME)
    set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()
qs_module(quickshell-widgets
    URI Quickshell.Widgets
    SOURCES ${widget_sources}
    QML_FILES ${widget_qml}
    LIBRARIES quickshell-core
    DEPENDENCIES Quickshell
)
qt_add_shaders(quickshell-widgets "quickshell-widgets-rect"
    PREFIX "/Quickshell/Widgets" BASE "${QS}/widgets"
    FILES "${QS}/widgets/shaders/cliprect.frag"
    OUTPUTS shaders/cliprect.frag.qsb
)
qt_add_shaders(quickshell-widgets "quickshell-widgets-rect-ub"
    PREFIX "/Quickshell/Widgets" BASE "${QS}/widgets"
    FILES "${QS}/widgets/shaders/cliprect.frag"
    OUTPUTS shaders/cliprect-ub.frag.qsb
    DEFINES CONTENT_UNDER_BORDER
)

file(GLOB wayland_sources CONFIGURE_DEPENDS wayland/*.cpp wayland/*.hpp)
qs_module(quickshell-wayland
    URI Quickshell.Wayland
    SOURCES ${wayland_sources}
    LIBRARIES quickshell-core gdi32
    DEPENDENCIES Quickshell
)

file(GLOB hyprland_sources CONFIGURE_DEPENDS hyprland/*.cpp hyprland/*.hpp)
qs_module(quickshell-hyprland
    URI Quickshell.Hyprland
    SOURCES ${hyprland_sources}
    LIBRARIES quickshell-core quickshell-wayland
    DEPENDENCIES Quickshell Quickshell.Wayland
)

# One module for each service, as they are imported by name. Types may only be in one of them
set(rt runtimeobject ole32 oleaut32)
qs_module(quickshell-winrt URI Quickshell.Services.Base
    SOURCES services/winrtthread.cpp services/winrtthread.hpp services/value.hpp
    LIBRARIES quickshell-core ${rt})
qs_module(quickshell-upower URI Quickshell.Services.UPower
    SOURCES services/upower.cpp services/upower.hpp
    LIBRARIES quickshell-core quickshell-winrt DEPENDENCIES Quickshell)
qs_module(quickshell-pipewire URI Quickshell.Services.Pipewire
    SOURCES services/pipewire.cpp services/pipewire.hpp
    LIBRARIES quickshell-core quickshell-winrt DEPENDENCIES Quickshell)
qs_module(quickshell-mpris URI Quickshell.Services.Mpris
    SOURCES services/mpris.cpp services/mpris.hpp
    LIBRARIES quickshell-core quickshell-winrt DEPENDENCIES Quickshell)
qs_module(quickshell-notifications URI Quickshell.Services.Notifications
    SOURCES services/notifications.cpp services/notifications.hpp
    LIBRARIES quickshell-core quickshell-winrt DEPENDENCIES Quickshell)
qs_module(quickshell-tray URI Quickshell.Services.SystemTray
    SOURCES services/systemtray.cpp services/systemtray.hpp services/trayicon.cpp services/trayicon.hpp
        services/traymenu.cpp services/traymenu.hpp
    LIBRARIES quickshell-core quickshell-winrt DEPENDENCIES Quickshell)
qs_module(quickshell-bluetooth URI Quickshell.Bluetooth
    SOURCES services/bluetooth.cpp services/bluetooth.hpp
    LIBRARIES quickshell-core quickshell-winrt Qt::Network ksuser uuid DEPENDENCIES Quickshell)

# Not part of the shell
qt_add_executable(tray-test EXCLUDE_FROM_ALL "${CMAKE_SOURCE_DIR}/tools/traytest.cpp")
target_link_libraries(quickshell-tray PUBLIC oleacc)
target_link_libraries(tray-test PRIVATE quickshell-tray)
set_target_properties(tray-test PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
