#ifndef FIELD_WALLET_MODULE_H
#define FIELD_WALLET_MODULE_H

#include <cstdint>
#include <optional>
#include <memory>
#include <string>

#include <logos_module_context.h>
#include "wallet_lifecycle_gate.h"
#include "program_registry_evidence.h"
#include "process_lock.h"
#include "logos_sdk.h"
#include "provider_state.h"
#include "access_request_store.h"
#include "connection_request_store.h"
#include "transaction_state.h"
#include "account_persistence.h"
#include "restore_guard.h"
#include "sync_freshness.h"
#include "native_fee_buffer.h"
#include "private_receipt_journal.h"
#include "display_program_evidence_cache.h"

namespace field::official_lez { struct RuntimeModules; struct TransferReply; }
namespace logos { struct LogosCaller; }

class FieldWalletModule : public LogosModuleContext {
public:
    FieldWalletModule();
    ~FieldWalletModule();

    std::string name() const;
    std::string version() const;

    /// Returns the version reported by the underlying LEZ Core module.
    std::string lez_core_version();

    /// Return whether a compatible Secure-Channel-V2 Keycard is connected.
    bool keycard_available();

    /// Verify a Keycard PIN and derive its public LEE account for this key path.
    std::string keycard_get_public_account(const std::string& pin, const std::string& key_path);

    /// Diagnostic representation of the authenticated Logos caller.
    std::string caller_identity();


    /// Return Field's trusted wallet lifecycle state.
    std::string wallet_status();

    /// Create Field's default LEZ wallet and return its recovery mnemonic.
    std::string wallet_create(const std::string& password, const std::string& sequencer_addr);

    /// Confirm that the recovery phrase has been backed up.
    std::string wallet_confirm_recovery_backup(const std::string& storage_path);

    /// List the shared default LEZ wallet and Field's named wallets on disk.
    std::string wallet_list_saved();

    /// Return the profile-local file for the Field UI's display metadata.
    std::string wallet_display_metadata_location();

    /// Create another named Field wallet without replacing an existing wallet.
    std::string wallet_create_named(const std::string& wallet_name, const std::string& password, const std::string& sequencer_addr);

    /// Restore a recovery phrase into a new Field-managed wallet.
    std::string wallet_restore_named(const std::string& wallet_name, const std::string& mnemonic, const std::string& password, const std::string& sequencer_addr);

    /// Open an existing LEZ wallet for Field.
    std::string wallet_open(const std::string& config_path, const std::string& storage_path, const std::string& password);
    std::string wallet_switch(const std::string& config_path, const std::string& storage_path, const std::string& password);

    /// List accounts owned by the underlying LEZ wallet for Field Wallet UI.
    std::string wallet_list_accounts();

    /// Sync the open wallet's private state to the current chain height.
    std::string wallet_sync(const std::string& expected_storage_path);
    /// Bounded background sync of the open wallet (about 90 s per call).
    std::string wallet_auto_sync(const std::string& expected_storage_path);

    /// Read the balance of one account owned by this wallet for Field Wallet UI.
    std::string wallet_get_balance(
        const std::string& account_id);

    /// Receive details of one public account owned by this wallet, in the
    /// verified zone: existence, balance and the verified initial public key
    /// (receive_details.h). Read only.
    /// Read only: whether a public account (owned or a Send recipient) is
    /// in the public state of the verified zone: ready or unable_to_verify,
    /// never absent. Trusted wallet UI only.
    std::string wallet_get_public_account_readiness(const std::string& account_id);

    /// Read only: the verified initial public key of an owned public account
    /// (it must derive the account). Trusted wallet UI only.
    std::string wallet_get_public_account_initial_key(const std::string& account_id);

    /// Read only: public nullifier + viewing keys for one owned private
    /// account in a verified wallet/zone. Trusted wallet UI only; no secrets.
    /// Available only while the private-payment inbox capability is available.
    std::string wallet_get_private_account_receive_keys(const std::string& account_id);

