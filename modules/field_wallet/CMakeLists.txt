cmake_minimum_required(VERSION 3.14)

project(FieldWallet LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(DEFINED ENV{LOGOS_MODULE_BUILDER_ROOT})
    include($ENV{LOGOS_MODULE_BUILDER_ROOT}/cmake/LogosModule.cmake)
else()
    message(FATAL_ERROR "LogosModule.cmake not found. Set LOGOS_MODULE_BUILDER_ROOT.")
endif()

# Isolated testnet submission build. Intended for controlled validation
# with explicit activation and a live isolation monitor.
# Never release or catalog this build mode.
option(FIELD_WALLET_TESTNET_SUBMISSION
       "Testnet-only build: allow submission in the disposable testnet environment" OFF)
if(FIELD_WALLET_TESTNET_SUBMISSION)
    message(WARNING
        "Field Wallet: TESTNET-ONLY submission build. Not for release or distribution.")
    add_compile_definitions(FIELD_WALLET_TESTNET_SUBMISSION_BUILD=1)
endif()

# Loopback-only demo build (src/local_devnet.h): Public Send to an explicit
# 127.0.0.1 sequencer from an owner-only disposable root. Never release or
# catalog this build mode; release checks refuse its plugin.
option(FIELD_WALLET_LOCAL_DEVNET
       "Local demo build: submit only to an observed loopback devnet" OFF)

# Ordinary user package: normal wallet operation on the official testnet.
set(FIELD_WALLET_TESTNET_RELEASE_DEFAULT ON)
if(FIELD_WALLET_TESTNET_SUBMISSION OR FIELD_WALLET_LOCAL_DEVNET)
    set(FIELD_WALLET_TESTNET_RELEASE_DEFAULT OFF)
endif()

option(FIELD_WALLET_TESTNET_RELEASE
       "Enable normal public testnet submission in ordinary packages"
       ${FIELD_WALLET_TESTNET_RELEASE_DEFAULT})

if(FIELD_WALLET_TESTNET_RELEASE AND FIELD_WALLET_TESTNET_SUBMISSION)
    message(FATAL_ERROR "Field Wallet submission modes are mutually exclusive")
endif()

if(FIELD_WALLET_LOCAL_DEVNET AND
   (FIELD_WALLET_TESTNET_RELEASE OR FIELD_WALLET_TESTNET_SUBMISSION))
    message(FATAL_ERROR "The local devnet build excludes every testnet submission mode")
endif()

if(FIELD_WALLET_TESTNET_RELEASE)
    add_compile_definitions(FIELD_WALLET_TESTNET_RELEASE_BUILD=1)
endif()

if(FIELD_WALLET_LOCAL_DEVNET)
    message(WARNING "Field Wallet: LOCAL DEVNET demo build. Not for release or distribution.")
    add_compile_definitions(FIELD_WALLET_LOCAL_DEVNET_BUILD=1)
endif()

# Loopback devnet acceptance variant: the same loopback-only, disposable-root
# rules (src/local_devnet.h), with every wallet-owned native route the
# release build has (shielding, owned private, deshielding, and the sends to
# another user's account) instead of Public Send only. For end-to-end tests
# against a disposable local sequencer. Requires FIELD_WALLET_LOCAL_DEVNET.
# Never release or catalog it.
option(FIELD_WALLET_LOCAL_DEVNET_ALL_ROUTES
       "Local devnet acceptance build: every wallet-owned native route" OFF)
if(FIELD_WALLET_LOCAL_DEVNET_ALL_ROUTES)
    if(NOT FIELD_WALLET_LOCAL_DEVNET)
        message(FATAL_ERROR "FIELD_WALLET_LOCAL_DEVNET_ALL_ROUTES requires FIELD_WALLET_LOCAL_DEVNET")
    endif()
    message(WARNING "Field Wallet: LOCAL DEVNET ALL-ROUTES acceptance build. Not for release.")
    add_compile_definitions(FIELD_WALLET_LOCAL_DEVNET_ALL_ROUTES=1)
endif()

# Internal fixtures remain separate from the ordinary package. Building an
# ordinary release candidate is necessary to test the exact user product;
# distribution and signing are separate release decisions.
option(FIELD_WALLET_ADAPTER_TESTNET_ACCEPTANCE "Isolated official testnet acceptance of the packaged adapter" OFF)
if(FIELD_WALLET_ADAPTER_TESTNET_ACCEPTANCE)
    add_compile_definitions(FIELD_WALLET_ADAPTER_TESTNET_ACCEPTANCE_BUILD=1)
    if(NOT FIELD_WALLET_TESTNET_SUBMISSION OR FIELD_WALLET_LOCAL_DEVNET OR FIELD_WALLET_TESTNET_RELEASE)
        message(FATAL_ERROR "Adapter testnet acceptance requires only the existing guarded testnet submission build")
    endif()
elseif(NOT FIELD_WALLET_TESTNET_RELEASE AND (NOT FIELD_WALLET_LOCAL_DEVNET OR NOT FIELD_WALLET_LOCAL_DEVNET_ALL_ROUTES))
    message(FATAL_ERROR "Select the ordinary user package or an explicit internal fixture")
endif()

option(FIELD_GENERIC_PACKAGED_QUOTE "Use the quote helper covered by the Field package manifest" OFF)
if(FIELD_GENERIC_PACKAGED_QUOTE)
    add_compile_definitions(FIELD_GENERIC_PACKAGED_QUOTE=1)
endif()
if((FIELD_WALLET_TESTNET_RELEASE OR FIELD_WALLET_ADAPTER_TESTNET_ACCEPTANCE) AND NOT FIELD_GENERIC_PACKAGED_QUOTE)
    message(FATAL_ERROR "User and acceptance packages require the manifest-covered source-built quote executable")
endif()

# Disposable-only quote helper paths supplied by the scratch build input.
# These are not environment variables at runtime and never app-configurable.
if(DEFINED FIELD_GENERIC_QUOTE_HELPER OR DEFINED FIELD_GENERIC_R0VM)
    if(NOT DEFINED FIELD_GENERIC_QUOTE_HELPER OR NOT DEFINED FIELD_GENERIC_R0VM OR
       NOT FIELD_WALLET_LOCAL_DEVNET OR NOT FIELD_WALLET_LOCAL_DEVNET_ALL_ROUTES OR
       FIELD_GENERIC_PACKAGED_QUOTE)
        message(FATAL_ERROR "Alternate quote helper is permitted only in explicitly unpackaged loopback all-routes fixtures")
    endif()
    if(NOT IS_ABSOLUTE "${FIELD_GENERIC_QUOTE_HELPER}" OR (NOT "${FIELD_GENERIC_R0VM}" STREQUAL "" AND NOT IS_ABSOLUTE "${FIELD_GENERIC_R0VM}"))
        message(FATAL_ERROR "Generic quote requires explicit trusted build-time paths")
    endif()
    add_compile_definitions(FIELD_GENERIC_QUOTE_HELPER_PATH="${FIELD_GENERIC_QUOTE_HELPER}"
                            FIELD_GENERIC_R0VM_PATH="${FIELD_GENERIC_R0VM}")
endif()

# Explicit synthesized registry addresses only for the disposable build.
if(DEFINED FIELD_GENERIC_LOCAL_REGISTRY OR DEFINED FIELD_GENERIC_LOCAL_ZONE)
    if(NOT DEFINED FIELD_GENERIC_LOCAL_REGISTRY OR NOT DEFINED FIELD_GENERIC_LOCAL_ZONE OR
       NOT FIELD_WALLET_LOCAL_DEVNET OR NOT FIELD_WALLET_LOCAL_DEVNET_ALL_ROUTES)
        message(FATAL_ERROR "Alternate registry and zone are permitted only in explicit loopback all-routes fixtures")
    endif()
    foreach(pin FIELD_GENERIC_LOCAL_REGISTRY FIELD_GENERIC_LOCAL_ZONE)
        string(LENGTH "${${pin}}" pin_size)
        if(NOT pin_size EQUAL 64 OR NOT "${${pin}}" MATCHES "^[0-9a-f]+$")
            message(FATAL_ERROR "Fixture registry and zone must be canonical lowercase 32-byte hex")
        endif()
    endforeach()
    add_compile_definitions(FIELD_GENERIC_LOCAL_REGISTRY="${FIELD_GENERIC_LOCAL_REGISTRY}"
                            FIELD_GENERIC_LOCAL_ZONE="${FIELD_GENERIC_LOCAL_ZONE}")
endif()

foreach(path FIELD_PINNED_LEZ_INCLUDE FIELD_RUST_SESSION_INCLUDE FIELD_RUST_SESSION_LIBRARY)
    if(NOT DEFINED ${path} OR NOT IS_ABSOLUTE "${${path}}" OR NOT EXISTS "${${path}}")
        message(FATAL_ERROR "Missing pinned Field runtime input: ${path}")
    endif()
endforeach()
add_library(field_wallet_session SHARED IMPORTED)
set_target_properties(field_wallet_session PROPERTIES
    IMPORTED_LOCATION "${FIELD_RUST_SESSION_LIBRARY}"
    INTERFACE_INCLUDE_DIRECTORIES "${FIELD_RUST_SESSION_INCLUDE};${FIELD_PINNED_LEZ_INCLUDE}")
logos_module(
    NAME field_wallet
    SOURCES
        src/official_lez_session.h
        src/official_lez_backend.h
        src/field_owned_wallet_scope.h
        src/official_compat/lez_core_ffi_marshalling.cpp
        src/official_compat/lez_core_ffi_marshalling.h
        src/field_wallet_module.h
        src/field_wallet_module.cpp
        src/provider_identity.h
        src/provider_permissions.h
        src/provider_authorization.h
        src/permission_store.h
        src/provider_persistence.h
        src/permission_repository.h
        src/provider_state.h
        src/provider_access.h
        src/provider_validation.h
        src/lez_transfer_result.h
        src/owned_account.h
        src/approval_authorization.h
        src/access_request_store.h
        src/transaction_request_store.h
        src/transaction_request_persistence.h
        src/transaction_request_repository.h
        src/transaction_state.h
        src/local_devnet.h
        src/wallet_discovery.h
    LINK_TARGETS field_wallet_session
)
if(APPLE)
    set_property(TARGET field_wallet_module_plugin APPEND PROPERTY INSTALL_RPATH "@loader_path")
else()
    set_property(TARGET field_wallet_module_plugin APPEND PROPERTY INSTALL_RPATH "$ORIGIN")
endif()
