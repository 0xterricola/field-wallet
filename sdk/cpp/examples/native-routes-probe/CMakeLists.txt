cmake_minimum_required(VERSION 3.14)
project(NativeRoutesProbe LANGUAGES CXX)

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

# The Native Routes worked flow (sdk/cpp/examples/native-routes), unchanged.
set(NATIVE_ROUTES_EXAMPLE "$ENV{NATIVE_ROUTES_EXAMPLE}")
if(NOT NATIVE_ROUTES_EXAMPLE)
    set(NATIVE_ROUTES_EXAMPLE "${CMAKE_CURRENT_SOURCE_DIR}/../native-routes")
endif()
if(NOT EXISTS "${NATIVE_ROUTES_EXAMPLE}/native_routes_flow.hpp")
    message(FATAL_ERROR "native_routes_flow.hpp not found at ${NATIVE_ROUTES_EXAMPLE}")
endif()
include_directories("${NATIVE_ROUTES_EXAMPLE}")

logos_module(
    NAME native_routes_probe
    SOURCES
        src/native_routes_probe.h
        src/native_routes_probe.cpp
)
