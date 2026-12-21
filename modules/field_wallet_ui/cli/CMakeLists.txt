cmake_minimum_required(VERSION 3.16)
project(FieldWalletCli LANGUAGES CXX)

# field-wallet-cli: headless host for Field Wallet's interface backend.
# Built against the same pinned logos-standalone-app inputs as the
# field_wallet_ui standalone host (see ../flake.nix, nix/cli.nix).

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Network Qml RemoteObjects)

foreach(root LOGOS_LIBLOGOS_ROOT LOGOS_CPP_SDK_ROOT LOGOS_QT_HOST_ROOT
             LOGOS_PROTOCOL_ROOT LOGOS_VIEW_MODULE_RUNTIME_ROOT)
    if(NOT DEFINED ${root})
        message(FATAL_ERROR "${root} must be defined")
    endif()
endforeach()

find_package(logos-protocol REQUIRED CONFIG
    PATHS ${LOGOS_PROTOCOL_ROOT}/lib/cmake/logos-protocol NO_DEFAULT_PATH)
find_package(logos-qt-host REQUIRED CONFIG
    PATHS ${LOGOS_QT_HOST_ROOT}/lib/cmake/logos-qt-host NO_DEFAULT_PATH)
find_package(logos-cpp-sdk REQUIRED CONFIG
    PATHS ${LOGOS_CPP_SDK_ROOT}/lib/cmake/logos-cpp-sdk NO_DEFAULT_PATH)

include_directories(
    ${LOGOS_LIBLOGOS_ROOT}/include
    ${LOGOS_VIEW_MODULE_RUNTIME_ROOT}/include
)
link_directories(
    ${LOGOS_LIBLOGOS_ROOT}/lib
    ${LOGOS_VIEW_MODULE_RUNTIME_ROOT}/lib
)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

add_executable(field-wallet-cli
    src/main.cpp
    src/CliSession.cpp
    src/CliSession.h
    src/JsonStdout.h
)
qt6_add_repc_replicas(field-wallet-cli ${CMAKE_CURRENT_SOURCE_DIR}/../src/FieldWalletBackend.rep)
target_include_directories(field-wallet-cli PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}")

# The shared Qt host runtime, as in logos-standalone-app: TokenManager and
# LogosAPI must exist once per process.
target_link_libraries(field-wallet-cli PRIVATE
    Qt6::Core
    Qt6::Network
    Qt6::Qml
    Qt6::RemoteObjects
    logos_view_module_runtime
    logos_core
    logos-qt-host::logos_qt_host_shared
    logos-cpp-sdk::logos_headers
)