    // Native private payment inbox: trusted UI, selected owned private account.
    std::string wallet_list_private_inbox(const std::string& account_id);
    std::string wallet_review_private_receipt(const std::string& account_id,
        const std::string& position_decimal, const std::string& payer_id, const std::string& buffer_percent);
    /// Invalidate a dismissed receipt quote without signing or sending.
    std::string wallet_cancel_private_receipt_review(const std::string& account_id,
        const std::string& position_decimal, const std::string& approval_digest);
    std::string wallet_claim_private_receipt(const std::string& account_id,
        const std::string& position_decimal, const std::string& approval_digest);
    std::string wallet_check_private_receipt(const std::string& account_id,
        const std::string& position_decimal);

    std::string wallet_get_receive_details(
        const std::string& account_id);

    /// Create one public account in the underlying LEZ wallet.
    std::string wallet_create_public_account();

    /// Create one private account in the underlying LEZ wallet.
    std::string wallet_create_private_account();

    /// Session-scoped consent, bound to the authenticated module, wallet and zone.
    std::string provider_request_connection(const std::string& capabilities_json);
    std::string provider_get_connection_status(const std::string& request_id);
    std::string approval_reject_connection(const std::string& request_id);
    std::string approval_list_connection_requests();
    std::string approval_approve_connection(const std::string& request_id,
        const std::string& account_id);

    /// Connected Apps (trusted wallet UI only): the apps holding grants in the
    /// active wallet and verified zone, and disconnecting one of them. A
    /// disconnect revokes every grant the app holds there in one durable write
    /// and closes its connection requests; it never grants anything.
    std::string approval_list_connected_apps();
    std::string approval_disconnect_app(
        const std::string& module_name,
        const std::string& module_instance,
        const std::string& wallet_scope,
        const std::string& zone_id);

    /// Retired: always refuses with connection_required (use
    /// provider_request_connection). Records nothing.
    std::string provider_request_capability(const std::string& capability);

    /// Return account identities explicitly approved for the authenticated dApp.
    std::string provider_get_accounts();

    /// Read an approved account balance for the authenticated dApp caller.
    std::string provider_get_public_token_balance(const std::string& account_id,
        const std::string& expected_zone, const std::string& program_id,
        const std::string& definition);
    std::string provider_get_public_token_holdings(const std::string& account_id,
        const std::string& expected_zone,const std::string& token_program,const std::string& definition);
    std::string provider_get_balance(const std::string& account_id);

    /// Persist one app-origin public program call (the app's exact
    /// instruction bytes) for review only. App-neutral; never executed here.
    std::string provider_propose_program_call(const std::string& account_id,
        const std::string& expected_zone, const std::string& program_id,
        const std::string& instruction_hex);
    /// Read-only review evidence for one app-origin program call (trusted UI).
    std::string approval_verify_program_source(uint64_t request_id);
    // Trusted UI only. Unsigned review and explicit digest-bound confirmation.
    std::string approval_review_program_call(uint64_t request_id, uint64_t buffer_percent);
    std::string approval_execute_program_call(uint64_t request_id, const std::string& digest);
    std::string approval_clear_program_fee();
    // Dedicated trusted confirmation for the explicit owned-private token
    // destination. Generic program Confirm cannot authorize this route.
    std::string wallet_prepare_owned_private_token_call(const std::string& account_id,
        const std::string& expected_zone,const std::string& program_id,
        const std::string& definition,const std::string& recipient,const std::string& amount_le16_hex);
    std::string wallet_prepare_foreign_private_token_call(const std::string& account_id,const std::string& expected_zone,
        const std::string& program_id,const std::string& definition,const std::string& receive_request,const std::string& amount_le16_hex);
    std::string wallet_prepare_token_receive_link(const std::string& account_id,const std::string& expected_zone,
        const std::string& program_id,const std::string& definition,const std::string& payer);
    std::string wallet_get_token_receive_link(const std::string& account_id,const std::string& expected_zone,
        const std::string& program_id,const std::string& definition);
    std::string approval_review_owned_private_token_call(uint64_t request_id,uint64_t buffer_percent);
    std::string approval_execute_owned_private_token_call(uint64_t request_id,const std::string& digest);

