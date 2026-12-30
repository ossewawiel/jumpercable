# The examples and the sketches type-check against the public headers alone: as C++20, with the warnings of the build, and
# with no library to link (AG-10). An example becomes a program that runs when its modules are built.
function(jumper_type_check target)
    add_library(${target} OBJECT ${ARGN})
    set_target_properties(${target} PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF CXX_SCAN_FOR_MODULES OFF)
    target_include_directories(${target} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(${target} PRIVATE jumper::app jumper::async jumper::web jumper::sql jumper::postgres jumper::migrate jumper::telemetry jumper::ops jumper::test jumper_build_flags)
endfunction()

# Each example has its own main, so each one is a target of its own.
file(GLOB examples CONFIGURE_DEPENDS *.cpp)
foreach(example IN LISTS examples)
    cmake_path(GET example STEM name)
    jumper_type_check(jumper-example-${name} ${example})
endforeach()
file(GLOB sketches CONFIGURE_DEPENDS sketches/*.cpp)
jumper_type_check(jumper-sketches ${sketches} checks/common_names.cpp checks/moment_in_a_field.cpp checks/struct_that_a_row_fills.cpp
                  checks/field_list_by_reference.cpp)

# On Windows, every public header of every module builds after <windows.h>, without WIN32_LEAN_AND_MEAN. That header makes
# macros of everyday words: `small`, `near`, `far`, `min`, `max`, `interface`, `IN`, `OUT`, `ERROR`. A name in a public
# header that is one of those words stops the user's build, in our line, so it stops our build first. The list of headers
# is made here, so a new header is in it without a thought.
if(WIN32)
    file(GLOB_RECURSE public_headers CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/libs/*/include/jumper/*.hpp)
    set(after_windows "#include <windows.h>\n\n")
    foreach(header IN LISTS public_headers)
        string(REGEX REPLACE "^.*/include/(jumper/.*)$" "\\1" header ${header})
        string(APPEND after_windows "#include <${header}>\n")
    endforeach()
    file(CONFIGURE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/after_windows.cpp CONTENT "${after_windows}\nint headers_build_after_windows() { return 0; }\n" @ONLY)
    jumper_type_check(jumper-after-windows ${CMAKE_CURRENT_BINARY_DIR}/after_windows.cpp)
endif()

# The domain of the examples builds without the jumper include path (P-02).
add_library(jumper-examples-domain OBJECT checks/domain_without_jumper.cpp)
set_target_properties(jumper-examples-domain PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_include_directories(jumper-examples-domain PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(jumper-examples-domain PRIVATE jumper_build_flags)

# Each file in wrong/ must fail to compile, in the user's line, with the words of its first line (AG-06). One test runs them all.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
file(GLOB wrong_sources CONFIGURE_DEPENDS wrong/*.cpp)
set(modules base config container app log async json http web sql postgres migrate telemetry ops test)
if(MSVC)
    # The compiler needs the environment that only the build sets, so the test builds one target and reads its output.
    add_library(jumper-wrong-uses OBJECT EXCLUDE_FROM_ALL ${wrong_sources})
    set_target_properties(jumper-wrong-uses PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    target_include_directories(jumper-wrong-uses PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(jumper-wrong-uses PRIVATE jumper::app jumper::async jumper::web jumper::sql jumper::postgres jumper::migrate jumper::telemetry jumper::ops jumper::test jumper_build_flags)
    # No scan for modules (D-12): with the scan, the build compiles file by file and stops at the first files that fail.
    # Without it, one compiler run takes every file and reports on each.
    target_compile_options(jumper-wrong-uses PRIVATE /WX /MP)
    set_target_properties(jumper-wrong-uses PROPERTIES CXX_SCAN_FOR_MODULES OFF VS_GLOBAL_UseMultiToolTask false)
    add_test(NAME wrong-uses COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/wrong/check.py
        build ${CMAKE_COMMAND} ${CMAKE_BINARY_DIR} jumper-wrong-uses $<CONFIG> ${wrong_sources})
else()
    set(only_check -std=c++20 -fsyntax-only -Wall -Wextra -Werror -I${CMAKE_CURRENT_SOURCE_DIR})
    foreach(module IN LISTS modules)
        list(APPEND only_check -I${PROJECT_SOURCE_DIR}/libs/${module}/include)
    endforeach()
    add_test(NAME wrong-uses COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/wrong/check.py
        compile ${CMAKE_CXX_COMPILER} ${only_check} -- ${wrong_sources})
endif()
