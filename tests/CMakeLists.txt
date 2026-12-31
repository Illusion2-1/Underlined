get_target_property(inference_sources underlined_inference SOURCES)
get_target_property(core_links underlined_core LINK_LIBRARIES)
get_target_property(inference_links underlined_inference LINK_LIBRARIES)
add_test(NAME architecture COMMAND "${CMAKE_COMMAND}"
    "-DCORE_LINKS=${core_links}" "-DINFERENCE_LINKS=${inference_links}"
    "-DINFERENCE_SOURCES=${inference_sources}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/architecture.cmake")

function(underlined_test name source)
    qt_add_executable(test_${name} ${source})
    target_include_directories(test_${name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(test_${name} PRIVATE Qt6::Test ${ARGN})
    add_test(NAME ${name} COMMAND test_${name})
    set_tests_properties(${name} PROPERTIES
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
        ENVIRONMENT "${test_environment}"
        TIMEOUT 15
    )
endfunction()

underlined_test(session core/test_session.cpp underlined_core)
underlined_test(terminology core/test_terminology.cpp underlined_core)

# Manual Release benchmark. Keep wall-clock measurements out of CTest.
add_executable(bench_glossary EXCLUDE_FROM_ALL core/bench_glossary.cpp)
target_link_libraries(bench_glossary PRIVATE underlined_core)

underlined_test(logging core/test_logging.cpp underlined_services)
add_dependencies(test_logging Underlined)
target_compile_definitions(test_logging PRIVATE UNDERLINED_APP_PATH="$<TARGET_FILE:Underlined>")
if(MINGW AND CMAKE_OBJDUMP)
    # A GUI binary also passes the redirected stdout test, but shells don't wait for it.
    add_test(NAME windows_console COMMAND "${CMAKE_OBJDUMP}" -p "$<TARGET_FILE:Underlined>")
    set_tests_properties(windows_console PROPERTIES PASS_REGULAR_EXPRESSION "Subsystem[ \t]+00000003")
endif()
underlined_test(services services/test_services.cpp underlined_services)
underlined_test(offline services/test_offline.cpp underlined_services underlined_storage)
set_tests_properties(offline PROPERTIES TIMEOUT 260)
underlined_test(glossary services/test_glossary.cpp underlined_services underlined_storage Qt6::Sql)
underlined_test(inference services/test_inference.cpp underlined_inference)
underlined_test(responses services/test_responses.cpp underlined_services)
underlined_test(gemini services/test_gemini.cpp underlined_services)
underlined_test(history services/test_history.cpp underlined_services underlined_storage)
underlined_test(chatgpt services/test_chatgpt.cpp underlined_services underlined_storage MbedTLS::mbedcrypto)
underlined_test(desktop desktop/test_desktop.cpp underlined_desktop)
underlined_test(uimodels ui/test_uimodels.cpp underlined_storage underlined_ui)
underlined_test(settings ui/test_settings.cpp underlined_services underlined_storage underlined_ui)
target_compile_definitions(test_settings PRIVATE TEST_CMAKE="${CMAKE_COMMAND}"
    TEST_PRESET_VALIDATOR="${PROJECT_SOURCE_DIR}/cmake/ValidatePresets.cmake")
underlined_test(ui ui/test_ui.cpp underlined_services underlined_storage underlined_desktop_ui underlined_uiplugin)
set_tests_properties(ui PROPERTIES TIMEOUT 90)
add_test(NAME popup_fractional_scale COMMAND test_ui popupResize)
set_tests_properties(popup_fractional_scale PROPERTIES
    ENVIRONMENT "${test_environment};QT_SCALE_FACTOR=1.7"
    TIMEOUT 30)

# Exercise the touch UI with a fake Activity without adding it to desktop packages.
if(Qt6_VERSION VERSION_GREATER_EQUAL 6.6)
    list(TRANSFORM UNDERLINED_MOBILE_VIEWS PREPEND "${PROJECT_SOURCE_DIR}/src/ui/")
    qt_add_resources(test_ui mobile_test
        PREFIX "/qt/qml/Underlined" BASE "${PROJECT_SOURCE_DIR}/src/ui/qml"
        FILES ${UNDERLINED_MOBILE_VIEWS})
endif()

option(UNDERLINED_KDE_TESTS "Run native shortcut and selection tests in a private KWin session" OFF)
if(UNDERLINED_KDE_TESTS AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Qt6 REQUIRED COMPONENTS Widgets)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(XTEST REQUIRED IMPORTED_TARGET xcb-xtest xcb)
    qt_add_executable(test_kde desktop/test_kde.cpp)
    target_include_directories(test_kde PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(test_kde PRIVATE underlined_storage underlined_desktop_ui underlined_uiplugin Qt6::Widgets Qt6::Test PkgConfig::XTEST)
    add_test(NAME kde COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/desktop/kde-session.sh" $<TARGET_FILE:test_kde>)
    set_tests_properties(kde PROPERTIES TIMEOUT 30)
endif()
