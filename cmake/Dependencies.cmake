# Retain the Qt kit's toolchain. Only Conan's CMakeDeps generator is needed.
find_program(CONAN conan REQUIRED)
set(deps "${CMAKE_BINARY_DIR}/deps")
set(home "${CMAKE_BINARY_DIR}/conan-home")
file(MAKE_DIRECTORY "${home}")
configure_file(conan/settings_user.yml "${home}/settings_user.yml" COPYONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    conanfile.txt conan/windows-x64)

function(run_conan)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E env "CONAN_HOME=${home}"
        "${CONAN}" ${ARGN}
        WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
        COMMAND_ERROR_IS_FATAL ANY)
endfunction()

run_conan(profile detect --exist-ok -vwarning)
set(host default)
if(WIN32 AND CMAKE_CROSSCOMPILING)
    set(host "${PROJECT_SOURCE_DIR}/conan/windows-x64")
endif()
if(APPLE)
    set(host_args -s:h arch=armv8)
endif()
run_conan(install . -of "${deps}" -pr:b default -pr:h "${host}"
    -s:h "build_type=${CMAKE_BUILD_TYPE}" ${host_args} --build=missing -vwarning)
find_package(tl-expected CONFIG REQUIRED PATHS "${deps}" NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