    /// Prepare a wallet-owned public native transfer without executing it.
    // Prepare a public-to-owned-private native transfer without submission.
    std::string wallet_prepare_shielding_transfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex);

    std::string wallet_prepare_public_transfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex);

    /// Prepare an owned private -> owned private native transfer without
    /// submission (LEZ Core transfer_private_owned; the sender pays a private
    /// fee inside the proof). Reviewed by dry run before execution.
    std::string wallet_prepare_private_transfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex);

    /// Prepare an owned private -> owned public native transfer (deshielding,
    /// LEZ Core transfer_deshielded) without submission. The recipient must
    /// already be in the public state.
    std::string wallet_prepare_deshielding_transfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex);

    /// Prepare a send to another user's private account by its public
    /// receive keys (LEZ CLI share text or LEZ Core keys JSON; both keys
    /// required). From a public account: transfer_shielded; from an owned
    /// private account: transfer_private. The recipient's wallet must
    /// receive the credit; the sender never sees it confirmed.
    std::string wallet_prepare_foreign_private_transfer(
        const std::string& account_id,
        const std::string& recipient_keys,
        const std::string& amount_le16_hex);

    /// Propose a public native transfer for wallet review. The app names the
    /// zone it built the request for; it must be the wallet's verified zone,
    /// matching the app's transaction-proposal grant. Field adopts it into a
    /// wallet-reviewed Send (approval_adopt_provider_transfer); the app never
    /// executes it.
    std::string provider_propose_public_transfer(
        const std::string& account_id,
        const std::string& expected_zone,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex);

    /// Propose a private-to-public native transfer for later wallet approval.
    std::string provider_propose_private_to_public_transfer(
        const std::string& account_id,
        const std::string& expected_zone,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex);

    /// Propose a public-to-owned-private native transfer for later wallet approval.
    std::string provider_propose_public_to_private_transfer(
        const std::string& account_id,
        const std::string& expected_zone,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex);

    /// Propose a private-to-owned-private native transfer for later wallet approval.
    std::string provider_propose_private_to_private_transfer(
        const std::string& account_id,
        const std::string& expected_zone,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex);

    /// Propose a native transfer to another user's private account by its
    /// public receive keys (both keys; never a viewing secret), from a
    /// granted public account, or from a private account the user approved
    /// separately for this app. Queued for wallet review only.
    std::string provider_propose_foreign_private_transfer(
        const std::string& account_id,
        const std::string& expected_zone,
        const std::string& recipient_keys,
        const std::string& amount_le16_hex);

    /// Adopt one pending app transfer proposal (any supported native route) into a
    /// wallet-owned Public Send with exactly the terms the user reviewed.
    /// Trusted wallet UI only. The returned wallet request is reviewed and
    /// executed like any Send; the app's authority is checked again before
    /// execution.
    std::string approval_adopt_provider_transfer(
        uint64_t request_id,
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex);

    /// Return the status of a transaction request owned by the authenticated dApp.
    std::string provider_get_transaction_status(
        uint64_t request_id);

    /// Recover this app's pending review for one program after an app restart.
    std::string provider_get_my_pending_program_call(const std::string& program_id);

    /// Attach the IDL bytes (hex) for this app's pending program-call review.
    /// Kept only when they hash to the IDL reference of the program's fresh
    /// registry deployer entry; used to decode the review. Never authorizes
    /// execution.
    std::string provider_attach_program_idl(uint64_t request_id, const std::string& idl_hex);

    /// List pending dApp capability requests for Field Wallet UI.
    std::string approval_list_requests();

    /// List pending transaction proposals for Field Wallet UI.
    std::string approval_list_transaction_requests();

    /// Reject one pending transaction proposal.
    std::string approval_reject_transaction(
        uint64_t request_id);

    /// Return status and exact details of a wallet-owned transaction.
    std::string wallet_list_pending_transactions();
    std::string wallet_get_transaction_status(uint64_t request_id);

    /// Cancel a pending wallet-owned request without execution.
    std::string wallet_cancel_pending_transaction(
        uint64_t request_id);

    /// Dry run a pending wallet-owned request exactly as prepared and store
    /// the resulting fee review with it. Never signs for submission or
    /// broadcasts. Requests must be reviewed before they can execute.
    std::string wallet_review_transfer(uint64_t request_id);

    /// Same unsigned dry run with a user-selected public shielding buffer.
    std::string wallet_review_transfer_with_buffer(uint64_t request_id, uint64_t buffer_percent,
                                                    const std::string& exact_maximum);

    /// Unsigned Public Send review of a verified, admitted pair. Quote the
    /// pinned network fee and persist a cap derived from "buffer:PERCENT"
    /// or an explicit decimal cap that covers the same verified reserve.
    /// Calls no LEZ transfer, proof or signing operation.
    std::string wallet_review_transfer_unsigned(
        uint64_t request_id,
        const std::string& max_fee);

    /// Every wallet-owned request of the open wallet with its outcome label
    /// (pending, executing, submitted, included, failed, rejected,
    /// indeterminate). Survives restarts via the journal.
    std::string wallet_list_transactions();

    /// Fungible tokens, read only (trusted wallet UI): discover one token
    /// definition and the selected public account's holding in the verified
    /// zone, and check a planned public token transfer against current state.
    /// No token transaction is journaled, signed or submitted.
    std::string wallet_discover_token(const std::string& account_id,
                                      const std::string& definition_id);
    // Bounded display-only snapshot of up to eight tracked definitions.
    std::string wallet_discover_tokens(const std::string& account_id,
                                       const std::string& definitions_json);
    std::string wallet_resolve_associated_token_recipient(const std::string& owner,const std::string& expected_zone,
        const std::string& token_program,const std::string& definition,const std::string& destination_kind);
    std::string wallet_prepare_associated_private_token_call(const std::string& owner,const std::string& zone,
        const std::string& token_program,const std::string& definition,const std::string& recipient_or_link,
        const std::string& amount_le16,const std::string& route);
    std::string wallet_prepare_associated_token_call(const std::string& owner,const std::string& expected_zone,
        const std::string& token_program,const std::string& definition,const std::string& operation,
        const std::string& source_kind,const std::string& destination_kind,const std::string& destination_owner,
        const std::string& amount_le16);
    std::string wallet_prepare_token_call(const std::string& account_id,
        const std::string& expected_zone, const std::string& program_id,
        const std::string& definition, const std::string& instruction_hex);
    std::string wallet_preflight_token_transfer(const std::string& sender,
                                                const std::string& recipient,
                                                const std::string& definition,
                                                const std::string& program,
                                                const std::string& amount_le16_hex,
                                                const std::string& expected_zone);

    /// Network activity (read only): scoped observations of public native
    /// transfers involving this wallet's public accounts, with the scan
    /// coverage. Never a substitute for a local request's outcome.
    std::string wallet_list_activity();
    std::string wallet_sync_activity(const std::string& first_block);
    std::string wallet_sync_activity_batch(
        const std::string& first_block,
        const std::string& max_blocks);
    std::string wallet_rescan_activity_batch(
        const std::string& first_block,
        const std::string& max_blocks);

    // Gate 2: what binding the open wallet to its endpoint's reviewed zone
    // would do, with the pin details to show the user before confirming.
    std::string wallet_zone_binding_preview();

    // Gate 2: writes the reviewed zone into the open wallet's config, only
    // when `confirmed_zone_id` is exactly the pinned zone the user accepted
    // and the config has no zone_id. Takes effect when the wallet reopens.
    std::string wallet_bind_zone(const std::string& confirmed_zone_id);

    /// Poll a submitted or indeterminate wallet request by its stored hash.
    /// A positive poll records it as included; anything else leaves it
    /// unchanged (never failed, never retried).
    std::string wallet_poll_transaction(uint64_t request_id);

    /// Execute a wallet-owned transaction with its persisted software signer.
    std::string wallet_execute_transaction(uint64_t request_id);

    /// Execute a Public Send reviewed without signing, once, at exactly the
    /// maximum fee the user approved (`approved_max_fee` must equal it).
    std::string wallet_execute_transfer_approved(
        uint64_t request_id,
        const std::string& approved_max_fee);

    /// Execute a wallet-owned transaction using its persisted Keycard signer.
    std::string wallet_execute_transaction_keycard(
        uint64_t request_id,
        const std::string& pin);

    /// Execute one approved pending transaction proposal.
    std::string approval_execute_transaction(
        uint64_t request_id);

    /// Execute one approved public transfer using the connected Keycard.
    std::string approval_execute_transaction_keycard(uint64_t request_id, const std::string& pin);

    /// Retired: always refuses with legacy_grant_retired. It created grants
    /// without a zone; approvals go through approval_approve_connection.
    std::string approval_grant_request(
        const std::string& caller_key,
        const std::string& account_id,
        const std::string& account_kind,
        const std::string& capability);


    /// Revoke all capabilities for one approved dApp account binding.
    std::string approval_revoke(
        const std::string& module_name,
        const std::string& module_instance,
        const std::string& account_id);

