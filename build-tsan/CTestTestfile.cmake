# CMake generated Testfile for 
# Source directory: /home/ctsms/projects/Concurrent TCP Sessions Management Server
# Build directory: /home/ctsms/projects/Concurrent TCP Sessions Management Server/build-tsan
# 
# This file includes the relevant testing commands required for 
# testing this directory and lists subdirectories to be tested as well.
add_test(ProtocolTests "/home/ctsms/projects/Concurrent TCP Sessions Management Server/build-tsan/protocol_tests")
set_tests_properties(ProtocolTests PROPERTIES  _BACKTRACE_TRIPLES "/home/ctsms/projects/Concurrent TCP Sessions Management Server/CMakeLists.txt;97;add_test;/home/ctsms/projects/Concurrent TCP Sessions Management Server/CMakeLists.txt;0;")
add_test(ClientHandlerTests "/home/ctsms/projects/Concurrent TCP Sessions Management Server/build-tsan/client_handler_tests")
set_tests_properties(ClientHandlerTests PROPERTIES  _BACKTRACE_TRIPLES "/home/ctsms/projects/Concurrent TCP Sessions Management Server/CMakeLists.txt;123;add_test;/home/ctsms/projects/Concurrent TCP Sessions Management Server/CMakeLists.txt;0;")
add_test(PasswordHasherTests "/home/ctsms/projects/Concurrent TCP Sessions Management Server/build-tsan/password_hasher_tests")
set_tests_properties(PasswordHasherTests PROPERTIES  _BACKTRACE_TRIPLES "/home/ctsms/projects/Concurrent TCP Sessions Management Server/CMakeLists.txt;140;add_test;/home/ctsms/projects/Concurrent TCP Sessions Management Server/CMakeLists.txt;0;")
add_test(SessionManagerTests "/home/ctsms/projects/Concurrent TCP Sessions Management Server/build-tsan/session_manager_tests")
set_tests_properties(SessionManagerTests PROPERTIES  _BACKTRACE_TRIPLES "/home/ctsms/projects/Concurrent TCP Sessions Management Server/CMakeLists.txt;157;add_test;/home/ctsms/projects/Concurrent TCP Sessions Management Server/CMakeLists.txt;0;")
add_test(UserManagerTests "/home/ctsms/projects/Concurrent TCP Sessions Management Server/build-tsan/user_manager_tests")
set_tests_properties(UserManagerTests PROPERTIES  _BACKTRACE_TRIPLES "/home/ctsms/projects/Concurrent TCP Sessions Management Server/CMakeLists.txt;174;add_test;/home/ctsms/projects/Concurrent TCP Sessions Management Server/CMakeLists.txt;0;")
