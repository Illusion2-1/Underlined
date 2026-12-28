target_link_libraries(underlined_decoder PRIVATE underlined_core Qt6::Concurrent)
add_library(underlined_services STATIC
    apifactory.h apifactory.cpp providers.h
    network/httprequester.h network/httprequester.cpp
    inference/openai/responses.cpp
    inference/openai/stream.h inference/openai/stream.cpp
    inference/chatgpt/client.h inference/chatgpt/client.cpp
    inference/chatgpt/oauth.h inference/chatgpt/oauth.cpp
    inference/chatgpt/profiles.h inference/chatgpt/profiles.cpp
    inference/chatgpt/responses.cpp
    inference/openai/tools.h inference/openai/tools.cpp
    translation/deepl.cpp
    translation/bergamot/models.h translation/bergamot/models.cpp
    dictionary/freedictionary.cpp
)
target_link_libraries(underlined_services PUBLIC underlined_core Qt6::Network PRIVATE underlined_decoder MbedTLS::mbedcrypto)
if(WIN32)
    target_link_libraries(underlined_services PRIVATE crypt32)
endif()
qt_add_resources(underlined_services offline_catalog
    PREFIX "/bergamot"
    BASE "translation/bergamot"
    FILES translation/bergamot/models.json
)
