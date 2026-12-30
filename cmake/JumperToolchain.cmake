# The supported floor (docs/spec/08-toolchain.md, section 1). An older compiler stops here, with one clear line.

function(jumper_require_compiler name minimum actual)
    if(actual VERSION_LESS minimum)
        message(FATAL_ERROR "Jumpercable needs ${name} ${minimum} or newer. This is ${actual}.")
    endif()
endfunction()

if(MSVC AND CMAKE_CXX_COMPILER_ID STREQUAL "MSVC")
    jumper_require_compiler("MSVC (Visual Studio 2026)" 19.52 ${CMAKE_CXX_COMPILER_VERSION})
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    jumper_require_compiler("GCC" 14 ${CMAKE_CXX_COMPILER_VERSION})
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    jumper_require_compiler("Clang" 20 ${CMAKE_CXX_COMPILER_VERSION})
endif()

# Flags for our own code only. A user never inherits them.
add_library(jumper_build_flags INTERFACE)
if(MSVC)
    target_compile_options(jumper_build_flags INTERFACE
        /W4 /permissive- /utf-8 /Zc:__cplusplus /Zc:preprocessor /EHsc /guard:cf
        /we4062 # A `switch` over an enum that names no `default` and forgets a value: off at /W4, and GCC and Clang stop there too (D-83).
        $<$<BOOL:${JUMPER_WARNINGS_AS_ERRORS}>:/WX>)
else()
    target_compile_options(jumper_build_flags INTERFACE
        -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Wnon-virtual-dtor -Wold-style-cast
        -fstack-protector-strong
        $<$<BOOL:${JUMPER_WARNINGS_AS_ERRORS}>:-Werror>)
    target_compile_definitions(jumper_build_flags INTERFACE _GLIBCXX_ASSERTIONS)
endif()

# On a machine where vcpkg is integrated into Visual Studio, its folder of headers comes before every system folder of ours,
# and its libraries are linked unasked. A build of Jumpercable uses what JumperDependencies.cmake names, and nothing else.
if(PROJECT_IS_TOP_LEVEL)
    list(APPEND CMAKE_VS_GLOBALS VcpkgEnabled=false)
endif()
