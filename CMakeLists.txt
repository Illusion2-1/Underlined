cmake_minimum_required(VERSION 3.21)
project(Underlined VERSION 0.1.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_SYSTEM_NAME MATCHES "^(Linux|Windows)$")
    if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$" OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "Underlined requires an x86_64 toolchain on Linux and Windows.")
    endif()
endif()

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build configuration" FORCE)
endif()
include(cmake/Dependencies.cmake)
add_subdirectory(cmake/bergamot EXCLUDE_FROM_ALL)
add_subdirectory(cmake/mbedtls EXCLUDE_FROM_ALL)
find_package(Qt6 6.5 REQUIRED COMPONENTS Gui Sql Network Quick QuickControls2 Concurrent)
qt_standard_project_setup(REQUIRES 6.5)

set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml")
add_subdirectory(src/core)
add_subdirectory(src/storage)
add_subdirectory(src/services)
add_subdirectory(src/desktop)
add_subdirectory(src/ui)

qt_add_executable(Underlined src/app/main.cpp)
target_compile_definitions(Underlined PRIVATE UNDERLINED_VERSION="${PROJECT_VERSION}")
target_link_libraries(Underlined PRIVATE underlined_storage underlined_services underlined_ui underlined_uiplugin)
set_target_properties(Underlined PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    install(TARGETS Underlined RUNTIME DESTINATION bin)
    install(FILES packaging/io.underlined.Underlined.desktop DESTINATION share/applications)
endif()

if(NOT CMAKE_CROSSCOMPILING)
    add_custom_target(run COMMAND Underlined DEPENDS Underlined USES_TERMINAL)

    include(CTest)
    if(BUILD_TESTING)
        find_package(Qt6 REQUIRED COMPONENTS Test)
        add_subdirectory(tests)
        add_test(NAME startup COMMAND Underlined --smoke-test)
        set_tests_properties(startup PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
            TIMEOUT 10
        )
    endif()
endif()
