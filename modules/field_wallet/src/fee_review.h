#pragma once

// Gate 4 fee review for LEZ v0.4.1 native transfers (lez_core 0.8.0).
//
// Upstream contract (lez_core_ffi_marshalling.cpp, core_ffi.h):
// - fee_params_json keys: gas_limit, tip, headroom_blocks (u64), max_fee
//   (u128) as decimal strings or numbers; payer, refund_to as base58 or hex
//   account ids; payer_is_public, allow_revert (bool). Unknown keys are
//   rejected. payer/payer_is_public/refund_to apply to privacy-preserving
//   sends only; a public transaction pays from its signer.
// - Result: {success, tx_hash, error, is_dry_run, dry_run, fee}. A dry run
//   has an empty tx_hash. `fee` is public {kind, payer, gas_limit, tip,
//   max_fee} or private {kind, payer, reserve, tip, refund_to|null}. A
//   privacy-preserving send may declare either kind.
// - Report fields marked "Public" (fee_at_head, reserve_at_head,
//   revert_reason) are zero/null for private fees and vice versa
//   (headroom_*, claims, swept). The sequencer rejects a public max_fee
//   below reserve_at_head. A reverted public action still pays its fee.
//
// Flow (execution stays behind zone binding):
//   1. parseFeeReview(dry run result) -> FeeReview, stored with the request.
//   2. Show maxCharge() (public max_fee / private reserve) and fee_at_head.
//   3. Before submitting: dry run again and checkFreshReview(stored, fresh).
//   4. Submit with pinnedFeeParamsJson(stored, route); checkSubmittedFee().
//   5. classifyExecutionOutcome(); Indeterminate is never retried.

#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

