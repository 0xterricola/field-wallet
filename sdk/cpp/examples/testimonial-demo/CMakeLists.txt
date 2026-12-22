cmake_minimum_required(VERSION 3.14)
project(TestimonialDemo LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include($ENV{LOGOS_MODULE_BUILDER_ROOT}/cmake/LogosModule.cmake)

# Field Provider SDK (header-only): the flake passes the committed
# sdk/cpp/include; a plain CMake build of the checkout finds it beside us.
set(FIELD_PROVIDER_SDK_INCLUDE "$ENV{FIELD_PROVIDER_SDK_INCLUDE}")
if(NOT FIELD_PROVIDER_SDK_INCLUDE)
    set(FIELD_PROVIDER_SDK_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/../../include")
endif()
if(NOT EXISTS "${FIELD_PROVIDER_SDK_INCLUDE}/field/provider/client.hpp")
    message(FATAL_ERROR "Field Provider SDK headers not found at ${FIELD_PROVIDER_SDK_INCLUDE}")
endif()
include_directories(SYSTEM "${FIELD_PROVIDER_SDK_INCLUDE}")

logos_module(
    NAME testimonial_demo
    SOURCES
        src/testimonial_demo.h
        src/testimonial_demo_flow.hpp
        src/testimonial_demo.cpp
)