protected:
    void onContextReady() override;

private:
    std::optional<field::FeeReview> foreignPrivatePublicFee(const field::TransactionRequest& request);
    std::optional<field::AdmittedPublicFeeQuote> admittedPublicSendFee(
        const field::TransactionRequest& request, const std::string& fee_state);
    std::string approval_execute_transaction_impl(uint64_t request_id, const std::string* keycard_pin, field::TransactionOrigin required_origin, const std::string* approved_max_fee = nullptr);
    std::string activeWalletScope() const;
    // The zone a provider grant must be bound to: the wallet's verified zone,
    // or none (no access at all) while the zone binding awaits reopen.
    std::string providerGrantZone() const;
    nlohmann::json programRegistryEvidence(const field::TransactionRequest& request);
    field::ProgramRegistryLookup programRegistryLookup(const field::TransactionRequest& request, field::DisplayProgramEvidenceCache* display_cache=nullptr);
    bool programApprovalContext(const field::TransactionRequest& request) const;
    std::string prepareAssociatedToken(const field::token_review::AssociatedCall& call,const std::string& zone,
        const logos::LogosCaller* caller);
    std::optional<nlohmann::json> associatedRecipient(const std::string& owner,const std::string& zone,
        const std::string& program,const std::string& definition,const std::string& kind);
    std::optional<field::token_review::AssociatedIntent> active_associated_token_review_;
    std::optional<field::token_review::AssociatedPrivateIntent> active_associated_private_review_;
    std::string prepareAssociatedPrivateToken(const std::string& owner,const std::string& zone,const std::string& definition,
        const std::string& recipient_or_link,const std::string& amount,const std::string& route,const logos::LogosCaller* caller);
    bool associatedPrivateContext(const field::TransactionRequest& q,bool allow_preview) const;


    struct GenericQuoteSnapshot {
        std::optional<field::token_review::Intent> token;
        field::generic_approval::FreshQuote fresh;
        field::generic_approval::Review suggested;
        std::string next_reserve;
        nlohmann::json fee_state;
    };
    std::optional<GenericQuoteSnapshot> genericProgramQuote(const field::TransactionRequest& request,
                                                           unsigned buffer_percent);
    std::optional<field::generic_approval::Review> active_program_review_;
    std::optional<field::token_review::Intent> active_token_review_;
    std::optional<field::token_review::OwnedPrivateIntent> active_private_token_review_;
    std::optional<field::token_review::ForeignPrivateIntent> active_foreign_token_review_;
    std::optional<field::token_review::ReceiveLinkIntent> active_receive_link_review_;
    bool asyncTokenContext(const field::TransactionRequest&,bool);
    std::string prepareForeignToken(const std::string&,const std::string&,const std::string&,
        const std::string&,const std::string&,const std::string&,const logos::LogosCaller*,std::string_view);
    bool ownedPrivateTokenApprovalContext(const field::TransactionRequest& q,bool allow_preview) const;
    bool ownedPrivateProviderDestinationAllowed(const logos::LogosCaller& caller,
        const field::TransactionRequest& q,const std::string& scope,const std::string& zone) const;
    bool finishOwnedPrivatePreview(uint64_t request_id,const field::official_lez::TransferReply& result);
    std::atomic<std::uint64_t> generic_review_generation_{0};
    std::uint64_t active_program_review_generation_=0;
    std::optional<std::string> storedProgramIdl(const field::RegistryContentRef& ref);
    bool storeProgramIdl(const field::RegistryContentRef& ref, const std::string& bytes);
    field::ConnectionContext connectionContext() const;
    void invalidateConnectionSession();
    // Gate 2: re-evaluate zone binding for the open wallet's config.
    void refreshZoneBinding();
    // Refusal for any entry point when this process may not operate.
    std::optional<std::string> refuseIfNotOperational(const char* op);

    nlohmann::json discoverTokenImpl(const std::string& account_id,
                                     const std::string& definition_id,
                                     std::string* verified_elf_hex = nullptr, bool public_only = false,
                                     field::DisplayProgramEvidenceCache* display_cache = nullptr,
                                     std::string* batch_public_owner = nullptr);
    field::DisplayProgramEvidenceCache display_program_cache_;
    std::string syncActivityImpl(
        const std::string& first_block,
        const std::string& max_blocks,
        bool rescan);

    // Wallet-owned private-source routes (owned private transfer, deshielding).
    std::string preparePrivateSourceTransfer(
        const char* operation, bool deshielding,
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex);
    bool privateTransferStateCurrent(const field::TransactionRequest& request);
    bool privateStateSynced();
    bool receiveLinkStateCurrent(uint64_t minimum_block);
    // Caller holds the exclusive wallet operation lock. No transaction is
    // prepared or sent by this bounded, incremental synchronization.
    const char* ensureReceiveLinkPrivateState(const std::string& wallet,
        const std::string& zone,uint64_t minimum_block,bool persist_current);
    bool deshieldingRecipientAdmitted(const field::TransactionRequest& request);
    std::string proposeAppTransfer(const char* op, field::TransactionRequestKind kind,
        const std::string& account_id, const std::string& expected_zone,
        const std::string& destination,
        const std::optional<field::PrivateRecipientKeys>& keys,
        const std::string& amount_le16_hex);
    // Retries the chain sync of a wallet marked sync-incomplete; clears the
    // marker only after sync, save and storage sync all succeed.
    bool retryIncompleteSync(const std::string& storage_path);

    bool wallet_open_ = false;
    field::AccountPersistenceState account_persistence_;
    // Restore from a recovery phrase in progress or unfinished (restore_guard.h).
    field::RestoreGate restore_gate_;
    // The open wallet's chain sync after a restore is not proven: balances
    // may be stale and no transaction can be prepared (restore_guard.h).
    bool sync_incomplete_ = false;
    std::string current_config_path_;
    std::string current_storage_path_;
    // Populated only after the runtime proves the connected v0.4 zone.
    std::string verified_zone_id_;
    // Why verified_zone_id_ is empty (zone_binding.h codes).
    std::string zone_binding_code_ = "zone_pin_missing";
    // Set after a binding this session: lez_core still holds the zone it
    // loaded at open, so nothing counts as verified until a reopen.
    bool zone_bound_pending_reopen_ = false;
    // Enabled only after disposable v0.4 lifecycle and migration tests.
    bool wallet_lifecycle_verified_ = field::kWalletLifecycleVerified;

    // Session-only Keycard metadata. No PIN or secret material is retained.
    std::string keycard_account_id_;
    std::string keycard_key_path_;

    field::ProviderState provider_state_;
    field::AccessRequestStore access_requests_;
    field::ConnectionRequestStore connection_requests_;
    field::TransactionState transaction_state_;
    // Last verified private sync per wallet and zone (sync_freshness.h).
    field::SyncFreshnessStore sync_freshness_;
    // Exclusive locks: the persistence folder for the life of the process,
    // and the open wallet's folder while it is open.
    field::ExclusiveLock instance_lock_;
    std::optional<field::PrivateReceiptApproval> private_receipt_approval_;
    bool privateReceiptRuntimeReady();
    std::string reconcilePrivateReceiptRecord(field::ReceiptJournal& journal,
        nlohmann::json& record, const std::string& scope, const std::string& zone,
        const std::string& account_id, uint64_t position, bool allow_sync,
        bool position_absent);
    bool privateReceiptContext(const std::string& account_id, const std::string& payer_id = "");
    std::optional<field::NativePendingCredit> findPrivateCredit(const std::string& account_id, uint64_t position);
    std::unique_ptr<field::official_lez::RuntimeModules> official_runtime_;
    field::official_lez::RuntimeModules& walletRuntime();
    bool instance_locked_out_ = false;
    bool migration_blocked_ = false;
};

#endif // FIELD_WALLET_MODULE_H
