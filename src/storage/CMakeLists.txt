add_library(underlined_storage STATIC
    appsettings.h appsettings.cpp
    glossaryfile.h glossaryfile.cpp
    sqliteconnection.h sqliteconnection.cpp
    sqliteglossary.h sqliteglossary.cpp
    sqlitehistory.h sqlitehistory.cpp
    usagestore.h usagestore.cpp
)
target_link_libraries(underlined_storage PUBLIC underlined_core PRIVATE Qt6::Sql)
