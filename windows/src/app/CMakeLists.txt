get_property(modules GLOBAL PROPERTY CAELESTIA_QML_MODULES)
qt_add_executable(caelestia-shell WIN32 main.cpp builtins.cpp network.cpp brightness.cpp blur.cpp windowblur.cpp windowblur.hpp workspaceslide.cpp workspaceslide.hpp keybinds.cpp testing.cpp)
target_include_directories(caelestia-shell PRIVATE . ../shim ../shim/core ../shim/io ../shim/hyprland ../shim/wayland ../shim/services)
# The type registrations have no symbol anything refers to, so whole archives it is
foreach(module ${modules})
    target_link_libraries(caelestia-shell PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,${module}>")
endforeach()
target_link_libraries(caelestia-shell PRIVATE caelestia-win Qt::Quick Qt::GuiPrivate Qt::QuickControls2 Qt::Svg Qt::Multimedia
    ws2_32 iphlpapi wlanapi wbemuuid oleaut32 ole32 dxva2 runtimeobject dwmapi d3d11 dcomp)
set_target_properties(caelestia-shell PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

add_custom_target(shell-qml ALL
    COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/stage.py" qml "${REPO}" "${CMAKE_BINARY_DIR}/bin/qml/qs"
    VERBATIM
)