namespace field {

enum class FeeKind { Public, Private };

// Which kind of LEZ transaction carries the transfer.
enum class TransferRoute {
    PublicTransaction,   // transfer_public
    PrivacyPreserving,   // transfer_deshielded / _shielded_owned / _private_owned
    PublicPendingCredit, // bound foreign private recipient, public sender
};

struct DeclaredFee {
    FeeKind kind = FeeKind::Public;
    std::string payer;
    std::string tip;
    std::string gas_limit;   // public only
    std::string max_fee;     // public only
    std::string reserve;     // private only
    std::string refund_to;   // private only; empty when null
};

struct DryRunReport {
    std::string fee_state_height;   // empty if absent
    std::string fee_at_head;
    std::string reserve_at_head;
    std::string headroom_blocks;
    std::string headroom_reserve;
    std::string cycles;
    std::string wire_bytes;
    // Optional quote context from this very dry run; not journaled or used
    // for execution. Missing data means next-block coverage is unknown.
    std::string base_fee_exec, base_fee_stor;
    std::string next_base_fee_exec_ceiling, next_base_fee_stor_ceiling;
};

struct FeeReview {
    DeclaredFee fee;
    DryRunReport report;
};

enum class FeeReviewError {
    None,
    InvalidPayload,
    NotDryRun,
    CarriesTransactionHash,
    DryRunFailed,
    MissingFee,
    InvalidFee,
    CapBelowReserve,
    MissingReport,
    WouldRevert,
};

inline const char* feeReviewErrorCode(FeeReviewError error)
{
    switch (error) {
    case FeeReviewError::None: return "";
    case FeeReviewError::InvalidPayload: return "fee_review_invalid_payload";
    case FeeReviewError::NotDryRun: return "fee_review_not_dry_run";
    case FeeReviewError::CarriesTransactionHash: return "fee_review_has_tx_hash";
    case FeeReviewError::DryRunFailed: return "fee_review_dry_run_failed";
    case FeeReviewError::MissingFee: return "fee_review_missing_fee";
    case FeeReviewError::InvalidFee: return "fee_review_invalid_fee";
    case FeeReviewError::CapBelowReserve: return "fee_review_cap_below_reserve";
    case FeeReviewError::MissingReport: return "fee_review_missing_report";
    case FeeReviewError::WouldRevert: return "fee_review_would_revert";
    }
    return "fee_review_invalid_payload";
}

namespace detail {

// LEZ Core's canonical text for a 32-byte account id (Bitcoin alphabet,
// one '1' per leading zero byte), as it writes a declared fee's payer.
inline std::optional<std::string> base58AccountId(const std::string& hex64)
{
    static const char kAlphabet[] =
        "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";
    if (hex64.size() != 64)
        return std::nullopt;
    std::vector<unsigned char> bytes;
    for (std::size_t i = 0; i < 64; i += 2) {
        unsigned value = 0;
        for (std::size_t j = i; j < i + 2; ++j) {
            const char c = hex64[j];
            unsigned digit;
            if (c >= '0' && c <= '9') digit = static_cast<unsigned>(c - '0');
            else if (c >= 'a' && c <= 'f') digit = static_cast<unsigned>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') digit = static_cast<unsigned>(c - 'A' + 10);
            else return std::nullopt;
            value = value * 16 + digit;
        }
        bytes.push_back(static_cast<unsigned char>(value));
    }
    std::size_t zeros = 0;
    while (zeros < bytes.size() && bytes[zeros] == 0)
        ++zeros;
    std::vector<unsigned char> digits;   // base 58, least significant first
    for (const unsigned char b : bytes) {
        unsigned carry = b;
        for (auto& d : digits) {
            carry += static_cast<unsigned>(d) * 256;
            d = static_cast<unsigned char>(carry % 58);
            carry /= 58;
        }
        while (carry > 0) {
            digits.push_back(static_cast<unsigned char>(carry % 58));
            carry /= 58;
        }
    }
    std::string out(zeros, '1');
    for (auto it = digits.rbegin(); it != digits.rend(); ++it)
        out += kAlphabet[*it];
    return out;
}


inline bool decimalWithin(const std::string& value, const char* max)
{
    const std::string limit(max);
    if (value.empty() || value.size() > limit.size())
        return false;
    for (const char c : value) {
        if (c < '0' || c > '9')
            return false;
    }
    // Leading zeros would break length-based comparison; upstream emits none.
    if (value.size() > 1 && value[0] == '0')
        return false;
    return value.size() < limit.size() || value <= limit;
}

inline bool decimalLessOrEqual(const std::string& a, const std::string& b)
{
    if (a.size() != b.size())
        return a.size() < b.size();
    return a <= b;
}

} // namespace detail

// Canonical unsigned decimals within upstream's integer widths.
inline bool isU64Decimal(const std::string& value)
{
    return detail::decimalWithin(value, "18446744073709551615");
}

inline bool isU128Decimal(const std::string& value)
{
    return detail::decimalWithin(value, "340282366920938463463374607431768211455");
}

namespace detail {

inline bool read(const nlohmann::json& obj, const char* key, std::string& out,
                 bool (*valid)(const std::string&))
{
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_string() || !valid(it->get<std::string>()))
        return false;
    out = it->get<std::string>();
    return true;
}

inline bool isAccountText(const std::string& value)
{
    if (value.empty() || value.size() > 64)
        return false;
    for (const char c : value) {
        const bool alnum = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') ||
                           (c >= 'A' && c <= 'Z');
        if (!alnum)
            return false;
    }
    return true;
}

inline std::optional<DeclaredFee> parseDeclaredFee(const nlohmann::json& fee)
{
    if (!fee.is_object())
        return std::nullopt;

    DeclaredFee out;
    const auto kind = fee.find("kind");
    if (kind == fee.end() || !kind->is_string())
        return std::nullopt;

    if (!read(fee, "payer", out.payer, isAccountText) ||
        !read(fee, "tip", out.tip, isU64Decimal))
        return std::nullopt;

    if (*kind == "public") {
        out.kind = FeeKind::Public;
        if (!read(fee, "gas_limit", out.gas_limit, isU64Decimal) ||
            !read(fee, "max_fee", out.max_fee, isU128Decimal))
            return std::nullopt;
        return out;
    }

    if (*kind == "private") {
        out.kind = FeeKind::Private;
        if (!read(fee, "reserve", out.reserve, isU128Decimal))
            return std::nullopt;
        const auto refund = fee.find("refund_to");
        if (refund != fee.end() && !refund->is_null()) {
            if (!refund->is_string() || !isAccountText(refund->get<std::string>()))
                return std::nullopt;
            out.refund_to = refund->get<std::string>();
        }
        return out;
    }

    return std::nullopt;
}

} // namespace detail

