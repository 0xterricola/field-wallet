cmake_minimum_required(VERSION 3.14)
project(FieldWalletTests LANGUAGES CXX)

include(LogosTest)
if(DEFINED FIELD_PINNED_LEZ_INCLUDE)
    include_directories("${FIELD_PINNED_LEZ_INCLUDE}" "${CMAKE_CURRENT_SOURCE_DIR}/../rust_session")
endif()

# The module source, embedded for test_entry_point_guards.cpp: every public
# wallet/provider/approval entry point must refuse when the process may not
# operate (another instance holds the data folder, or initialization failed).
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/../src/field_wallet_module.cpp FW_MODULE_SOURCE)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/generated/fw_module_source.inc
     "R\"FWSRC(${FW_MODULE_SOURCE})FWSRC\"")
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/../src/official_lez_session.h FW_SESSION_SOURCE)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/generated/fw_session_source.inc
     "R\"FWSESSION(${FW_SESSION_SOURCE})FWSESSION\"")
file(READ ${CMAKE_CURRENT_SOURCE_DIR}/../rust_session/src/session.rs FW_RUST_SESSION_SOURCE)
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/generated/fw_rust_session_source.inc
     "R\"FWRUST(${FW_RUST_SESSION_SOURCE})FWRUST\"")


logos_test(
    NAME field_wallet_tests
    TEST_SOURCES
        main.cpp
        test_provider_identity.cpp
        test_provider_permissions.cpp
        test_provider_authorization.cpp
        test_permission_store.cpp
        test_provider_persistence.cpp
        test_permission_repository.cpp
        test_provider_state.cpp
        test_provider_access.cpp
        test_provider_validation.cpp
        test_lez_transfer_result.cpp
        test_token_transfer_codec.cpp
        test_token_holding_codec.cpp
        test_token_definition_codec.cpp
        test_token_discovery.cpp
        test_token_offline_layer.cpp
        token_associated_contract_standalone.cpp
        token_associated_private_contract_standalone.cpp
        token_foreign_private_contract_standalone.cpp
        token_receive_verification_status_standalone.cpp
        test_owned_account.cpp
        test_public_initial_key.cpp
        test_account_readiness.cpp
        test_receive_details.cpp
        test_approval_authorization.cpp
        test_wallet_preparation_policy.cpp
        test_wallet_lifecycle_gate.cpp
        test_wallet_config_schema.cpp
        test_diagnostic_log.cpp
        test_fee_review.cpp
        test_fee_review_journal.cpp
        test_transaction_status_view.cpp
        test_zone_binding.cpp
        test_zone_binding_store.cpp
        test_recovery_backup.cpp
        test_durable_file.cpp
        test_wallet_discovery.cpp
        test_process_lock.cpp
        test_field_owned_wallet_scope.cpp
        test_entry_point_guards.cpp
        test_wallet_display.cpp
        test_account_persistence.cpp
        test_restore_guard.cpp
        test_access_request_store.cpp
        test_connection_request_store.cpp
        test_connected_apps.cpp
        test_zone_bound_provider_access.cpp
        test_app_transfer_lifecycle.cpp
        test_foreign_transfer.cpp
        test_app_native_routes.cpp
        test_sync_activity_restore.cpp
        test_lp21_readiness.cpp
        test_transaction_request_store.cpp
        test_transaction_state.cpp
        test_program_registry.cpp
        test_program_idl_review.cpp
        test_execution_eligibility.cpp
        test_program_call_review.cpp
        test_execution_serialization.cpp
        test_public_fee_safety.cpp
        test_native_fee_buffer.cpp
        test_private_source_transfers.cpp
        test_activity_reconciliation.cpp
        test_activity_persistence.cpp
        test_activity_native_transfer.cpp
        test_activity_block_ingestion.cpp
        test_activity_integration.cpp
        test_fee_preview_safety.cpp
        test_execution_availability.cpp
        test_equivalent_transfer.cpp
        test_testnet_activation.cpp
        test_local_devnet.cpp
    EXTRA_INCLUDES
        ../src
)

target_compile_definitions(field_wallet_tests PRIVATE FIELD_ATA_EMBEDDED_TESTS=1)

target_include_directories(
    field_wallet_tests PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)

set_target_properties(
    field_wallet_tests
    PROPERTIES CXX_STANDARD 20
)

# The testnet-only build configuration, compiled as the module is with
# -DFIELD_WALLET_TESTNET_SUBMISSION=ON: the master switch is open, and the
# environment gate still refuses outside the intended environment.
logos_test(
    NAME field_wallet_testnet_build_tests
    TEST_SOURCES
        main.cpp
        test_testnet_build.cpp
    EXTRA_INCLUDES
        ../src
)

target_compile_definitions(
    field_wallet_testnet_build_tests PRIVATE FIELD_WALLET_TESTNET_SUBMISSION_BUILD=1)

set_target_properties(
    field_wallet_testnet_build_tests
    PROPERTIES CXX_STANDARD 20
)

# Exercise ordinary-package submission independently of isolated activation.
logos_test(
    NAME field_wallet_testnet_release_tests
    TEST_SOURCES
        main.cpp
        test_testnet_release.cpp
    EXTRA_INCLUDES
        ../src
)

target_compile_definitions(
    field_wallet_testnet_release_tests PRIVATE FIELD_WALLET_TESTNET_RELEASE_BUILD=1)

set_target_properties(
    field_wallet_testnet_release_tests
    PROPERTIES CXX_STANDARD 20
)

# The loopback demo configuration, compiled as the module is with
# -DFIELD_WALLET_LOCAL_DEVNET=ON (both testnet modes off).
logos_test(
    NAME field_wallet_local_devnet_tests
    TEST_SOURCES
        main.cpp
        test_local_devnet_build.cpp
    EXTRA_INCLUDES
        ../src
)

target_compile_definitions(
    field_wallet_local_devnet_tests PRIVATE FIELD_WALLET_LOCAL_DEVNET_BUILD=1)

set_target_properties(
    field_wallet_local_devnet_tests
    PROPERTIES CXX_STANDARD 20
)
