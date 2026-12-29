cmake_minimum_required(VERSION 3.28)
project(fruits CXX)

find_package(userver 3.3 EXACT COMPONENTS core chaotic otlp postgresql REQUIRED)

userver_add_sql_library(${PROJECT_NAME}_sql NAMESPACE fruits OUTPUT_DIR ${CMAKE_CURRENT_BINARY_DIR} SOURCE_DIR queries
                        SQL_FILES *.sql)
userver_target_generate_chaotic(
    ${PROJECT_NAME}_schemas
    GENERATE_SERIALIZERS
    LAYOUT "/components/schemas/([^/]*)/=fruits::{0}"
    OUTPUT_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated
    SCHEMAS ${CMAKE_CURRENT_SOURCE_DIR}/schemas/fruits.yaml
    RELATIVE_TO ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(${PROJECT_NAME} src/main.cpp src/fruit_service.cpp src/handlers.cpp src/token_check.cpp)
target_link_libraries(${PROJECT_NAME} PRIVATE ${PROJECT_NAME}_sql ${PROJECT_NAME}_schemas userver::core userver::otlp
                                              userver::postgresql)
