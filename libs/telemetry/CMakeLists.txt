jumper_add_library(telemetry SOURCES src/exporter.cpp src/otlp.cpp src/recorder.cpp src/settings.cpp src/telemetry.cpp DEPENDS base container async
                   PRIVATE_DEPENDS jumper-config jumper-http jumper-log jumper_asio_headers)

if(JUMPER_BUILD_TESTS)
    jumper_add_test(telemetry-test SOURCES tests/telemetry_test.cpp LIBRARIES jumper::telemetry jumper::app jumper::web jumper::log jumper_asio_headers INSIDE)
endif()
