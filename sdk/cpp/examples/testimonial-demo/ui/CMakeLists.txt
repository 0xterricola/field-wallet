cmake_minimum_required(VERSION 3.14)
project(TestimonialDemoUIPlugin LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(DEFINED ENV{LOGOS_MODULE_BUILDER_ROOT})
    include($ENV{LOGOS_MODULE_BUILDER_ROOT}/cmake/LogosModule.cmake)
else()
    message(FATAL_ERROR "LogosModule.cmake not found. Set LOGOS_MODULE_BUILDER_ROOT.")
endif()

logos_module(
    NAME testimonial_demo_ui
    REP_FILE src/TestimonialDemoBackend.rep
    SOURCES
        src/TestimonialDemoPluginInterface.h
        src/TestimonialDemoPlugin.h
        src/TestimonialDemoPlugin.cpp
        src/TestimonialDemoBackend.h
        src/TestimonialDemoBackend.cpp
)
