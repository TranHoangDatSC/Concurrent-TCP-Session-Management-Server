
cmake_minimum_required(VERSION 3.16)

project(CTSMS
    VERSION 1.0
    DESCRIPTION "Concurrent TCP Session Management Server"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Enable testing
enable_testing()

# Find threading support
find_package(Threads REQUIRED)

# Build the protocol module
add_library(ctsms_protocol
    src/protocol.cpp
)

target_include_directories(ctsms_protocol
    PUBLIC
        ${PROJECT_SOURCE_DIR}/include
)

# Build the protocol tests
add_executable(protocol_tests
    tests/protocol_tests.cpp
)

target_link_libraries(protocol_tests
    PRIVATE ctsms_protocol
)

add_test(
    NAME ProtocolTests
    COMMAND protocol_tests
)

# Build the client handler tests
add_executable(client_handler_tests
    tests/client_handler_tests.cpp
    src/client_handler.cpp
)

target_link_libraries(client_handler_tests
    PRIVATE
        ctsms_protocol
        Threads::Threads
)

add_test(
    NAME ClientHandlerTests
    COMMAND client_handler_tests
)

# Build the TCP server
add_executable(ctsms_server
    src/main.cpp
    src/tcp_server.cpp
    src/client_handler.cpp
    src/user_manager.cpp
    src/session_manager.cpp
)

target_link_libraries(ctsms_server
    PRIVATE
        ctsms_protocol
        Threads::Threads
)

# Build the TCP client
add_executable(ctsms_client
    src/client_main.cpp
    src/tcp_client.cpp
)

target_link_libraries(ctsms_client
    PRIVATE
        ctsms_protocol
)