struct FeeReviewResult {
    std::optional<FeeReview> review;
    FeeReviewError error = FeeReviewError::InvalidPayload;
    // Set with DryRunFailed: a specific code from lez_core's FFI error.
    std::string detail_code;
};

// lez_core reports operation failures as "<op>: wallet FFI error <n>"
// (FfiOperationError, lez/core_ffi/src/error.rs).
inline std::optional<int> lezFfiErrorNumber(const std::string& error)
{
    static const std::string marker = "wallet FFI error ";
    const auto at = error.rfind(marker);
    if (at == std::string::npos)
        return std::nullopt;
    const std::string digits = error.substr(at + marker.size());
    if (digits.empty() || digits.size() > 3)
        return std::nullopt;
    for (const char c : digits) {
        if (c < '0' || c > '9')
            return std::nullopt;
    }
    return std::stoi(digits);
}

inline std::string dryRunFailureCode(const std::string& error)
{
    switch (lezFfiErrorNumber(error).value_or(-1)) {
    case 8: return "fee_review_network_error";
    case 10: return "fee_review_account_not_found";
    case 11: return "fee_review_key_not_found";
    case 12: return "fee_review_insufficient_funds";
    case 21: return "fee_review_payer_cannot_fund";
    case 26: return "fee_review_would_revert";
    default: return "fee_review_dry_run_failed";
    }
}

// A simulated revert is generic unless its reason carries the text of LEZ
// v0.4.1's UnadmittedPublicActor error ("A delivery named {actor:?}, whose
// account is declared public but not admitted",
// lee/state_machine/core/src/execution_state.rs:257), which the wallet copies
// into revert_reason (lez/wallet/src/lib.rs:285-292). The error names some
// public actor of the transaction that is not admitted; it does not by itself
// identify which account (recipient, fee payer or another actor), so the code
// stays neutral. Any other reason stays fee_review_would_revert.
inline std::string revertDetailCode(const std::string& reason)
{
    static const std::string kUnadmitted = "whose account is declared public but not admitted";
    return reason.find(kUnadmitted) != std::string::npos
        ? std::string("fee_review_public_actor_not_admitted") : std::string();
}

inline FeeReviewResult parseFeeReview(const std::string& payload)
{
    const auto doc = nlohmann::json::parse(payload, nullptr, false);
    if (doc.is_discarded() || !doc.is_object())
        return {std::nullopt, FeeReviewError::InvalidPayload, {}};

    const auto tx_hash = doc.find("tx_hash");
    if (tx_hash == doc.end() || !tx_hash->is_string())
        return {std::nullopt, FeeReviewError::InvalidPayload, {}};
    if (!tx_hash->get<std::string>().empty())
        return {std::nullopt, FeeReviewError::CarriesTransactionHash, {}};

    // On failure lez_core returns is_dry_run=false, dry_run=null, fee=null
    // and the error, so failure is checked before the dry-run flag.
    const auto success = doc.find("success");
    const auto error = doc.find("error");
    if (success == doc.end() || !success->is_boolean() ||
        error == doc.end() || !error->is_string())
        return {std::nullopt, FeeReviewError::InvalidPayload, {}};
    if (!success->get<bool>() || !error->get<std::string>().empty())
        return {std::nullopt, FeeReviewError::DryRunFailed,
                dryRunFailureCode(error->get<std::string>())};

    const auto is_dry_run = doc.find("is_dry_run");
    if (is_dry_run == doc.end() || !is_dry_run->is_boolean() || !is_dry_run->get<bool>())
        return {std::nullopt, FeeReviewError::NotDryRun, {}};

    const auto fee = doc.find("fee");
    if (fee == doc.end() || fee->is_null())
        return {std::nullopt, FeeReviewError::MissingFee, {}};
    auto declared = detail::parseDeclaredFee(*fee);
    if (!declared.has_value())
        return {std::nullopt, FeeReviewError::InvalidFee, {}};

    const auto report = doc.find("dry_run");
    if (report == doc.end() || !report->is_object())
        return {std::nullopt, FeeReviewError::MissingReport, {}};

    DryRunReport parsed;
    if (!detail::read(*report, "fee_at_head", parsed.fee_at_head, isU128Decimal) ||
        !detail::read(*report, "reserve_at_head", parsed.reserve_at_head, isU128Decimal) ||
        !detail::read(*report, "headroom_blocks", parsed.headroom_blocks, isU64Decimal) ||
        !detail::read(*report, "headroom_reserve", parsed.headroom_reserve, isU128Decimal) ||
        !detail::read(*report, "cycles", parsed.cycles, isU64Decimal) ||
        !detail::read(*report, "wire_bytes", parsed.wire_bytes, isU64Decimal))
        return {std::nullopt, FeeReviewError::MissingReport, {}};

    const auto state = report->find("fee_state");
    if (state != report->end() && state->is_object()) {
        detail::read(*state, "height", parsed.fee_state_height, isU64Decimal);
        detail::read(*state, "base_fee_exec", parsed.base_fee_exec, isU64Decimal);
        detail::read(*state, "base_fee_stor", parsed.base_fee_stor, isU64Decimal);
        detail::read(*state, "next_base_fee_exec_ceiling", parsed.next_base_fee_exec_ceiling, isU64Decimal);
        detail::read(*state, "next_base_fee_stor_ceiling", parsed.next_base_fee_stor_ceiling, isU64Decimal);
    }

    const auto revert = report->find("revert_reason");
    if (revert == report->end() || !(revert->is_null() || revert->is_string()))
        return {std::nullopt, FeeReviewError::MissingReport, {}};
    if (revert->is_string())
        return {std::nullopt, FeeReviewError::WouldRevert,
                revertDetailCode(revert->get<std::string>())};

    if (declared->kind == FeeKind::Public &&
        !detail::decimalLessOrEqual(parsed.reserve_at_head, declared->max_fee))
        return {std::nullopt, FeeReviewError::CapBelowReserve, {}};

    return {FeeReview{*declared, parsed}, FeeReviewError::None, {}};
}

