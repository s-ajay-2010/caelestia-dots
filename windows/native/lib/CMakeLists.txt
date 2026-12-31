# Replaces upstream's build: one static library, without the Wayland, GTK, Hyprland
# and Chromium policy parts that have no use on Windows.
set(CMAKE_AUTOMOC ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(libav REQUIRED IMPORTED_TARGET libavcodec libavformat libavutil libswscale)

add_library(caelestia STATIC
    src/config/config.cpp src/config/apps.cpp src/config/paths.cpp src/config/scheme.cpp src/config/theme.cpp
    src/ipc/client.cpp src/ipc/protocol.cpp src/ipc/server.cpp
    src/media/analysis.cpp src/media/videopixels.cpp
    src/record/record.cpp
    src/scheme/dynamicscheme.cpp src/scheme/filescheme.cpp src/scheme/generator.cpp
    src/scheme/scheme.cpp src/scheme/smart.cpp
    src/screenshot/screenshot.cpp
    src/theme/util.cpp src/theme/discord.cpp src/theme/files.cpp src/theme/terminal.cpp src/theme/theme.cpp
    src/utils/cache.cpp src/utils/components.cpp src/utils/hypr.cpp src/utils/process.cpp
    src/utils/cacheworker.cpp src/utils/filewatcher.cpp
    src/wallpaper/wallpaper.cpp
    include/caelestia/ipc/common.hpp
    include/caelestia/ipc/server.hpp
    include/caelestia/utils/filewatcher.hpp
)
add_library(caelestia::caelestia ALIAS caelestia)
target_include_directories(caelestia PUBLIC include)
target_link_libraries(caelestia
    PUBLIC Qt::Core Qt::Gui Qt::Network Qt::Sql caelestia-win
    PRIVATE m3colours::m3colours PkgConfig::libav gdi32
)

file(GLOB_RECURSE scheme_files RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}/src/scheme"
    CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/scheme/data/*")
list(TRANSFORM scheme_files PREPEND "src/scheme/")
qt_add_resources(caelestia "schemes" PREFIX "/schemes" BASE src/scheme/data FILES ${scheme_files})

file(GLOB template_files RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
    CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/theme/data/*")
qt_add_resources(caelestia "templates" PREFIX "/templates" BASE src/theme/data FILES ${template_files})

# QML wrapper for the IPC server
qt_extract_metatypes(caelestia OUTPUT_FILES ipc_metatypes)
qml_module(caelestia-ipc-qml
    URI Caelestia.Ipc
    SOURCES src/ipc/qml.hpp
    LIBRARIES caelestia
)
target_include_directories(caelestia-ipc-qml PRIVATE src/ipc)
