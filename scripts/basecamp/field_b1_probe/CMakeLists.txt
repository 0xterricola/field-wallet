cmake_minimum_required(VERSION 3.14)

# TEST ONLY: see README.md. Not built by package.sh or the release workflow.
project(FieldB1Probe LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(DEFINED ENV{LOGOS_MODULE_BUILDER_ROOT})
    include($ENV{LOGOS_MODULE_BUILDER_ROOT}/cmake/LogosModule.cmake)
else()
    message(FATAL_ERROR "LogosModule.cmake not found. Set LOGOS_MODULE_BUILDER_ROOT.")
endif()

logos_module(
    NAME field_b1_probe
    SOURCES
        src/field_b1_probe.h
        src/field_b1_probe.cpp
        src/probe_gate.h
)
