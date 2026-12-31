qt_add_executable(caelestia-cli main.cpp browserhost.cpp gcal.cpp recordhost.cpp reviews.cpp updates.cpp)
target_include_directories(caelestia-cli PRIVATE ${CAELESTIA_INCLUDE_DIRS})
target_link_libraries(caelestia-cli PRIVATE caelestia-win caelestia::caelestia Qt::Gui Qt::Network crypt32 ole32)
set_target_properties(caelestia-cli PROPERTIES
    OUTPUT_NAME caelestia
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