// The most the payer can be charged: public max_fee (which includes the tip,
// LEZ 3478211 lez/wallet/src/fees.rs FeeParams::max_fee), private reserve.
inline const std::string& maxCharge(const FeeReview& review)
{
    return review.fee.kind == FeeKind::Public ? review.fee.max_fee : review.fee.reserve;
}

// LEZ FFI 54e5ce95b: publicly paid privacy transactions add
// fee_core::market::PRIVATE_VERIFY_GAS to the supplied execution limit.
// The reviewed declaration already includes that overhead.
inline constexpr unsigned long long kPrivateVerifyGas = 409764ULL;

// fee_params_json that pins the reviewed fee for submission.
// Empty means the reviewed gas declaration cannot be pinned safely.
inline std::string pinnedFeeParamsJson(const FeeReview& review, TransferRoute route)
{
    const DeclaredFee& fee = review.fee;
    nlohmann::json params = {{"tip", fee.tip}};

    if (fee.kind == FeeKind::Public) {
        if (route == TransferRoute::PublicPendingCredit && fee.gas_limit != "0") return {};
        if (route == TransferRoute::PrivacyPreserving) {
            if (!isU64Decimal(fee.gas_limit))
                return {};

            const auto total = std::stoull(fee.gas_limit);
            if (total < kPrivateVerifyGas)
                return {};

            params["gas_limit"] =
                std::to_string(total - kPrivateVerifyGas);
        } else {
            params["gas_limit"] = fee.gas_limit;
        }

        params["max_fee"] = fee.max_fee;
    } else {
        params["headroom_blocks"] = review.report.headroom_blocks;
        if (!fee.refund_to.empty())
            params["refund_to"] = fee.refund_to;
    }

    // Payer selection exists only for privacy-preserving sends.
    if (route == TransferRoute::PrivacyPreserving || route == TransferRoute::PublicPendingCredit) {
        params["payer"] = fee.payer;
        params["payer_is_public"] = fee.kind == FeeKind::Public;
    }

    return params.dump();
}

enum class FeeCheck {
    Match,
    MissingFee,
    KindChanged,
    PayerChanged,
    TipChanged,
    GasLimitChanged,
    RefundChanged,
    ChargeExceedsReview,
};

