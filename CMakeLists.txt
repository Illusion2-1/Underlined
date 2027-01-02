cmake_minimum_required(VERSION 3.21)
include(cmake/Version.cmake)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")
project(Underlined VERSION "${UNDERLINED_VERSION}" LANGUAGES CXX C)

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

option(UNDERLINED_DEPLOY_RUNTIME "Stage Qt libraries, plugins and QML imports for distribution" OFF)
if(UNDERLINED_DEPLOY_RUNTIME AND WIN32)
    # Put the portable executable and its DLLs at the ZIP root.
    set(CMAKE_INSTALL_BINDIR ".")
elseif(UNDERLINED_DEPLOY_RUNTIME AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # Distribution plugins may have no ELF RPATH entry for CMake to resize.
    set(QT_DEPLOY_USE_PATCHELF ON)
endif()

# Let the linker discard individual unused functions in the static dependencies.
if(NOT ANDROID AND NOT APPLE AND NOT MSVC)
    add_compile_options("$<$<CONFIG:Release,MinSizeRel>:-ffunction-sections;-fdata-sections>")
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
if(ANDROID)
    add_subdirectory(src/android)
else()
    add_subdirectory(src/desktop)
endif()
add_subdirectory(src/ui)

if(NOT ANDROID)
    add_library(underlined_desktop_ui STATIC src/app/desktopactions.h src/app/desktopactions.cpp)
    target_link_libraries(underlined_desktop_ui PUBLIC underlined_ui underlined_desktop)
endif()

qt_add_executable(Underlined src/app/main.cpp)
if(ANDROID)
    # The NDK already enables section GC. Don't export whole archives from the app .so.
    target_link_options(Underlined PRIVATE "$<$<CONFIG:Release,MinSizeRel>:LINKER:--exclude-libs,ALL,--icf=safe>")
elseif(APPLE)
    target_link_options(Underlined PRIVATE "$<$<CONFIG:Release,MinSizeRel>:LINKER:-dead_strip,-x>")
elseif(MSVC)
    target_link_options(Underlined PRIVATE "$<$<CONFIG:Release,MinSizeRel>:/OPT:REF>")
else()
    target_link_options(Underlined PRIVATE "$<$<CONFIG:Release,MinSizeRel>:LINKER:--gc-sections,--strip-all>")
endif()
target_compile_definitions(Underlined PRIVATE UNDERLINED_VERSION="${PROJECT_VERSION}")
target_link_libraries(Underlined PRIVATE underlined_storage underlined_services underlined_ui underlined_uiplugin)
if(ANDROID)
    target_link_libraries(Underlined PRIVATE underlined_android)
else()
    find_package(Qt6 REQUIRED COMPONENTS Widgets)
    target_link_libraries(Underlined PRIVATE underlined_desktop_ui Qt6::Widgets)
endif()
set_target_properties(Underlined PROPERTIES
    # Let cmd and PowerShell wait for the GUI and inherit their stdout.
    WIN32_EXECUTABLE FALSE
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_INFO_PLIST "${PROJECT_SOURCE_DIR}/packaging/Info.plist.in"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    install(TARGETS Underlined RUNTIME DESTINATION bin)
    install(FILES packaging/io.underlined.Underlined.desktop DESTINATION share/applications)
    install(FILES src/ui/underlined.svg DESTINATION share/icons/hicolor/scalable/apps
            RENAME io.underlined.Underlined.svg)
elseif(WIN32)
    install(TARGETS Underlined RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    install(FILES packaging/register-protocol.ps1 DESTINATION "${CMAKE_INSTALL_BINDIR}")
    configure_file(packaging/underlined.manifest.in underlined.manifest @ONLY)
    configure_file(packaging/underlined.rc.in underlined.rc @ONLY)
    target_sources(Underlined PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/underlined.rc")
    if(MSVC)
        # The resource script already embeds the application manifest.
        target_link_options(Underlined PRIVATE /MANIFEST:NO)
    endif()
    set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/underlined.rc" PROPERTIES
        OBJECT_DEPENDS "${PROJECT_SOURCE_DIR}/packaging/underlined.ico;${CMAKE_CURRENT_BINARY_DIR}/underlined.manifest")
elseif(APPLE)
    install(TARGETS Underlined BUNDLE DESTINATION .)
    target_sources(Underlined PRIVATE packaging/underlined.icns)
    set_source_files_properties(packaging/underlined.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
endif()

if(UNDERLINED_DEPLOY_RUNTIME AND NOT ANDROID)
    install(FILES LICENSE CREDITS.md DESTINATION .)
    install(DIRECTORY LICENSES DESTINATION .)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        # Qt installed in a system lib directory is otherwise skipped along with its plugins.
        set(deploy_options POST_INCLUDE_REGEXES "/libQt6" INCLUDE_PLUGINS qwayland qxcb)
    endif()
    qt_generate_deploy_qml_app_script(
        TARGET Underlined
        OUTPUT_SCRIPT deploy_script
        NO_TRANSLATIONS
        EXCLUDE_PLUGIN_TYPES qmltooling
        ${deploy_options}
    )
    install(SCRIPT "${deploy_script}")
endif()

if(NOT CMAKE_CROSSCOMPILING)
    add_custom_target(run COMMAND Underlined DEPENDS Underlined USES_TERMINAL)

    include(CTest)
    if(BUILD_TESTING)
        find_package(Qt6 REQUIRED COMPONENTS Test)
        set(test_environment "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
        if(WIN32)
            file(TO_CMAKE_PATH "$ENV{SystemRoot}/Fonts" windows_fonts)
            list(APPEND test_environment "QT_QPA_FONTDIR=${windows_fonts}" "QT_FORCE_STDERR_LOGGING=1")
        endif()
        add_subdirectory(tests)
        add_test(NAME startup COMMAND Underlined --smoke-test)
        set_tests_properties(startup PROPERTIES
            ENVIRONMENT "${test_environment}"
            TIMEOUT 10
        )
    endif()
endif()

if(ANDROID)
    qt_policy(SET QTP0002 NEW)
    include(FetchContent)
    FetchContent_Declare(android_openssl
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        URL https://codeload.github.com/KDAB/android_openssl/tar.gz/b71f1470962019bd89534a2919f5925f93bc5779
        URL_HASH SHA256=6c1dfff0af367bba2f2c2a27f1c2061019537524dc7892ee8efbdc8e1c6224fa
        SOURCE_SUBDIR _source_only)
    FetchContent_MakeAvailable(android_openssl)
    include("${android_openssl_SOURCE_DIR}/android_openssl.cmake")
    add_android_openssl_libraries(Underlined)
    # androiddeployqt only scans plugins of modules directly linked to the app.
    target_link_libraries(Underlined PRIVATE Qt6::Sql)
    set_target_properties(Underlined PROPERTIES
        QT_ANDROID_MIN_SDK_VERSION 28
        QT_ANDROID_COMPILE_SDK_VERSION 36
        QT_ANDROID_TARGET_SDK_VERSION 36
        QT_ANDROID_SDK_BUILD_TOOLS_REVISION 36.0.0
        QT_ANDROID_PACKAGE_SOURCE_DIR "${PROJECT_SOURCE_DIR}/packaging/android"
        QT_ANDROID_PACKAGE_NAME "io.underlined.app"
        QT_ANDROID_VERSION_CODE "${UNDERLINED_VERSION_CODE}"
        QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}")
endif()
