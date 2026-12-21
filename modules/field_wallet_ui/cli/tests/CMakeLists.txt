cmake_minimum_required(VERSION 3.21)
project(FieldWalletCliTests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Core RemoteObjects Test)
enable_testing()
set(UI ${CMAKE_CURRENT_SOURCE_DIR}/../..)
add_executable(field_wallet_cli_tests
    test_cli.cpp
    ../src/CliSession.cpp
    ../src/CliSession.h
    ${UI}/src/FieldWalletBackend.cpp
    ${UI}/src/FieldWalletBackend.h)
qt6_add_repc_sources(field_wallet_cli_tests ${UI}/src/FieldWalletBackend.rep)
qt6_add_repc_replicas(field_wallet_cli_tests ${UI}/src/FieldWalletBackend.rep)
target_include_directories(field_wallet_cli_tests PRIVATE
    ${UI}/tests/account_backend/stubs ${UI}/src ../src "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_definitions(field_wallet_cli_tests PRIVATE FIELD_CLI_SRC="${CMAKE_CURRENT_SOURCE_DIR}/../src")
target_link_libraries(field_wallet_cli_tests PRIVATE Qt6::Core Qt6::RemoteObjects Qt6::Test)
add_test(NAME field_wallet_cli_tests COMMAND field_wallet_cli_tests)
