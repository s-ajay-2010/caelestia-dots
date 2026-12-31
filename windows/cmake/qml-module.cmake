# The upstream build calls qml_module() from a helper that is not part of the
# exported sources, so this is a stand-in with the same arguments. Every module
# is a static library that is linked whole into the shell executable.
function(qml_module target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "URI;INCLUDE_PREFIX"
        "SOURCES;QML_FILES;QML_SINGLETONS;RESOURCES;LIBRARIES;DEPENDENCIES")

    if(arg_QML_SINGLETONS)
        set_source_files_properties(${arg_QML_SINGLETONS} PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
    endif()

    qt_add_library(${target} STATIC)
    qt_add_qml_module(${target}
        URI ${arg_URI}
        VERSION 1.0
        NO_PLUGIN
        NO_LINT
        NO_CACHEGEN
        SOURCES ${arg_SOURCES}
        QML_FILES ${arg_QML_SINGLETONS} ${arg_QML_FILES}
        RESOURCES ${arg_RESOURCES}
        IMPORTS ${arg_DEPENDENCIES}
    )
    target_include_directories(${target}
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
        PUBLIC ${CAELESTIA_INCLUDE_DIRS}
    )
    target_link_libraries(${target} PUBLIC Qt::Core Qt::Qml Qt::Gui ${arg_LIBRARIES})
    set_property(GLOBAL APPEND PROPERTY CAELESTIA_QML_MODULES ${target})
endfunction()
