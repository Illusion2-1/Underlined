add_library(underlined_core STATIC
    apicatalog.h apicatalog.cpp appsettings.h appsettings.cpp chatgptaccount.h capture.h lookupresult.h requestfactory.h types.h
    terminology.h terminology.cpp glossary.h glossary.cpp
    log.h log.cpp offlinemodels.h session.h session.cpp usage.h usage.cpp
)
target_include_directories(underlined_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(underlined_core PUBLIC Qt6::Core tl::expected PRIVATE Qt6::Sql)
