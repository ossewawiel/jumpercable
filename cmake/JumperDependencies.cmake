# The libraries that stand behind our own sources. Each one is pinned to a version and to the checksum of its archive, and
# none of them reaches a public header (P-08). docs/releases/0.1/thin-slice.md says why each was chosen.
include(FetchContent)

# asio 1.38.2, Boost Software License 1.0. Headers only: event loops, sockets and timers.
FetchContent_Declare(jumper_asio
    URL https://github.com/chriskohlhoff/asio/archive/refs/tags/asio-1-38-2.tar.gz
    URL_HASH SHA256=9f2648fa483e58a6bf848d970ee0ea650ca19ed7769dfa520ed4f7b8d27af1db
    SOURCE_SUBDIR no-build-file-is-wanted)
# libyaml 0.2.7, MIT. Only the files that read are built.
FetchContent_Declare(jumper_yaml
    URL https://github.com/yaml/libyaml/releases/download/0.2.7/yaml-0.2.7.tar.gz
    URL_HASH SHA256=0c39256b8be0fc689f5c7bfdea1bc9f3fb1fd648468fd3cc6fd375e09ffb6f13
    SOURCE_SUBDIR no-build-file-is-wanted)
FetchContent_MakeAvailable(jumper_asio jumper_yaml)

find_package(Threads REQUIRED)
add_library(jumper_asio_headers INTERFACE)
target_include_directories(jumper_asio_headers SYSTEM INTERFACE ${jumper_asio_SOURCE_DIR}/include)
target_compile_definitions(jumper_asio_headers INTERFACE ASIO_STANDALONE ASIO_NO_DEPRECATED
    $<$<PLATFORM_ID:Windows>:_WIN32_WINNT=0x0A00 WIN32_LEAN_AND_MEAN NOMINMAX>)
target_link_libraries(jumper_asio_headers INTERFACE Threads::Threads $<$<PLATFORM_ID:Windows>:ws2_32 mswsock>)

add_library(jumper_yaml_reader STATIC
    ${jumper_yaml_SOURCE_DIR}/src/api.c ${jumper_yaml_SOURCE_DIR}/src/reader.c
    ${jumper_yaml_SOURCE_DIR}/src/scanner.c ${jumper_yaml_SOURCE_DIR}/src/parser.c)
target_include_directories(jumper_yaml_reader SYSTEM PUBLIC ${jumper_yaml_SOURCE_DIR}/include)
target_compile_definitions(jumper_yaml_reader PUBLIC YAML_DECLARE_STATIC
    PRIVATE YAML_VERSION_MAJOR=0 YAML_VERSION_MINOR=2 YAML_VERSION_PATCH=7 YAML_VERSION_STRING="0.2.7"
    $<$<C_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>)
