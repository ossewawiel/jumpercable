jumper_add_library(config SOURCES src/bind.cpp src/config.cpp src/yaml.cpp DEPENDS base PRIVATE_DEPENDS jumper_yaml_reader)

if(JUMPER_BUILD_TESTS)
    jumper_add_test(config-test SOURCES tests/config_test.cpp LIBRARIES jumper::config INSIDE)
endif()
