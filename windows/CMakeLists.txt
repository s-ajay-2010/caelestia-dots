cmake_minimum_required(VERSION 3.25)
project(caelestia-windows VERSION 2.7.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(VERSION 2.7.0)
set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/modules")
set(QT_QML_GENERATE_QMLLS_INI OFF)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(PkgConfig REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS
    Core CorePrivate Gui GuiPrivate Qml QmlPrivate Quick QuickPrivate QuickControls2 QmlModels Network Sql Svg
    Concurrent Multimedia ShaderTools WebSockets)
qt_standard_project_setup(REQUIRES 6.10)
qt_policy(SET QTP0001 NEW)
qt_policy(SET QTP0004 NEW)
pkg_check_modules(Qalculate REQUIRED IMPORTED_TARGET libqalculate)
pkg_check_modules(Aubio REQUIRED IMPORTED_TARGET aubio)
pkg_check_modules(Fftw REQUIRED IMPORTED_TARGET fftw3)

# Upstream sources plus the Windows replacements, see tools/stage.py
set(REPO "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(STAGED "${CMAKE_BINARY_DIR}/staged")
execute_process(
    COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_CURRENT_SOURCE_DIR}/tools/stage.py" native "${REPO}" "${STAGED}"
    COMMAND_ERROR_IS_FATAL ANY
)
file(GLOB_RECURSE stage_inputs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/native/*")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${stage_inputs} tools/stage.py tools/native_patches.py)

# The colour library upstream fetches. Uses a clone next to this repository if there is one.
include(FetchContent)
FetchContent_Declare(m3colours
    GIT_REPOSITORY https://github.com/soramanew/m3colours.git
    GIT_TAG f38b9185357d22bd1b63e7dd14c0c044c268c4cd
)
if(NOT FETCHCONTENT_SOURCE_DIR_M3COLOURS AND EXISTS "${REPO}/../caelestia-src/m3colours/CMakeLists.txt")
    set(FETCHCONTENT_SOURCE_DIR_M3COLOURS "${REPO}/../caelestia-src/m3colours")
endif()
FetchContent_MakeAvailable(m3colours)

include(cmake/qml-module.cmake)
set(CAELESTIA_INCLUDE_DIRS "${STAGED}/shell" "${STAGED}/include" "${STAGED}/lib/include")

add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN WINVER=0x0A00 _WIN32_WINNT=0x0A00
    NTDDI_VERSION=0x0A00000C QT_NO_CAST_FROM_ASCII_WARNINGS)

add_subdirectory(src/platform)

add_library(caelestia-cava STATIC src/cava/cavacore.cpp)
target_include_directories(caelestia-cava PUBLIC src/cava)
target_link_libraries(caelestia-cava PRIVATE PkgConfig::Fftw)

add_library(rgbcx INTERFACE)
target_include_directories(rgbcx INTERFACE src/rgbcx)

add_library(caelestia-util STATIC
    "${STAGED}/shell/util/i18n.cpp"
    "${STAGED}/shell/util/mediatypes.cpp"
    "${STAGED}/shell/util/metaenum.cpp"
    "${STAGED}/shell/util/refgated.cpp"
)
qt_extract_metatypes(caelestia-util)
target_include_directories(caelestia-util PUBLIC ${CAELESTIA_INCLUDE_DIRS})
target_link_libraries(caelestia-util PUBLIC Qt::Core Qt::Gui Qt::Multimedia caelestia-win)

# Node macros expand to Q_OBJECT, automoc can't see it otherwise
list(APPEND CMAKE_AUTOMOC_MACRO_NAMES
    SETTINGS_NODE SETTINGS_NODE_NO_CTOR SETTINGS_LIST_TYPE SETTINGS_SINGLETON_DECL
    CONFIG_NODE CONFIG_NODE_NO_CTOR CONFIG_LIST_TYPE
    STATE_NODE_NO_CTOR
)

add_subdirectory("${STAGED}/m3shapes" m3shapes)
add_subdirectory("${STAGED}/lib" lib)
add_subdirectory("${STAGED}/shell" shell)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/shim/CMakeLists.txt")
    add_subdirectory(src/shim)
    add_subdirectory(src/app)
    add_subdirectory(src/cli)
endif()
