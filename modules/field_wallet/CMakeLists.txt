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

# Ordinary-package experimental public testnet submission.
set(FIELD_WALLET_TESTNET_RELEASE_DEFAULT ON)
if(FIELD_WALLET_TESTNET_SUBMISSION OR FIELD_WALLET_LOCAL_DEVNET)
    set(FIELD_WALLET_TESTNET_RELEASE_DEFAULT OFF)
endif()

option(FIELD_WALLET_TESTNET_RELEASE
       "Enable guarded public testnet submission in ordinary packages"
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

logos_module(
    NAME field_wallet
    SOURCES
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
)