inline const char* feeCheckCode(FeeCheck check)
{
    switch (check) {
    case FeeCheck::Match: return "";
    case FeeCheck::MissingFee: return "fee_missing";
    case FeeCheck::KindChanged: return "fee_kind_changed";
    case FeeCheck::PayerChanged: return "fee_payer_changed";
    case FeeCheck::TipChanged: return "fee_tip_changed";
    case FeeCheck::GasLimitChanged: return "fee_gas_limit_changed";
    case FeeCheck::RefundChanged: return "fee_refund_changed";
    case FeeCheck::ChargeExceedsReview: return "fee_exceeds_review";
    }
    return "fee_missing";
}

// `candidate` may only match or lower the reviewed fee: same kind, payer,
// tip, gas limit and refund target, chargeable maximum no higher.
inline FeeCheck compareDeclaredFees(const DeclaredFee& reviewed, const DeclaredFee& candidate)
{
    if (candidate.kind != reviewed.kind)
        return FeeCheck::KindChanged;
    if (candidate.payer != reviewed.payer)
        return FeeCheck::PayerChanged;
    if (candidate.tip != reviewed.tip)
        return FeeCheck::TipChanged;

    if (reviewed.kind == FeeKind::Public) {
        if (candidate.gas_limit != reviewed.gas_limit)
            return FeeCheck::GasLimitChanged;
        if (!detail::decimalLessOrEqual(candidate.max_fee, reviewed.max_fee))
            return FeeCheck::ChargeExceedsReview;
    } else {
        if (candidate.refund_to != reviewed.refund_to)
            return FeeCheck::RefundChanged;
        if (!detail::decimalLessOrEqual(candidate.reserve, reviewed.reserve))
            return FeeCheck::ChargeExceedsReview;
    }

    return FeeCheck::Match;
}

// The fee LEZ declared in a submission result's `fee` field.
inline FeeCheck checkSubmittedFee(const FeeReview& review, const nlohmann::json& submitted_fee)
{
    const auto declared = detail::parseDeclaredFee(submitted_fee);
    if (!declared.has_value())
        return FeeCheck::MissingFee;
    return compareDeclaredFees(review.fee, *declared);
}

// A fresh dry run taken just before submission must not exceed the stored
// review. Callers re-review (and re-confirm with the user) on any mismatch.
inline FeeCheck checkFreshReview(const FeeReview& stored, const FeeReview& fresh)
{
    return compareDeclaredFees(stored.fee, fresh.fee);
}

// Public Send review without signing. Official LEZ Core 0.8.1 has no unsigned
// per-transaction quote: its public dry run signs the transaction with the
// payer's key before returning the report (lez wallet lib.rs,
// WitnessSet::sign before the dry-run return). Field therefore runs no dry
// run before approval. The user chooses the maximum fee, which is declared
// as max_fee at the single submission; LEZ measures gas without signing,
// signs once, and the sequencer refuses admission when the reserve at head
// is above max_fee (lez programs/fee/core/src/validity.rs). The network never
// charges more than the declared max_fee.
inline constexpr const char* kNetworkFeeEstimateUnavailable =
    "official_core_quote_signs_transaction";

struct UserMaximumReview {
    std::string payer;              // canonical Base58 id of the sender
    std::string max_fee;            // u128 decimal, nonzero: the approved maximum
    std::string fee_state_height;   // from get_fee_state at review (unsigned read)
    std::string quote_nonce;        // optional admitted-model sender nonce
    std::string quote_zone;         // optional admitted-model verified zone
};

inline bool isUserMaximumFee(const std::string& value)
{
    return isU128Decimal(value) && value != "0";
}

inline bool userMaximumReviewValid(const UserMaximumReview& review)
{
    return detail::isAccountText(review.payer) && isUserMaximumFee(review.max_fee) &&
           isU64Decimal(review.fee_state_height) &&
           ((review.quote_nonce.empty() && review.quote_zone.empty()) ||
            (isU128Decimal(review.quote_nonce) && detail::isAccountText(review.quote_zone)));
}

// The only fee parameters of the submission: the approved maximum and a zero
// tip. No gas limit: LEZ measures it without signing, within its own cap.
inline std::string userMaximumFeeParamsJson(const UserMaximumReview& review)
{
    return nlohmann::json{{"max_fee", review.max_fee}, {"tip", "0"}}.dump();
}

