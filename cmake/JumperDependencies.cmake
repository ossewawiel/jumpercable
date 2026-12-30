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

# PostgreSQL's own client library, libpq 17.12, PostgreSQL Licence. Only its own files and those that it needs are taken out
# of the archive and built. It is built without TLS and Kerberos: see docs/releases/0.1/thin-slice.md.
set(jumper_libpq_SOURCE_DIR ${CMAKE_BINARY_DIR}/_deps/jumper_libpq-src)
if(NOT EXISTS ${jumper_libpq_SOURCE_DIR}/ready)
    set(archive ${CMAKE_BINARY_DIR}/_deps/postgresql-17.12.tar.gz)
    file(DOWNLOAD https://ftp.postgresql.org/pub/source/v17.12/postgresql-17.12.tar.gz ${archive}
        EXPECTED_HASH SHA256=b46f61048797e9cf1728dd4ac459831f5126c4745581f729500541c86e59a8ac)
    file(ARCHIVE_EXTRACT INPUT ${archive} DESTINATION ${jumper_libpq_SOURCE_DIR}
        PATTERNS */src/interfaces/libpq/*.[ch] */src/common/*.[ch] */src/port/*.[ch] */src/include/* */COPYRIGHT)
    file(REMOVE ${archive})
    file(TOUCH ${jumper_libpq_SOURCE_DIR}/ready)
endif()
set(pg ${jumper_libpq_SOURCE_DIR}/postgresql-17.12/src)
set(pg_sources
    interfaces/libpq/fe-auth-scram.c interfaces/libpq/fe-auth.c interfaces/libpq/fe-cancel.c interfaces/libpq/fe-connect.c
    interfaces/libpq/fe-exec.c interfaces/libpq/fe-lobj.c interfaces/libpq/fe-misc.c interfaces/libpq/fe-print.c
    interfaces/libpq/fe-protocol3.c interfaces/libpq/fe-secure.c interfaces/libpq/fe-trace.c interfaces/libpq/legacy-pqsignal.c
    interfaces/libpq/libpq-events.c interfaces/libpq/pqexpbuffer.c
    common/base64.c common/cryptohash.c common/encnames.c common/hmac.c common/ip.c common/md5.c common/md5_common.c
    common/link-canary.c common/pg_prng.c common/saslprep.c common/scram-common.c common/sha1.c common/sha2.c common/string.c common/unicode_norm.c common/wchar.c
    port/chklocale.c port/inet_net_ntop.c port/noblock.c port/pg_strong_random.c port/pgstrcasecmp.c port/pgstrsignal.c
    port/snprintf.c port/strerror.c port/strlcat.c port/strlcpy.c port/timingsafe_bcmp.c port/user.c)
if(WIN32)
    list(APPEND pg_sources interfaces/libpq/pthread-win32.c interfaces/libpq/win32.c port/explicit_bzero.c port/getpeereid.c port/inet_aton.c
        port/open.c port/win32common.c port/win32error.c port/win32gai_strerror.c port/win32ntdll.c port/win32setlocale.c port/win32stat.c port/dirmod.c port/pgsleep.c port/win32gettimeofday.c)
else()
    list(APPEND pg_sources port/getpeereid.c)
endif()
list(TRANSFORM pg_sources PREPEND ${pg}/)
add_library(jumper_libpq STATIC ${pg_sources})
set_target_properties(jumper_libpq PROPERTIES C_STANDARD 11 C_VISIBILITY_PRESET hidden)
target_include_directories(jumper_libpq SYSTEM INTERFACE ${pg}/interfaces/libpq ${pg}/include ${CMAKE_CURRENT_SOURCE_DIR}/cmake/libpq)
target_include_directories(jumper_libpq PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/cmake/libpq ${pg}/interfaces/libpq ${pg}/include ${pg}/port
    $<$<BOOL:${WIN32}>:${pg}/include/port/win32> $<$<C_COMPILER_ID:MSVC>:${pg}/include/port/win32_msvc>)
target_compile_definitions(jumper_libpq PRIVATE FRONTEND SO_MAJOR_VERSION=5 $<$<NOT:$<BOOL:${WIN32}>>:_GNU_SOURCE>
    $<$<BOOL:${WIN32}>:WIN32 __WINDOWS__ __WIN32__ _CRT_SECURE_NO_DEPRECATE _CRT_NONSTDC_NO_DEPRECATE>)
target_compile_options(jumper_libpq PRIVATE $<$<C_COMPILER_ID:MSVC>:/w> $<$<NOT:$<C_COMPILER_ID:MSVC>>:-w>)
target_link_libraries(jumper_libpq PUBLIC Threads::Threads $<$<BOOL:${WIN32}>:ws2_32 secur32 advapi32>)
