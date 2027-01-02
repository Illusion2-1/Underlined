add_library(underlined_core STATIC
    domain/glossary.h domain/glossary.cpp domain/lookupresult.h
    domain/modelinfo.h ports/inferencemodels.h
    domain/history.h domain/historyranking.h domain/historyranking.cpp
    domain/textpreprocessor.h domain/textpreprocessor.cpp
    domain/terminology.h domain/terminology.cpp domain/translationpolicy.h domain/types.h domain/usage.h
    ports/apicatalog.h ports/apicatalog.cpp ports/capture.h ports/credentialstore.h ports/chatgptaccount.h
    ports/glossaryrepository.h ports/history.h ports/offlinemodels.h ports/requestfactory.h
    application/session.h application/session.cpp
    application/glossaryservice.h application/glossaryservice.cpp
    application/glossaryresolver.h application/glossaryresolver.cpp
    log.h log.cpp
)
target_include_directories(underlined_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/..")
target_link_libraries(underlined_core PUBLIC Qt6::Core tl::expected)
