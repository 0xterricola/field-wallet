cmake_minimum_required(VERSION 3.14)
project(FieldWalletTests LANGUAGES CXX)

include(LogosTest)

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
        test_owned_account.cpp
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
        test_process_lock.cpp
        test_access_request_store.cpp
        test_transaction_request_store.cpp
        test_transaction_state.cpp
    EXTRA_INCLUDES
        ../src
)

set_target_properties(
    field_wallet_tests
    PROPERTIES CXX_STANDARD 20
)
