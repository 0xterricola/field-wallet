cmake_minimum_required(VERSION 3.21)
project(ProbeBackendTests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Core RemoteObjects Test)
enable_testing()
add_executable(probe_backend_tests
    test_backend.cpp
    ../../src/ProbeBackend.cpp
    ../../src/ProbeBackend.h)
qt6_add_repc_sources(probe_backend_tests ../../src/ProbeBackend.rep)
target_include_directories(probe_backend_tests PRIVATE stubs ../../src "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(probe_backend_tests PRIVATE Qt6::Core Qt6::RemoteObjects Qt6::Test)
add_test(NAME probe_backend_tests COMMAND probe_backend_tests)
