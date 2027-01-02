add_library(underlined_desktop STATIC
    screencapture.h screencapture.cpp
    desktop.h desktop.cpp
    importlinks.h importlinks.cpp
)
target_link_libraries(underlined_desktop PUBLIC underlined_core Qt6::Gui Qt6::Network)

if(WIN32)
    target_sources(underlined_desktop PRIVATE windows/credentials.cpp windows/windows.cpp
        windows/selection.h windows/selection.cpp windows/clipboarddata.h)
    target_link_libraries(underlined_desktop PRIVATE user32 gdi32 ole32 oleaut32 advapi32)
elseif(APPLE)
    target_sources(underlined_desktop PRIVATE macos/credentials.cpp macos/macos.cpp)
    target_link_libraries(underlined_desktop PRIVATE "-framework Carbon" "-framework ApplicationServices" "-framework Security")
else()
    find_package(Qt6 REQUIRED COMPONENTS DBus)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(ATSPI REQUIRED IMPORTED_TARGET atspi-2 gobject-2.0)
    target_sources(underlined_desktop PRIVATE linux/credentials.cpp linux/linuxdesktop.cpp linux/kdeshortcuts.cpp linux/linuxtext.cpp linux/selection.cpp)
    target_link_libraries(underlined_desktop PRIVATE Qt6::DBus PkgConfig::ATSPI)
    pkg_check_modules(XCB IMPORTED_TARGET xcb)
    if(XCB_FOUND)
        target_compile_definitions(underlined_desktop PRIVATE UNDERLINED_XCB)
        target_link_libraries(underlined_desktop PRIVATE PkgConfig::XCB)
    endif()
    pkg_check_modules(WAYLAND IMPORTED_TARGET wayland-client>=1.20)
    find_program(WAYLAND_SCANNER wayland-scanner)
    if(WAYLAND_FOUND AND WAYLAND_SCANNER)
        foreach(name ext-data-control-v1 wlr-layer-shell-unstable-v1)
            set(xml "${CMAKE_CURRENT_SOURCE_DIR}/linux/protocols/${name}.xml")
            set(out "${CMAKE_CURRENT_BINARY_DIR}/${name}")
            add_custom_command(OUTPUT "${out}.h" "${out}.c"
                COMMAND "${WAYLAND_SCANNER}" client-header "${xml}" "${out}.h"
                COMMAND "${WAYLAND_SCANNER}" private-code "${xml}" "${out}.c"
                DEPENDS "${xml}" VERBATIM)
            target_sources(underlined_desktop PRIVATE "${out}.h" "${out}.c")
        endforeach()
        target_sources(underlined_desktop PRIVATE linux/waylandselection.cpp)
        target_compile_definitions(underlined_desktop PRIVATE UNDERLINED_WAYLAND)
        target_include_directories(underlined_desktop PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
        target_link_libraries(underlined_desktop PRIVATE PkgConfig::WAYLAND)
    else()
        message(STATUS "Wayland native selection disabled. Install wayland-client and wayland-scanner.")
    endif()
endif()
