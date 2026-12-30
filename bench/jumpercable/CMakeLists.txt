# The reference service of bench/README.md on Jumpercable. The project builds it with its tests, so it cannot fall behind.
# Alone it needs the folder of Jumpercable: cmake -S bench/jumpercable -B build -DJUMPERCABLE_SOURCE=<folder>
cmake_minimum_required(VERSION 3.28)
project(fruits LANGUAGES C CXX)

if(NOT TARGET jumper::app)
    set(JUMPERCABLE_SOURCE "" CACHE PATH "The folder of Jumpercable")
    add_subdirectory(${JUMPERCABLE_SOURCE} jumpercable)
endif()

# OpenSSL comes from the system. Without it the service is built, says so when it starts, and stops.
find_package(OpenSSL 3 QUIET COMPONENTS Crypto)
if(OpenSSL_FOUND)
    message(STATUS "fruits: the token check uses OpenSSL ${OPENSSL_VERSION}")
else()
    message(STATUS "fruits: no OpenSSL, so the service is built without its token check and refuses to start")
endif()
add_executable(fruits src/fruit_api.cpp src/fruit_service.cpp src/main.cpp src/model.cpp src/settings.cpp $<IF:$<BOOL:${OpenSSL_FOUND}>,src/token_check.cpp,src/no_token_check.cpp>)
set_target_properties(fruits PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_link_libraries(fruits PRIVATE jumper::app jumper::async jumper::web jumper::sql jumper::postgres jumper::ops jumper::telemetry
                      $<$<BOOL:${OpenSSL_FOUND}>:OpenSSL::Crypto>)
if(TARGET jumper_build_flags)
    target_link_libraries(fruits PRIVATE jumper_build_flags)
endif()

if(JUMPER_BUILD_TESTS)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME fruits-run-test COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_test.py $<TARGET_FILE:fruits>
             $<IF:$<BOOL:${OpenSSL_FOUND}>,with-token-check,without-token-check>)
    if(OpenSSL_FOUND)
        jumper_add_test(fruits-token-test SOURCES tests/token_test.cpp src/token_check.cpp LIBRARIES jumper::json OpenSSL::Crypto)
        target_include_directories(fruits-token-test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../tests/support)
    endif()
endif()
