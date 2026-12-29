cmake_minimum_required(VERSION 3.16)

project(FieldProvider VERSION 0.1.0 LANGUAGES CXX)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include(CTest)

find_package(nlohmann_json 3.11 CONFIG REQUIRED)

add_library(field_provider INTERFACE)
add_library(Field::Provider ALIAS field_provider)

set_target_properties(field_provider PROPERTIES
    EXPORT_NAME Provider
)

target_compile_features(field_provider INTERFACE cxx_std_20)

target_include_directories(field_provider INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

target_link_libraries(field_provider INTERFACE
    nlohmann_json::nlohmann_json
)

if(BUILD_TESTING)
    foreach(suite types contract response client connection testimonial_flow balance_reader_flow poll_vote_flow native_routes_flow)
        add_executable(test_${suite} tests/test_${suite}.cpp)
        target_link_libraries(test_${suite} PRIVATE Field::Provider)

        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
            target_compile_options(test_${suite} PRIVATE
                -Wall -Wextra -Werror -pedantic
            )
        endif()

        add_test(NAME ${suite} COMMAND test_${suite})
    endforeach()

    # The installable Native Routes probe module against a recording
    # stand-in for Field's generated bindings (tests/probe_stubs).
    add_executable(test_native_routes_probe tests/test_native_routes_probe.cpp)
    target_include_directories(test_native_routes_probe PRIVATE
        tests/probe_stubs examples/native-routes)
    target_link_libraries(test_native_routes_probe PRIVATE Field::Provider)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(test_native_routes_probe PRIVATE -Wall -Wextra -Werror -pedantic)
    endif()
    add_test(NAME native_routes_probe COMMAND test_native_routes_probe)

    # The SDK against Field's real provider interface. The mirror is generated
    # from Field's module header, so a removed, renamed or re-argued Field
    # method breaks this build instead of hiding behind a hand-written mock.
    set(field_module_header
        "${CMAKE_CURRENT_SOURCE_DIR}/../../modules/field_wallet/src/field_wallet_module.h")
    if(EXISTS "${field_module_header}")
        include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/FieldInterfaceMirror.cmake")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
            "${field_module_header}")
        set(mirror_dir "${CMAKE_CURRENT_BINARY_DIR}/field_interface")
        field_interface_mirror("${field_module_header}"
            "${mirror_dir}/field_interface_mirror.hpp")
        add_executable(test_field_interface tests/test_field_interface.cpp)
        target_link_libraries(test_field_interface PRIVATE Field::Provider)
        target_include_directories(test_field_interface PRIVATE
            "${mirror_dir}"
            "${CMAKE_CURRENT_SOURCE_DIR}/../../modules/field_wallet/src")
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
            target_compile_options(test_field_interface PRIVATE
                -Wall -Wextra -Werror -pedantic)
        endif()
        add_test(NAME field_interface COMMAND test_field_interface)
    endif()

    # The Testimonial app (examples/testimonial-demo) against Field's app-neutral
    # registry-IDL review: a source-tree conformance test, not an SDK consumer
    # dependency. The installed SDK never includes Core headers.
    set(field_core_src "${CMAKE_CURRENT_SOURCE_DIR}/../../modules/field_wallet/src")
    if(EXISTS "${field_core_src}/program_idl_review.h")
        add_executable(test_testimonial_encoding tests/test_testimonial_encoding.cpp)
        target_link_libraries(test_testimonial_encoding PRIVATE Field::Provider)
        target_include_directories(test_testimonial_encoding PRIVATE "${field_core_src}")
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
            target_compile_options(test_testimonial_encoding PRIVATE -Wall -Wextra -Werror -pedantic)
        endif()
        add_test(NAME testimonial_encoding COMMAND test_testimonial_encoding)
    endif()
endif()

set(config_dir "${CMAKE_INSTALL_LIBDIR}/cmake/FieldProvider")

install(TARGETS field_provider
    EXPORT FieldProviderTargets
)

install(DIRECTORY include/
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)

install(EXPORT FieldProviderTargets
    NAMESPACE Field::
    DESTINATION "${config_dir}"
)

configure_package_config_file(
    cmake/FieldProviderConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/FieldProviderConfig.cmake"
    INSTALL_DESTINATION "${config_dir}"
)

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/FieldProviderConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}"
    COMPATIBILITY ExactVersion
    ARCH_INDEPENDENT
)

install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/FieldProviderConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/FieldProviderConfigVersion.cmake"
    DESTINATION "${config_dir}"
)
