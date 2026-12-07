cmake_minimum_required(VERSION 3.14)

project(FieldWallet LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(DEFINED ENV{LOGOS_MODULE_BUILDER_ROOT})
    include($ENV{LOGOS_MODULE_BUILDER_ROOT}/cmake/LogosModule.cmake)
else()
    message(FATAL_ERROR "LogosModule.cmake not found. Set LOGOS_MODULE_BUILDER_ROOT.")
endif()

# Testnet-only submission build. OFF in every ordinary build, which keeps the
# submission master switch closed. ON opens it only for a run that also
# meets the testnet environment gate (src/testnet_activation.h): explicit
# opt-in, disposable wallet environment, reviewed testnet zone. Never use it
# for a release or catalog package.
option(FIELD_WALLET_TESTNET_SUBMISSION
       "Testnet-only build: allow submission in the disposable testnet environment" OFF)
if(FIELD_WALLET_TESTNET_SUBMISSION)
    message(WARNING
        "Field Wallet: TESTNET-ONLY submission build. Not for release or distribution.")
    add_compile_definitions(FIELD_WALLET_TESTNET_SUBMISSION_BUILD=1)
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
)
