add_library(underlined_android STATIC androidinput.h androidinput.cpp credentials.cpp)
target_link_libraries(underlined_android PUBLIC underlined_core Qt6::Gui)
