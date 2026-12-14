cmake_minimum_required(VERSION 3.16)

project(CTSMS
    VERSION 1.0
    DESCRIPTION "Concurrent TCP Session Management Server"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

enable_testing()

find_package(Threads REQUIRED)

# Find Argon2 library
find_library(ARGON2_LIBRARY
    NAMES argon2
)

if(NOT ARGON2_LIBRARY)
    message(FATAL_ERROR "Argon2 library not found. Install libargon2-dev.")
endif()

# Shared include directory
set(CTSMS_INCLUDE_DIR
    ${PROJECT_SOURCE_DIR}/include
)

# ==========================================
# Core Libraries
# ==========================================

add_library(ctsms_protocol
    src/protocol.cpp
)

target_include_directories(ctsms_protocol
    PUBLIC ${CTSMS_INCLUDE_DIR}
)

add_library(ctsms_password
    src/password_hasher.cpp
)

target_include_directories(ctsms_password
    PUBLIC ${CTSMS_INCLUDE_DIR}
)

target_link_libraries(ctsms_password
    PUBLIC ${ARGON2_LIBRARY}
)

add_library(ctsms_session
    src/session_manager.cpp
)

target_include_directories(ctsms_session
    PUBLIC ${CTSMS_INCLUDE_DIR}
)

target_link_libraries(ctsms_session
    PUBLIC Threads::Threads
)

add_library(ctsms_user
    src/user_manager.cpp
)

target_include_directories(ctsms_user
    PUBLIC ${CTSMS_INCLUDE_DIR}
)

target_link_libraries(ctsms_user
    PUBLIC
        ctsms_password
        Threads::Threads
)

# ==========================================
# Protocol Tests
# ==========================================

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

# ==========================================
# ClientHandler Tests
# ==========================================

add_executable(client_handler_tests
    tests/client_handler_tests.cpp
    src/client_handler.cpp
)

target_include_directories(client_handler_tests
    PRIVATE ${CTSMS_INCLUDE_DIR}
)

target_link_libraries(client_handler_tests
    PRIVATE
        ctsms_protocol
        ctsms_user
        ctsms_session
        ctsms_rate_limiter
        Threads::Threads
)

add_test(
    NAME ClientHandlerTests
    COMMAND client_handler_tests
)

# ==========================================
# PasswordHasher Tests
# ==========================================

add_executable(password_hasher_tests
    tests/password_hasher_tests.cpp
)

target_link_libraries(password_hasher_tests
    PRIVATE ctsms_password
)

add_test(
    NAME PasswordHasherTests
    COMMAND password_hasher_tests
)

# ==========================================
# SessionManager Tests
# ==========================================

add_executable(session_manager_tests
    tests/session_manager_tests.cpp
)

target_link_libraries(session_manager_tests
    PRIVATE ctsms_session
)

add_test(
    NAME SessionManagerTests
    COMMAND session_manager_tests
)

# ==========================================
# UserManager Tests
# ==========================================

add_executable(user_manager_tests
    tests/user_manager_tests.cpp
)

target_link_libraries(user_manager_tests
    PRIVATE ctsms_user
)

add_test(
    NAME UserManagerTests
    COMMAND user_manager_tests
)

# ==========================================
# TCP Server
# ==========================================

add_executable(ctsms_server
    src/main.cpp
    src/tcp_server.cpp
    src/client_handler.cpp
)

target_include_directories(ctsms_server
    PRIVATE ${CTSMS_INCLUDE_DIR}
)

target_link_libraries(ctsms_server
    PRIVATE
        ctsms_protocol
        ctsms_password
        ctsms_session
        ctsms_user
        ctsms_rate_limiter
        Threads::Threads
)

# ==========================================
# TCP Client
# ==========================================

add_executable(ctsms_client
    src/client_main.cpp
    src/tcp_client.cpp
)

target_include_directories(ctsms_client
    PRIVATE ${CTSMS_INCLUDE_DIR}
)

target_link_libraries(ctsms_client
    PRIVATE ctsms_protocol
)

# ==========================================
# Authentication Rate Limiter
# ==========================================

add_library(ctsms_rate_limiter
    src/authentication_rate_limiter.cpp
)

target_include_directories(ctsms_rate_limiter
    PUBLIC ${CTSMS_INCLUDE_DIR}
)

target_link_libraries(ctsms_rate_limiter
    PUBLIC Threads::Threads
)

# ==========================================
# Authentication Rate Limiter Tests
# ==========================================

add_executable(authentication_rate_limiter_tests
    tests/authentication_rate_limiter_tests.cpp
)

target_link_libraries(authentication_rate_limiter_tests
    PRIVATE ctsms_rate_limiter
)

add_test(
    NAME AuthenticationRateLimiterTests
    COMMAND authentication_rate_limiter_tests
)
