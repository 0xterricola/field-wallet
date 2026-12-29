#include "token_foreign_private_proposal.h"
#include "native_fee_buffer.h"
#include <limits>
#include <cstdio>
#include <chrono>
#include "transaction_signing_policy.h"
#include "field_wallet_module.h"
#include "official_lez_backend.h"
#include "token_receive_verification_status.h"
#include "token_submission_fee.h"
#include "provider_identity.h"
#include "provider_access.h"
#include "provider_validation.h"
#include "lez_transfer_result.h"
#include "owned_account.h"
#include "provider_authorization.h"
#include "provider_persistence.h"
#include "approval_authorization.h"
#include "connected_apps.h"
#include "token_transfer_preflight.h"
#include "token_discovery.h"
#include "token_deployment.h"
#include "reference_token_idl.h"
#include "approval_request_policy.h"
#include "wallet_recovery_policy.h"
#include "wallet_preparation_policy.h"
#include "receive_details.h"
#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
#include "local_devnet.h"
#endif
#include "wallet_lifecycle_gate.h"
#include "wallet_display.h"
#include "wallet_config_schema.h"
#include "diagnostic_log.h"
#include "submission_gate.h"
#include "execution_eligibility.h"
#include "activity_sync_policy.h"
#include "receipt_reconciliation.h"
#include "activity_read_view.h"
#include "execution_availability.h"
#include "testnet_activation.h"
#include "public_fee_safety.h"
#include "zone_binding.h"
#include "zone_binding_store.h"
#include "explorer_link.h"
#include "recovery_backup.h"
#include "wallet_discovery.h"
#include "transaction_status_view.h"
#include "transaction_request_persistence.h"
#include "durable_file.h"
#include "restore_guard.h"
#include "program_registry_evidence.h"
#include "program_call_review.h"
#include "program_instruction_preview.h"
#include "program_idl_review.h"
#include "program_artifact_state_reader.h"
#include "generic_quote_process.h"
#include "app_transfer_authority.h"
#include "foreign_transfer.h"
#include "token_effect_preview.h"
#include "private_inbox.h"

#include <logos_caller.h>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <vector>


FieldWalletModule::FieldWalletModule()
    : official_runtime_(std::make_unique<field::official_lez::RuntimeModules>()) {}

field::official_lez::RuntimeModules& FieldWalletModule::walletRuntime()
{
    if (!instancePersistencePath().empty())
        official_runtime_->lez_core.configureRoot(std::filesystem::path(instancePersistencePath()) / "wallet");
    return *official_runtime_;
}

FieldWalletModule::~FieldWalletModule() = default;

field::ConnectionContext FieldWalletModule::connectionContext() const
{
    return {
        activeWalletScope(),
        verified_zone_id_,
        connection_requests_.generation()
    };
}

void FieldWalletModule::invalidateConnectionSession()
{
    connection_requests_.invalidate();
    ++generic_review_generation_;
    active_program_review_.reset();
    active_token_review_.reset();active_associated_token_review_.reset();active_associated_private_review_.reset();
    active_private_token_review_.reset();active_foreign_token_review_.reset();active_receive_link_review_.reset();
    private_receipt_approval_.reset();
    access_requests_ = field::AccessRequestStore{};
}

std::string FieldWalletModule::providerGrantZone() const
{
    if (zone_bound_pending_reopen_ || !field::validPermissionZone(verified_zone_id_))
        return {};
    return verified_zone_id_;
}

std::string FieldWalletModule::activeWalletScope() const
{
    if (!wallet_open_ || current_storage_path_.empty())
        return {};

    std::error_code error;
    const auto canonical = std::filesystem::weakly_canonical(
        current_storage_path_, error);
    return error ? std::string{} : canonical.string();
}


namespace {
// Field's single-public-actor adapter is independent of Core's generic API.
#if defined(FIELD_GENERIC_PACKAGED_QUOTE) || (defined(FIELD_GENERIC_QUOTE_HELPER_PATH) && defined(FIELD_GENERIC_R0VM_PATH))
constexpr bool publicAdapterBuilt = true;
#else
constexpr bool publicAdapterBuilt = false;
#endif

const char* publicAdapterBlocker(const field::TestnetSubmissionEnvironment& environment,
                                 bool sessionReady)
{
    if (!publicAdapterBuilt) return "adapter_unavailable";
#if defined(FIELD_GENERIC_PACKAGED_QUOTE)
    if (!field::generic_approval::packagedQuoteHelper()) return "quote_helper_unavailable";
#elif defined(FIELD_GENERIC_QUOTE_HELPER_PATH) && defined(FIELD_GENERIC_R0VM_PATH)
    if (::access(FIELD_GENERIC_QUOTE_HELPER_PATH, X_OK) || ::access(FIELD_GENERIC_R0VM_PATH, X_OK))
        return "quote_helper_unavailable";
#endif
    if (!sessionReady) return "session_not_ready";
    return field::configuredSubmissionRefusal(field::kTransactionSubmissionEnabled, environment);
}


std::optional<std::vector<field::OwnedAccount>>
loadOwnedAccounts(
    field::official_lez::RuntimeModules& logos_modules,
    logos::CallError& error,
    const std::string& keycard_account_id)
{
    const auto raw =
        logos_modules.lez_core.list_accounts(
            &error);

    if (!error.ok())
        return std::nullopt;

    auto accounts =
        field::parseOwnedAccounts(raw);

    if (!accounts.has_value())
        return std::nullopt;

    if (!keycard_account_id.empty()) {
        if (!field::isAccountIdHex(
                keycard_account_id)) {
            return std::nullopt;
        }

        if (!field::findOwnedAccount(
                 *accounts,
                 keycard_account_id)
                 .has_value()) {
            field::OwnedAccount keycard_account;
            keycard_account.account_id =
                keycard_account_id;
            keycard_account.account_kind =
                field::AccountKind::Public;

            accounts->push_back(
                std::move(keycard_account));
        }
    }

    return accounts;
}



// Determine transaction signing authority within Field Wallet.
// The active Keycard account is hardware-backed; otherwise
// require the account in LEZ Core's native inventory.
std::optional<field::SigningSource> resolveSigningSource(
    field::official_lez::RuntimeModules& logos_modules,
    const std::string& account_id,
    field::AccountKind account_kind,
    const std::string& keycard_account_id)
{
    if (!keycard_account_id.empty() &&
        account_id == keycard_account_id) {
        if (account_kind != field::AccountKind::Public)
            return std::nullopt;

        return field::SigningSource::Keycard;
    }

    logos::CallError error;
    const auto raw = logos_modules.lez_core.list_accounts(&error);

    if (!error.ok())
        return std::nullopt;

    const auto accounts = field::parseOwnedAccounts(raw);

    if (!accounts.has_value())
        return std::nullopt;

    const auto account =
        field::findOwnedAccount(*accounts, account_id);

    if (!account.has_value() ||
        account->account_kind != account_kind) {
        return std::nullopt;
    }

    return field::SigningSource::Software;
}

constexpr int64_t kWalletFfiSuccess = 0;
// FfiOperationError::StorageError in LEZ core_ffi (error.rs).
constexpr int64_t kWalletFfiStorageError = 7;

constexpr const char* kDefaultSequencer =
    "https://testnet.lez.logos.co";

struct WalletPaths {
    std::string config;
    std::string storage;
};

bool lezDependencyReady(
    field::official_lez::RuntimeModules& logos_modules,
    logos::CallError& error)
{
    const std::string version =
        logos_modules.lez_core.version(&error);

    return error.ok() && !version.empty();
}

// The adapter owns one handle. Never operate on a handle whose Field-side
// lifecycle has not reached open; do not infer ownership of other runtimes.
std::optional<std::string> externalWalletRefusal(
    field::official_lez::RuntimeModules& logos_modules,
    bool field_wallet_open)
{
    if (field_wallet_open)
        return std::nullopt;

    logos::CallError error;
    const auto sequencer =
        logos_modules.lez_core.get_sequencer_addr(&error);

    if (!error.ok())
        return "dependency_not_ready";

    if (!sequencer.empty())
        return "wallet_open_elsewhere";

    return std::nullopt;
}

std::optional<WalletPaths> defaultWalletPaths(
    field::official_lez::RuntimeModules& logos_modules,
    logos::CallError& error)
{
    const std::string wallet_dir =
        logos_modules.lez_core.wallet_dir(&error);

    if (!error.ok() ||
        wallet_dir.empty() ||
        wallet_dir == "-") {
        return std::nullopt;
    }

    const std::filesystem::path root(wallet_dir);

    WalletPaths paths;
    paths.config =
        (root / "config.json").string();
    paths.storage =
        (root / "storage.json").string();

    return paths;
}

WalletPaths walletPathsInDirectory(
    const std::filesystem::path& root)
{
    WalletPaths paths;

    paths.config =
        (root / "config.json").string();

    paths.storage =
        (root / "storage.json").string();


    return paths;
}

std::filesystem::path managedWalletsRoot(
    const WalletPaths& default_paths)
{
    return std::filesystem::path(
        default_paths.config
    ).parent_path() / "wallets";
}

bool isSafeWalletName(const std::string& name)
{
    return field::validManagedWalletName(name);
}
WalletPaths namedWalletPaths(
    const WalletPaths& default_paths,
    const std::string& wallet_name)
{
    return walletPathsInDirectory(
        managedWalletsRoot(
            default_paths
        ) / wallet_name
    );
}

using field::WalletEntryState;
using field::walletEntryState;

std::string sharedWalletState(const WalletPaths& paths)
{
    return field::sharedWalletState(paths.config, paths.storage);
}

struct ManagedWallet {
    std::string id;
    std::string name;
    WalletPaths paths;
};

// The default wallet plus every named wallet directory (no symlinks, safe
// names only) that holds both config and storage.
std::optional<std::vector<ManagedWallet>> listManagedWallets(
    const WalletPaths& default_paths)
{
    std::vector<ManagedWallet> wallets;

    const auto shared_state = sharedWalletState(default_paths);
    if (shared_state == "error")
        return std::nullopt;
    if (shared_state == "available")
        wallets.push_back({field::kSharedDefaultWalletId, "LEZ Wallet", default_paths});

    const std::filesystem::path wallets_root = managedWalletsRoot(default_paths);
    std::error_code ec;
    const auto root_status =
        std::filesystem::symlink_status(wallets_root, ec);
    if (ec == std::errc::no_such_file_or_directory)
        return wallets;
    if (ec)
        return std::nullopt;
    if (root_status.type() == std::filesystem::file_type::not_found)
        return wallets;
    if (!std::filesystem::is_directory(root_status))
        return std::nullopt;

    std::vector<std::filesystem::path> directories;
    std::filesystem::directory_iterator iterator(wallets_root, ec);
    const std::filesystem::directory_iterator end;
    while (!ec && iterator != end) {
        const std::filesystem::directory_entry entry = *iterator;
        std::error_code status_error;
        const std::filesystem::file_status status = entry.symlink_status(status_error);
        if (status_error)
            return std::nullopt;
        if (std::filesystem::is_directory(status) &&
            !std::filesystem::is_symlink(status))
            directories.push_back(entry.path());
        iterator.increment(ec);
    }
    if (ec)
        return std::nullopt;

    std::sort(directories.begin(), directories.end());
    for (const auto& directory : directories) {
        const std::string wallet_name = directory.filename().string();
        if (!isSafeWalletName(wallet_name))
            continue;
        const WalletPaths wallet_paths = walletPathsInDirectory(directory);
        if (!std::filesystem::exists(wallet_paths.config) ||
            !std::filesystem::exists(wallet_paths.storage))
            continue;
        // A restore that did not prove its outcome may hold a vault with a
        // random, unseen seed: listed separately, never as openable.
        if (field::restorePendingAt(wallet_paths.storage))
            continue;
        wallets.push_back({wallet_name, wallet_name, wallet_paths});
    }
    return wallets;
}

// Forward declarations (defined below).
std::optional<std::filesystem::path> configuredDisposableRoot();
bool disposableRootRequested();

// A wallet file together with the verified folder its writes are anchored
// to. Nothing below the anchor is followed if it is a symlink.
struct AnchoredPath {
    std::filesystem::path anchor;   // canonical directory
    std::filesystem::path target;   // strictly inside anchor
};

bool relativeInside(const std::filesystem::path& relative)
{
    if (relative.empty() || relative.is_absolute())
        return false;
    for (const auto& component : relative)
        if (component == "..")
            return false;
    return true;
}

// Anchor rules:
//  - a configured disposable root (the tester data folder) is the anchor;
//  - a configured but invalid root yields no anchor (fail closed);
//  - otherwise the default wallet directory, for managed wallets under it;
//  - otherwise the wallet file's own directory (a folder the user opened).
std::optional<AnchoredPath> anchoredWalletPath(
    const std::string& wallet_file,
    const std::optional<WalletPaths>& defaults)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path file(wallet_file);
    if (!file.is_absolute())
        return std::nullopt;

    if (const auto root = configuredDisposableRoot()) {
        fs::path relative = file.lexically_normal().lexically_relative(*root);
        if (!relativeInside(relative)) {
            const fs::path parent = fs::weakly_canonical(file.parent_path(), ec);
            if (ec)
                return std::nullopt;
            relative = (parent / file.filename()).lexically_relative(*root);
        }
        if (!relativeInside(relative))
            return std::nullopt;
        return AnchoredPath{*root, *root / relative};
    }
    if (disposableRootRequested())
        return std::nullopt;

    if (defaults.has_value()) {
        const fs::path base = fs::path(defaults->storage).parent_path();
        const fs::path relative = file.lexically_normal().lexically_relative(base);
        if (relativeInside(relative)) {
            fs::create_directories(base, ec);
            if (ec)
                return std::nullopt;
            const fs::path anchor = fs::canonical(base, ec);
            if (ec)
                return std::nullopt;
            return AnchoredPath{anchor, anchor / relative};
        }
    }

    const fs::path anchor = fs::canonical(file.parent_path(), ec);
    if (ec)
        return std::nullopt;
    return AnchoredPath{anchor, anchor / file.filename()};
}

bool syncSavedWalletStorage(field::official_lez::RuntimeModules& logos_modules,
                            const std::string& storage_path)
{
    logos::CallError path_error;
    const auto defaults = defaultWalletPaths(logos_modules, path_error);
    if (!path_error.ok())
        return false;
    const auto anchored = anchoredWalletPath(storage_path, defaults);
    return anchored.has_value() &&
        field::syncFileAndParentUnder(anchored->anchor, anchored->target);
}

// Syncs the open wallet to the chain tip and proves it (restore_guard.h,
// chainSyncProven): a zero height from an unreachable chain never counts.
bool syncWalletToChainTip(field::official_lez::RuntimeModules& logos_modules, int sync_timeout_ms)
{
    logos::CallError height_error;
    const int64_t tip = logos_modules.lez_core.get_current_block_height(&height_error, 120000);
    if (!height_error.ok() || tip <= 0)
        return false;
    logos::CallError sync_error;
    const int64_t synced = logos_modules.lez_core.sync_to_block(tip, &sync_error, sync_timeout_ms);
    logos::CallError last_error;
    const int64_t last = logos_modules.lez_core.get_last_synced_block(&last_error, 120000);
    return field::chainSyncProven(height_error.ok(), tip, sync_error.ok(), synced,
                                  kWalletFfiSuccess, last_error.ok(), last);
}

// Explicit balance refresh uses bounded incremental synchronization.
// The sequencer rejects oversized RPC responses. Reduce the requested
// range on an FFI refusal, but never retry an ambiguous transport failure.
struct SyncProgress {
    int64_t start = -1;     // verified cursor before the first batch
    int64_t reached = -1;   // last verified cursor
    int64_t tip = -1;       // chain height observed at the start of the batch
};

bool syncWalletToChainTipInBatches(
    field::official_lez::RuntimeModules& logos_modules, int sync_timeout_ms, SyncProgress* progress = nullptr, bool one_batch = false)
{
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() +
        std::chrono::milliseconds(sync_timeout_ms);

    auto remaining = [&]() -> int {
        const auto ms = std::chrono::duration_cast<
            std::chrono::milliseconds>(deadline - Clock::now()).count();
        return ms > 0 ? static_cast<int>(ms) : 0;
    };

    logos::CallError height_error;
    const int64_t tip = logos_modules.lez_core.get_current_block_height(
        &height_error, std::max(1, std::min(120000, remaining())));

    if (!height_error.ok() || tip <= 0)
        return false;

    auto readCursor = [&](int64_t& cursor) {
        const int timeout = std::min(120000, remaining());
        if (timeout <= 0)
            return false;

        logos::CallError error;
        cursor = logos_modules.lez_core.get_last_synced_block(
            &error, timeout);
        return error.ok() && cursor >= 0;
    };

    int64_t cursor = 0;
    if (!readCursor(cursor) || cursor > tip)
        return false;
    if (progress) {
        progress->start = progress->reached = cursor;
        progress->tip = tip;
    }

    constexpr int64_t kInitialBatch = 256;
    constexpr int64_t kMaximumBatch = 4096;
    int64_t batch = kInitialBatch;

    std::fprintf(stderr,
        "wallet_sync: cursor=%lld tip=%lld\n",
        static_cast<long long>(cursor),
        static_cast<long long>(tip));

    while (cursor < tip) {
        const int timeout = remaining();
        if (timeout <= 0)
            return false;

        const int64_t target =
            cursor + std::min(batch, tip - cursor);

        logos::CallError error;
        const int64_t result = logos_modules.lez_core.sync_to_block(
            target, &error, timeout);

        if (!error.ok())
            return false;

        int64_t observed = 0;
        if (!readCursor(observed) ||
            observed < cursor || observed > tip)
            return false;

        if (result != kWalletFfiSuccess) {
            std::fprintf(stderr,
                "wallet_sync: batch refused; cursor=%lld target=%lld batch=%lld\n",
                static_cast<long long>(observed),
                static_cast<long long>(target),
                static_cast<long long>(batch));

            if (batch == 1 || observed >= tip)
                return false;

            const bool advanced = observed > cursor;
            cursor = observed;
            if (progress)
                progress->reached = cursor;
            if (one_batch && advanced)
                break;
            batch = std::max<int64_t>(1, batch / 2);
            continue;
        }

        // Never accept success without verified cursor advancement.
        if (observed < target)
            return false;

        cursor = observed;
        if (progress)
            progress->reached = cursor;

        std::fprintf(stderr,
            "wallet_sync: batch complete; cursor=%lld tip=%lld\n",
            static_cast<long long>(cursor),
            static_cast<long long>(tip));

        if (one_batch)
            break;
        batch = std::min(kMaximumBatch, batch * 2);
    }

    return cursor == tip;
}

// Wallet folders carrying a restore marker (see restore_guard.h). They are
// preserved in place and reported with their state; nothing here changes them.
struct QuarantinedRestore {
    std::string name;
    WalletPaths paths;
    field::RestoreInspection inspection;
};

std::optional<std::vector<QuarantinedRestore>> listQuarantinedRestores(
    const WalletPaths& defaults)
{
    std::vector<QuarantinedRestore> found;
    const std::filesystem::path root = managedWalletsRoot(defaults);
    std::error_code ec;
    const std::filesystem::file_status root_status = std::filesystem::symlink_status(root, ec);
    if (ec == std::errc::no_such_file_or_directory)
        return found;  // no named wallets yet
    if (ec)
        return std::nullopt;
    if (root_status.type() == std::filesystem::file_type::not_found)
        return found;
    if (!std::filesystem::is_directory(root_status) || std::filesystem::is_symlink(root_status))
        return std::nullopt;
    std::vector<std::filesystem::path> directories;
    std::filesystem::directory_iterator iterator(root, ec);
    const std::filesystem::directory_iterator end;
    while (!ec && iterator != end) {
        std::error_code status_error;
        const std::filesystem::file_status status = iterator->symlink_status(status_error);
        if (status_error)
            return std::nullopt;
        if (std::filesystem::is_directory(status) &&
            !std::filesystem::is_symlink(status))
            directories.push_back(iterator->path());
        iterator.increment(ec);
    }
    if (ec)
        return std::nullopt;
    std::sort(directories.begin(), directories.end());
    for (const auto& directory : directories) {
        const std::string name = directory.filename().string();
        if (!isSafeWalletName(name))
            continue;
        const WalletPaths paths = walletPathsInDirectory(directory);
        if (!field::restorePendingAt(paths.storage))
            continue;
        found.push_back({name, paths, field::inspectRestore(directory)});
    }
    return found;
}

// A named wallet's folder, expressed under its verified anchor.
std::optional<AnchoredPath> anchoredWalletFolder(
    const WalletPaths& wallet_paths,
    const WalletPaths& defaults)
{
    const auto storage = anchoredWalletPath(wallet_paths.storage, defaults);
    if (!storage.has_value())
        return std::nullopt;
    return AnchoredPath{storage->anchor, storage->target.parent_path()};
}

bool writeWalletConfig(
    const std::string& config_path,
    const std::string& sequencer_addr,
    const std::optional<WalletPaths>& defaults,
    bool for_new_restore = false)
{
    // Creation only: an existing destination is never read, merged or
    // replaced (the exclusive create below refuses it).
    const std::string effective_sequencer =
        sequencer_addr.empty()
            ? std::string(kDefaultSequencer)
            : sequencer_addr;

    // A new restore scans from genesis in smaller block batches
    // (wallet_config_schema.h kRestoreBlockPollMaxAmount).
    nlohmann::json config = for_new_restore
        ? field::walletConfigForNewRestore(effective_sequencer)
        : field::walletConfigForV04(nlohmann::json::object(), effective_sequencer);

    // Bind new configs to a reviewed zone when one exists (gate 2). A
    // config already bound to a different zone is left as is; the binding
    // check then reports wallet_zone_mismatch and execution stays closed.
    if (const auto pin = field::zonePinForSequencer(effective_sequencer)) {
        if (auto pinned = field::walletConfigWithZonePin(config, *pin))
            config = std::move(*pinned);
    }

    // The anchored write creates any missing folders itself, without
    // following symlinks; nothing here creates them by path.
    const auto anchored = anchoredWalletPath(config_path, defaults);
    if (!anchored.has_value())
        return false;
    return field::createFileDurablyUnder(
        anchored->anchor, anchored->target, config.dump(2) + "\n");
}

bool writeRecoveryMarkerFor(
    const std::string& storage_path,
    const std::optional<WalletPaths>& defaults)
{
    const auto anchored = anchoredWalletPath(storage_path, defaults);
    return anchored.has_value() &&
        field::writeRecoveryMarker(anchored->anchor, anchored->target.string());
}

// Failure cleanup. Every removal is anchored like the writes: a wallet
// folder swapped for a symlink makes cleanup do nothing rather than delete
// files elsewhere. Wallet creation removes nothing after a partial failure.
void removeWalletDirectoryAnchored(
    const std::filesystem::path& directory,
    const std::optional<WalletPaths>& defaults)
{
    const auto anchored = anchoredWalletPath(directory.string(), defaults);
    bool removed = false;
    if (anchored.has_value())
        field::removeEmptyDirectoryUnder(anchored->anchor, anchored->target, removed);
}

// Simulates the lez_core transfer for a request's route (always a dry run)
// for the fee review shown before execution. Never submits. The caller
// passes explicit fee parameters (a public preview pins a zero tip).
std::string simulateLezTransfer(
    field::official_lez::RuntimeModules& logos_modules,
    const field::TransactionRequest& request,
    const std::string& fee_params_json,
    logos::CallError& error)
{
    switch (request.kind) {
    case field::TransactionRequestKind::PublicNativeTransfer:
        return logos_modules.lez_core.transfer_public(
            request.account_id, request.destination_account_id,
            request.amount_le16_hex, fee_params_json, true, &error);
    case field::TransactionRequestKind::PrivateToPublicNativeTransfer:
        return logos_modules.lez_core.transfer_deshielded(
            request.account_id, request.destination_account_id,
            request.amount_le16_hex, fee_params_json, true, &error);
    case field::TransactionRequestKind::PublicToOwnedPrivateNativeTransfer:
        return logos_modules.lez_core.transfer_shielded_owned(
            request.account_id, request.destination_account_id,
            request.amount_le16_hex, fee_params_json, true, &error);
    case field::TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer:
        return logos_modules.lez_core.transfer_private_owned(
            request.account_id, request.destination_account_id,
            request.amount_le16_hex, fee_params_json, true, &error);
    case field::TransactionRequestKind::PublicToForeignPrivateNativeTransfer: {
        const auto keys = field::foreignRecipientKeysJson(request);
        if (keys.empty())
            return {};
        return logos_modules.lez_core.transfer_shielded(
            request.account_id, keys, request.amount_le16_hex, fee_params_json, true, &error);
    }
    case field::TransactionRequestKind::PrivateToForeignPrivateNativeTransfer: {
        const auto keys = field::foreignRecipientKeysJson(request);
        if (keys.empty())
            return {};
        return logos_modules.lez_core.transfer_private(
            request.account_id, keys, request.amount_le16_hex, fee_params_json, true, &error);
    }
    case field::TransactionRequestKind::PrivateToForeignPublicNativeTransfer:
        if (!field::isValidWalletForeignDeshieldingRequest(request))
            return {};
        return logos_modules.lez_core.transfer_deshielded(
            request.account_id, request.destination_account_id,
            request.amount_le16_hex, fee_params_json, true, &error);
    case field::TransactionRequestKind::PublicProgramCallReview:
        return {};
    }
    return {};
}

// The execution path's only LEZ transfer call: the fee re-check dry run and
// the submission. It takes an EligibleExecution, so it can only be reached
// for a request that passed the execution eligibility policy, and it calls
// only the routes that policy supports (transfer_public and, for wallet-owned
// requests only, transfer_shielded_owned, transfer_private_owned and
// transfer_deshielded). `fee_params_json`
// is "" for wallet defaults or the pinned review parameters.
std::string runEligibleTransfer(
    field::official_lez::RuntimeModules& logos_modules,
    const field::EligibleExecution& eligible,
    const std::string& fee_params_json,
    bool dry_run,
    logos::CallError& error)
{
    const field::TransactionRequest& request = eligible.request();

    if (request.kind ==
            field::TransactionRequestKind::PublicToOwnedPrivateNativeTransfer) {
        if (!field::kShieldingSubmissionEnabled ||
            !field::isValidWalletShieldingRequest(request))
            return {};

        // Proof generation can exceed the protocol's default IPC
        // deadline. Extend submission only; dry runs keep the default.
        constexpr int kShieldingProofTimeoutMs = 15 * 60 * 1000;
        return logos_modules.lez_core.transfer_shielded_owned(
            request.account_id, request.destination_account_id,
            request.amount_le16_hex, fee_params_json, dry_run, &error,
            dry_run ? 0 : kShieldingProofTimeoutMs);
    }

    if (request.kind ==
            field::TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer) {
        if (!field::kPrivateTransferSubmissionEnabled ||
            !field::isValidWalletPrivateTransferRequest(request))
            return {};

        // The proof can exceed the default IPC deadline, as for shielding.
        constexpr int kPrivateTransferProofTimeoutMs = 15 * 60 * 1000;
        return logos_modules.lez_core.transfer_private_owned(
            request.account_id, request.destination_account_id,
            request.amount_le16_hex, fee_params_json, dry_run, &error,
            dry_run ? 0 : kPrivateTransferProofTimeoutMs);
    }

    if (request.kind ==
            field::TransactionRequestKind::PrivateToPublicNativeTransfer) {
        // Wallet-owned deshielding only; provider requests of this kind
        // never reach here (eligibility refuses them by origin).
        if (!field::kDeshieldingSubmissionEnabled ||
            !field::isValidWalletDeshieldingRequest(request))
            return {};

        constexpr int kDeshieldingProofTimeoutMs = 15 * 60 * 1000;
        return logos_modules.lez_core.transfer_deshielded(
            request.account_id, request.destination_account_id,
            request.amount_le16_hex, fee_params_json, dry_run, &error,
            dry_run ? 0 : kDeshieldingProofTimeoutMs);
    }

    // Foreign sends: by the recipient's public receive keys, or to another
    // user's admitted public account. Proofs, as for the owned routes.
    constexpr int kForeignProofTimeoutMs = 15 * 60 * 1000;
    if (request.kind == field::TransactionRequestKind::PublicToForeignPrivateNativeTransfer ||
        request.kind == field::TransactionRequestKind::PrivateToForeignPrivateNativeTransfer) {
        if (!field::kForeignPrivateSendSubmissionEnabled)
            return {};
        const auto keys = field::foreignRecipientKeysJson(request);
        if (keys.empty())
            return {};
        if (request.kind == field::TransactionRequestKind::PublicToForeignPrivateNativeTransfer)
            return logos_modules.lez_core.transfer_shielded(
                request.account_id, keys, request.amount_le16_hex, fee_params_json,
                dry_run, &error, dry_run ? 0 : kForeignProofTimeoutMs);
        return logos_modules.lez_core.transfer_private(
            request.account_id, keys, request.amount_le16_hex, fee_params_json,
            dry_run, &error, dry_run ? 0 : kForeignProofTimeoutMs);
    }
    if (request.kind == field::TransactionRequestKind::PrivateToForeignPublicNativeTransfer) {
        if (!field::kForeignDeshieldingSubmissionEnabled ||
            !field::isValidWalletForeignDeshieldingRequest(request))
            return {};
        return logos_modules.lez_core.transfer_deshielded(
            request.account_id, request.destination_account_id,
            request.amount_le16_hex, fee_params_json, dry_run, &error,
            dry_run ? 0 : kForeignProofTimeoutMs);
    }

    if (request.kind != field::TransactionRequestKind::PublicNativeTransfer)
        return {};
    return logos_modules.lez_core.transfer_public(
        request.account_id, request.destination_account_id,
        request.amount_le16_hex, fee_params_json, dry_run, &error);
}

// True only when the config parses and has the LEZ 0.3 shape. An unreadable
// config is left to LEZ, which reports its own open failure.
bool walletConfigIsLegacyV03(const std::string& config_path)
{
    std::ifstream input(config_path);

    if (!input)
        return false;

    const nlohmann::json parsed =
        nlohmann::json::parse(input, nullptr, false);

    return field::isLegacyV03WalletConfig(parsed);
}

// Opt-in outcome diagnostics (FIELD_WALLET_DIAGNOSTICS). Allowlisted keys
// only; see diagnostic_log.h. Written to stdout, which the Logos host
// forwards to its log.
std::string diagnosticDump(
    const char* operation,
    const nlohmann::json& out)
{
    static const field::DiagnosticLevel level =
        field::diagnosticLevelFrom(std::getenv(field::kDiagnosticsEnv));

    const std::string line =
        field::formatDiagnostic(operation, out, level);

    if (!line.empty()) {
        std::cout << line << std::endl;
    }

    return out.dump();
}

std::string accountPersistenceRefusal(
    const char* operation,
    field::AccountPersistenceState::Status status)
{
    nlohmann::json out;
    out["ok"] = false;
    const bool restart_required =
        status == field::AccountPersistenceState::Status::Unverified;
    out["code"] = restart_required
        ? "account_persistence_unverified" : "account_persistence_busy";
    if (restart_required)
        out["restartRequired"] = true;
    return diagnosticDump(operation, out);
}

std::optional<std::string> restoreRefusal(
    const char* operation,
    field::RestoreGate::Status status)
{
    if (status == field::RestoreGate::Status::Idle)
        return std::nullopt;
    nlohmann::json out;
    out["ok"] = false;
    if (status == field::RestoreGate::Status::Running) {
        out["code"] = "restore_in_progress";
    } else {
        out["code"] = "wallet_restore_unfinished";
        out["restartRequired"] = true;
    }
    return diagnosticDump(operation, out);
}

// Another execution, fee review or wallet lifecycle change holds the
// exclusive slot (TransactionState::tryEnterExclusive). Never waits.
std::string operationInProgressRefusal(const char* operation)
{
    nlohmann::json out;
    out["ok"] = false;
    out["code"] = "operation_in_progress";
    return diagnosticDump(operation, out);
}

std::string syncIncompleteRefusal(const char* operation)
{
    nlohmann::json out;
    out["ok"] = false;
    out["code"] = "wallet_sync_incomplete";
    out["syncComplete"] = false;
    return diagnosticDump(operation, out);
}

// Re-read on each lifecycle call so the disposable root cannot outlive the
// operator's environment or marker file.
// Whether the operator configured a disposable root at all (valid or not).
bool disposableRootRequested()
{
#if defined(FIELD_WALLET_TESTNET_RELEASE_BUILD)
    // Ordinary users always use the Field-owned vault. Fixture variables
    // must not switch their installed package into a different lifecycle.
    return false;
#else
    const char* value = std::getenv(field::kDisposableRootEnv);
    return value != nullptr && *value != '\0';
#endif
}

std::optional<std::filesystem::path> configuredDisposableRoot()
{
#if defined(FIELD_WALLET_TESTNET_RELEASE_BUILD)
    return std::nullopt;
#else
    return field::resolveDisposableValidationRoot(
        std::getenv(field::kDisposableRootEnv));
#endif
}

#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
// Local devnet build: lifecycle and transaction routes other than the fixture
// wallet's Public Send are refused outright.
std::string devnetRouteDisabled(const char* op)
{
    nlohmann::json out;
    out["ok"] = false;
    out["code"] = "devnet_route_disabled";
    return diagnosticDump(op, out);
}

// Local devnet build only (local_devnet.h): the shared preflight, at open,
// for wallet_status and before every submission decision. Re-read and
// re-observed on every call; nothing is cached. `core_loaded`: compare LEZ
// Core's loaded endpoint too (after the wallet is open).
const char* devnetPreflight(
    field::official_lez::RuntimeModules& logos_modules,
    const std::string& config_path,
    const std::string& storage_path,
    bool core_loaded)
{
    const auto root = field::strictDevnetRoot(std::getenv(field::kDisposableRootEnv));
    if (!root.has_value())
        return "devnet_root_unsafe";
    const auto pin = field::devnetPinFrom(std::getenv(field::kDevnetSequencerEnv),
                                          std::getenv(field::kDevnetChannelEnv),
                                          std::getenv(field::kDevnetGenesisEnv));
    if (!pin.has_value())
        return "devnet_chain_unconfigured";
    if (!field::strictDevnetFile(*root, config_path) ||
        !field::strictDevnetFile(*root, storage_path))
        return "devnet_wallet_files_unsafe";
    nlohmann::json config;
    {
        std::ifstream input(config_path);
        if (input)
            config = nlohmann::json::parse(input, nullptr, false);
    }
    std::optional<std::string> loaded;
    if (core_loaded) {
        logos::CallError error;
        loaded = logos_modules.lez_core.get_sequencer_addr(&error);
        if (!error.ok())
            return "devnet_loaded_endpoint_unavailable";
    }
    // The configuration must name the loopback origin before anything is
    // sent to it.
    if (const char* refused = field::devnetIdentityRefusal(*pin, std::nullopt, config, loaded);
        refused != nullptr && std::string_view(refused) != "devnet_chain_unobserved")
        return refused;
    const char* observe_code = nullptr;
    const auto observed = field::observeChain(
        field::loopbackRpc(*field::loopbackPort(pin->sequencer)), observe_code);
    if (!observed.has_value())
        return observe_code;
    return field::devnetIdentityRefusal(*pin, observed, config, loaded);
}

#endif

// Re-read on every call, like the disposable root: the testnet opt-in and
// the disposable environment cannot outlive the operator's environment.
field::TestnetSubmissionEnvironment testnetSubmissionEnvironment(
    field::official_lez::RuntimeModules& logos_modules,
    bool wallet_open,
    const std::string& config_path,
    const std::string& storage_path,
    const std::string& verified_zone_id)
{
    field::TestnetSubmissionEnvironment env;
    env.wallet_open = wallet_open;
    env.config_path = config_path;
    env.storage_path = storage_path;
    env.verified_zone_id = verified_zone_id;

#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
    env.devnet_refusal = wallet_open && !verified_zone_id.empty()
        ? devnetPreflight(logos_modules, config_path, storage_path, true)
        : "devnet_zone_unverified";
    if (env.devnet_refusal != nullptr)
        env.verified_zone_id.clear();
    return env;
#endif

    if constexpr (field::kTestnetReleaseBuild) {
        // Do not promote an unverified or pending-reopen wallet.
        if (wallet_open && !verified_zone_id.empty() &&
            !config_path.empty()) {
            nlohmann::json config;
            std::ifstream input(config_path);
            if (input)
                config = nlohmann::json::parse(input, nullptr, false);

            logos::CallError error;
            const auto loaded_sequencer =
                logos_modules.lez_core.get_sequencer_addr(&error);

            if (!error.ok() ||
                !field::releaseZoneStillMatches(
                    verified_zone_id, loaded_sequencer, config))
                env.verified_zone_id.clear();
        }
        return env;
    }

    // The internal isolated fixture only. The ordinary branch above returns
    // before reading any test activation environment or marker.
    env.opt_in = std::getenv(field::kTestnetSubmissionEnv);
    env.disposable_root = configuredDisposableRoot();
    const char* nonce = std::getenv(field::kTestnetSessionEnv);
    env.session_nonce = nonce ? nonce : "";
    if (env.disposable_root.has_value())
        env.authorization = field::readTestnetAuthorization(*env.disposable_root);
    env.now_epoch_seconds = static_cast<long long>(std::time(nullptr));
    env.process_alive = field::processAlive;
    return env;
}

} // namespace

void FieldWalletModule::refreshZoneBinding()
{
    verified_zone_id_.clear();
    zone_binding_code_ = "zone_pin_missing";
    zone_bound_pending_reopen_ = false;

    if (!wallet_open_ || current_config_path_.empty())
        return;

    nlohmann::json config;
    {
        std::ifstream input(current_config_path_);
        if (input)
            config = nlohmann::json::parse(input, nullptr, false);
    }

    std::string sequencer;
    if (config.is_object() && config.contains("sequencer") &&
        config["sequencer"].is_object() &&
        config["sequencer"].contains("sequencer_addr") &&
        config["sequencer"]["sequencer_addr"].is_string()) {
        sequencer = config["sequencer"]["sequencer_addr"].get<std::string>();
    }

#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
    // Local devnet: the operator's expected chain, confirmed by Field's
    // own loopback observation; no shipped pin applies.
    const auto pin = field::devnetPinFrom(std::getenv(field::kDevnetSequencerEnv),
                                          std::getenv(field::kDevnetChannelEnv),
                                          std::getenv(field::kDevnetGenesisEnv));
    if (!pin.has_value() || sequencer != pin->sequencer) {
        zone_binding_code_ = "devnet_chain_unconfigured";
        return;
    }
    const char* observe_code = nullptr;
    const auto observed = field::observeChain(
        field::loopbackRpc(*field::loopbackPort(pin->sequencer)), observe_code);
    logos::CallError error;
    const auto loaded = walletRuntime().lez_core.get_sequencer_addr(&error);
    if (const char* refused = field::devnetIdentityRefusal(
            *pin, observed, config,
            error.ok() ? std::optional<std::string>(loaded) : std::optional<std::string>("")))
    {
        zone_binding_code_ = refused;
        return;
    }
    const field::ZoneBindingResult devnet = field::evaluateZoneBinding(
        pin->view(), config, observed->zone_id);
    if (devnet.binding == field::ZoneBinding::Verified) {
        verified_zone_id_ = devnet.verified_zone_id;
        zone_binding_code_.clear();
    } else {
        zone_binding_code_ = field::zoneBindingCode(devnet.binding);
    }
    return;
#else
    // lez_core 0.8.0 exposes no zone getter, so there is no observation to
    // cross-check; the reviewed pin and the wallet's pinned zone decide.
    const field::ZoneBindingResult result = field::evaluateZoneBinding(
        field::zonePinForSequencer(sequencer), config, std::nullopt);

    if (result.binding == field::ZoneBinding::Verified) {
        verified_zone_id_ = result.verified_zone_id;
        zone_binding_code_.clear();
    } else {
        zone_binding_code_ = field::zoneBindingCode(result.binding);
    }
#endif
}

std::string FieldWalletModule::name() const {
    return "field_wallet";
}

std::string FieldWalletModule::version() const {
    return "0.2.0";
}

std::string FieldWalletModule::lez_core_version() {
    return walletRuntime().lez_core.version();
}

bool FieldWalletModule::keycard_available() {
    keycard_account_id_.clear();
    keycard_key_path_.clear();
    return false;
}

std::string FieldWalletModule::keycard_get_public_account(
    const std::string& pin,
    const std::string& key_path)
{
    (void)pin;
    (void)key_path;
    keycard_account_id_.clear();
    keycard_key_path_.clear();
    return {};
}


std::string FieldWalletModule::caller_identity() {
    const logos::LogosCaller caller = logos::currentCaller();

    nlohmann::json out;

    if (const auto key = field::callerKey(caller))
        out["key"] = *key;

    switch (caller.kind) {
    case logos::CallerKind::Module:
        out["kind"] = "module";
        out["name"] = caller.name;
        if (!caller.instance.empty())
            out["instance"] = caller.instance;
        break;

    case logos::CallerKind::Derived:
        out["kind"] = "derived";
        out["parent"] = caller.parent;
        out["leaf"] = caller.leaf;
        break;

    case logos::CallerKind::Operator:
        out["kind"] = "operator";
        out["name"] = caller.name;
        break;

    case logos::CallerKind::Host:
        out["kind"] = "host";
        break;

    default:
        out["kind"] = "unknown";
        break;
    }

    return out.dump();
}

// Every wallet, provider and approval entry point starts here. A process
// that did not acquire the persistence lock (another instance owns the data
// folder) or never completed initialization must not touch wallets at all:
// lifecycle calls would otherwise reach lez_core directly.
std::optional<std::string> FieldWalletModule::refuseIfNotOperational(const char* op)
{
    nlohmann::json out;
    if (migration_blocked_) {
        out["ok"]=false;out["code"]="wallet_migration_pending";
        return diagnosticDump(op,out);
    }
    if (!instance_lock_.held() || instance_locked_out_) {
        out["ok"] = false;
        out["code"] = instance_locked_out_ ? "another_instance_running" : "module_not_initialized";
        return diagnosticDump(op, out);
    }
    const auto account_status = account_persistence_.status();
    if (account_status != field::AccountPersistenceState::Status::Verified)
        return accountPersistenceRefusal(op, account_status);
    return restoreRefusal(op, restore_gate_.status());
}

void FieldWalletModule::onContextReady() {
    if (!isContextReady() ||
        instancePersistencePath().empty()) {
        return;
    }

    // A crash during offline relocation leaves this marker outside either
    // copy of the Field metadata directory. Never open a wallet while it exists.
    const auto migration_marker=std::filesystem::path(instancePersistencePath()).parent_path()/".field-migration-pending";
    auto blocked=[&](){
        std::error_code error;auto st=std::filesystem::symlink_status(migration_marker,error);
        return error!=std::errc::no_such_file_or_directory &&
            (error||st.type()!=std::filesystem::file_type::not_found);
    };
    if(blocked()){migration_blocked_=true;return;}
    // One Field Wallet process per data folder: the journal, quarantine and
    // permissions are saved whole and would overwrite each other otherwise.
    std::error_code lock_dir_error;
    std::filesystem::create_directories(instancePersistencePath(), lock_dir_error);
    if (lock_dir_error ||
        !instance_lock_.acquire(
            std::filesystem::path(instancePersistencePath()) / field::kInstanceLockFile)) {
        instance_locked_out_ = true;
        return;
    }

    if(blocked()){migration_blocked_=true;return;}

    provider_state_.initialize(
        instancePersistencePath());

    transaction_state_.initialize(
        instancePersistencePath());

    sync_freshness_.initialize(
        instancePersistencePath());
}

std::string FieldWalletModule::wallet_status()
{
    if (auto refused = refuseIfNotOperational("wallet_status"))
        return *refused;

    const auto account_read = account_persistence_.read();
    if (!account_read.verified)
        return accountPersistenceRefusal("status", account_read.status);

    nlohmann::json out;

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return diagnosticDump("status", out);
    }

    // Read-only mirror of the execution gates so the UI can explain why
    // confirmation is unavailable. Execution re-checks every gate itself.
    const auto submissionEnvironment = testnetSubmissionEnvironment(
        walletRuntime(), wallet_open_, current_config_path_, current_storage_path_, verified_zone_id_);
    {
        const field::ExecutionAvailability availability =
            field::productionExecutionAvailability(submissionEnvironment);
        out["execution"] = {
            {"testnetBuild", field::kTransactionSubmissionEnabled},
            {"submissionEnabled", availability.submission_enabled},
            {"feePolicyApproved", availability.fee_policy_approved},
            {"shieldingSubmissionEnabled",
                field::kShieldingSubmissionEnabled &&
                availability.submission_enabled &&
                availability.fee_policy_approved},
            {"privateTransferSubmissionEnabled",
                field::kPrivateTransferSubmissionEnabled &&
                availability.submission_enabled &&
                availability.fee_policy_approved},
            {"deshieldingSubmissionEnabled",
                field::kDeshieldingSubmissionEnabled &&
                availability.submission_enabled &&
                availability.fee_policy_approved},
            {"foreignPrivateSendSubmissionEnabled",
                field::kForeignPrivateSendSubmissionEnabled &&
                availability.submission_enabled &&
                availability.fee_policy_approved},
            {"foreignDeshieldingSubmissionEnabled",
                field::kForeignDeshieldingSubmissionEnabled &&
                availability.submission_enabled &&
                availability.fee_policy_approved},
            {"blocker", availability.blocker ? availability.blocker : ""}};
    }

    out["zoneBinding"] =
        verified_zone_id_.empty() ? zone_binding_code_ : std::string("verified");
    // Read only: the last verified private sync of the open wallet in this
    // zone (sync_freshness.h). Never refreshed by reading it.
    if (wallet_open_ && !current_storage_path_.empty()) {
        out["privateSync"] = field::syncFreshnessJson(
            sync_freshness_.read(current_storage_path_, verified_zone_id_),
            static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count()));
    }
    // The reviewed explorer for the verified official testnet zone only
    // (explorer_link.h); null for any other zone.
    if (const auto prefix = field::explorerTransactionPrefix(verified_zone_id_))
        out["explorerTransactionPrefix"] = *prefix;
    else
        out["explorerTransactionPrefix"] = nullptr;
    // Field-owned pinned LEZ native receipt capability (private_inbox.h).
    out["privateInbox"] = field::privateInboxStatus(privateReceiptRuntimeReady());
    const auto blocker = publicAdapterBlocker(submissionEnvironment,
        wallet_open_ && !zone_bound_pending_reopen_ && !sync_incomplete_ && provider_state_.ready() && transaction_state_.ready());
    out["genericProgramExecution"] = {
        {"adapterSupported", publicAdapterBuilt}, {"sessionReady", !blocker},
        {"available", false}, {"blocker", blocker ? blocker : "proposal_review_required"}};
#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
    out["buildMode"] = field::kDevnetBuildMarker;
#endif

    out["lifecycleMode"] =
        field::walletLifecycleModeName(
            field::walletLifecycleMode(
                wallet_lifecycle_verified_,
                disposableRootRequested(),
                configuredDisposableRoot()));

    logos::CallError ready_error;

    if (!lezDependencyReady(
            walletRuntime(),
            ready_error)) {
        out["ok"] = false;
        out["code"] = "dependency_not_ready";
        return diagnosticDump("status", out);
    }

    if (const auto code =
            externalWalletRefusal(walletRuntime(), wallet_open_)) {
        out["ok"] = false;
        out["code"] = *code;
        if (*code == "wallet_open_elsewhere")
            out["restartRequired"] = true;
        return diagnosticDump("status", out);
    }

    logos::CallError path_error;

    const auto paths =
        defaultWalletPaths(
            walletRuntime(),
            path_error);

    if (!path_error.ok()) {
        out["ok"] = false;
        out["code"] = "lez_error";
        return diagnosticDump("status", out);
    }

    if (!paths.has_value()) {
        out["ok"] = false;
        out["code"] = "wallet_dir_unavailable";
        return diagnosticDump("status", out);
    }

    const bool config_exists =
        std::filesystem::exists(
            paths->config);

    const bool storage_exists =
        std::filesystem::exists(
            paths->storage);

    bool managed_wallet_exists = false;

    const std::filesystem::path wallets_root =
        managedWalletsRoot(*paths);

    std::error_code wallets_ec;

    if (std::filesystem::exists(
            wallets_root,
            wallets_ec) &&
        !wallets_ec) {
        std::filesystem::directory_iterator iterator(
            wallets_root,
            wallets_ec);

        const std::filesystem::directory_iterator end;

        while (!wallets_ec && iterator != end) {
            const std::filesystem::directory_entry entry =
                *iterator;

            std::error_code status_error;

            const std::filesystem::file_status status =
                entry.symlink_status(status_error);

            if (!status_error &&
                std::filesystem::is_directory(status) &&
                !std::filesystem::is_symlink(status)) {
                const std::string wallet_name =
                    entry.path().filename().string();

                if (isSafeWalletName(wallet_name)) {
                    const WalletPaths wallet_paths =
                        walletPathsInDirectory(
                            entry.path());

                    if (std::filesystem::exists(
                            wallet_paths.config) &&
                        std::filesystem::exists(
                            wallet_paths.storage)) {
                        managed_wallet_exists = true;
                        break;
                    }
                }
            }

            iterator.increment(wallets_ec);
        }

        if (wallets_ec) {
            out["ok"] = false;
            out["code"] = "wallet_directory_read_failed";
            return diagnosticDump("status", out);
        }
    }

    out["ok"] = true;

    if (wallet_open_ &&
        !current_config_path_.empty() &&
        !current_storage_path_.empty()) {
        out["configPath"] = current_config_path_;
        out["storagePath"] = current_storage_path_;
    } else {
        out["configPath"] = paths->config;
        out["storagePath"] = paths->storage;
    }

    const bool recovery_pending =
        config_exists &&
        storage_exists &&
        field::recoveryBackupPendingAt(
            paths->storage);

    if (recovery_pending) {
        out["state"] = "recovery_pending";
    } else if (wallet_open_) {
        out["state"] = "open";
    } else if ((config_exists &&
                storage_exists) ||
               managed_wallet_exists) {
        out["state"] = "configured";
    } else if (!config_exists &&
               !storage_exists) {
        out["state"] = "uninitialized";
    } else {
        out["state"] = "incomplete";
    }

    out["syncComplete"] = !sync_incomplete_;
    return diagnosticDump("status", out);
}

std::string FieldWalletModule::wallet_list_saved()
{
    if (auto refused = refuseIfNotOperational("wallet_list_saved"))
        return *refused;

    nlohmann::json out;

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return out.dump();
    }

    logos::CallError ready_error;

    if (!lezDependencyReady(
            walletRuntime(),
            ready_error)) {
        out["ok"] = false;
        out["code"] = "dependency_not_ready";
        return out.dump();
    }

    logos::CallError path_error;

    const auto paths =
        defaultWalletPaths(
            walletRuntime(),
            path_error);

    if (!path_error.ok()) {
        out["ok"] = false;
        out["code"] = "lez_error";
        return out.dump();
    }

    if (!paths.has_value()) {
        out["ok"] = false;
        out["code"] = "wallet_dir_unavailable";
        return out.dump();
    }

    const auto managed = listManagedWallets(*paths);
    if (!managed.has_value()) {
        out["ok"] = false;
        out["code"] = "wallet_directory_read_failed";
        return out.dump();
    }

    nlohmann::json wallets = nlohmann::json::array();
    for (const ManagedWallet& wallet : *managed) {
        wallets.push_back({
            {"id", wallet.id},
            {"name", wallet.name},
            // Both the default and named vaults are Field-owned. Keep the
            // historical wire name shared_default for UI compatibility.
            {"kind", field::savedWalletKind(wallet.id)},
            {"configPath", wallet.paths.config},
            {"storagePath", wallet.paths.storage},
            // Backup not yet confirmed: the wallet cannot be opened until
            // the user confirms it for this wallet.
            {"recoveryPending", field::recoveryBackupPendingAt(wallet.paths.storage)}
        });
    }

    // Restores that did not prove their outcome: preserved, never openable.
    const auto quarantined = listQuarantinedRestores(*paths);
    if (!quarantined.has_value()) {
        out["ok"] = false;
        out["code"] = "wallet_directory_read_failed";
        return out.dump();
    }
    for (const QuarantinedRestore& restore : *quarantined) {
        wallets.push_back({
            {"id", restore.name},
            {"name", restore.name},
            {"kind", field::kSavedWalletKindNamed},
            {"configPath", restore.paths.config},
            {"storagePath", restore.paths.storage},
            {"recoveryPending", false},
            {"restoreState", field::restoreStateName(restore.inspection.state)},
            {"storagePresent", restore.inspection.storage_present},
            {"folder", std::filesystem::path(restore.paths.storage).parent_path().string()}
        });
    }

    out["ok"] = true;
    out["sharedWalletState"] = sharedWalletState(*paths);
    out["wallets"] = wallets;

    return out.dump();
}

std::string FieldWalletModule::wallet_display_metadata_location()
{
    if (auto refused = refuseIfNotOperational("wallet_display_metadata_location"))
        return *refused;

    nlohmann::json out;

    // Only Field's own UI keeps display metadata, and only for this profile.
    if (!field::isTrustedApprovalCaller(logos::currentCaller())) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return out.dump();
    }

    // The operational guard holds this folder's instance lock, so the folder
    // exists and no other Field process writes to it.
    const auto file = field::displayMetadataFileIn(instancePersistencePath());
    if (!file.has_value()) {
        out["ok"] = false;
        out["code"] = "display_metadata_unavailable";
        return out.dump();
    }

    out["ok"] = true;
    out["path"] = *file;
    return out.dump();
}

std::string FieldWalletModule::wallet_create_named(
    const std::string& wallet_name,
    const std::string& password,
    const std::string& sequencer_addr)
{
    if (auto refused = refuseIfNotOperational("wallet_create_named"))
        return *refused;

#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
    // Local devnet: one provisioned fixture wallet, Public Send only.
    return devnetRouteDisabled("create_named");
#endif

    nlohmann::json out;

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return diagnosticDump("create_named", out);
    }

    // Authorized callers only: no wallet, zone or fee review change while
    // an execution or another review holds the exclusive slot.
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("create_named");

    invalidateConnectionSession();

    const auto disposable_root =
        configuredDisposableRoot();

    if (!wallet_lifecycle_verified_ &&
        !disposable_root.has_value()) {
        out["ok"] = false;
        out["code"] = "wallet_migration_review_required";
        return diagnosticDump("create_named", out);
    }

    if (!isSafeWalletName(wallet_name)) {
        out["ok"] = false;
        out["code"] = "invalid_wallet_name";
        return diagnosticDump("create_named", out);
    }

    if (password.empty()) {
        out["ok"] = false;
        out["code"] = "password_required";
        return diagnosticDump("create_named", out);
    }

    // LEZ exposes one live wallet handle and no close/reset operation.
    // Do not let Field clear its own state while LEZ still owns that handle.
    if (wallet_open_) {
        out["ok"] = false;
        out["code"] = "wallet_create_requires_restart";
        out["restartRequired"] = true;
        return diagnosticDump("create_named", out);
    }

    logos::CallError ready_error;

    if (!lezDependencyReady(
            walletRuntime(),
            ready_error)) {
        out["ok"] = false;
        out["code"] = "dependency_not_ready";
        return diagnosticDump("create_named", out);
    }

    if (const auto code =
            externalWalletRefusal(walletRuntime(), wallet_open_)) {
        out["ok"] = false;
        out["code"] = *code;
        if (*code == "wallet_open_elsewhere")
            out["restartRequired"] = true;
        return diagnosticDump("create_named", out);
    }

    logos::CallError path_error;

    const auto default_paths =
        defaultWalletPaths(
            walletRuntime(),
            path_error);

    if (!path_error.ok()) {
        out["ok"] = false;
        out["code"] = "lez_error";
        return diagnosticDump("create_named", out);
    }

    if (!default_paths.has_value()) {
        out["ok"] = false;
        out["code"] = "wallet_dir_unavailable";
        return diagnosticDump("create_named", out);
    }

    const WalletPaths paths =
        namedWalletPaths(
            *default_paths,
            wallet_name);

    // A folder kept from an unfinished restore is never reused.
    if (field::restorePendingAt(paths.storage)) {
        out["ok"] = false;
        out["code"] = "wallet_restore_quarantined";
        out["walletId"] = wallet_name;
        return diagnosticDump("create_named", out);
    }

    const field::WalletLifecycleDecision lifecycle =
        field::evaluateWalletLifecyclePaths(
            wallet_lifecycle_verified_,
            disposableRootRequested(),
            disposable_root,
            {paths.config, paths.storage});

    if (!lifecycle.allowed) {
        out["ok"] = false;
        out["code"] = lifecycle.code;
        return diagnosticDump("create_named", out);
    }

    // Any entry at the wallet's folder (file, folder or symlink) is an
    // existing destination: refused, never reused or followed.
    if (walletEntryState(
            std::filesystem::path(paths.storage).parent_path())
            != WalletEntryState::Absent) {
        out["ok"] = false;
        out["code"] = "wallet_already_exists";
        out["walletId"] = wallet_name;
        out["storagePath"] = paths.storage;
        return diagnosticDump("create_named", out);
    }

    const auto folder = anchoredWalletFolder(paths, *default_paths);

    if (!folder.has_value() ||
        !field::createDirectoryExclusivelyUnder(
            folder->anchor, folder->target)) {
        out["ok"] = false;
        out["code"] = "wallet_directory_reservation_failed";
        return diagnosticDump("create_named", out);
    }

    if (!writeWalletConfig(
            paths.config,
            sequencer_addr,
            *default_paths)) {
        out["ok"] = false;
        out["code"] = "config_write_failed";
        return diagnosticDump("create_named", out);
    }

    if (!writeRecoveryMarkerFor(
            paths.storage,
            *default_paths)) {
        // The reserved folder and new config stay: discovery reports them,
        // and nothing is removed after a partial creation.
        out["ok"] = false;
        out["code"] =
            "recovery_marker_write_failed";
        return diagnosticDump("create_named", out);
    }

    logos::CallError create_error;

    const std::string mnemonic =
        walletRuntime().lez_core.create_new(
            paths.config,
            paths.storage,
            password,
            true,
            &create_error,
            120000);

    if (!create_error.ok() ||
        mnemonic.empty()) {
        // Preserve all artifacts after an ambiguous creation failure: LEZ
        // Core may have written a vault whose phrase was never shown.
        out["ok"] = false;
        out["code"] = "wallet_create_failed";
        return diagnosticDump("create_named", out);
    }

    wallet_open_ = true;
    current_config_path_ = paths.config;
    refreshZoneBinding();
    current_storage_path_ = paths.storage;

    logos::CallError save_error;

    const int64_t save_result =
        walletRuntime().lez_core.save(
            &save_error);

    if (!save_error.ok() ||
        save_result != kWalletFfiSuccess ||
        !std::filesystem::exists(
            paths.storage)) {
        out["ok"] = false;
        out["code"] = "wallet_save_failed";
        out["walletOpen"] = true;
        out["walletId"] = wallet_name;
        out["configPath"] = paths.config;
        out["storagePath"] = paths.storage;

        // Creation already succeeded. Never discard
        // recovery material just because persistence
        // verification failed afterward.
        out["mnemonic"] = mnemonic;

        return diagnosticDump("create_named", out);
    }

    out["ok"] = true;
    out["state"] = "open";
    out["walletId"] = wallet_name;
    out["mnemonic"] = mnemonic;
    out["configPath"] = paths.config;
    out["storagePath"] = paths.storage;
    out["syncComplete"] = !sync_incomplete_;

    return diagnosticDump("create_named", out);
}

std::string FieldWalletModule::wallet_restore_named(
    const std::string& wallet_name,
    const std::string& mnemonic,
    const std::string& password,
    const std::string& sequencer_addr)
{
    if (auto refused = refuseIfNotOperational("wallet_restore_named"))
        return *refused;

#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
    // Local devnet: one provisioned fixture wallet, Public Send only.
    return devnetRouteDisabled("restore_named");
#endif

    nlohmann::json out;

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return diagnosticDump("restore_named", out);
    }

    // Authorized callers only: no wallet, zone or fee review change while
    // an execution or another review holds the exclusive slot.
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("restore_named");

    invalidateConnectionSession();

    const auto disposable_root =
        configuredDisposableRoot();

    if (!wallet_lifecycle_verified_ &&
        !disposable_root.has_value()) {
        out["ok"] = false;
        out["code"] = "wallet_migration_review_required";
        return diagnosticDump("restore_named", out);
    }

    if (!isSafeWalletName(wallet_name)) {
        out["ok"] = false;
        out["code"] = "invalid_wallet_name";
        return diagnosticDump("restore_named", out);
    }

    if (mnemonic.empty()) {
        out["ok"] = false;
        out["code"] = "mnemonic_required";
        return diagnosticDump("restore_named", out);
    }

    if (password.empty()) {
        out["ok"] = false;
        out["code"] = "password_required";
        return diagnosticDump("restore_named", out);
    }

    // The current LEZ lifecycle API has one live wallet handle and does
    // not expose a close operation. Never overwrite an already-open wallet.
    if (wallet_open_) {
        out["ok"] = false;
        out["code"] = "wallet_already_open";
        return diagnosticDump("restore_named", out);
    }

    logos::CallError ready_error;

    if (!lezDependencyReady(
            walletRuntime(),
            ready_error)) {
        out["ok"] = false;
        out["code"] = "dependency_not_ready";
        return diagnosticDump("restore_named", out);
    }

    if (const auto code =
            externalWalletRefusal(walletRuntime(), wallet_open_)) {
        out["ok"] = false;
        out["code"] = *code;
        if (*code == "wallet_open_elsewhere")
            out["restartRequired"] = true;
        return diagnosticDump("restore_named", out);
    }

    logos::CallError path_error;

    const auto default_paths =
        defaultWalletPaths(
            walletRuntime(),
            path_error);

    if (!path_error.ok()) {
        out["ok"] = false;
        out["code"] = "lez_error";
        return diagnosticDump("restore_named", out);
    }

    if (!default_paths.has_value()) {
        out["ok"] = false;
        out["code"] = "wallet_dir_unavailable";
        return diagnosticDump("restore_named", out);
    }

    const WalletPaths paths =
        namedWalletPaths(
            *default_paths,
            wallet_name);

    const field::WalletLifecycleDecision lifecycle =
        field::evaluateWalletLifecyclePaths(
            wallet_lifecycle_verified_,
            disposableRootRequested(),
            disposable_root,
            {paths.config, paths.storage});

    if (!lifecycle.allowed) {
        out["ok"] = false;
        out["code"] = lifecycle.code;
        return diagnosticDump("restore_named", out);
    }

    // A folder kept from an unfinished restore is never reused or overwritten.
    if (field::restorePendingAt(paths.storage)) {
        out["ok"] = false;
        out["code"] = "wallet_restore_quarantined";
        out["walletId"] = wallet_name;
        return diagnosticDump("restore_named", out);
    }

    if (std::filesystem::exists(paths.config) ||
        std::filesystem::exists(paths.storage) ||
        std::filesystem::exists(std::filesystem::path(paths.storage).parent_path())) {
        out["ok"] = false;
        out["code"] = "wallet_already_exists";
        out["walletId"] = wallet_name;
        out["storagePath"] = paths.storage;
        return diagnosticDump("restore_named", out);
    }

    const auto folder = anchoredWalletFolder(paths, *default_paths);
    if (!folder.has_value()) {
        out["ok"] = false;
        out["code"] = "wallet_dir_unavailable";
        return diagnosticDump("restore_named", out);
    }

    // From here every other entry point is refused until this restore
    // proves its outcome or the process restarts.
    if (!restore_gate_.begin()) {
        out["ok"] = false;
        out["code"] = "restore_in_progress";
        return diagnosticDump("restore_named", out);
    }
    const bool sync_before_restore = sync_incomplete_;
    sync_incomplete_ = true;  // until the restore proves its chain sync

    // The procedure (restore_guard.h) marks the folder before every
    // boundary and never removes anything but its own marker once the save
    // is proven. A failure leaves the folder preserved and marked.
    field::RestoreSteps steps;
    steps.writeConfig = [&]() {
        // Before the handle opens: the restore's block batch is in config.
        return writeWalletConfig(paths.config, sequencer_addr, *default_paths,
                                 /*for_new_restore=*/true);
    };
    steps.createVault = [&]() {
        // restore_storage() operates on an existing wallet handle, so create
        // the destination vault first. Its generated mnemonic is discarded
        // after the supplied recovery phrase replaces the keychain.
        logos::CallError error;
        walletRuntime().lez_core.expectRestoreCreation();
        const std::string generated = walletRuntime().lez_core.create_new(
            paths.config, paths.storage, password, true, &error, 120000);
        return error.ok() && !generated.empty();
    };
    steps.restoreKeys = [&]() {
        // One blocking upstream call: key trees, a full sync from genesis
        // and the storage write.
        constexpr uint32_t kRestoreDepth = 5;
        logos::CallError error;
        const int64_t result = walletRuntime().lez_core.restore_storage(
            mnemonic, kRestoreDepth, &error, field::kRestoreCallTimeoutMs);
        out["ffiCode"] = result;
        if (!error.ok() || result != kWalletFfiSuccess)
            return false;
        out.erase("ffiCode");
        wallet_open_ = true;
        current_config_path_ = paths.config;
        refreshZoneBinding();
        current_storage_path_ = paths.storage;
        return true;
    };
    steps.saveStorage = [&]() {
        logos::CallError error;
        const int64_t result = walletRuntime().lez_core.save(&error);
        return error.ok() && result == kWalletFfiSuccess &&
            syncSavedWalletStorage(walletRuntime(), paths.storage);
    };
    steps.syncChain = [&]() {
        // Match the upstream recovery test: sync the restored wallet against
        // current chain state so balances can recover, and prove it.
        return syncWalletToChainTip(walletRuntime(), field::kPostRestoreSyncTimeoutMs);
    };

    field::RestoreRun run;
    try {
        run = field::runRestoreProcedure(folder->anchor, folder->target, steps);
    } catch (...) {
        run = {field::RestoreOutcome::Unfinished, "wallet_restore_failed"};
    }

    // Publish the final sync state before the gate stops refusing other
    // calls; restore the previous state only where LEZ never ran.
    field::settleRestore(restore_gate_, sync_incomplete_, sync_before_restore, run.outcome);

    switch (run.outcome) {
    case field::RestoreOutcome::NotStarted:
    case field::RestoreOutcome::Interrupted:
        // LEZ was never called: nothing to latch. The folder (if any) is kept
        // unchanged and listed as an interrupted restore for manual handling.
        out["ok"] = false;
        out["code"] = run.code;
        return diagnosticDump("restore_named", out);
    case field::RestoreOutcome::Unfinished:
        out["ok"] = false;
        out["code"] = run.code;
        // Core's restore maps every failure of its genesis-to-tip scan
        // (network and RPC errors included, such as an oversized block-range
        // response) to StorageError; an unparsable phrase is a different
        // code. Name that case without passing on Core's message.
        if (out.contains("ffiCode") && out["ffiCode"].is_number_integer() &&
            out["ffiCode"].get<int64_t>() == kWalletFfiStorageError)
            out["code"] = "wallet_restore_chain_scan_failed";
        out["restartRequired"] = true;
        out["walletId"] = wallet_name;
        return diagnosticDump("restore_named", out);
    case field::RestoreOutcome::Completed:
    case field::RestoreOutcome::CompletedSyncIncomplete:
        break;
    }

    const bool sync_complete = run.outcome == field::RestoreOutcome::Completed;

    out["ok"] = true;
    out["state"] = "open";
    out["walletId"] = wallet_name;
    out["configPath"] = paths.config;
    out["storagePath"] = paths.storage;
    out["syncComplete"] = sync_complete;

    return diagnosticDump("restore_named", out);
}


std::string FieldWalletModule::wallet_create(
    const std::string& password,
    const std::string& sequencer_addr)
{
    if (auto refused = refuseIfNotOperational("wallet_create"))
        return *refused;

#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
    // Local devnet: one provisioned fixture wallet, Public Send only.
    return devnetRouteDisabled("create");
#endif

    nlohmann::json out;

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return diagnosticDump("create", out);
    }

    // Authorized callers only: no wallet, zone or fee review change while
    // an execution or another review holds the exclusive slot.
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("create");

    invalidateConnectionSession();

    const auto disposable_root =
        configuredDisposableRoot();

    if (!wallet_lifecycle_verified_ &&
        !disposable_root.has_value()) {
        out["ok"] = false;
        out["code"] = "wallet_migration_review_required";
        return diagnosticDump("create", out);
    }

    if (wallet_open_) {
        out["ok"] = false;
        out["code"] = "wallet_already_open";
        return diagnosticDump("create", out);
    }

    if (password.empty()) {
        out["ok"] = false;
        out["code"] = "password_required";
        return diagnosticDump("create", out);
    }

    logos::CallError ready_error;

    if (!lezDependencyReady(
            walletRuntime(),
            ready_error)) {
        out["ok"] = false;
        out["code"] = "dependency_not_ready";
        return diagnosticDump("create", out);
    }

    if (const auto code =
            externalWalletRefusal(walletRuntime(), wallet_open_)) {
        out["ok"] = false;
        out["code"] = *code;
        if (*code == "wallet_open_elsewhere")
            out["restartRequired"] = true;
        return diagnosticDump("create", out);
    }

    logos::CallError path_error;

    const auto paths =
        defaultWalletPaths(
            walletRuntime(),
            path_error);

    if (!path_error.ok()) {
        out["ok"] = false;
        out["code"] = "lez_error";
        return diagnosticDump("create", out);
    }

    if (!paths.has_value()) {
        out["ok"] = false;
        out["code"] = "wallet_dir_unavailable";
        return diagnosticDump("create", out);
    }

    const field::WalletLifecycleDecision lifecycle =
        field::evaluateWalletLifecyclePaths(
            wallet_lifecycle_verified_,
            disposableRootRequested(),
            disposable_root,
            {paths->config, paths->storage});

    if (!lifecycle.allowed) {
        out["ok"] = false;
        out["code"] = lifecycle.code;
        return diagnosticDump("create", out);
    }

    // Create only where no part of a wallet exists. A symlink or other
    // unsafe entry is refused as such; a leftover legacy v0.3 config as
    // legacy; anything else as an existing wallet. Nothing is overwritten.
    const auto shared_state = sharedWalletState(*paths);
    if (shared_state != "absent") {
        out["ok"] = false;
        out["code"] =
            shared_state == "error"
                ? "wallet_storage_unsafe"
                : walletEntryState(paths->config) == WalletEntryState::Regular &&
                  walletConfigIsLegacyV03(paths->config)
                    ? "legacy_wallet_unsupported"
                    : "wallet_already_exists";
        out["storagePath"] = paths->storage;
        out["configPath"] = paths->config;
        return diagnosticDump("create", out);
    }

    if (!writeWalletConfig(
            paths->config,
            sequencer_addr,
            *paths)) {
        out["ok"] = false;
        out["code"] = "config_write_failed";
        return diagnosticDump("create", out);
    }

    if (!writeRecoveryMarkerFor(
            paths->storage,
            *paths)) {
        // The new config stays (discovery reports "incomplete").
        out["ok"] = false;
        out["code"] =
            "recovery_marker_write_failed";
        return diagnosticDump("create", out);
    }

    logos::CallError create_error;

    const std::string mnemonic =
        walletRuntime().lez_core.create_new(
            paths->config,
            paths->storage,
            password,
            true,
            &create_error,
            120000);

    if (!create_error.ok() ||
        mnemonic.empty()) {
        // Preserve all artifacts after an ambiguous creation failure.
        out["ok"] = false;
        out["code"] = "wallet_create_failed";
        return diagnosticDump("create", out);
    }

    wallet_open_ = true;
    current_config_path_ = paths->config;
    refreshZoneBinding();
    current_storage_path_ = paths->storage;

    logos::CallError save_error;

    const int64_t save_result =
        walletRuntime().lez_core.save(
            &save_error);

    if (!save_error.ok() ||
        save_result != kWalletFfiSuccess ||
        !std::filesystem::exists(
            paths->storage)) {
        out["ok"] = false;
        out["code"] = "wallet_save_failed";
        out["walletOpen"] = true;

        // Creation already happened. Never discard the recovery material.
        out["mnemonic"] = mnemonic;

        return diagnosticDump("create", out);
    }

    out["ok"] = true;
    out["state"] = "open";
    out["mnemonic"] = mnemonic;
    out["configPath"] = paths->config;
    out["storagePath"] = paths->storage;
    out["syncComplete"] = !sync_incomplete_;

    return diagnosticDump("create", out);
}

std::string FieldWalletModule::wallet_confirm_recovery_backup(
    const std::string& storage_path)
{
    if (auto refused = refuseIfNotOperational("wallet_confirm_recovery_backup"))
        return *refused;

    nlohmann::json out;

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return diagnosticDump("recovery_backup", out);
    }

    logos::CallError path_error;
    const auto paths = defaultWalletPaths(walletRuntime(), path_error);
    if (!path_error.ok()) {
        out["ok"] = false;
        out["code"] = "lez_error";
        return diagnosticDump("recovery_backup", out);
    }
    if (!paths.has_value()) {
        out["ok"] = false;
        out["code"] = "wallet_dir_unavailable";
        return diagnosticDump("recovery_backup", out);
    }

    const auto managed = listManagedWallets(*paths);
    if (!managed.has_value()) {
        out["ok"] = false;
        out["code"] = "wallet_directory_read_failed";
        return diagnosticDump("recovery_backup", out);
    }
    std::vector<std::string> managed_storages;
    for (const ManagedWallet& wallet : *managed)
        managed_storages.push_back(wallet.paths.storage);

    // Always a named wallet: the live one right after creation, or one the
    // user picked after a restart. Never redirected to the default wallet.
    const field::RecoveryConfirmTarget target =
        field::resolveRecoveryConfirmTarget(
            storage_path, wallet_open_, current_storage_path_, managed_storages);
    if (!target.code.empty()) {
        out["ok"] = false;
        out["code"] = target.code;
        return diagnosticDump("recovery_backup", out);
    }

    const field::WalletLifecycleDecision lifecycle =
        field::evaluateWalletLifecyclePaths(
            wallet_lifecycle_verified_,
            disposableRootRequested(),
            configuredDisposableRoot(),
            {target.storage});
    if (!lifecycle.allowed) {
        out["ok"] = false;
        out["code"] = lifecycle.code;
        return diagnosticDump("recovery_backup", out);
    }

    if (!std::filesystem::exists(target.storage)) {
        out["ok"] = false;
        out["code"] = "wallet_not_found";
        return diagnosticDump("recovery_backup", out);
    }

    bool removed = false;
    const auto anchored = anchoredWalletPath(target.storage, *paths);
    if (!anchored.has_value() ||
        !field::clearRecoveryMarker(anchored->anchor, anchored->target.string(), removed)) {
        out["ok"] = false;
        out["code"] = "recovery_marker_remove_failed";
        out["storagePath"] = target.storage;
        return diagnosticDump("recovery_backup", out);
    }

    out["ok"] = true;
    out["cleared"] = removed;
    out["storagePath"] = target.storage;
    return diagnosticDump("recovery_backup", out);
}

std::string FieldWalletModule::wallet_open(
    const std::string& config_path,
    const std::string& storage_path,
    const std::string& password)
{
    if (auto refused = refuseIfNotOperational("wallet_open"))
        return *refused;

    nlohmann::json out;

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return diagnosticDump("open", out);
    }

    // Authorized callers only: no wallet, zone or fee review change while
    // an execution or another review holds the exclusive slot.
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("open");

    invalidateConnectionSession();

    const auto disposable_root =
        configuredDisposableRoot();

    if (!wallet_lifecycle_verified_ &&
        !disposable_root.has_value()) {
        out["ok"] = false;
        out["code"] = "wallet_migration_review_required";
        return diagnosticDump("open", out);
    }

    if (wallet_open_) {
        if (config_path == current_config_path_ &&
            storage_path == current_storage_path_) {
            out["ok"] = true;
            out["state"] = "open";
            out["configPath"] = current_config_path_;
            out["storagePath"] = current_storage_path_;
            // Authoritative, also while a nested call arrives during the
            // sync retry of the first open.
            out["syncComplete"] = !sync_incomplete_;
            return diagnosticDump("open", out);
        }

        out["ok"] = false;
        out["code"] = "wallet_open_requires_restart";
        out["restartRequired"] = true;
        out["configPath"] = current_config_path_;
        out["storagePath"] = current_storage_path_;
        return diagnosticDump("open", out);
    }

    if (config_path.empty() ||
        storage_path.empty()) {
        out["ok"] = false;
        out["code"] = "wallet_paths_required";
        return diagnosticDump("open", out);
    }

    if (!walletRuntime().lez_core.ownedPaths(config_path, storage_path)) {
        out["ok"] = false;
        out["code"] = "wallet_relocation_required";
        return diagnosticDump("open", out);
    }

    const field::WalletLifecycleDecision lifecycle =
        field::evaluateWalletLifecyclePaths(
            wallet_lifecycle_verified_,
            disposableRootRequested(),
            disposable_root,
            {config_path, storage_path});

    if (!lifecycle.allowed) {
        out["ok"] = false;
        out["code"] = lifecycle.code;
        return diagnosticDump("open", out);
    }

    // Local devnet: no wallet path reaches LEZ Core unless the owner-only
    // root, both files, the loopback config and the observed chain agree.
#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
    if (const char* refused = devnetPreflight(walletRuntime(), config_path, storage_path, false)) {
        out["ok"] = false;
        out["code"] = refused;
        return diagnosticDump("open", out);
    }
#endif

    if (!std::filesystem::exists(
            config_path)) {
        out["ok"] = false;
        out["code"] = "config_not_found";
        return diagnosticDump("open", out);
    }

    if (!std::filesystem::exists(
            storage_path)) {
        out["ok"] = false;
        out["code"] = "storage_not_found";
        return diagnosticDump("open", out);
    }

    if (walletConfigIsLegacyV03(config_path)) {
        out["ok"] = false;
        out["code"] = "legacy_wallet_unsupported";
        return diagnosticDump("open", out);
    }

    if (field::recoveryBackupPendingAt(
            storage_path)) {
        out["ok"] = false;
        out["code"] =
            "recovery_backup_pending";
        return diagnosticDump("open", out);
    }

    if (field::restorePendingAt(storage_path)) {
        out["ok"] = false;
        out["code"] = "wallet_restore_quarantined";
        return diagnosticDump("open", out);
    }

    logos::CallError ready_error;

    if (!lezDependencyReady(
            walletRuntime(),
            ready_error)) {
        out["ok"] = false;
        out["code"] = "dependency_not_ready";
        return diagnosticDump("open", out);
    }

    if (const auto code =
            externalWalletRefusal(walletRuntime(), wallet_open_)) {
        out["ok"] = false;
        out["code"] = *code;
        if (*code == "wallet_open_elsewhere")
            out["restartRequired"] = true;
        return diagnosticDump("open", out);
    }

    logos::CallError open_error;

    const int64_t result =
        walletRuntime().lez_core.open(
            config_path,
            storage_path,
            password,
            true,
            &open_error);

    if (!open_error.ok() ||
        result != kWalletFfiSuccess) {
        out["ok"] = false;
        out["code"] = "wallet_open_failed";
        out["ffiCode"] = result;
        return diagnosticDump("open", out);
    }

    // Publish the conservative sync state before the wallet is visible as
    // open: Logos can dispatch nested inbound calls while the outbound retry
    // below waits on LEZ, and none may prepare a transaction meanwhile.
    sync_incomplete_ = field::syncIncompleteAt(storage_path);
    wallet_open_ = true;
    current_config_path_ = config_path;
    refreshZoneBinding();
    current_storage_path_ = storage_path;

    // A restored wallet whose chain sync was not proven retries it here, and
    // stays unable to prepare transactions until a sync succeeds and is saved.
    if (sync_incomplete_)
        sync_incomplete_ = !retryIncompleteSync(storage_path);
    out["syncComplete"] = !sync_incomplete_;

    out["ok"] = true;
    out["state"] = "open";
    out["configPath"] = config_path;
    out["storagePath"] = storage_path;

    return diagnosticDump("open", out);
}

bool FieldWalletModule::retryIncompleteSync(const std::string& storage_path)
{
    logos::CallError path_error;
    const auto defaults = defaultWalletPaths(walletRuntime(), path_error);
    const auto marker = anchoredWalletPath(
        field::syncIncompleteMarkerPath(storage_path).string(), defaults);
    if (!path_error.ok() || !marker.has_value())
        return false;
    if (!syncWalletToChainTip(walletRuntime(), field::kPostRestoreSyncTimeoutMs))
        return false;
    logos::CallError save_error;
    const int64_t saved = walletRuntime().lez_core.save(&save_error);
    if (!save_error.ok() || saved != kWalletFfiSuccess ||
        !syncSavedWalletStorage(walletRuntime(), storage_path))
        return false;
    bool removed = false;
    return field::removeRegularFileUnder(marker->anchor, marker->target, removed);
}

std::string FieldWalletModule::wallet_switch(
    const std::string& config_path,
    const std::string& storage_path,
    const std::string& password)
{
    if (auto refused = refuseIfNotOperational("wallet_switch"))
        return *refused;

#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
    // Local devnet: one provisioned fixture wallet, Public Send only.
    return devnetRouteDisabled("switch");
#endif

    nlohmann::json out;

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return diagnosticDump("switch", out);
    }

    // Authorized callers only: no wallet, zone or fee review change while
    // an execution or another review holds the exclusive slot.
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("switch");

    invalidateConnectionSession();

    const auto disposable_root =
        configuredDisposableRoot();

    if (!wallet_lifecycle_verified_ &&
        !disposable_root.has_value()) {
        out["ok"] = false;
        out["code"] = "wallet_migration_review_required";
        return diagnosticDump("switch", out);
    }

    if (config_path.empty() ||
        storage_path.empty()) {
        out["ok"] = false;
        out["code"] = "wallet_paths_required";
        return diagnosticDump("switch", out);
    }

    if (!walletRuntime().lez_core.ownedPaths(config_path, storage_path)) {
        out["ok"] = false;
        out["code"] = "wallet_relocation_required";
        return diagnosticDump("switch", out);
    }

    const field::WalletLifecycleDecision lifecycle =
        field::evaluateWalletLifecyclePaths(
            wallet_lifecycle_verified_,
            disposableRootRequested(),
            disposable_root,
            {config_path, storage_path});

    if (!lifecycle.allowed) {
        out["ok"] = false;
        out["code"] = lifecycle.code;
        return diagnosticDump("switch", out);
    }

    if (!std::filesystem::exists(config_path)) {
        out["ok"] = false;
        out["code"] = "config_not_found";
        return diagnosticDump("switch", out);
    }

    if (!std::filesystem::exists(storage_path)) {
        out["ok"] = false;
        out["code"] = "storage_not_found";
        return diagnosticDump("switch", out);
    }

    if (walletConfigIsLegacyV03(config_path)) {
        out["ok"] = false;
        out["code"] = "legacy_wallet_unsupported";
        return diagnosticDump("switch", out);
    }

    // Same rule as open: a wallet whose backup is unconfirmed stays closed.
    if (field::recoveryBackupPendingAt(storage_path)) {
        out["ok"] = false;
        out["code"] = "recovery_backup_pending";
        return diagnosticDump("switch", out);
    }

    if (field::restorePendingAt(storage_path)) {
        out["ok"] = false;
        out["code"] = "wallet_restore_quarantined";
        return diagnosticDump("switch", out);
    }

    logos::CallError ready_error;

    if (!lezDependencyReady(
            walletRuntime(),
            ready_error)) {
        out["ok"] = false;
        out["code"] = "dependency_not_ready";
        return diagnosticDump("switch", out);
    }

    if (const auto code =
            externalWalletRefusal(walletRuntime(), wallet_open_)) {
        out["ok"] = false;
        out["code"] = *code;
        if (*code == "wallet_open_elsewhere")
            out["restartRequired"] = true;
        return diagnosticDump("switch", out);
    }

    if (wallet_open_ &&
        config_path == current_config_path_ &&
        storage_path == current_storage_path_) {
        out["ok"] = true;
        out["state"] = "open";
        out["configPath"] = current_config_path_;
        out["storagePath"] = current_storage_path_;
        out["syncComplete"] = !sync_incomplete_;
        return diagnosticDump("switch", out);
    }

    // LEZ exposes one live wallet handle per module instance. Never
    // pretend it was closed by clearing only Field's bookkeeping.
    if (wallet_open_) {
        out["ok"] = false;
        out["code"] = "wallet_switch_requires_restart";
        out["restartRequired"] = true;
        out["configPath"] = current_config_path_;
        out["storagePath"] = current_storage_path_;
        return diagnosticDump("switch", out);
    }

    logos::CallError open_error;

    const int64_t open_result =
        walletRuntime().lez_core.open(
            config_path,
            storage_path,
            password,
            true,
            &open_error);

    if (!open_error.ok() ||
        open_result != kWalletFfiSuccess) {
        out["ok"] = false;
        out["code"] = "wallet_switch_open_failed";
        return diagnosticDump("switch", out);
    }

    // Publish the conservative sync state before the wallet is visible as
    // open: Logos can dispatch nested inbound calls while the outbound retry
    // below waits on LEZ, and none may prepare a transaction meanwhile.
    sync_incomplete_ = field::syncIncompleteAt(storage_path);
    wallet_open_ = true;
    current_config_path_ = config_path;
    refreshZoneBinding();
    current_storage_path_ = storage_path;

    // Same rule as open: an unproven chain sync is retried, and blocks
    // transaction preparation until it succeeds.
    if (sync_incomplete_)
        sync_incomplete_ = !retryIncompleteSync(storage_path);
    out["syncComplete"] = !sync_incomplete_;

    out["ok"] = true;
    out["state"] = "open";
    out["configPath"] = config_path;
    out["storagePath"] = storage_path;

    return diagnosticDump("switch", out);
}

std::string FieldWalletModule::wallet_list_accounts()
{
    if (auto refused = refuseIfNotOperational("wallet_list_accounts"))
        return *refused;

    const auto account_read = account_persistence_.read();
    if (!account_read.verified)
        return accountPersistenceRefusal("list_accounts", account_read.status);

    nlohmann::json out;

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return diagnosticDump("list_accounts", out);
    }

    if (!wallet_open_) {
        out["ok"] = false;
        out["code"] = "wallet_not_open";
        return diagnosticDump("list_accounts", out);
    }

    logos::CallError error;

    const auto owned_accounts =
        loadOwnedAccounts(
            walletRuntime(),
            error,
            keycard_account_id_);

    if (!error.ok()) {
        out["ok"] = false;
        out["code"] = "lez_error";
        return diagnosticDump("list_accounts", out);
    }

    if (!owned_accounts.has_value()) {
        out["ok"] = false;
        out["code"] = "lez_result_invalid";
        return diagnosticDump("list_accounts", out);
    }

    nlohmann::json accounts =
        nlohmann::json::array();

    for (const auto& account :
         *owned_accounts) {
        accounts.push_back({
            {"accountId",
             account.account_id},
            {"accountKind",
             field::accountKindName(
                 account.account_kind)},
        });
    }

    out["ok"] = true;
    out["accounts"] =
        std::move(accounts);

    out["syncComplete"] = !sync_incomplete_;
    return diagnosticDump("list_accounts", out);
}

// Set only for the duration of one wallet_auto_sync call on its own thread:
// wallet_sync then runs bounded and keeps verified partial progress.
namespace {
struct SyncMode {
    int timeout_ms = 15 * 60 * 1000;   // manual Refresh
    bool bounded = false;
};
thread_local SyncMode t_sync_mode;
} // namespace

std::string FieldWalletModule::wallet_auto_sync(
    const std::string& expected_storage_path)
{
    if (auto refused = refuseIfNotOperational("wallet_auto_sync"))
        return *refused;
    // Background: bounded so it never holds the wallet for long; verified
    // partial progress is saved and the next call continues from it.
    struct Bounded {
        Bounded() { t_sync_mode = SyncMode{30 * 1000, true}; }
        ~Bounded() { t_sync_mode = SyncMode{}; }
    } bounded;
    return wallet_sync(expected_storage_path);
}

std::string FieldWalletModule::wallet_sync(
    const std::string& expected_storage_path)
{
    if (auto refused = refuseIfNotOperational("wallet_sync"))
        return *refused;

    auto fail = [](const char* code) {
        return diagnosticDump("sync_wallet",
            nlohmann::json{{"ok", false}, {"code", code}});
    };

    if (!field::isTrustedApprovalCaller(logos::currentCaller()))
        return fail("approval_not_authorized");

    // Synchronization changes persistent wallet state. Serialize it against
    // transaction execution, fee review and wallet mutations.
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("sync_wallet");

    if (!wallet_open_ || current_storage_path_.empty())
        return fail("wallet_not_open");

    if (expected_storage_path != current_storage_path_)
        return fail("wallet_context_changed");

    if (sync_incomplete_)
        return fail("wallet_sync_incomplete");

    const auto account_read = account_persistence_.read();
    if (!account_read.verified)
        return accountPersistenceRefusal("sync_wallet", account_read.status);

    logos::CallError ready_error;
    if (!lezDependencyReady(walletRuntime(), ready_error))
        return fail("dependency_not_ready");

    const SyncMode mode = t_sync_mode;
    const std::string wallet = current_storage_path_;
    const std::string zone = verified_zone_id_;
    const auto nowMs = [] {
        return static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());
    };
    const auto freshness = [&] {
        return field::syncFreshnessJson(sync_freshness_.read(wallet, zone), nowMs());
    };
    // A failed attempt is recorded next to, never over, the last good sync.
    auto failed = [&](const char* code) {
        sync_freshness_.recordFailure(wallet, zone, nowMs(), code);
        return diagnosticDump("sync_wallet", nlohmann::json{
            {"ok", false}, {"code", code}, {"privateSync", freshness()}});
    };

    SyncProgress progress;
    const auto scanProgress = [&] {
        return nlohmann::json{{"startBlock", progress.start},
            {"scannedBlock", progress.reached}, {"targetBlock", progress.tip}};
    };
    try {
        // Incremental synchronization only; never restore or rescan keys.
        const bool at_tip = syncWalletToChainTipInBatches(walletRuntime(), mode.timeout_ms, &progress, mode.bounded);
        if (!at_tip && !(mode.bounded && progress.start >= 0 && progress.reached > progress.start))
            return failed("chain_sync_failed");

        // Verified progress, at the tip or (bounded) short of it, is saved.
        logos::CallError save_error;
        const int64_t saved = mode.bounded
            ? walletRuntime().lez_core.save(&save_error, 60000)
            : walletRuntime().lez_core.save(&save_error);
        if (!save_error.ok() || saved != kWalletFfiSuccess ||
            !syncSavedWalletStorage(walletRuntime(), wallet))
            return failed("sync_persistence_unverified");

        if (!at_tip) {
            // Not a success: the last synced time does not move.
            return diagnosticDump("sync_wallet", nlohmann::json{
                {"ok", true}, {"syncComplete", false}, {"code", "sync_partial"},
                {"privateSync", freshness()}, {"scanProgress", scanProgress()}});
        }

        // Only a sync proven at the tip and durably saved is a success.
        sync_freshness_.recordSuccess(wallet, zone, nowMs(), progress.reached);
    } catch (...) {
        return failed("wallet_sync_failed");
    }

    return diagnosticDump("sync_wallet",
        nlohmann::json{{"ok", true}, {"syncComplete", true}, {"privateSync", freshness()},
            {"scanProgress", scanProgress()}});
}

std::string FieldWalletModule::wallet_get_balance(
    const std::string& account_id)
{
    if (auto refused = refuseIfNotOperational("wallet_get_balance"))
        return *refused;

    const auto account_read = account_persistence_.read();
    if (!account_read.verified)
        return accountPersistenceRefusal("get_balance", account_read.status);

    nlohmann::json out;

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return diagnosticDump("get_balance", out);
    }

    if (!wallet_open_) {
        out["ok"] = false;
        out["code"] = "wallet_not_open";
        return diagnosticDump("get_balance", out);
    }

    if (!field::isAccountIdHex(account_id)) {
        out["ok"] = false;
        out["code"] = "invalid_account_id";
        return diagnosticDump("get_balance", out);
    }

    logos::CallError error;

    const auto owned_accounts =
        loadOwnedAccounts(
            walletRuntime(),
            error,
            keycard_account_id_);

    if (!error.ok()) {
        out["ok"] = false;
        out["code"] = "lez_error";
        return diagnosticDump("get_balance", out);
    }

    if (!owned_accounts.has_value()) {
        out["ok"] = false;
        out["code"] = "lez_result_invalid";
        return diagnosticDump("get_balance", out);
    }

    const auto account =
        field::findOwnedAccount(
            *owned_accounts,
            account_id);

    if (!account.has_value()) {
        out["ok"] = false;
        out["code"] = "account_not_owned";
        return diagnosticDump("get_balance", out);
    }

    const bool is_public =
        account->account_kind ==
        field::AccountKind::Public;

    const std::string balance =
        walletRuntime().lez_core.get_balance(
            account_id,
            is_public,
            &error);

    if (!error.ok() || balance.empty()) {
        out["ok"] = false;
        out["code"] = "lez_error";
        return diagnosticDump("get_balance", out);
    }

    out["ok"] = true;
    out["accountId"] = account_id;
    out["accountKind"] =
        field::accountKindName(
            account->account_kind);
    out["balance"] = balance;

    out["syncComplete"] = !sync_incomplete_;
    return diagnosticDump("get_balance", out);
}

// Receive details for one owned public account: existence, balance and the
// verified initial public key, read only (receive_details.h). Nothing is
// signed, stored or sent. Reported only for the verified zone and wallet that
// held both before and after the reads; absence is never reported because
// LEZ Core 0.8.1 cannot prove it.
// The initial public key another wallet or a bridge deposit names to make
// the first credit to this account (LEZ v0.4.1 admission evidence). Read
// only: nothing is signed, stored or sent. LEZ Core returns the 32-byte
// commitment; the key type is recovered by deriving this account's id from
// it (public_initial_key.h), and anything that does not derive the id is
// refused rather than shown.
std::string FieldWalletModule::wallet_get_public_account_initial_key(
    const std::string& account_id)
{
    if (auto refused = refuseIfNotOperational("wallet_get_public_account_initial_key"))
        return *refused;

    const auto account_read = account_persistence_.read();
    if (!account_read.verified)
        return accountPersistenceRefusal("get_public_account_initial_key", account_read.status);

    nlohmann::json out;

    if (!field::isTrustedApprovalCaller(logos::currentCaller())) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return diagnosticDump("get_public_account_initial_key", out);
    }

    if (!wallet_open_) {
        out["ok"] = false;
        out["code"] = "wallet_not_open";
        return diagnosticDump("get_public_account_initial_key", out);
    }

    if (!field::isAccountIdHex(account_id)) {
        out["ok"] = false;
        out["code"] = "invalid_account_id";
        return diagnosticDump("get_public_account_initial_key", out);
    }

    logos::CallError error;
    const auto owned_accounts =
        loadOwnedAccounts(walletRuntime(), error, keycard_account_id_);

    if (!error.ok()) {
        out["ok"] = false;
        out["code"] = "lez_error";
        return diagnosticDump("get_public_account_initial_key", out);
    }

    if (!owned_accounts.has_value()) {
        out["ok"] = false;
        out["code"] = "lez_result_invalid";
        return diagnosticDump("get_public_account_initial_key", out);
    }

    const auto account = field::findOwnedAccount(*owned_accounts, account_id);
    if (!account.has_value()) {
        out["ok"] = false;
        out["code"] = "account_not_owned";
        return diagnosticDump("get_public_account_initial_key", out);
    }

    // Private accounts have no initial public key.
    if (account->account_kind != field::AccountKind::Public) {
        out["ok"] = false;
        out["code"] = "account_not_public";
        return diagnosticDump("get_public_account_initial_key", out);
    }

    std::string lower_id = account_id;
    for (char& c : lower_id) {
        if (c >= 'A' && c <= 'F')
            c = static_cast<char>(c - 'A' + 'a');
    }

    const std::string commitment =
        walletRuntime().lez_core.get_public_account_initial_key(lower_id, &error);

    if (!error.ok() || commitment.empty()) {
        out["ok"] = false;
        out["code"] = "initial_key_unavailable";
        return diagnosticDump("get_public_account_initial_key", out);
    }

    const auto key = field::canonicalInitialKey(commitment, lower_id);
    if (!key.has_value()) {
        out["ok"] = false;
        out["code"] = "initial_key_unverified";
        return diagnosticDump("get_public_account_initial_key", out);
    }

    out["ok"] = true;
    out["accountId"] = lower_id;
    out["initialKey"] = key->text;
    out["keyType"] = key->key_type;
    return diagnosticDump("get_public_account_initial_key", out);
}

// Read-only public receive-key export. Only the wallet UI can retrieve a
// complete pair for its own selected private account, not connected apps.
std::string FieldWalletModule::wallet_get_private_account_receive_keys(
    const std::string& account_id)
{
    if (auto refused = refuseIfNotOperational("wallet_get_private_account_receive_keys"))
        return *refused;

    auto refuse = [](const char* code) {
        return diagnosticDump("get_private_account_receive_keys",
            nlohmann::json{{"ok", false}, {"code", code}});
    };
    const auto account_read = account_persistence_.read();
    if (!account_read.verified)
        return accountPersistenceRefusal("get_private_account_receive_keys", account_read.status);
    if (!field::isTrustedApprovalCaller(logos::currentCaller()))
        return refuse("approval_not_authorized");
    if (!field::kPrivateInboxAvailable || !privateReceiptRuntimeReady())
        return refuse("route_disabled_in_release");
    if (!wallet_open_)
        return refuse("wallet_not_open");
    if (!field::isAccountIdHex(account_id))
        return refuse("invalid_account_id");

    std::string id=account_id;
    for (char& c : id) if (c>='A' && c<='F') c=static_cast<char>(c-'A'+'a');
    const std::string scope=activeWalletScope();
    const std::string zone=providerGrantZone();
    if (zone.empty() || scope.empty())
        return refuse("zone_unverified");
    logos::CallError error;
    const auto owned=loadOwnedAccounts(walletRuntime(), error, keycard_account_id_);
    if (!error.ok() || !owned)
        return refuse("account_inventory_unavailable");
    const auto account=field::findOwnedAccount(*owned,id);
    if (!account)
        return refuse("account_not_owned");
    if (account->account_kind!=field::AccountKind::Private)
        return refuse("account_not_private");
    const auto raw=walletRuntime().lez_core.get_private_account_receive_keys(id,&error);
    if (!error.ok())
        return refuse("receive_keys_unavailable");
    const auto keys=field::privateRecipientKeysFromCoreJson(raw);
    if (!keys)
        return refuse("receive_keys_invalid");
    if (!wallet_open_ || activeWalletScope()!=scope || providerGrantZone()!=zone)
        return refuse("wallet_context_changed");

    // Successful output is sent only to the trusted caller. No logging or
    // persistence of this linkable pair of public keys.
    return nlohmann::json{{"ok", true}, {"accountId", id}, {"zoneId", zone},
        {"shareText", field::privateRecipientKeysToShareText(*keys)}}.dump();
}

static std::string privateReceiptRefusal(const char* code)
{
    return nlohmann::json{{"ok",false},{"code",code}}.dump();
}

bool FieldWalletModule::privateReceiptRuntimeReady()
{
#if defined(FIELD_GENERIC_PACKAGED_QUOTE)
    if(!wallet_open_||activeWalletScope().empty()||providerGrantZone().empty()||
       !walletRuntime().lez_core.hasWalletLock()||!field::generic_approval::packagedFieldHelper("field-read-receipt"))
        return false;
    logos::CallError error;
    const auto endpoint=walletRuntime().lez_core.get_sequencer_addr(&error);
    return error.ok()&&field::activityRuntimePin(providerGrantZone(),endpoint).has_value();
#else
    return false;
#endif
}

bool FieldWalletModule::privateReceiptContext(const std::string& account_id,const std::string& payer_id)
{
    if(!privateReceiptRuntimeReady()||
        sync_incomplete_||!walletRuntime().lez_core.hasWalletLock()||
        !account_persistence_.read().verified||!field::detail::inboxHex(account_id,64))
        return false;
    logos::CallError error;
    auto accounts=loadOwnedAccounts(walletRuntime(),error,keycard_account_id_);
    if(!error.ok()||!accounts)return false;
    const auto owned=field::findOwnedAccount(*accounts,account_id);
    if(!owned||owned->account_kind!=field::AccountKind::Private)return false;
    if(!payer_id.empty()){
        if(!field::detail::inboxHex(payer_id,64)||payer_id==keycard_account_id_)return false;
        auto payer=field::findOwnedAccount(*accounts,payer_id);
        if(!payer||payer->account_kind!=field::AccountKind::Public)return false;
        auto snapshot=walletRuntime().lez_core.get_account_public(payer_id,&error);
        if(!error.ok()||!field::isLezPublicAccountJson(snapshot))return false;
    }
    const auto endpoint=walletRuntime().lez_core.get_sequencer_addr(&error);
    return error.ok()&&field::activityRuntimePin(providerGrantZone(),endpoint).has_value();
}

std::optional<field::NativePendingCredit> FieldWalletModule::findPrivateCredit(
    const std::string& account_id,uint64_t position)
{
    const auto pending=walletRuntime().lez_core.pendingPrivateCredits();
    if(!pending.ok())return std::nullopt;
    const auto found=std::find_if(pending.value.begin(),pending.value.end(),[&](const auto& q){
        return q.position==position&&q.recipient==account_id;
    });
    return found==pending.value.end()||(found->token()&&!walletRuntime().lez_core.tokenReceiptRuntimeAvailable())
        ?std::nullopt:std::optional(*found);
}

std::string FieldWalletModule::wallet_list_private_inbox(const std::string& account_id)
{
    if (auto refused = refuseIfNotOperational("wallet_list_private_inbox"))return *refused;
    if(!field::isTrustedApprovalCaller(logos::currentCaller()))return privateReceiptRefusal("approval_not_authorized");
    field::ExclusiveOperation exclusive(transaction_state_);
    if(!exclusive.acquired())return operationInProgressRefusal("wallet_list_private_inbox");
    if(!privateReceiptContext(account_id))return privateReceiptRefusal("private_receipt_context_unverified");
    const auto scope=activeWalletScope(),zone=providerGrantZone();
    auto journal=field::readPrivateReceiptJournal(scope);
    if(!journal)return privateReceiptRefusal("receipt_journal_unverified");
    const auto listing=walletRuntime().lez_core.pendingPrivateCredits();
    if(scope!=activeWalletScope()||zone!=providerGrantZone())return privateReceiptRefusal("wallet_changed");
    nlohmann::json messages=nlohmann::json::array();
    // Reconcile at most one outstanding claim when the selected account's
    // already-saved sync no longer lists its position. This is read-only chain
    // evidence plus a durable journal update; never initiate another claim.
    if(listing.ok()) for(auto& item:*journal) {
        if(item["zone"]!=zone||item["receivingAccount"]!=account_id||
           (item["status"]!="submitted"&&item["status"]!="indeterminate")||
           item["txHash"].get<std::string>().empty())continue;
        const auto pos=field::detail::canonicalPosition(item["position"]);
        if(!pos||std::any_of(listing.value.begin(),listing.value.end(),
                [&](const auto& c){return c.position==*pos;}))continue;
        (void)reconcilePrivateReceiptRecord(*journal,item,scope,zone,account_id,*pos,false,true);
        break;
    }
    // Durable attempts remain visible even when a position is no longer listed.
    for(const auto& item:*journal){
        if(item["zone"]!=zone||item["receivingAccount"]!=account_id)continue;
        auto shown=item;
        shown.erase("zone");
        shown.erase("executionReceipt"); // Full evidence belongs to scoped Activity only.
        if(item.contains("tokenTerms")){
            shown["creditKind"]="token";shown["tokenDefinition"]=item["tokenTerms"]["definition"];
            shown["tokenProgram"]=item["tokenTerms"]["program"];
            shown["publicationCommitment"]=item["tokenTerms"]["publicationCommitment"];
            shown.erase("tokenTerms");shown.erase("gasLimit");
        }else shown["creditKind"]=field::nativeCreditKind(item["fromAccount"].get<std::string>());
        messages.push_back(std::move(shown));
    }
    if(listing.ok())for(const auto& credit:listing.value) {
        if(credit.recipient!=account_id||field::receiptAttemptExists(*journal,zone,credit)||
            (credit.token()&&!walletRuntime().lez_core.tokenReceiptRuntimeAvailable()))continue;
        messages.push_back({{"position",std::to_string(credit.position)},{"receivingAccount",account_id},
            {"fromAccount",credit.sender},{"amountBaseUnits",credit.amount},{"status","pending"},
            {"creditKind",credit.token()?"token":field::nativeCreditKind(credit.sender)}});
        if(credit.token()){messages.back()["tokenDefinition"]=credit.definition;messages.back()["tokenProgram"]=credit.program;
            messages.back()["publicationCommitment"]=credit.publication_commitment;}
    }
    return nlohmann::json{{"ok",true},{"accountId",account_id},
        {"messages",std::move(messages)},{"listingAvailable",listing.ok()},
        {"code",listing.ok()?"":"pending_list_unavailable"}}.dump();
}

std::string FieldWalletModule::wallet_review_private_receipt(const std::string& account_id,
    const std::string& position_decimal,const std::string& payer_id,const std::string& buffer_percent)
{
    if (auto refused = refuseIfNotOperational("wallet_review_private_receipt"))return *refused;
    // A receipt screen may retry only a correlated, proved not-sent review
    // with no durable barrier. Other failures require an exclusive Inbox
    // refresh/check; this is not a transaction execution result.
    auto refusedReview=[&](const std::string& code,bool not_sent=false){
        return nlohmann::json{{"ok",false},{"code",code},{"accountId",account_id},
            {"position",position_decimal},{"payerId",payer_id},
            {"reviewOutcome",not_sent?"not_sent":"indeterminate"}}.dump();
    };
    if(!field::isTrustedApprovalCaller(logos::currentCaller()))return refusedReview("approval_not_authorized");
    field::ExclusiveOperation exclusive(transaction_state_);
    if(!exclusive.acquired())return operationInProgressRefusal("wallet_review_private_receipt");
    private_receipt_approval_.reset();
    const auto buffer=field::detail::canonicalPosition(buffer_percent);
    if(!buffer||*buffer>1000)return refusedReview("fee_buffer_invalid");
    if(payer_id.empty()||!privateReceiptContext(account_id,payer_id))return refusedReview("private_receipt_context_unverified");
    if(transaction_state_.executionUnsafe())return refusedReview("request_quarantined");
    if(auto refused=field::configuredSubmissionRefusal(field::kTransactionSubmissionEnabled,
        testnetSubmissionEnvironment(walletRuntime(),wallet_open_,current_config_path_,current_storage_path_,verified_zone_id_)))
        return refusedReview(refused);
    if(!privateStateSynced())return refusedReview("private_sync_stale");
    const auto position=field::detail::canonicalPosition(position_decimal);
    if(!position)return refusedReview("invalid_position");
    const auto scope=activeWalletScope(),zone=providerGrantZone();
    auto journal=field::readPrivateReceiptJournal(scope);
    if(!journal||field::receiptRecord(*journal,zone,*position)!=journal->end())
        return refusedReview("receipt_attempt_already_recorded");
    const auto credit=findPrivateCredit(account_id,*position);
    if(!credit)return refusedReview("pending_credit_changed");
    if(field::receiptAttemptExists(*journal,zone,*credit))return refusedReview("receipt_attempt_already_recorded");
    nlohmann::json token_context;
    if(credit->token()){
        std::string stage;
        auto context=walletRuntime().lez_core.tokenReceiptContext(*credit,payer_id,&stage);
        if(!context)return refusedReview(stage.empty()?"token_receipt_context_unverified":stage,true);
        if(!field::exactTokenReceiptContext(*context,scope,zone,*credit,payer_id))
            return refusedReview("token_receipt_context_unverified",true);
        token_context=std::move(*context);
    }
    // Durable before any receipt FFI invocation, including the verified unsigned
    // quote. A malformed or interrupted result never enables a subsequent claim.
    journal->push_back(field::receiptBarrier(zone,*credit,payer_id,"0",token_context));
    if(!field::writePrivateReceiptJournal(scope,*journal))return refusedReview("receipt_journal_unverified");
    auto params=nlohmann::json{{"tip","0"},{"payer",payer_id},{"payer_is_public",true}};
    auto quote=walletRuntime().lez_core.receivePrivateCredit(*credit,payer_id,params.dump(),true,token_context);
    const auto classified=field::classifyPreviewOutcome(quote.session_usable,quote.payload);
    if(quote.attempted&&classified.outcome==field::RefreshOutcome::Indeterminate) {
        // Preserve a returned valid hash for Check, never log private inputs.
        auto outcome=field::classifyExecutionOutcome(true,quote.payload);
        journal->back()["txHash"]=outcome.tx_hash;
        field::writePrivateReceiptJournal(scope,*journal);
        return refusedReview("receipt_review_unverified");
    }
    journal->erase(journal->end()-1);
    if(!field::writePrivateReceiptJournal(scope,*journal))return refusedReview("receipt_journal_unverified");
    if(!quote.attempted||!quote.session_usable||classified.outcome!=field::RefreshOutcome::Proceed||!classified.review||
        !field::validPublicReceiptReview(*classified.review,payer_id))
        return refusedReview(!quote.attempted&&!quote.refusal.empty()?quote.refusal:"receipt_fee_review_unavailable",true);
    const auto reviewed=field::shieldingReviewWithBuffer(*classified.review,static_cast<unsigned>(*buffer));
    if(!reviewed||!field::validPublicReceiptReview(*reviewed,payer_id))
        return refusedReview("receipt_fee_review_unavailable",true);
    logos::CallError error;
    const auto balance=walletRuntime().lez_core.get_balance(payer_id,true,&error);
    if(!error.ok()||!field::isU128Decimal(balance)||!field::detail::decimalLessOrEqual(reviewed->fee.max_fee,balance))
        return refusedReview("insufficient_public_fee_balance",true);
    if(scope!=activeWalletScope()||zone!=providerGrantZone())return refusedReview("wallet_changed");
    std::string token;
    if(!field::durable_detail::randomHex(token,32))return refusedReview("receipt_review_unavailable",true);
    if(credit->token()){
        // Bind exact reviewed authenticated message, token state, payer,
        // published/body recipient, nullifier hash and complete fee terms.
        token=field::sha256Hex("Field/token-receipt/v2:"+nlohmann::json{
            {"nonce",token},{"terms",token_context},{"fee",reviewed->fee.max_fee},
            {"gas",reviewed->fee.gas_limit},{"feeAtHead",reviewed->report.fee_at_head},
            {"reserveAtHead",reviewed->report.reserve_at_head},{"buffer",buffer_percent},
            {"feeStateHeight",reviewed->report.fee_state_height}}.dump());
    }
    private_receipt_approval_=field::PrivateReceiptApproval{scope,zone,payer_id,token,*credit,*reviewed,token_context};
    auto presented=nlohmann::json{{"ok",true},{"accountId",account_id},{"position",position_decimal},
        {"payerId",payer_id},{"amountBaseUnits",credit->amount},{"feeAtHead",reviewed->report.fee_at_head},
        {"reserveAtHead",reviewed->report.reserve_at_head},{"maxFee",reviewed->fee.max_fee},
        {"estimatedGas",field::estimatedGas(reviewed->report.cycles,reviewed->report.wire_bytes,true)},
        {"gasLimit",reviewed->fee.gas_limit},{"bufferPercent",buffer_percent},{"approvalDigest",token}};
    if(credit->token()){
        presented["creditKind"]="token";presented["tokenDefinition"]=credit->definition;
        presented["tokenProgram"]=credit->program;
        presented["publicationCommitment"]=credit->publication_commitment;
        presented["tokenTrust"]=token_context["trust"];
    }
    return presented.dump();
}

std::string FieldWalletModule::wallet_cancel_private_receipt_review(const std::string& account_id,
    const std::string& position_decimal,const std::string& approval_digest)
{
    if (auto refused = refuseIfNotOperational("wallet_cancel_private_receipt_review"))
        return *refused;
    if(!field::isTrustedApprovalCaller(logos::currentCaller()))return privateReceiptRefusal("approval_not_authorized");
    field::ExclusiveOperation exclusive(transaction_state_);
    if(!exclusive.acquired())return operationInProgressRefusal("wallet_cancel_private_receipt_review");
    const auto position=field::detail::canonicalPosition(position_decimal);
    // Never cancel a newer review, a different wallet's approval, or an in-flight attempt.
    if(position&&private_receipt_approval_&&private_receipt_approval_->token==approval_digest&&
        private_receipt_approval_->credit.position==*position&&
        private_receipt_approval_->credit.recipient==account_id&&
        private_receipt_approval_->wallet==activeWalletScope()&&
        private_receipt_approval_->zone==providerGrantZone())
        private_receipt_approval_.reset();
    return nlohmann::json{{"ok",true}}.dump();
}

std::string FieldWalletModule::wallet_claim_private_receipt(const std::string& account_id,
    const std::string& position_decimal,const std::string& approval_digest)
{
    if (auto refused = refuseIfNotOperational("wallet_claim_private_receipt"))return *refused;
    if(!field::isTrustedApprovalCaller(logos::currentCaller()))return privateReceiptRefusal("approval_not_authorized");
    field::ExclusiveOperation exclusive(transaction_state_);
    if(!exclusive.acquired())return operationInProgressRefusal("wallet_claim_private_receipt");
    const auto review=std::exchange(private_receipt_approval_,std::nullopt);
    const auto position=field::detail::canonicalPosition(position_decimal);
    const auto scope=activeWalletScope(),zone=providerGrantZone();
    auto result=[&](const char* state,const std::string& code="",const std::string& hash=""){
        return nlohmann::json{{"ok",true},{"accountId",account_id},{"position",position_decimal},
            {"state",state},{"code",code},{"txHash",hash}}.dump();
    };
    if(!position||!review||review->token!=approval_digest||
        review->credit.position!=*position||review->credit.recipient!=account_id||review->wallet!=scope||review->zone!=zone||
        !privateReceiptContext(account_id,review->payer)||transaction_state_.executionUnsafe())
        return result("pending_review_required","receipt_approval_mismatch");
    auto gate=[this](){return field::configuredSubmissionRefusal(field::kTransactionSubmissionEnabled,
        testnetSubmissionEnvironment(walletRuntime(),wallet_open_,current_config_path_,current_storage_path_,verified_zone_id_));};
    if(auto refused=gate())return result("pending_review_required",refused);
    if(!privateStateSynced())return result("pending_review_required","private_sync_stale");
    const auto credit=findPrivateCredit(account_id,*position);
    if(!credit||*credit!=review->credit)return result("pending_review_required","pending_credit_changed");
    auto journal=field::readPrivateReceiptJournal(scope);
    if(!journal||field::receiptAttemptExists(*journal,zone,*credit))
        return result("indeterminate","receipt_attempt_already_recorded");
    if(credit->token()){
        const auto context=walletRuntime().lez_core.tokenReceiptContext(*credit,review->payer);
        if(!context||*context!=review->token_context||
            !field::exactTokenReceiptContext(*context,scope,zone,*credit,review->payer))
            return result("pending_review_required","token_receipt_context_changed");
    }
    const auto params=field::pinnedFeeParamsJson(review->fees,field::TransferRoute::PrivacyPreserving);
    if(params.empty())return result("pending_review_required","invalid_receipt_fee_terms");
    journal->push_back(field::receiptBarrier(zone,*credit,review->payer,review->fees.fee.max_fee,review->token_context,review->fees.fee.gas_limit));
    if(!field::writePrivateReceiptJournal(scope,*journal))return result("indeterminate","receipt_journal_unverified");
    auto abortUnsent=[&](const std::string& code){
        journal->erase(journal->end()-1);
        return field::writePrivateReceiptJournal(scope,*journal)
            ? result("pending_review_required",code)
            : result("indeterminate","receipt_journal_unverified");
    };
    // Fresh unsigned simulation under the original approved maximum. No
    // fee increase or payer substitution; a single token never approves twice.
    const auto quote=walletRuntime().lez_core.receivePrivateCredit(*credit,review->payer,params,true,review->token_context);
    const auto fresh=field::classifyRefreshOutcome(quote.session_usable,quote.payload,review->fees);
    if(quote.attempted&&fresh.outcome==field::RefreshOutcome::Indeterminate){
        const auto outcome=field::classifyExecutionOutcome(true,quote.payload);
        journal->back()["txHash"]=outcome.tx_hash;
        field::writePrivateReceiptJournal(scope,*journal);
        return result("indeterminate","receipt_review_unverified",outcome.tx_hash);
    }
    if(!quote.attempted||!quote.session_usable||fresh.outcome!=field::RefreshOutcome::Proceed||
        !fresh.review||!field::validPublicReceiptReview(*fresh.review,review->payer)||
        fresh.review->fee.max_fee!=review->fees.fee.max_fee||
        std::stoull(fresh.review->report.fee_state_height)<std::stoull(review->fees.report.fee_state_height))
        return abortUnsent("receipt_fee_review_changed");
    logos::CallError error;
    const auto balance=walletRuntime().lez_core.get_balance(review->payer,true,&error);
    if(!error.ok()||!field::isU128Decimal(balance)||!field::detail::decimalLessOrEqual(review->fees.fee.max_fee,balance))
        return abortUnsent("insufficient_public_fee_balance");
    if(scope!=activeWalletScope()||zone!=providerGrantZone()||!privateReceiptContext(account_id,review->payer)||
        !privateStateSynced())return abortUnsent("private_receipt_context_unverified");
    if(auto refused=gate())return abortUnsent(refused);
    if(credit->token()){
        const auto context=walletRuntime().lez_core.tokenReceiptContext(*credit,review->payer);
        if(!context||*context!=review->token_context)return abortUnsent("token_receipt_context_changed");
    }
    // The preceding durable barrier covers the one proven/signed submission.
    const auto sent=walletRuntime().lez_core.receivePrivateCredit(*credit,review->payer,params,false,review->token_context);
    if(!sent.attempted)return abortUnsent("receipt_not_dispatched");
    const auto outcome=field::classifyExecutionOutcome(true,sent.payload);
    auto& record=journal->back();
    record["txHash"]=outcome.tx_hash;
    const auto payload=nlohmann::json::parse(sent.payload,nullptr,false);
    const bool accepted=sent.session_usable&&outcome.outcome==field::ExecutionOutcome::Accepted&&
        payload.is_object()&&payload.contains("fee")&&
        field::checkSubmittedFee(review->fees,payload["fee"])==field::FeeCheck::Match;
    record["status"]=accepted?"submitted":"indeterminate";
    record["code"]=accepted?"":"receipt_outcome_unverified";
    if(!field::writePrivateReceiptJournal(scope,*journal))
        return result("indeterminate","receipt_journal_unverified",outcome.tx_hash);
    return result(accepted?"submitted":"indeterminate",record["code"].get<std::string>(),outcome.tx_hash);
}

std::string FieldWalletModule::wallet_check_private_receipt(const std::string& account_id,
    const std::string& position_decimal)
{
    if (auto refused = refuseIfNotOperational("wallet_check_private_receipt"))return *refused;
    if(!field::isTrustedApprovalCaller(logos::currentCaller()))return privateReceiptRefusal("approval_not_authorized");
    field::ExclusiveOperation exclusive(transaction_state_);
    if(!exclusive.acquired())return operationInProgressRefusal("wallet_check_private_receipt");
    if(!privateReceiptContext(account_id))return privateReceiptRefusal("private_receipt_context_unverified");
    const auto position=field::detail::canonicalPosition(position_decimal);
    if(!position)return privateReceiptRefusal("invalid_position");
    const auto scope=activeWalletScope(),zone=providerGrantZone();
    auto journal=field::readPrivateReceiptJournal(scope);
    if(!journal)return privateReceiptRefusal("receipt_journal_unverified");
    auto record=field::receiptRecord(*journal,zone,*position);
    if(record==journal->end()||(*record)["receivingAccount"]!=account_id)
        return privateReceiptRefusal("receipt_attempt_not_found");
    auto result=[&](const std::string& code=""){
        return nlohmann::json{{"ok",true},{"accountId",account_id},{"position",position_decimal},
            {"state",(*record)["status"]},{"code",code.empty()?(*record)["code"]:nlohmann::json(code)},
            {"txHash",(*record)["txHash"]},{"actualFee",(*record)["actualFee"]},
            {"reportedRefund",(*record)["reportedRefund"]}}.dump();
    };
    const auto code=reconcilePrivateReceiptRecord(*journal,*record,scope,zone,account_id,*position,true,false);
    return result(code);
}

std::string FieldWalletModule::reconcilePrivateReceiptRecord(field::ReceiptJournal& journal,
    nlohmann::json& record,const std::string& scope,const std::string& zone,
    const std::string& account_id,uint64_t position,bool allow_sync,bool position_absent)
{
    const auto hash=record["txHash"].get<std::string>();
    if(hash.empty()||record["status"]=="included"||record["status"]=="reverted")return {};
#if defined(FIELD_GENERIC_PACKAGED_QUOTE)
    logos::CallError error;
    const auto endpoint=walletRuntime().lez_core.get_sequencer_addr(&error);
    auto helper=field::generic_approval::packagedFieldHelper("field-read-receipt");
    // The official Rust URL serializer emits a trailing slash on an origin.
    // Resolve the same reviewed runtime pin used by Activity. Send only its
    // canonical endpoint to the helper; the receipt validator stays strict.
    const auto pin=field::activityRuntimePin(zone,endpoint);
    if(!error.ok()||!helper||!pin)
        return std::string("receipt_evidence_unavailable");
    auto receipt_input=nlohmann::json{{"format",field::kReceiptFormat},{"endpoint",std::string(pin->sequencer)},{"zone",zone},{"hash",hash}};
    const bool typed=record.contains("tokenTerms");
    if(typed)receipt_input["tokenReceipt"]={{"payer",record["payerId"]},{"maxFee",record["maxFee"]},{"gasLimit",record["gasLimit"]},
        {"receiptNullifierSha256",record["tokenTerms"]["receiptNullifierSha256"]}};
    const auto receipt=field::generic_approval::runTrustedQuoteHelper(*helper,"",receipt_input,field::kReceiptFormat);
    if(!receipt||!(typed?field::validTokenReceiptEvidence(*receipt,record,hash,zone):
        field::validSequencerReceipt(*receipt,hash,zone)))
        return std::string("receipt_evidence_unavailable");
    if(scope!=activeWalletScope()||zone!=providerGrantZone()||
        !privateReceiptContext(account_id))return std::string("wallet_changed");
    const auto charged=field::detail::parseU128Decimal((*receipt)["charged"].get<std::string>());
    const auto refund=field::detail::parseU128Decimal((*receipt)["refund"].get<std::string>());
    const auto cap=field::detail::parseU128Decimal(record["maxFee"].get<std::string>());
    if(!charged||!refund||!cap||*charged>*cap||*refund>*cap-*charged)
        return std::string("receipt_fee_unverified");
    if((*receipt)["success"]==false){
        record["status"]="reverted";record["code"]="receipt_reverted";
    }else{
        // Positive sequencer receipt alone does not establish a synced
        // spendable private balance. Sync the wallet, durably save the cursor,
        // and ensure the selected position is no longer outstanding.
        if(!allow_sync) {
            // The UI has already completed a durable scan. Absence without
            // the exact applied hash receipt and saved cursor is not proof.
            const auto freshness=sync_freshness_.read(scope,zone);
            logos::CallError cursor_error;
            const auto cursor=walletRuntime().lez_core.get_last_synced_block(&cursor_error);
            const auto block=std::stoull((*receipt)["block"].get<std::string>());
            if(!position_absent||!cursor_error.ok()||cursor<0||
               freshness.last_synced_ms<=0||freshness.last_synced_block<0||
               static_cast<uint64_t>(freshness.last_synced_block)<block||
               static_cast<uint64_t>(cursor)<block)
                return "receipt_included_sync_required";
        } else {
            SyncProgress progress;
            if(!syncWalletToChainTipInBatches(walletRuntime(),120000,&progress))
                return std::string("receipt_included_sync_required");
            logos::CallError save_error;
            if(walletRuntime().lez_core.save(&save_error)!=kWalletFfiSuccess||!save_error.ok()||
               !syncSavedWalletStorage(walletRuntime(),scope)||
               progress.reached<0||static_cast<uint64_t>(progress.reached)<std::stoull((*receipt)["block"].get<std::string>()))
                return std::string("receipt_included_sync_required");
            auto listing=walletRuntime().lez_core.pendingPrivateCredits();
            if(!listing.ok()||std::any_of(listing.value.begin(),listing.value.end(),
                [&](const auto& c){return c.position==position;}))return std::string("receipt_credit_unverified");
            sync_freshness_.recordSuccess(scope,zone,
                static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count()),progress.reached);
        }
        if(typed){
            const auto present=walletRuntime().lez_core.pendingPositionPresent(position);
            const auto& terms=record["tokenTerms"];
            logos::CallError holding_error;
            const auto raw=walletRuntime().lez_core.get_account_private(account_id,&holding_error);
            const auto holding=field::inspectTokenHolding(raw,terms["definition"].get<std::string>(),
                terms["program"].get<std::string>());
            const auto account_state=nlohmann::json::parse(raw,nullptr,false);
            if(!present.ok()||present.value||!holding_error.ok()||!account_state.is_object()||
               !account_state.contains("nonce")||account_state["nonce"]==terms["recipientNonce"]||
               holding.status!="initialized"||!holding.balance_raw||*holding.balance_raw!=terms["balanceAfter"].get<std::string>())
                return "receipt_token_credit_unverified";
        }
        record["status"]="included";record["code"]="";
    }
    record["executionReceipt"]=*receipt;
    record["actualFee"]=(*receipt)["charged"];
    record["reportedRefund"]=(*receipt)["refund"];
    if(!field::writePrivateReceiptJournal(scope,journal)){
        record.erase("executionReceipt");
        record["actualFee"]="";record["reportedRefund"]="";
        record["status"]="indeterminate";
        return std::string("receipt_journal_unverified");
    }
    return {};
#else
    return std::string("receipt_evidence_unavailable");
#endif
}

// Read only. Ready only on a well-formed account object from LEZ Core for
// the verified zone; every other outcome is unable_to_verify, never absence
// (account_readiness.h explains why LEZ Core 0.8.1 cannot prove absence).
std::string FieldWalletModule::wallet_get_public_account_readiness(
    const std::string& account_id)
{
    if (auto refused = refuseIfNotOperational("wallet_get_public_account_readiness"))
        return *refused;

    const auto account_read = account_persistence_.read();
    if (!account_read.verified)
        return accountPersistenceRefusal("get_public_account_readiness", account_read.status);

    nlohmann::json out;

    if (!field::isTrustedApprovalCaller(logos::currentCaller())) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return diagnosticDump("get_public_account_readiness", out);
    }

    if (!wallet_open_) {
        out["ok"] = false;
        out["code"] = "wallet_not_open";
        return diagnosticDump("get_public_account_readiness", out);
    }

    if (!field::isAccountIdHex(account_id)) {
        out["ok"] = false;
        out["code"] = "invalid_account_id";
        return diagnosticDump("get_public_account_readiness", out);
    }

    logos::CallError error;
    const auto owned_accounts =
        loadOwnedAccounts(walletRuntime(), error, keycard_account_id_);

    if (!error.ok()) {
        out["ok"] = false;
        out["code"] = "lez_error";
        return diagnosticDump("get_public_account_readiness", out);
    }

    if (!owned_accounts.has_value()) {
        out["ok"] = false;
        out["code"] = "lez_result_invalid";
        return diagnosticDump("get_public_account_readiness", out);
    }

    // Also answers for a Send recipient this wallet does not own: existence
    // in the public state is a read-only lookup of any account id. Only this
    // wallet's private accounts are refused.
    const auto account = field::findOwnedAccount(*owned_accounts, account_id);
    if (account.has_value() && account->account_kind != field::AccountKind::Public) {
        out["ok"] = false;
        out["code"] = "account_not_public";
        return diagnosticDump("get_public_account_readiness", out);
    }

    std::string lower_id = account_id;
    for (char& c : lower_id) {
        if (c >= 'A' && c <= 'F')
            c = static_cast<char>(c - 'A' + 'a');
    }

    // The answer belongs to this wallet and this verified zone only.
    const std::string scope_before = activeWalletScope();
    const std::string zone_before = verified_zone_id_;

    bool call_ok = false;
    std::string raw;
    if (!zone_before.empty()) {
        logos::CallError query_error;
        raw = walletRuntime().lez_core.get_account_public(lower_id, &query_error);
        call_ok = query_error.ok();
    }

    const bool zone_verified = !zone_before.empty() &&
        verified_zone_id_ == zone_before && activeWalletScope() == scope_before;

    const field::AccountReadinessResult result =
        field::classifyPublicAccountQuery(zone_verified, call_ok, raw);

    out["ok"] = true;
    out["accountId"] = lower_id;
    out["owned"] = account.has_value();
    out["zoneId"] = zone_verified ? zone_before : std::string();
    out["readiness"] = field::accountReadinessName(result.readiness);
    if (!result.code.empty())
        out["code"] = result.code;
    return diagnosticDump("get_public_account_readiness", out);
}

std::string FieldWalletModule::wallet_get_receive_details(
    const std::string& account_id)
{
    if (auto refused = refuseIfNotOperational("wallet_get_receive_details"))
        return *refused;

    const auto account_read = account_persistence_.read();
    if (!account_read.verified)
        return accountPersistenceRefusal("get_receive_details", account_read.status);

    nlohmann::json out;

    if (!field::isTrustedApprovalCaller(logos::currentCaller())) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return diagnosticDump("get_receive_details", out);
    }

    if (!wallet_open_) {
        out["ok"] = false;
        out["code"] = "wallet_not_open";
        return diagnosticDump("get_receive_details", out);
    }

    if (!field::isAccountIdHex(account_id)) {
        out["ok"] = false;
        out["code"] = "invalid_account_id";
        return diagnosticDump("get_receive_details", out);
    }

    logos::CallError error;
    const auto owned_accounts =
        loadOwnedAccounts(walletRuntime(), error, keycard_account_id_);

    if (!error.ok()) {
        out["ok"] = false;
        out["code"] = "lez_error";
        return diagnosticDump("get_receive_details", out);
    }

    if (!owned_accounts.has_value()) {
        out["ok"] = false;
        out["code"] = "lez_result_invalid";
        return diagnosticDump("get_receive_details", out);
    }

    const auto account = field::findOwnedAccount(*owned_accounts, account_id);
    if (!account.has_value()) {
        out["ok"] = false;
        out["code"] = "account_not_owned";
        return diagnosticDump("get_receive_details", out);
    }

    // Private accounts have no public state, balance read or initial key here.
    if (account->account_kind != field::AccountKind::Public) {
        out["ok"] = false;
        out["code"] = "account_not_public";
        return diagnosticDump("get_receive_details", out);
    }

    std::string lower_id = account_id;
    for (char& c : lower_id) {
        if (c >= 'A' && c <= 'F')
            c = static_cast<char>(c - 'A' + 'a');
    }

    // The answers belong to this wallet and this verified zone only: LEZ Core
    // is not asked without one, and nothing is reported if either changed.
    const std::string scope_before = activeWalletScope();
    const std::string zone_before = verified_zone_id_;

    field::ReceiveReads reads;
    if (!zone_before.empty() && !scope_before.empty()) {
        logos::CallError account_error;
        reads.account_raw = walletRuntime().lez_core.get_account_public(lower_id, &account_error);
        reads.account_call_ok = account_error.ok();

        logos::CallError balance_error;
        reads.balance_raw = walletRuntime().lez_core.get_balance(lower_id, true, &balance_error);
        reads.balance_call_ok = balance_error.ok();

        logos::CallError key_error;
        reads.key_commitment =
            walletRuntime().lez_core.get_public_account_initial_key(lower_id, &key_error);
        reads.key_call_ok = key_error.ok();
    }

    reads.zone_verified = !zone_before.empty() && !scope_before.empty() &&
        wallet_open_ && verified_zone_id_ == zone_before &&
        activeWalletScope() == scope_before;

    const field::ReceiveDetails details = field::classifyReceiveDetails(reads, lower_id);
    out = field::receiveDetailsToJson(details, lower_id, zone_before);
    out["syncComplete"] = !sync_incomplete_;
    return diagnosticDump("get_receive_details", out);
}

std::string FieldWalletModule::wallet_create_public_account()
{
    if (auto refused = refuseIfNotOperational("wallet_create_public_account"))
        return *refused;

    nlohmann::json out;

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return diagnosticDump("create_public_account", out);
    }

    // Account creation writes the LEZ wallet: never alongside an execution,
    // review or wallet change. The wallet checks below run under the slot.
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("create_public_account");

    if (!wallet_open_) {
        out["ok"] = false;
        out["code"] = "wallet_not_open";
        return diagnosticDump("create_public_account", out);
    }

    const auto account_id = account_persistence_.createAndPersist(
        [this]() -> std::optional<std::string> {
            logos::CallError error;
            const std::string id = walletRuntime().lez_core.create_account_public(&error);
            return error.ok() && field::isAccountIdHex(id)
                ? std::optional<std::string>(id) : std::nullopt;
        },
        [this]() {
            logos::CallError error;
            const int64_t result = walletRuntime().lez_core.save(&error);
            return error.ok() && result == kWalletFfiSuccess;
        },
        [this]() {
            return syncSavedWalletStorage(walletRuntime(), current_storage_path_);
        });
    if (account_id.status != field::AccountPersistenceState::Status::Verified)
        return accountPersistenceRefusal("create_public_account", account_id.status);

    out["ok"] = true;
    out["accountId"] = account_id.account_id;
    out["accountKind"] = "public";

    return diagnosticDump("create_public_account", out);
}

std::string FieldWalletModule::wallet_create_private_account()
{
    if (auto refused = refuseIfNotOperational("wallet_create_private_account"))
        return *refused;

    nlohmann::json out;

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return diagnosticDump("create_private_account", out);
    }

    // Account creation writes the LEZ wallet: never alongside an execution,
    // review or wallet change. The wallet checks below run under the slot.
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("create_private_account");

    if (!wallet_open_) {
        out["ok"] = false;
        out["code"] = "wallet_not_open";
        return diagnosticDump("create_private_account", out);
    }

    const auto account_id = account_persistence_.createAndPersist(
        [this]() -> std::optional<std::string> {
            logos::CallError error;
            const std::string id = walletRuntime().lez_core.create_account_private(&error);
            return error.ok() && field::isAccountIdHex(id)
                ? std::optional<std::string>(id) : std::nullopt;
        },
        [this]() {
            logos::CallError error;
            const int64_t result = walletRuntime().lez_core.save(&error);
            return error.ok() && result == kWalletFfiSuccess;
        },
        [this]() {
            return syncSavedWalletStorage(walletRuntime(), current_storage_path_);
        });
    if (account_id.status != field::AccountPersistenceState::Status::Verified)
        return accountPersistenceRefusal("create_private_account", account_id.status);

    out["ok"] = true;
    out["accountId"] = account_id.account_id;
    out["accountKind"] = "private";

    return diagnosticDump("create_private_account", out);
}

namespace {

std::string connectionRefusal(const char* code)
{
    return nlohmann::json{
        {"ok", false},
        {"code", code}
    }.dump();
}

nlohmann::json connectionCapabilities(
    const std::set<field::Capability>& capabilities)
{
    auto result = nlohmann::json::array();

    for (const auto capability : capabilities)
        result.push_back(field::capabilityName(capability));

    return result;
}

} // namespace

std::string FieldWalletModule::provider_request_connection(
    const std::string& capabilities_json)
{
    if (auto refused = refuseIfNotOperational("provider_request_connection"))
        return *refused;

    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("provider_request_connection");

    if (!provider_state_.ready())
        return connectionRefusal("provider_not_ready");

    const auto context = connectionContext();

    if (!context.valid() || zone_bound_pending_reopen_)
        return connectionRefusal("wallet_not_ready");

    const auto caller = logos::currentCaller();

    if (!field::isDappCallerEligible(caller) ||
        field::isTrustedApprovalCaller(caller))
        return connectionRefusal("caller_not_eligible");

    if (caller.name.size() > 256 ||
        caller.instance.size() > 256)
        return connectionRefusal("invalid_caller");

    const auto key = field::callerKey(caller);

    if (!key)
        return connectionRefusal("invalid_caller");

    if (capabilities_json.empty() ||
        capabilities_json.size() > 512)
        return connectionRefusal("invalid_request");

    const auto parsed = nlohmann::json::parse(
        capabilities_json, nullptr, false);

    if (!parsed.is_array() ||
        parsed.empty() ||
        parsed.size() > 4)
        return connectionRefusal("invalid_request");

    std::set<field::Capability> capabilities;

    for (const auto& value : parsed) {
        if (!value.is_string())
            return connectionRefusal("invalid_capability");

        const auto capability =
            field::parseCapability(value.get<std::string>());

        if (!capability ||
            !capabilities.insert(*capability).second)
            return connectionRefusal("invalid_capability");
    }

    // Least privilege: identity, plus balance reads and/or public program
    // proposals only when the app asks for them (provider_permissions.h).
    if (!field::connectionCapabilitiesAllowed(capabilities))
        return connectionRefusal("invalid_capability");

    const auto acknowledge = [](const field::ConnectionRequest& request) {
        nlohmann::json out{
            {"ok", true},
            {"requestId", request.id},
            {"status", "pending"},
            {"capabilities", connectionCapabilities(request.capabilities)}
        };

        if (request.capabilities.size() == 1)
            out["capability"] =
                field::capabilityName(*request.capabilities.begin());

        return out.dump();
    };

    // Exact duplicate requests return the original pending ID.
    // Different capability sets require a fresh request after
    // the existing prompt reaches a terminal state.
    for (const auto& pending :
            connection_requests_.pendingAll(context)) {
        if (pending.caller_key != *key)
            continue;

        if (pending.capabilities == capabilities)
            return acknowledge(pending);

        return connectionRefusal("connection_request_pending");
    }

    const auto id = field::secureConnectionRequestId();

    if (!id)
        return connectionRefusal("request_failed");

    field::ConnectionRequest request{
        *id,
        *key,
        caller.name,
        caller.instance,
        context,
        capabilities,
        field::ConnectionStatus::Pending
    };

    if (!connection_requests_.create(request))
        return connectionRefusal("request_failed");

    return acknowledge(request);
}

std::string FieldWalletModule::provider_get_connection_status(
    const std::string& request_id)
{
    if (auto refused = refuseIfNotOperational("provider_get_connection_status"))
        return *refused;

    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("provider_get_connection_status");

    if (!provider_state_.ready())
        return connectionRefusal("provider_not_ready");

    const auto context = connectionContext();

    if (!context.valid() || zone_bound_pending_reopen_)
        return connectionRefusal("wallet_not_ready");

    const auto caller = logos::currentCaller();

    if (!field::isDappCallerEligible(caller) ||
        field::isTrustedApprovalCaller(caller))
        return connectionRefusal("caller_not_eligible");

    if (!field::validConnectionRequestId(request_id))
        return connectionRefusal("invalid_request");

    const auto key = field::callerKey(caller);

    if (!key)
        return connectionRefusal("invalid_caller");

    const auto status = connection_requests_.statusForCaller(
        request_id, *key, context);

    // Do not distinguish unknown IDs from another caller's IDs.
    if (!status)
        return connectionRefusal("request_not_found");

    const char* label = "pending";

    switch (*status) {
    case field::ConnectionStatus::Pending:
        break;
    case field::ConnectionStatus::Approved:
        label = "approved";
        break;
    case field::ConnectionStatus::Rejected:
        label = "rejected";
        break;
    }

    return nlohmann::json{
        {"ok", true},
        {"requestId", request_id},
        {"status", label}
    }.dump();
}

std::string FieldWalletModule::approval_reject_connection(
    const std::string& request_id)
{
    if (auto refused = refuseIfNotOperational("approval_reject_connection"))
        return *refused;

    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("approval_reject_connection");

    if (!field::isTrustedApprovalCaller(logos::currentCaller()))
        return connectionRefusal("approval_not_authorized");

    const auto context = connectionContext();

    if (!context.valid() || zone_bound_pending_reopen_)
        return connectionRefusal("wallet_not_ready");

    if (!field::validConnectionRequestId(request_id))
        return connectionRefusal("invalid_request");

    if (!connection_requests_.finish(
            request_id, context,
            field::ConnectionStatus::Rejected))
        return connectionRefusal("request_not_found");

    return nlohmann::json{
        {"ok", true},
        {"requestId", request_id},
        {"status", "rejected"}
    }.dump();
}


std::string FieldWalletModule::approval_list_connected_apps()
{
    if (auto refused = refuseIfNotOperational("approval_list_connected_apps"))
        return *refused;
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("approval_list_connected_apps");
    if (!field::isTrustedApprovalCaller(logos::currentCaller()))
        return connectionRefusal("approval_not_authorized");
    if (!provider_state_.ready())
        return connectionRefusal("provider_not_ready");
    const auto context = connectionContext();
    if (!context.valid() || !field::validPermissionZone(context.zone_id) ||
        zone_bound_pending_reopen_)
        return connectionRefusal("wallet_not_ready");
    return nlohmann::json{
        {"ok", true},
        {"walletScope", context.wallet_scope},
        {"zoneId", context.zone_id},
        {"apps", field::connectedAppsJson(
            field::connectedApps(provider_state_.permissions(), context))}
    }.dump();
}

std::string FieldWalletModule::approval_disconnect_app(
    const std::string& module_name,
    const std::string& module_instance,
    const std::string& wallet_scope,
    const std::string& zone_id)
{
    if (auto refused = refuseIfNotOperational("approval_disconnect_app"))
        return *refused;
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("approval_disconnect_app");
    if (!field::isTrustedApprovalCaller(logos::currentCaller()))
        return connectionRefusal("approval_not_authorized");
    if (!provider_state_.ready())
        return connectionRefusal("provider_not_ready");
    const auto context = connectionContext();
    if (!context.valid() || !field::validPermissionZone(context.zone_id) ||
        zone_bound_pending_reopen_)
        return connectionRefusal("wallet_not_ready");
    // The disconnect applies only to the wallet and zone the user reviewed.
    if (wallet_scope != context.wallet_scope || zone_id != context.zone_id)
        return connectionRefusal("wallet_context_changed");

    logos::LogosCaller target;
    target.kind = logos::CallerKind::Module;
    target.name = module_name;
    target.instance = module_instance;
    if (module_name.empty() || !field::isDappCallerEligible(target) ||
        field::isTrustedApprovalCaller(target))
        return connectionRefusal("invalid_target");
    const auto key = field::callerKey(target);
    if (!key)
        return connectionRefusal("invalid_target");

    const auto revoked = provider_state_.revokeCallerPermissions(
        *key, context.wallet_scope, context.zone_id);
    if (!revoked) {
        // Not saved: provider access is now blocked for this session, and the
        // disconnect must be repeated after a restart.
        return connectionRefusal(provider_state_.ready()
            ? "permission_update_failed"
            : "permission_revocation_not_saved");
    }
    const auto closed = connection_requests_.closeForCaller(*key, context);
    // The app's pending proposals in this wallet close with it, together with
    // any wallet Send adopted from them that has not started. Anything already
    // submitted stays as it is: revocation cannot undo a submission.
    const auto proposals = transaction_state_.rejectCallerProposals(*key, context.wallet_scope);
    if (*revoked == 0 && closed == 0 && proposals && *proposals == 0)
        return connectionRefusal("app_not_connected");

    nlohmann::json out{
        {"ok", true},
        {"status", "disconnected"},
        {"moduleName", module_name},
        {"moduleInstance", module_instance},
        {"revokedGrants", *revoked},
        {"closedRequests", closed},
        {"proposalCleanupPending", !proposals.has_value()},
    };
    if (proposals)
        out["rejectedTransactionRequests"] = closed + *proposals;
    return out.dump();
}

// Retired: zone-less capability requests could only lead to grants with no
// verified zone, which no longer authorize anything. Apps connect through
// provider_request_connection (zone-bound, reviewed). Nothing is recorded.
std::string FieldWalletModule::provider_request_capability(
    const std::string& capability)
{
    if (auto refused = refuseIfNotOperational("provider_request_capability"))
        return *refused;
    (void)capability;
    return connectionRefusal("connection_required");
}

std::string FieldWalletModule::provider_get_accounts()
{
    if (auto refused = refuseIfNotOperational("provider_get_accounts"))
        return *refused;

    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("provider_get_accounts");

    const auto account_read = account_persistence_.read();
    if (!account_read.verified)
        return accountPersistenceRefusal("provider_get_accounts", account_read.status);

    nlohmann::json out;

    if (!provider_state_.ready()) {
        out["ok"] = false;
        out["code"] = "provider_not_ready";
        return out.dump();
    }

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isDappCallerEligible(caller)) {
        out["ok"] = false;
        out["code"] = "caller_not_eligible";
        return out.dump();
    }

    // Only grants bound to the wallet's verified zone are visible; there is
    // no zone-less (legacy) fallback.
    const auto grants =
        field::authorizedGrants(
            caller,
            provider_state_.permissions(),
            field::Capability::AccountIdentityRead,
            activeWalletScope(),
            providerGrantZone());

    nlohmann::json accounts =
        nlohmann::json::array();

    for (const auto& grant : grants) {
        accounts.push_back({
            {"accountId", grant.account_id},
            {"accountKind",
             field::accountKindName(grant.account_kind)},
        });
    }

    out["ok"] = true;
    out["accounts"] = std::move(accounts);

    return out.dump();
}

std::string FieldWalletModule::provider_get_public_token_balance(const std::string& account_id,
    const std::string& expected_zone, const std::string& program_id, const std::string& definition)
{
    if (auto refused = refuseIfNotOperational("provider_get_public_token_balance")) return *refused;
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired()) return operationInProgressRefusal("provider_get_public_token_balance");
    const auto caller = logos::currentCaller();
    const auto scope = activeWalletScope();
    const auto generation = connection_requests_.generation();
    const auto authorized = [&]() {
        if (!field::isDappCallerEligible(caller) || !wallet_open_ || !provider_state_.ready() ||
            scope.empty() || scope != activeWalletScope() || generation != connection_requests_.generation() ||
            !field::isProgramCallId(expected_zone) || providerGrantZone()!=expected_zone) return false;
        const auto grant=field::authorizedGrant(caller, provider_state_.permissions(),account_id,
            field::Capability::AccountBalanceRead, scope, expected_zone);
        return grant && grant->account_kind==field::AccountKind::Public;
    };
    if (!authorized()) return connectionRefusal("permission_denied");
    if (!field::isProgramCallId(definition) || !field::isProgramCallId(program_id))
        return connectionRefusal("invalid_request");
    auto info=discoverTokenImpl(account_id,definition,nullptr,true);
    if (!authorized()) return connectionRefusal("permission_denied");
    if (!info.value("ok",false) || !info.value("programVerified",false) ||
        info.value("programId",std::string{})!=program_id ||
        info.value("holdingSource",std::string{})!="public_state" ||
        info.value("holdingStatus",std::string{})!="initialized" || !info.contains("balanceRaw"))
        return connectionRefusal("token_balance_unavailable");
    return nlohmann::json{{"ok",true},{"accountId",account_id},{"zoneId",expected_zone},
        {"programId",program_id},{"definitionId",definition},{"balance",info.at("balanceRaw")}}.dump();
}

std::string FieldWalletModule::provider_get_public_token_holdings(const std::string& account_id,
    const std::string& expected_zone,const std::string& token_program,const std::string& definition)
{
    if(auto refused=refuseIfNotOperational("provider_get_public_token_holdings"))return *refused;
    field::ExclusiveOperation exclusive(transaction_state_);
    if(!exclusive.acquired())return operationInProgressRefusal("provider_get_public_token_holdings");
    const auto caller=logos::currentCaller();const auto scope=activeWalletScope();const auto generation=connection_requests_.generation();
    auto authorized=[&](){
        if(!field::isDappCallerEligible(caller)||!wallet_open_||!provider_state_.ready()||scope.empty()||
           activeWalletScope()!=scope||connection_requests_.generation()!=generation||providerGrantZone()!=expected_zone)return false;
        auto grant=field::authorizedGrant(caller,provider_state_.permissions(),account_id,field::Capability::AccountBalanceRead,scope,expected_zone);
        return grant&&grant->account_kind==field::AccountKind::Public;
    };
    if(!authorized())return connectionRefusal("permission_denied");
    auto info=discoverTokenImpl(account_id,definition,nullptr,true);
    if(!authorized())return connectionRefusal("permission_denied");
    if(!info.value("ok",false)||!info.value("programVerified",false)||info.value("programId",std::string{})!=token_program||
       !info.contains("publicHoldings"))return connectionRefusal("token_balance_unavailable");
    return nlohmann::json{{"ok",true},{"accountId",account_id},{"zoneId",expected_zone},{"programId",token_program},
        {"definitionId",definition},{"publicHoldings",info["publicHoldings"]},
        {"associatedProgramVerified",info.value("associatedProgramVerified",false)}}.dump();
}

std::string FieldWalletModule::provider_get_balance(
    const std::string& account_id)
{
    if (auto refused = refuseIfNotOperational("provider_get_balance"))
        return *refused;

    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("provider_get_balance");

    const auto account_read = account_persistence_.read();
    if (!account_read.verified)
        return accountPersistenceRefusal("provider_get_balance", account_read.status);

    nlohmann::json out;

    if (!provider_state_.ready()) {
        out["ok"] = false;
        out["code"] = "provider_not_ready";
        return out.dump();
    }

    const logos::LogosCaller caller =
        logos::currentCaller();

    // Only a grant bound to the wallet's verified zone; a zone-less (legacy)
    // grant never authorizes a read.
    const auto grant = field::authorizedGrant(
        caller,
        provider_state_.permissions(),
        account_id,
        field::Capability::AccountBalanceRead,
        activeWalletScope(),
        providerGrantZone());

    if (!grant.has_value()) {
        out["ok"] = false;
        out["code"] = "permission_denied";
        return out.dump();
    }

    const bool is_public =
        grant->account_kind ==
        field::AccountKind::Public;

    // A private balance (separately approved, provider_permissions.h) only
    // from synchronized private state; never a stale number.
    if (!is_public && (sync_incomplete_ || !privateStateSynced())) {
        out["ok"] = false;
        out["code"] = "private_sync_stale";
        return out.dump();
    }

    logos::CallError error;

    const std::string balance =
        walletRuntime().lez_core.get_balance(
            account_id,
            is_public,
            &error);

    if (!error.ok() || balance.empty()) {
        out["ok"] = false;
        out["code"] = "lez_error";
        return out.dump();
    }

    out["ok"] = true;
    out["balance"] = balance;

    return out.dump();
}

std::string FieldWalletModule::wallet_prepare_token_call(const std::string& account_id,
    const std::string& expected_zone, const std::string& program_id,
    const std::string& definition, const std::string& instruction_hex)
{
    if (auto refused = refuseIfNotOperational("wallet_prepare_token_call")) return *refused;
    if (!field::isTrustedApprovalCaller(logos::currentCaller()))
        return connectionRefusal("approval_not_authorized");
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired()) return operationInProgressRefusal("wallet_prepare_token_call");
    if (!wallet_open_ || sync_incomplete_ || zone_bound_pending_reopen_ ||
        !transaction_state_.ready() || !account_persistence_.read().verified ||
        !field::isProgramCallId(expected_zone) || expected_zone != verified_zone_id_ ||
        !field::token_review::parsePublicCall(account_id, program_id, definition, instruction_hex))
        return connectionRefusal("token_context_unverified");
    const auto scope = activeWalletScope();
    auto signer = resolveSigningSource(walletRuntime(),account_id,
        field::AccountKind::Public,keycard_account_id_);
    bool private_initialize=false;
    if(!signer&&instruction_hex=="01"+definition&&field::token_review::ownedPrivateCallShape(
        expected_zone,program_id,account_id,definition,definition,instruction_hex,field::token_review::kPrivateInitializeRoute)){
        signer=resolveSigningSource(walletRuntime(),account_id,field::AccountKind::Private,keycard_account_id_);
        private_initialize=signer&&*signer==field::SigningSource::Software;
    }
    if (scope.empty() || !signer || *signer != field::SigningSource::Software ||
        account_id == keycard_account_id_) return connectionRefusal("software_signer_required");
    field::TransactionRequest q;
    q.origin = field::TransactionOrigin::Wallet;
    q.kind = field::TransactionRequestKind::PublicProgramCallReview;
    q.caller_key = "wallet:token";
    q.module_name = "Field Wallet";
    q.wallet_storage_path = scope;
    q.account_id = account_id;
    q.account_kind = private_initialize?field::AccountKind::Private:field::AccountKind::Public;
    q.signing_source = *signer;
    q.program_zone_id = expected_zone;
    q.program_id = program_id;
    q.program_instruction_hex = instruction_hex;
    q.token_definition = definition;
    if(private_initialize){q.token_route=field::token_review::kPrivateInitializeRoute;q.token_private_recipient=definition;}
    // This only queues an intent; full source attestation and typed holdings
    // checks are performed at fee review and again before dispatch.
    if (!field::token_review::tokenTrustFromLookup(expected_zone,program_id,programRegistryLookup(q)) ||
        activeWalletScope() != scope || providerGrantZone() != expected_zone)
        return connectionRefusal("token_deployment_unverified");
    const auto created = transaction_state_.createProgramCallReview(q);
    if (!created.id) return connectionRefusal(created.code ? created.code : "request_failed");
    return nlohmann::json{{"ok",true},{"requestId",*created.id}}.dump();
}

std::string FieldWalletModule::provider_propose_program_call(
    const std::string& account_id, const std::string& expected_zone,
    const std::string& program_id, const std::string& payload)
{
    if (auto refused = refuseIfNotOperational("provider_propose_program_call"))
        return *refused;
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("provider_propose_program_call");
    if (sync_incomplete_)
        return syncIncompleteRefusal("provider_propose_program_call");
    if (!provider_state_.ready() || !transaction_state_.ready() ||
        !wallet_open_ || zone_bound_pending_reopen_)
        return connectionRefusal("provider_not_ready");
    const auto account_read = account_persistence_.read();
    if (!account_read.verified)
        return accountPersistenceRefusal("provider_propose_program_call", account_read.status);
    const auto caller = logos::currentCaller();
    if (!field::isDappCallerEligible(caller) ||
        field::isTrustedApprovalCaller(caller))
        return connectionRefusal("caller_not_eligible");
    const auto scope = activeWalletScope();
    const auto zone = verified_zone_id_;
    // The app names the zone it built the call for; it must be the wallet's
    // verified zone, and the grant must be bound to that same zone.
    if (scope.empty() || !field::isProgramCallId(zone) || expected_zone != zone)
        return connectionRefusal("program_zone_mismatch");
    if(field::token_review::associatedPrivateProposalPrefix(payload)){
        auto parsed=field::token_review::parseAssociatedPrivateProposal(payload);
        if(!parsed||program_id!=field::token_review::kAtaDeployment.program)return connectionRefusal("invalid_associated_private_token_call");
        return prepareAssociatedPrivateToken(account_id,zone,parsed->definition,
            parsed->route==field::token_review::kAssociatedForeignPrivateRoute?parsed->link:parsed->recipient,
            parsed->amount_le16,parsed->route,&caller);
    }
    if(field::token_review::associatedProposalPrefix(payload)){
        auto parsed=field::token_review::parseAssociatedProposal(account_id,program_id,payload);
        if(!parsed)return connectionRefusal("invalid_associated_token_call");
        return prepareAssociatedToken(*parsed,zone,&caller);
    }
    if(zone==field::token_review::kAtaDeployment.zone&&program_id==field::token_review::kAtaDeployment.program)
        return connectionRefusal("program_handled_by_wallet");
    if(field::token_review::foreignTokenProposalPrefix(payload)){
        const auto parsed=field::token_review::parseForeignTokenProposal(payload);
        if(!parsed)return connectionRefusal("invalid_token_call");
        return prepareForeignToken(account_id,zone,program_id,parsed->definition,parsed->receive_request,
            parsed->amount_le16,&caller,parsed->route);
    }
    const bool private_source=payload.starts_with("token-private-to-public-v1/")||payload.starts_with("token-private-to-owned-private-v1/");
    const bool private_dest=payload.starts_with("token-private-to-owned-private-v1/");
    const auto grant = [&]() {
        return field::authorizedGrant(caller, provider_state_.permissions(),
            account_id, private_source?field::Capability::TransactionPropose:field::Capability::PublicProgramPropose, scope, zone);
    };
    const auto approved = grant();
    if (!approved || approved->account_kind != (private_source?field::AccountKind::Private:field::AccountKind::Public))
        return connectionRefusal("permission_denied");
    // A versioned envelope keeps the selected definition out of the
    // program's ABI. Older wallets refuse the non-hex prefix.
    std::string definition, token_route, private_recipient;
    std::string instruction_hex=payload;
    const std::string_view private_prefix=private_source?
        (private_dest?"token-private-to-owned-private-v1/":"token-private-to-public-v1/"):
        "token-owned-private-v1/";
    if(payload.starts_with(private_prefix)) {
        const auto n=private_prefix.size();
        if(payload.size()!=n+64+1+98||payload[n+64]!='/')
            return connectionRefusal("invalid_token_call");
        definition=payload.substr(n,64);instruction_hex=payload.substr(n+65);
        private_recipient=instruction_hex.substr(2,64);
        token_route=private_source?(private_dest?field::token_review::kPrivateSourcePrivateRoute:
            field::token_review::kPrivateSourcePublicRoute):field::token_review::kOwnedPrivateRoute;
        if(!field::token_review::ownedPrivateCallShape(zone,program_id,account_id,private_recipient,definition,instruction_hex))
            return connectionRefusal("invalid_token_call");
        // Separate destination consent; a public program grant never grants
        // access to a private account. No ownership/readiness details if absent.
        if(!field::authorizedOwnedPrivateTokenProposal(caller,provider_state_.permissions(),
            account_id,private_recipient,scope,zone,private_source,!private_source||private_dest))return connectionRefusal("permission_denied");
        if(!private_source||private_dest){
            const auto owned=resolveSigningSource(walletRuntime(),private_recipient,field::AccountKind::Private,keycard_account_id_);
            if(!owned||*owned!=field::SigningSource::Software)return connectionRefusal("permission_denied");
        }
    } else if (payload.starts_with("token-v1/")) {
        if ((payload.size()!=140 && payload.size()!=172) || payload[73]!='/')
            return connectionRefusal("invalid_token_call");
        definition=payload.substr(9,64);
        instruction_hex=payload.substr(74);
        if (!field::token_review::parsePublicCall(account_id,program_id,definition,instruction_hex))
            return connectionRefusal("invalid_token_call");
    }
    if (const char* input = field::programCallRefusal(program_id, instruction_hex))
        return connectionRefusal(input);
    // Programs Field handles natively (trusted token deployments for this
    // zone) are never reviewed as opaque calls: no disguised token writes.
    if (definition.empty() && zone == field::kTokenDeployment.zone &&
        program_id == field::kTokenDeployment.program) return connectionRefusal("program_handled_by_wallet");
    if (const auto tokens = field::loadTokenProgramRegistry(instancePersistencePath()); definition.empty() && tokens)
        for (const auto& deployment : *tokens)
            if (deployment.zone_id == zone && deployment.program_id == program_id)
                return connectionRefusal("program_handled_by_wallet");
    const auto signing = resolveSigningSource(walletRuntime(), account_id,
        private_source?field::AccountKind::Private:field::AccountKind::Public, keycard_account_id_);
    if (!signing || *signing != field::SigningSource::Software ||
        account_id == keycard_account_id_)
        return connectionRefusal("signing_source_unavailable");
    if (!provider_state_.ready() || !wallet_open_ || sync_incomplete_ ||
        zone_bound_pending_reopen_ || activeWalletScope() != scope ||
        verified_zone_id_ != zone || !grant())
        return connectionRefusal("wallet_context_changed");
    field::TransactionRequest request;
    request.kind = field::TransactionRequestKind::PublicProgramCallReview;
    request.caller_key = approved->caller_key;
    request.module_name = caller.name;
    request.module_instance = caller.instance;
    request.wallet_storage_path = scope;
    request.account_id = account_id;
    request.account_kind = private_source?field::AccountKind::Private:field::AccountKind::Public;
    request.signing_source = field::SigningSource::Software;
    request.program_zone_id = zone;
    request.program_id = program_id;
    request.program_instruction_hex = instruction_hex;
    request.token_definition = definition;
    request.token_route=token_route;
    request.token_private_recipient=private_recipient;
    if (!definition.empty() && (!field::token_review::tokenTrustFromLookup(zone,program_id,programRegistryLookup(request)) ||
        !grant() || scope != activeWalletScope() || zone != providerGrantZone()))
        return connectionRefusal("token_deployment_unverified");
    if(!private_recipient.empty()){
        if(!field::authorizedOwnedPrivateTokenProposal(caller,provider_state_.permissions(),
               account_id,private_recipient,scope,zone,private_source,!private_source||private_dest)||
           activeWalletScope()!=scope||providerGrantZone()!=zone)
            return connectionRefusal("permission_denied");
    }
    const auto created = transaction_state_.createProgramCallReview(request);
    if (!created.id)
        return connectionRefusal(created.code ? created.code : "request_failed");
    return nlohmann::json{{"ok", true}, {"requestId", *created.id}}.dump();
}

// Read-only registry lookup for the requested program, through the same
// trusted get_account_public reader and context check as the artifact match.
// Registry status is reported beside artifactStatus, never merged into it:
// a registry entry is the author's claim about source and build.
field::ProgramRegistryLookup FieldWalletModule::programRegistryLookup(
    const field::TransactionRequest& request, field::DisplayProgramEvidenceCache* display_cache)
{
    const auto current = [this, &request]() {
        return wallet_open_ && !zone_bound_pending_reopen_ &&
            activeWalletScope() == request.wallet_storage_path &&
            verified_zone_id_ == request.program_zone_id;
    };
    const auto read = [this,display_cache](std::string_view account) -> std::optional<std::string> {
        const auto fetch=[this](const std::string& id)->std::optional<std::string>{
            logos::CallError error;
            const auto raw = walletRuntime().lez_core.get_account_public(id, &error);
            return error.ok() ? std::optional<std::string>(raw) : std::nullopt;
        };
        const std::string id(account);
        return display_cache ? display_cache->read(id,fetch) : fetch(id);
    };
    return field::lookupProgramRegistry(field::activeProgramRegistryPin(),
        request.program_zone_id, request.program_id, read, current);
}

nlohmann::json FieldWalletModule::programRegistryEvidence(
    const field::TransactionRequest& request)
{
    return field::programRegistryJson(field::activeProgramRegistryPin(),
        programRegistryLookup(request));
}

// Registered IDLs, content-addressed under the instance data folder
// (program-idl/<sha256>.json). Public program metadata, not wallet data: a
// file is used only if it still hashes to the on-chain reference.
std::optional<std::string> FieldWalletModule::storedProgramIdl(
    const field::RegistryContentRef& ref)
{
    if (ref.sha256 == field::token_review::kIdlSha256 &&
        !field::registeredIdlRefusal(ref,field::token_review::kReferenceIdl))
        return std::string(field::token_review::kReferenceIdl);
    if (instancePersistencePath().empty() || !field::isProgramIdentityHex(ref.sha256, 64) ||
        ref.size > field::kProgramIdlMaxBytes)
        return std::nullopt;
    const auto path = std::filesystem::path(instancePersistencePath()) / "program-idl" /
        (ref.sha256 + ".json");
    std::error_code error;
    const auto status = std::filesystem::symlink_status(path, error);
    if (error || !std::filesystem::is_regular_file(status) ||
        std::filesystem::file_size(path, error) != ref.size || error)
        return std::nullopt;
    std::ifstream in(path, std::ios::binary);
    std::string bytes(ref.size, '\0');
    if (!in.read(bytes.data(), static_cast<std::streamsize>(bytes.size())))
        return std::nullopt;
    if (field::registeredIdlRefusal(ref, bytes))
        return std::nullopt;
    return bytes;
}

bool FieldWalletModule::storeProgramIdl(const field::RegistryContentRef& ref,
                                        const std::string& bytes)
{
    if (field::registeredIdlRefusal(ref, bytes) || instancePersistencePath().empty())
        return false;
    if (storedProgramIdl(ref))
        return true;
    const std::filesystem::path anchor(instancePersistencePath());
    return field::writeFileDurablyUnder(anchor, anchor / "program-idl" / (ref.sha256 + ".json"),
                                        bytes) && storedProgramIdl(ref).has_value();
}

std::string FieldWalletModule::provider_attach_program_idl(
    uint64_t request_id, const std::string& idl_hex)
{
    if (auto refused = refuseIfNotOperational("provider_attach_program_idl"))
        return *refused;
    const auto idlRefusal = [](const char* code) {
        return diagnosticDump("attach_program_idl", nlohmann::json{{"ok", false}, {"code", code}});
    };
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("provider_attach_program_idl");
    if (sync_incomplete_)
        return syncIncompleteRefusal("provider_attach_program_idl");
    if (!provider_state_.ready() || !transaction_state_.ready() ||
        !wallet_open_ || zone_bound_pending_reopen_)
        return idlRefusal("provider_not_ready");
    const auto caller = logos::currentCaller();
    if (!field::isDappCallerEligible(caller) ||
        field::isTrustedApprovalCaller(caller))
        return idlRefusal("caller_not_eligible");
    const auto key = field::callerKey(caller);
    if (!key)
        return idlRefusal("caller_not_eligible");
    if (idl_hex.empty() || idl_hex.size() % 2 != 0 ||
        !field::isProgramIdentityHex(idl_hex, idl_hex.size()))
        return idlRefusal("program_idl_invalid");
    if (idl_hex.size() > 2 * field::kProgramIdlMaxBytes)
        return idlRefusal("program_idl_too_large");
    const auto scope = activeWalletScope();
    const auto zone = verified_zone_id_;
    // Only this app's own pending review, still authorized: no IDL is stored
    // for a request the app cannot see.
    const auto request = transaction_state_.find(request_id);
    if (!request || request->kind != field::TransactionRequestKind::PublicProgramCallReview ||
        request->status != field::TransactionRequestStatus::Pending ||
        request->caller_key != *key || request->wallet_storage_path != scope ||
        request->program_zone_id != zone ||
        !ownedPrivateProviderDestinationAllowed(caller,*request,scope,zone)||
        !field::authorizedGrant(caller, provider_state_.permissions(),
            request->account_id, request->account_kind==field::AccountKind::Private?field::Capability::TransactionPropose:field::Capability::PublicProgramPropose, scope, zone))
        return idlRefusal("request_not_found");
    std::string bytes;
    bytes.reserve(idl_hex.size() / 2);
    for (std::size_t i = 0; i < idl_hex.size(); i += 2)
        bytes.push_back(static_cast<char>(std::stoi(idl_hex.substr(i, 2), nullptr, 16)));
    const auto lookup = programRegistryLookup(*request);
    if (std::string_view(lookup.status) != "fresh" || !lookup.entry)
        return diagnosticDump("attach_program_idl", nlohmann::json{{"ok", false}, {"code", "registry_not_fresh"},
            {"registryStatus", lookup.status}});
    if (const char* refused = field::registeredIdlRefusal(lookup.entry->idl, bytes))
        return idlRefusal(std::string_view(refused) == "idl_too_large"
            ? "program_idl_too_large" : "program_idl_mismatch");
    if(!ownedPrivateProviderDestinationAllowed(caller,*request,scope,zone)||
       activeWalletScope()!=scope||providerGrantZone()!=zone||
       !field::authorizedGrant(caller,provider_state_.permissions(),request->account_id,
            request->account_kind==field::AccountKind::Private?field::Capability::TransactionPropose:field::Capability::PublicProgramPropose,scope,zone))return idlRefusal("request_not_found");
    if (!storeProgramIdl(lookup.entry->idl, bytes))
        return idlRefusal("program_idl_store_failed");
    return diagnosticDump("attach_program_idl", nlohmann::json{{"ok", true}, {"requestId", request_id},
        {"idlSha256", lookup.entry->idl.sha256}, {"idlSize", lookup.entry->idl.size}});
}

// Review the registry claim and exact instruction bytes for any program.
// No embedded artifact or app-specific decoder; never authorize execution.
std::string FieldWalletModule::approval_verify_program_source(
    std::uint64_t request_id)
{
    if (auto refused = refuseIfNotOperational("approval_verify_program_source"))
        return *refused;
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("approval_verify_program_source");
    if (!field::isTrustedApprovalCaller(logos::currentCaller()))
        return connectionRefusal("approval_not_authorized");
    const auto request = transaction_state_.find(request_id);
    if (!request || request->kind != field::TransactionRequestKind::PublicProgramCallReview ||
        !(field::isProviderRequestForStorage(*request, activeWalletScope()) ||
          (field::walletTokenRequest(*request) && field::isWalletRequestForStorage(*request,activeWalletScope()))) ||
        request->program_zone_id != verified_zone_id_)
        return connectionRefusal("request_not_found");
    if(field::associatedPrivateTokenRequest(*request)){
        using namespace field;
        const auto& q=*request;const bool foreign=q.token_route==token_review::kAssociatedForeignPrivateRoute;
        auto out=token_review::associatedPrivatePresentation(q.token_route,q.account_id,q.token_private_recipient,q.token_definition,q.program_instruction_hex.substr(194));
        const auto current=[&](){return associatedPrivateContext(q,false);};
        // Report only fixed categories, never an RPC diagnostic or private request.
        const auto refusal=[&](const char* code){
            return nlohmann::json{{"ok",false},{"code",code},{"requestId",request_id},{"programId",q.program_id},
                {"zoneId",q.program_zone_id},{"executionAuthorized",false}}.dump();
        };
        if(foreign&&!current())return refusal("associated_source_context_unverified");
        auto read=[&](std::string_view id)->std::optional<std::string>{
            if(!current())return std::nullopt;logos::CallError e;auto raw=walletRuntime().lez_core.get_account_public(std::string(id),&e);
            return e.ok()&&current()?std::optional<std::string>(raw):std::nullopt;
        };
        FieldSessionStatus receive_status=FIELD_SESSION_INVALID_INPUT;
        const auto foreign_evidence=foreign&&current()?walletRuntime().lez_core.verifyForeignTokenReceiveRequest(q.token_receive_request,q.token_definition,&receive_status):std::optional<nlohmann::json>{};
        if(foreign&&!current())return refusal("associated_source_context_unverified");
        if(token_review::recipientVerificationPending(foreign_evidence))return token_review::recipientVerificationPendingResponse();
        const bool verified_foreign=foreign_evidence&&foreign_evidence->value("recipient",std::string{})==q.token_private_recipient&&
            foreign_evidence->value("requestHash",std::string{})==q.token_receive_request_sha256;
        if(foreign&&!verified_foreign)return refusal(receive_status==FIELD_SESSION_NETWORK?"associated_source_recipient_network_unavailable":receive_status==FIELD_SESSION_MISSING_HISTORY?"associated_source_recipient_history_unavailable":"associated_source_recipient_unverified");
        // Check the resumable recipient history first. A pending slice cannot
        // authorize anything and need not repeat both outer attestations; a
        // completed slice still performs all evidence checks below.
        const auto token=token_review::verifyCanonicalTokenTrust(q.program_zone_id,kTokenDeployment.program,read,current);
        if(foreign&&!current())return refusal("associated_source_context_unverified");
        if(foreign&&!token)return refusal("associated_source_token_unverified");
        ProgramRegistryLookup checked_ata_registry;
        const auto ata=token_review::verifyAtaTrust(read,current,nullptr,&checked_ata_registry);
        if(foreign&&!current())return refusal("associated_source_context_unverified");
        if(foreign&&!ata)return refusal("associated_source_ata_unverified");
        const auto raw=current()?walletRuntime().lez_core.getAssociatedPublicHolding(q.account_id,q.token_definition):std::optional<std::string>{};
        const auto holding=inspectTokenHolding(raw.value_or(std::string{}),q.token_definition,std::string(kTokenDeployment.program));
        if(foreign&&!current())return refusal("associated_source_context_unverified");
        if(foreign&&holding.status!="initialized")return refusal("associated_source_holding_unverified");
        if(foreign&&!walletRuntime().lez_core.associatedPrivateTokenRuntimeAvailable())return refusal("associated_source_runtime_unavailable");
        // The exact post-ELF registry observation was checked against its
        // pre-read by verifyAtaTrust; don't issue three identical reads
        // solely to present that evidence. The fee path re-verifies it.
        const auto registry=programRegistryJson(activeProgramRegistryPin(),
            foreign?checked_ata_registry:programRegistryLookup(q));
        if(foreign&&!current())return refusal("associated_source_context_unverified");
        const bool ready=token&&ata&&holding.status=="initialized"&&current()&&(!foreign||verified_foreign)&&
            walletRuntime().lez_core.associatedPrivateTokenRuntimeAvailable();
        out.update(nlohmann::json{{"ok",true},{"requestId",request_id},{"accountId",q.account_id},{"zoneId",q.program_zone_id},{"programId",q.program_id},
            {"associatedPrivateTokenReviewAvailable",ready},{"ownedPrivateReviewAvailable",ready},{"publicationAvailable",false},
            {"publicationBlocker",ready?"owned_private_token_dedicated_review_required":"associated_private_token_context_unverified"},{"executionAuthorized",false},
            {"artifactStatus",ata?"deployment_image_verified":"unverified"},{"registry",registry},
            {"tokenTrust",token?token_review::tokenTrustJson(token->trust,q.program_zone_id,kTokenDeployment.program):nlohmann::json(nullptr)},
            {"ataTrust",ata?token_review::ataTrustPresentation(*ata):nlohmann::json(nullptr)},
            {"effectPreview",{{"decodeStatus","decoded"},{"instructionHex",q.program_instruction_hex},{"effectScope",q.token_route}}},
            {"feeEstimate",nullptr}});
        if(foreign&&verified_foreign){out["tokenReceiveRequestSha256"]=q.token_receive_request_sha256;out["recipientInitializationTx"]=foreign_evidence->value("initTx",std::string{});
            out["recipientInitializationPayer"]=foreign_evidence->value("initPayer",std::string{});}
        return out.dump();
    }
    if(const auto call=field::associatedTokenCall(*request)){
        auto out=field::token_review::associatedPresentation(*call);
        const auto current=[&](){return programApprovalContext(*request);};
        auto read=[&](std::string_view id)->std::optional<std::string>{
            if(!current())return std::nullopt;logos::CallError e;auto raw=walletRuntime().lez_core.get_account_public(std::string(id),&e);
            return e.ok()&&current()?std::optional<std::string>(raw):std::nullopt;
        };
        const auto token=field::token_review::verifyCanonicalTokenTrust(request->program_zone_id,field::kTokenDeployment.program,read,current);
        const auto ata=field::token_review::verifyAtaTrust(read,current);
        const auto plan=field::token_review::associatedPlan(*call);
        auto holding_read=[&](std::string_view id)->std::optional<std::string>{
            if(!current()||!plan)return std::nullopt;
            if(call->source_kind=="associated"&&id==plan->source_holding)return walletRuntime().lez_core.getAssociatedPublicHolding(call->owner,call->definition);
            if(call->destination_kind=="associated"&&id==plan->destination_holding)return walletRuntime().lez_core.getAssociatedPublicHolding(call->destination_owner,call->definition);
            return read(id);
        };
        const auto owner_authority=call->destination_kind=="associated"&&current()?walletRuntime().lez_core.getAssociatedOwnerAuthority(call->destination_owner):
            std::optional<field::token_review::AssociatedOwnerAuthority>{};
        if(call->destination_kind=="associated"&&!owner_authority)
            return nlohmann::json{{"ok",false},{"code","recipient_owner_authority_unverified"},{"ownerSemantics","raw_holding_required"}}.dump();
        const auto state=field::token_review::observeAssociatedStates(*call,holding_read);
        const auto ready=token&&ata&&state&&current()&&walletRuntime().lez_core.associatedTokenRuntimeAvailable();
        out.update(nlohmann::json{{"ok",true},{"requestId",request_id},{"accountId",request->account_id},{"zoneId",request->program_zone_id},
            {"programId",request->program_id},{"associatedTokenReviewAvailable",ready},{"publicationAvailable",ready},
            {"publicationBlocker",ready?"":"associated_token_context_unverified"},{"executionAuthorized",false},
            {"artifactStatus",ata?"deployment_image_verified":"unverified"},
            {"registry",field::programRegistryJson(field::activeProgramRegistryPin(),programRegistryLookup(*request))},
            {"tokenTrust",token?field::token_review::tokenTrustJson(token->trust,request->program_zone_id,field::kTokenDeployment.program):nlohmann::json(nullptr)},
            {"ataTrust",ata?field::token_review::ataTrustPresentation(*ata):nlohmann::json(nullptr)},
            {"effectPreview",{{"decodeStatus","decoded"},{"instructionHex",request->program_instruction_hex},{"effectScope",field::token_review::kAtaRoute}}},
            {"feeEstimate",nullptr},{"feeEstimateUnavailable",ready?"check_fee_required":"associated_token_context_unverified"}});
        return out.dump();
    }
    auto lookup = programRegistryLookup(*request);
    std::optional<field::token_review::TokenAttestation> token_attestation;
    const auto ref = field::token_review::referenceIdlRef();
    std::optional<std::string> idl;
    const bool async=field::foreignPrivateTokenRequest(*request), link=field::receiveLinkTokenRequest(*request);
    const auto current = [&](){return async||link?asyncTokenContext(*request,false):field::ownedPrivateTokenRequest(*request)
        ? ownedPrivateTokenApprovalContext(*request,false) : programApprovalContext(*request);};
    const auto foreign_evidence=async&&current()?walletRuntime().lez_core.verifyForeignTokenReceiveRequest(
        request->token_receive_request,request->token_definition):std::optional<nlohmann::json>{};
    if(current()&&field::token_review::recipientVerificationPending(foreign_evidence))return field::token_review::recipientVerificationPendingResponse();
    const bool foreign_verified=foreign_evidence&&foreign_evidence->value("recipient",std::string{})==request->token_private_recipient&&
        foreign_evidence->value("requestHash",std::string{})==request->token_receive_request_sha256;
    if (!request->token_definition.empty() && current()) {
        const auto read = [&](std::string_view id)->std::optional<std::string>{
            if (!current()) return std::nullopt;
            logos::CallError error;
            const auto raw=walletRuntime().lez_core.get_account_public(std::string(id),&error);
            return error.ok() && current()?std::optional<std::string>(raw):std::nullopt;
        };
        token_attestation=field::token_review::verifyCanonicalTokenTrust(
            request->program_zone_id,request->program_id,read,current);
        if (token_attestation) {
            lookup=token_attestation->lookup;
            idl=std::string(field::token_review::kReferenceIdl);
        }
    } else if (std::string_view(lookup.status) == "fresh" && lookup.entry)
        idl = storedProgramIdl(lookup.entry->idl);
    auto registry = field::programRegistryJson(field::activeProgramRegistryPin(), lookup);
    const bool field_idl=token_attestation && token_attestation->trust.category==field::token_review::kMutableTestnet;
    const auto preview = field::programIdlPreview(lookup, idl, request->program_instruction_hex,
                                                  field_idl?&ref:nullptr);
    const auto decoded = preview.value("decodeStatus", std::string{});
    const auto session = publicAdapterBlocker(testnetSubmissionEnvironment(
        walletRuntime(), wallet_open_, current_config_path_, current_storage_path_, verified_zone_id_),
        wallet_open_ && !zone_bound_pending_reopen_ && !sync_incomplete_ && provider_state_.ready());
    const std::string blocker = session ? session :
        field::typedPrivateDeliveryRequest(*request) ? "owned_private_token_dedicated_review_required" :
        !programApprovalContext(*request) ? "account_or_grant_unavailable" :
        (!request->token_definition.empty() && !token_attestation) ? "token_deployment_unverified" :
        (!lookup.live_image.empty() && !lookup.immutable && !field_idl) ? "program_mutable" :
        (request->token_definition.empty() && lookup.live_image == field::kTokenDeployment.image) ?
            "program_handled_by_wallet" :
        decoded != "decoded" ? decoded : "";
    // Legacy availability means eligible for unsigned fee review only.
    const bool available = blocker.empty();
    const bool private_available = !session && field::typedPrivateDeliveryRequest(*request) &&
        current() && (!async||foreign_verified)&&token_attestation.has_value()&&
        (!(async||link)||walletRuntime().lez_core.foreignTokenRuntimeAvailable());
    nlohmann::json out{{"ok", true}, {"requestId", request_id},
        {"accountId", request->account_id},
        {"zoneId", request->program_zone_id},
        {"programId", request->program_id},
        {"tokenDefinition", request->token_definition},
        {"tokenRoute", request->token_route},
        {"tokenPrivateRecipient", request->token_private_recipient},
        {"ownedPrivateReviewAvailable", private_available},
        {"tokenAmountLe16", private_available ? request->program_instruction_hex.substr(66) : ""},
        {"artifactStatus", token_attestation?"field_source_match":"registry_only"}, {"registry", std::move(registry)},
        {"tokenTrust",token_attestation?field::token_review::tokenTrustJson(token_attestation->trust,request->program_zone_id,request->program_id):nlohmann::json(nullptr)},
        {"sourceRebuild", {{"status", token_attestation?"recorded_match":"none"}, {"localRebuild", false}}},
        {"effectPreview", preview},
        {"executionAuthorized", false},
        {"publicationAvailable", available},
        {"publicationBlocker", blocker},
        {"feeEstimate", nullptr},
        {"feeEstimateUnavailable", available?"check_fee_required":blocker}};
    if(async&&foreign_verified){
        out["asyncDeliveryRisk"]=true;
        out["deliveryMode"]=request->account_kind==field::AccountKind::Private?"sealed":"clear";
        out["tokenReceiveRequestSha256"]=request->token_receive_request_sha256;
        out["recipientInitializationTx"]=foreign_evidence->value("initTx",std::string{});
        out["recipientInitializationPayer"]=foreign_evidence->value("initPayer",std::string{});
    }
    if(link)out["initializationPrivacyLink"]=true;
    return out.dump();
}

// This separate entry point never calls the signing public dry run in Core.
// Only the compiled package-controlled quote executable can measure the exact
// reviewed on-chain program. Experimental builds without it fail closed.
bool FieldWalletModule::programApprovalContext(const field::TransactionRequest& q) const
{
    if(!wallet_open_||zone_bound_pending_reopen_||sync_incomplete_||!provider_state_.ready()||
       q.kind!=field::TransactionRequestKind::PublicProgramCallReview||(!q.token_route.empty()&&!field::associatedTokenRequest(q))||
       q.status!=field::TransactionRequestStatus::Pending||(q.origin!=field::TransactionOrigin::Provider&&!field::walletTokenRequest(q))||
       q.wallet_storage_path!=activeWalletScope()||q.program_zone_id!=providerGrantZone()||
       q.signing_source!=field::SigningSource::Software||q.account_id==keycard_account_id_||
       !account_persistence_.read().verified) return false;
    if (!field::walletTokenRequest(q)) {
        logos::LogosCaller target;target.kind=logos::CallerKind::Module;
        target.name=q.module_name;target.instance=q.module_instance;
        auto key=field::callerKey(target);
        if(!key||*key!=q.caller_key)return false;
        auto grant=field::authorizedGrant(target,provider_state_.permissions(),q.account_id,
            field::Capability::PublicProgramPropose,q.wallet_storage_path,q.program_zone_id);
        if(!grant||grant->account_kind!=field::AccountKind::Public)return false;
    }
    auto now=transaction_state_.find(q.id);
    return now&&now->status==field::TransactionRequestStatus::Pending&&
        now->caller_key==q.caller_key&&now->account_id==q.account_id&&
        now->wallet_storage_path==q.wallet_storage_path&&now->program_zone_id==q.program_zone_id&&
        now->program_id==q.program_id&&now->token_definition==q.token_definition&&
        now->origin==q.origin&&now->program_instruction_hex==q.program_instruction_hex&&now->associated_token_payload==q.associated_token_payload;
}

std::optional<nlohmann::json> FieldWalletModule::associatedRecipient(const std::string& owner,const std::string& zone,
    const std::string& program,const std::string& definition,const std::string& kind)
{
    using namespace field;
    if(!wallet_open_||sync_incomplete_||zone_bound_pending_reopen_||zone!=providerGrantZone()||
       zone!=token_review::kAtaDeployment.zone||program!=kTokenDeployment.program||
       !isProgramCallId(owner)||!isProgramCallId(definition)||owner==definition||owner==program||owner==token_review::kAtaDeployment.program||
       (kind!="associated"&&kind!="direct"&&kind!="holding"))return std::nullopt;
    const auto scope=activeWalletScope();
    auto current=[&](){return wallet_open_&&!sync_incomplete_&&!zone_bound_pending_reopen_&&activeWalletScope()==scope&&providerGrantZone()==zone;};
    auto read=[&](std::string_view id)->std::optional<std::string>{
        if(!current())return std::nullopt;logos::CallError e;auto raw=walletRuntime().lez_core.get_account_public(std::string(id),&e);
        return e.ok()&&current()?std::optional<std::string>(raw):std::nullopt;
    };
    logos::CallError e;auto owned=loadOwnedAccounts(walletRuntime(),e,keycard_account_id_);
    if(!e.ok()||!owned)return std::nullopt;
    auto local=findOwnedAccount(*owned,owner);if(local&&local->account_kind!=AccountKind::Public)return std::nullopt;
    auto def=read(definition);if(!def||!discoverTokenDefinition(*def,program)||!token_review::verifyCanonicalTokenTrust(zone,program,read,current)||
       !token_review::verifyAtaTrust(read,current))return std::nullopt;
    std::optional<token_review::AssociatedOwnerAuthority> authority;
    if(kind=="associated"){
        authority=walletRuntime().lez_core.getAssociatedOwnerAuthority(owner);
        if(!authority||!current())return nlohmann::json{{"ok",false},{"code","recipient_owner_authority_unverified"},{"ownerSemantics","raw_holding_required"}};
    }
    auto id=kind=="associated"?token_review::associatedHoldingId(owner,definition):std::optional<std::string>(owner);
    if(!id||*id==definition||*id==program||*id==token_review::kAtaDeployment.program||
       (kind=="associated"&&*id==owner))return std::nullopt;
    auto raw=kind=="associated"?walletRuntime().lez_core.getAssociatedPublicHolding(owner,definition):read(*id);
    auto h=inspectTokenHolding(raw.value_or(std::string{}),definition,program);
    if(!current())return std::nullopt;
    nlohmann::json out={{"ok",true},{"ownerAccountId",kind=="holding"?"":owner},{"holdingAccountId",*id},{"holdingKind",kind},
      {"holdingStatus",h.status},{"zoneId",zone},{"programId",program},{"definitionId",definition}};
    if(h.balance_raw)out["balanceRaw"]=*h.balance_raw;
    if(authority){out["ownerSemantics"]="verified_public_owner";out["ownerAuthorityKind"]=authority->kind;}
    return out;
}

std::string FieldWalletModule::wallet_resolve_associated_token_recipient(const std::string& owner,const std::string& zone,
    const std::string& token_program,const std::string& definition,const std::string& kind)
{
    if(auto refused=refuseIfNotOperational("wallet_resolve_associated_token_recipient"))return *refused;
    if(!field::isTrustedApprovalCaller(logos::currentCaller()))return connectionRefusal("approval_not_authorized");
    field::ExclusiveOperation exclusive(transaction_state_);if(!exclusive.acquired())return operationInProgressRefusal("wallet_resolve_associated_token_recipient");
    auto result=associatedRecipient(owner,zone,token_program,definition,kind);
    return result?result->dump():connectionRefusal("associated_recipient_unverified");
}

std::string FieldWalletModule::prepareAssociatedToken(const field::token_review::AssociatedCall& call,const std::string& zone,
    const logos::LogosCaller* caller)
{
    using namespace field;
    const auto scope=activeWalletScope();const auto plan=token_review::associatedPlan(call);
    if(!plan||scope.empty()||!wallet_open_||sync_incomplete_||zone_bound_pending_reopen_||zone!=providerGrantZone()||
       zone!=token_review::kAtaDeployment.zone||!transaction_state_.ready()||!account_persistence_.read().verified)
        return connectionRefusal("associated_token_context_unverified");
    if(!walletRuntime().lez_core.associatedTokenRuntimeAvailable())return connectionRefusal("associated_token_runtime_unavailable");
    auto signer=resolveSigningSource(walletRuntime(),call.owner,AccountKind::Public,keycard_account_id_);
    if(!signer||*signer!=SigningSource::Software||call.owner==keycard_account_id_)return connectionRefusal("software_signer_required");
    auto current=[&](){
        if(!wallet_open_||sync_incomplete_||zone_bound_pending_reopen_||scope!=activeWalletScope()||zone!=providerGrantZone())return false;
        if(!caller)return true;
        auto key=field::callerKey(*caller);return key&&token_review::authorizedAssociatedTokenSource(provider_state_.permissions(),*key,call,scope,zone);
    };
    if(!current())return connectionRefusal("permission_denied");
    auto read=[&](std::string_view id)->std::optional<std::string>{
        if(!current())return std::nullopt;logos::CallError e;auto raw=walletRuntime().lez_core.get_account_public(std::string(id),&e);
        return e.ok()&&current()?std::optional<std::string>(raw):std::nullopt;
    };
    auto holding_read=[&](std::string_view id)->std::optional<std::string>{
        if(!current())return std::nullopt;
        if(call.source_kind=="associated"&&id==plan->source_holding)return walletRuntime().lez_core.getAssociatedPublicHolding(call.owner,call.definition);
        if(call.destination_kind=="associated"&&id==plan->destination_holding)return walletRuntime().lez_core.getAssociatedPublicHolding(call.destination_owner,call.definition);
        return read(id);
    };
    if(!token_review::verifyCanonicalTokenTrust(zone,kTokenDeployment.program,read,current)||!token_review::verifyAtaTrust(read,current)||
       !token_review::observeAssociatedStates(call,holding_read)||!current())return connectionRefusal("associated_token_state_unverified");
    if(call.operation=="transfer"){
        const auto result=associatedRecipient(call.destination_owner,zone,std::string(kTokenDeployment.program),call.definition,call.destination_kind);
        if(result&&!result->value("ok",false))return result->dump();
        if(!result||result->value("holdingStatus",std::string{})!="initialized"||
           result->value("holdingAccountId",std::string{})!=plan->destination_holding)return connectionRefusal("associated_recipient_unverified");
    }
    TransactionRequest q;
    q.origin=caller?TransactionOrigin::Provider:TransactionOrigin::Wallet;q.kind=TransactionRequestKind::PublicProgramCallReview;
    q.caller_key=caller?field::callerKey(*caller).value_or(""):"wallet:token";
    q.module_name=caller?caller->name:"Field Wallet";q.module_instance=caller?caller->instance:"";
    q.wallet_storage_path=scope;q.account_id=call.owner;q.account_kind=AccountKind::Public;q.signing_source=*signer;
    q.program_zone_id=zone;q.program_id=plan->call.actor_program_ids[0];q.program_instruction_hex=loaderBytesHex(plan->call.message);
    q.token_definition=call.definition;q.token_route=token_review::kAtaRoute;q.associated_token_payload=*token_review::associatedProposal(call);
    if(!associatedTokenRequest(q)||!current())return connectionRefusal("associated_token_context_unverified");
    const auto created=transaction_state_.createProgramCallReview(q);
    return created.id?nlohmann::json{{"ok",true},{"requestId",*created.id}}.dump():connectionRefusal(created.code?created.code:"request_failed");
}

std::string FieldWalletModule::prepareAssociatedPrivateToken(const std::string& owner,const std::string& zone,const std::string& definition,
    const std::string& recipient_or_link,const std::string& amount,const std::string& route,const logos::LogosCaller* caller)
{
    using namespace field;
    const bool foreign=route==token_review::kAssociatedForeignPrivateRoute;
    if(!foreign&&route!=token_review::kAssociatedOwnedPrivateRoute)return connectionRefusal("invalid_associated_private_token_call");
    const auto scope=activeWalletScope();
    if(scope.empty()||!wallet_open_||sync_incomplete_||zone_bound_pending_reopen_||zone!=providerGrantZone()||
       zone!=token_review::kAtaDeployment.zone||!transaction_state_.ready()||!account_persistence_.read().verified||
       !walletRuntime().lez_core.associatedPrivateTokenRuntimeAvailable())return connectionRefusal("associated_private_token_unavailable");
    auto signer=resolveSigningSource(walletRuntime(),owner,AccountKind::Public,keycard_account_id_);
    if(!signer||*signer!=SigningSource::Software||owner==keycard_account_id_)return connectionRefusal("software_signer_required");
    auto base_current=[&](){
        if(!wallet_open_||sync_incomplete_||zone_bound_pending_reopen_||scope!=activeWalletScope()||zone!=providerGrantZone())return false;
        if(!caller)return true;auto key=field::callerKey(*caller);
        return key&&authorizedForeignPrivateTokenSource(provider_state_.permissions(),*key,owner,scope,zone,false);
    };
    if(!base_current())return connectionRefusal("permission_denied");
    std::string recipient=recipient_or_link;
    if(foreign){
        if(!token_review::foreignTokenReceiveRequestSyntax(recipient_or_link))return connectionRefusal("invalid_token_receive_request");
        const auto evidence=walletRuntime().lez_core.verifyForeignTokenReceiveRequest(recipient_or_link,definition);
        if(base_current()&&token_review::recipientVerificationPending(evidence))return token_review::recipientVerificationPendingResponse();
        if(!evidence||evidence->value("requestHash",std::string{})!=sha256Hex(recipient_or_link)||!base_current())return connectionRefusal("token_receive_request_unverified");
        recipient=evidence->value("recipient",std::string{});
        if(!isProgramCallId(recipient)||resolveSigningSource(walletRuntime(),recipient,AccountKind::Private,keycard_account_id_)||
           resolveSigningSource(walletRuntime(),recipient,AccountKind::Public,keycard_account_id_))return connectionRefusal("recipient_unverified");
    }else{
        if(caller&&!authorizedOwnedPrivateTokenProposal(*caller,provider_state_.permissions(),owner,recipient,scope,zone,false,true))
            return connectionRefusal("permission_denied");
        auto owned=resolveSigningSource(walletRuntime(),recipient,AccountKind::Private,keycard_account_id_);
        if(!owned||*owned!=SigningSource::Software||!privateStateSynced())return connectionRefusal("private_recipient_unverified");
    }
    const auto instruction=token_review::associatedPrivateInstruction(owner,recipient,definition,amount);
    const auto source=token_review::associatedHoldingId(owner,definition);
    if(!instruction||!source)return connectionRefusal("invalid_associated_private_token_call");
    auto read=[&](std::string_view id)->std::optional<std::string>{
        if(!base_current())return std::nullopt;logos::CallError e;auto raw=walletRuntime().lez_core.get_account_public(std::string(id),&e);
        return e.ok()&&base_current()?std::optional<std::string>(raw):std::nullopt;
    };
    auto raw=walletRuntime().lez_core.getAssociatedPublicHolding(owner,definition);
    auto holding=inspectTokenHolding(raw.value_or(std::string{}),definition,std::string(kTokenDeployment.program));
    auto def=read(definition);
    if(holding.status!="initialized"||!holding.balance_raw||!def||!discoverTokenDefinition(*def,std::string(kTokenDeployment.program))||
       !token_review::verifyCanonicalTokenTrust(zone,kTokenDeployment.program,read,base_current)||!token_review::verifyAtaTrust(read,base_current)||
       !base_current())return connectionRefusal("associated_token_state_unverified");
    TransactionRequest q;q.origin=caller?TransactionOrigin::Provider:TransactionOrigin::Wallet;q.kind=TransactionRequestKind::PublicProgramCallReview;
    q.caller_key=caller?field::callerKey(*caller).value_or(""):"wallet:token";q.module_name=caller?caller->name:"Field Wallet";q.module_instance=caller?caller->instance:"";
    q.wallet_storage_path=scope;q.account_id=owner;q.account_kind=AccountKind::Public;q.signing_source=*signer;
    q.program_zone_id=zone;q.program_id=std::string(token_review::kAtaDeployment.program);q.program_instruction_hex=*instruction;
    q.token_definition=definition;q.token_route=route;q.token_private_recipient=recipient;
    if(foreign){q.token_receive_request=recipient_or_link;q.token_receive_request_sha256=sha256Hex(recipient_or_link);}
    if(!associatedPrivateTokenRequest(q)||!base_current()||(!foreign&&caller&&!authorizedOwnedPrivateTokenProposal(*caller,provider_state_.permissions(),owner,recipient,scope,zone,false,true)))
        return connectionRefusal("associated_private_token_context_unverified");
    const auto created=transaction_state_.createProgramCallReview(q);
    return created.id?nlohmann::json{{"ok",true},{"requestId",*created.id}}.dump():connectionRefusal(created.code?created.code:"request_failed");
}

std::string FieldWalletModule::wallet_prepare_associated_private_token_call(const std::string& owner,const std::string& zone,
    const std::string& token_program,const std::string& definition,const std::string& recipient_or_link,const std::string& amount,const std::string& route){
    if(auto refused=refuseIfNotOperational("wallet_prepare_associated_private_token_call"))return *refused;
    if(!field::isTrustedApprovalCaller(logos::currentCaller()))return connectionRefusal("approval_not_authorized");
    field::ExclusiveOperation exclusive(transaction_state_);if(!exclusive.acquired())return operationInProgressRefusal("wallet_prepare_associated_private_token_call");
    if(token_program!=field::kTokenDeployment.program)return connectionRefusal("associated_token_program_unverified");
    return prepareAssociatedPrivateToken(owner,zone,definition,recipient_or_link,amount,route,nullptr);
}

bool FieldWalletModule::associatedPrivateContext(const field::TransactionRequest& q,bool allow_preview) const{
    using namespace field;
    if(!associatedPrivateTokenRequest(q)||!wallet_open_||sync_incomplete_||zone_bound_pending_reopen_||!provider_state_.ready()||
       q.wallet_storage_path!=activeWalletScope()||q.program_zone_id!=providerGrantZone()||q.account_id==keycard_account_id_||!account_persistence_.read().verified)return false;
    if(q.origin==TransactionOrigin::Provider){
        logos::LogosCaller app;app.kind=logos::CallerKind::Module;app.name=q.module_name;app.instance=q.module_instance;
        auto key=field::callerKey(app);
        if(!key||*key!=q.caller_key||!authorizedForeignPrivateTokenSource(provider_state_.permissions(),*key,q.account_id,q.wallet_storage_path,q.program_zone_id,false))return false;
        if(q.token_route==token_review::kAssociatedOwnedPrivateRoute&&!authorizedOwnedPrivateTokenProposal(app,provider_state_.permissions(),
            q.account_id,q.token_private_recipient,q.wallet_storage_path,q.program_zone_id,false,true))return false;
    }
    auto now=transaction_state_.find(q.id);
    return now&&(now->status==TransactionRequestStatus::Pending||(allow_preview&&now->status==TransactionRequestStatus::Executing&&now->private_token_preview))&&
        now->caller_key==q.caller_key&&now->origin==q.origin&&now->wallet_storage_path==q.wallet_storage_path&&now->account_id==q.account_id&&
        now->program_zone_id==q.program_zone_id&&now->program_id==q.program_id&&now->token_route==q.token_route&&
        now->token_definition==q.token_definition&&now->token_private_recipient==q.token_private_recipient&&
        now->program_instruction_hex==q.program_instruction_hex&&now->token_receive_request==q.token_receive_request&&
        now->token_receive_request_sha256==q.token_receive_request_sha256;
}

std::string FieldWalletModule::wallet_prepare_associated_token_call(const std::string& owner,const std::string& zone,
    const std::string& token_program,const std::string& definition,const std::string& operation,
    const std::string& source_kind,const std::string& destination_kind,const std::string& destination_owner,const std::string& amount)
{
    if(auto refused=refuseIfNotOperational("wallet_prepare_associated_token_call"))return *refused;
    if(!field::isTrustedApprovalCaller(logos::currentCaller()))return connectionRefusal("approval_not_authorized");
    field::ExclusiveOperation exclusive(transaction_state_);if(!exclusive.acquired())return operationInProgressRefusal("wallet_prepare_associated_token_call");
    if(token_program!=field::kTokenDeployment.program)return connectionRefusal("associated_token_program_unverified");
    return prepareAssociatedToken({owner,definition,operation,source_kind,destination_kind,destination_owner,amount},zone,nullptr);
}

std::string FieldWalletModule::wallet_prepare_owned_private_token_call(
    const std::string& account_id,const std::string& expected_zone,const std::string& program_id,
    const std::string& definition,const std::string& recipient,const std::string& amount_le16_hex)
{
    if (auto refused = refuseIfNotOperational("wallet_prepare_owned_private_token_call")) return *refused;
    if(!field::isTrustedApprovalCaller(logos::currentCaller()))return connectionRefusal("approval_not_authorized");
    field::ExclusiveOperation exclusive(transaction_state_);
    if(!exclusive.acquired())return operationInProgressRefusal("wallet_prepare_owned_private_token_call");
    const auto instruction="02"+recipient+amount_le16_hex;
    if(!wallet_open_||sync_incomplete_||zone_bound_pending_reopen_||!provider_state_.ready()||
       !transaction_state_.ready()||!account_persistence_.read().verified||
       expected_zone!=providerGrantZone()||!field::token_review::ownedPrivateCallShape(
            expected_zone,program_id,account_id,recipient,definition,instruction))
        return connectionRefusal("token_context_unverified");
    const auto scope=activeWalletScope();
    auto source=resolveSigningSource(walletRuntime(),account_id,field::AccountKind::Public,keycard_account_id_);
    bool private_source=false;
    if(!source){source=resolveSigningSource(walletRuntime(),account_id,field::AccountKind::Private,keycard_account_id_);
        private_source=true;}
    auto dest=resolveSigningSource(walletRuntime(),recipient,field::AccountKind::Private,keycard_account_id_);
    if(scope.empty()||!source||*source!=field::SigningSource::Software||
       (!private_source&&(!dest||*dest!=field::SigningSource::Software))||
       (dest&&*dest!=field::SigningSource::Software)||account_id==keycard_account_id_)
        return connectionRefusal("token_owned_accounts_required");
    field::TransactionRequest q;
    q.origin=field::TransactionOrigin::Wallet;q.kind=field::TransactionRequestKind::PublicProgramCallReview;
    q.caller_key="wallet:token";q.module_name="Field Wallet";q.wallet_storage_path=scope;
    q.account_id=account_id;q.account_kind=private_source?field::AccountKind::Private:field::AccountKind::Public;q.signing_source=*source;
    q.program_zone_id=expected_zone;q.program_id=program_id;q.program_instruction_hex=instruction;
    q.token_definition=definition;q.token_route=private_source?(dest?field::token_review::kPrivateSourcePrivateRoute:field::token_review::kPrivateSourcePublicRoute):field::token_review::kOwnedPrivateRoute;q.token_private_recipient=recipient;
    if(!field::token_review::tokenTrustFromLookup(expected_zone,program_id,programRegistryLookup(q))||
       scope!=activeWalletScope()||expected_zone!=providerGrantZone())
        return connectionRefusal("token_deployment_unverified");
    const auto created=transaction_state_.createProgramCallReview(q);
    if(!created.id)return connectionRefusal(created.code?created.code:"request_failed");
    return nlohmann::json{{"ok",true},{"requestId",*created.id}}.dump();
}

std::string FieldWalletModule::prepareForeignToken(const std::string& account,const std::string& zone,
    const std::string& program,const std::string& definition,const std::string& link,const std::string& amount,
    const logos::LogosCaller* caller,std::string_view route)
{
    const auto scope=activeWalletScope();
    if(scope.empty()||!wallet_open_||sync_incomplete_||zone_bound_pending_reopen_||!provider_state_.ready()||
       !transaction_state_.ready()||!account_persistence_.read().verified||zone!=providerGrantZone()||
       zone!=field::kTokenDeployment.zone||program!=field::kTokenDeployment.program||
       !field::token_review::foreignTokenReceiveRequestSyntax(link)||!field::isProgramCallId(definition)||
       account==keycard_account_id_)return connectionRefusal("token_context_unverified");
    const auto pub=resolveSigningSource(walletRuntime(),account,field::AccountKind::Public,keycard_account_id_);
    const auto priv=resolveSigningSource(walletRuntime(),account,field::AccountKind::Private,keycard_account_id_);
    const bool private_source=priv&&*priv==field::SigningSource::Software&&!pub;
    if(!private_source&&(!pub||*pub!=field::SigningSource::Software||priv))return connectionRefusal("software_signer_required");
    const auto actual_route=private_source?field::token_review::kForeignPrivateSource:field::token_review::kForeignPublicSource;
    if(!route.empty()&&route!=actual_route)return connectionRefusal("permission_denied");
    field::TransactionRequest q;
    q.origin=caller?field::TransactionOrigin::Provider:field::TransactionOrigin::Wallet;
    q.caller_key="wallet:token";q.module_name="Field Wallet";
    if(caller){
        const auto key=field::callerKey(*caller);
        if(!key||!field::authorizedForeignPrivateTokenSource(provider_state_.permissions(),*key,account,scope,zone,private_source))
            return connectionRefusal("permission_denied");
        q.caller_key=*key;q.module_name=caller->name;q.module_instance=caller->instance;
    }
    auto evidence=walletRuntime().lez_core.verifyForeignTokenReceiveRequest(link,definition);
    if(scope==activeWalletScope()&&zone==providerGrantZone()&&field::token_review::recipientVerificationPending(evidence))
        return field::token_review::recipientVerificationPendingResponse();
    if(!evidence)return connectionRefusal("recipient_unverified");
    const auto recipient=evidence->value("recipient",std::string{});
    if(!field::isProgramCallId(recipient)||evidence->value("requestHash",std::string{})!=field::sha256Hex(link)||
       resolveSigningSource(walletRuntime(),recipient,field::AccountKind::Private,keycard_account_id_)||
       resolveSigningSource(walletRuntime(),recipient,field::AccountKind::Public,keycard_account_id_))
        return connectionRefusal("recipient_unverified");
    q.kind=field::TransactionRequestKind::PublicProgramCallReview;q.wallet_storage_path=scope;
    q.account_id=account;q.account_kind=private_source?field::AccountKind::Private:field::AccountKind::Public;
    q.signing_source=field::SigningSource::Software;q.program_zone_id=zone;q.program_id=program;
    q.token_definition=definition;q.token_private_recipient=recipient;q.token_route=actual_route;
    q.token_receive_request=link;q.token_receive_request_sha256=field::sha256Hex(link);
    q.program_instruction_hex="02"+recipient+amount;
    if(!field::foreignPrivateTokenRequest(q)||!field::token_review::tokenTrustFromLookup(zone,program,programRegistryLookup(q))||
       scope!=activeWalletScope()||zone!=providerGrantZone())return connectionRefusal("token_context_unverified");
    const auto created=transaction_state_.createProgramCallReview(q,caller?&provider_state_.permissions():nullptr);
    return created.id?nlohmann::json{{"ok",true},{"requestId",*created.id}}.dump():
        connectionRefusal(created.code?created.code:"request_failed");
}

std::string FieldWalletModule::wallet_prepare_foreign_private_token_call(const std::string& account,
    const std::string& zone,const std::string& program,const std::string& definition,const std::string& link,
    const std::string& amount)
{
    if(auto r=refuseIfNotOperational("wallet_prepare_foreign_private_token_call"))return *r;
    if(!field::isTrustedApprovalCaller(logos::currentCaller()))return connectionRefusal("approval_not_authorized");
    field::ExclusiveOperation exclusive(transaction_state_);
    if(!exclusive.acquired())return operationInProgressRefusal("wallet_prepare_foreign_private_token_call");
    return prepareForeignToken(account,zone,program,definition,link,amount,nullptr,{});
}

std::string FieldWalletModule::wallet_prepare_token_receive_link(const std::string& holder,const std::string& zone,
    const std::string& program,const std::string& definition,const std::string& payer)
{
    if(auto r=refuseIfNotOperational("wallet_prepare_token_receive_link"))return *r;
    if(!field::isTrustedApprovalCaller(logos::currentCaller()))return connectionRefusal("approval_not_authorized");
    field::ExclusiveOperation exclusive(transaction_state_);
    if(!exclusive.acquired())return operationInProgressRefusal("wallet_prepare_token_receive_link");
    const auto scope=activeWalletScope();
    if(scope.empty()||!wallet_open_||zone_bound_pending_reopen_||
       !provider_state_.ready()||!transaction_state_.ready()||!account_persistence_.read().verified||
       zone!=providerGrantZone()||payer==keycard_account_id_||
       !walletRuntime().lez_core.foreignTokenRuntimeAvailable())return connectionRefusal("token_context_unverified");
    if(sync_incomplete_)return connectionRefusal("private_sync_stale");
    const auto p=resolveSigningSource(walletRuntime(),payer,field::AccountKind::Public,keycard_account_id_);
    const auto h=resolveSigningSource(walletRuntime(),holder,field::AccountKind::Private,keycard_account_id_);
    if(!p||!h||*p!=field::SigningSource::Software||*h!=field::SigningSource::Software)
        return connectionRefusal("software_signer_required");
    field::TransactionRequest q;
    q.origin=field::TransactionOrigin::Wallet;q.kind=field::TransactionRequestKind::PublicProgramCallReview;
    q.caller_key="wallet:token";q.module_name="Field Wallet";q.wallet_storage_path=scope;
    q.account_id=payer;q.account_kind=field::AccountKind::Public;q.signing_source=*p;
    q.program_zone_id=zone;q.program_id=program;q.token_definition=definition;q.token_route=field::token_review::kReceiveLinkRoute;
    q.token_private_recipient=holder;q.program_instruction_hex="01"+definition;
    if(!field::receiveLinkTokenRequest(q))return connectionRefusal("token_context_unverified");
    // Inspection may have been followed by several new blocks before the
    // user chooses the payer. Refresh that wallet, not the selected account.
    if(auto reason=ensureReceiveLinkPrivateState(scope,zone,0,false))return connectionRefusal(reason);
    // Discovery is only a snapshot. Refuse before creating a draft when the
    // actual private state can no longer generate the legacy receive request.
    // Repeat this prerequisite at unsigned fee review and actual submission.
    logos::CallError holding_error;
    const auto raw=walletRuntime().lez_core.get_account_private(holder,&holding_error);
    if(scope!=activeWalletScope()||zone!=providerGrantZone()||!wallet_open_||zone_bound_pending_reopen_)
        return connectionRefusal("token_context_unverified");
    if(sync_incomplete_||!receiveLinkStateCurrent(0))return connectionRefusal("private_sync_stale");
    const std::string setup=field::privateTokenReceiveLinkSetupState(holding_error.ok()?raw:std::string{});
    if(setup!="eligible")return connectionRefusal(setup=="requires_fresh_account"?
        "token_receive_link_requires_fresh_holder":"token_receive_link_holder_unverified");
    if(!field::token_review::tokenTrustFromLookup(zone,program,programRegistryLookup(q)))
        return connectionRefusal("token_deployment_unverified");
    if(scope!=activeWalletScope()||zone!=providerGrantZone()||!wallet_open_||zone_bound_pending_reopen_)
        return connectionRefusal("token_context_unverified");
    const auto created=transaction_state_.createProgramCallReview(q);
    return created.id?nlohmann::json{{"ok",true},{"requestId",*created.id}}.dump():
        connectionRefusal(created.code?created.code:"request_failed");
}

std::string FieldWalletModule::wallet_get_token_receive_link(const std::string& holder,const std::string& zone,
    const std::string& program,const std::string& definition)
{
    if(auto r=refuseIfNotOperational("wallet_get_token_receive_link"))return *r;
    if(!field::isTrustedApprovalCaller(logos::currentCaller()))return connectionRefusal("approval_not_authorized");
    field::ExclusiveOperation exclusive(transaction_state_);
    if(!exclusive.acquired())return operationInProgressRefusal("wallet_get_token_receive_link");
    const auto scope=activeWalletScope();
    if(scope.empty()||!wallet_open_||sync_incomplete_||zone_bound_pending_reopen_||
       zone!=providerGrantZone()||program!=field::kTokenDeployment.program||!account_persistence_.read().verified)
        return connectionRefusal("token_context_unverified");
    const auto h=resolveSigningSource(walletRuntime(),holder,field::AccountKind::Private,keycard_account_id_);
    if(!h||*h!=field::SigningSource::Software)return connectionRefusal("permission_denied");
    if(auto reason=ensureReceiveLinkPrivateState(scope,zone,0,false))return connectionRefusal(reason);
    // Same exact currently synchronized token definition, not merely an
    // owned receive key. A positive or zero token balance is equally valid.
    logos::CallError holding_error;
    const auto raw=walletRuntime().lez_core.get_account_private(holder,&holding_error);
    if(!holding_error.ok()||field::inspectTokenHolding(raw,definition,program).status!="initialized")
        return connectionRefusal("token_receive_link_holder_unverified");
    const auto current=[&]{return scope==activeWalletScope()&&zone==providerGrantZone()&&wallet_open_&&
        !sync_incomplete_&&!zone_bound_pending_reopen_;};
    auto refusal=[&](FieldSessionStatus status,bool known=false){
        return connectionRefusal((status==FIELD_SESSION_HISTORY_PENDING||status==FIELD_SESSION_HEAD_ADVANCED)?(known?"token_receive_saved_history_pending":"token_receive_history_pending"):
            status==FIELD_SESSION_NO_COMPATIBLE_HISTORY?"token_receive_history_unsupported":
            status==FIELD_SESSION_STORAGE?"token_receive_history_storage_unverified":
            (status==FIELD_SESSION_NETWORK||status==FIELD_SESSION_MISSING_HISTORY)?"token_receive_history_unavailable":"token_receive_link_unavailable");
    };
    const auto matching=[&](const auto& q){
        return field::receiveLinkTokenRequest(q)&&q.wallet_storage_path==scope&&q.program_zone_id==zone&&
            q.program_id==program&&q.token_private_recipient==holder&&q.token_definition==definition;
    };
    const auto requests=transaction_state_.all();
    for(const auto& q:requests){
        if(!matching(q)||!q.token_link_metadata)continue;
        FieldSessionStatus status=FIELD_SESSION_SERIALIZATION;
        auto link=walletRuntime().lez_core.getReceiveLink(holder,definition,q.token_link_metadata->value("tokenReceiveLink",std::string{}),&status);
        if(!current())return connectionRefusal("token_context_unverified");
        if(link&&!receiveLinkStateCurrent(0))return refusal(FIELD_SESSION_HISTORY_PENDING,true);
        if(link&&field::sha256Hex(*link)==q.token_link_metadata->value("tokenReceiveLinkSha256",std::string{}))
            return nlohmann::json{{"ok",true},{"accountId",holder},{"zoneId",zone},{"programId",program},
                {"definitionId",definition},{"receiveRequest",*link},{"receiveLinkSource","saved"}}.dump();
        // Never substitute another link for recorded exact evidence.
        return refusal(status,true);
    }
    // A reviewed initialization may have a recorded exact transaction hash
    // before its local capture becomes durable. Verify that exact historical
    // transaction with the existing canonical capture, not a whole-zone search.
    // This read does not record a receipt or change the transaction outcome.
    for(const auto& q:requests){
        if(!matching(q)||!q.token_link_approval||transaction_state_.isQuarantined(q.id))continue;
        const auto hash=field::receiptLookupHash(q);
        if(!hash)continue;
        const auto receipt=field::recordedSequencerReceipt(q,zone);
        if(receipt&&receipt->value("success",false)==false)continue; // known reverted initialization
        FieldSessionStatus status=FIELD_SESSION_SERIALIZATION;
        auto capture=walletRuntime().lez_core.captureReceiveLink(*q.token_link_approval,*hash,&status);
        if(!current())return connectionRefusal("token_context_unverified");
        if(capture&&!receiveLinkStateCurrent(0))return refusal(FIELD_SESSION_HISTORY_PENDING,true);
        if(capture)return nlohmann::json{{"ok",true},{"accountId",holder},{"zoneId",zone},{"programId",program},
            {"definitionId",definition},{"receiveRequest",capture->link},{"receiveLinkSource","reviewed"}}.dump();
        return refusal(status,true);
    }
    const bool saved=walletRuntime().lez_core.recoveredReceiveLinkSaved(holder,definition);
    FieldSessionStatus status=FIELD_SESSION_SERIALIZATION;
    auto link=walletRuntime().lez_core.recoverReceiveLink(holder,definition,&status);
    if(!current())return connectionRefusal("token_context_unverified");
    if(!link)return refusal(status,saved);
    if(!receiveLinkStateCurrent(0))return refusal(FIELD_SESSION_HISTORY_PENDING,saved);
    return nlohmann::json{{"ok",true},{"accountId",holder},{"zoneId",zone},{"programId",program},
        {"definitionId",definition},{"receiveRequest",*link},{"receiveLinkSource",saved?"saved":"recovered"}}.dump();
}

bool FieldWalletModule::asyncTokenContext(const field::TransactionRequest& q,bool allow_preview)
{
    if(!(field::foreignPrivateTokenRequest(q)||field::receiveLinkTokenRequest(q))||!wallet_open_||sync_incomplete_||
       zone_bound_pending_reopen_||!provider_state_.ready()||q.wallet_storage_path!=activeWalletScope()||
       q.program_zone_id!=providerGrantZone()||q.account_id==keycard_account_id_||!account_persistence_.read().verified)return false;
    if(q.origin==field::TransactionOrigin::Provider&&
       !field::authorizedForeignPrivateTokenSource(provider_state_.permissions(),q.caller_key,q.account_id,
          q.wallet_storage_path,q.program_zone_id,q.account_kind==field::AccountKind::Private))return false;
    auto now=transaction_state_.find(q.id);
    return now&&(now->status==field::TransactionRequestStatus::Pending||
        (allow_preview&&now->status==field::TransactionRequestStatus::Executing&&now->private_token_preview))&&
        now->caller_key==q.caller_key&&now->wallet_storage_path==q.wallet_storage_path&&now->account_id==q.account_id&&
        now->program_zone_id==q.program_zone_id&&now->program_id==q.program_id&&now->token_route==q.token_route&&
        now->token_definition==q.token_definition&&now->token_private_recipient==q.token_private_recipient&&
        now->program_instruction_hex==q.program_instruction_hex&&now->token_receive_request==q.token_receive_request&&
        now->token_receive_request_sha256==q.token_receive_request_sha256;
}

bool FieldWalletModule::ownedPrivateProviderDestinationAllowed(const logos::LogosCaller& caller,
    const field::TransactionRequest& q,const std::string& scope,const std::string& zone) const
{
    if(q.token_route.empty())return true;
    if(field::associatedTokenRequest(q)||field::associatedPrivateTokenRequest(q)){
        auto key=field::callerKey(caller);
        if(!key||*key!=q.caller_key||q.wallet_storage_path!=scope||q.program_zone_id!=zone||
           !field::authorizedForeignPrivateTokenSource(provider_state_.permissions(),*key,q.account_id,scope,zone,false))return false;
        return q.token_route!=field::token_review::kAssociatedOwnedPrivateRoute||field::authorizedOwnedPrivateTokenProposal(
            caller,provider_state_.permissions(),q.account_id,q.token_private_recipient,scope,zone,false,true);
    }

    if(field::foreignPrivateTokenRequest(q)){
        auto key=field::callerKey(caller);
        return key&&*key==q.caller_key&&q.wallet_storage_path==scope&&q.program_zone_id==zone&&
            field::authorizedForeignPrivateTokenSource(provider_state_.permissions(),*key,q.account_id,scope,zone,
                q.account_kind==field::AccountKind::Private);
    }
    if(!field::ownedPrivateTokenRequest(q)||q.origin!=field::TransactionOrigin::Provider||
       q.wallet_storage_path!=scope||q.program_zone_id!=zone)return false;
    return field::authorizedOwnedPrivateTokenProposal(caller,provider_state_.permissions(),
        q.account_id,q.token_private_recipient,scope,zone,field::token_review::privateSourceRoute(q.token_route),
        field::token_review::tokenRecipientPrivate(q.token_route));
}

bool FieldWalletModule::ownedPrivateTokenApprovalContext(const field::TransactionRequest& q,bool allow_preview) const
{
    if(!field::ownedPrivateTokenRequest(q)||!wallet_open_||sync_incomplete_||zone_bound_pending_reopen_||
       !provider_state_.ready()||q.wallet_storage_path!=activeWalletScope()||q.program_zone_id!=providerGrantZone()||
       q.account_id==keycard_account_id_||!account_persistence_.read().verified)return false;
    if(q.origin==field::TransactionOrigin::Provider) {
        logos::LogosCaller app;app.kind=logos::CallerKind::Module;app.name=q.module_name;app.instance=q.module_instance;
        const auto key=field::callerKey(app);
        if(!key||*key!=q.caller_key)return false;
        if(!field::authorizedOwnedPrivateTokenProposal(app,provider_state_.permissions(),
            q.account_id,q.token_private_recipient,q.wallet_storage_path,q.program_zone_id,
            field::token_review::privateSourceRoute(q.token_route),field::token_review::tokenRecipientPrivate(q.token_route)))return false;
    } else if(!field::walletTokenRequest(q))return false;
    const auto now=transaction_state_.find(q.id);
    return now&&(now->status==field::TransactionRequestStatus::Pending||
        (allow_preview&&now->status==field::TransactionRequestStatus::Executing&&now->private_token_preview))&&
        now->origin==q.origin&&now->caller_key==q.caller_key&&now->account_id==q.account_id&&
        now->wallet_storage_path==q.wallet_storage_path&&now->program_zone_id==q.program_zone_id&&
        now->program_id==q.program_id&&now->program_instruction_hex==q.program_instruction_hex&&
        now->token_definition==q.token_definition&&now->token_route==q.token_route&&
        now->token_private_recipient==q.token_private_recipient;
}

bool FieldWalletModule::finishOwnedPrivatePreview(uint64_t request_id,const field::official_lez::TransferReply& result)
{
    const auto now=transaction_state_.find(request_id);
    if(!now||!now->private_token_preview||now->status!=field::TransactionRequestStatus::Executing)
        return false;
    // Only an explicitly verified unsigned/no-hash result releases the
    // preview marker. Any transport error or unexpected hash quarantines it.
    const auto preview=field::classifyPreviewOutcome(result.session_usable&&
        result.error==FfiOperationError_Success,result.payload);
    if(result.attempted&&preview.outcome==field::RefreshOutcome::Proceed&&preview.review)
        return transaction_state_.completeOwnedPrivatePreview(request_id);
    if(result.attempted&&result.session_usable&&field::keylessPublicForeignPreviewFailure(*now,result.payload))
        return transaction_state_.completeOwnedPrivatePreview(request_id);
    // For the exact private-source stock RPC refusal only, the completed
    // dry-run plus absence of a durable attempt permits returning to Drafts.
    if(result.attempted&&result.session_usable&&field::privateForeignPreviewRpcFailure(*now,result.payload)&&
       now->program_approval_digest.empty()&&
       field::token_review::noTokenAttemptForRequest(std::filesystem::path(now->wallet_storage_path).parent_path(),request_id))
        return transaction_state_.completeOwnedPrivatePreview(request_id);
    if(!transaction_state_.markIndeterminate(request_id,result.payload,true))
        transaction_state_.quarantine(request_id,result.payload);
    return false;
}

std::string FieldWalletModule::approval_review_owned_private_token_call(uint64_t request_id,uint64_t buffer_percent)
{
    if (auto refused = refuseIfNotOperational("approval_review_owned_private_token_call")) return *refused;
    if(!field::isTrustedApprovalCaller(logos::currentCaller()))return connectionRefusal("approval_not_authorized");
    field::ExclusiveOperation exclusive(transaction_state_);
    if(!exclusive.acquired())return operationInProgressRefusal("approval_review_owned_private_token_call");
    active_program_review_.reset();active_token_review_.reset();active_associated_token_review_.reset();active_associated_private_review_.reset();active_private_token_review_.reset();active_foreign_token_review_.reset();active_receive_link_review_.reset();
    const auto review_generation=++generic_review_generation_;
    const auto generation=connection_requests_.generation();
    const auto q=transaction_state_.find(request_id);
    if(q&&field::associatedPrivateTokenRequest(*q)){
        using namespace field;
        if(transaction_state_.associatedExecutionBlocked(request_id))return connectionRefusal("associated_account_unresolved");
        if(buffer_percent>1000||!associatedPrivateContext(*q,false)||!walletRuntime().lez_core.associatedPrivateTokenRuntimeAvailable())
            return connectionRefusal("associated_private_token_context_unverified");
        if(auto code=publicAdapterBlocker(testnetSubmissionEnvironment(walletRuntime(),wallet_open_,current_config_path_,current_storage_path_,verified_zone_id_),true))return connectionRefusal(code);
        const auto current=[&](){return review_generation==generic_review_generation_.load()&&generation==connection_requests_.generation()&&associatedPrivateContext(*q,true);};
        const auto preview=[&](){return current()&&transaction_state_.beginOwnedPrivatePreview(request_id);};
        const bool foreign=q->token_route==token_review::kAssociatedForeignPrivateRoute;
        const field::official_lez::AssociatedPrivateRequest request{request_id,generation,sha256Hex(q->wallet_storage_path),q->program_zone_id,
            q->caller_key,q->account_id,q->token_definition,q->token_private_recipient,q->program_instruction_hex.substr(194),q->token_receive_request,
            foreign,true,foreign};
        field::official_lez::AssociatedPrivateQuoteReply reply;
        // This read-only loop can spend 20 seconds checking recipient
        // history before program/holding RPC work completes. Preserve the
        // same maximum of three attempts; admit another only on the existing
        // certified head-change or sync-needed condition.
        const auto retry_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(foreign?90:20);
        for(unsigned attempt=0;attempt<3;++attempt){
            if(attempt&&std::chrono::steady_clock::now()>=retry_deadline)break;
            if(!foreign){
                SyncProgress progress;
                const bool synced=syncWalletToChainTipInBatches(walletRuntime(),15000,&progress,true);
                if(progress.start>=0&&progress.reached>progress.start){
                    logos::CallError save_error;
                    const auto saved=walletRuntime().lez_core.save(&save_error,15000);
                    if(!save_error.ok()||saved!=kWalletFfiSuccess||!syncSavedWalletStorage(walletRuntime(),q->wallet_storage_path))
                        return connectionRefusal("token_quote_sync_persistence_unverified");
                    if(synced)sync_freshness_.recordSuccess(q->wallet_storage_path,q->program_zone_id,
                        static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::system_clock::now().time_since_epoch()).count()),progress.reached);
                }
                if(!synced)return connectionRefusal("token_quote_private_sync_needed");
            }
            if(!current())return connectionRefusal("token_context_unverified");
            reply=walletRuntime().lez_core.quoteAssociatedPrivateToken(request,static_cast<unsigned>(buffer_percent),current,preview);
            if(reply.operation.attempted&&!finishOwnedPrivatePreview(request_id,reply.operation))
                return connectionRefusal("token_fee_check_unverified");
            if(reply.review&&current())break;
            const auto now=transaction_state_.find(request_id);
            if(now&&now->status==TransactionRequestStatus::Pending&&current()&&reply.operation.error==FfiOperationError_InvalidArgument&&
               token_review::recipientVerificationPendingOperation(reply.operation.attempted,reply.operation.session_usable,reply.operation.payload))
                return token_review::recipientVerificationPendingResponse();
            if(!now||now->status!=TransactionRequestStatus::Pending||!current()||!reply.operation.session_usable||
               (reply.refusal!="token_quote_head_changed"&&reply.refusal!="token_quote_private_sync_needed"))
                return connectionRefusal(reply.refusal.empty()?"associated_private_token_quote_unavailable":reply.refusal.c_str());
        }
        if(!reply.review||!current())return connectionRefusal(reply.refusal.empty()?"associated_private_token_quote_unavailable":reply.refusal.c_str());
        auto expected=*q;expected.associated_private_approval=reply.review;
        const auto digest=token_review::digest(*reply.review);const auto& i=*reply.review;const auto& r=i.root;
        if(!digest||!programApprovalMatches(expected,r,*digest))return connectionRefusal("associated_private_token_quote_invalid");
        active_associated_private_review_=reply.review;active_program_review_generation_=review_generation;
        auto out=token_review::associatedPrivatePresentation(i.route,r.identity.signer,i.recipient,i.definition,i.amount_le16);
        // Fresh quote cycles include proof verification on the proof routes;
        // split only the actual proof path, not a bound public send.
        const bool proof=!foreign||!i.recovery_bound;
        if(proof&&reply.fresh.quote.cycles<kPrivateVerifyGas)return connectionRefusal("associated_private_token_quote_invalid");
        out.update(nlohmann::json{{"ok",true},{"requestId",request_id},{"approvalDigest",*digest},{"effectScope",i.route},
            {"associatedPrivateTokenReviewAvailable",true},{"unsigned",true},{"signer",r.identity.signer},{"program",r.identity.program},{"zone",r.identity.zone},
            {"image",r.identity.image},{"idlSha256",r.identity.idl_sha256},{"instructionHex",r.identity.instruction_hex},
            {"feeEstimate",r.estimated_fee},{"minimumReserve",r.reserve_at_head},{"maxCharge",r.approved_maximum},{"nextReserve",reply.next_reserve},
            {"estimatedGas",estimatedGas(std::to_string(reply.fresh.quote.cycles-(proof?kPrivateVerifyGas:0)),std::to_string(r.wire_bytes),proof)},
            {"gasLimit",std::to_string(r.gas_limit)},{"tokenTrust",token_review::tokenTrustJson(i.token_trust,r.identity.zone,kTokenDeployment.program)},
            {"ataTrust",token_review::ataTrustPresentation(i.ata_trust)}});
        if(foreign){out["tokenReceiveRequestSha256"]=i.request_hash;out["recipientInitializationTx"]=i.init_hash;out["recipientInitializationPayer"]=i.init_payer;}
        return out.dump();
    }
    if(q&&(field::foreignPrivateTokenRequest(*q)||field::receiveLinkTokenRequest(*q))){
        if(buffer_percent>1000||!asyncTokenContext(*q,false)||!walletRuntime().lez_core.foreignTokenRuntimeAvailable())
            return connectionRefusal("token_context_unverified");
        if(auto code=publicAdapterBlocker(testnetSubmissionEnvironment(walletRuntime(),wallet_open_,
            current_config_path_,current_storage_path_,verified_zone_id_),true))return connectionRefusal(code);
        auto current=[&](){return review_generation==generic_review_generation_.load()&&
            generation==connection_requests_.generation()&&asyncTokenContext(*q,true);};
        const auto trust=field::token_review::tokenTrustFromLookup(q->program_zone_id,q->program_id,programRegistryLookup(*q));
        if(!trust||!current())return connectionRefusal("token_deployment_unverified");
        const bool mutable_risk=trust->category==field::token_review::kMutableTestnet;
        const auto preview=[&](){return current()&&transaction_state_.beginOwnedPrivatePreview(request_id);};
        auto response=[&](const auto& i,const auto& fresh,const std::string& next,bool private_source,
            const std::string& route,const std::string& recipient,const std::string& definition,const std::string& amount,
            const std::string& digest) {
            nlohmann::json out{{"ok",true},{"requestId",request_id},{"approvalDigest",digest},{"effectScope",route},
                {"tokenDefinition",definition},{"tokenAmountRaw",amount},{"recipient",recipient},
                {"recipientKind",route==field::token_review::kReceiveLinkRoute?"owned_private":"foreign_private"},
                {"signer",i.root.identity.signer},{"payer",i.root.identity.signer},{"payerKind",private_source?"private":"public"},
                {"publicFeePayerVisible",!private_source},{"program",i.root.identity.program},{"zone",i.root.identity.zone},
                {"image",i.root.identity.image},{"idlSha256",i.root.identity.idl_sha256},
                {"tokenTrust",field::token_review::tokenTrustJson(i.trust,i.root.identity.zone,i.root.identity.program)},
                {"feeEstimate",i.root.estimated_fee},{"minimumReserve",i.root.reserve_at_head},
                {"maxCharge",i.root.approved_maximum},{"nextReserve",next},
                {"estimatedGas",field::estimatedGas(std::to_string(fresh.quote.cycles),
                    std::to_string(i.root.wire_bytes),true)},{"gasLimit",std::to_string(i.root.gas_limit)},{"unsigned",true}};
            return out;
        };
        if(field::foreignPrivateTokenRequest(*q)){
            const bool priv=q->account_kind==field::AccountKind::Private;
            const field::official_lez::ForeignTokenRequest request{request_id,generation,field::sha256Hex(q->wallet_storage_path),
                q->program_zone_id,q->account_id,q->token_private_recipient,q->token_definition,q->program_instruction_hex.substr(66),
                q->caller_key,q->token_route,q->token_receive_request,true,mutable_risk,priv};
            field::official_lez::ForeignPrivateQuoteReply reply;
            if(priv&&q->origin==field::TransactionOrigin::Wallet){
                const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(90);
                for(unsigned attempt=0;attempt<3;++attempt){
                    if(!current()||!transaction_state_.certifiedUnsignedPrivateForeign(request_id,q->wallet_storage_path,q->program_zone_id))
                        return connectionRefusal("token_context_unverified");
                    SyncProgress progress;
                    const bool synced=syncWalletToChainTipInBatches(walletRuntime(),15000,&progress,true);
                    if(progress.start>=0&&progress.reached>progress.start){
                        logos::CallError save_error;
                        const auto saved=walletRuntime().lez_core.save(&save_error,15000);
                        if(!save_error.ok()||saved!=kWalletFfiSuccess||!syncSavedWalletStorage(walletRuntime(),q->wallet_storage_path))
                            return connectionRefusal("token_quote_sync_persistence_unverified");
                        if(synced)sync_freshness_.recordSuccess(q->wallet_storage_path,q->program_zone_id,
                            static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::system_clock::now().time_since_epoch()).count()),progress.reached);
                    }
                    if(!synced)return connectionRefusal("token_quote_private_sync_needed");
                    if(!current()||!transaction_state_.certifiedUnsignedPrivateForeign(request_id,q->wallet_storage_path,q->program_zone_id))
                        return connectionRefusal("token_context_unverified");
                    reply=walletRuntime().lez_core.quoteForeignPrivateToken(request,static_cast<unsigned>(buffer_percent),current,preview);
                    if(reply.operation.attempted&&!finishOwnedPrivatePreview(request_id,reply.operation))
                        return connectionRefusal("token_fee_check_unverified");
                    if(reply.review&&current())break;
                    const bool certified=reply.operation.session_usable&&current()&&
                        transaction_state_.certifiedUnsignedPrivateForeign(request_id,q->wallet_storage_path,q->program_zone_id);
                    if(field::token_review::retryReceiveLinkPreflight(false,certified,reply.refusal,attempt,
                            std::chrono::steady_clock::now()<deadline))continue;
                    if(!certified)return connectionRefusal("token_fee_check_unverified");
                    if(field::privateForeignPreviewRpcFailure(*q,reply.operation.payload))
                        return connectionRefusal("token_quote_private_fee_rpc_unavailable");
                    if(reply.operation.error==FfiOperationError_InvalidArgument&&
                       field::token_review::recipientVerificationPendingOperation(reply.operation.attempted,reply.operation.session_usable,reply.operation.payload))
                        return field::token_review::recipientVerificationPendingResponse();
                    return connectionRefusal(reply.refusal.empty()?"token_quote_unavailable":reply.refusal.c_str());
                }
            }else{
                reply=walletRuntime().lez_core.quoteForeignPrivateToken(request,static_cast<unsigned>(buffer_percent),current,preview);
                if(!reply.operation.attempted){
                    const auto now=transaction_state_.find(request_id);
                    if(now&&now->status==field::TransactionRequestStatus::Pending&&current()&&reply.operation.error==FfiOperationError_InvalidArgument&&
                       field::token_review::recipientVerificationPendingOperation(reply.operation.attempted,reply.operation.session_usable,reply.operation.payload))
                        return field::token_review::recipientVerificationPendingResponse();
                    return connectionRefusal("token_quote_unavailable");
                }
                if(!finishOwnedPrivatePreview(request_id,reply.operation))return connectionRefusal("token_fee_check_unverified");
                if(!reply.review||!current())return connectionRefusal("token_quote_unavailable");
            }
            if(!reply.review||!current())return connectionRefusal("token_quote_unavailable");
            auto d=field::token_review::digest(*reply.review);
            auto expected=*q;expected.foreign_token_approval=reply.review;
            if(!d||!field::programApprovalMatches(expected,reply.review->root,*d))return connectionRefusal("token_quote_invalid");
            active_foreign_token_review_=reply.review;active_program_review_generation_=review_generation;
            const auto& i=*reply.review;
            auto out=response(i,reply.fresh,reply.next_reserve,priv,i.route,i.recipient,i.definition,
                field::detail::le16HexToDecimal(i.amount_le16),*d);
            out["asyncDeliveryRisk"]=true;out["deliveryMode"]=i.delivery;out["tokenReceiveRequestSha256"]=i.request_hash;
            out["recipientInitializationTx"]=i.init_hash;out["recipientInitializationPayer"]=i.init_payer;
            if(priv){out.erase("maxCharge");out.erase("gasLimit");out.erase("nextReserve");
                out["feeReserve"]=i.root.reserve_at_head;out["reserveIsMaximum"]=false;
                out["nativeClaimCount"]=i.native_claim_count;out["nativeClaimAmount"]=i.native_claim_amount;
                out["nativeClaimLimit"]=4;out["nativeClaimsMayChange"]=true;}
            return out.dump();
        }
        const field::official_lez::ReceiveLinkRequest request{request_id,generation,field::sha256Hex(q->wallet_storage_path),
            q->program_zone_id,q->token_private_recipient,q->token_definition,q->account_id,true,mutable_risk};
        field::official_lez::ReceiveLinkQuoteReply reply;
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(90);
        for(unsigned attempt=0;attempt<3;++attempt){
            if(!current()||!transaction_state_.certifiedUnsignedReceiveLink(request_id,q->wallet_storage_path,q->program_zone_id))
                return connectionRefusal("token_context_unverified");
            SyncProgress progress;
            const bool synced=syncWalletToChainTipInBatches(walletRuntime(),15000,&progress,true);
            if(progress.start>=0&&progress.reached>progress.start){
                logos::CallError save_error;
                const auto saved=walletRuntime().lez_core.save(&save_error,15000);
                if(!save_error.ok()||saved!=kWalletFfiSuccess||!syncSavedWalletStorage(walletRuntime(),q->wallet_storage_path))
                    return connectionRefusal("token_quote_sync_persistence_unverified");
                if(synced)sync_freshness_.recordSuccess(q->wallet_storage_path,q->program_zone_id,
                    static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::system_clock::now().time_since_epoch()).count()),progress.reached);
            }
            if(!synced)return connectionRefusal("token_quote_private_sync_needed");
            if(!current()||!transaction_state_.certifiedUnsignedReceiveLink(request_id,q->wallet_storage_path,q->program_zone_id))
                return connectionRefusal("token_context_unverified");
            reply=walletRuntime().lez_core.quoteReceiveLink(request,static_cast<unsigned>(buffer_percent),current,preview);
            if(reply.operation.attempted&&!finishOwnedPrivatePreview(request_id,reply.operation))
                return connectionRefusal("token_fee_check_unverified");
            if(reply.review&&current())break;
            const bool certified=reply.operation.session_usable&&current()&&
                transaction_state_.certifiedUnsignedReceiveLink(request_id,q->wallet_storage_path,q->program_zone_id);
            if(field::token_review::retryReceiveLinkPreflight(false,certified,reply.refusal,attempt,
                    std::chrono::steady_clock::now()<deadline))continue;
            if(!certified)return connectionRefusal("token_fee_check_unverified");
            if(reply.operation.error==FfiOperationError_InvalidArgument&&
               field::token_review::recipientVerificationPendingOperation(reply.operation.attempted,reply.operation.session_usable,reply.operation.payload))
                return field::token_review::recipientVerificationPendingResponse();
            return connectionRefusal(reply.refusal.empty()?"token_quote_unavailable":reply.refusal.c_str());
        }
        if(!reply.review||!current())return connectionRefusal("token_quote_unavailable");
        auto d=field::token_review::digest(*reply.review);
        auto expected=*q;expected.token_link_approval=reply.review;
        if(!d||!field::programApprovalMatches(expected,reply.review->root,*d))return connectionRefusal("token_quote_invalid");
        active_receive_link_review_=reply.review;active_program_review_generation_=review_generation;
        const auto& i=*reply.review;
        auto out=response(i,reply.fresh,reply.next_reserve,false,field::token_review::kReceiveLinkRoute,i.holder,i.definition,"",*d);
        out["initializationPrivacyLink"]=true;return out.dump();
    }
    if(buffer_percent>1000||!q||!ownedPrivateTokenApprovalContext(*q,false))
        return connectionRefusal("token_context_unverified");
    if(auto code=publicAdapterBlocker(testnetSubmissionEnvironment(walletRuntime(),wallet_open_,
        current_config_path_,current_storage_path_,verified_zone_id_),true))return connectionRefusal(code);
    auto current=[&](){return review_generation==generic_review_generation_.load()&&
        generation==connection_requests_.generation()&&ownedPrivateTokenApprovalContext(*q,true);};
    const field::token_review::OwnedPrivateRequest request{request_id,generation,field::sha256Hex(q->wallet_storage_path),
        q->program_zone_id,q->account_id,q->token_private_recipient,q->token_definition,
        q->program_instruction_hex.substr(66),q->caller_key,q->token_route};
    // This is an unsigned review, not a submission. While holding the
    // transaction exclusivity gate, use the existing bounded wallet sync
    // and persistence path before each attempt. The Session then validates
    // exact fee state, synchronized height, actor states and program identity.
    // Never retry a preview whose no-hash unsigned outcome is unverified.
    field::official_lez::OwnedPrivateQuoteReply reply;
    const auto retry_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(20);
    for(unsigned attempt=0;attempt<3;++attempt){
        if(attempt&&std::chrono::steady_clock::now()>=retry_deadline)break;
        if(!current())return connectionRefusal("token_context_unverified");
        SyncProgress progress;
        const bool synced=syncWalletToChainTipInBatches(walletRuntime(),15000,&progress,true);
        if(progress.start>=0&&progress.reached>progress.start){
            logos::CallError save_error;
            const auto saved=walletRuntime().lez_core.save(&save_error,15000);
            if(!save_error.ok()||saved!=kWalletFfiSuccess||!syncSavedWalletStorage(walletRuntime(),q->wallet_storage_path))
                return connectionRefusal("token_quote_sync_persistence_unverified");
            if(synced)sync_freshness_.recordSuccess(q->wallet_storage_path,q->program_zone_id,
                static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count()),progress.reached);
        }
        if(!synced)return connectionRefusal("token_quote_private_sync_needed");
        if(!current())return connectionRefusal("token_context_unverified");
        reply=walletRuntime().lez_core.quoteOwnedPrivateToken(request,static_cast<unsigned>(buffer_percent),
            current,[&](){return current()&&transaction_state_.beginOwnedPrivatePreview(request_id);});
        if(reply.operation.attempted&&!finishOwnedPrivatePreview(request_id,reply.operation))
            return connectionRefusal("token_fee_check_unverified");
        if(reply.review&&current())break;
        if(!current()||!reply.operation.session_usable||
            (reply.refusal!="token_quote_head_changed"&&reply.refusal!="token_quote_private_sync_needed"))
            return connectionRefusal(reply.refusal.empty()?"token_context_unverified":reply.refusal.c_str());
    }
    if(!reply.review||!current())return connectionRefusal(reply.refusal.empty()?"token_context_unverified":reply.refusal.c_str());
    const auto digest=field::token_review::digest(*reply.review);
    if(!digest)return connectionRefusal("token_quote_invalid");
    active_private_token_review_=reply.review;active_program_review_generation_=review_generation;
    const auto& i=*reply.review;
    const bool private_source=field::token_review::privateSourceRoute(i.route);
    nlohmann::json out{{"ok",true},{"requestId",request_id},{"approvalDigest",*digest},
        {"effectScope",i.route},{"tokenDefinition",i.definition},
        {"tokenAmountRaw",field::token_review::privateInitializeRoute(i.route)?std::string{}:field::detail::le16HexToDecimal(i.amount_le16)},{"recipient",i.recipient},
        {"recipientKind",field::token_review::privateInitializeRoute(i.route)?"token_definition":field::token_review::tokenRecipientPrivate(i.route)?"owned_private":"public"},{"signer",i.root.identity.signer},{"payer",i.payer},
        {"payerKind",private_source?"private":"public"},{"publicFeePayerVisible",!private_source},{"program",i.root.identity.program},
        {"zone",i.root.identity.zone},{"image",i.root.identity.image},{"idlSha256",i.root.identity.idl_sha256},
        {"tokenTrust",field::token_review::tokenTrustJson(i.trust,i.root.identity.zone,i.root.identity.program)},
        {"feeEstimate",i.root.estimated_fee},{"minimumReserve",i.root.reserve_at_head},
        {"maxCharge",i.root.approved_maximum},{"nextReserve",reply.next_reserve},
        {"estimatedGas",field::estimatedGas(std::to_string(reply.fresh.quote.cycles-field::kPrivateVerifyGas),
            std::to_string(i.root.wire_bytes),true)},
        {"gasLimit",std::to_string(i.root.gas_limit)},{"unsigned",true}};
    if(private_source){
        out.erase("maxCharge");out.erase("gasLimit");out.erase("nextReserve");
        out["feeReserve"]=i.root.reserve_at_head;out["reserveIsMaximum"]=false;
        out["nativeClaimCount"]=i.native_claim_count;
        out["nativeClaimAmount"]=i.native_claim_amount;
        out["nativeClaimLimit"]=4;
        out["nativeClaimsMayChange"]=true;
    }
    return out.dump();
}

std::string FieldWalletModule::approval_execute_owned_private_token_call(uint64_t request_id,const std::string& command)
{
    if (auto refused = refuseIfNotOperational("approval_execute_owned_private_token_call")) return *refused;
    if(!field::isTrustedApprovalCaller(logos::currentCaller()))return connectionRefusal("approval_not_authorized");
    field::ExclusiveOperation exclusive(transaction_state_);
    if(!exclusive.acquired())return operationInProgressRefusal("approval_execute_owned_private_token_call");
    const auto async_q=transaction_state_.find(request_id);
    if(async_q&&field::associatedPrivateTokenRequest(*async_q)){
        using namespace field;
        auto review=std::exchange(active_associated_private_review_,std::nullopt);
        const auto gen=active_program_review_generation_,session=connection_requests_.generation();
        if(!review||gen!=generic_review_generation_.load()||!associatedPrivateContext(*async_q,false)||
           !command.starts_with(token_review::kAssociatedPrivateAckPrefix)||!walletRuntime().lez_core.associatedPrivateTokenRuntimeAvailable())
            return connectionRefusal("associated_private_token_approval_mismatch");
        const auto digest=command.substr(std::char_traits<char>::length(token_review::kAssociatedPrivateAckPrefix));
        auto expected=*async_q;expected.associated_private_approval=review;
        if(review->root.identity.session_generation!=session||!programApprovalMatches(expected,review->root,digest))
            return connectionRefusal("associated_private_token_approval_mismatch");
        if(auto refused=configuredSubmissionRefusal(kTransactionSubmissionEnabled,testnetSubmissionEnvironment(
            walletRuntime(),wallet_open_,current_config_path_,current_storage_path_,verified_zone_id_)))return connectionRefusal(refused);
        const auto current=[&](){return gen==generic_review_generation_.load()&&session==connection_requests_.generation()&&associatedPrivateContext(*async_q,true);};
        const auto preview=[&](){return current()&&transaction_state_.beginOwnedPrivatePreview(request_id);};
        const auto consume=[&](const auto& fresh,const auto& evidence){return current()&&transaction_state_.beginAssociatedPrivateExecution(
            request_id,*review,command,fresh,evidence,true,true,async_q->origin==TransactionOrigin::Provider?&provider_state_.permissions():nullptr);};
        if(!token_review::associatedPrivateForeign(*review)){
            SyncProgress progress;
            const bool synced=syncWalletToChainTipInBatches(walletRuntime(),15000,&progress,true);
            if(progress.start>=0&&progress.reached>progress.start){
                logos::CallError save_error;
                const auto saved=walletRuntime().lez_core.save(&save_error,15000);
                if(!save_error.ok()||saved!=kWalletFfiSuccess||!syncSavedWalletStorage(walletRuntime(),async_q->wallet_storage_path))
                    return connectionRefusal("token_quote_sync_persistence_unverified");
                if(synced)sync_freshness_.recordSuccess(async_q->wallet_storage_path,async_q->program_zone_id,
                    static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::system_clock::now().time_since_epoch()).count()),progress.reached);
            }
            if(!synced)return connectionRefusal("token_quote_private_sync_needed");
        }
        if(!current())return connectionRefusal("token_context_unverified");
        const bool foreign=token_review::associatedPrivateForeign(*review)&&async_q->origin==TransactionOrigin::Wallet;
        const auto certified=[&](){
            return foreign&&current()&&walletRuntime().lez_core.hasWalletLock()&&
                transaction_state_.certifiedUnsignedAssociatedForeign(request_id,async_q->wallet_storage_path,async_q->program_zone_id);
        };
        // Soft admission bound: no further read-only attempt starts
        // after 90 seconds; at most three attempts, including the first.
        // The existing in-flight operation and submitted proof life cycle
        // finish normally and still require the exact reviewed approval.
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(90);
        // Repeat only a proven head-change refusal, while the user's exact
        // approved digest, limits, scope and recipient remain unchanged.
        // Every repetition starts before dispatch, after durable no-attempt
        // certification; no new quote or approval is substituted.
        for(unsigned attempt=0;;++attempt){
        const auto reply=walletRuntime().lez_core.submitAssociatedPrivateToken(*review,async_q->token_receive_request,digest,current,preview,consume,true);
        const auto& result=reply.submission;
        if(!result.attempted){
            const auto now=transaction_state_.find(request_id);
            if(!foreign&&now&&now->status==TransactionRequestStatus::Pending&&current()&&reply.recheck.operation.error==FfiOperationError_InvalidArgument&&
               token_review::recipientVerificationPendingOperation(reply.recheck.operation.attempted,reply.recheck.operation.session_usable,reply.recheck.operation.payload))
                return token_review::recipientVerificationPendingResponse();
            if(now&&now->status==TransactionRequestStatus::Executing){
                if(now->private_token_preview){if(!finishOwnedPrivatePreview(request_id,reply.recheck.operation))return connectionRefusal("token_fee_check_unverified");}
                else if(!transaction_state_.markIndeterminate(request_id,"associated_private_attempt_barrier_failed"))transaction_state_.quarantine(request_id,"associated_private_attempt_barrier_failed");
            }
            if(foreign){
                const bool unsignedNow=result.session_usable&&reply.recheck.operation.session_usable&&certified();
                const auto reason=reply.recheck.refusal.empty()?"ata_private_context_unverified":reply.recheck.refusal;
                if(token_review::retryAssociatedForeignHead(result.attempted,unsignedNow,reason,attempt,std::chrono::steady_clock::now()<deadline))
                    continue;
                if(unsignedNow)return nlohmann::json{{"ok",false},{"requestId",request_id},{"status","not_sent"},
                    {"code","associated_private_not_sent"},{"reason",reason}}.dump();
                return connectionRefusal("associated_private_confirmation_unverified");
            }
            return connectionRefusal("associated_private_token_review_again");
        }
        auto doc=nlohmann::json::parse(result.payload,nullptr,false);auto classification=classifyExecutionOutcome(result.error==FfiOperationError_Success,result.payload);
        const bool accepted=result.session_usable&&classification.outcome==ExecutionOutcome::Accepted&&token_review::tokenSubmittedFeeMatchesReview(review->root,doc);
        const auto recorded=accepted?transaction_state_.markSucceeded(request_id,result.payload):transaction_state_.markIndeterminate(request_id,result.payload);
        if(!recorded)transaction_state_.quarantine(request_id,result.payload);
        return nlohmann::json{{"ok",accepted&&recorded},{"requestId",request_id},{"status",accepted&&recorded?"submitted":"indeterminate"},
            {"txHash",classification.tx_hash},{"code",recorded?(accepted?"submitted":"execution_indeterminate"):"persistence_failed"}}.dump();
        }
    }
    if(async_q&&(field::foreignPrivateTokenRequest(*async_q)||field::receiveLinkTokenRequest(*async_q))){
        auto foreign=std::exchange(active_foreign_token_review_,std::nullopt);
        auto link=std::exchange(active_receive_link_review_,std::nullopt);
        const auto gen=active_program_review_generation_;
        const auto session=connection_requests_.generation();
        if(gen!=generic_review_generation_.load()||!asyncTokenContext(*async_q,false)||
           !walletRuntime().lez_core.foreignTokenRuntimeAvailable())return connectionRefusal("token_approval_mismatch");
        if(auto refused=field::configuredSubmissionRefusal(field::kTransactionSubmissionEnabled,
            testnetSubmissionEnvironment(walletRuntime(),wallet_open_,current_config_path_,current_storage_path_,verified_zone_id_)))
            return connectionRefusal(refused);
        const auto current=[&](){return gen==generic_review_generation_.load()&&session==connection_requests_.generation()&&
            asyncTokenContext(*async_q,true);};
        const auto preview=[&](){return current()&&transaction_state_.beginOwnedPrivatePreview(request_id);};
        auto finish=[&](const auto& result,const field::generic_approval::Review& reviewed_fee){
            if(!result.submission.attempted){
                const auto now=transaction_state_.find(request_id);
                if(now&&now->status==field::TransactionRequestStatus::Pending&&current()&&result.recheck.operation.error==FfiOperationError_InvalidArgument&&
                   field::token_review::recipientVerificationPendingOperation(result.recheck.operation.attempted,result.recheck.operation.session_usable,result.recheck.operation.payload))
                    return field::token_review::recipientVerificationPendingResponse();
                if(now&&now->status==field::TransactionRequestStatus::Executing){
                    if(now->private_token_preview){
                        if(!finishOwnedPrivatePreview(request_id,result.recheck.operation))return connectionRefusal("token_fee_check_unverified");
                    }else{
                        if(!transaction_state_.markIndeterminate(request_id,"token_attempt_barrier_failed"))
                            transaction_state_.quarantine(request_id,"token_attempt_barrier_failed");
                        return connectionRefusal("token_attempt_barrier_failed");
                    }
                }
                return connectionRefusal("token_review_again");
            }
            const auto classification=field::classifyExecutionOutcome(result.submission.error==FfiOperationError_Success,
                result.submission.payload);
            const auto doc=nlohmann::json::parse(result.submission.payload,nullptr,false);
            const bool accepted=result.submission.session_usable&&classification.outcome==field::ExecutionOutcome::Accepted&&
                field::token_review::tokenSubmittedFeeMatchesReview(reviewed_fee,doc);
            const bool recorded=accepted?transaction_state_.markSucceeded(request_id,result.submission.payload):
                transaction_state_.markIndeterminate(request_id,result.submission.payload);
            if(!recorded)transaction_state_.quarantine(request_id,result.submission.payload);
            return nlohmann::json{{"ok",accepted&&recorded},{"requestId",request_id},
                {"status",accepted&&recorded?"submitted":"indeterminate"},{"txHash",classification.tx_hash},
                {"code",recorded?(accepted?"submitted":"execution_indeterminate"):"persistence_failed"}}.dump();
        };
        if(field::foreignPrivateTokenRequest(*async_q)){
            auto digest=field::token_review::foreignExecutionDigest(command);
            if(!foreign||!digest||foreign->root.identity.request_id!=request_id||
               foreign->root.identity.session_generation!=session)return connectionRefusal("token_approval_mismatch");
            auto expected=*async_q;expected.foreign_token_approval=foreign;
            if(!field::programApprovalMatches(expected,foreign->root,*digest))return connectionRefusal("token_approval_mismatch");
            const bool ack=foreign->accepts_mutable;
            if(async_q->origin==field::TransactionOrigin::Wallet&&async_q->token_route==field::token_review::kForeignPrivateSource){
                const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(90);
                for(unsigned attempt=0;attempt<3;++attempt){
                    if(!current()||!transaction_state_.certifiedUnsignedPrivateForeign(request_id,async_q->wallet_storage_path,async_q->program_zone_id))
                        return connectionRefusal("token_context_unverified");
                    SyncProgress progress;
                    const bool synced=syncWalletToChainTipInBatches(walletRuntime(),15000,&progress,true);
                    if(progress.start>=0&&progress.reached>progress.start){
                        logos::CallError save_error;
                        const auto saved=walletRuntime().lez_core.save(&save_error,15000);
                        if(!save_error.ok()||saved!=kWalletFfiSuccess||!syncSavedWalletStorage(walletRuntime(),async_q->wallet_storage_path))
                            return connectionRefusal("token_quote_sync_persistence_unverified");
                        if(synced)sync_freshness_.recordSuccess(async_q->wallet_storage_path,async_q->program_zone_id,
                            static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::system_clock::now().time_since_epoch()).count()),progress.reached);
                    }
                    if(!synced)return connectionRefusal("token_quote_private_sync_needed");
                    if(!current()||!transaction_state_.certifiedUnsignedPrivateForeign(request_id,async_q->wallet_storage_path,async_q->program_zone_id))
                        return connectionRefusal("token_context_unverified");
                    auto result=walletRuntime().lez_core.submitForeignPrivateToken(*foreign,async_q->token_receive_request,*digest,current,preview,
                        [&](const auto& fresh,const auto& evidence){return current()&&transaction_state_.beginForeignPrivateExecution(
                            request_id,*foreign,command,fresh,evidence,true,ack,nullptr);},ack);
                    if(result.submission.attempted)return finish(result,foreign->root);
                    const auto now=transaction_state_.find(request_id);
                    if(now&&now->status==field::TransactionRequestStatus::Executing){
                        if(!now->private_token_preview){
                            if(!transaction_state_.markIndeterminate(request_id,"token_attempt_barrier_failed"))
                                transaction_state_.quarantine(request_id,"token_attempt_barrier_failed");
                            return connectionRefusal("token_attempt_barrier_failed");
                        }
                        if(!finishOwnedPrivatePreview(request_id,result.recheck.operation))
                            return connectionRefusal("token_fee_check_unverified");
                    }
                    const bool certified=result.submission.session_usable&&result.recheck.operation.session_usable&&current()&&
                        transaction_state_.certifiedUnsignedPrivateForeign(request_id,async_q->wallet_storage_path,async_q->program_zone_id);
                    if(!certified)return connectionRefusal("token_attempt_barrier_failed");
                    const auto failed=nlohmann::json::parse(result.submission.payload,nullptr,false);
                    const auto failure=failed.is_object()?failed.value("error",std::string{}):std::string{};
                    const auto reason=failure=="token_quote_head_changed"?failure:result.recheck.refusal;
                    if(field::token_review::retryReceiveLinkPreflight(false,certified,reason,attempt,
                            std::chrono::steady_clock::now()<deadline))continue;
                    if(field::token_review::recipientVerificationPendingOperation(result.recheck.operation.attempted,
                            result.recheck.operation.session_usable,result.recheck.operation.payload))
                        return field::token_review::recipientVerificationPendingResponse();
                    if(reason=="token_quote_head_changed"||reason=="token_quote_private_sync_needed"||
                       reason=="token_fee_review_changed"||reason=="token_nonce_already_attempted"||reason=="token_context_changed")
                        return connectionRefusal(reason.c_str());
                    return nlohmann::json{{"ok",false},{"requestId",request_id},{"status","not_sent"},
                        {"code","private_foreign_token_not_sent"},{"reason",reason}}.dump();
                }
                return connectionRefusal("token_quote_head_changed");
            }
            auto result=walletRuntime().lez_core.submitForeignPrivateToken(*foreign,async_q->token_receive_request,*digest,current,preview,
                [&](const auto& fresh,const auto& evidence){return current()&&transaction_state_.beginForeignPrivateExecution(
                    request_id,*foreign,command,fresh,evidence,true,ack,
                    async_q->origin==field::TransactionOrigin::Provider?&provider_state_.permissions():nullptr);},ack);
            return finish(result,foreign->root);
        }
        auto digest=field::token_review::receiveLinkExecutionDigest(command);
        if(!link||!digest||link->root.identity.request_id!=request_id||
           link->root.identity.session_generation!=session)return connectionRefusal("token_approval_mismatch");
        auto expected=*async_q;expected.token_link_approval=link;
        if(!field::programApprovalMatches(expected,link->root,*digest))return connectionRefusal("token_approval_mismatch");
        const bool ack=link->accepts_mutable;
        const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(90);
        for(unsigned attempt=0;attempt<3;++attempt){
            if(!current()||!transaction_state_.certifiedUnsignedReceiveLink(request_id,async_q->wallet_storage_path,async_q->program_zone_id))
                return connectionRefusal("token_context_unverified");
            SyncProgress progress;
            const bool synced=syncWalletToChainTipInBatches(walletRuntime(),15000,&progress,true);
            if(progress.start>=0&&progress.reached>progress.start){
                logos::CallError save_error;
                const auto saved=walletRuntime().lez_core.save(&save_error,15000);
                if(!save_error.ok()||saved!=kWalletFfiSuccess||!syncSavedWalletStorage(walletRuntime(),async_q->wallet_storage_path))
                    return connectionRefusal("token_quote_sync_persistence_unverified");
                if(synced)sync_freshness_.recordSuccess(async_q->wallet_storage_path,async_q->program_zone_id,
                    static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                        std::chrono::system_clock::now().time_since_epoch()).count()),progress.reached);
            }
            if(!synced)return connectionRefusal("token_quote_private_sync_needed");
            if(!current()||!transaction_state_.certifiedUnsignedReceiveLink(request_id,async_q->wallet_storage_path,async_q->program_zone_id))
                return connectionRefusal("token_context_unverified");
            auto result=walletRuntime().lez_core.submitReceiveLink(*link,*digest,current,preview,
                [&](const auto& fresh,const auto& evidence){return current()&&transaction_state_.beginReceiveLinkExecution(
                    request_id,*link,command,fresh,evidence,true,ack);},ack);
            if(result.submission.attempted)return finish(result,link->root);
            const auto now=transaction_state_.find(request_id);
            if(now&&now->status==field::TransactionRequestStatus::Executing){
                if(!now->private_token_preview){
                    if(!transaction_state_.markIndeterminate(request_id,"token_attempt_barrier_failed"))
                        transaction_state_.quarantine(request_id,"token_attempt_barrier_failed");
                    return connectionRefusal("token_attempt_barrier_failed");
                }
                if(!finishOwnedPrivatePreview(request_id,result.recheck.operation))
                    return connectionRefusal("token_fee_check_unverified");
            }
            const bool certified=result.submission.session_usable&&result.recheck.operation.session_usable&&current()&&
                transaction_state_.certifiedUnsignedReceiveLink(request_id,async_q->wallet_storage_path,async_q->program_zone_id);
            if(!certified)return connectionRefusal("token_attempt_barrier_failed");
            const auto failed=nlohmann::json::parse(result.submission.payload,nullptr,false);
            const auto failure=failed.is_object()?failed.value("error",std::string{}):std::string{};
            const auto reason=failure=="token_quote_head_changed"?failure:result.recheck.refusal;
            if(field::token_review::retryReceiveLinkPreflight(false,certified,reason,attempt,
                    std::chrono::steady_clock::now()<deadline))continue;
            if(reason=="token_quote_head_changed"||reason=="token_quote_private_sync_needed"||
               reason=="token_fee_review_changed"||reason=="token_nonce_already_attempted")
                return connectionRefusal(reason.c_str());
            return connectionRefusal("token_review_again");
        }
        return connectionRefusal("token_quote_head_changed");
    }
    auto review=std::exchange(active_private_token_review_,std::nullopt);
    const auto review_generation=active_program_review_generation_;
    const auto q=transaction_state_.find(request_id);
    if(!q||!review||review_generation!=generic_review_generation_.load()||
       review->root.identity.request_id!=request_id||!ownedPrivateTokenApprovalContext(*q,false))
        return connectionRefusal("token_approval_mismatch");
    const auto digest=field::token_review::executionDigest(*review,command);
    if(!digest)return connectionRefusal("token_mutable_risk_not_acknowledged");
    const bool risk_acknowledged=review->trust.category==field::token_review::kMutableTestnet;
    auto expected=*q;expected.private_token_approval=review;
    if(!field::programApprovalMatches(expected,review->root,*digest))return connectionRefusal("token_approval_mismatch");
    if(auto refused=field::configuredSubmissionRefusal(field::kTransactionSubmissionEnabled,
        testnetSubmissionEnvironment(walletRuntime(),wallet_open_,current_config_path_,current_storage_path_,verified_zone_id_)))
        return connectionRefusal(refused);
    const auto generation=connection_requests_.generation();
    auto current=[&](){return review_generation==generic_review_generation_.load()&&
        generation==review->root.identity.session_generation&&generation==connection_requests_.generation()&&
        ownedPrivateTokenApprovalContext(*q,true);};
    if(!current())return connectionRefusal("token_context_unverified");
    // Confirmation also needs a current private cursor. Refresh before the
    // locked unsigned recheck, never while the Session mutex is held.
    // Retry only an explicit head race before any durable approved attempt;
    // an entered unsigned preview must first prove it returned no hash.
    field::official_lez::OwnedPrivateDispatchReply result;
    const auto retry_deadline=std::chrono::steady_clock::now()+std::chrono::seconds(20);
    for(unsigned attempt=0;attempt<3;++attempt){
        if(attempt&&std::chrono::steady_clock::now()>=retry_deadline)
            return connectionRefusal("token_quote_head_changed");
        if(!current())return connectionRefusal("token_context_unverified");
        SyncProgress progress;
        const bool synced=syncWalletToChainTipInBatches(walletRuntime(),15000,&progress,true);
        if(progress.start>=0&&progress.reached>progress.start){
            logos::CallError save_error;
            const auto saved=walletRuntime().lez_core.save(&save_error,15000);
            if(!save_error.ok()||saved!=kWalletFfiSuccess||!syncSavedWalletStorage(walletRuntime(),q->wallet_storage_path))
                return connectionRefusal("token_quote_sync_persistence_unverified");
            if(synced)sync_freshness_.recordSuccess(q->wallet_storage_path,q->program_zone_id,
                static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::system_clock::now().time_since_epoch()).count()),progress.reached);
        }
        if(!synced)return connectionRefusal("token_quote_private_sync_needed");
        if(!current())return connectionRefusal("token_context_unverified");
        result=walletRuntime().lez_core.submitOwnedPrivateToken(*review,*digest,current,
            [&](){return current()&&transaction_state_.beginOwnedPrivatePreview(request_id);},
            [&](){return current()&&transaction_state_.beginOwnedPrivateExecution(request_id,*review,*digest);},risk_acknowledged);
        if(result.submission.attempted)break;
        const auto now=transaction_state_.find(request_id);
        if(now&&now->status==field::TransactionRequestStatus::Executing){
            if(now->private_token_preview){
                if(!finishOwnedPrivatePreview(request_id,result.recheck.operation))
                    return connectionRefusal("token_fee_check_unverified");
            }else{
                if(!transaction_state_.markIndeterminate(request_id,"token_attempt_barrier_failed"))
                    transaction_state_.quarantine(request_id,"token_attempt_barrier_failed");
                return connectionRefusal("token_attempt_barrier_failed");
            }
        }
        const auto pending=transaction_state_.find(request_id);
        if(!pending||pending->status!=field::TransactionRequestStatus::Pending||
           !current()||!result.submission.session_usable)
            return connectionRefusal("token_review_again");
        const auto failure=nlohmann::json::parse(result.submission.payload,nullptr,false);
        const auto error=failure.is_object()?failure.value("error",std::string{}):std::string{};
        const auto& why=result.recheck.refusal;
        if(error=="token_quote_head_changed"||why=="token_quote_head_changed"||why=="token_quote_private_sync_needed"){
            if(attempt<2)continue;
            return connectionRefusal("token_quote_head_changed");
        }
        if(why=="token_fee_review_changed"||why=="token_quote_terms_invalid")
            return connectionRefusal("token_fee_review_changed");
        if(why=="token_context_changed"||why=="token_quote_holding_changed"||why=="token_quote_holding_unverified")
            return connectionRefusal("token_context_changed");
        if(why=="token_nonce_already_attempted")
            return connectionRefusal("token_nonce_already_attempted");
        return connectionRefusal("token_review_again");
    }
    if(!result.submission.attempted)return connectionRefusal("token_review_again");
    const auto classification=field::classifyExecutionOutcome(result.submission.error==FfiOperationError_Success,
                                                               result.submission.payload);
    const auto doc=nlohmann::json::parse(result.submission.payload,nullptr,false);
    const bool accepted=result.submission.session_usable&&classification.outcome==field::ExecutionOutcome::Accepted&&
        field::token_review::tokenSubmittedFeeMatchesReview(review->root,doc);
    const bool recorded=accepted?transaction_state_.markSucceeded(request_id,result.submission.payload):
        transaction_state_.markIndeterminate(request_id,result.submission.payload);
    if(!recorded)transaction_state_.quarantine(request_id,result.submission.payload);
    return nlohmann::json{{"ok",accepted&&recorded},{"requestId",request_id},
        {"status",accepted&&recorded?"submitted":"indeterminate"},{"txHash",classification.tx_hash},
        {"code",recorded?(accepted?"submitted":"execution_indeterminate"):"persistence_failed"}}.dump();
}

std::optional<FieldWalletModule::GenericQuoteSnapshot> FieldWalletModule::genericProgramQuote(
    const field::TransactionRequest& request,unsigned buffer_percent)
{
#if !defined(FIELD_GENERIC_PACKAGED_QUOTE) && (!defined(FIELD_GENERIC_QUOTE_HELPER_PATH) || !defined(FIELD_GENERIC_R0VM_PATH))
    (void)request;(void)buffer_percent;return std::nullopt;
#else
    using namespace field;
    if(buffer_percent>1000||!programApprovalContext(request))return std::nullopt;
    const auto generation=connection_requests_.generation();
    auto current=[&](){return generation==connection_requests_.generation()&&programApprovalContext(request);};
    auto read=[&](std::string_view id)->std::optional<std::string>{
        if(!current())return std::nullopt;
        logos::CallError error;auto raw=walletRuntime().lez_core.get_account_public(std::string(id),&error);
        return error.ok()&&current()?std::optional<std::string>(raw):std::nullopt;
    };
    logos::CallError e;auto raw_before=walletRuntime().lez_core.get_fee_state(&e);
    if(!e.ok())return std::nullopt;
    auto before=nlohmann::json::parse(raw_before,nullptr,false);
    if(!before.is_object())return std::nullopt;
    field::ProgramRegistryLookup lookup;
    std::string elf_hex,idl_hash;
    std::optional<token_review::Intent> token;
    if (!request.token_definition.empty()) {
        token = token_review::parsePublicCall(request.account_id, request.program_id,
            request.token_definition, request.program_instruction_hex);
        if (!token) return std::nullopt;
        const auto attestation=token_review::verifyCanonicalTokenTrust(request.program_zone_id,
            request.program_id,read,current);
        if (!attestation) return std::nullopt;
        lookup=attestation->lookup;
        token->trust=attestation->trust;
        token->header_sha256=attestation->trust.header_sha256;
        elf_hex=attestation->elf_hex;
        idl_hash=token_review::kIdlSha256;
        const auto ref=token_review::referenceIdlRef();
        const bool field_idl=attestation->trust.category==token_review::kMutableTestnet;
        if(programIdlPreview(lookup,std::string(token_review::kReferenceIdl),
            request.program_instruction_hex,field_idl?&ref:nullptr).value("decodeStatus",std::string{})!="decoded")return std::nullopt;
        logos::CallError inventory_error;
        const auto owned = loadOwnedAccounts(walletRuntime(), inventory_error, keycard_account_id_);
        if (!inventory_error.ok() || !owned || !current()) return std::nullopt;
        for (const auto& address : {token->counterparty, token->definition}) {
            const auto item = findOwnedAccount(*owned,address);
            if (item && item->account_kind != AccountKind::Public) return std::nullopt;
        }
    } else {
        lookup=programRegistryLookup(request);
        if(std::string_view(lookup.status)!="fresh"||!lookup.entry||!lookup.immutable||!current()||
            lookup.live_image == kTokenDeployment.image)return std::nullopt;
        auto idl=storedProgramIdl(lookup.entry->idl);
        if(programIdlPreview(lookup,idl,request.program_instruction_hex).value("decodeStatus",std::string{})!="decoded")return std::nullopt;
        const auto elf=readImmutableGenericUserElf(request.program_id,lookup.live_image,read,current);
        if(!elf)return std::nullopt;
        elf_hex=loaderBytesHex(*elf);
        idl_hash=lookup.entry->idl.sha256;
    }
    const auto signer=read(request.account_id);
    if(!signer)return std::nullopt;
    auto actor=selectPublicActorStateBounded(true,*signer,request.program_id,512*1024,256*1024);
    if(!actor.code.empty())return std::nullopt;
    auto raw=nlohmann::json::parse(*signer,nullptr,false);
    if(!raw.is_object()||!raw.contains("nonce")||!raw["nonce"].is_string())return std::nullopt;
    // Admission evidence: signer must be an existing owned public Schnorr account.
    auto signing=resolveSigningSource(walletRuntime(),request.account_id,AccountKind::Public,keycard_account_id_);
    if(!signing||*signing!=SigningSource::Software)return std::nullopt;
    auto key=walletRuntime().lez_core.get_public_account_initial_key(request.account_id,&e);
    if(!e.ok()||!isProgramCallId(key))return std::nullopt;
    auto balance=walletRuntime().lez_core.get_balance(request.account_id,true,&e);
    if(!e.ok()||!generic_approval::canonicalDecimal(balance))return std::nullopt;
    const auto state=actor.data_hex.value_or("");
    // Actor-state hash is over bytes, not ASCII hex.
    std::string state_bytes;state_bytes.reserve(state.size()/2);
    const auto digit=[](char c){return c<='9'?c-'0':c-'a'+10;};
    for(size_t i=0;i<state.size();i+=2)state_bytes.push_back(char(digit(state[i])*16+digit(state[i+1])));
    nlohmann::json input={{"format","field-official-root-quote/1"},
        {"program",request.program_id},{"image",lookup.live_image},{"signer",request.account_id},
        {"instruction",request.program_instruction_hex},{"user_elf",elf_hex},
        {"actor_state",state},{"nonce",raw["nonce"]},{"balance",balance}};
    if (token && !token_review::preparePair(*token, request.account_id, request.program_id,
                                             *signer, read, input)) return std::nullopt;
    const auto quote_format=input.at("format").get<std::string>();
    for(auto key:{"height","base_fee_exec","base_fee_stor","next_base_fee_exec_ceiling",
                  "next_base_fee_stor_ceiling","max_gas_exec"}){
        if(!before.contains(key)||!before[key].is_string()||!isU64Decimal(before[key].get<std::string>()))return std::nullopt;
        input[key]=before[key];
    }
#if defined(FIELD_GENERIC_PACKAGED_QUOTE)
    const auto helper=generic_approval::packagedQuoteHelper();
    if(!helper)return std::nullopt;
    const auto report=generic_approval::runTrustedQuoteHelper(*helper,"",input,quote_format);
#else
    const auto report=generic_approval::runTrustedQuoteHelper(FIELD_GENERIC_QUOTE_HELPER_PATH,
        FIELD_GENERIC_R0VM_PATH,input,quote_format);
#endif
    if(!report||!current())return std::nullopt;
    auto raw_after=walletRuntime().lez_core.get_fee_state(&e);
    if(!e.ok()||raw_before!=raw_after||!current())return std::nullopt;
    auto f=[&](const char* k)->std::optional<std::string>{
        if(!report->contains(k)||!(*report)[k].is_string())return std::nullopt;
        return (*report)[k].get<std::string>();
    };
    auto height=f("height"),cycles=f("cycles"),gas=f("gas_limit"),wire=f("wire_bytes"),
         estimate=f("fee_at_head"),reserve=f("reserve_at_head"),next=f("next_reserve");
    if(!height||!cycles||!gas||!wire||!estimate||!reserve||!next||
        !isU64Decimal(*height)||!isU64Decimal(*cycles)||!isU64Decimal(*gas)||!isU64Decimal(*wire)||
        !generic_approval::canonicalDecimal(*estimate)||!generic_approval::canonicalDecimal(*reserve)||
        !generic_approval::canonicalDecimal(*next)||*height!=before["height"].get<std::string>())return std::nullopt;
    auto maximum=bufferedNativeFeeMaximum(*reserve,buffer_percent);
    if(!maximum||*detail::parseU128Decimal(balance)<*maximum)return std::nullopt;
    GenericQuoteSnapshot out;
    out.suggested.identity={request.id,generation,request.caller_key,sha256Hex(request.wallet_storage_path),
        request.program_zone_id,request.account_id,request.program_id,lookup.live_image,idl_hash,
        request.program_instruction_hex,raw["nonce"].get<std::string>(),sha256Hex(state_bytes)};
    out.suggested.height=std::stoull(*height);out.suggested.gas_limit=std::stoull(*gas);
    out.suggested.wire_bytes=std::stoull(*wire);out.suggested.estimated_fee=*estimate;
    out.suggested.reserve_at_head=*reserve;out.suggested.approved_maximum=nativeFeeDecimal(*maximum);
    if(!generic_approval::reviewValid(out.suggested))return std::nullopt;
    if (token) {
        token->root=out.suggested;
        if (!token_review::canonicalTerms(*token)) return std::nullopt;
        out.token=token;
    }
    out.fresh={out.suggested.identity,out.suggested.height,std::stoull(*cycles),out.suggested.wire_bytes,
        *reserve,balance,true,true,true,true};
    out.next_reserve=*next;out.fee_state=before;return out;
#endif
}

std::string FieldWalletModule::approval_clear_program_fee()
{
    if (auto refused = refuseIfNotOperational("approval_clear_program_fee")) return *refused;
    if(!field::isTrustedApprovalCaller(logos::currentCaller()))return connectionRefusal("approval_not_authorized");
    // A late unsigned quote cannot become confirmable after cancellation.
    // This atomic invalidation is independent of an in-flight quote's slot.
    ++generic_review_generation_;
    return nlohmann::json{{"ok",true}}.dump();
}

std::string FieldWalletModule::approval_review_program_call(uint64_t request_id,uint64_t buffer_percent)
{
    if (auto refused = refuseIfNotOperational("approval_review_program_call")) return *refused;
    if(!field::isTrustedApprovalCaller(logos::currentCaller()))return connectionRefusal("approval_not_authorized");
    field::ExclusiveOperation exclusive(transaction_state_);
    if(!exclusive.acquired())return operationInProgressRefusal("approval_review_program_call");
    active_program_review_.reset();
    active_token_review_.reset();active_associated_token_review_.reset();active_associated_private_review_.reset();
    active_private_token_review_.reset();active_foreign_token_review_.reset();active_receive_link_review_.reset();
    auto review_generation=++generic_review_generation_;
    if(buffer_percent>1000)return connectionRefusal("generic_buffer_invalid");
    const auto q=transaction_state_.find(request_id);
    if(!q||!programApprovalContext(*q))return connectionRefusal("request_not_found");
    if(const auto call=field::associatedTokenCall(*q)){
        if(transaction_state_.associatedExecutionBlocked(request_id))return connectionRefusal("associated_account_unresolved");
        if(!walletRuntime().lez_core.associatedTokenRuntimeAvailable())return connectionRefusal("associated_token_runtime_unavailable");
        const auto generation=connection_requests_.generation();
        const auto current=[&](){return generation==connection_requests_.generation()&&programApprovalContext(*q)&&review_generation==generic_review_generation_.load();};
        const field::official_lez::AssociatedTokenRequest request{request_id,generation,field::sha256Hex(q->wallet_storage_path),q->program_zone_id,q->caller_key,*call};
        const auto reply=walletRuntime().lez_core.quoteAssociatedToken(request,static_cast<unsigned>(buffer_percent),current);
        if(!reply.review||!current()){
            const auto failure=nlohmann::json::parse(reply.operation.payload,nullptr,false);
            if(failure.is_object()&&failure.value("error",std::string{})=="ata_head_changed")
                return connectionRefusal("associated_token_head_changed");
            return connectionRefusal("associated_token_quote_unavailable");
        }
        auto expected=*q;expected.associated_token_approval=reply.review;
        const auto digest=field::token_review::digest(*reply.review);
        const auto& r=reply.review->root;
        if(!digest||!field::programApprovalMatches(expected,r,*digest))return connectionRefusal("associated_token_quote_invalid");
        active_program_review_=r;active_associated_token_review_=reply.review;active_program_review_generation_=review_generation;
        auto out=field::token_review::associatedPresentation(*call);
        out.update(nlohmann::json{{"ok",true},{"requestId",request_id},{"approvalDigest",*digest},{"unsigned",true},
            {"associatedTokenReviewAvailable",true},{"effectScope",field::token_review::kAtaRoute},
            {"signer",r.identity.signer},{"program",r.identity.program},{"zone",r.identity.zone},{"image",r.identity.image},
            {"idlSha256",r.identity.idl_sha256},{"instructionHex",r.identity.instruction_hex},{"feeEstimate",r.estimated_fee},
            {"minimumReserve",r.reserve_at_head},{"maxCharge",r.approved_maximum},{"nextReserve",reply.next_reserve},
            {"gasLimit",std::to_string(r.gas_limit)},{"estimatedGas",field::estimatedGas(std::to_string(reply.fresh.cycles),std::to_string(reply.fresh.wire_bytes),false)},
            {"tokenTrust",field::token_review::tokenTrustJson(reply.review->token_trust,r.identity.zone,field::kTokenDeployment.program)},
            {"ataTrust",field::token_review::ataTrustPresentation(reply.review->ata_trust)}});
        return out.dump();
    }
    auto snapshot=genericProgramQuote(*q,static_cast<unsigned>(buffer_percent));
    if(!snapshot)return connectionRefusal("generic_quote_unavailable");
    if(review_generation!=generic_review_generation_.load())return connectionRefusal("generic_quote_cancelled");
    auto digest=snapshot->token ? field::token_review::digest(*snapshot->token) :
        field::generic_approval::digest(snapshot->suggested);
    active_token_review_=snapshot->token;
    if(!digest)return connectionRefusal("generic_quote_invalid");
    active_program_review_=snapshot->suggested;
    active_program_review_generation_=review_generation;
    const auto& identity = snapshot->suggested.identity;
    return nlohmann::json{{"ok",true},{"requestId",request_id},{"approvalDigest",*digest},
        {"effectScope",snapshot->token?"public_token_pair_v1":"single_public_actor_v1"},
        {"tokenDefinition",q->token_definition},
        {"tokenTrust",snapshot->token?field::token_review::tokenTrustJson(snapshot->token->trust,snapshot->token->root.identity.zone,snapshot->token->root.identity.program):nlohmann::json(nullptr)},
        {"tokenActor",snapshot->token?snapshot->token->counterparty:""},
        {"tokenAmountRaw",snapshot->token && snapshot->token->kind=="token_transfer" ?
            field::detail::le16HexToDecimal(snapshot->token->amount_le16):""},
        {"signer",identity.signer},{"program",identity.program},
        {"zone",identity.zone},{"image",identity.image},{"idlSha256",identity.idl_sha256},
        {"instructionHex",identity.instruction_hex},
        {"feeEstimate",snapshot->suggested.estimated_fee},{"minimumReserve",snapshot->suggested.reserve_at_head},
        {"maxCharge",snapshot->suggested.approved_maximum},{"nextReserve",snapshot->next_reserve},
        {"estimatedGas",field::estimatedGas(std::to_string(snapshot->fresh.cycles),
            std::to_string(snapshot->fresh.wire_bytes),false)},
        {"gasLimit",std::to_string(snapshot->suggested.gas_limit)},{"unsigned",true}}.dump();
}

std::string FieldWalletModule::approval_execute_program_call(uint64_t request_id,const std::string& command)
{
    if (auto refused = refuseIfNotOperational("approval_execute_program_call")) return *refused;
    if(!field::isTrustedApprovalCaller(logos::currentCaller()))return connectionRefusal("approval_not_authorized");
    field::ExclusiveOperation exclusive(transaction_state_);
    if(!exclusive.acquired())return operationInProgressRefusal("approval_execute_program_call");
    auto reviewed=std::exchange(active_program_review_,std::nullopt);
    auto token=std::exchange(active_token_review_,std::nullopt);
    auto associated=std::exchange(active_associated_token_review_,std::nullopt);
    auto review_generation=active_program_review_generation_;
    if(review_generation!=generic_review_generation_.load())return connectionRefusal("generic_quote_cancelled");
    const auto q=transaction_state_.find(request_id);
    if(!q||!reviewed||reviewed->identity.request_id!=request_id||!programApprovalContext(*q))
        return connectionRefusal("generic_approval_mismatch");
    if(associated||field::associatedTokenRequest(*q)){
        if(!associated||!field::associatedTokenRequest(*q)||!command.starts_with(field::token_review::kAtaAckPrefix)||
           !walletRuntime().lez_core.associatedTokenRuntimeAvailable())return connectionRefusal("associated_token_approval_mismatch");
        const auto digest=command.substr(std::char_traits<char>::length(field::token_review::kAtaAckPrefix));
        auto expected=*q;expected.associated_token_approval=associated;
        if(!field::programApprovalMatches(expected,*reviewed,digest))return connectionRefusal("associated_token_approval_mismatch");
        auto gate=[&](){return field::configuredSubmissionRefusal(field::kTransactionSubmissionEnabled,
            testnetSubmissionEnvironment(walletRuntime(),wallet_open_,current_config_path_,current_storage_path_,verified_zone_id_));};
        if(auto refused=gate())return connectionRefusal(refused);
        const auto generation=connection_requests_.generation();
        const auto current=[&](){return generation==connection_requests_.generation()&&generation==reviewed->identity.session_generation&&
            programApprovalContext(*q)&&review_generation==generic_review_generation_.load();};
        const auto consume=[&](const field::token_review::AssociatedIntent& fresh,const field::generic_approval::FreshQuote& evidence){
            // submitAssociatedToken holds the Session lock. The initial gate
            // and tokenCommonLocked have verified the actual loaded endpoint.
            // Recheck the on-disk binding without re-entering the wallet.
            if(!current())return false;
            if constexpr(field::kTestnetReleaseBuild){
                const auto pin=field::testnetZonePin();
                std::ifstream input(current_config_path_);
                if(!pin||!input||!field::releaseZoneStillMatches(verified_zone_id_,pin->sequencer,
                    nlohmann::json::parse(input,nullptr,false)))return false;
            }
            return transaction_state_.beginAssociatedExecution(request_id,*associated,command,fresh,evidence,true,true,&provider_state_.permissions());
        };
        const auto reply=walletRuntime().lez_core.submitAssociatedToken(*associated,digest,current,consume,true);
        const auto& result=reply.submission;
        if(!result.attempted){
            auto now=transaction_state_.find(request_id);
            if(now&&now->status==field::TransactionRequestStatus::Executing)transaction_state_.markIndeterminate(request_id,"associated_attempt_barrier_failed");
            return connectionRefusal("associated_token_review_again");
        }
        auto doc=nlohmann::json::parse(result.payload,nullptr,false);
        auto classification=field::classifyExecutionOutcome(result.error==FfiOperationError_Success,result.payload);
        const auto fee=doc.is_object()&&doc.contains("fee")?field::detail::parseDeclaredFee(doc["fee"]):std::nullopt;
        const auto payer=field::detail::base58AccountId(q->account_id);
        const bool accepted=result.session_usable&&classification.outcome==field::ExecutionOutcome::Accepted&&fee&&payer&&
            fee->kind==field::FeeKind::Public&&fee->payer==*payer&&fee->tip=="0"&&fee->gas_limit==std::to_string(reviewed->gas_limit)&&
            fee->max_fee==reviewed->approved_maximum;
        const auto recorded=accepted?transaction_state_.markSucceeded(request_id,result.payload):transaction_state_.markIndeterminate(request_id,result.payload);
        if(!recorded)transaction_state_.quarantine(request_id,result.payload);
        return nlohmann::json{{"ok",accepted&&recorded},{"requestId",request_id},{"status",accepted&&recorded?"submitted":"indeterminate"},
            {"txHash",classification.tx_hash},{"code",recorded?(accepted?"submitted":"execution_indeterminate"):"persistence_failed"}}.dump();
    }
    const auto extracted=token?field::token_review::executionDigest(*token,command):
        (field::isProgramCallId(command)?std::optional<std::string>(command):std::nullopt);
    if(!extracted)return connectionRefusal(token&&token->trust.category==field::token_review::kMutableTestnet?
        "token_mutable_risk_not_acknowledged":"generic_approval_mismatch");
    const auto& digest=*extracted;
    const bool risk_acknowledged=token && token->trust.category==field::token_review::kMutableTestnet &&
        command.starts_with(field::token_review::kMutableAcknowledgmentPrefix);
    auto expected=*q;
    expected.token_approval=token;
    if(!field::programApprovalMatches(expected,*reviewed,digest))
        return connectionRefusal("generic_approval_mismatch");
    auto gate=[this](){return field::configuredSubmissionRefusal(field::kTransactionSubmissionEnabled,
        testnetSubmissionEnvironment(walletRuntime(),wallet_open_,current_config_path_,current_storage_path_,verified_zone_id_));};
    if(auto refused=gate())return connectionRefusal(refused);
    auto fresh=genericProgramQuote(*q,0);
    if(!fresh)return connectionRefusal("generic_review_unavailable");
    using field::detail::u128;
    auto exec=std::stoull(fresh->fee_state["base_fee_exec"].get<std::string>());
    auto stor=std::stoull(fresh->fee_state["base_fee_stor"].get<std::string>());
    auto e=u128(reviewed->gas_limit)*exec, s=u128(reviewed->wire_bytes)*stor;
    if(e>~u128(0)-s)return connectionRefusal("generic_quote_invalid");
    fresh->fresh.reserve_at_head=field::nativeFeeDecimal(e+s);
    if(token.has_value()!=fresh->token.has_value()) return connectionRefusal("token_context_changed");
    if(auto refused=token ? field::token_review::refusal(*token,digest,*fresh->token,
            fresh->fresh,false,true,true,risk_acknowledged) :
            field::generic_approval::refusal(*reviewed,digest,fresh->fresh,false,true))
        return connectionRefusal(refused);
    if(auto refused=gate())return connectionRefusal(refused);
    // The session invokes this callback after every unsigned check and just
    // before its sole FFI submission. No wallet calls inside its mutex.
    const auto barrier=[&](){
        return generic_review_generation_.load()==review_generation&&programApprovalContext(*q)&&
            connection_requests_.generation()==reviewed->identity.session_generation&&
            transaction_state_.beginProgramExecution(request_id,*reviewed,digest,token);
    };
    const auto result=token ? walletRuntime().lez_core.submitToken(*token,digest,*fresh->token,
        fresh->fresh,current_storage_path_,barrier,risk_acknowledged) :
        walletRuntime().lez_core.submitGeneric(*reviewed,digest,fresh->fresh,barrier);
    if(!result.attempted) {
        const auto current=transaction_state_.find(request_id);
        if(token && current && current->status==field::TransactionRequestStatus::Executing) {
            transaction_state_.markIndeterminate(request_id,"token_attempt_barrier_failed");
            return connectionRefusal("token_attempt_barrier_failed");
        }
        return connectionRefusal("generic_not_sent_review_again");
    }
    auto doc=nlohmann::json::parse(result.payload,nullptr,false);
    auto classification=field::classifyExecutionOutcome(result.error==FfiOperationError_Success,result.payload);
    auto fee=doc.is_object()&&doc.contains("fee")?field::detail::parseDeclaredFee(doc["fee"]):std::nullopt;
    // Official FFI fee declarations use canonical Base58; the proposal
    // commits to the same account in lowercase hex. Compare the decoded identity.
    const auto expected_payer=field::detail::base58AccountId(q->account_id);
    const bool accepted=result.session_usable&&classification.outcome==field::ExecutionOutcome::Accepted&&
        fee&&fee->kind==field::FeeKind::Public&&expected_payer&&fee->payer==*expected_payer&&fee->tip=="0"&&
        fee->gas_limit==std::to_string(reviewed->gas_limit)&&fee->max_fee==reviewed->approved_maximum;
    const auto recorded=accepted?transaction_state_.markSucceeded(request_id,result.payload):
        transaction_state_.markIndeterminate(request_id,result.payload);
    if(!recorded)transaction_state_.quarantine(request_id,result.payload);
    return nlohmann::json{{"ok",accepted&&recorded},{"requestId",request_id},
        {"status",accepted&&recorded?"submitted":"indeterminate"},
        {"txHash",classification.tx_hash},{"code",recorded?(accepted?"submitted":"execution_indeterminate"):"persistence_failed"}}.dump();
}

std::string FieldWalletModule::wallet_prepare_public_transfer(
    const std::string& account_id,
    const std::string& destination_account_id,
    const std::string& amount_le16_hex)
{
    if (auto refused = refuseIfNotOperational("wallet_prepare_public_transfer"))
        return *refused;
    if (sync_incomplete_)
        return syncIncompleteRefusal("wallet_prepare_public_transfer");

    nlohmann::json out;

    const logos::LogosCaller caller = logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "permission_denied";
        return diagnosticDump("prepare_public_transfer", out);
    }

    const std::string wallet_scope = activeWalletScope();

    if (!provider_state_.ready() || !transaction_state_.ready() ||
        wallet_scope.empty()) {
        out["ok"] = false;
        out["code"] = "wallet_not_ready";
        return diagnosticDump("prepare_public_transfer", out);
    }

    if (!field::mayPrepareWalletPublicTransfer(
            caller,
            account_id,
            destination_account_id,
            amount_le16_hex)) {
        out["ok"] = false;
        out["code"] = "invalid_request";
        return diagnosticDump("prepare_public_transfer", out);
    }

    const auto signing_source = resolveSigningSource(
        walletRuntime(),
        account_id,
        field::AccountKind::Public,
        keycard_account_id_);

    if (!signing_source.has_value()) {
        out["ok"] = false;
        out["code"] = "signing_source_unavailable";
        return diagnosticDump("prepare_public_transfer", out);
    }

    // Deliberate repeat (Dec 20 candidate): a separately reviewed and
    // approved software payment may repeat an ordinary submitted or
    // indeterminate transfer under a new request ID. Executing and
    // quarantined conflicts still refuse it, atomically with creation, and
    // the earlier request is never sent again.
    std::optional<std::uint64_t> equivalent;
    const auto request_id =
        transaction_state_.createWalletPublicTransfer(
            account_id,
            destination_account_id,
            amount_le16_hex,
            *signing_source,
            wallet_scope,
            &equivalent,
            true);

    if (!request_id.has_value()) {
        out["ok"] = false;
        if (equivalent.has_value()) {
            out["code"] = "equivalent_transfer_unresolved";
            out["equivalentRequestId"] = *equivalent;
        } else {
            out["code"] = "request_failed";
        }
        return diagnosticDump("prepare_public_transfer", out);
    }

    out["ok"] = true;
    out["requestId"] = *request_id;
    return diagnosticDump("prepare_public_transfer", out);
}

std::string FieldWalletModule::wallet_prepare_shielding_transfer(
    const std::string& account_id,
    const std::string& destination_account_id,
    const std::string& amount_le16_hex)
{
    if (auto refused = refuseIfNotOperational("wallet_prepare_shielding_transfer"))
        return *refused;

#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD) && !defined(FIELD_WALLET_LOCAL_DEVNET_ALL_ROUTES)
    // Local devnet: one provisioned fixture wallet, Public Send only.
    return devnetRouteDisabled("prepare_shielding_transfer");
#endif
    if (sync_incomplete_)
        return syncIncompleteRefusal("wallet_prepare_shielding_transfer");

    nlohmann::json out;
    const auto refuse = [&](const char* code) {
        out["ok"] = false;
        out["code"] = code;
        return diagnosticDump("prepare_shielding_transfer", out);
    };

    const logos::LogosCaller caller = logos::currentCaller();
    if (!field::isTrustedApprovalCaller(caller))
        return refuse("permission_denied");

    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("prepare_shielding_transfer");

    const auto account_read = account_persistence_.read();
    if (!account_read.verified)
        return accountPersistenceRefusal(
            "prepare_shielding_transfer", account_read.status);

    const std::string wallet_scope = activeWalletScope();
    if (!wallet_open_ || !provider_state_.ready() ||
        !transaction_state_.ready() || wallet_scope.empty())
        return refuse("wallet_not_ready");

    if (!field::mayPrepareWalletPublicTransfer(
            caller, account_id, destination_account_id, amount_le16_hex) ||
        account_id == destination_account_id)
        return refuse("invalid_request");

    // Use LEZ Core's native inventory, never a UI-supplied account kind.
    logos::CallError inventory_error;
    const auto accounts =
        loadOwnedAccounts(walletRuntime(), inventory_error, keycard_account_id_);
    if (!inventory_error.ok())
        return refuse("lez_error");
    if (!accounts.has_value())
        return refuse("lez_result_invalid");

    const auto source = field::findOwnedAccount(*accounts, account_id);
    const auto destination =
        field::findOwnedAccount(*accounts, destination_account_id);

    if (!source.has_value() ||
        source->account_kind != field::AccountKind::Public)
        return refuse("invalid_source");

    if (!destination.has_value() ||
        destination->account_kind != field::AccountKind::Private)
        return refuse("invalid_destination");

    const auto signing_source = resolveSigningSource(
        walletRuntime(), account_id, field::AccountKind::Public,
        keycard_account_id_);

    if (!signing_source.has_value() ||
        *signing_source != field::SigningSource::Software)
        return refuse("signing_source_unsupported");

    if (!wallet_open_ || sync_incomplete_ ||
        activeWalletScope() != wallet_scope)
        return refuse("wallet_context_mismatch");

    std::optional<std::uint64_t> equivalent;
    const auto request_id =
        transaction_state_.createWalletShieldingTransfer(
            account_id, destination_account_id, amount_le16_hex,
            wallet_scope, &equivalent, true);

    if (!request_id.has_value()) {
        if (equivalent.has_value()) {
            out["equivalentRequestId"] = *equivalent;
            return refuse("equivalent_transfer_unresolved");
        }
        return refuse("request_failed");
    }

    out["ok"] = true;
    out["requestId"] = *request_id;
    return diagnosticDump("prepare_shielding_transfer", out);
}

// Whether a wallet-owned private-source request still matches this wallet:
// an owned private sender and, for an owned private transfer, an owned
// private recipient, or, for deshielding, an owned public recipient, both in
// LEZ Core's inventory, outside the Keycard account, in the open wallet scope
// with no restore pending.
bool FieldWalletModule::privateTransferStateCurrent(
    const field::TransactionRequest& request)
{
    if (!field::isValidWalletPrivateSourceRequest(request))
        return false;
    const bool foreign = field::isForeignTransferKind(request.kind);
    const auto expected_destination = field::isValidWalletDeshieldingRequest(request)
        ? field::AccountKind::Public : field::AccountKind::Private;
    const auto account_read = account_persistence_.read();
    if (!account_read.verified)
        return false;
    logos::CallError inventory_error;
    const auto accounts =
        loadOwnedAccounts(walletRuntime(), inventory_error, keycard_account_id_);
    if (!inventory_error.ok() || !accounts)
        return false;
    const auto source = field::findOwnedAccount(*accounts, request.account_id);
    const auto destination =
        field::findOwnedAccount(*accounts, request.destination_account_id);
    // A foreign recipient must not be one of this wallet's accounts (an owned
    // recipient takes the owned route); an owned recipient must be owned.
    const bool destination_ok = foreign
        ? !destination
        : destination && destination->account_kind == expected_destination;
    return source && destination_ok &&
        source->account_kind == field::AccountKind::Private &&
        request.account_id != keycard_account_id_ &&
        request.destination_account_id != keycard_account_id_ &&
        wallet_open_ && !sync_incomplete_ &&
        activeWalletScope() == request.wallet_storage_path;
}

// LEZ Core's last synced block is within kPrivateSyncMaxLagBlocks of its
// chain tip (restore_guard.h privateSyncCurrent). Read only; it never syncs.
bool FieldWalletModule::privateStateSynced()
{
    logos::CallError tip_error;
    const int64_t tip = walletRuntime().lez_core.get_current_block_height(&tip_error, 120000);
    logos::CallError last_error;
    const int64_t last = walletRuntime().lez_core.get_last_synced_block(&last_error, 120000);
    return field::privateSyncCurrent(
        tip_error.ok(), tip, last_error.ok(), last,
        field::kPrivateSyncMaxLagBlocks);
}

// Read-only and bounded. Capture may need the initialization block itself
// even when the normal private balance freshness window has not expired.
bool FieldWalletModule::receiveLinkStateCurrent(uint64_t minimum_block)
{
    logos::CallError tip_error,last_error;
    const int64_t tip=walletRuntime().lez_core.get_current_block_height(&tip_error,3000);
    const int64_t last=walletRuntime().lez_core.get_last_synced_block(&last_error,3000);
    return field::receiveLinkPrivateSyncCurrent(tip_error.ok(),tip,last_error.ok(),last,minimum_block);
}

const char* FieldWalletModule::ensureReceiveLinkPrivateState(const std::string& wallet,
    const std::string& zone,uint64_t minimum_block,bool persist_current)
{
    const auto current=[&]{return !wallet.empty()&&!zone.empty()&&wallet_open_&&!sync_incomplete_&&
        !zone_bound_pending_reopen_&&activeWalletScope()==wallet&&providerGrantZone()==zone&&
        walletRuntime().lez_core.hasWalletLock()&&account_persistence_.read().verified;};
    if(!current())return "token_context_unverified";
    if(receiveLinkStateCurrent(minimum_block)&&!persist_current)
        return current()?nullptr:"token_context_unverified";
    if(!current())return "token_context_unverified";
    SyncProgress progress;
    // One bounded incremental batch. No claim, signing, rescan or restore.
    // If this is an old wallet, save verified partial progress and let the
    // next check continue; never capture while the required block is missing.
    const bool at_tip=syncWalletToChainTipInBatches(walletRuntime(),15000,&progress,true);
    if(!current())return "token_context_unverified";
    if(!at_tip&&!(progress.start>=0&&progress.reached>progress.start))return "private_sync_stale";
    logos::CallError save_error;
    const auto saved=walletRuntime().lez_core.save(&save_error,15000);
    if(!current())return "token_context_unverified";
    if(!save_error.ok()||saved!=kWalletFfiSuccess||!syncSavedWalletStorage(walletRuntime(),wallet))
        return "token_quote_sync_persistence_unverified";
    if(!current())return "token_context_unverified";
    if(at_tip)sync_freshness_.recordSuccess(wallet,zone,
        static_cast<int64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count()),progress.reached);
    return receiveLinkStateCurrent(minimum_block)&&current()?nullptr:"private_sync_stale";
}

// Deshielding pays an owned public account that is already in the public
// state of the verified zone (no first credit): LEZ Core must answer its
// public account, read with the zone verified before and after the query.
bool FieldWalletModule::deshieldingRecipientAdmitted(
    const field::TransactionRequest& request)
{
    if (!field::isWalletDeshieldingRoute(request))
        return false;
    const std::string scope_before = activeWalletScope();
    const std::string zone_before = verified_zone_id_;
    if (zone_before.empty() || scope_before != request.wallet_storage_path)
        return false;
    std::string lower_id = request.destination_account_id;
    for (char& c : lower_id) {
        if (c >= 'A' && c <= 'F')
            c = static_cast<char>(c - 'A' + 'a');
    }
    logos::CallError query_error;
    const std::string raw = walletRuntime().lez_core.get_account_public(lower_id, &query_error);
    const bool zone_verified = verified_zone_id_ == zone_before &&
        activeWalletScope() == scope_before;
    return field::classifyPublicAccountQuery(zone_verified, query_error.ok(), raw)
               .readiness == field::AccountReadiness::Ready;
}

// Shared preparation of the two wallet-owned private-source routes. Owned
// private -> owned private (`deshielding` false) or owned private -> owned
// public (`deshielding` true). The accounts come from LEZ Core's native
// inventory, never from the UI; the private state must be synchronized; a
// deshielding recipient must already be in the public state.
std::string FieldWalletModule::preparePrivateSourceTransfer(
    const char* operation,
    bool deshielding,
    const std::string& account_id,
    const std::string& destination_account_id,
    const std::string& amount_le16_hex)
{
    nlohmann::json out;
    const auto refuse = [&](const char* code) {
        out["ok"] = false;
        out["code"] = code;
        return diagnosticDump(operation, out);
    };

    const logos::LogosCaller caller = logos::currentCaller();
    if (!field::isTrustedApprovalCaller(caller))
        return refuse("permission_denied");

    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal(operation);

    const auto account_read = account_persistence_.read();
    if (!account_read.verified)
        return accountPersistenceRefusal(operation, account_read.status);

    const std::string wallet_scope = activeWalletScope();
    if (!wallet_open_ || !provider_state_.ready() ||
        !transaction_state_.ready() || wallet_scope.empty())
        return refuse("wallet_not_ready");

    if (!field::mayPrepareWalletPublicTransfer(
            caller, account_id, destination_account_id, amount_le16_hex) ||
        account_id == destination_account_id)
        return refuse("invalid_request");

    logos::CallError inventory_error;
    const auto accounts =
        loadOwnedAccounts(walletRuntime(), inventory_error, keycard_account_id_);
    if (!inventory_error.ok())
        return refuse("lez_error");
    if (!accounts.has_value())
        return refuse("lez_result_invalid");

    const auto source = field::findOwnedAccount(*accounts, account_id);
    const auto destination =
        field::findOwnedAccount(*accounts, destination_account_id);

    if (!source.has_value() ||
        source->account_kind != field::AccountKind::Private)
        return refuse("invalid_source");

    const auto expected_destination = deshielding
        ? field::AccountKind::Public : field::AccountKind::Private;
    // Deshielding to an account outside this wallet: another user's public
    // account, which must already be in the public state (checked below).
    const bool foreign_deshielding = deshielding && !destination.has_value() &&
        destination_account_id != keycard_account_id_;
    if (!foreign_deshielding &&
        (!destination.has_value() ||
         destination->account_kind != expected_destination ||
         destination_account_id == keycard_account_id_))
        return refuse("invalid_destination");

    const auto signing_source = resolveSigningSource(
        walletRuntime(), account_id, field::AccountKind::Private,
        keycard_account_id_);

    if (!signing_source.has_value() ||
        *signing_source != field::SigningSource::Software)
        return refuse("signing_source_unsupported");

    if (!wallet_open_ || sync_incomplete_ ||
        activeWalletScope() != wallet_scope)
        return refuse("wallet_context_mismatch");

    field::TransactionRequest proposed;
    proposed.origin = field::TransactionOrigin::Wallet;
    proposed.kind = foreign_deshielding
        ? field::TransactionRequestKind::PrivateToForeignPublicNativeTransfer
        : deshielding
        ? field::TransactionRequestKind::PrivateToPublicNativeTransfer
        : field::TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer;
    proposed.account_kind = field::AccountKind::Private;
    proposed.signing_source = field::SigningSource::Software;
    proposed.wallet_storage_path = wallet_scope;
    proposed.account_id = account_id;
    proposed.destination_account_id = destination_account_id;
    proposed.amount_le16_hex = amount_le16_hex;
    if (!field::isValidWalletPrivateSourceRequest(proposed))
        return refuse("invalid_request");
    if (!privateStateSynced())
        return refuse("private_sync_stale");
    if (deshielding && !deshieldingRecipientAdmitted(proposed))
        return refuse("recipient_not_admitted");

    std::optional<std::uint64_t> equivalent;
    const auto request_id = foreign_deshielding
        ? transaction_state_.createWalletForeignTransfer(
              field::TransactionRequestKind::PrivateToForeignPublicNativeTransfer,
              account_id, destination_account_id, std::nullopt, amount_le16_hex,
              wallet_scope, &equivalent, true)
        : deshielding
        ? transaction_state_.createWalletDeshieldingTransfer(
              account_id, destination_account_id, amount_le16_hex,
              wallet_scope, &equivalent, true)
        : transaction_state_.createWalletPrivateTransfer(
              account_id, destination_account_id, amount_le16_hex,
              wallet_scope, &equivalent, true);

    if (!request_id.has_value()) {
        if (equivalent.has_value()) {
            out["equivalentRequestId"] = *equivalent;
            return refuse("equivalent_transfer_unresolved");
        }
        return refuse("request_failed");
    }

    out["ok"] = true;
    out["requestId"] = *request_id;
    out["kind"] = field::transactionKindName(proposed.kind);
    return diagnosticDump(operation, out);
}

// A send to another user's private account by its public receive keys
// (foreign_transfer.h): from the selected public account (transfer_shielded)
// or owned private account (transfer_private). The keys are parsed and
// checked here (both keys required, ML-KEM-768 well-formedness); nothing
// else about the recipient is asked for. The request is then reviewed,
// approved and executed like the owned routes.
std::string FieldWalletModule::wallet_prepare_foreign_private_transfer(
    const std::string& account_id,
    const std::string& recipient_keys,
    const std::string& amount_le16_hex)
{
    if (auto refused = refuseIfNotOperational("wallet_prepare_foreign_private_transfer"))
        return *refused;
    if (sync_incomplete_)
        return syncIncompleteRefusal("wallet_prepare_foreign_private_transfer");
    const char* operation = "prepare_foreign_private_transfer";
    nlohmann::json out;
    const auto refuse = [&](const char* code) {
        out["ok"] = false;
        out["code"] = code;
        return diagnosticDump(operation, out);
    };
    const logos::LogosCaller caller = logos::currentCaller();
    if (!field::isTrustedApprovalCaller(caller))
        return refuse("permission_denied");
    const auto recipient = field::parsePrivateRecipientKeys(recipient_keys);
    if (!recipient)
        return refuse("recipient_keys_invalid");
    if (!field::isAccountIdHex(account_id) || !field::isAmountLe16Hex(amount_le16_hex) ||
        amount_le16_hex.find_first_not_of('0') == std::string::npos)
        return refuse("invalid_request");

    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal(operation);
    const auto account_read = account_persistence_.read();
    if (!account_read.verified)
        return accountPersistenceRefusal(operation, account_read.status);
    const std::string wallet_scope = activeWalletScope();
    if (!wallet_open_ || !transaction_state_.ready() || wallet_scope.empty() ||
        verified_zone_id_.empty())
        return refuse("wallet_not_ready");

    logos::CallError inventory_error;
    const auto accounts = loadOwnedAccounts(walletRuntime(), inventory_error, keycard_account_id_);
    if (!inventory_error.ok())
        return refuse("lez_error");
    if (!accounts)
        return refuse("lez_result_invalid");
    const auto source = field::findOwnedAccount(*accounts, account_id);
    if (!source || account_id == keycard_account_id_)
        return refuse("invalid_source");
    const bool from_public = source->account_kind == field::AccountKind::Public;
    const auto signing = resolveSigningSource(walletRuntime(), account_id, source->account_kind,
                                              keycard_account_id_);
    if (!signing || *signing != field::SigningSource::Software)
        return refuse("signing_source_unsupported");
    if (!from_public && !privateStateSynced())
        return refuse("private_sync_stale");
    if (!wallet_open_ || sync_incomplete_ || activeWalletScope() != wallet_scope)
        return refuse("wallet_context_mismatch");

    const auto kind = from_public
        ? field::TransactionRequestKind::PublicToForeignPrivateNativeTransfer
        : field::TransactionRequestKind::PrivateToForeignPrivateNativeTransfer;
    std::optional<std::uint64_t> equivalent;
    const auto request_id = transaction_state_.createWalletForeignTransfer(kind, account_id,
        std::string(), recipient, amount_le16_hex, wallet_scope, &equivalent, true);
    if (!request_id) {
        if (equivalent) {
            out["equivalentRequestId"] = *equivalent;
            return refuse("equivalent_transfer_unresolved");
        }
        return refuse("request_failed");
    }
    out["ok"] = true;
    out["requestId"] = *request_id;
    out["kind"] = field::transactionKindName(kind);
    out["recipientNullifierPublicKey"] = recipient->npk_hex;
    out["recipientKeysFingerprint"] = field::sha256Hex(
        field::privateRecipientKeysToShareText(*recipient)).substr(0, 16);
    return diagnosticDump(operation, out);
}

std::string FieldWalletModule::wallet_prepare_private_transfer(
    const std::string& account_id,
    const std::string& destination_account_id,
    const std::string& amount_le16_hex)
{
    if (auto refused = refuseIfNotOperational("wallet_prepare_private_transfer"))
        return *refused;
    if (sync_incomplete_)
        return syncIncompleteRefusal("wallet_prepare_private_transfer");
    return preparePrivateSourceTransfer(
        "prepare_private_transfer", false,
        account_id, destination_account_id, amount_le16_hex);
}

std::string FieldWalletModule::wallet_prepare_deshielding_transfer(
    const std::string& account_id,
    const std::string& destination_account_id,
    const std::string& amount_le16_hex)
{
    if (auto refused = refuseIfNotOperational("wallet_prepare_deshielding_transfer"))
        return *refused;
    if (sync_incomplete_)
        return syncIncompleteRefusal("wallet_prepare_deshielding_transfer");
    return preparePrivateSourceTransfer(
        "prepare_deshielding_transfer", true,
        account_id, destination_account_id, amount_le16_hex);
}

std::string FieldWalletModule::provider_propose_public_transfer(
    const std::string& account_id,
    const std::string& expected_zone,
    const std::string& destination_account_id,
    const std::string& amount_le16_hex)
{
    if (auto refused = refuseIfNotOperational("provider_propose_public_transfer"))
        return *refused;
    if (sync_incomplete_)
        return syncIncompleteRefusal("provider_propose_public_transfer");

    nlohmann::json out;

    if (!provider_state_.ready()) {
        out["ok"] = false;
        out["code"] = "provider_not_ready";
        return out.dump();
    }

    const logos::LogosCaller caller =
        logos::currentCaller();

    // The app names the zone it built the request for: it must be the
    // wallet's verified zone, and the grant must be bound to that zone.
    if (providerGrantZone().empty() || expected_zone != providerGrantZone()) {
        out["ok"] = false;
        out["code"] = "transfer_zone_mismatch";
        return out.dump();
    }

    const auto grant = field::authorizedGrant(
        caller,
        provider_state_.permissions(),
        account_id,
        field::Capability::TransactionPropose,
        activeWalletScope(),
        providerGrantZone());

    if (!grant.has_value()) {
        out["ok"] = false;
        out["code"] = "permission_denied";
        return out.dump();
    }

    if (grant->account_kind != field::AccountKind::Public) {
        out["ok"] = false;
        out["code"] = "account_kind_mismatch";
        return out.dump();
    }

    if (!field::isAccountIdHex(account_id) ||
        !field::isAccountIdHex(destination_account_id) ||
        !field::isAmountLe16Hex(amount_le16_hex) ||
        amount_le16_hex.find_first_not_of('0') == std::string::npos ||
        account_id == destination_account_id) {
        out["ok"] = false;
        out["code"] = "invalid_request";
        return out.dump();
    }

    const auto signing_source =
        resolveSigningSource(
            walletRuntime(),
            account_id,
            field::AccountKind::Public,
            keycard_account_id_);

    if (!signing_source.has_value()) {
        out["ok"] = false;
        out["code"] = "signing_source_unavailable";
        return out.dump();
    }

    const auto request_id =
        transaction_state_.createPublicTransfer(
            grant->caller_key,
            caller.name,
            caller.instance,
            account_id,
            destination_account_id,
            amount_le16_hex,
                *signing_source,
                grant->wallet_storage_path,
                providerGrantZone());

    if (!request_id.has_value()) {
        out["ok"] = false;
        out["code"] = "request_failed";
        return out.dump();
    }

    out["ok"] = true;
    out["requestId"] = *request_id;

    return out.dump();
}

std::string FieldWalletModule::provider_propose_private_to_public_transfer(
    const std::string& account_id,
    const std::string& expected_zone,
    const std::string& destination_account_id,
    const std::string& amount_le16_hex)
{
    if (auto refused = refuseIfNotOperational("provider_propose_private_to_public_transfer"))
        return *refused;
    if (sync_incomplete_)
        return syncIncompleteRefusal("provider_propose_private_to_public_transfer");
    return proposeAppTransfer("provider_propose_private_to_public_transfer",
        field::TransactionRequestKind::PrivateToPublicNativeTransfer, account_id, expected_zone,
        destination_account_id, std::nullopt, amount_le16_hex);
}

std::string FieldWalletModule::provider_propose_public_to_private_transfer(
    const std::string& account_id,
    const std::string& expected_zone,
    const std::string& destination_account_id,
    const std::string& amount_le16_hex)
{
    if (auto refused = refuseIfNotOperational("provider_propose_public_to_private_transfer"))
        return *refused;
    if (sync_incomplete_)
        return syncIncompleteRefusal("provider_propose_public_to_private_transfer");
    return proposeAppTransfer("provider_propose_public_to_private_transfer",
        field::TransactionRequestKind::PublicToOwnedPrivateNativeTransfer, account_id, expected_zone,
        destination_account_id, std::nullopt, amount_le16_hex);
}

std::string FieldWalletModule::provider_propose_private_to_private_transfer(
    const std::string& account_id,
    const std::string& expected_zone,
    const std::string& destination_account_id,
    const std::string& amount_le16_hex)
{
    if (auto refused = refuseIfNotOperational("provider_propose_private_to_private_transfer"))
        return *refused;
    if (sync_incomplete_)
        return syncIncompleteRefusal("provider_propose_private_to_private_transfer");
    return proposeAppTransfer("provider_propose_private_to_private_transfer",
        field::TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer, account_id, expected_zone,
        destination_account_id, std::nullopt, amount_le16_hex);
}

std::string FieldWalletModule::provider_propose_foreign_private_transfer(
    const std::string& account_id,
    const std::string& expected_zone,
    const std::string& recipient_keys,
    const std::string& amount_le16_hex)
{
    if (auto refused = refuseIfNotOperational("provider_propose_foreign_private_transfer"))
        return *refused;
    if (sync_incomplete_)
        return syncIncompleteRefusal("provider_propose_foreign_private_transfer");
    // Public receive keys only (private_recipient_keys.h); parsed before any
    // state is touched. The sender's kind decides the route.
    const auto keys = field::parsePrivateRecipientKeys(recipient_keys);
    if (!keys)
        return nlohmann::json{{"ok", false}, {"code", "recipient_keys_invalid"}}.dump();
    const auto grant = provider_state_.ready()
        ? field::authorizedGrant(logos::currentCaller(), provider_state_.permissions(),
              account_id, field::Capability::TransactionPropose, activeWalletScope(),
              providerGrantZone())
        : std::nullopt;
    const auto kind = grant && grant->account_kind == field::AccountKind::Private
        ? field::TransactionRequestKind::PrivateToForeignPrivateNativeTransfer
        : field::TransactionRequestKind::PublicToForeignPrivateNativeTransfer;
    return proposeAppTransfer("provider_propose_foreign_private_transfer", kind, account_id,
        expected_zone, keys->npk_hex, keys, amount_le16_hex);
}

// One implementation for every app-proposed native route except Public Send
// (provider_propose_public_transfer, unchanged). Zone-bound, least privilege
// (app_transfer_authority.h: appRouteAuthorityError), queued only: the user
// adopts it into a reviewed wallet Send. Failures stay generic so that no
// endpoint becomes an inventory oracle.
std::string FieldWalletModule::proposeAppTransfer(
    const char* op, field::TransactionRequestKind kind,
    const std::string& account_id, const std::string& expected_zone,
    const std::string& destination, const std::optional<field::PrivateRecipientKeys>& keys,
    const std::string& amount_le16_hex)
{
    if (auto refused = refuseIfNotOperational(op))
        return *refused;
    if (sync_incomplete_)
        return syncIncompleteRefusal(op);
    nlohmann::json out;
    out["ok"] = false;
    if (!provider_state_.ready() || !transaction_state_.ready()) {
        out["code"] = "provider_not_ready";
        return out.dump();
    }
    const logos::LogosCaller caller = logos::currentCaller();
    if (providerGrantZone().empty() || expected_zone != providerGrantZone()) {
        out["code"] = "transfer_zone_mismatch";
        return out.dump();
    }
    if (!field::isAccountIdHex(account_id) || !field::isAmountLe16Hex(amount_le16_hex) ||
        amount_le16_hex.find_first_not_of('0') == std::string::npos ||
        (!keys && (!field::isAccountIdHex(destination) || destination == account_id))) {
        out["code"] = "invalid_request";
        return out.dump();
    }
    if (const char* error = field::appRouteAuthorityError(caller, provider_state_.permissions(),
            kind, account_id, destination, activeWalletScope(), providerGrantZone())) {
        out["code"] = std::string(error) == "app_authority_revoked" ? "permission_denied" : error;
        return out.dump();
    }
    const auto grant = field::authorizedGrant(caller, provider_state_.permissions(), account_id,
        field::Capability::TransactionPropose, activeWalletScope(), providerGrantZone());
    const auto source_kind = field::appSourceKind(kind);
    const auto signing = resolveSigningSource(walletRuntime(), account_id, source_kind,
                                              keycard_account_id_);
    if (!grant || !signing || *signing != field::SigningSource::Software) {
        out["code"] = "signing_source_unsupported";
        return out.dump();
    }
    field::TransactionRequest proposal;
    proposal.origin = field::TransactionOrigin::Provider;
    proposal.kind = kind;
    proposal.caller_key = grant->caller_key;
    proposal.module_name = caller.name;
    proposal.module_instance = caller.instance;
    proposal.account_id = account_id;
    proposal.account_kind = source_kind;
    proposal.signing_source = *signing;
    proposal.destination_account_id = keys ? keys->npk_hex : destination;
    proposal.destination_viewing_key_hex = keys ? keys->vpk_hex : std::string();
    proposal.amount_le16_hex = amount_le16_hex;
    proposal.wallet_storage_path = grant->wallet_storage_path;
    proposal.app_zone_id = providerGrantZone();
    const auto id = transaction_state_.createAppTransfer(proposal);
    if (!id) {
        out["code"] = "request_failed";
        return out.dump();
    }
    out["ok"] = true;
    out["requestId"] = *id;
    out["kind"] = field::transactionKindName(kind);
    return out.dump();
}

std::string FieldWalletModule::approval_adopt_provider_transfer(
    uint64_t request_id,
    const std::string& account_id,
    const std::string& destination_account_id,
    const std::string& amount_le16_hex)
{
    if (auto refused = refuseIfNotOperational("approval_adopt_provider_transfer"))
        return *refused;
    if (sync_incomplete_)
        return syncIncompleteRefusal("approval_adopt_provider_transfer");
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("approval_adopt_provider_transfer");
    if (!field::isTrustedApprovalCaller(logos::currentCaller()))
        return connectionRefusal("approval_not_authorized");
    if (!provider_state_.ready() || !transaction_state_.ready())
        return connectionRefusal("provider_not_ready");
    const auto scope = activeWalletScope();
    const auto zone = providerGrantZone();
    if (scope.empty() || zone.empty() || !wallet_open_)
        return connectionRefusal("wallet_not_ready");

    const auto request = transaction_state_.find(request_id);
    if (!request || request->origin != field::TransactionOrigin::Provider ||
        !field::isProviderRequestForStorage(*request, scope))
        return connectionRefusal("request_not_found");
    if (!field::isAppNativeTransferKind(request->kind) ||
        !field::isValidAppTransferProposal(*request))
        return connectionRefusal("app_route_unsupported");
    if (request->status != field::TransactionRequestStatus::Pending)
        return connectionRefusal("request_not_pending");
    // Exactly the terms the user reviewed (for a foreign private recipient,
    // the destination is its nullifier public key; the viewing key is the
    // proposal's own and is bound by the identity and the adopted terms).
    if (request->account_id != account_id ||
        request->destination_account_id != destination_account_id ||
        request->amount_le16_hex != amount_le16_hex)
        return connectionRefusal("request_terms_mismatch");
    if (request->app_zone_id != zone)
        return connectionRefusal("app_context_changed");
    // The app still holds the zone-bound authority for this route.
    const auto caller = field::proposalCaller(*request);
    if (!caller)
        return connectionRefusal("request_identity_mismatch");
    if (field::appRouteAuthorityError(*caller, provider_state_.permissions(), request->kind,
            request->account_id, request->destination_account_id, scope, zone))
        return connectionRefusal("app_authority_revoked");
    // A wallet-owned software account of the proposal's kind; the wallet's
    // own inventory decides the route (never the app).
    const auto source_kind = field::appSourceKind(request->kind);
    const auto signing = resolveSigningSource(walletRuntime(), request->account_id,
        source_kind, keycard_account_id_);
    if (!signing || *signing != field::SigningSource::Software ||
        request->signing_source != field::SigningSource::Software)
        return connectionRefusal("keycard_execution_unsupported");
    logos::CallError inventory_error;
    const auto owned = loadOwnedAccounts(walletRuntime(), inventory_error, keycard_account_id_);
    if (!inventory_error.ok() || !owned)
        return connectionRefusal("account_inventory_unavailable");
    const auto sender = field::findOwnedAccount(*owned, request->account_id);
    const auto recipient = field::findOwnedAccount(*owned, request->destination_account_id);
    if (!sender || sender->account_kind != source_kind)
        return connectionRefusal("app_route_unsupported");
    auto wallet_kind = request->kind;
    switch (request->kind) {
    case field::TransactionRequestKind::PublicToOwnedPrivateNativeTransfer:
    case field::TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer:
        if (!recipient || recipient->account_kind != field::AccountKind::Private)
            return connectionRefusal("recipient_route_mismatch");
        break;
    case field::TransactionRequestKind::PrivateToPublicNativeTransfer:
        if (recipient && recipient->account_kind != field::AccountKind::Public)
            return connectionRefusal("recipient_route_mismatch");
        if (!recipient)
            wallet_kind = field::TransactionRequestKind::PrivateToForeignPublicNativeTransfer;
        break;
    case field::TransactionRequestKind::PublicToForeignPrivateNativeTransfer:
    case field::TransactionRequestKind::PrivateToForeignPrivateNativeTransfer:
        if (recipient)
            return connectionRefusal("recipient_route_mismatch");
        break;
    default:
        break;
    }
    if (!field::supportedExecutionRoute(wallet_kind))
        return connectionRefusal("route_disabled");
    if (source_kind == field::AccountKind::Private && !privateStateSynced())
        return connectionRefusal("private_sync_stale");
    const auto candidate = field::TransactionRequestStore::adoptionCandidate(
        *request, scope, wallet_kind);
    if (!candidate)
        return connectionRefusal("request_not_adoptable");
    if (field::isWalletDeshieldingRoute(*candidate) && !deshieldingRecipientAdmitted(*candidate))
        return connectionRefusal("recipient_not_admitted");

    const auto adopted = transaction_state_.adoptProviderTransfer(request_id, scope, wallet_kind);
    if (!adopted.id)
        return connectionRefusal(adopted.code ? adopted.code : "request_failed");
    nlohmann::json out{
        {"ok", true},
        {"requestId", *adopted.id},
        {"sourceRequestId", request_id},
        {"kind", field::transactionKindName(wallet_kind)},
        {"accountId", request->account_id},
        {"destinationAccountId", request->destination_account_id},
        {"amountLe16Hex", request->amount_le16_hex},
        {"signingSource", "software"},
        {"status", "pending"},
        {"appZoneId", zone},
        {"app", {{"moduleName", request->module_name},
                 {"moduleInstance", request->module_instance}}},
    };
    if (field::appForeignPrivateKind(request->kind)) {
        const auto keys = field::makePrivateRecipientKeys(request->destination_account_id,
                                                          request->destination_viewing_key_hex);
        if (keys)
            out["recipientKeysFingerprint"] = field::sha256Hex(
                field::privateRecipientKeysToShareText(*keys)).substr(0, 16);
    }
    return out.dump();
}

std::string FieldWalletModule::provider_get_transaction_status(
    uint64_t request_id)
{
    if (auto refused = refuseIfNotOperational("provider_get_transaction_status"))
        return *refused;

    nlohmann::json out;

    if (!provider_state_.ready()) {
        out["ok"] = false;
        out["code"] = "provider_not_ready";
        return out.dump();
    }

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isDappCallerEligible(caller)) {
        out["ok"] = false;
        out["code"] = "caller_not_eligible";
        return out.dump();
    }

    const auto caller_key =
        field::callerKey(caller);

    if (!caller_key.has_value()) {
        out["ok"] = false;
        out["code"] = "caller_not_eligible";
        return out.dump();
    }

    const auto request =
        transaction_state_.find(request_id);

    // Do not reveal whether another dApp's request ID exists.
    if (!request.has_value() ||
        !field::isProviderRequestForStorage(
            *request, activeWalletScope()) ||
        request->caller_key != *caller_key) {
        out["ok"] = false;
        out["code"] = "request_not_found";
        return out.dump();
    }

    out["ok"] = true;
    out["requestId"] = request_id;

    // Generic status is app-scoped, read-only and never reveals raw FFI
    // diagnostics. Inclusion is not execution proof; expose the exact public
    // root actor state only for this app's own approved call and current grant.
    if(request->kind==field::TransactionRequestKind::PublicProgramCallReview){
        field::ExclusiveOperation exclusive(transaction_state_);
        if(!exclusive.acquired())return operationInProgressRefusal("provider_get_transaction_status");
        const auto scope=activeWalletScope(),zone=providerGrantZone();
        const auto generation=connection_requests_.generation();
        auto current=[&](){return wallet_open_&&activeWalletScope()==scope&&providerGrantZone()==zone&&
            request->wallet_storage_path==scope&&request->program_zone_id==zone&&
            generation==connection_requests_.generation()&&
            ownedPrivateProviderDestinationAllowed(caller,*request,scope,zone)&&
            field::authorizedGrant(caller,provider_state_.permissions(),request->account_id,
                request->account_kind==field::AccountKind::Private?field::Capability::TransactionPropose:field::Capability::PublicProgramPropose,scope,zone).has_value();};
        if(!current())return connectionRefusal("request_not_found");
        auto q=transaction_state_.find(request_id);
        if(!q)return connectionRefusal("request_not_found");
        if(auto hash=field::pollableTxHash(*q)){
            out["txHash"]=*hash;
            logos::CallError error;
            const bool found=walletRuntime().lez_core.poll_transaction_status(*hash,&error);
            if(!current())return connectionRefusal("wallet_context_changed");
            if(error.ok()&&found&&transaction_state_.markIncluded(request_id))q=transaction_state_.find(request_id);
        }
        if(!q)return connectionRefusal("request_not_found");
        out["status"]=q->status==field::TransactionRequestStatus::Succeeded?"submitted":field::transactionStatusName(q->status);
        if(q->status==field::TransactionRequestStatus::Included&&q->program_approval){
            auto doc=nlohmann::json::parse(q->result,nullptr,false);
            if(doc.is_object()&&doc.contains("tx_hash")&&doc["tx_hash"].is_string()&&
                field::isCanonicalTxHash(doc["tx_hash"].get<std::string>()))out["txHash"]=doc["tx_hash"];
            // A private-destination proposal reports status/hash only.
            // Never return private recipient state or a generic readback.
            if(field::typedPrivateDeliveryRequest(*q))return out.dump();
            logos::CallError error;
            auto raw=walletRuntime().lez_core.get_account_public(q->account_id,&error);
            auto actor=field::selectPublicActorStateBounded(error.ok(),raw,q->program_id,262144,131072);
            if(current()&&actor.code.empty()&&actor.data_hex){
                out["programReadback"]={{"accountId",q->account_id},{"programId",q->program_id},
                    {"zoneId",q->program_zone_id},{"instructionHex",q->program_instruction_hex},
                    {"stateHex",*actor.data_hex}};
            }
        }
        return out.dump();
    }

    // Adopted into a wallet Send: the app sees that request's outcome,
    // named so that submitted, included and unknown are never confused.
    if (request->adopted_request_id != 0) {
        const auto adopted = transaction_state_.find(request->adopted_request_id);
        if (!adopted) {
            out["status"] = "unknown";
            return out.dump();
        }
        const auto status = request->status == field::TransactionRequestStatus::Rejected &&
                adopted->status == field::TransactionRequestStatus::Pending
            ? field::TransactionRequestStatus::Rejected : adopted->status;
        out["status"] = field::appTransferStatusName(status, true);
        out["adopted"] = true;
        if (const auto hash = field::pollableTxHash(*adopted))
            out["txHash"] = *hash;
        else if (adopted->status == field::TransactionRequestStatus::Included) {
            const auto doc = nlohmann::json::parse(adopted->result, nullptr, false);
            if (doc.is_object() && doc.contains("tx_hash") && doc["tx_hash"].is_string() &&
                field::isCanonicalTxHash(doc["tx_hash"].get<std::string>()))
                out["txHash"] = doc["tx_hash"];
        }
        return out.dump();
    }


    switch (request->status) {
    case field::TransactionRequestStatus::Pending:
        out["status"] = "pending";
        break;

    case field::TransactionRequestStatus::Executing:
        out["status"] = "executing";
        break;

    case field::TransactionRequestStatus::Succeeded:
        out["status"] = "succeeded";
        out["lezResult"] = request->result;
        break;

    case field::TransactionRequestStatus::Rejected:
        out["status"] = "rejected";
        break;

    case field::TransactionRequestStatus::ExecutionFailed:
        out["status"] = "execution_failed";
        out["lezResult"] = request->result;
        break;

    case field::TransactionRequestStatus::Indeterminate:
        out["status"] = "indeterminate";
        out["lezResult"] = request->result;
        break;

    case field::TransactionRequestStatus::Included:
        out["status"] = "included";
        out["lezResult"] = request->result;
        break;
    }

    return out.dump();
}

// This app's open (pending) review for one program in the current wallet and
// zone, so it can recover after a restart without proposing again.
std::string FieldWalletModule::provider_get_my_pending_program_call(
    const std::string& program_id)
{
    if (auto refused = refuseIfNotOperational("provider_get_my_pending_program_call"))
        return *refused;
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("provider_get_my_pending_program_call");
    if (!provider_state_.ready() || !transaction_state_.ready() ||
        !wallet_open_ || zone_bound_pending_reopen_)
        return connectionRefusal("provider_not_ready");
    if (!field::isProgramCallId(program_id))
        return connectionRefusal("program_id_invalid");
    const auto caller = logos::currentCaller();
    if (!field::isDappCallerEligible(caller) ||
        field::isTrustedApprovalCaller(caller))
        return connectionRefusal("caller_not_eligible");
    const auto key = field::callerKey(caller);
    if (!key)
        return connectionRefusal("caller_not_eligible");
    const auto scope = activeWalletScope();
    const auto zone = verified_zone_id_;
    std::uint64_t newest = 0;
    for (const auto& request : transaction_state_.all()) {
        if (request.kind != field::TransactionRequestKind::PublicProgramCallReview ||
            request.status == field::TransactionRequestStatus::Rejected ||
            request.caller_key != *key || request.wallet_storage_path != scope ||
            request.program_zone_id != zone || request.program_id != program_id ||
            !ownedPrivateProviderDestinationAllowed(caller,request,scope,zone)||
            !field::authorizedGrant(caller, provider_state_.permissions(),
                request.account_id, request.account_kind==field::AccountKind::Private?field::Capability::TransactionPropose:field::Capability::PublicProgramPropose,
                scope, zone))
            continue;
        newest = std::max(newest, request.id);
    }
    return nlohmann::json{{"ok", true}, {"requestId",
        newest ? nlohmann::json(newest) : nlohmann::json(nullptr)}}.dump();
}

std::string FieldWalletModule::approval_list_requests()
{
    if (auto refused = refuseIfNotOperational("approval_list_requests"))
        return *refused;

    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("approval_list_requests");

    nlohmann::json out;

    if (!provider_state_.ready()) {
        out["ok"] = false;
        out["code"] = "provider_not_ready";
        return out.dump();
    }

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return out.dump();
    }

    nlohmann::json requests =
        nlohmann::json::array();

    for (const auto& request : access_requests_.all()) {
        nlohmann::json capabilities =
            nlohmann::json::array();

        for (const auto capability : request.capabilities)
            capabilities.push_back(
                field::capabilityName(capability));

        requests.push_back({
            {"callerKey", request.caller_key},
            {"moduleName", request.module_name},
            {"moduleInstance", request.module_instance},
            {"capabilities", std::move(capabilities)},
        });
    }

    out["ok"] = true;
    out["requests"] = std::move(requests);

    return out.dump();
}

std::string FieldWalletModule::approval_list_connection_requests()
{
    if (auto refused = refuseIfNotOperational("approval_list_connection_requests"))
        return *refused;
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("approval_list_connection_requests");
    if (!field::isTrustedApprovalCaller(logos::currentCaller()))
        return connectionRefusal("approval_not_authorized");
    if (!provider_state_.ready())
        return connectionRefusal("provider_not_ready");
    const auto context = connectionContext();
    if (!context.valid() || zone_bound_pending_reopen_)
        return connectionRefusal("wallet_not_ready");
    auto requests = nlohmann::json::array();
    for (const auto& request : connection_requests_.pendingAll(context))
        requests.push_back({{"requestId", request.id},
            {"moduleName", request.module_name},
            {"moduleInstance", request.module_instance},
            {"capabilities", connectionCapabilities(request.capabilities)}});
    return nlohmann::json{{"ok", true}, {"requests", requests}}.dump();
}

std::string FieldWalletModule::approval_list_transaction_requests()
{
    if (auto refused = refuseIfNotOperational("approval_list_transaction_requests"))
        return *refused;

    nlohmann::json out;

    if (!provider_state_.ready()) {
        out["ok"] = false;
        out["code"] = "provider_not_ready";
        return out.dump();
    }

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return out.dump();
    }

    const auto scope=activeWalletScope(),zone=providerGrantZone();
    if(!scope.empty()&&!zone.empty()&&wallet_open_&&!sync_incomplete_&&!zone_bound_pending_reopen_&&
       account_persistence_.read().verified&&walletRuntime().lez_core.hasWalletLock()){
        // Reopen only a recognized unsigned preview failure. Unknown preview or
        // actual execution remains visible in Activity and blocked.
        for(const auto& q:transaction_state_.all()){
            if(q.wallet_storage_path!=scope||q.program_zone_id!=zone||!field::recoverableUnsignedForeignPreview(q))continue;
            field::ExclusiveOperation exclusive(transaction_state_);
            if(exclusive.acquired()&&scope==activeWalletScope()&&zone==providerGrantZone())
                transaction_state_.recoverUnsignedForeignPreview(q.id,scope,zone);
        }
    }

    nlohmann::json requests =
        nlohmann::json::array();

    for (const auto& request : transaction_state_.all()) {
        const bool owner_token=field::walletTokenRequest(request) &&
            field::isWalletRequestForStorage(request,activeWalletScope()) &&
            request.status==field::TransactionRequestStatus::Pending;
        if (!owner_token && !field::isPendingProviderApproval(request)) {
            continue;
        }

        if (!owner_token && !field::isProviderRequestForStorage(
                request, activeWalletScope())) {
            continue;
        }

        std::string type;

        switch (request.kind) {
        case field::TransactionRequestKind::PublicNativeTransfer:
            type = "public_native_transfer";
            break;

        case field::TransactionRequestKind::PrivateToPublicNativeTransfer:
            type = "private_to_public_native_transfer";
            break;

        case field::TransactionRequestKind::PublicToOwnedPrivateNativeTransfer:
            type = "public_to_private_native_transfer";
            break;

        case field::TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer:
            type = "private_to_private_native_transfer";
            break;
        case field::TransactionRequestKind::PublicProgramCallReview:
            type = "public_program_proposal";
            break;
        case field::TransactionRequestKind::PublicToForeignPrivateNativeTransfer:
            type = "public_to_foreign_private_native_transfer";
            break;
        case field::TransactionRequestKind::PrivateToForeignPrivateNativeTransfer:
            type = "private_to_foreign_private_native_transfer";
            break;
        case field::TransactionRequestKind::PrivateToForeignPublicNativeTransfer:
            continue;   // a wallet kind only (adoption decides it)
        }

        if (request.kind == field::TransactionRequestKind::PublicProgramCallReview) {
            requests.push_back({{"requestId", request.id}, {"type", type},
                {"moduleName", request.module_name},
                {"moduleInstance", request.module_instance},
                {"accountId", request.account_id}, {"accountKind", request.account_kind==field::AccountKind::Private?"private":"public"},
                {"zoneId", request.program_zone_id},
                {"programId", request.program_id},
                {"publicProgramId", request.program_id},
                {"walletToken", request.origin == field::TransactionOrigin::Wallet && !request.token_definition.empty()},
                {"tokenDefinition", request.token_definition},
                {"tokenRoute", request.token_route},
                {"tokenPrivateRecipient", request.token_private_recipient},
                {"instructionBytes", request.program_instruction_hex.size() / 2},
                {"effectPreview", field::programEffectPreview(request.program_zone_id,
                    request.program_id, request.program_instruction_hex)},
                {"publicationAvailable", false},
                {"publicationBlocker", field::typedPrivateDeliveryRequest(request) ?
                    "owned_private_token_dedicated_review_required" :
                    publicAdapterBuilt ? "proposal_review_required" : "adapter_unavailable"}});
            auto& row=requests.back();
            if(field::associatedPrivateTokenRequest(request)){
                row.update(field::token_review::associatedPrivatePresentation(request.token_route,request.account_id,request.token_private_recipient,
                    request.token_definition,request.program_instruction_hex.substr(194)));
                row["effectPreview"]={{"decodeStatus","decoded"},{"instructionHex",request.program_instruction_hex},{"effectScope",request.token_route}};
                row["publicationBlocker"]="owned_private_token_dedicated_review_required";
                if(request.token_route==field::token_review::kAssociatedForeignPrivateRoute){
                    // This is a read-only draft status assertion, not a fee
                    // quote or permission to dispatch. Legacy UI may ignore it.
                    if(owner_token){
                        bool unsignedCertified=false;
                        if(wallet_open_&&!sync_incomplete_&&!zone_bound_pending_reopen_&&
                           account_persistence_.read().verified&&walletRuntime().lez_core.hasWalletLock()){
                            field::ExclusiveOperation exclusive(transaction_state_);
                            if(exclusive.acquired()&&scope==activeWalletScope()&&zone==providerGrantZone())
                                unsignedCertified=transaction_state_.certifiedUnsignedAssociatedForeign(request.id,scope,zone);
                        }
                        row["unsignedRetryCertified"]=unsignedCertified;
                    }
                    auto meta=field::token_review::foreignTokenClaimedMetadata(request.token_receive_request);
                    if(!meta){requests.erase(requests.end()-1);continue;}
                    row["tokenReceiveRequestSha256"]=request.token_receive_request_sha256;row["recipientInitializationTx"]=meta->init_tx;
                    row["recipientInitializationPayer"]=meta->init_payer;
                }
            }
            if(const auto call=field::associatedTokenCall(request)){
                row.update(field::token_review::associatedPresentation(*call));
                row["publicationBlocker"]="associated_token_review_required";
            }
            if(field::foreignPrivateTokenRequest(request)){
                auto meta=field::token_review::foreignTokenClaimedMetadata(request.token_receive_request);
                if(!meta){requests.erase(requests.end()-1);continue;}
                row["asyncDeliveryRisk"]=true;
                row["deliveryMode"]=request.account_kind==field::AccountKind::Private?"sealed":"clear";
                row["tokenReceiveRequestSha256"]=request.token_receive_request_sha256;
                row["recipientInitializationTx"]=meta->init_tx;row["recipientInitializationPayer"]=meta->init_payer;
            }
            if(field::receiveLinkTokenRequest(request))row["initializationPrivacyLink"]=true;
            continue;
        }

        // Adopted proposals live on as wallet Sends; never listed twice.
        if (request.adopted_request_id != 0)
            continue;
        // Any supported native route, zone-bound, while the app still holds
        // its authority; adoption checks everything again.
        const auto proposer = field::proposalCaller(request);
        const bool adoptable =
            field::isValidAppTransferProposal(request) &&
            request.app_zone_id == providerGrantZone() &&
            request.signing_source == field::SigningSource::Software && proposer &&
            !field::appRouteAuthorityError(*proposer, provider_state_.permissions(), request.kind,
                request.account_id, request.destination_account_id, activeWalletScope(),
                providerGrantZone());
        nlohmann::json foreign_keys = nullptr;
        if (field::appForeignPrivateKind(request.kind)) {
            // Public receive keys only, as the app proposed them.
            foreign_keys = {{"nullifierPublicKey", request.destination_account_id},
                            {"viewingPublicKey", request.destination_viewing_key_hex}};
        }
        requests.push_back({
            {"recipientKeys", foreign_keys},
            {"requestId", request.id},
            {"type", type},
            {"zoneId", request.app_zone_id},
            {"adoptable", adoptable},
            {"callerKey", request.caller_key},
            {"moduleName", request.module_name},
            {"moduleInstance", request.module_instance},
            {"accountId", request.account_id},
            {"accountKind",
             field::accountKindName(request.account_kind)},
            {"destinationAccountId",
             request.destination_account_id},
            {"amountLe16Hex",
             request.amount_le16_hex},
        });
    }

    out["ok"] = true;
    out["requests"] = std::move(requests);

    return out.dump();
}

std::string FieldWalletModule::approval_reject_transaction(
    uint64_t request_id)
{
    if (auto refused = refuseIfNotOperational("approval_reject_transaction"))
        return *refused;

    nlohmann::json out;

    if (!provider_state_.ready()) {
        out["ok"] = false;
        out["code"] = "provider_not_ready";
        return out.dump();
    }

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return out.dump();
    }

    const auto request =
        transaction_state_.find(request_id);

    if (!request.has_value()) {
        out["ok"] = false;
        out["code"] = "request_not_found";
        return out.dump();
    }

    if (!field::walletTokenRequest(*request) && !field::isProviderApprovalOrigin(*request)) {
        out["ok"] = false;
        out["code"] = "transaction_origin_mismatch";
        return out.dump();
    }

    if (!(field::walletTokenRequest(*request) && field::isWalletRequestForStorage(*request,activeWalletScope())) &&
        !field::isProviderRequestForStorage(
            *request, activeWalletScope())) {
        out["ok"] = false;
        out["code"] = "request_not_found";
        return out.dump();
    }

    if (request->status !=
        field::TransactionRequestStatus::Pending) {
        out["ok"] = false;
        out["code"] = "request_not_pending";
        return out.dump();
    }

    std::optional<field::ExclusiveOperation> unsigned_cancel;
    if(request->token_route==field::token_review::kAssociatedForeignPrivateRoute&&field::keylessPublicForeignPreview(*request)){
        unsigned_cancel.emplace(transaction_state_);
        if(!unsigned_cancel->acquired()||!wallet_open_||sync_incomplete_||zone_bound_pending_reopen_||
           !account_persistence_.read().verified||!walletRuntime().lez_core.hasWalletLock()||
           !transaction_state_.certifiedUnsignedAssociatedForeign(request_id,activeWalletScope(),providerGrantZone()))
            return connectionRefusal("associated_private_confirmation_unverified");
    }
    if (!transaction_state_.reject(request_id)) {
        out["ok"] = false;
        out["code"] = "request_state_failed";
        return out.dump();
    }

    out["ok"] = true;
    out["requestId"] = request_id;
    out["status"] = "rejected";

    return out.dump();
}


std::string FieldWalletModule::wallet_list_pending_transactions()
{
    if (auto refused = refuseIfNotOperational("wallet_list_pending_transactions"))
        return *refused;

    nlohmann::json out;

    if (!field::isTrustedApprovalCaller(logos::currentCaller())) {
        out["ok"] = false;
        out["code"] = "permission_denied";
        return diagnosticDump("list_pending_transactions", out);
    }

    if (!transaction_state_.ready()) {
        out["ok"] = false;
        out["code"] = "wallet_not_ready";
        return diagnosticDump("list_pending_transactions", out);
    }

    nlohmann::json requests = nlohmann::json::array();

    for (const auto& request : transaction_state_.all()) {
        if (!request.token_definition.empty() || !field::isPendingWalletRequest(request)) {
            continue;
        }

        if (!field::isWalletRequestForStorage(
                request,
                activeWalletScope())) {
            continue;
        }

        requests.push_back({
            {"requestId", request.id},
            {"kind", field::transactionKindName(request.kind)},
            {"accountId", request.account_id},
            {"destinationAccountId", request.destination_account_id},
            {"amountLe16Hex", request.amount_le16_hex},
            {"signingSource",
                request.signing_source == field::SigningSource::Keycard
                    ? "keycard"
                    : request.signing_source ==
                              field::SigningSource::Software
                          ? "software"
                          : "unknown"},
            {"status", "pending"},
            {"outcomeUnknown", transaction_state_.isQuarantined(request.id)},
        });
        // The UI can identify the exact saved key pair without exposing it.
        if (!request.destination_viewing_key_hex.empty())
            requests.back()["recipientKeysFingerprint"] = field::sha256Hex(
                request.destination_account_id + "\n" +
                request.destination_viewing_key_hex + "\n").substr(0, 16);
        if (request.source_request_id != 0) {
            const auto source = transaction_state_.find(request.source_request_id);
            requests.back()["adoptedSourceRequestId"] = request.source_request_id;
            if (source && field::isProviderRequestForStorage(*source, activeWalletScope()) &&
                source->adopted_request_id == request.id) {
                requests.back()["adoptedSourceApp"] = source->module_name;
                requests.back()["adoptedSourceInstance"] = source->module_instance;
            }
        }
    }

    out["ok"] = true;
    out["requests"] = std::move(requests);
    return diagnosticDump("list_pending_transactions", out);
}

std::string FieldWalletModule::wallet_get_transaction_status(
    uint64_t request_id)
{
    if (auto refused = refuseIfNotOperational("wallet_get_transaction_status"))
        return *refused;

    nlohmann::json out;

    if (!field::isTrustedApprovalCaller(logos::currentCaller())) {
        out["ok"] = false;
        out["code"] = "permission_denied";
        return diagnosticDump("get_transaction_status", out);
    }

    if (!transaction_state_.ready()) {
        out["ok"] = false;
        out["code"] = "wallet_not_ready";
        return diagnosticDump("get_transaction_status", out);
    }

    const auto request = transaction_state_.find(request_id);

    if (!request.has_value() ||
        !field::isWalletRequestForStorage(
            *request,
            activeWalletScope())) {
        out["ok"] = false;
        out["code"] = "request_not_found";
        return diagnosticDump("get_transaction_status", out);
    }

    out["ok"] = true;
    out["requestId"] = request->id;
    out["outcomeUnknown"] = transaction_state_.isQuarantined(request->id);
    out["kind"] = field::transactionKindName(request->kind);
    if (request->source_request_id != 0) {
        const auto source = transaction_state_.find(request->source_request_id);
        out["adoptedSourceRequestId"] = request->source_request_id;
        if (source && field::isProviderRequestForStorage(*source, activeWalletScope()) &&
            source->adopted_request_id == request->id) {
            out["adoptedSourceApp"] = source->module_name;
            out["adoptedSourceInstance"] = source->module_instance;
        }
    }
    // The recipient side, as far as the sender can know it: a foreign
    // private credit stays "pending recipient receive" (foreign_transfer.h).
    out["recipientReceipt"] = field::recipientReceiptJson(*request);
    if (!request->destination_viewing_key_hex.empty())
        out["recipientKeysFingerprint"] = field::sha256Hex(
            request->destination_account_id + "\n" +
            request->destination_viewing_key_hex + "\n").substr(0, 16);
    out["accountId"] = request->account_id;
    out["destinationAccountId"] =
        request->destination_account_id;
    out["amountLe16Hex"] = request->amount_le16_hex;
    out["signingSource"] =
        request->signing_source == field::SigningSource::Keycard
            ? "keycard"
            : request->signing_source == field::SigningSource::Software
                ? "software"
                : "unknown";

    switch (request->status) {
    case field::TransactionRequestStatus::Pending:
        out["status"] = "pending";
        break;
    case field::TransactionRequestStatus::Executing:
        out["status"] = "executing";
        break;
    case field::TransactionRequestStatus::Succeeded:
        out["status"] = "succeeded";
        out["lezResult"] = request->result;
        break;
    case field::TransactionRequestStatus::Rejected:
        out["status"] = "rejected";
        break;
    case field::TransactionRequestStatus::ExecutionFailed:
        out["status"] = "execution_failed";
        out["lezResult"] = request->result;
        break;
    case field::TransactionRequestStatus::Indeterminate:
        out["status"] = "indeterminate";
        out["lezResult"] = request->result;
        break;

    case field::TransactionRequestStatus::Included:
        out["status"] = "included";
        out["lezResult"] = request->result;
        break;
    }

    return diagnosticDump("get_transaction_status", out);
}


std::string FieldWalletModule::wallet_cancel_pending_transaction(
    uint64_t request_id)
{
    if (auto refused = refuseIfNotOperational("wallet_cancel_pending_transaction"))
        return *refused;

    nlohmann::json out;

    if (!field::isTrustedApprovalCaller(logos::currentCaller())) {
        out["ok"] = false;
        out["code"] = "permission_denied";
        return diagnosticDump("cancel_pending_transaction", out);
    }

    if (!transaction_state_.ready()) {
        out["ok"] = false;
        out["code"] = "wallet_not_ready";
        return diagnosticDump("cancel_pending_transaction", out);
    }

    const auto request = transaction_state_.find(request_id);
    if (!request.has_value() ||
        !field::isWalletRequestForStorage(
            *request,
            activeWalletScope())) {
        out["ok"] = false;
        out["code"] = "request_not_found";
        return diagnosticDump("cancel_pending_transaction", out);
    }

    // The origin and pending-status checks happen inside the
    // locked, persisted state transition.
    if (!transaction_state_.cancelWalletPending(request_id)) {
        out["ok"] = false;
        out["code"] = "request_not_cancellable";
        return diagnosticDump("cancel_pending_transaction", out);
    }

    out["ok"] = true;
    out["requestId"] = request_id;
    out["status"] = "rejected";
    return diagnosticDump("cancel_pending_transaction", out);
}

std::string FieldWalletModule::wallet_review_transfer(
    uint64_t request_id)
{
    if (auto refused = refuseIfNotOperational("wallet_review_transfer"))
        return *refused;
    if (sync_incomplete_)
        return syncIncompleteRefusal("wallet_review_transfer");
    return wallet_review_transfer_with_buffer(request_id, 10, "");
}

// No call to the automatic shield FFI before approval: once the recipient
// has a recovery binding, stock Core dispatches to the public signing dry
// run. Price the two pinned native wire layouts from verified public reads.
std::optional<field::FeeReview> FieldWalletModule::foreignPrivatePublicFee(
    const field::TransactionRequest& request)
{
    const auto zone=providerGrantZone(),scope=activeWalletScope();
    if(zone.empty()||scope.empty()||scope!=request.wallet_storage_path||
       request.kind!=field::TransactionRequestKind::PublicToForeignPrivateNativeTransfer||
       !field::isValidWalletForeignPrivateRequest(request)||!wallet_open_||sync_incomplete_||
       !walletRuntime().lez_core.hasWalletLock())return std::nullopt;
    const auto recipient=field::foreignPrivateRecipientIdHex(request.destination_account_id,
        request.destination_viewing_key_hex);
    if(!recipient||*recipient==request.account_id)return std::nullopt;
    const auto address=field::detail::base58AccountId(*recipient);
    if(!address)return std::nullopt;
    logos::CallError endpoint_error,fee_error,sender_error;
    const auto endpoint=walletRuntime().lez_core.get_sequencer_addr(&endpoint_error);
    const auto fees=walletRuntime().lez_core.get_fee_state(&fee_error);
    const auto sender=walletRuntime().lez_core.get_account_public(request.account_id,&sender_error);
    if(!endpoint_error.ok()||!fee_error.ok()||!sender_error.ok())return std::nullopt;
    const auto state=nlohmann::json::parse(fees,nullptr,false);
    if(!state.is_object()||!state.contains("height")||!state["height"].is_string())return std::nullopt;
    std::optional<bool> bound;
#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
    if(devnetPreflight(walletRuntime(),current_config_path_,current_storage_path_,true))return std::nullopt;
    const auto pin=field::devnetPinFrom(std::getenv(field::kDevnetSequencerEnv),
        std::getenv(field::kDevnetChannelEnv),std::getenv(field::kDevnetGenesisEnv));
    if(!pin||pin->zone_id!=zone)return std::nullopt;
    const auto port=field::loopbackPort(pin->sequencer);
    if(!port)return std::nullopt;
    const auto rpc=field::loopbackRpc(*port);
    const auto lookup=rpc("getRecoveryBinding",nlohmann::json::array({*address}));
    if(!lookup)return std::nullopt;
    bound=!lookup->is_null();
#elif defined(FIELD_GENERIC_PACKAGED_QUOTE)
    const auto pin=field::activityRuntimePin(zone,endpoint);
    const auto helper=field::generic_approval::packagedFieldHelper("field-read-receipt");
    if(!pin||!helper)return std::nullopt;
    constexpr auto format="field-sequencer-binding/1";
    const auto reply=field::generic_approval::runTrustedQuoteHelper(*helper,"",{
        {"format",format},{"endpoint",std::string(pin->sequencer)},{"zone",zone},{"account",*address}},format);
    if(!reply||!reply->contains("zone")||!reply->contains("endpoint")||
       !reply->contains("account")||!reply->contains("height")||(*reply)["zone"]!=zone||
       (*reply)["endpoint"]!=std::string(pin->sequencer)||
       (*reply)["account"]!=*address||
       (*reply)["height"]!=state["height"]||
       !reply->contains("bound")||!(*reply)["bound"].is_boolean())return std::nullopt;
    bound=(*reply)["bound"].get<bool>();
#endif
    if(!bound.has_value())return std::nullopt;
    logos::CallError final_fee_error,final_endpoint_error,final_sender_error;
    const auto final_fees=walletRuntime().lez_core.get_fee_state(&final_fee_error);
    const auto final_endpoint=walletRuntime().lez_core.get_sequencer_addr(&final_endpoint_error);
    const auto final_sender=walletRuntime().lez_core.get_account_public(request.account_id,&final_sender_error);
    if(!final_fee_error.ok()||!final_endpoint_error.ok()||!final_sender_error.ok()||
       final_fees!=fees||final_sender!=sender||final_endpoint!=endpoint||
       providerGrantZone()!=zone||activeWalletScope()!=scope||!wallet_open_||sync_incomplete_||
       !walletRuntime().lez_core.hasWalletLock())return std::nullopt;
    return field::foreignPrivatePublicFundingQuote(sender,request.account_id,fees,*bound);
}

std::string FieldWalletModule::wallet_review_transfer_with_buffer(
    uint64_t request_id, uint64_t buffer_percent, const std::string& exact_maximum)
{
    if (auto refused = refuseIfNotOperational("wallet_review_transfer_with_buffer"))
        return *refused;

#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD) && !defined(FIELD_WALLET_LOCAL_DEVNET_ALL_ROUTES)
    // Local devnet: one provisioned fixture wallet, Public Send only.
    return devnetRouteDisabled("review_transfer");
#endif
    if (sync_incomplete_)
        return syncIncompleteRefusal("wallet_review_transfer");

    nlohmann::json out;
    out["requestId"] = request_id;

    const logos::LogosCaller caller = logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "permission_denied";
        return diagnosticDump("review_transfer", out);
    }

    // Authorized callers only: no wallet, zone or fee review change while
    // an execution or another review holds the exclusive slot.
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("review_transfer");

    const std::string wallet_scope = activeWalletScope();

    if (!transaction_state_.ready() || wallet_scope.empty()) {
        out["ok"] = false;
        out["code"] = "wallet_not_ready";
        return diagnosticDump("review_transfer", out);
    }

    const auto request = transaction_state_.find(request_id);

    if (!request.has_value() ||
        !field::isWalletRequestForStorage(*request, wallet_scope)) {
        out["ok"] = false;
        out["code"] = "request_not_found";
        return diagnosticDump("review_transfer", out);
    }

    if (request->status != field::TransactionRequestStatus::Pending) {
        out["ok"] = false;
        out["code"] = "request_not_pending";
        return diagnosticDump("review_transfer", out);
    }

    if (transaction_state_.isQuarantined(request_id)) {
        out["ok"] = false;
        out["code"] = "request_quarantined";
        return diagnosticDump("review_transfer", out);
    }

    if (const auto equivalent =
            transaction_state_.equivalentUnresolvedTransfer(request_id, true)) {
        out["ok"] = false;
        out["code"] = "equivalent_transfer_unresolved";
        out["equivalentRequestId"] = *equivalent;
        return diagnosticDump("review_transfer", out);
    }

    // A Public Send is never dry run before approval: official Core's public
    // dry run signs the transaction. It is reviewed only through
    // wallet_review_transfer_unsigned.
    if (request->kind == field::TransactionRequestKind::PublicNativeTransfer) {
        out["ok"] = false;
        out["code"] = "public_review_requires_user_maximum";
        return diagnosticDump("review_transfer", out);
    }

    // Previews are wallet-owned shielding, whose fee is public, paid by the
    // sender and carries no tip, and the wallet-owned private-source routes
    // (owned private transfer, deshielding), whose fee is private, paid by
    // the sender inside the proof, with no tip and no refund target. Their
    // dry runs are unproven and unsigned (LEZ 3478211 lez/wallet/src/lib.rs
    // returns the DryRunReport before WitnessSet::sign).
    const bool shielding = field::isWalletShieldingRoute(*request);
    const bool foreign_shielding =
        request->kind == field::TransactionRequestKind::PublicToForeignPrivateNativeTransfer;
    const bool deshielding = field::isWalletDeshieldingRoute(*request);
    const bool private_transfer =
        field::isValidWalletPrivateSourceRequest(*request);

    if ((!shielding && !private_transfer) ||
        (shielding && request->account_kind != field::AccountKind::Public) ||
        (private_transfer && request->account_kind != field::AccountKind::Private) ||
        (private_transfer && !field::supportedExecutionRoute(request->kind))) {
        out["ok"] = false;
        out["code"] = "fee_preview_route_unsupported";
        return diagnosticDump("review_transfer", out);
    }

    if ((!exact_maximum.empty() && (!shielding || !field::isUserMaximumFee(exact_maximum))) ||
        (shielding && buffer_percent > std::numeric_limits<unsigned>::max())) {
        out["ok"] = false;
        out["code"] = "fee_buffer_invalid";
        return diagnosticDump("review_transfer", out);
    }

    logos::CallError ready_error;

    if (!lezDependencyReady(walletRuntime(), ready_error)) {
        out["ok"] = false;
        out["code"] = "dependency_not_ready";
        return diagnosticDump("review_transfer", out);
    }

    if (shielding) {
        // LEZ Core's native inventory decides both account kinds, never a
        // UI-supplied value.
        const auto account_read = account_persistence_.read();
        if (!account_read.verified)
            return accountPersistenceRefusal("review_transfer", account_read.status);

        logos::CallError inventory_error;
        const auto accounts =
            loadOwnedAccounts(walletRuntime(), inventory_error, keycard_account_id_);

        const auto source = accounts
            ? field::findOwnedAccount(*accounts, request->account_id)
            : std::nullopt;
        const auto destination = accounts
            ? field::findOwnedAccount(*accounts, request->destination_account_id)
            : std::nullopt;

        // Owned shielding: an owned private recipient. Foreign shielding: the
        // recipient is named by keys and is no account of this wallet.
        const bool recipient_ok = foreign_shielding
            ? !destination
            : destination && destination->account_kind == field::AccountKind::Private;
        if (!inventory_error.ok() || !source || !recipient_ok ||
            source->account_kind != field::AccountKind::Public ||
            request->account_id == keycard_account_id_ ||
            !wallet_open_ || sync_incomplete_ ||
            activeWalletScope() != wallet_scope) {
            out["ok"] = false;
            out["code"] = "shielding_accounts_unverified";
            return diagnosticDump("review_transfer", out);
        }
    }

    if (private_transfer && !privateTransferStateCurrent(*request)) {
        out["ok"] = false;
        out["code"] = "private_accounts_unverified";
        return diagnosticDump("review_transfer", out);
    }
    if (private_transfer && !privateStateSynced()) {
        out["ok"] = false;
        out["code"] = "private_sync_stale";
        return diagnosticDump("review_transfer", out);
    }
    if (deshielding && !deshieldingRecipientAdmitted(*request)) {
        out["ok"] = false;
        out["code"] = "recipient_not_admitted";
        return diagnosticDump("review_transfer", out);
    }

    // Durable safety barrier before the simulation: a dry run must never
    // broadcast, but if one did, or the call is interrupted, the request is
    // already journaled as Executing and is recovered as Indeterminate; it
    // is never executed afterwards. A failed save sends nothing.
    if (!transaction_state_.beginExecution(request_id, true)) {
        out["ok"] = false;
        const auto equivalent = transaction_state_.equivalentUnresolvedTransfer(request_id, true);
        out["code"] = transaction_state_.isQuarantined(request_id) ||
                transaction_state_.executionUnsafe()
            ? "request_quarantined"
            : equivalent.has_value() ? "equivalent_transfer_unresolved"
            : "persistence_failed";
        if (equivalent.has_value())
            out["equivalentRequestId"] = *equivalent;
        return diagnosticDump("review_transfer", out);
    }

    // Dry run with an explicit zero tip; gas limit and maximum fee are
    // measured, then pinned from this review at execution.
    logos::CallError error;
    auto preview_params = field::publicPreviewFeeParamsJson();
    if (shielding) {
        // The public sender pays the fee.
        auto params = nlohmann::json::parse(preview_params);
        params["payer"] = request->account_id;
        params["payer_is_public"] = true;
        preview_params = params.dump();
    }
    if (private_transfer) {
        // The sender pays inside the proof; no refund target, so any
        // surplus returns to it privately.
        auto params = nlohmann::json::parse(preview_params);
        params["payer"] = request->account_id;
        params["payer_is_public"] = false;
        preview_params = params.dump();
    }

    std::string lez_result;
    field::RefreshClassification preview;
    if(foreign_shielding) {
        const auto quote=foreignPrivatePublicFee(*request);
        preview=quote ? field::RefreshClassification{field::RefreshOutcome::Proceed,"",quote,{}}
            : field::RefreshClassification{field::RefreshOutcome::NotSent,"private_payment_fee_quote_unavailable",std::nullopt,{}};
    } else {
        lez_result = simulateLezTransfer(walletRuntime(), *request, preview_params, error);
        preview = field::classifyPreviewOutcome(error.ok(), lez_result);
    }

    if (preview.outcome == field::RefreshOutcome::Indeterminate) {
        // Transport failure, malformed reply, no proof of a dry run, or a
        // transaction hash: possibly broadcast. The full reply (with any
        // hash) is journaled; if that fails, the durable Executing record
        // and the quarantine sidecar keep it blocked.
        if (!transaction_state_.markIndeterminate(request_id, lez_result,
                preview.code == "fee_review_unverified") &&
            !transaction_state_.quarantine(request_id, lez_result))
            out["quarantine"] = "not_durable";
        out["ok"] = false;
        out["code"] = preview.code;
        out["status"] = "indeterminate";
        return diagnosticDump("review_transfer", out);
    }

    // A proven dry run: nothing was sent. Persist the review only if it is
    // a public, zero-tip fee paid by the sender with a valid height and a
    // consistent reserve; otherwise just return to Pending.
    const char* invalid = preview.outcome == field::RefreshOutcome::NotSent
        ? nullptr
        : field::previewFeeSafetyError(*request, *preview.review);

    if (preview.outcome == field::RefreshOutcome::NotSent || invalid) {
        const bool restored = transaction_state_.abortUnsentExecution(request_id);
        out["ok"] = false;
        out["code"] = !restored ? std::string("persistence_failed")
            : invalid ? std::string(invalid) : preview.code;
        if (!restored)
            out["status"] = "indeterminate";
        return diagnosticDump("review_transfer", out);
    }

    auto adjusted = shielding
        ? field::shieldingReviewWithBuffer(*preview.review, static_cast<unsigned>(buffer_percent))
        : preview.review;
    if (!adjusted) {
        const bool restored = transaction_state_.abortUnsentExecution(request_id);
        out["ok"] = false;
        out["code"] = restored ? "fee_buffer_invalid" : "persistence_failed";
        if (!restored)
            out["status"] = "indeterminate";
        return diagnosticDump("review_transfer", out);
    }
    if (shielding) {
        if (!exact_maximum.empty())
            adjusted->fee.max_fee = exact_maximum;
        logos::CallError balance_error;
        const auto sender_balance = walletRuntime().lez_core.get_balance(
            request->account_id, true, &balance_error);
        const auto policy = field::executionFeeSafetyPolicy(request->kind);
        const char* reason = balance_error.ok()
            ? field::publicFeeSafetyError(*request, *adjusted, *adjusted, sender_balance, policy)
            : "balance_unavailable";
        if (reason) {
            const bool restored = transaction_state_.abortUnsentExecution(request_id);
            out["ok"] = false;
            out["code"] = restored ? reason : "persistence_failed";
            if (!restored)
                out["status"] = "indeterminate";
            return diagnosticDump("review_transfer", out);
        }
    }
    if (!transaction_state_.completeUnsentPreview(request_id, wallet_scope, *adjusted)) {
        // Still Executing in memory and on disk: blocked, and recovered as
        // Indeterminate after a restart. Try to return it to Pending.
        const bool restored = transaction_state_.abortUnsentExecution(request_id);
        out["ok"] = false;
        out["code"] = restored ? "fee_review_not_saved" : "persistence_failed";
        if (!restored)
            out["status"] = "indeterminate";
        return diagnosticDump("review_transfer", out);
    }

    const field::FeeReview& review = *adjusted;
    nlohmann::json shown = {
        {"kind", review.fee.kind == field::FeeKind::Public ? "public" : "private"},
        {"maxCharge", field::maxCharge(review)},
        {"tip", review.fee.tip},
        {"payer", review.fee.payer},
        {"feeAtHead", review.report.fee_at_head},
        // A repeat foreign credit with an existing binding has no proof.
        {"estimatedGas", field::estimatedGas(review.report.cycles, review.report.wire_bytes,
            !foreign_shielding || review.fee.gas_limit != "0")},
        {"height", review.report.fee_state_height},
    };
    if (shielding) {
        shown["reserveAtHead"] = review.report.reserve_at_head;
        shown["bufferPercent"] = std::to_string(buffer_percent);
        shown["gasLimit"] = review.fee.gas_limit;
        const auto next = field::shieldingNextReserveCeiling(review);
        if (next)
            shown["nextReserveCeiling"] = *next;
        shown["nextReserveCeilingUnavailable"] = !next;
    }
    // A public max_fee is an enforceable cap. A private fee's reserve is not:
    // the submission re-prices it and refunds the surplus privately, so it is
    // shown as the reviewed reserve, never as a maximum.
    shown["chargeIsMaximum"] = review.fee.kind == field::FeeKind::Public;
    if (review.fee.kind == field::FeeKind::Private)
        shown["reserve"] = review.fee.reserve;

    // Disclosed before confirmation: an identical earlier transfer is
    // submitted or has an unknown outcome, so this is a new payment and
    // both may settle.
    shown["equivalentUnresolved"] =
        transaction_state_.equivalentUnresolvedTransfer(request_id).has_value();

    out["ok"] = true;
    out["feeReview"] = shown;
    return diagnosticDump("review_transfer", out);
}

std::optional<field::AdmittedPublicFeeQuote> FieldWalletModule::admittedPublicSendFee(
    const field::TransactionRequest& request, const std::string& fee_state)
{
    const auto zone = verified_zone_id_;
    const auto scope = activeWalletScope();
    if (zone.empty() || scope.empty() || scope != request.wallet_storage_path ||
        request.account_id == request.destination_account_id)
        return std::nullopt;
    logos::CallError sender_error, recipient_error;
    const auto sender = walletRuntime().lez_core.get_account_public(request.account_id, &sender_error);
    const auto recipient = walletRuntime().lez_core.get_account_public(
        request.destination_account_id, &recipient_error);
    if (!sender_error.ok() || !recipient_error.ok() ||
        zone != verified_zone_id_ || scope != activeWalletScope())
        return std::nullopt;
    return field::admittedPublicFeeQuote(sender, recipient, fee_state);
}

std::string FieldWalletModule::wallet_review_transfer_unsigned(
    uint64_t request_id,
    const std::string& max_fee)
{
    if (auto refused = refuseIfNotOperational("wallet_review_transfer_unsigned"))
        return *refused;
    if (sync_incomplete_)
        return syncIncompleteRefusal("wallet_review_transfer_unsigned");

    nlohmann::json out;
    out["requestId"] = request_id;

    if (!field::isTrustedApprovalCaller(logos::currentCaller())) {
        out["ok"] = false;
        out["code"] = "permission_denied";
        return diagnosticDump("review_transfer_unsigned", out);
    }

    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("review_transfer_unsigned");

    const std::string wallet_scope = activeWalletScope();
    if (!transaction_state_.ready() || wallet_scope.empty()) {
        out["ok"] = false;
        out["code"] = "wallet_not_ready";
        return diagnosticDump("review_transfer_unsigned", out);
    }

    const auto request = transaction_state_.find(request_id);
    if (!request.has_value() ||
        !field::isWalletRequestForStorage(*request, wallet_scope)) {
        out["ok"] = false;
        out["code"] = "request_not_found";
        return diagnosticDump("review_transfer_unsigned", out);
    }
    if (request->status != field::TransactionRequestStatus::Pending) {
        out["ok"] = false;
        out["code"] = "request_not_pending";
        return diagnosticDump("review_transfer_unsigned", out);
    }
    if (transaction_state_.isQuarantined(request_id)) {
        out["ok"] = false;
        out["code"] = "request_quarantined";
        return diagnosticDump("review_transfer_unsigned", out);
    }
    if (const auto equivalent =
            transaction_state_.equivalentUnresolvedTransfer(request_id, true)) {
        out["ok"] = false;
        out["code"] = "equivalent_transfer_unresolved";
        out["equivalentRequestId"] = *equivalent;
        return diagnosticDump("review_transfer_unsigned", out);
    }
    if (request->kind != field::TransactionRequestKind::PublicNativeTransfer ||
        request->account_kind != field::AccountKind::Public ||
        !field::isValidWalletExecutionRequest(*request)) {
        out["ok"] = false;
        out["code"] = "fee_route_unsupported";
        return diagnosticDump("review_transfer_unsigned", out);
    }
    const bool with_buffer = max_fee.rfind("buffer:", 0) == 0;
    const std::string buffer = with_buffer ? max_fee.substr(7) : std::string();
    if (with_buffer ? (!field::isU64Decimal(buffer) ||
                   std::stoull(buffer) > std::numeric_limits<unsigned>::max())
                : !field::isUserMaximumFee(max_fee)) {
        out["ok"] = false;
        out["code"] = "fee_maximum_invalid";
        return diagnosticDump("review_transfer_unsigned", out);
    }

    logos::CallError ready_error;
    if (!lezDependencyReady(walletRuntime(), ready_error)) {
        out["ok"] = false;
        out["code"] = "dependency_not_ready";
        return diagnosticDump("review_transfer_unsigned", out);
    }

    // Unsigned reads only: the fee-state height and the sender's balance.
    // No transfer call, no dry run, nothing signed.
    logos::CallError fee_state_error;
    const std::string fee_state = walletRuntime().lez_core.get_fee_state(&fee_state_error);
    const auto fee_state_json = nlohmann::json::parse(fee_state, nullptr, false);
    const auto height = fee_state_json.is_object() ? fee_state_json.find("height")
                                                    : fee_state_json.end();
    if (!fee_state_error.ok() || !fee_state_json.is_object() ||
        height == fee_state_json.end() || !height->is_string() ||
        !field::isU64Decimal(height->get<std::string>())) {
        out["ok"] = false;
        out["code"] = "fee_state_unavailable";
        return diagnosticDump("review_transfer_unsigned", out);
    }

    const auto payer = field::detail::base58AccountId(request->account_id);
    field::UserMaximumReview review;
    review.payer = payer.value_or("");
    review.max_fee = max_fee;
    review.fee_state_height = height->get<std::string>();
    std::optional<field::AdmittedPublicFeeQuote> quote;
    {
        quote = admittedPublicSendFee(*request, fee_state);
        const auto cap = !quote ? std::nullopt : with_buffer
            ? field::bufferedNativeFeeMaximum(quote->reserve, static_cast<unsigned>(std::stoull(buffer)))
            : field::detail::parseU128Decimal(max_fee);
        if (!cap || *cap == 0) {
            out["ok"] = false;
            out["code"] = "public_fee_quote_unavailable";
            return diagnosticDump("review_transfer_unsigned", out);
        }
        if (*cap < *field::detail::parseU128Decimal(quote->reserve)) {
            out["ok"] = false;
            out["code"] = "fee_exceeds_review";
            return diagnosticDump("review_transfer_unsigned", out);
        }
        review.max_fee = field::nativeFeeDecimal(*cap);
        review.quote_nonce = quote->nonce;
        review.quote_zone = verified_zone_id_;
    }

    logos::CallError balance_error;
    const std::string sender_balance =
        walletRuntime().lez_core.get_balance(request->account_id, true, &balance_error);
    if (const char* invalid = !balance_error.ok() || sender_balance.empty()
            ? "balance_unavailable"
            : field::userMaximumReviewError(*request, review, sender_balance)) {
        out["ok"] = false;
        out["code"] = invalid;
        return diagnosticDump("review_transfer_unsigned", out);
    }

    if (!transaction_state_.attachUserMaximumReview(request_id, wallet_scope, review)) {
        out["ok"] = false;
        out["code"] = "fee_review_not_saved";
        return diagnosticDump("review_transfer_unsigned", out);
    }

    out["ok"] = true;
    out["feeReview"] = {
        {"kind", "public"},
        {"maxCharge", review.max_fee},
        {"tip", "0"},
        {"payer", review.payer},
        {"limitChosenBy", "user"},
        {"estimateUnavailable", field::kNetworkFeeEstimateUnavailable},
        {"height", review.fee_state_height},
        {"equivalentUnresolved",
         transaction_state_.equivalentUnresolvedTransfer(request_id).has_value()},
    };
    if (quote) {
        out["feeReview"]["limitChosenBy"] = with_buffer ? "network_buffer" : "network_exact";
        out["feeReview"]["estimateUnavailable"] = false;
        out["feeReview"]["bufferPercent"] = buffer;
        out["feeReview"]["reserveAtHead"] = quote->reserve;
        out["feeReview"]["feeAtHead"] = quote->reserve;
        out["feeReview"]["nextReserveCeiling"] = quote->nextCeiling;
        // Admitted native public sends have no program cycles (official_lez_session.h).
        out["feeReview"]["estimatedGas"] = field::estimatedGas("0", quote->storageGas, false);
        out["feeReview"]["quoteNonce"] = quote->nonce;
        out["feeReview"]["quoteZone"] = review.quote_zone;
    }
    return diagnosticDump("review_transfer_unsigned", out);
}

std::string FieldWalletModule::wallet_zone_binding_preview()
{
    if (auto refused = refuseIfNotOperational("wallet_zone_binding_preview"))
        return *refused;

    nlohmann::json out;

    if (!field::isTrustedApprovalCaller(logos::currentCaller())) {
        out["ok"] = false;
        out["code"] = "permission_denied";
        return diagnosticDump("zone_binding_preview", out);
    }

    if (!wallet_open_ || current_config_path_.empty()) {
        out["ok"] = false;
        out["code"] = "wallet_not_ready";
        return diagnosticDump("zone_binding_preview", out);
    }

    const auto config = field::readWalletConfig(current_config_path_);
#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
    // Local devnet: only the operator's expected loopback chain, and only
    // once Field has verified it (refreshZoneBinding); never a shipped pin.
    const auto devnet_pin = field::devnetPinFrom(std::getenv(field::kDevnetSequencerEnv),
                                                 std::getenv(field::kDevnetChannelEnv),
                                                 std::getenv(field::kDevnetGenesisEnv));
    const field::ZonePinLookup lookup =
        [&](std::string_view sequencer) -> std::optional<field::ZonePin> {
            if (devnet_pin && sequencer == devnet_pin->sequencer &&
                verified_zone_id_ == devnet_pin->zone_id)
                return devnet_pin->view();
            return std::nullopt;
        };
    const field::ZoneBindingPlan plan = config.has_value()
        ? field::planZoneBinding(*config, lookup)
        : field::ZoneBindingPlan{"wallet_config_unreadable", std::nullopt, {}};
#else
    const field::ZoneBindingPlan plan = config.has_value()
        ? field::planZoneBinding(*config, field::shippedZonePins())
        : field::ZoneBindingPlan{"wallet_config_unreadable", std::nullopt, {}};
#endif

    out = field::zoneBindingPreviewJson(plan);
    out["ok"] = true;
    out["pendingReopen"] = zone_bound_pending_reopen_;
    return diagnosticDump("zone_binding_preview", out);
}

std::string FieldWalletModule::wallet_bind_zone(
    const std::string& confirmed_zone_id)
{
    if (auto refused = refuseIfNotOperational("wallet_bind_zone"))
        return *refused;

#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
    // Local devnet: one provisioned fixture wallet, Public Send only.
    return devnetRouteDisabled("bind_zone");
#endif

    nlohmann::json out;

    if (!field::isTrustedApprovalCaller(logos::currentCaller())) {
        out["ok"] = false;
        out["code"] = "permission_denied";
        return diagnosticDump("bind_zone", out);
    }

    // Authorized callers only: no wallet, zone or fee review change while
    // an execution or another review holds the exclusive slot.
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("bind_zone");

    invalidateConnectionSession();

    if (!wallet_open_ || current_config_path_.empty()) {
        out["ok"] = false;
        out["code"] = "wallet_not_ready";
        return diagnosticDump("bind_zone", out);
    }

    // Same path rules as every other lifecycle write.
    const field::WalletLifecycleDecision lifecycle =
        field::evaluateWalletLifecyclePaths(
            wallet_lifecycle_verified_,
            disposableRootRequested(),
            configuredDisposableRoot(),
            {current_config_path_});

    if (!lifecycle.allowed) {
        out["ok"] = false;
        out["code"] = lifecycle.code;
        return diagnosticDump("bind_zone", out);
    }

    logos::CallError path_error;
    const auto defaults = defaultWalletPaths(walletRuntime(), path_error);
    const auto anchored = anchoredWalletPath(
        current_config_path_, path_error.ok() ? defaults : std::nullopt);
    if (!anchored.has_value()) {
        out["ok"] = false;
        out["code"] = "config_write_failed";
        return diagnosticDump("bind_zone", out);
    }

    const std::string code = field::bindWalletConfigZone(
        anchored->anchor, anchored->target, confirmed_zone_id, field::shippedZonePins());

    if (code != "zone_bound") {
        out["ok"] = false;
        out["code"] = code;
        return diagnosticDump("bind_zone", out);
    }

    // lez_core loaded its zone at open; report nothing as verified until the
    // wallet is reopened and refreshZoneBinding() re-evaluates the config.
    verified_zone_id_.clear();
    zone_binding_code_ = "zone_bound_reopen_required";
    zone_bound_pending_reopen_ = true;

    out["ok"] = true;
    out["code"] = code;
    out["reopenRequired"] = true;
    return diagnosticDump("bind_zone", out);
}

// Network activity (T32): read-only, wallet- and zone-scoped evidence of
// public native transfers observed on the sequencer. Never submits, retries,
// approves or changes a local request; it only reads and journals evidence.
std::string FieldWalletModule::wallet_sync_activity(
    const std::string& first_block)
{
    if (auto refused = refuseIfNotOperational("wallet_sync_activity"))
        return *refused;

    return wallet_sync_activity_batch(first_block, "1");
}

std::string FieldWalletModule::wallet_sync_activity_batch(
    const std::string& first_block,
    const std::string& max_blocks)
{
    if (auto refused = refuseIfNotOperational("wallet_sync_activity_batch"))
        return *refused;

    return syncActivityImpl(first_block, max_blocks, false);
}

std::string FieldWalletModule::wallet_rescan_activity_batch(
    const std::string& first_block,
    const std::string& max_blocks)
{
    if (auto refused = refuseIfNotOperational("wallet_rescan_activity_batch"))
        return *refused;

    return syncActivityImpl(first_block, max_blocks, true);
}

std::string FieldWalletModule::syncActivityImpl(
    const std::string& first_block,
    const std::string& max_blocks,
    bool rescan)
{
    if (auto refused = refuseIfNotOperational("syncActivityImpl"))
        return *refused;

    const auto fail = [&](const char* code) {
        return diagnosticDump("sync_activity",
            nlohmann::json{{"ok", false}, {"code", code}});
    };

    if (!field::isTrustedApprovalCaller(logos::currentCaller()))
        return fail("permission_denied");

    field::ExclusiveOperation exclusive(transaction_state_);

    if (!exclusive.acquired())
        return operationInProgressRefusal("sync_activity");

    const field::ActivityScope scope{
        activeWalletScope(), verified_zone_id_
    };

    const auto first = field::activityParseU64(first_block);
    const auto limit = field::activityScanBatchLimit(max_blocks);

    if (!limit)
        return fail("activity_batch_limit_invalid");

    if (!first || *first == 0)
        return fail("activity_start_invalid");

    if (!wallet_open_ || !walletRuntime().lez_core.hasWalletLock() ||
        sync_incomplete_ || zone_bound_pending_reopen_ ||
        !field::activityValidScope(scope) ||
        !field::activityCanonicalId(scope.zone))
        return fail("wallet_not_ready");

    const auto keycard = keycard_account_id_;
    const auto config = current_config_path_;

    const auto same_context = [&]() {
        return wallet_open_ && walletRuntime().lez_core.hasWalletLock() &&
            !sync_incomplete_ && !zone_bound_pending_reopen_ &&
            activeWalletScope() == scope.wallet &&
            verified_zone_id_ == scope.zone &&
            keycard_account_id_ == keycard &&
            current_config_path_ == config;
    };

    logos::CallError capability_error;

    if (!field::activityDiscoveryAvailable(
            walletRuntime().lez_core, capability_error))
        return fail("activity_discovery_unavailable");

    logos::CallError ready_error;

    if (!lezDependencyReady(walletRuntime(), ready_error))
        return fail("dependency_not_ready");

    logos::CallError endpoint_error;

    const auto sequencer =
        walletRuntime().lez_core.get_sequencer_addr(&endpoint_error);

    const auto pin =
        field::activityRuntimePin(scope.zone, sequencer);

    if (!endpoint_error.ok() || !pin || !same_context())
        return fail("activity_endpoint_unverified");

    logos::CallError account_error;

    const auto accounts =
        loadOwnedAccounts(walletRuntime(), account_error, keycard);

    if (!accounts || !same_context())
        return fail("activity_accounts_unavailable");

    const auto inventory = field::activityPublicAccountIds(*accounts);

    if (!inventory || inventory->empty())
        return fail("activity_public_accounts_unavailable");

    const auto directory = field::activityRuntimeDirectory(scope);

    if (!directory)
        return fail("activity_storage_unavailable");

    auto previous =
        field::loadActivitySnapshot(*directory, scope);

    if (previous.status != field::ActivityLoadStatus::Missing &&
        previous.status != field::ActivityLoadStatus::Ready)
        return fail("activity_storage_unavailable");

    const auto query = [&](field::ActivityRemoteMethod method,
                           const std::string& id = {}) {
        logos::CallError error;

        const auto raw = field::activityRemoteRead(
            walletRuntime().lez_core, error, method, id);

        if (!error.ok() || !same_context())
            return std::optional<nlohmann::json>{};

        return field::parseActivityRemoteJson(raw);
    };

    const auto head_response =
        query(field::ActivityRemoteMethod::Head);

    if (!head_response)
        return fail("activity_head_unavailable");

    const auto head =
        field::activityRemoteHeader(scope, *head_response, true);

    if (!head)
        return fail("activity_head_unavailable");

    // Endpoint identity comes from the locally selected Core session.
    // The reviewed runtime URL is checked independently; this identity
    // is used only for consistency across the scan's responses.
    const auto endpoint = head->endpoint_id;


    std::string snapshot_name = field::kActivitySnapshotFile;
    std::string archive_name;
    std::string baseline_bytes;
    std::string target_hash;
    std::optional<field::ActivityRescanPlan> rescan_plan;
    bool rescan_promoted = false;

    std::uint64_t scan_head = head->block_id;

    if (rescan) {
        if (previous.status != field::ActivityLoadStatus::Ready ||
            !previous.cursor ||
            previous.cursor->first_block != *first)
            return fail("activity_rescan_baseline_required");

        rescan_plan = field::makeActivityRescanPlan(
            *previous.cursor, endpoint, *inventory, head->block_id);

        if (!rescan_plan)
            return fail("activity_rescan_unavailable");

        scan_head = rescan_plan->target_block;

        const auto target_response = query(
            field::ActivityRemoteMethod::Header,
            std::to_string(scan_head));

        if (!target_response)
            return fail("activity_rescan_target_unavailable");

        const auto target = field::activityRemoteHeader(
            scope, *target_response, false, endpoint);

        if (!target || target->block_id != scan_head ||
            (scan_head == head->block_id &&
             target->hash != head->hash))
            return fail("activity_chain_discontinuity");

        target_hash = target->hash;
        baseline_bytes = previous.original_bytes;

        const auto baseline_id =
            field::sha256Hex(baseline_bytes);

        archive_name =
            "activity-rescan-archive-" + baseline_id + ".json";

        const auto candidate_id = field::sha256Hex(
            nlohmann::json::array({
                baseline_id,
                endpoint,
                *inventory,
                scan_head,
                target_hash
            }).dump());

        snapshot_name =
            "activity-rescan-candidate-" +
            candidate_id + ".json";

        previous = field::loadActivitySnapshot(
            *directory, scope, snapshot_name);

        if ((previous.status != field::ActivityLoadStatus::Missing &&
             previous.status != field::ActivityLoadStatus::Ready) ||
            (previous.status == field::ActivityLoadStatus::Ready &&
             !previous.cursor))
            return fail("activity_rescan_candidate_unavailable");
    }

    const auto promote = [&]() -> const char* {
        if (!rescan_plan)
            return nullptr;

        const auto fresh = query(
            field::ActivityRemoteMethod::Header,
            std::to_string(scan_head));

        if (!fresh)
            return "activity_rescan_target_unavailable";

        const auto target = field::activityRemoteHeader(
            scope, *fresh, false, endpoint);

        if (!target || target->block_id != scan_head ||
            target->hash != target_hash)
            return "activity_chain_discontinuity";

        logos::CallError account_error;
        const auto final_accounts =
            loadOwnedAccounts(walletRuntime(), account_error, keycard);

        if (!final_accounts ||
            field::activityPublicAccountIds(*final_accounts) !=
                inventory ||
            !same_context())
            return "activity_context_changed";

        logos::CallError endpoint_error;

        const auto final_sequencer =
            walletRuntime().lez_core.get_sequencer_addr(&endpoint_error);

        if (!endpoint_error.ok() ||
            final_sequencer != sequencer ||
            !same_context())
            return "activity_context_changed";

        const auto saved = field::promoteActivityRescan(
            *directory, scope, *rescan_plan,
            baseline_bytes, snapshot_name, archive_name,
            target_hash, head->block_id);

        if (saved != field::ActivitySaveStatus::Saved)
            return "activity_rescan_promotion_unverified";

        rescan_promoted = true;
        return nullptr;
    };

    std::uint64_t blocks_scanned = 0;
    std::size_t total_discovered = 0;

    const auto started = std::chrono::steady_clock::now();

    const auto report = [&](const char* status,
                            std::uint64_t through,
                            std::size_t discovered,
                            std::uint64_t unsupported) {
        return diagnosticDump("sync_activity", nlohmann::json{
            {"ok", true},
            {"status", status},
            {"firstBlock", first_block},
            {"scannedThrough", std::to_string(through)},
            {"observedHead", std::to_string(head->block_id)},
            {"discovered", discovered},
            {"blocksScanned", std::to_string(blocks_scanned)},
            {"rescan", rescan},
            {"rescanPending", rescan && !rescan_promoted},
            {"unsupportedUserTransactions", std::to_string(unsupported)},
            {"scope", "public_native_transfer_intents"},
            {"reportedBy", "sequencer"},
            {"finality", "unproven"},
            {"creditDelivery", "unverified"}
        });
    };

    std::uint64_t next = *first;

    if (rescan && previous.cursor &&
        previous.cursor->last_block == scan_head) {

        if (const auto error = promote())
            return fail(error);

        return report(
            scan_head == head->block_id
                ? "up_to_observed_head" : "partial",
            scan_head, 0,
            previous.cursor->unsupported_user_transactions);
    }

    if (previous.cursor) {
        const auto& cursor = *previous.cursor;

        if (cursor.endpoint_id != endpoint ||
            cursor.public_accounts != *inventory ||
            cursor.first_block != *first ||
            cursor.last_block > scan_head)
            return fail("activity_rescan_required");

        if (cursor.last_block == head->block_id) {
            if (cursor.last_hash != head->hash)
                return fail("activity_chain_discontinuity");

            return report("up_to_observed_head",
                cursor.last_block, 0,
                cursor.unsupported_user_transactions);
        }

        const auto header_response = query(
            field::ActivityRemoteMethod::Header,
            std::to_string(cursor.last_block));

        if (!header_response)
            return fail("activity_previous_block_unavailable");

        const auto header = field::activityRemoteHeader(
            scope, *header_response, false, endpoint);

        if (!header || header->block_id != cursor.last_block ||
            header->hash != cursor.last_hash)
            return fail("activity_chain_discontinuity");

        next = cursor.last_block + 1;
    }

    if (next > scan_head)
        return fail("activity_start_beyond_head");

    while (true) {
        const auto response = query(
            field::ActivityRemoteMethod::Block,
            std::to_string(next));

        if (!response)
            return fail("activity_block_unavailable");

        const auto batch = field::decodeActivityBlock(
            scope, endpoint, next, *accounts, *response);

        if (!batch)
            return fail("activity_block_unavailable");

        if ((next == 1 && batch->block_hash != pin->genesis_hash) ||
            (next == head->block_id &&
             batch->block_hash != head->hash))
            return fail("activity_chain_discontinuity");

        const auto cursor = field::nextActivityScanCursor(
            scope, endpoint, *accounts, *first,
            previous.cursor, *batch);

        if (!cursor)
            return fail("activity_chain_discontinuity");

        // Re-read account inventory and endpoint before persistence.
        logos::CallError final_account_error;

        const auto final_accounts =
            loadOwnedAccounts(walletRuntime(), final_account_error, keycard);

        if (!final_accounts ||
            field::activityPublicAccountIds(*final_accounts) != inventory ||
            !same_context())
            return fail("activity_context_changed");

        logos::CallError final_endpoint_error;

        const auto final_sequencer =
            walletRuntime().lez_core.get_sequencer_addr(&final_endpoint_error);

        if (!final_endpoint_error.ok() ||
            final_sequencer != sequencer ||
            !same_context())
            return fail("activity_context_changed");

        const auto saved = field::appendActivityScanBatch(
            *directory, scope, endpoint, *accounts,
            *first, *batch, snapshot_name);

        switch (saved) {
        case field::ActivitySaveStatus::Saved:
            break;
        case field::ActivitySaveStatus::ScanDiscontinuity:
            return fail("activity_chain_discontinuity");
        case field::ActivitySaveStatus::InvalidInput:
            return fail("activity_snapshot_capacity_or_invalid");
        default:
            return fail("activity_storage_write_unverified");
        }


        ++blocks_scanned;
        total_discovered += batch->transfers.size();
        previous.cursor = *cursor;

        if (rescan && next == scan_head) {
            if (const auto error = promote())
                return fail(error);
        }

        const auto elapsed =
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - started);

        if (!field::activityScanBatchContinue(
                blocks_scanned, *limit, elapsed,
                next, scan_head)) {
            return report(
                next == head->block_id
                    ? "up_to_observed_head" : "partial",
                next, total_discovered,
                cursor->unsupported_user_transactions);
        }

        ++next;
    }
}

std::string FieldWalletModule::wallet_list_activity()
{
    if (auto refused = refuseIfNotOperational("wallet_list_activity"))
        return *refused;

    const auto fail = [&](const char* code) {
        return diagnosticDump("list_activity",
            nlohmann::json{{"ok", false}, {"code", code}});
    };

    if (!field::isTrustedApprovalCaller(logos::currentCaller()))
        return fail("permission_denied");

    field::ExclusiveOperation exclusive(transaction_state_);

    if (!exclusive.acquired())
        return operationInProgressRefusal("list_activity");

    const field::ActivityScope scope{
        activeWalletScope(), verified_zone_id_
    };

    if (!wallet_open_ || !walletRuntime().lez_core.hasWalletLock() ||
        sync_incomplete_ || zone_bound_pending_reopen_ ||
        !field::activityValidScope(scope) ||
        !field::activityCanonicalId(scope.zone))
        return fail("wallet_not_ready");

    const auto keycard = keycard_account_id_;
    const auto config = current_config_path_;

    logos::CallError error;

    const auto accounts =
        loadOwnedAccounts(walletRuntime(), error, keycard);

    if (!accounts || !wallet_open_ || !walletRuntime().lez_core.hasWalletLock() ||
        sync_incomplete_ || zone_bound_pending_reopen_ ||
        activeWalletScope() != scope.wallet ||
        verified_zone_id_ != scope.zone ||
        current_config_path_ != config ||
        keycard_account_id_ != keycard)
        return fail("activity_context_unavailable");

    bool absent = false;

    const auto directory =
        field::activityRuntimeDirectory(scope, false, &absent);

    if (!directory && !absent)
        return fail("activity_storage_unavailable");

    field::ActivityObservations observations;
    std::optional<field::ActivityScanCursor> cursor;

    if (directory) {
        auto loaded = field::loadActivitySnapshot(
            *directory, scope);

        if (loaded.status != field::ActivityLoadStatus::Missing &&
            loaded.status != field::ActivityLoadStatus::Ready)
            return fail("activity_storage_unavailable");

        observations = std::move(loaded.observations);
        cursor = std::move(loaded.cursor);
    }

    auto view = field::activityReadView(
        scope, *accounts, observations, cursor);

    if (!view)
        return fail("activity_projection_invalid");

    logos::CallError capability_error;

    (*view)["discoverySdkAvailable"] =
        field::activityDiscoveryAvailable(
            walletRuntime().lez_core, capability_error);

    // Do not log the wallet's full transaction history.
    return view->dump();
}

// ---- Fungible tokens: read only --------------------------------------------
// Field never journals, signs or submits a token transaction: no token route
// is in the execution allowlist, and these endpoints report preview and
// execution as unsupported. Official LEZ v0.4.1 ships no fungible-token
// program. The published deployment requires an exact artifact match.
// Other deployments require explicit instance trust.

namespace {
std::string lowerHex(std::string value)
{
    for (char& c : value)
        if (c >= 'A' && c <= 'F')
            c = static_cast<char>(c - 'A' + 'a');
    return value;
}
}

nlohmann::json FieldWalletModule::discoverTokenImpl(
    const std::string& account_id, const std::string& definition_id, std::string* verified_elf_hex, bool public_only, field::DisplayProgramEvidenceCache* display_cache, std::string* batch_public_owner)
{
    const auto fail = [](const char* code) {
        return nlohmann::json{{"ok", false}, {"code", code}};
    };
    if (!wallet_open_)
        return fail("wallet_not_open");
    if (!field::isAccountIdHex(account_id))
        return fail("invalid_account_id");
    if (!field::isAccountIdHex(definition_id))
        return fail("invalid_definition_id");
    if (!field::detail::isLowerHexString(verified_zone_id_, 64) || zone_bound_pending_reopen_)
        return fail("token_zone_unverified");
    const auto account_read = account_persistence_.read();
    if (!account_read.verified)
        return fail("account_persistence_unverified");

    const auto lower_id = lowerHex(definition_id);
    const auto lower_account = lowerHex(account_id);
    const auto scope = activeWalletScope();
    const auto zone = verified_zone_id_;
    const auto same_context = [&]() {
        return wallet_open_ && verified_zone_id_ == zone &&
            activeWalletScope() == scope && !zone_bound_pending_reopen_;
    };

    logos::CallError error;
    const auto owned = loadOwnedAccounts(walletRuntime(), error, keycard_account_id_);
    if (!error.ok() || !owned.has_value())
        return fail("lez_error");
    const auto selected = field::findOwnedAccount(*owned, lower_account);
    if (!selected.has_value())
        return fail("account_not_owned");
    // A private account's holding is read from this wallet's own private
    // state, and only while that state is synchronized with the chain
    // (privateStateSynced, read only); a stale state is never shown.
    const bool private_holder = selected->account_kind == field::AccountKind::Private;
    if (public_only && private_holder) return fail("account_not_public");
    if (!private_holder && selected->account_kind != field::AccountKind::Public)
        return fail("account_not_public");
    if(private_holder&&display_cache)display_cache->noteExternalRead();
    if (private_holder && (sync_incomplete_ || !privateStateSynced()))
        return fail("private_sync_stale");
    const auto definition_account = field::findOwnedAccount(*owned, lower_id);
    if (definition_account && definition_account->account_kind != field::AccountKind::Public)
        return fail("account_not_public");
    if (!same_context())
        return fail("wallet_context_changed");

    logos::CallError definition_error;
    const auto sampled_definition=display_cache?display_cache->batchPublic(lower_id):std::nullopt;
    if(display_cache&&!sampled_definition)display_cache->noteExternalRead();
    const auto raw = sampled_definition?*sampled_definition:walletRuntime().lez_core.get_account_public(lower_id, &definition_error);
    if (!same_context())
        return fail("wallet_context_changed");
    if (!definition_error.ok())
        return fail("lez_error");
    if (!field::isLezPublicAccountJson(raw))
        return fail("token_account_malformed");

    const auto definition_state = nlohmann::json::parse(raw);
    std::string program_id;
    std::optional<field::FungibleTokenDefinition> definition;
    for (const auto& actor : definition_state["actor_states"]) {
        const auto candidate = actor["program"].get<std::string>();
        const auto decoded = field::discoverTokenDefinition(raw, candidate);
        if (!decoded)
            continue;
        if (definition)
            return fail("token_actor_ambiguous");
        definition = decoded;
        program_id = candidate;
    }
    if (!definition)
        return fail("token_definition_invalid");
    const auto program_account = field::findOwnedAccount(*owned, program_id);
    if (program_account && program_account->account_kind != field::AccountKind::Public)
        return fail("account_not_public");

    // Reuse only public program/registry evidence within an explicitly
    // checked display snapshot. Definition and holding reads remain fresh.
    const auto read_program=[&](std::string_view address)->std::optional<std::string>{
        if(!same_context())return std::nullopt;
        const auto fetch=[&](const std::string& id)->std::optional<std::string>{
            logos::CallError e;auto raw=walletRuntime().lez_core.get_account_public(id,&e);
            return e.ok()&&same_context()?std::optional<std::string>(raw):std::nullopt;
        };
        auto raw=display_cache?display_cache->read(std::string(address),fetch):fetch(std::string(address));
        return same_context()?raw:std::nullopt;
    };
    const auto program_raw=read_program(program_id);
    if (!same_context())return fail("wallet_context_changed");
    if (!program_raw || !field::hasCompatibleProgramHeader(*program_raw))return fail("token_program_incompatible");
    const auto& program=*program_raw;

    const bool published = zone == field::kTokenDeployment.zone &&
        program_id == field::kTokenDeployment.program;
    bool program_verified = false;
    bool published_immutable = false;
    if (published) {
        program_verified = field::verifyTokenDeployment(zone, program_id, program,
            read_program, same_context, verified_elf_hex, &published_immutable);
        if (!same_context()) return fail("wallet_context_changed");
    } else {
        const auto registry = field::loadTokenProgramRegistry(instancePersistencePath());
        program_verified = registry && field::matchesTrustedTokenProgram(
            *registry, zone, program_id, program);
    }

    bool registered = false;
    bool reviewed_mutable = false;
    if (!published || program_verified) {
        field::TransactionRequest probe;
        probe.program_id=program_id;
        probe.program_zone_id=zone;
        probe.wallet_storage_path=scope;
        const auto trust=field::token_review::tokenTrustFromLookup(zone,program_id,programRegistryLookup(probe,display_cache));
        registered=trust && trust->category==field::token_review::kRegisteredImmutable;
        reviewed_mutable=trust && trust->category==field::token_review::kMutableTestnet;
        if (registered && !published) {
            const auto elf=field::readImmutableGenericUserElf(program_id,
                std::string(field::kTokenDeployment.image),
                read_program,same_context);
            registered=elf && field::programArtifactSha256(*elf)==field::kTokenDeployment.user_elf_sha256;
            if(registered) {
                program_verified=true;
                if(verified_elf_hex) *verified_elf_hex=field::loaderBytesHex(*elf);
            }
        }
        if (!same_context()) return fail("wallet_context_changed");
    }

    logos::CallError holding_error;
    std::string holding_raw;
    if(!private_holder&&display_cache&&batch_public_owner&&!batch_public_owner->empty()){
        holding_raw=*batch_public_owner;
        display_cache->noteBatchReuse();
    }else{
        const auto sampled_owner=!private_holder&&display_cache?display_cache->batchPublic(lower_account):std::nullopt;
        if(display_cache&&!sampled_owner)display_cache->noteExternalRead();
        holding_raw = private_holder
            ? walletRuntime().lez_core.get_account_private(lower_account, &holding_error)
            : sampled_owner?*sampled_owner:walletRuntime().lez_core.get_account_public(lower_account, &holding_error);
        // The same public owner can contain multiple token actors. Reuse this
        // fresh sample only inside one head-checked batch, never afterwards.
        if(!private_holder&&display_cache&&batch_public_owner&&holding_error.ok()
            && holding_raw.size()<=512*1024&&field::isLezPublicAccountJson(holding_raw))
            *batch_public_owner=holding_raw;
    }
    if (!same_context())
        return fail("wallet_context_changed");
    // The private state must still be synchronized after the read.
    if (private_holder && (sync_incomplete_ || !privateStateSynced()))
        return fail("private_sync_stale");
    // A failed read is never a holding: inspectTokenHolding reports it as
    // unable_to_verify, and only "initialized" carries a balance.
    const auto holding = field::inspectTokenHolding(
        holding_error.ok() ? holding_raw : std::string(), lower_id, program_id);
    // Existing initialized holdings may retrieve previously captured evidence.
    // Creating that evidence is a different capability, restricted to fresh
    // private accounts; do not advertise it on a funded/spent account.
    const bool link_runtime=walletRuntime().lez_core.foreignTokenRuntimeAvailable()&&program_verified&&
        (registered||reviewed_mutable)&&private_holder&&same_context()&&
        zone==field::kTokenDeployment.zone&&program_id==field::kTokenDeployment.program;
    const std::string link_setup=link_runtime&&holding.status=="not_initialized"
        ? field::privateTokenReceiveLinkSetupState(holding_error.ok()?holding_raw:std::string{})
        : "unavailable";

    // A saved link is still verified on demand; otherwise the wallet can
    // explicitly search public history for exact qualifying evidence.
    std::string link_evidence="unavailable";
    if(link_runtime&&holding.status=="initialized"){
        bool saved=walletRuntime().lez_core.recoveredReceiveLinkSaved(lower_account,lower_id);
        if(!saved)for(const auto& q:transaction_state_.all()){
            if(field::receiveLinkTokenRequest(q)&&q.wallet_storage_path==scope&&q.program_zone_id==zone&&
                q.program_id==program_id&&q.token_private_recipient==lower_account&&q.token_definition==lower_id&&
                (q.token_link_metadata||(q.token_link_approval&&field::receiptLookupHash(q)&&!transaction_state_.isQuarantined(q.id)))){saved=true;break;}
        }
        link_evidence=saved?"saved":"search_history";
    }
    nlohmann::json out = {
        {"ok", true},
        {"accountId", lower_account},
        {"walletScope", scope},
        {"zoneId", zone},
        {"definitionId", lower_id},
        {"programId", program_id},
        {"programVerified", program_verified},
        {"tokenReviewAvailable", program_verified && (registered || reviewed_mutable) && (!private_holder || holding.status=="initialized" || holding.status=="not_initialized")},
        {"foreignPrivateTokenReviewAvailable",walletRuntime().lez_core.foreignTokenRuntimeAvailable()&&program_verified&&
            (registered||reviewed_mutable)&&holding.status=="initialized"&&same_context()},
        {"tokenReceiveLinkAvailable",link_runtime&&(holding.status=="initialized"||link_setup=="eligible")},
        {"tokenReceiveLinkSetupState",link_setup},
        {"tokenReceiveLinkEvidence",link_evidence},
        {"programEvidence", !program_verified ? "unverified" :
            registered && !published ? "registered_immutable_artifact" :
            published ? (published_immutable ? "published_immutable_artifact" :
                "published_mutable_artifact") : "instance_header"},
        {"holdingStatus", holding.status},
        {"name", definition->name},
        {"totalSupplyRaw", field::tokenQuantityDecimal(definition->supply_le)},
        {"mintable", definition->authority_known
            ? nlohmann::json(definition->authority.has_value())
            : nlohmann::json(nullptr)},
        {"previewSupported", false},
        {"executionSupported", false},
        {"accountKind", private_holder ? "private" : "public"},
        // Where the holding came from: the public state, or this wallet's own
        // private state verified as synchronized before and after the read.
        {"holdingSource", private_holder ? "private_state_synced" : "public_state"}
    };
    if (published && program_verified) {
        const auto symbol = field::publishedTokenSymbol(lower_id);
        if (!symbol.empty()) {
            out["symbol"] = std::string(symbol);
            out["decimals"] = 18;
        }
    }
    if (holding.balance_raw)
        out["balanceRaw"] = *holding.balance_raw;
    if(!private_holder&&published&&program_verified){
        const auto& read=read_program;
        const auto ata=field::token_review::verifyAtaTrust(read,same_context);
        const auto derived=field::token_review::associatedHoldingId(lower_account,lower_id);
        auto holdings=field::token_review::publicAssociatedHoldings(lower_account,lower_id,[&](const std::string& id)->std::optional<std::string>{
            if(!same_context())return std::nullopt;
            if(id==lower_account)return holding_error.ok()?std::optional<std::string>(holding_raw):std::nullopt;
            if(derived&&id==*derived){
                if(display_cache){
                    if(auto sample=display_cache->batchPublic(id))return sample;
                    display_cache->noteExternalRead();
                }
                return walletRuntime().lez_core.getAssociatedPublicHolding(lower_account,lower_id);
            }
            return std::nullopt;
        });
        if(!same_context())return fail("wallet_context_changed");
        if(holdings){
            // Without ATA attestation do not expose its unverified balance.
            if(!ata){(*holdings)[1]["holdingStatus"]="unable_to_verify";(*holdings)[1].erase("balanceRaw");}
            out["publicHoldings"]=*holdings;
        }
        out["associatedProgramVerified"]=ata.has_value();
        out["associatedTokenReviewAvailable"]=ata.has_value()&&reviewed_mutable&&
             walletRuntime().lez_core.associatedTokenRuntimeAvailable();
        out["publicTokenRecipientResolutionAvailable"]=ata.has_value()&&reviewed_mutable;
        out["associatedPrivateTokenReviewAvailable"]=ata.has_value()&&reviewed_mutable&&holdings&&
            (*holdings)[1]["holdingStatus"]=="initialized"&&walletRuntime().lez_core.associatedPrivateTokenRuntimeAvailable();
    }else if(private_holder&&published&&program_verified&&reviewed_mutable){
        const auto& read=read_program;
        out["publicTokenRecipientResolutionAvailable"]=field::token_review::verifyAtaTrust(read,same_context).has_value()&&same_context();
        // Additional public ATA verification must not make a previously
        // synchronized private holding appear fresh after the head changes.
        if(!same_context()||sync_incomplete_||!privateStateSynced())return fail("private_sync_stale");
    }
    return out;
}

std::string FieldWalletModule::wallet_discover_token(
    const std::string& account_id, const std::string& definition_id)
{
    if (auto refused = refuseIfNotOperational("wallet_discover_token"))
        return *refused;
    if (!field::isTrustedApprovalCaller(logos::currentCaller()))
        return diagnosticDump("discover_token",
            nlohmann::json{{"ok", false}, {"code", "approval_not_authorized"}});
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("discover_token");
    auto anchor=[&]()->std::optional<field::DisplayProgramEvidenceCache::Anchor>{
        if(!wallet_open_||zone_bound_pending_reopen_)return std::nullopt;
        const auto scope=activeWalletScope(),zone=verified_zone_id_;
        const auto head=walletRuntime().lez_core.displayHeadIdentity();
        if(!head||!wallet_open_||scope!=activeWalletScope()||zone!=verified_zone_id_||zone_bound_pending_reopen_)
            return std::nullopt;
        return field::DisplayProgramEvidenceCache::Anchor{scope,zone,head->second,head->first};
    };
    const auto before=anchor();
    display_program_cache_.begin(before);
    auto result=discoverTokenImpl(account_id,definition_id,nullptr,false,before?&display_program_cache_:nullptr);
    if(!display_program_cache_.finish(before?anchor():std::nullopt))
        result=discoverTokenImpl(account_id,definition_id);
    return diagnosticDump("discover_token",result);
}

std::string FieldWalletModule::wallet_discover_tokens(
    const std::string& account_id, const std::string& definitions_json)
{
    if (auto refused = refuseIfNotOperational("wallet_discover_tokens"))
        return *refused;
    const auto fail=[](const char* code){
        return nlohmann::json{{"ok",false},{"code",code}}.dump();
    };
    if(!field::isTrustedApprovalCaller(logos::currentCaller()))
        return fail("approval_not_authorized");
    if(!field::isAccountIdHex(account_id)||definitions_json.size()>1024)
        return fail("invalid_token_batch");
    const auto definitions=nlohmann::json::parse(definitions_json,nullptr,false);
    if(!definitions.is_array()||definitions.empty()||definitions.size()>8)
        return fail("invalid_token_batch");
    for(const auto& id:definitions)
        if(!id.is_string()||!field::detail::isLowerHexString(id.get_ref<const std::string&>(),64))
            return fail("invalid_token_batch");
    field::ExclusiveOperation exclusive(transaction_state_);
    if(!exclusive.acquired())
        return operationInProgressRefusal("discover_tokens");
    if(!wallet_open_||zone_bound_pending_reopen_)
        return fail("wallet_not_open");
    const auto scope=activeWalletScope(),zone=verified_zone_id_;
    const auto current=[&](){return wallet_open_&&!zone_bound_pending_reopen_&&
        activeWalletScope()==scope&&verified_zone_id_==zone;};
    const auto anchor=[&]()->std::optional<field::DisplayProgramEvidenceCache::Anchor>{
        if(!current())return std::nullopt;
        const auto head=walletRuntime().lez_core.displayHeadIdentity();
        if(!head||!current())return std::nullopt;
        return field::DisplayProgramEvidenceCache::Anchor{scope,zone,head->second,head->first};
    };
    const auto started=std::chrono::steady_clock::now();
    std::optional<field::DisplayProgramEvidenceCache::Anchor> before;
    bool attempted_prefetch=false;
    std::map<std::string,std::string> samples;
    // Prefetch independent pinned public definitions, program artifacts and
    // owned PUBLIC holdings over the existing Rust client. This is a narrow
    // fast path for canonical testnet tokens, never a signing/fee path.
    if(zone==field::kTokenDeployment.zone){
        logos::CallError inventory_error;
        const auto owned=loadOwnedAccounts(walletRuntime(),inventory_error,keycard_account_id_);
        const auto selected=owned?field::findOwnedAccount(*owned,lowerHex(account_id)):std::nullopt;
        if(selected&&current()&&inventory_error.ok()){
            std::vector<std::string> ids;
            auto add=[&](std::string id){
                const auto existing=field::findOwnedAccount(*owned,id);
                if(existing&&existing->account_kind!=field::AccountKind::Public)return;
                if(std::find(ids.begin(),ids.end(),id)==ids.end())ids.push_back(std::move(id));
            };
            bool canonical=false;
            for(const auto& d:definitions){
                const auto definition=d.get<std::string>();
                if(field::publishedTokenSymbol(definition).empty())continue;
                canonical=true;add(definition);
                if(selected->account_kind==field::AccountKind::Public){
                    add(lowerHex(account_id));
                    if(auto ata=field::token_review::associatedHoldingId(lowerHex(account_id),definition))add(*ata);
                }
            }
            if(canonical){
                add(std::string(field::kTokenDeployment.program));
                add(std::string(field::token_review::kAtaDeployment.program));
                add(std::string(field::activeProgramRegistryPin().program));
                for(auto segment:field::kTokenSegments)add(std::string(segment));
                for(auto segment:field::token_review::kAtaSegments)add(std::string(segment));
                if(ids.size()<=24&&current()){
                    attempted_prefetch=true;
                    if(auto snapshot=walletRuntime().lez_core.displayPublicAccounts(ids);snapshot&&current()){
                        before=field::DisplayProgramEvidenceCache::Anchor{scope,zone,snapshot->hash,snapshot->height};
                        samples=std::move(snapshot->accounts);
                    }
                }
            }
        }
    }
    if(!attempted_prefetch)before=anchor();
    display_program_cache_.begin(before);
    if(attempted_prefetch&&before)display_program_cache_.primeBatch(std::move(samples));
    // Fresh definitions and per-token associated holdings; share public
    // program evidence and one public-owner sample inside this batch only.
    // The same pair of head checks covers all results. No balance survives
    // across refreshes, and the uncached fallback rereads every holding.
    const auto read=[&](field::DisplayProgramEvidenceCache* evidence){
        auto results=nlohmann::json::array();
        std::string public_owner;
        for(const auto& id:definitions){
            const auto& definition=id.get_ref<const std::string&>();
            if(!current())break;
            results.push_back({{"definitionId",definition},
                {"result",discoverTokenImpl(account_id,definition,nullptr,false,evidence,evidence?&public_owner:nullptr)}});
        }
        return results;
    };
    auto results=read(before?&display_program_cache_:nullptr);
    // A fully prefetched public result uses only one already checked
    // snapshot. Extra reads (including private synchronization checks)
    // must still pass the original end-anchor check before reuse.
    const auto final_anchor=display_program_cache_.batchSelfContained()?before:
        before?anchor():std::nullopt;
    const bool fallback=!display_program_cache_.finish(final_anchor);
    if(fallback)results=read(nullptr);
    const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now()-started).count();
    std::fprintf(stderr,"FIELD-DASHBOARD-PERF verified token batch ms %lld fallback %d\n",
        static_cast<long long>(ms),fallback?1:0);
    if(!current()||results.size()!=definitions.size())
        return fail("wallet_context_changed");
    return nlohmann::json{{"ok",true},{"results",std::move(results)}}.dump();
}

std::string FieldWalletModule::wallet_preflight_token_transfer(
    const std::string& sender,
    const std::string& recipient,
    const std::string& definition,
    const std::string& program,
    const std::string& amount_le16_hex,
    const std::string& expected_zone)
{
    if (auto refused = refuseIfNotOperational("wallet_preflight_token_transfer"))
        return *refused;
    const auto fail = [&](const char* code) {
        return diagnosticDump("preflight_token_transfer",
            nlohmann::json{{"ok", false}, {"code", code}});
    };
    if (!field::isTrustedApprovalCaller(logos::currentCaller()))
        return fail("approval_not_authorized");
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("preflight_token_transfer");
    if (sync_incomplete_)
        return fail("wallet_sync_incomplete");
    if (expected_zone != verified_zone_id_ || !field::detail::isLowerHexString(expected_zone, 64))
        return fail("token_zone_unverified");
    if (!field::buildTokenTransferPlan(sender, recipient, definition, program, amount_le16_hex))
        return fail("token_transfer_invalid");

    const auto scope = activeWalletScope();
#if defined(FIELD_GENERIC_PACKAGED_QUOTE)
    logos::CallError head_error;
    const auto initial_head = walletRuntime().lez_core.get_fee_state(&head_error);
    if (!head_error.ok()) return fail("fee_state_unverified");
#endif
    std::string verified_elf_hex;
    const auto discovery = discoverTokenImpl(sender, definition, &verified_elf_hex);
    if (discovery.value("ok", false) != true)
        return fail("token_discovery_failed");
    // Token transfer preflight covers public holders only; a private holding
    // is shown, never planned for a write.
    if (discovery.value("accountKind", std::string()) != "public")
        return fail("account_not_public");
    if (discovery.value("programId", std::string()) != program ||
        discovery.value("zoneId", std::string()) != expected_zone ||
        discovery.value("programVerified", false) != true ||
        discovery.value("holdingStatus", std::string()) != "initialized")
        return fail("token_deployment_unverified");

    const auto signer = resolveSigningSource(
        walletRuntime(), sender, field::AccountKind::Public, keycard_account_id_);
    if (!signer || *signer != field::SigningSource::Software || sender == keycard_account_id_)
        return fail("software_signer_required");
    logos::CallError owned_error;
    const auto owned = loadOwnedAccounts(walletRuntime(), owned_error, keycard_account_id_);
    if (!owned_error.ok() || !owned)
        return fail("wallet_context_unverified");
    const auto destination = field::findOwnedAccount(*owned, recipient);
    if (destination && destination->account_kind != field::AccountKind::Public)
        return fail("token_recipient_not_public");

    logos::CallError sender_error;
    const auto sender_raw = walletRuntime().lez_core.get_account_public(sender, &sender_error);
    logos::CallError recipient_error;
    const auto recipient_raw = walletRuntime().lez_core.get_account_public(recipient, &recipient_error);
    if (!sender_error.ok() || !recipient_error.ok())
        return fail("lez_error");
    if (verified_zone_id_ != expected_zone)
        return fail("wallet_context_changed");
    if (const char* error = field::tokenTransferAccountError(
            sender_raw, recipient_raw, sender, recipient, definition, program, amount_le16_hex))
        return fail(error);

    nlohmann::json out{
        {"ok", true},
        {"accountId", sender},
        {"destinationAccountId", recipient},
        {"definitionId", definition},
        {"programId", program},
        {"zoneId", expected_zone},
        {"amountLe16Hex", amount_le16_hex},
        {"previewSupported", false},
        {"executionSupported", false},
        // Readable effect for review only (token_effect_preview.h).
        {"effectPreview", field::tokenTransferEffectPreview(
            discovery.value("name", std::string()), definition, program, expected_zone,
            amount_le16_hex, recipient, discovery.value("programVerified", false) == true)}
    };

    if (discovery.value("tokenReviewAvailable",false))
        out["effectPreview"]["summary"] = "Transfer " + field::detail::le16HexToDecimal(amount_le16_hex) +
            " raw units to " + recipient + ". No allowance. Review the separate native fee in Requests.";

#if defined(FIELD_GENERIC_PACKAGED_QUOTE)
    // Only the published, digest-checked public program can enter this
    // simulation. It never creates a request, signature or approval.
    const auto estimate = [&]() -> std::optional<nlohmann::json> {
        if (verified_elf_hex.empty()) return std::nullopt;
        const auto helper = field::generic_approval::packagedQuoteHelper();
        if (!helper) return std::nullopt;
        auto& core = walletRuntime().lez_core;
        logos::CallError error;
        const auto key = core.get_public_account_initial_key(sender, &error);
        if (!error.ok() || !field::isProgramCallId(key)) return std::nullopt;
        const auto fees = core.get_fee_state(&error);
        if (!error.ok() || fees != initial_head) return std::nullopt;
        const auto state = nlohmann::json::parse(fees, nullptr, false);
        const auto balance = core.get_balance(sender, true, &error);
        if (!error.ok() || !field::generic_approval::canonicalDecimal(balance))
            return std::nullopt;
        const auto plan = field::buildTokenTransferPlan(sender, recipient, definition, program, amount_le16_hex);
        const auto from = field::tokenActorData(sender_raw, program);
        const auto to = field::tokenActorData(recipient_raw, program);
        const auto account = nlohmann::json::parse(sender_raw, nullptr, false);
        if (!plan || !from || !to || !account.contains("nonce") || !account["nonce"].is_string())
            return std::nullopt;
        constexpr auto format = "field-official-pair-quote/1";
        nlohmann::json input{
            {"format", format}, {"signer", sender}, {"program", program},
            {"image", std::string(field::kTokenDeployment.image)}, {"user_elf", verified_elf_hex},
            {"balance", balance}, {"nonce", account["nonce"]}, {"actor_state", *from},
            {"instruction", field::loaderBytesHex(plan->message)},
            {"counterparty", {{"account", recipient}, {"actor_state", *to}}}
        };
        for (auto name : {"height", "base_fee_exec", "base_fee_stor", "next_base_fee_exec_ceiling",
                          "next_base_fee_stor_ceiling", "max_gas_exec"}) {
            if (!state.contains(name) || !state[name].is_string() ||
                !field::isU64Decimal(state[name].get<std::string>())) return std::nullopt;
            input[name] = state[name];
        }
        const auto report = field::generic_approval::runTrustedQuoteHelper(*helper, "", input, format);
        if (!report || !report->contains("height") || report->at("height") != state["height"])
            return std::nullopt;
        nlohmann::json result;
        for (auto name : {"height", "cycles", "gas_limit", "wire_bytes", "fee_at_head", "reserve_at_head", "next_reserve"}) {
            if (!report->contains(name) || !report->at(name).is_string() ||
                !field::generic_approval::canonicalDecimal(report->at(name).get<std::string>()))
                return std::nullopt;
            result[name] = report->at(name);
        }
        // Reject mixed snapshots. A transfer quote is a display preview, not
        // a signed approval: both actor states and fee head must remain stable.
        if (core.get_account_public(sender, &error) != sender_raw || !error.ok() ||
            core.get_account_public(recipient, &error) != recipient_raw || !error.ok() ||
            core.get_fee_state(&error) != fees || !error.ok()) return std::nullopt;
        return result;
    };
    if (const auto fee = estimate()) out["unsignedFee"] = *fee;
#endif
    if (!wallet_open_ || scope != activeWalletScope() || verified_zone_id_ != expected_zone ||
        sync_incomplete_ || zone_bound_pending_reopen_) return fail("wallet_context_changed");
    return diagnosticDump("preflight_token_transfer", out);

}

std::string FieldWalletModule::wallet_list_transactions()
{
    if (auto refused = refuseIfNotOperational("wallet_list_transactions"))
        return *refused;

    nlohmann::json out;

    if (!field::isTrustedApprovalCaller(logos::currentCaller())) {
        out["ok"] = false;
        out["code"] = "permission_denied";
        return diagnosticDump("list_transactions", out);
    }

    const std::string wallet_scope = activeWalletScope();

    if (!transaction_state_.ready() || wallet_scope.empty()) {
        out["ok"] = false;
        out["code"] = "wallet_not_ready";
        return diagnosticDump("list_transactions", out);
    }

    nlohmann::json requests = nlohmann::json::array();

    for (auto request : transaction_state_.all()) {
        if (!field::isWalletActivityRequestForStorage(request, wallet_scope, providerGrantZone()))
            continue;
        if ((request.token_approval||request.private_token_approval||request.foreign_token_approval||request.token_link_approval||request.associated_token_approval||request.associated_private_approval) && request.result == field::kRecoveredAfterRestart) {
            field::ExclusiveOperation exclusive(transaction_state_);
            if (exclusive.acquired() && wallet_scope==activeWalletScope() &&
                !transaction_state_.isQuarantined(request.id) &&
                transaction_state_.recoverTokenHash(request,wallet_scope))
                request=transaction_state_.find(request.id).value_or(request);
        }
        nlohmann::json summary = field::walletRequestSummary(request);
        // Redacted local explanation only: no raw result, receive request,
        // account secret or marker contents leave this trusted UI response.
        if(summary.value("initialFeeCheckUnverified",false)&&field::supportsUnsignedForeignPreviewRecovery(request)){
            const auto zone=providerGrantZone();
            const char* reason="preview_scope_unverified";
            if(wallet_open_&&!sync_incomplete_&&!zone_bound_pending_reopen_&&
               walletRuntime().lez_core.hasWalletLock()&&account_persistence_.read().verified){
                field::ExclusiveOperation exclusive(transaction_state_);
                if(exclusive.acquired()&&wallet_scope==activeWalletScope()&&zone==providerGrantZone())
                    reason=transaction_state_.unsignedForeignPreviewRecoveryBlocker(request.id,wallet_scope,zone);
            }
            summary["previewRecoveryBlocker"]=reason;
        }
        // Persisted, scope-checked receipt evidence is presentation only.
        if (const auto receipt=field::recordedSequencerReceipt(request,providerGrantZone())) {
            summary["outcome"]=(*receipt)["success"]==true?"applied":"reverted";
            summary["executionReceipt"]=*receipt;
            summary["pollable"]=false;
        }
#if defined(FIELD_GENERIC_PACKAGED_QUOTE)
        else if (request.status==field::TransactionRequestStatus::Included &&
                 field::receiptLookupHash(request) && !providerGrantZone().empty() &&
                 field::generic_approval::packagedFieldHelper("field-read-receipt")) {
            summary["pollable"]=true;
        }
#endif

        // The route and the recipient side, separate from the sender's
        // outcome: an included foreign private send is still only pending
        // for its recipient.
        summary["kind"] = field::transactionKindName(request.kind);
        summary["recipientReceipt"] = field::recipientReceiptJson(request);
        // A possibly broadcast request whose record could not be saved.
        if (transaction_state_.isQuarantined(request.id)) {
            summary["outcome"] = "indeterminate";
            summary.erase("executionReceipt");
            summary["pollable"] = false;
        }
        requests.push_back(std::move(summary));
    }

    out["ok"] = true;
    out["requests"] = std::move(requests);
    // The separate private receipt journal is wallet/zone scoped and never
    // exposes a recipient's private receipt data through the provider API.
    nlohmann::json claims=nlohmann::json::array();
    const auto claim_zone=providerGrantZone();
    const auto claim_journal=field::readPrivateReceiptJournal(wallet_scope);
    if(claim_journal&&!claim_zone.empty())for(const auto& r:*claim_journal) {
        // A recognized submitted claim has already passed the exact fee
        // comparison and durable journal write. Expose it as Pending Activity,
        // not as credited funds. Indeterminate attempts remain in Inbox.
        if(r["zone"]!=claim_zone||(r["status"]!="submitted"&&r["status"]!="included"&&r["status"]!="reverted"))continue;
        if(r["status"]=="submitted"&&(!field::isCanonicalTxHash(r["txHash"].get<std::string>())||r["code"]!=""))continue;
        claims.push_back({{"position",r["position"]},{"receivingAccount",r["receivingAccount"]},
            {"payerId",r["payerId"]},{"amountBaseUnits",r["amountBaseUnits"]},{"status",r["status"]},
            {"txHash",r["txHash"]},{"actualFee",r["actualFee"]},{"reportedRefund",r["reportedRefund"]},
            {"creditKind",field::nativeCreditKind(r["fromAccount"].get<std::string>())}});
        if(r.contains("tokenTerms")){
            claims.back()["creditKind"]="token";
            claims.back()["tokenDefinition"]=r["tokenTerms"]["definition"];
            claims.back()["tokenProgram"]=r["tokenTerms"]["program"];
        }
        if (r.contains("executionReceipt")) {
            auto evidence=r.at("executionReceipt");
            evidence.erase("tokenReceipt"); // owner-internal exact nullifier binding stays in journal
            claims.back()["executionReceipt"]=std::move(evidence);
        }
    }
    out["privateReceiptActivity"]=std::move(claims);
    // Possible broadcasts recorded in the quarantine sidecar whose request
    // is missing from the journal; shown so they are never silently lost.
    out["unmatchedQuarantine"] = transaction_state_.unmatchedQuarantineCount();
    out["executionUnsafe"] = transaction_state_.executionUnsafe();
    return diagnosticDump("list_transactions", out);
}

std::string FieldWalletModule::wallet_poll_transaction(
    uint64_t request_id)
{
    if (auto refused = refuseIfNotOperational("wallet_poll_transaction"))
        return *refused;

    nlohmann::json out;
    out["requestId"] = request_id;

    const logos::LogosCaller caller = logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "permission_denied";
        return diagnosticDump("poll_transaction", out);
    }

    const std::string wallet_scope = activeWalletScope();
    const auto request = wallet_scope.empty()
        ? std::nullopt : transaction_state_.find(request_id);

    if (!request.has_value() ||
        !field::isWalletActivityRequestForStorage(*request, wallet_scope, providerGrantZone())) {
        out["ok"] = false;
        out["code"] = "request_not_found";
        return diagnosticDump("poll_transaction", out);
    }

    if (transaction_state_.isQuarantined(request_id)) {
        out["ok"]=false;out["code"]="request_quarantined";
        return diagnosticDump("poll_transaction",out);
    }
#if defined(FIELD_GENERIC_PACKAGED_QUOTE)
    // The current trusted wallet, pinned zone, and journal hash alone select
    // the remote request. The separate executable receives no wallet files.
    if(const auto hash=field::receiptLookupHash(*request)) {
        field::ExclusiveOperation exclusive(transaction_state_);
        if(!exclusive.acquired())return operationInProgressRefusal("poll_transaction");
        const auto zone=providerGrantZone();
        logos::CallError endpoint_error;
        const auto endpoint=walletRuntime().lez_core.get_sequencer_addr(&endpoint_error);
        const auto pin=field::activityRuntimePin(zone,endpoint);
        const auto helper=field::generic_approval::packagedFieldHelper("field-read-receipt");
        if(endpoint_error.ok()&&pin&&helper&&wallet_open_&&walletRuntime().lez_core.hasWalletLock()&&
           !sync_incomplete_&&activeWalletScope()==wallet_scope&&!zone_bound_pending_reopen_) {
            nlohmann::json receipt_input{{"format",field::kReceiptFormat},{"endpoint",std::string(pin->sequencer)},
                {"zone",zone},{"hash",*hash}};
            bool sender_query_valid=true;
            if(request->foreign_token_approval){
                const auto& i=*request->foreign_token_approval;
                const bool priv=field::token_review::foreignPrivateSource(i);
                std::string reserve=i.root.reserve_at_head;
                if(priv){
                    const auto d=nlohmann::json::parse(request->result,nullptr,false);
                    const auto f=d.is_object()&&d.contains("fee")?field::detail::parseDeclaredFee(d["fee"]):std::nullopt;
                    const auto payer=field::detail::base58AccountId(i.root.identity.signer);
                    sender_query_valid=f&&payer&&f->kind==field::FeeKind::Private&&f->payer==*payer&&f->tip=="0"&&f->refund_to.empty();
                    if(sender_query_valid)reserve=f->reserve;
                }
                auto terms=nlohmann::json{{"route",i.route},{"source",i.root.identity.signer},{"program",i.root.identity.program},
                    {"definition",i.definition},{"recipient",i.recipient},{"amountLe16",i.amount_le16},
                    {"recoveryBound",i.recovery_bound},{"deliveryMode",i.delivery},{"reserve",reserve}};
                if(!priv){terms["gasLimit"]=std::to_string(i.root.gas_limit);terms["maxFee"]=i.root.approved_maximum;}
                receipt_input["foreignTokenSender"]=std::move(terms);
            }
            if(request->associated_private_approval){
                auto terms=field::associatedPrivateReceiptQuery(*request->associated_private_approval);
                if(!terms)sender_query_valid=false;else receipt_input["associatedPrivateToken"]=*terms;
            }
            if(request->associated_token_approval){
                auto terms=field::associatedReceiptQuery(*request->associated_token_approval);
                if(!terms)sender_query_valid=false;else receipt_input["associatedToken"]=*terms;
            }
            auto reply=sender_query_valid?field::generic_approval::runTrustedQuoteHelper(*helper,"",receipt_input,field::kReceiptFormat):std::optional<nlohmann::json>{};
            nlohmann::json sender_evidence;
            if(reply&&request->foreign_token_approval&&reply->contains("foreignTokenSender")){
                sender_evidence=reply->at("foreignTokenSender");reply->erase("foreignTokenSender");
            }
            nlohmann::json associated_private_evidence;
            if(reply&&request->associated_private_approval&&reply->contains("associatedPrivateToken")){
                associated_private_evidence=reply->at("associatedPrivateToken");reply->erase("associatedPrivateToken");
            }
            nlohmann::json associated_evidence;
            if(reply&&request->associated_token_approval&&reply->contains("associatedToken")){
                associated_evidence=reply->at("associatedToken");reply->erase("associatedToken");
            }
            logos::CallError final_error;
            const auto final_endpoint=walletRuntime().lez_core.get_sequencer_addr(&final_error);
            const auto current=transaction_state_.find(request_id);
            if(reply&&field::validSequencerReceipt(*reply,*hash,zone)&&current&&
               current->result==request->result&&current->status==request->status&&
               activeWalletScope()==wallet_scope&&providerGrantZone()==zone&&final_error.ok()&&
               final_endpoint==endpoint&&wallet_open_&&walletRuntime().lez_core.hasWalletLock()&&
               !sync_incomplete_&&!zone_bound_pending_reopen_&&
               ([&](){
                 if(current->token_link_approval){
                    if((*reply)["success"]==false)
                        return transaction_state_.recordSequencerReceipt(request_id,*hash,*reply);
                    // A receipt may have landed while proof generation was
                    // running on a public fee payer's screen. The private
                    // wallet cursor is independent of the selected account.
                    // Verify the reviewed fee/hash before syncing or capturing.
                    if(!field::token_review::receiveLinkReceiptWithinReview(*current->token_link_approval,*hash,*reply))
                        return false;
                    const auto init_block=std::stoull((*reply)["block"].get<std::string>());
                    if(auto reason=ensureReceiveLinkPrivateState(wallet_scope,zone,init_block,true)){
                        out["receiptReconciliation"]=reason;
                        return false;
                    }
                    auto capture=walletRuntime().lez_core.captureReceiveLink(*current->token_link_approval,*hash);
                    return capture&&receiveLinkStateCurrent(init_block)&&wallet_scope==activeWalletScope()&&zone==providerGrantZone()&&
                        transaction_state_.recordReceiveLinkCapture(request_id,*hash,*reply,capture->capture);
                 }
                 if(current->foreign_token_approval)return transaction_state_.recordForeignPrivateSenderReceipt(request_id,*hash,*reply,sender_evidence);
                 if(current->associated_private_approval)return transaction_state_.recordAssociatedPrivateReceipt(request_id,*hash,*reply,associated_private_evidence);
                 if(current->associated_token_approval)return transaction_state_.recordAssociatedReceipt(request_id,*hash,*reply,associated_evidence);
                 return transaction_state_.recordSequencerReceipt(request_id,*hash,*reply);
               })()) {
                out["ok"]=true;out["status"]="included";
                out["receiptOutcome"]=(*reply)["success"]==true?"applied":"reverted";
                return diagnosticDump("poll_transaction",out);
            }
            // Typed token routes require the exact receipt/effect evidence.
            // Do not spend a second remote wait on generic inclusion when
            // the verified receipt helper did not establish that evidence.
            if(request->token_link_approval||request->foreign_token_approval||
               request->associated_private_approval||request->associated_token_approval||
               request->private_token_approval||request->token_approval){
                out["ok"]=true;out["pollable"]=true;
                out["status"]=field::transactionStatusName(request->status);
                if(!out.contains("receiptReconciliation"))out["receiptReconciliation"]="pending";
                return diagnosticDump("poll_transaction",out);
            }
        }
    }
#endif
    if (request->status == field::TransactionRequestStatus::Included) {
        out["ok"] = true;
        out["status"] = "included";
        return diagnosticDump("poll_transaction", out);
    }

    const auto hash = field::pollableTxHash(*request);

    if (!hash.has_value()) {
        out["ok"] = true;
        out["pollable"] = false;
        out["status"] = field::transactionStatusName(request->status);
        return diagnosticDump("poll_transaction", out);
    }

    logos::CallError ready_error;

    if (!lezDependencyReady(walletRuntime(), ready_error)) {
        out["ok"] = false;
        out["code"] = "dependency_not_ready";
        return diagnosticDump("poll_transaction", out);
    }

    // One bounded status read. Absence or failed query never changes the
    // request; inclusion does not establish an applied receipt.
    logos::CallError poll_error;
    const bool found =
        walletRuntime().lez_core.poll_transaction_status(*hash, &poll_error);

    out["ok"] = true;
    out["pollable"] = true;

    if (poll_error.ok() && found && transaction_state_.markIncluded(request_id)) {
        out["status"] = "included";
        return diagnosticDump("poll_transaction", out);
    }

    out["status"] = field::transactionStatusName(request->status);
    out["found"] = false;
    return diagnosticDump("poll_transaction", out);
}

std::string FieldWalletModule::wallet_execute_transaction(
    uint64_t request_id)
{
    if (auto refused = refuseIfNotOperational("wallet_execute_transaction"))
        return *refused;
    if (sync_incomplete_)
        return syncIncompleteRefusal("wallet_execute_transaction");

    return approval_execute_transaction_impl(
        request_id,
        nullptr,
        field::TransactionOrigin::Wallet);
}

std::string FieldWalletModule::wallet_execute_transfer_approved(
    uint64_t request_id,
    const std::string& approved_max_fee)
{
    if (auto refused = refuseIfNotOperational("wallet_execute_transfer_approved"))
        return *refused;
    if (sync_incomplete_)
        return syncIncompleteRefusal("wallet_execute_transfer_approved");

    return approval_execute_transaction_impl(
        request_id,
        nullptr,
        field::TransactionOrigin::Wallet,
        &approved_max_fee);
}

std::string FieldWalletModule::wallet_execute_transaction_keycard(
    uint64_t request_id,
    const std::string& pin)
{
    if (auto refused = refuseIfNotOperational("wallet_execute_transaction_keycard"))
        return *refused;
    if (sync_incomplete_)
        return syncIncompleteRefusal("wallet_execute_transaction_keycard");

    std::string pin_copy = pin;

    const std::string result =
        approval_execute_transaction_impl(
            request_id,
            &pin_copy,
            field::TransactionOrigin::Wallet);

    std::fill(
        pin_copy.begin(),
        pin_copy.end(),
        '\0');

    pin_copy.clear();

    return result;
}

std::string FieldWalletModule::approval_execute_transaction(
    uint64_t request_id)
{
    if (auto refused = refuseIfNotOperational("approval_execute_transaction"))
        return *refused;
    if (sync_incomplete_)
        return syncIncompleteRefusal("approval_execute_transaction");

    return approval_execute_transaction_impl(request_id, nullptr, field::TransactionOrigin::Provider);
}

std::string FieldWalletModule::approval_execute_transaction_keycard(
    uint64_t request_id,
    const std::string& pin)
{
    if (auto refused = refuseIfNotOperational("approval_execute_transaction_keycard"))
        return *refused;
    if (sync_incomplete_)
        return syncIncompleteRefusal("approval_execute_transaction_keycard");

    // The generated RPC/QML layers may make additional string copies, so this
    // is best-effort lifetime reduction rather than an absolute zeroization
    // guarantee. The Rust FFI wraps its own PIN copy in Zeroizing<String>.
    std::string pin_copy = pin;

    const std::string result =
        approval_execute_transaction_impl(request_id, &pin_copy, field::TransactionOrigin::Provider);

    std::fill(
        pin_copy.begin(),
        pin_copy.end(),
        '\0');
    pin_copy.clear();

    return result;
}

std::string FieldWalletModule::approval_execute_transaction_impl(
    uint64_t request_id,
    const std::string* keycard_pin,
    field::TransactionOrigin required_origin,
    const std::string* approved_max_fee)
{
    if (auto refused = refuseIfNotOperational("approval_execute_transaction_impl"))
        return *refused;

    nlohmann::json out;

    if (!provider_state_.ready()) {
        out["ok"] = false;
        out["code"] = "provider_not_ready";
        return diagnosticDump("execute_transaction", out);
    }

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return diagnosticDump("execute_transaction", out);
    }

    // Master switch: closed regardless of zone binding or fee review.
    if (!field::kTransactionSubmissionEnabled) {
        out["ok"] = false;
        out["code"] = "submission_disabled";
        return diagnosticDump("execute_transaction", out);
    }

    // Testnet-only build: also refused outside its intended environment
    // (explicit opt-in, disposable wallet, reviewed testnet zone, and the
    // live isolation checkpoint of this session). Re-read on every call: it
    // is checked here, again right before the durable Executing barrier and
    // again right before submission.
    const auto testnetGate = [this]() -> const char* {
        return field::configuredSubmissionRefusal(
            field::kTransactionSubmissionEnabled,
            testnetSubmissionEnvironment(
                walletRuntime(), wallet_open_, current_config_path_, current_storage_path_,
                verified_zone_id_));
    };
    if (const char* refused = testnetGate()) {
        out["ok"] = false;
        out["code"] = refused;
        return diagnosticDump("execute_transaction", out);
    }

#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
    // Local devnet: software-signed wallet Public Send only.
    if (keycard_pin != nullptr)
        return devnetRouteDisabled("execute_transaction");
#endif

    // No submission without a reviewed zone pin that the wallet is bound to.
    if (verified_zone_id_.empty()) {
        out["ok"] = false;
        out["code"] = "zone_identity_unavailable";
        out["reason"] = zone_binding_code_;
        return diagnosticDump("execute_transaction", out);
    }

    const auto request =
        transaction_state_.find(request_id);

    if (!request.has_value()) {
        out["ok"] = false;
        out["code"] = "request_not_found";
        return diagnosticDump("execute_transaction", out);
    }

    if (request->status !=
        field::TransactionRequestStatus::Pending) {
        out["ok"] = false;
        out["code"] = "request_not_pending";
        return diagnosticDump("execute_transaction", out);
    }

    if (transaction_state_.isQuarantined(request_id)) {
        out["ok"] = false;
        out["code"] = "request_quarantined";
        return diagnosticDump("execute_transaction", out);
    }

    if (const auto equivalent =
            transaction_state_.equivalentUnresolvedTransfer(request_id, true)) {
        out["ok"] = false;
        out["code"] = "equivalent_transfer_unresolved";
        out["equivalentRequestId"] = *equivalent;
        return diagnosticDump("execute_transaction", out);
    }

    if (request->origin != required_origin) {
        out["ok"] = false;
        out["code"] = "transaction_origin_mismatch";
        return diagnosticDump("execute_transaction", out);
    }

    // Execution eligibility policy: wallet origin, persisted software
    // signing authority and a supported public-to-public route only. Checked
    // before any execution-related LEZ call; the checks below still apply.
    const char* eligibility_error = nullptr;
    const std::optional<field::EligibleExecution> eligible =
        field::checkExecutionEligibility(
            *request, required_origin, keycard_pin != nullptr,
            &eligibility_error);

    if (!eligible.has_value()) {
        out["ok"] = false;
        out["code"] = eligibility_error ? eligibility_error : "execution_route_unsupported";
        return diagnosticDump("execute_transaction", out);
    }

    // Serialization: one execution (including its final fee re-check) at a
    // time across all requests, never alongside a review dry run or a wallet
    // lifecycle change. Held until the outcome is recorded. A re-entrant
    // call while LEZ Core is busy is refused, not queued.
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired()) {
        out["ok"] = false;
        out["code"] = "operation_in_progress";
        return diagnosticDump("execute_transaction", out);
    }

    // Revalidate after acquiring the slot: the request and the wallet may
    // have changed between the first read and here.
    {
        const auto current = transaction_state_.find(request_id);
        if (!current.has_value() ||
            !field::executionRequestUnchanged(*request, *current) ||
            current->status != field::TransactionRequestStatus::Pending ||
            transaction_state_.isQuarantined(request_id) ||
            !wallet_open_) {
            out["ok"] = false;
            out["code"] = "request_changed";
            return diagnosticDump("execute_transaction", out);
        }
    }

    if ((required_origin == field::TransactionOrigin::Wallet &&
         !field::isWalletRequestForStorage(
             *request, activeWalletScope())) ||
        (required_origin == field::TransactionOrigin::Provider &&
         !field::isProviderRequestForStorage(
             *request, activeWalletScope()))) {
        out["ok"] = false;
        out["code"] = "wallet_context_mismatch";
        return diagnosticDump("execute_transaction", out);
    }

    if (required_origin == field::TransactionOrigin::Provider) {
        logos::LogosCaller target;
        target.kind = logos::CallerKind::Module;
        target.name = request->module_name;
        target.instance = request->module_instance;

        const auto target_key =
            field::callerKey(target);

        if (!target_key.has_value() ||
            *target_key != request->caller_key) {
            out["ok"] = false;
            out["code"] = "request_identity_mismatch";
            return diagnosticDump("execute_transaction", out);
        }

        const auto grant =
            field::authorizedGrant(
                target,
                provider_state_.permissions(),
                request->account_id,
                field::Capability::TransactionPropose,
                activeWalletScope(),
                providerGrantZone());

        if (!grant.has_value()) {
            out["ok"] = false;
            out["code"] = "permission_denied";
            return diagnosticDump("execute_transaction", out);
        }

        if (grant->account_kind != request->account_kind) {
            out["ok"] = false;
            out["code"] = "account_kind_mismatch";
            return diagnosticDump("execute_transaction", out);
        }
    } else if (required_origin ==
               field::TransactionOrigin::Wallet) {
        // Public Send, public -> owned or foreign private (shielding), and
        // the private-source routes (foreign_transfer.h).
        if (!field::isValidWalletExecutionRequest(*request) &&
            !field::isWalletShieldingRoute(*request) &&
            !field::isValidWalletPrivateSourceRequest(*request)) {
            out["ok"] = false;
            out["code"] = "wallet_request_invalid";
            return diagnosticDump("execute_transaction", out);
        }
        // A Send adopted from an app proposal: the app's authority, the
        // proposal and the wallet/zone binding are checked again now, before
        // any LEZ call. A failure closes the request; nothing is sent.
        if (const char* app_error = field::adoptedTransferAuthorityError(*request,
                request->source_request_id
                    ? transaction_state_.find(request->source_request_id)
                    : std::nullopt,
                provider_state_.permissions(), activeWalletScope(), providerGrantZone())) {
            transaction_state_.reject(request->id);
            out["ok"] = false;
            out["code"] = app_error;
            return diagnosticDump("execute_transaction", out);
        }
    } else {
        out["ok"] = false;
        out["code"] = "transaction_origin_mismatch";
        return diagnosticDump("execute_transaction", out);
    }

    // Signing authority is persisted with the request.
    // Connection state must never determine a fallback signer.
    if (const char* signing_error = field::signingRouteError(
            request->signing_source,
            keycard_pin != nullptr)) {
        out["ok"] = false;
        out["code"] = signing_error;
        return diagnosticDump("execute_transaction", out);
    }

    if (keycard_pin != nullptr) {
        out["ok"] = false;
        out["code"] = "keycard_runtime_migration_required";
        return diagnosticDump("execute_transaction", out);
    }

    const bool connected_keycard_request =
        !keycard_account_id_.empty() &&
        request->account_id == keycard_account_id_;

    if (keycard_pin == nullptr) {
        // A disconnected Keycard must not become eligible for
        // software signing merely because its active session was
        // invalidated. Require membership in LEZ Core's native
        // account inventory, without Field Wallet's Keycard append.
        logos::CallError software_inventory_error;

        const auto software_accounts_raw =
            walletRuntime().lez_core.list_accounts(
                &software_inventory_error);

        if (!software_inventory_error.ok()) {
            out["ok"] = false;
            out["code"] = "software_account_check_failed";
            return diagnosticDump("execute_transaction", out);
        }

        const auto software_accounts =
            field::parseOwnedAccounts(
                software_accounts_raw);

        if (!software_accounts.has_value() ||
            !field::findOwnedAccount(
                *software_accounts,
                request->account_id).has_value()) {
            out["ok"] = false;
            out["code"] = "software_account_not_owned";
            return diagnosticDump("execute_transaction", out);
        }

        const auto source = field::findOwnedAccount(
            *software_accounts, request->account_id);
        const auto destination = field::findOwnedAccount(
            *software_accounts, request->destination_account_id);

        if (const char* account_error =
                field::softwareExecutionAccountKindError(
                    *request,
                    source ? std::optional<field::AccountKind>(source->account_kind)
                           : std::nullopt,
                    destination ? std::optional<field::AccountKind>(destination->account_kind)
                                : std::nullopt)) {
            out["ok"] = false;
            out["code"] = account_error;
            return diagnosticDump("execute_transaction", out);
        }

        if (request->kind == field::TransactionRequestKind::PublicNativeTransfer &&
            destination && destination->account_kind == field::AccountKind::Private) {
            out["ok"] = false;
            out["code"] = "recipient_route_mismatch";
            return diagnosticDump("execute_transaction", out);
        }

        if (connected_keycard_request) {
            out["ok"] = false;
            out["code"] = "keycard_pin_required";
            return diagnosticDump("execute_transaction", out);
        }
    }

    const auto shielding_zone = verified_zone_id_;
    const bool foreign_shielding =
        request->kind == field::TransactionRequestKind::PublicToForeignPrivateNativeTransfer;
    const bool shielding = foreign_shielding ||
        request->kind == field::TransactionRequestKind::PublicToOwnedPrivateNativeTransfer;

    // A public software sender of this wallet and, for owned shielding, an
    // owned private recipient (a foreign recipient is no account of this
    // wallet), in the same wallet and zone.
    const auto shieldingStateCurrent = [&]() {
        if (!shielding || !field::isWalletShieldingRoute(*request))
            return false;

        const auto account_read = account_persistence_.read();
        if (!account_read.verified)
            return false;

        logos::CallError inventory_error;
        const auto accounts =
            loadOwnedAccounts(walletRuntime(), inventory_error, keycard_account_id_);

        if (!inventory_error.ok() || !accounts)
            return false;

        const auto source = field::findOwnedAccount(
            *accounts, request->account_id);
        const auto destination = field::findOwnedAccount(
            *accounts, request->destination_account_id);

        const bool recipient_ok = foreign_shielding
            ? !destination
            : destination && destination->account_kind == field::AccountKind::Private;
        return source && recipient_ok &&
            source->account_kind == field::AccountKind::Public &&
            request->account_id != keycard_account_id_ &&
            request->destination_account_id != keycard_account_id_ &&
            wallet_open_ && !sync_incomplete_ &&
            activeWalletScope() == request->wallet_storage_path &&
            verified_zone_id_ == shielding_zone;
    };

    if (shielding && !shieldingStateCurrent()) {
        out["ok"] = false;
        out["code"] = "shielding_accounts_unverified";
        return diagnosticDump("execute_transaction", out);
    }

    // Private-source routes: owned private -> owned private, and deshielding
    // (owned private -> owned public already in the public state). Both pay a
    // private fee from the sender and need its current, synchronized state.
    const bool deshielding =
        request->kind == field::TransactionRequestKind::PrivateToPublicNativeTransfer ||
        request->kind == field::TransactionRequestKind::PrivateToForeignPublicNativeTransfer;
    const bool private_transfer = deshielding ||
        request->kind == field::TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer ||
        request->kind == field::TransactionRequestKind::PrivateToForeignPrivateNativeTransfer;
    const auto privateStateCurrent = [&]() {
        return private_transfer && privateTransferStateCurrent(*request) &&
            verified_zone_id_ == shielding_zone;
    };
    if (private_transfer && !privateStateCurrent()) {
        out["ok"] = false;
        out["code"] = "private_accounts_unverified";
        return diagnosticDump("execute_transaction", out);
    }
    if (private_transfer && !privateStateSynced()) {
        out["ok"] = false;
        out["code"] = "private_sync_stale";
        return diagnosticDump("execute_transaction", out);
    }
    if (deshielding && !deshieldingRecipientAdmitted(*request)) {
        out["ok"] = false;
        out["code"] = "recipient_not_admitted";
        return diagnosticDump("execute_transaction", out);
    }

    // Public Send was reviewed without signing: it executes only through
    // wallet_execute_transfer_approved, at exactly the maximum the user
    // approved, with one submission and no dry run.
    const bool user_maximum =
        request->kind == field::TransactionRequestKind::PublicNativeTransfer;

    if (const char* binding = field::approvedMaximumBindingError(*request, approved_max_fee)) {
        out["ok"] = false;
        out["code"] = binding;
        return diagnosticDump("execute_transaction", out);
    }

    // Gate 4: execute only what was reviewed, at no more than the reviewed
    // fee. Unreachable while submission_disabled is enforced above.
    if (!user_maximum && !request->fee_review.has_value()) {
        out["ok"] = false;
        out["code"] = "fee_review_required";
        return diagnosticDump("execute_transaction", out);
    }

    const field::FeeReview reviewed =
        user_maximum ? field::FeeReview{} : *request->fee_review;
    const bool public_foreign=request->kind==field::TransactionRequestKind::PublicToForeignPrivateNativeTransfer;
    if(public_foreign&&!field::validForeignPrivatePublicFundingShape(reviewed)) {
        out["ok"]=false;out["code"]="fee_review_required";
        return diagnosticDump("execute_transaction",out);
    }
    const field::TransferRoute route = public_foreign&&reviewed.fee.gas_limit=="0"
        ? field::TransferRoute::PublicPendingCredit : field::transferRouteFor(request->kind);
    // Reviewed routes: the final dry run and the submission use these
    // identical parameters. Public Send: only the approved maximum and a
    // zero tip; LEZ measures the gas limit without signing.
    const std::string pinned_fee_params = user_maximum
        ? field::userMaximumFeeParamsJson(*request->user_maximum_review)
        : field::pinnedFeeParamsJson(reviewed, route);

    if (pinned_fee_params.empty()) {
        out["ok"] = false;
        out["code"] = "fee_gas_limit_changed";
        return diagnosticDump("execute_transaction", out);
    }

    // Fee safety on the stored review, before the barrier: a supported route,
    // public fee, zero tip, the sender as payer. The max_fee is the one the
    // user approved; Field adds no ceiling.
    const field::FeeSafetyPolicy fee_policy =
        field::executionFeeSafetyPolicy(request->kind);
    if (!user_maximum) {
        if (const char* fee_error =
                field::reviewedFeeSafetyError(*request, reviewed, fee_policy)) {
            out["ok"] = false;
            out["code"] = fee_error;
            return diagnosticDump("execute_transaction", out);
        }
    } else if (!field::feeSafetyPolicyApproved(fee_policy) ||
               !field::userMaximumReviewValid(*request->user_maximum_review)) {
        out["ok"] = false;
        out["code"] = !field::feeSafetyPolicyApproved(fee_policy)
            ? "fee_policy_unapproved" : "fee_review_invalid";
        return diagnosticDump("execute_transaction", out);
    }

    // The live isolation checkpoint may have been revoked while the request
    // was being checked; nothing has been sent yet.
    if (const char* refused = testnetGate()) {
        out["ok"] = false;
        out["code"] = refused;
        return diagnosticDump("execute_transaction", out);
    }

    // Durable safety barrier: journal the request as Executing before the
    // first call that could broadcast it. From here on a crash, or a result
    // that cannot be recorded, leaves it Executing on disk, and the next
    // start recovers it as Indeterminate; it is never retried. Executing
    // also blocks cancellation, rejection and re-review of this request.
    if (!transaction_state_.beginExecution(request_id, true)) {
        // Either the request changed state concurrently, it is quarantined,
        // or the Executing record could not be made durable. Nothing was
        // sent in any case.
        const auto now = transaction_state_.find(request_id);
        const auto equivalent = transaction_state_.equivalentUnresolvedTransfer(request_id, true);
        out["ok"] = false;
        out["code"] = transaction_state_.isQuarantined(request_id) ||
                transaction_state_.executionUnsafe()
            ? "request_quarantined"
            : equivalent.has_value() ? "equivalent_transfer_unresolved"
            : now.has_value() && now->status == field::TransactionRequestStatus::Pending
                ? "persistence_failed"
                : "request_not_pending";
        if (equivalent.has_value())
            out["equivalentRequestId"] = *equivalent;
        return diagnosticDump("execute_transaction", out);
    }

    if (user_maximum) {
        // No dry run: it would sign. Immediately before the single
        // submission, an unsigned balance read confirms the sender still
        // covers amount + approved maximum. Nothing was sent, so a refusal
        // returns the request to Pending.
        logos::CallError balance_error;
        const std::string sender_balance =
            walletRuntime().lez_core.get_balance(request->account_id, true, &balance_error);
        const char* fee_error = !balance_error.ok() || sender_balance.empty()
            ? "balance_unavailable"
            : field::userMaximumReviewError(
                  *request, *request->user_maximum_review, sender_balance);
        const auto& approval = *request->user_maximum_review;
        if (!fee_error && approval.quote_nonce.empty())
            fee_error = "fee_review_required";
        if (!fee_error) {
            logos::CallError fresh_error;
            const auto fee_state = walletRuntime().lez_core.get_fee_state(&fresh_error);
            const auto fresh = fresh_error.ok()
                ? admittedPublicSendFee(*request, fee_state) : std::nullopt;
            if (!fresh || approval.quote_zone != verified_zone_id_ ||
                fresh->nonce != approval.quote_nonce)
                fee_error = "fee_review_changed";
            else if (std::stoull(fresh->height) < std::stoull(approval.fee_state_height))
                fee_error = "fee_state_regressed";
            else if (*field::detail::parseU128Decimal(fresh->reserve) >
                     *field::detail::parseU128Decimal(approval.max_fee))
                fee_error = "fee_exceeds_review";
        }
        if (!fee_error)
            fee_error = testnetGate();
        if (fee_error) {
            const bool restored =
                transaction_state_.abortUnsentExecution(request_id);
            out["ok"] = false;
            out["code"] = restored ? fee_error : "persistence_failed";
            if (!restored)
                out["status"] = "indeterminate";
            return diagnosticDump("execute_transaction", out);
        }
    } else {
        if(public_foreign) {
            auto modeled=foreignPrivatePublicFee(*request);
            if(!modeled||modeled->fee.gas_limit!=reviewed.fee.gas_limit||
               modeled->report.wire_bytes!=reviewed.report.wire_bytes||
               std::stoull(modeled->report.fee_state_height)<std::stoull(reviewed.report.fee_state_height)||
               !field::detail::decimalLessOrEqual(modeled->report.reserve_at_head,reviewed.fee.max_fee)) {
                const bool restored=transaction_state_.abortUnsentExecution(request_id);
                out["ok"]=false;out["code"]=restored?"fee_review_changed":"persistence_failed";
                if(!restored)out["status"]="indeterminate";
                return diagnosticDump("execute_transaction",out);
            }
        }
        logos::CallError refresh_error;
        const std::string refreshed =
            runEligibleTransfer(walletRuntime(), *eligible, pinned_fee_params, true, refresh_error);

        const field::RefreshClassification fresh =
            field::classifyRefreshOutcome(refresh_error.ok(), refreshed, reviewed);

        if (fresh.outcome == field::RefreshOutcome::Indeterminate) {
            // Unverified: possibly broadcast. Stays blocked; if even that
            // cannot be journaled, the durable Executing record and the
            // quarantine sidecar keep it blocked across a restart.
            if (!transaction_state_.markIndeterminate(request_id, refreshed) &&
                !transaction_state_.quarantine(request_id, refreshed))
                out["quarantine"] = "not_durable";
            out["ok"] = false;
            out["code"] = fresh.code;
            out["status"] = "indeterminate";
            out["requestId"] = request_id;
            return diagnosticDump("execute_transaction", out);
        }

        if (fresh.outcome == field::RefreshOutcome::NotSent) {
            // Provably nothing was sent: back to Pending for a new review.
            const bool restored =
                transaction_state_.abortUnsentExecution(request_id);
            out["ok"] = false;
            out["code"] = restored ? fresh.code : "persistence_failed";
            if (!fresh.reason.empty())
                out["reason"] = fresh.reason;
            if (!restored)
                out["status"] = "indeterminate";
            return diagnosticDump("execute_transaction", out);
        }

        // A proven dry run at the pinned fee: check the pinned terms are
        // unchanged, that the current reserve fits under the approved maximum
        // and that the sender can pay amount plus maximum fee. A balance read
        // sends nothing, so any refusal here returns the request to Pending.
        logos::CallError balance_error;
        // A private-source route pays amount and fee from the sender's
        // private balance.
        const std::string sender_balance =
            walletRuntime().lez_core.get_balance(request->account_id, !private_transfer, &balance_error);
        const char* fee_error = !balance_error.ok() || sender_balance.empty()
            ? "balance_unavailable"
            : field::publicFeeSafetyError(
                  *request, reviewed, *fresh.review, sender_balance, fee_policy);
        // Immediately before submission: the session must still hold its
        // live isolation checkpoint. The final dry run sent nothing, so a
        // revoked or stale authorization returns the request to Pending.
        if(!fee_error&&public_foreign&&(!field::validForeignPrivatePublicFundingShape(*fresh.review)||
            fresh.review->report.wire_bytes!=reviewed.report.wire_bytes))
            fee_error="fee_review_changed";
        if (!fee_error && shielding && !shieldingStateCurrent())
            fee_error = "shielding_accounts_unverified";
        if (!fee_error && private_transfer && !privateStateCurrent())
            fee_error = "private_accounts_unverified";
        if (!fee_error && private_transfer && !privateStateSynced())
            fee_error = "private_sync_stale";
        if (!fee_error && deshielding && !deshieldingRecipientAdmitted(*request))
            fee_error = "recipient_not_admitted";
        if (!fee_error)
            fee_error = testnetGate();
        if (fee_error) {
            const bool restored =
                transaction_state_.abortUnsentExecution(request_id);
            out["ok"] = false;
            out["code"] = restored ? fee_error : "persistence_failed";
            if (!restored)
                out["status"] = "indeterminate";
            return diagnosticDump("execute_transaction", out);
        }
    }

    logos::CallError error;
    const std::string lez_result = runEligibleTransfer(
        walletRuntime(), *eligible,
        pinned_fee_params,
        false, error);

    const field::ExecutionClassification outcome =
        field::classifyExecutionOutcome(error.ok(), lez_result);

    out["requestId"] = request_id;

    // If a result cannot be journaled, the request stays Executing on disk
    // and is recovered as indeterminate after a restart; never report it as
    // a clean failure the user might "fix" by sending again.
    if (outcome.outcome == field::ExecutionOutcome::Rejected) {
        const bool recorded =
            transaction_state_.markExecutionFailed(request_id, lez_result);
        out["ok"] = false;
        out["code"] = recorded ? "execution_failed" : "persistence_failed";
        out["status"] = recorded ? "failed" : "indeterminate";
        out["reason"] = outcome.reason;
        return diagnosticDump("execute_transaction", out);
    }

    if (outcome.outcome == field::ExecutionOutcome::Indeterminate) {
        const bool recorded =
            transaction_state_.markIndeterminate(request_id, lez_result);
        out["ok"] = false;
        out["code"] = recorded ? "execution_indeterminate" : "persistence_failed";
        out["status"] = "indeterminate";
        out["reason"] = outcome.reason;
        if (!outcome.tx_hash.empty())
            out["txHash"] = outcome.tx_hash;
        return diagnosticDump("execute_transaction", out);
    }

    // Accepted. A declared fee above the review cannot be undone; record it
    // as indeterminate so it needs explicit attention rather than "done".
    const auto submitted = nlohmann::json::parse(lez_result, nullptr, false);
    const nlohmann::json submitted_fee =
        submitted.is_object() && submitted.contains("fee")
            ? submitted["fee"] : nlohmann::json();
    const field::FeeCheck fee_check = user_maximum
        ? field::checkUserMaximumSubmittedFee(*request->user_maximum_review, submitted_fee)
        : field::checkSubmittedFee(reviewed, submitted_fee);

    if (fee_check != field::FeeCheck::Match) {
        const bool recorded =
            transaction_state_.markIndeterminate(request_id, lez_result);
        out["ok"] = false;
        out["code"] = recorded ? "submitted_fee_mismatch" : "persistence_failed";
        out["reason"] = field::feeCheckCode(fee_check);
        out["status"] = "indeterminate";
        out["txHash"] = outcome.tx_hash;
        return diagnosticDump("execute_transaction", out);
    }

    if (!transaction_state_.markSucceeded(request_id, lez_result)) {
        out["ok"] = false;
        out["code"] = "persistence_failed";
        out["status"] = "submitted";
        out["txHash"] = outcome.tx_hash;
        return diagnosticDump("execute_transaction", out);
    }

    out["ok"] = true;
    out["status"] = "submitted";
    out["txHash"] = outcome.tx_hash;
    return diagnosticDump("execute_transaction", out);
}

std::string FieldWalletModule::approval_approve_connection(
    const std::string& request_id, const std::string& account_id)
{
    if (auto refused = refuseIfNotOperational("approval_approve_connection"))
        return *refused;
    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("approval_approve_connection");
    if (!field::isTrustedApprovalCaller(logos::currentCaller()))
        return connectionRefusal("approval_not_authorized");
    if (!provider_state_.ready())
        return connectionRefusal("provider_not_ready");
    const auto context = connectionContext();
    if (!context.valid() || !field::validPermissionZone(context.zone_id) ||
        zone_bound_pending_reopen_)
        return connectionRefusal("wallet_not_ready");
    if (!field::validConnectionRequestId(request_id))
        return connectionRefusal("invalid_request");
    const auto request = connection_requests_.pending(request_id, context);
    if (!request)
        return connectionRefusal("request_not_found");
    if (!field::isAccountIdHex(account_id) ||
        !std::all_of(account_id.begin(), account_id.end(), [](char c) {
            return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        }))
        return connectionRefusal("invalid_account_id");
    const auto account_read = account_persistence_.read();
    if (!account_read.verified)
        return accountPersistenceRefusal("approval_approve_connection", account_read.status);
    logos::CallError inventory_error;
    const auto owned = loadOwnedAccounts(walletRuntime(), inventory_error, keycard_account_id_);
    if (!inventory_error.ok() || !owned)
        return connectionRefusal("account_inventory_unavailable");
    if (connectionContext() != context || zone_bound_pending_reopen_ ||
        !provider_state_.ready())
        return connectionRefusal("wallet_context_changed");
    const auto account = field::findOwnedAccount(*owned, account_id);
    // A private-access request is approved separately, for one of the
    // wallet's own software PRIVATE accounts, and only for an app that already
    // holds a public connection here (ProviderState::addPrivateAccess).
    const bool private_access = field::privateAccessRequest(request->capabilities);
    const auto wanted_kind = private_access ? field::AccountKind::Private
                                            : field::AccountKind::Public;
    if (!account || account->account_kind != wanted_kind ||
        account_id == keycard_account_id_ ||
        resolveSigningSource(walletRuntime(), account_id,
            wanted_kind, keycard_account_id_) !=
            field::SigningSource::Software)
        return connectionRefusal(private_access ? "account_not_private_owned"
                                                : "account_not_public_owned");
    if (connectionContext() != context || zone_bound_pending_reopen_ ||
        !provider_state_.ready())
        return connectionRefusal("wallet_context_changed");
    auto next_requests = connection_requests_;
    if (!next_requests.finish(request_id, context, field::ConnectionStatus::Approved))
        return connectionRefusal("request_not_found");
    const bool granted = private_access
        ? provider_state_.addPrivateAccess(request->caller_key, account_id,
              request->capabilities, context.wallet_scope, context.zone_id)
        : provider_state_.replaceConnection(request->caller_key, account_id,
              request->capabilities, context.wallet_scope, context.zone_id);
    if (!granted)
        return connectionRefusal(private_access ? "public_connection_required"
                                                : "permission_update_failed");
    connection_requests_ = std::move(next_requests);
    return nlohmann::json{{"ok", true}, {"requestId", request_id},
        {"status", "approved"}, {"accountId", account_id},
        {"accountKind", private_access ? "private" : "public"},
        {"capabilities", connectionCapabilities(request->capabilities)}}.dump();
}

// Retired: this endpoint created zone-less grants. Approvals go through
// approval_approve_connection, which binds the verified zone, wallet, account
// and app. Nothing is granted here.
std::string FieldWalletModule::approval_grant_request(
    const std::string& caller_key,
    const std::string& account_id,
    const std::string& account_kind,
    const std::string& capability)
{
    if (auto refused = refuseIfNotOperational("approval_grant_request"))
        return *refused;
    (void)caller_key; (void)account_id; (void)account_kind; (void)capability;
    if (!field::isTrustedApprovalCaller(logos::currentCaller()))
        return connectionRefusal("approval_not_authorized");
    return connectionRefusal("legacy_grant_retired");
}

std::string FieldWalletModule::approval_revoke(
    const std::string& module_name,
    const std::string& module_instance,
    const std::string& account_id)
{
    if (auto refused = refuseIfNotOperational("approval_revoke"))
        return *refused;

    field::ExclusiveOperation exclusive(transaction_state_);
    if (!exclusive.acquired())
        return operationInProgressRefusal("approval_revoke");

    nlohmann::json out;

    if (!provider_state_.ready()) {
        out["ok"] = false;
        out["code"] = "provider_not_ready";
        return out.dump();
    }

    const logos::LogosCaller caller =
        logos::currentCaller();

    if (!field::isTrustedApprovalCaller(caller)) {
        out["ok"] = false;
        out["code"] = "approval_not_authorized";
        return out.dump();
    }

    if (module_name.empty() || account_id.empty()) {
        out["ok"] = false;
        out["code"] = "invalid_request";
        return out.dump();
    }

    logos::LogosCaller target;
    target.kind = logos::CallerKind::Module;
    target.name = module_name;
    target.instance = module_instance;

    if (!field::isDappCallerEligible(target)) {
        out["ok"] = false;
        out["code"] = "invalid_target";
        return out.dump();
    }

    const auto target_key =
        field::callerKey(target);

    if (!target_key.has_value()) {
        out["ok"] = false;
        out["code"] = "invalid_target";
        return out.dump();
    }

    // Grants are bound to the verified zone; revoke that one.
    if (!field::validPermissionZone(verified_zone_id_) ||
        zone_bound_pending_reopen_) {
        out["ok"] = false;
        out["code"] = "wallet_not_ready";
        return out.dump();
    }

    if (!provider_state_.revokePermission(
            *target_key,
            account_id,
            activeWalletScope(),
            verified_zone_id_)) {
        out["ok"] = false;
        // Not saved: provider access is now blocked for this session, and
        // the revocation must be repeated after a restart.
        out["code"] = provider_state_.ready()
            ? "permission_update_failed"
            : "permission_revocation_not_saved";
        return out.dump();
    }

    out["ok"] = true;
    return out.dump();
}
