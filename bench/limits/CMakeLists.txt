# The service of check.py. The project builds it with its tests, so it cannot fall behind.
# Alone it needs the folder of Jumpercable: cmake -S bench/limits -B build -DJUMPERCABLE_SOURCE=<folder>
cmake_minimum_required(VERSION 3.28)
project(limits LANGUAGES C CXX)

if(NOT TARGET jumper::app)
    set(JUMPERCABLE_SOURCE "" CACHE PATH "The folder of Jumpercable")
    add_subdirectory(${JUMPERCABLE_SOURCE} jumpercable)
endif()

add_executable(limits main.cpp)
set_target_properties(limits PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
target_link_libraries(limits PRIVATE jumper::app jumper::async jumper::web)
if(TARGET jumper_build_flags)
    target_link_libraries(limits PRIVATE jumper_build_flags)
endif()
