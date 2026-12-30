jumper_add_library(web SOURCES src/problem.cpp src/router.cpp src/take.cpp src/trace.cpp DEPENDS base container async json http
                   PRIVATE_DEPENDS jumper-net jumper-log jumper_asio_headers)

if(JUMPER_BUILD_TESTS)
    jumper_add_test(web-test SOURCES tests/web_test.cpp LIBRARIES jumper::web jumper::app jumper_asio_headers)
    target_include_directories(web-test PRIVATE ${PROJECT_SOURCE_DIR}/libs)
    # The first stage of the thin slice as a program, which a test asks from outside.
    add_executable(web-run-program tests/run_program.cpp)
    set_target_properties(web-run-program PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    target_link_libraries(web-run-program PRIVATE jumper::app jumper::async jumper::web jumper_build_flags)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME web-run-test COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_test.py $<TARGET_FILE:web-run-program>)
endif()
