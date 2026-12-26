cmake_minimum_required(VERSION 3.14)
project(Testimonial LANGUAGES CXX)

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

if(DEFINED FIELD_TESTIMONIAL_FIXTURE_ZONE OR DEFINED FIELD_TESTIMONIAL_FIXTURE_PROGRAM)
    if(NOT DEFINED FIELD_TESTIMONIAL_FIXTURE_ZONE OR NOT DEFINED FIELD_TESTIMONIAL_FIXTURE_PROGRAM)
        message(FATAL_ERROR "Explicit loopback fixture requires both program and zone")
    endif()
    foreach(pin FIELD_TESTIMONIAL_FIXTURE_ZONE FIELD_TESTIMONIAL_FIXTURE_PROGRAM)
        string(LENGTH "${${pin}}" pin_size)
        if(NOT pin_size EQUAL 64 OR NOT "${${pin}}" MATCHES "^[0-9a-f]+$")
            message(FATAL_ERROR "Fixture program and zone must be canonical lowercase 32-byte hex")
        endif()
    endforeach()
    message(WARNING "Disposable fixture Testimonial; not for catalog or public testnet")
    add_compile_definitions(FIELD_TESTIMONIAL_LOCAL_FIXTURE=1
        FIELD_TESTIMONIAL_FIXTURE_ZONE="${FIELD_TESTIMONIAL_FIXTURE_ZONE}"
        FIELD_TESTIMONIAL_FIXTURE_PROGRAM="${FIELD_TESTIMONIAL_FIXTURE_PROGRAM}")
endif()

logos_module(
    NAME testimonial
    SOURCES
        src/testimonial.h
        src/testimonial_flow.hpp
        src/testimonial.cpp
)
