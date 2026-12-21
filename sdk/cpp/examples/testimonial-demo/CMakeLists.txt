cmake_minimum_required(VERSION 3.14)
project(TestimonialDemo LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include($ENV{LOGOS_MODULE_BUILDER_ROOT}/cmake/LogosModule.cmake)

logos_module(
    NAME testimonial_demo
    SOURCES
        src/testimonial_demo.h
        src/testimonial_demo_flow.hpp
        src/testimonial_demo.cpp
)
