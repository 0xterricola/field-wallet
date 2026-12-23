cmake_minimum_required(VERSION 3.14)
project(NativeRoutesProbeUIPlugin LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(DEFINED ENV{LOGOS_MODULE_BUILDER_ROOT})
    include($ENV{LOGOS_MODULE_BUILDER_ROOT}/cmake/LogosModule.cmake)
else()
    message(FATAL_ERROR "LogosModule.cmake not found. Set LOGOS_MODULE_BUILDER_ROOT.")
endif()

logos_module(
    NAME native_routes_probe_ui
    REP_FILE src/ProbeBackend.rep
    SOURCES
        src/ProbePluginInterface.h
        src/ProbePlugin.h
        src/ProbePlugin.cpp
        src/ProbeBackend.h
        src/ProbeBackend.cpp
)