// The fee LEZ declared in the submission result must be exactly the approved
// terms: a public fee paid by the sender, zero tip, max_fee equal to the
// approved maximum. The gas limit is LEZ's measured value.
inline FeeCheck checkUserMaximumSubmittedFee(
    const UserMaximumReview& review, const nlohmann::json& submitted_fee)
{
    const auto declared = detail::parseDeclaredFee(submitted_fee);
    if (!declared.has_value())
        return FeeCheck::MissingFee;
    if (declared->kind != FeeKind::Public)
        return FeeCheck::KindChanged;
    if (declared->payer != review.payer)
        return FeeCheck::PayerChanged;
    if (declared->tip != "0")
        return FeeCheck::TipChanged;
    if (declared->max_fee != review.max_fee)
        return FeeCheck::ChargeExceedsReview;
    return FeeCheck::Match;
}

inline nlohmann::json userMaximumReviewToJson(const UserMaximumReview& review)
{
    nlohmann::json out = {{"payer", review.payer}, {"max_fee", review.max_fee},
                          {"fee_state_height", review.fee_state_height}};
    if (!review.quote_nonce.empty()) {
        out["quote_nonce"] = review.quote_nonce;
        out["quote_zone"] = review.quote_zone;
    }
    return out;
}

inline std::optional<UserMaximumReview> userMaximumReviewFromJson(const nlohmann::json& value)
{
    if (!value.is_object() || (value.size() != 3 && value.size() != 5))
        return std::nullopt;
    UserMaximumReview review;
    if (!detail::read(value, "payer", review.payer, detail::isAccountText) ||
        !detail::read(value, "max_fee", review.max_fee, isUserMaximumFee) ||
        !detail::read(value, "fee_state_height", review.fee_state_height, isU64Decimal))
        return std::nullopt;
    if (value.size() == 5 &&
        (!detail::read(value, "quote_nonce", review.quote_nonce, isU128Decimal)
         || !detail::read(value, "quote_zone", review.quote_zone, detail::isAccountText)))
        return std::nullopt;
    return review;
}

// Journal persistence.
inline nlohmann::json feeReviewToJson(const FeeReview& review)
{
    const DeclaredFee& f = review.fee;
    const DryRunReport& r = review.report;
    nlohmann::json fee = {{"kind", f.kind == FeeKind::Public ? "public" : "private"},
                          {"payer", f.payer}, {"tip", f.tip}};
    if (f.kind == FeeKind::Public) {
        fee["gas_limit"] = f.gas_limit;
        fee["max_fee"] = f.max_fee;
    } else {
        fee["reserve"] = f.reserve;
        fee["refund_to"] = f.refund_to.empty() ? nlohmann::json(nullptr) : nlohmann::json(f.refund_to);
    }
    return {
        {"fee", fee},
        {"report", {{"fee_state_height", r.fee_state_height}, {"fee_at_head", r.fee_at_head},
                    {"reserve_at_head", r.reserve_at_head}, {"headroom_blocks", r.headroom_blocks},
                    {"headroom_reserve", r.headroom_reserve}, {"cycles", r.cycles},
                    {"wire_bytes", r.wire_bytes}}},
    };
}

inline std::optional<FeeReview> feeReviewFromJson(const nlohmann::json& value)
{
    if (!value.is_object() || !value.contains("fee") || !value.contains("report") ||
        !value["report"].is_object())
        return std::nullopt;

    const auto fee = detail::parseDeclaredFee(value["fee"]);
    if (!fee.has_value())
        return std::nullopt;

    const nlohmann::json& r = value["report"];
    DryRunReport report;
    if (!detail::read(r, "fee_at_head", report.fee_at_head, isU128Decimal) ||
        !detail::read(r, "reserve_at_head", report.reserve_at_head, isU128Decimal) ||
        !detail::read(r, "headroom_blocks", report.headroom_blocks, isU64Decimal) ||
        !detail::read(r, "headroom_reserve", report.headroom_reserve, isU128Decimal) ||
        !detail::read(r, "cycles", report.cycles, isU64Decimal) ||
        !detail::read(r, "wire_bytes", report.wire_bytes, isU64Decimal))
        return std::nullopt;

    const auto height = r.find("fee_state_height");
    if (height == r.end() || !height->is_string())
        return std::nullopt;
    if (!height->get<std::string>().empty() && !isU64Decimal(height->get<std::string>()))
        return std::nullopt;
    report.fee_state_height = height->get<std::string>();

    if (fee->kind == FeeKind::Public &&
        !detail::decimalLessOrEqual(report.reserve_at_head, fee->max_fee))
        return std::nullopt;

    return FeeReview{*fee, report};
}

