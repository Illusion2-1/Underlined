target_link_libraries(underlined_decoder PRIVATE underlined_core Qt6::Concurrent)
add_library(underlined_inference STATIC
    credential.h vectorapi.h inference/input.h inference/inferencerun.h inference/inferencerun.cpp
    inference/translationconstraints.h inference/translationconstraints.cpp
    inference/discovery.h inference/discovery.cpp
    inference/outcome.h inference/drafthistory.h inference/drafthistory.cpp
    inference/prompts.h inference/prompts.cpp
    inference/tools/tool.h inference/tools/tool.cpp
    inference/tools/translation.cpp inference/tools/dictionary.cpp inference/tools/glossary.cpp
    inference/tools/review.cpp inference/tools/history.cpp
)
target_link_libraries(underlined_inference PUBLIC underlined_core)

add_library(underlined_services STATIC
    apifactory.h apifactory.cpp providers.h
    network/http.h network/http.cpp
    network/httprequester.h network/httprequester.cpp
    network/networktrace.h network/networktrace.cpp
    inference/models.h inference/models.cpp
    inference/inputmapper.h inference/inputmapper.cpp
    inference/historylookup.h inference/historylookup.cpp
    inference/stream.h inference/stream.cpp
    inference/streambody.h inference/streambody.cpp
    inference/progress.h inference/progress.cpp
    inference/gemini/codec.h inference/gemini/codec.cpp
    inference/gemini/generate.cpp
    inference/openai/responses.cpp
    inference/openai/stream.h inference/openai/stream.cpp
    inference/chatgpt/client.h inference/chatgpt/client.cpp
    inference/chatgpt/accounthttp.h inference/chatgpt/accounthttp.cpp
    inference/chatgpt/authflow.h inference/chatgpt/authflow.cpp
    inference/chatgpt/oauth.h inference/chatgpt/oauth.cpp
    inference/chatgpt/profiles.h inference/chatgpt/profiles.cpp
    inference/chatgpt/responses.cpp
    inference/openai/codec.h inference/openai/codec.cpp
    inference/openai/preview.h inference/openai/preview.cpp
    translation/deepl.cpp
    translation/bergamot/models.h translation/bergamot/models.cpp
    dictionary/freedictionary.cpp
)
target_link_libraries(underlined_services PUBLIC underlined_inference Qt6::Network
    PRIVATE underlined_storage underlined_decoder MbedTLS::mbedcrypto Qt6::Concurrent)
if(WIN32)
    target_link_libraries(underlined_services PRIVATE crypt32)
endif()
qt_add_resources(underlined_services offline_catalog
    PREFIX "/bergamot"
    BASE "translation/bergamot"
    FILES translation/bergamot/models.json
)
