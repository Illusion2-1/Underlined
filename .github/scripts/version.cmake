cmake_minimum_required(VERSION 3.21)
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/Version.cmake")

set(publish false)
# Only default-branch pushes provide a base. The first VERSION establishes a baseline.
if(NOT "$ENV{PUSH_BASE}" MATCHES "^0*$")
    execute_process(COMMAND git ls-tree --name-only "$ENV{PUSH_BASE}" -- VERSION
        OUTPUT_VARIABLE tracked COMMAND_ERROR_IS_FATAL ANY)
    if(tracked)
        execute_process(COMMAND git show "$ENV{PUSH_BASE}:VERSION"
            OUTPUT_VARIABLE previous OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
        string(STRIP "${previous}" previous)
        underlined_version_code("${previous}" previous_code)
        if(UNDERLINED_VERSION_CODE LESS previous_code)
            message(FATAL_ERROR "VERSION decreased from ${previous} to ${UNDERLINED_VERSION}")
        elseif(UNDERLINED_VERSION_CODE GREATER previous_code)
            set(publish true)
        endif()
    endif()
endif()

file(APPEND "$ENV{GITHUB_OUTPUT}"
    "version=${UNDERLINED_VERSION}\ncode=${UNDERLINED_VERSION_CODE}\npublish=${publish}\n")
