# Trial 5. Not part of the library: nothing may build on it.
#   cmake -S trials/decorators -B build/decorators -G Ninja && cmake --build build/decorators && ctest --test-dir build/decorators
cmake_minimum_required(VERSION 3.28)
project(trial-decorators LANGUAGES CXX)
set(JUMPER_WARNINGS_AS_ERRORS ON)
include(../../cmake/JumperToolchain.cmake)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
link_libraries(jumper_build_flags)
find_package(Threads REQUIRED)
link_libraries(Threads::Threads)
if(TRIAL_SANITIZE)
    add_compile_options(-fsanitize=${TRIAL_SANITIZE} -fno-omit-frame-pointer)
    add_link_options(-fsanitize=${TRIAL_SANITIZE})
endif()
enable_testing()

# The library: C++23 inside.
add_library(decorators STATIC src/basics.cpp src/decorators.cpp)
target_include_directories(decorators PUBLIC include)
set_target_properties(decorators PROPERTIES CXX_STANDARD 23)

# The user's side: C++20.
set(CMAKE_CXX_STANDARD 20)
add_executable(works tests/works.cpp)
target_link_libraries(works PRIVATE decorators)
add_test(NAME works COMMAND works)
add_executable(measure EXCLUDE_FROM_ALL measure/measure.cpp)
target_link_libraries(measure PRIVATE decorators)

# Each of these must fail to compile, and with the words in its first line.
file(GLOB wrong CONFIGURE_DEPENDS tests/wrong/*.cpp)
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang") # only Clang sees a dead object behind a task
    file(GLOB wrong_clang CONFIGURE_DEPENDS tests/wrong/clang/*.cpp)
    list(APPEND wrong ${wrong_clang})
endif()
if(MSVC) # needs the environment of the compiler, which run.sh sets
    set(only_check /nologo /std:c++20 /permissive- /EHsc /Zs /I${CMAKE_CURRENT_SOURCE_DIR}/include)
else()
    set(only_check -std=c++20 -fsyntax-only -I${CMAKE_CURRENT_SOURCE_DIR}/include)
endif()
if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang") # only a warning otherwise, so our CMake target has to pass this on to its users
    list(APPEND only_check -Werror=return-stack-address)
endif()
foreach(file IN LISTS wrong)
    get_filename_component(name ${file} NAME_WE)
    add_test(NAME wrong-${name} COMMAND ${CMAKE_COMMAND} "-Dcompiler=${CMAKE_CXX_COMPILER}" "-Dflags=${only_check}" "-Dfile=${file}"
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/refused.cmake)
endforeach()
