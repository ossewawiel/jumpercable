jumper_add_library(app SOURCES src/application.cpp src/run.cpp src/start.cpp src/stop.cpp DEPENDS base config container log)

if(JUMPER_BUILD_TESTS)
    jumper_add_test(app-test SOURCES tests/app_test.cpp LIBRARIES jumper::app)
    # A program of its own, which a test starts, asks to stop, and looks at from outside.
    add_executable(app-run-program tests/run_program.cpp)
    set_target_properties(app-run-program PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
    target_link_libraries(app-run-program PRIVATE jumper::app jumper_build_flags)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_test(NAME app-run-test COMMAND Python3::Interpreter -B ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_test.py $<TARGET_FILE:app-run-program>)
endif()
