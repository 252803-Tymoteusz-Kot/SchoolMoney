cmake_minimum_required(VERSION 3.20)

project(
    SchoolMoney
    VERSION 1.0.0
    DESCRIPTION "SchoolMoney - School Class Financial Collections Management Web Application"
    LANGUAGES C
)

file(
    GLOB_RECURSE SRC_FILES 
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/*.c"
)

add_executable(
    schoolmoney_app 
    ${SRC_FILES}
)

target_include_directories(
    schoolmoney_app 
    PRIVATE /usr/include/postgresql
    PRIVATE /usr/include/openssl
    PRIVATE /usr/include/cjson
    PRIVATE /usr/include
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../include"
)

target_compile_options(
    schoolmoney_app
    PRIVATE -std=c23
    PRIVATE -g
    PRIVATE -O2
    PRIVATE -Wall
    PRIVATE -Wextra
    PRIVATE -Wno-unused-parameter
)

target_link_libraries(
    schoolmoney_app 
    PRIVATE pq
    PRIVATE ssl
    PRIVATE crypto
    PRIVATE uring
    PRIVATE cjson
)

set_target_properties(
    schoolmoney_app 
    PROPERTIES 
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/../../"
)
