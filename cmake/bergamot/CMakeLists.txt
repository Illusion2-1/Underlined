# Firefox's v0.6.0 inference sources and the submodules used by the CPU decoder.
# Fetch only source archives. In particular, no weights are needed to build or run tests.
include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
set(CMAKE_AUTOMOC OFF)
set(CMAKE_AUTOUIC OFF)
set(CMAKE_POLICY_VERSION_MINIMUM 3.10)
set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(BUILD_SHARED_LIBS OFF)
set(CMAKE_CXX_EXTENSIONS ON)

function(bergamot_source name repository revision hash destination)
    FetchContent_Declare(${name}
        URL "https://codeload.github.com/${repository}/tar.gz/${revision}"
        URL_HASH "SHA256=${hash}"
        SOURCE_DIR "${destination}"
        SOURCE_SUBDIR _source_only)
    FetchContent_MakeAvailable(${name})
endfunction()

set(base "${CMAKE_CURRENT_BINARY_DIR}/src")
set(engine "${base}/inference")
set(marian_src "${engine}/marian-fork/src")
set(third "${marian_src}/3rd_party")
bergamot_source(mozilla_translations mozilla/translations 1de4a085d3a7afb625c51a60aabb5ad298e4059f
    dc57f75cabbb9e057ee386be42fe181a6c5c293f739aab5847f8d362b59a5687 "${base}")
bergamot_source(bergamot_sentencepiece browsermt/sentencepiece ae41b7740d7006596bb9257e83340b2620db9d00
    4d2148ae7e240cd113586004d2cf0102f7ab1bae363b91b2934ee83c5ae3dbbe "${third}/sentencepiece")
bergamot_source(bergamot_ssplit browsermt/ssplit-cpp a311f9865ade34db1e8e080e6cc146f55dafb067
    937ded1229ee69f340772056a4ff6daaede5b899f12c4c7b091c40f430c56fd8 "${base}/ssplit")
bergamot_source(bergamot_pcre2 PCRE2Project/pcre2 pcre2-10.46
    ffde0c6ead457c4f8edcd8f9ce490bbabd30adabdfd179ecaddd320946cf3872 "${base}/pcre2")
set(PCRE2_BUILD_TESTS OFF)
set(PCRE2_BUILD_PCRE2GREP OFF)
add_subdirectory("${base}/pcre2" pcre2 EXCLUDE_FROM_ALL)
set(split "${base}/ssplit/src/ssplit")
add_library(ssplit STATIC "${split}/ssplit.cpp" "${split}/regex.cpp")
target_include_directories(ssplit PUBLIC "${split}")
target_link_libraries(ssplit PUBLIC pcre2-8-static)

set(EXT_LIBS sentencepiece-static)
if(APPLE OR ANDROID_ABI STREQUAL "arm64-v8a")
    bergamot_source(bergamot_ruy google/ruy 2d950b3bfa7ebfbe7a97ecb44b1cc4da5ac1d6f0
        6593ec4323ae69e542bde97711d5680069cb802301512063289b1103c5374244 "${third}/ruy")
    bergamot_source(bergamot_cpuinfo pytorch/cpuinfo 5916273f79a21551890fd3d56fc5375a78d1598d
        f3c16d5d393d6d1fa6b6ed8621dd0a535552df9bc88cbba739375dde38a93142 "${third}/ruy/third_party/cpuinfo")
    bergamot_source(bergamot_simd browsermt/simd_utils d0793d86aea9036a5bc77b9ca7791dff024168ca
        829325e164ee2be5dffed51ccf8cc4b776edbb4269d174e79f6708fd89fca59f "${third}/simd_utils")
    set(USE_RUY ON)
    add_compile_definitions(ARM FMA SSE USE_RUY_SGEMM=1)
    add_compile_options(-flax-vector-conversions -fno-strict-aliasing)
    list(APPEND EXT_LIBS ruy)
else()
    bergamot_source(bergamot_intgemm kpu/intgemm f7401513da71758dacce52fed1c7855549abee59
        8e827c445dbb1b117a9667616bac23b3c945e626da0a3466786cfd058ed2f41d "${third}/intgemm")
    bergamot_source(bergamot_onnxjs browsermt/onnxjs 924924b08e9596b41aeebada4a172f026be95f5a
        3821ba42d187d7011cc860dc1133fb295ac9d97a0a35c5bf08554229fc7b44cd "${third}/onnxjs")
    bergamot_source(bergamot_eigen abhi-agg/eigen-git-mirror fff37f4ca0397af9ed7e04f3bd6b893a1ea2b08e
        409ff3721d8046a4539cb13a8eb93e97b614ea1da1baddb90166f8145cd41f30 "${third}/eigen")
    add_library(eigen INTERFACE)
    target_include_directories(eigen SYSTEM INTERFACE "${third}/eigen")
    set(ONNXJS_SGEMM ON)
    add_subdirectory("${third}/onnxjs/src" sgemm EXCLUDE_FROM_ALL)
    set(USE_INTGEMM ON)
    add_compile_definitions(USE_INTGEMM=1 USE_ONNX_SGEMM=1 USE_SSE2)
    if(NOT MSVC)
        add_compile_options(-msse4.1)
    endif()
    list(APPEND EXT_LIBS intgemm onnx-sgemm)
