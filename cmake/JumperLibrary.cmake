# jumper_add_library(<module> SOURCES <files...> [DEPENDS <modules...>])
# jumper_add_library(<module> HEADERS_ONLY [DEPENDS <modules...>])
#
# Makes the target jumper-<module>, also named jumper::<module>.
#   - Its own sources build as C++23.
#   - Its public headers live in include/jumper/<module>/. Each one also compiles alone, as C++20, because that is
#     what a user's code may be (D-11). The generated target jumper-<module>-headers does that on every build.
#   - DEPENDS names the jumper modules whose headers its own headers include.
#   - PRIVATE_DEPENDS names what only its sources use: a library of somebody else, which reaches no user of the module (P-08).
#   - A source may include a header from the src/ of another module, as "base/src/text.hpp". Such a header is no promise.
#   - HEADERS_ONLY says that the module is designed and not built yet. Its examples type-check all the same. A module says
#     one of the two, so that a forgotten SOURCES does not pass as a design.
#   - A module with SOURCES needs a test: jumper_require_tests() refuses one without.
function(jumper_add_library module)
    cmake_parse_arguments(ARG "HEADERS_ONLY" "" "SOURCES;DEPENDS;PRIVATE_DEPENDS" ${ARGN})
    set(target jumper-${module})
    list(TRANSFORM ARG_DEPENDS PREPEND jumper::)
    if(ARG_SOURCES AND ARG_HEADERS_ONLY)
        message(FATAL_ERROR "jumper-${module}: SOURCES and HEADERS_ONLY do not go together")
    elseif(NOT ARG_SOURCES AND NOT ARG_HEADERS_ONLY)
        message(FATAL_ERROR "jumper-${module}: give SOURCES, or say HEADERS_ONLY for a module that is designed and not built yet")
    endif()

    if(ARG_SOURCES)
        set(scope PUBLIC)
        add_library(${target} STATIC ${ARG_SOURCES})
        set_target_properties(${target} PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
        target_include_directories(${target} PRIVATE ${PROJECT_SOURCE_DIR}/libs)
        target_link_libraries(${target} PRIVATE $<BUILD_INTERFACE:jumper_build_flags> ${ARG_PRIVATE_DEPENDS})
        set_property(GLOBAL APPEND PROPERTY JUMPER_BUILT_MODULES ${module})
    else()
        set(scope INTERFACE)
        add_library(${target} INTERFACE)
    endif()
    add_library(jumper::${module} ALIAS ${target})
    target_include_directories(${target} ${scope} $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
    target_compile_features(${target} ${scope} cxx_std_20)
    target_link_libraries(${target} ${scope} ${ARG_DEPENDS})

    file(GLOB_RECURSE headers CONFIGURE_DEPENDS RELATIVE ${CMAKE_CURRENT_SOURCE_DIR}/include
         ${CMAKE_CURRENT_SOURCE_DIR}/include/*.hpp)
    set(checks)
    foreach(header IN LISTS headers)
        string(MAKE_C_IDENTIFIER ${header} id)
        set(file ${CMAKE_CURRENT_BINARY_DIR}/header-check/${id}.cpp)
        # Included twice, so a missing include guard also fails.
        file(CONFIGURE OUTPUT ${file} CONTENT "#include <${header}>\n#include <${header}>\n")
        list(APPEND checks ${file})
    endforeach()
    if(checks) # A module may have none: jumper-net has no public header (D-65).
        add_library(${target}-headers OBJECT ${checks})
        set_target_properties(${target}-headers PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
        target_link_libraries(${target}-headers PRIVATE ${target} jumper_build_flags)
    endif()
endfunction()

# jumper_add_test(<name> SOURCES <files...> LIBRARIES <targets...> [INSIDE])
# A test is a user of the library, so it builds as C++20. INSIDE: it looks inside, and may include "base/src/text.hpp".
function(jumper_add_test name)
    cmake_parse_arguments(ARG "INSIDE" "" "SOURCES;LIBRARIES" ${ARGN})
    add_executable(${name} ${ARG_SOURCES})
    set_target_properties(${name} PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/tests/support $<$<BOOL:${ARG_INSIDE}>:${PROJECT_SOURCE_DIR}/libs>)
    target_link_libraries(${name} PRIVATE ${ARG_LIBRARIES} jumper_build_flags)
    add_test(NAME ${name} COMMAND ${name})
    set_property(GLOBAL APPEND PROPERTY JUMPER_TESTED_LIBRARIES ${ARG_LIBRARIES})
endfunction()

# jumper_require_tests()
#
# Call it once, after every module. It stops the configuration when a module with SOURCES has no test that links it.
# A test of another kind, such as the type-check of the examples, does not count for a module.
function(jumper_require_tests)
    get_property(modules GLOBAL PROPERTY JUMPER_BUILT_MODULES)
    get_property(tested GLOBAL PROPERTY JUMPER_TESTED_LIBRARIES)
    foreach(module IN LISTS modules)
        if(NOT "jumper::${module}" IN_LIST tested AND NOT "jumper-${module}" IN_LIST tested)
            message(FATAL_ERROR "No tests for jumper-${module}: a module with sources needs a jumper_add_test that links jumper::${module}")
        endif()
    endforeach()
endfunction()
