file(GLOB_RECURSE m3_headers RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" include/*.hpp)
file(GLOB_RECURSE m3_sources RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" src/*.cpp)
qml_module(m3shapes
    URI M3Shapes
    SOURCES ${m3_headers} ${m3_sources}
    LIBRARIES Qt::Quick
)
qt_add_shaders(m3shapes "m3shapes_shaders"
    PREFIX "/m3shapes"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/src"
    FILES
        src/shaders/smoothshape.vert
        src/shaders/smoothshape.frag
)
target_include_directories(m3shapes PUBLIC include PRIVATE include/m3shapes/qml)
