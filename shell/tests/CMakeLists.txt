cmake_minimum_required(VERSION 3.22)

# Supports both root shell build (-DNAOMI_BUILD_TESTS=ON) and standalone configuration
# (`cmake -B build-tests shell/tests` without libhybris).
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(naomi-solaris-tests LANGUAGES C CXX)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_AUTOMOC ON)
    set(QT_NO_PRIVATE_MODULE_WARNING ON)
    enable_testing()

    find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui GuiPrivate Qml Quick DBus
                                             WaylandCompositor WaylandCompositorPrivate Test)
    find_package(Qt6 6.5 QUIET COMPONENTS QuickTest)

    get_filename_component(NAOMI_SHELL_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
    add_library(naomi-device STATIC
        ${NAOMI_SHELL_ROOT}/device_profile.cpp
        ${NAOMI_SHELL_ROOT}/device_profile.h
    )
    set_target_properties(naomi-device PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(naomi-device PUBLIC ${NAOMI_SHELL_ROOT})
    target_link_libraries(naomi-device PUBLIC Qt6::Core)

    add_subdirectory(${NAOMI_SHELL_ROOT}/compositor ${CMAKE_CURRENT_BINARY_DIR}/compositor)
    add_subdirectory(${NAOMI_SHELL_ROOT}/touch ${CMAKE_CURRENT_BINARY_DIR}/touch)
else()
    set(NAOMI_SHELL_ROOT "${CMAKE_SOURCE_DIR}")
    set(CMAKE_AUTOMOC ON)
endif()

add_executable(naomi-solaris-tests
    tst_solaris_controllers.cpp
    ${NAOMI_SHELL_ROOT}/app/display_stats.cpp
    ${NAOMI_SHELL_ROOT}/app/display_stats.h
    ${NAOMI_SHELL_ROOT}/app/android_apps.cpp
    ${NAOMI_SHELL_ROOT}/app/android_apps.h
    ${NAOMI_SHELL_ROOT}/app/android_scroll.cpp
    ${NAOMI_SHELL_ROOT}/app/android_scroll.h
    ${NAOMI_SHELL_ROOT}/app/android_sound.cpp
    ${NAOMI_SHELL_ROOT}/app/android_sound.h
)

target_include_directories(naomi-solaris-tests PRIVATE
    ${NAOMI_SHELL_ROOT}
    ${NAOMI_SHELL_ROOT}/app
    ${NAOMI_SHELL_ROOT}/display
)

target_link_libraries(naomi-solaris-tests PRIVATE
    naomi-compositor
    naomi-touch
    naomi-device
    Qt6::Test
    Qt6::WaylandCompositor
    Qt6::WaylandCompositorPrivate
)

add_test(NAME naomi-solaris-tests COMMAND naomi-solaris-tests)
set_tests_properties(naomi-solaris-tests PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

if(TARGET Qt6::QuickTest)
    add_executable(tst_solaris_qml
        tst_solaris_qml_main.cpp
    )
    target_include_directories(tst_solaris_qml PRIVATE
        ${NAOMI_SHELL_ROOT}
        ${NAOMI_SHELL_ROOT}/compositor
        ${NAOMI_SHELL_ROOT}/touch
    )
    target_link_libraries(tst_solaris_qml PRIVATE
        naomi-compositor
        naomi-touch
        naomi-device
        Qt6::QuickTest
        Qt6::Qml
        Qt6::Quick
        Qt6::Test
    )

    if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
        set(_SOLARIS_QML_IMPORT_UI "${NAOMI_SHELL_ROOT}/ui")
        set(_SOLARIS_QML_IMPORT_APP "${NAOMI_SHELL_ROOT}/app/qml")
        set(_SOLARIS_SHADER_DIR "${CMAKE_BINARY_DIR}/shaders")
    else()
        set(_SOLARIS_QML_IMPORT_UI "${CMAKE_BINARY_DIR}/qml")
        set(_SOLARIS_QML_IMPORT_APP "${CMAKE_BINARY_DIR}/app/qml")
        set(_SOLARIS_SHADER_DIR "${CMAKE_BINARY_DIR}/app/shaders")
    endif()

    add_test(NAME tst_solaris_qml
        COMMAND tst_solaris_qml
            -input ${CMAKE_CURRENT_SOURCE_DIR}/qml/tst_solaris_shell.qml
            -import ${_SOLARIS_QML_IMPORT_UI}
            -import ${_SOLARIS_QML_IMPORT_APP}
    )
    set_tests_properties(tst_solaris_qml PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;NAOMI_SHADER_DIR=${_SOLARIS_SHADER_DIR}"
    )
endif()
