cmake_minimum_required(VERSION 3.20)
project(field_wallet_account_address_tests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Core)

add_executable(field_wallet_account_address_tests
    test_account_address.cpp
)

target_include_directories(field_wallet_account_address_tests PRIVATE
    ../../src
)

target_link_libraries(field_wallet_account_address_tests PRIVATE
    Qt6::Core
)

enable_testing()

add_test(
    NAME field_wallet_account_address_tests
    COMMAND field_wallet_account_address_tests
)
