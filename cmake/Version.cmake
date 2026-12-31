function(underlined_version_code version output)
    if(NOT version MATCHES "^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)$")
        message(FATAL_ERROR "VERSION must contain MAJOR.MINOR.PATCH without leading zeros")
    endif()
    # Reserve three decimal digits each for minor and patch, within Google's 2100000000 limit.
    if(CMAKE_MATCH_1 GREATER 2099 OR CMAKE_MATCH_2 GREATER 999 OR CMAKE_MATCH_3 GREATER 999
            OR version STREQUAL "0.0.0")
        message(FATAL_ERROR "VERSION must be positive with MAJOR <= 2099 and MINOR/PATCH <= 999")
    endif()
    math(EXPR code "${CMAKE_MATCH_1} * 1000000 + ${CMAKE_MATCH_2} * 1000 + ${CMAKE_MATCH_3}")
    set(${output} "${code}" PARENT_SCOPE)
endfunction()

file(READ "${CMAKE_CURRENT_LIST_DIR}/../VERSION" UNDERLINED_VERSION)
string(STRIP "${UNDERLINED_VERSION}" UNDERLINED_VERSION)
underlined_version_code("${UNDERLINED_VERSION}" UNDERLINED_VERSION_CODE)