enum class ExecutionOutcome {
    Accepted,       // broadcast with a hash; awaiting confirmation
    Rejected,       // definitely not broadcast
    Indeterminate,  // may or may not be on chain; never retried automatically
};

struct ExecutionClassification {
    ExecutionOutcome outcome = ExecutionOutcome::Indeterminate;
    std::string tx_hash;
    std::string reason;
};

// Match the exact hash format accepted by transaction polling.
inline bool isCanonicalTxHash(const std::string& hash)
{
    if (hash.size() != 64)
        return false;
    for (const char c : hash) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') ||
              (c >= 'A' && c <= 'F')))
            return false;
    }
    return true;
}

// Classify a submission (dry_run = false) result.
inline ExecutionClassification classifyExecutionOutcome(bool transport_ok, const std::string& payload)
{
    if (!transport_ok || payload.empty())
        return {ExecutionOutcome::Indeterminate, "", "transport_error"};

    const auto doc = nlohmann::json::parse(payload, nullptr, false);
    if (doc.is_discarded() || !doc.is_object() ||
        !doc.contains("success") || !doc["success"].is_boolean() ||
        !doc.contains("tx_hash") || !doc["tx_hash"].is_string() ||
        !doc.contains("error") || !doc["error"].is_string())
        return {ExecutionOutcome::Indeterminate, "", "invalid_result"};

    const bool success = doc["success"].get<bool>();
    const std::string tx_hash = doc["tx_hash"].get<std::string>();
    const std::string error = doc["error"].get<std::string>();
    // Preserve a valid hash for reconciliation even when the outcome is
    // ambiguous, but never expose a malformed hash as a transaction ID.
    if (!tx_hash.empty() && !isCanonicalTxHash(tx_hash))
        return {ExecutionOutcome::Indeterminate, "", "invalid_result"};

    const auto dry = doc.find("is_dry_run");
    if (dry == doc.end() || !dry->is_boolean())
        return {ExecutionOutcome::Indeterminate, tx_hash, "invalid_result"};

    if (dry->get<bool>()) {
        if (tx_hash.empty())
            return {ExecutionOutcome::Rejected, "", "dry_run_result_on_submit"};
        return {ExecutionOutcome::Indeterminate, tx_hash, "dry_run_with_tx_hash"};
    }

    if (success && !tx_hash.empty() && error.empty())
        return {ExecutionOutcome::Accepted, tx_hash, ""};

    // A failed submit is "not sent" only for errors lez_core raises locally,
    // before a transaction is signed or anything reaches the sequencer.
    // Everything else is unverified and stays indeterminate, never retried:
    // network (8), storage, internal (99), unknown errors, and also
    // InsufficientFunds (12) and PayerCannotFund (21), which can come from
    // the sequencer's side of a send whose outcome Field cannot verify.
    if (!success && tx_hash.empty() && !error.empty()) {
        switch (lezFfiErrorNumber(error).value_or(-1)) {
        case 10:   // AccountNotFound (local lookup)
        case 11:   // KeyNotFound (local lookup)
        case 25:   // WrongPassword (local unlock)
        case 26:   // WouldRevert (local simulation)
            return {ExecutionOutcome::Rejected, "", "lez_error"};
        default:
            return {ExecutionOutcome::Indeterminate, "", "submit_error_may_have_sent"};
        }
    }

    return {ExecutionOutcome::Indeterminate, tx_hash, "ambiguous_result"};
}

// The final fee re-check before submission is a dry run made while the
// request is already durably Executing (the safety barrier). Its result
// decides whether the request can return to Pending (provably nothing was
// sent), may proceed to submission, or must stay blocked as indeterminate.
enum class RefreshOutcome {
    Proceed,        // a well-formed dry run (for a re-check: unchanged-or-lower fee)
    NotSent,        // provably not broadcast; the request may return to Pending
    Indeterminate,  // unverified: may have been broadcast; never retried
};

