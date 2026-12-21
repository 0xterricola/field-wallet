cmake_minimum_required(VERSION 3.21)
project(TestimonialDemoBackendTests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Core RemoteObjects Test)
enable_testing()
add_executable(testimonial_demo_backend_tests
    test_backend.cpp
    ../../src/TestimonialDemoBackend.cpp
    ../../src/TestimonialDemoBackend.h)
qt6_add_repc_sources(testimonial_demo_backend_tests ../../src/TestimonialDemoBackend.rep)
target_include_directories(testimonial_demo_backend_tests PRIVATE stubs ../../src "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(testimonial_demo_backend_tests PRIVATE Qt6::Core Qt6::RemoteObjects Qt6::Test)
add_test(NAME testimonial_demo_backend_tests COMMAND testimonial_demo_backend_tests)
