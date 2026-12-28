set(UNDERLINED_SETUP_PRESETS "${CMAKE_CURRENT_SOURCE_DIR}/presets.json" CACHE FILEPATH
    "JSON array of first-run translation presets (use [] to disable the wizard)")

# Reject unexpected fields before the file can become part of a distributable.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${UNDERLINED_SETUP_PRESETS}")
include("${CMAKE_CURRENT_LIST_DIR}/ValidatePresets.cmake")
set_source_files_properties("${UNDERLINED_SETUP_PRESETS}" PROPERTIES QT_RESOURCE_ALIAS "presets.json")
qt_add_resources(underlined_ui setup_presets PREFIX "/" FILES "${UNDERLINED_SETUP_PRESETS}")