struct RefreshClassification {
    RefreshOutcome outcome = RefreshOutcome::Indeterminate;
    std::string code;                 // refusal or reason code
    std::optional<FeeReview> review;  // set for Proceed
    std::string reason;               // which fee field changed, if any
};

// Classifies one dry run made while the request is durably Executing:
// Proceed (a well-formed dry run review), NotSent (provably not broadcast)
// or Indeterminate (unverified). `unverified_code` names the latter.
inline RefreshClassification classifyDryRunOutcome(
    bool transport_ok,
    const std::string& payload,
    const char* unverified_code)
{
    if (!transport_ok || payload.empty())
        return {RefreshOutcome::Indeterminate, unverified_code, std::nullopt, {}};

    const FeeReviewResult fresh = parseFeeReview(payload);

    switch (fresh.error) {
    case FeeReviewError::None:
        break;
    // No proof that this was a dry run, or evidence of a transaction.
    case FeeReviewError::InvalidPayload:
    case FeeReviewError::NotDryRun:
    case FeeReviewError::CarriesTransactionHash:
        return {RefreshOutcome::Indeterminate,
                fresh.error == FeeReviewError::CarriesTransactionHash
                    ? "dry_run_returned_tx_hash"
                    : unverified_code,
                std::nullopt, {}};
    // A failed dry run is not sent only for errors lez_core raises locally
    // before contacting the network; anything else is unverified.
    case FeeReviewError::DryRunFailed: {
        const auto doc = nlohmann::json::parse(payload, nullptr, false);
        const std::string error =
            doc.is_object() && doc.contains("error") && doc["error"].is_string()
                ? doc["error"].get<std::string>() : std::string();
        switch (lezFfiErrorNumber(error).value_or(-1)) {
        case 10: case 11: case 12: case 25: case 26:
            return {RefreshOutcome::NotSent, fresh.detail_code, std::nullopt, {}};
        default:
            return {RefreshOutcome::Indeterminate, unverified_code, std::nullopt, {}};
        }
    }
    // The response is a dry run (is_dry_run true, no hash) that Field could
    // not accept as a review: nothing was sent.
    case FeeReviewError::MissingFee:
    case FeeReviewError::InvalidFee:
    case FeeReviewError::CapBelowReserve:
    case FeeReviewError::MissingReport:
    case FeeReviewError::WouldRevert:
        return {RefreshOutcome::NotSent,
                fresh.detail_code.empty() ? std::string(feeReviewErrorCode(fresh.error))
                                          : fresh.detail_code,
                std::nullopt, {}};
    }

    if (!fresh.review.has_value())
        return {RefreshOutcome::Indeterminate, unverified_code, std::nullopt, {}};

    return {RefreshOutcome::Proceed, "", fresh.review, {}};
}

// The initial fee preview (wallet_review_transfer).
inline RefreshClassification classifyPreviewOutcome(
    bool transport_ok,
    const std::string& payload)
{
    return classifyDryRunOutcome(transport_ok, payload, "fee_review_unverified");
}

// The final fee re-check before submission, against the stored review.
inline RefreshClassification classifyRefreshOutcome(
    bool transport_ok,
    const std::string& payload,
    const FeeReview& reviewed)
{
    RefreshClassification fresh =
        classifyDryRunOutcome(transport_ok, payload, "fee_review_refresh_unverified");
    if (fresh.outcome != RefreshOutcome::Proceed)
        return fresh;

    const FeeCheck changed = checkFreshReview(reviewed, *fresh.review);
    if (changed != FeeCheck::Match)
        return {RefreshOutcome::NotSent, "fee_review_changed", std::nullopt, feeCheckCode(changed)};

    return fresh;
}

// fee_params_json for the initial preview of a public native transfer: the
// tip is pinned to zero (public fees must carry none); gas limit and maximum
// fee are left for the dry run to measure and are pinned from the review at
// execution.
inline std::string publicPreviewFeeParamsJson()
{
    return nlohmann::json{{"tip", "0"}}.dump();
}

} // namespace field