endif()

# Use Marian's inference-only source list natively, without its Git checkout,
# command-line programs, training, global crash handlers or external BLAS.
set(COMPILE_LIBRARY_ONLY ON)
set(USE_WASM_COMPATIBLE_SOURCE ON)
set(USE_SENTENCEPIECE ON)
set(SPM_BUILD_LIBRARY_ONLY ON)
set(SPM_ENABLE_TCMALLOC OFF)
add_compile_definitions(COMPILE_CPU=1 WASM_COMPATIBLE_SOURCE USE_SENTENCEPIECE _USE_INTERNAL_STRING_VIEW)
function(bergamot_replace path before after)
    file(READ "${path}" original)
    string(REPLACE "${before}" "${after}" patched "${original}")
    if(NOT patched STREQUAL original)
        file(WRITE "${path}" "${patched}")
    endif()
endfunction()
if(MINGW)
    # Linux cross builds use case-sensitive headers. MinGW has the Windows
    # aligned allocator, but no MSVC vcruntime.h.
    foreach(unit IN ITEMS entry_iterator temp)
        bergamot_replace("${third}/pathie-cpp/src/${unit}.cpp" "<Windows.h>" "<windows.h>")
    endforeach()
    foreach(header IN ITEMS "${engine}/src/translator/aligned.h" "${third}/intgemm/intgemm/aligned.h")
        bergamot_replace("${header}" "#include <vcruntime.h>" "")
        bergamot_replace("${header}" "#ifdef _MSC_VER" "#ifdef _WIN32")
    endforeach()
endif()
if(WIN32)
    list(APPEND EXT_LIBS shlwapi)
endif()
file(READ "${marian_src}/CMakeLists.txt" contents)
string(FIND "${contents}" "# Generate git_revision.h" start)
if(NOT start EQUAL -1)
    string(FIND "${contents}" "# make sure all local dependencies" end)
    string(SUBSTRING "${contents}" 0 ${start} head)
    string(SUBSTRING "${contents}" ${end} -1 tail)
    file(WRITE "${marian_src}/CMakeLists.txt" "${head}${tail}")
    file(WRITE "${marian_src}/common/git_revision.h" "#define GIT_REVISION \"1de4a085\"\n")
endif()
bergamot_replace("${marian_src}/common/logging.cpp" "  setErrorHandlers();" "")
# The virtual create() keeps the entire trainer reachable even with section GC.
# Underlined only loads pre-trained vocabularies from verified model packs.
set(vocab "${marian_src}/data/sentencepiece_vocab.cpp")
file(READ "${vocab}" contents)
string(REGEX MATCH "  void create\\([^)]*\\) override \\{.*\n  \\}\n\n  void createFake\\(" training "${contents}")
if(NOT training)
    message(FATAL_ERROR "Unexpected Marian SentencePieceVocab::create implementation")
endif()
bergamot_replace("${vocab}" "${training}" [=[  void create(const std::string&, const std::vector<std::string>&, size_t) override {
    ABORT("SentencePiece training is not available in Underlined");
  }

  void createFake(]=])
set(PROJECT_VERSION_STRING v1.9.56)
configure_file("${marian_src}/common/project_version.h.in" "${marian_src}/common/project_version.h" @ONLY)
configure_file("${marian_src}/common/build_info.cpp.in" marian/common/build_info.cpp @ONLY)
add_subdirectory("${marian_src}" marian EXCLUDE_FROM_ALL)
get_property(includes DIRECTORY "${marian_src}" PROPERTY INCLUDE_DIRECTORIES)
target_include_directories(marian SYSTEM PUBLIC ${includes})
if(TARGET intgemm)
    target_compile_options(intgemm PRIVATE $<IF:$<CXX_COMPILER_ID:MSVC>,/WX-,-Wno-error>)
endif()
set(PROJECT_SOURCE_DIR "${engine}")
set(PROJECT_VERSION_STRING_FULL v0.6.0+1de4a085)
add_subdirectory("${engine}/src/translator" translator EXCLUDE_FROM_ALL)

# Keep Marian headers, CPU flags and compile definitions private to this target.
add_library(underlined_decoder STATIC
    ../../src/services/translation/bergamot/engine.h
    ../../src/services/translation/bergamot/engine.cpp)
target_link_libraries(underlined_decoder PRIVATE bergamot-translator-source)

if(ANDROID)
    # Old Ninja link depfiles may still request the trainer on the first rebuild.
    target_compile_options(sentencepiece_train-static PRIVATE -Wno-enum-constexpr-conversion)
endif()
