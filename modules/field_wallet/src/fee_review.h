#pragma once

// Gate 4 fee review for LEZ v0.4.1 native transfers.
//
// Flow (not yet wired into execution, which stays behind zone binding):
//   1. Dry run the exact transfer (`dry_run = true`) and parse it with
//      parseFeeReview. A dry run must never carry a transaction hash.
//   2. Show the user the reviewed fee: maxCharge() is the most the payer can
//      be charged (public `max_fee`, private `reserve`); any surplus over the
//      fee settled at inclusion is refunded by LEZ.
//   3. Submit with pinnedFeeParamsJson(review) so LEZ cannot re-estimate a
//      higher fee, then checkSubmittedFee() against the declared fee in the
//      submission result.
//   4. classifyExecutionOutcome() decides accepted / rejected / indeterminate.
//      Indeterminate outcomes are never retried automatically.
//
// Result shape (lez_core 0.8.0 marshalling): {success, tx_hash, error,
// is_dry_run, dry_run: report|null, fee: declared|null}; all amounts are
// decimal strings.

#include <optional>
#include <string>

#include <nlohmann/json.hpp>

namespace field {

enum class FeeKind { Public, Private };

struct DeclaredFee {
    FeeKind kind = FeeKind::Public;
    std::string payer;
    std::string tip;
    // Public only.
    std::string gas_limit;
    std::string max_fee;
    // Private only.
    std::string reserve;
    std::string refund_to;  // empty when null
};

struct DryRunReport {
    std::string fee_at_head;
    std::string reserve_at_head;
    std::string headroom_blocks;
    std::string headroom_reserve;
    std::string cycles;
    std::string wire_bytes;
    std::string fee_state_height;
    std::optional<std::string> revert_reason;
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
    case FeeReviewError::MissingReport: return "fee_review_missing_report";
    case FeeReviewError::WouldRevert: return "fee_review_would_revert";
    }
    return "fee_review_invalid_payload";
}

// Unsigned decimal fitting u128 (at most 39 digits, no sign or leading '+').
inline bool isDecimalAmount(const std::string& value)
{
    if (value.empty() || value.size() > 39)
        return false;
    for (const char c : value) {
        if (c < '0' || c > '9')
            return false;
    }
    if (value.size() == 39 && value > "340282366920938463463374607431768211455")
        return false;
    return true;
}

namespace detail {

inline bool readDecimal(const nlohmann::json& obj, const char* key, std::string& out)
{
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_string() || !isDecimalAmount(it->get<std::string>()))
        return false;
    out = it->get<std::string>();
    return true;
}

inline bool readString(const nlohmann::json& obj, const char* key, std::string& out)
{
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_string() || it->get<std::string>().empty())
        return false;
    out = it->get<std::string>();
    return true;
}

inline std::optional<DeclaredFee> parseDeclaredFee(const nlohmann::json& fee)
{
    if (!fee.is_object())
        return std::nullopt;

    DeclaredFee out;
    const std::string kind = fee.value("kind", std::string());

    if (!readString(fee, "payer", out.payer) || !readDecimal(fee, "tip", out.tip))
        return std::nullopt;

    if (kind == "public") {
        out.kind = FeeKind::Public;
        if (!readDecimal(fee, "gas_limit", out.gas_limit) ||
            !readDecimal(fee, "max_fee", out.max_fee))
            return std::nullopt;
        return out;
    }

    if (kind == "private") {
        out.kind = FeeKind::Private;
        if (!readDecimal(fee, "reserve", out.reserve))
            return std::nullopt;
        const auto refund = fee.find("refund_to");
        if (refund != fee.end() && !refund->is_null()) {
            if (!refund->is_string() || refund->get<std::string>().empty())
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
};

inline FeeReviewResult parseFeeReview(const std::string& payload)
{
    const auto doc = nlohmann::json::parse(payload, nullptr, false);

    if (doc.is_discarded() || !doc.is_object())
        return {std::nullopt, FeeReviewError::InvalidPayload};

    const auto tx_hash = doc.find("tx_hash");
    if (tx_hash != doc.end() && tx_hash->is_string() && !tx_hash->get<std::string>().empty())
        return {std::nullopt, FeeReviewError::CarriesTransactionHash};

    const auto is_dry_run = doc.find("is_dry_run");
    if (is_dry_run == doc.end() || !is_dry_run->is_boolean() || !is_dry_run->get<bool>())
        return {std::nullopt, FeeReviewError::NotDryRun};

    const auto error = doc.find("error");
    if (error != doc.end() && error->is_string() && !error->get<std::string>().empty())
        return {std::nullopt, FeeReviewError::DryRunFailed};

    const auto fee = doc.find("fee");
    if (fee == doc.end() || fee->is_null())
        return {std::nullopt, FeeReviewError::MissingFee};

    auto declared = detail::parseDeclaredFee(*fee);
    if (!declared.has_value())
        return {std::nullopt, FeeReviewError::InvalidFee};

    const auto report = doc.find("dry_run");
    if (report == doc.end() || !report->is_object())
        return {std::nullopt, FeeReviewError::MissingReport};

    DryRunReport parsed;
    if (!detail::readDecimal(*report, "fee_at_head", parsed.fee_at_head) ||
        !detail::readDecimal(*report, "reserve_at_head", parsed.reserve_at_head) ||
        !detail::readDecimal(*report, "headroom_blocks", parsed.headroom_blocks) ||
        !detail::readDecimal(*report, "headroom_reserve", parsed.headroom_reserve) ||
        !detail::readDecimal(*report, "cycles", parsed.cycles) ||
        !detail::readDecimal(*report, "wire_bytes", parsed.wire_bytes))
        return {std::nullopt, FeeReviewError::MissingReport};

    const auto state = report->find("fee_state");
    if (state != report->end() && state->is_object())
        detail::readDecimal(*state, "height", parsed.fee_state_height);

    const auto revert = report->find("revert_reason");
    if (revert != report->end() && revert->is_string()) {
        parsed.revert_reason = revert->get<std::string>();
        return {std::nullopt, FeeReviewError::WouldRevert};
    }

    return {FeeReview{*declared, parsed}, FeeReviewError::None};
}

// The most the payer can be charged for this transaction.
inline const std::string& maxCharge(const FeeReview& review)
{
    return review.fee.kind == FeeKind::Public ? review.fee.max_fee : review.fee.reserve;
}

// fee_params_json that pins the reviewed fee for submission.
inline std::string pinnedFeeParamsJson(const FeeReview& review)
{
    nlohmann::json params = {
        {"payer", review.fee.payer},
        {"tip", review.fee.tip},
    };

    if (review.fee.kind == FeeKind::Public) {
        params["gas_limit"] = review.fee.gas_limit;
        params["max_fee"] = review.fee.max_fee;
        params["payer_is_public"] = true;
    } else {
        params["headroom_blocks"] = review.report.headroom_blocks;
        params["payer_is_public"] = false;
        if (!review.fee.refund_to.empty())
            params["refund_to"] = review.fee.refund_to;
    }

    return params.dump();
}

namespace detail {

inline bool decimalLessOrEqual(const std::string& a, const std::string& b)
{
    if (a.size() != b.size())
        return a.size() < b.size();
    return a <= b;
}

} // namespace detail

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
    case FeeCheck::MissingFee: return "submitted_fee_missing";
    case FeeCheck::KindChanged: return "submitted_fee_kind_changed";
    case FeeCheck::PayerChanged: return "submitted_fee_payer_changed";
    case FeeCheck::TipChanged: return "submitted_fee_tip_changed";
    case FeeCheck::GasLimitChanged: return "submitted_fee_gas_limit_changed";
    case FeeCheck::RefundChanged: return "submitted_fee_refund_changed";
    case FeeCheck::ChargeExceedsReview: return "submitted_fee_exceeds_review";
    }
    return "submitted_fee_missing";
}

// Compare the fee LEZ declared for a submission with the reviewed fee.
// Payer, kind, tip, gas limit and refund target must be identical; the
// chargeable maximum may only be equal or lower.
inline FeeCheck checkSubmittedFee(const FeeReview& review, const nlohmann::json& submitted_fee)
{
    const auto declared = detail::parseDeclaredFee(submitted_fee);
    if (!declared.has_value())
        return FeeCheck::MissingFee;

    const DeclaredFee& reviewed = review.fee;

    if (declared->kind != reviewed.kind)
        return FeeCheck::KindChanged;
    if (declared->payer != reviewed.payer)
        return FeeCheck::PayerChanged;
    if (declared->tip != reviewed.tip)
        return FeeCheck::TipChanged;

    if (reviewed.kind == FeeKind::Public) {
        if (declared->gas_limit != reviewed.gas_limit)
            return FeeCheck::GasLimitChanged;
        if (!detail::decimalLessOrEqual(declared->max_fee, reviewed.max_fee))
            return FeeCheck::ChargeExceedsReview;
    } else {
        if (declared->refund_to != reviewed.refund_to)
            return FeeCheck::RefundChanged;
        if (!detail::decimalLessOrEqual(declared->reserve, reviewed.reserve))
            return FeeCheck::ChargeExceedsReview;
    }

    return FeeCheck::Match;
}

enum class ExecutionOutcome {
    // Broadcast with a hash; awaiting confirmation.
    Accepted,
    // Definitely not broadcast; safe to report as failed.
    Rejected,
    // May or may not be on chain; never retry automatically.
    Indeterminate,
};

struct ExecutionClassification {
    ExecutionOutcome outcome = ExecutionOutcome::Indeterminate;
    std::string tx_hash;
    std::string reason;
};

// Classify a submission (dry_run = false) result. Only a well-formed result
// that clearly failed before broadcast (no hash, explicit error, success
// false) counts as Rejected. Transport errors, unparseable payloads, a hash
// together with an error, or success without a hash are Indeterminate.
inline ExecutionClassification classifyExecutionOutcome(
    bool transport_ok,
    const std::string& payload)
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
    const bool is_dry_run = doc.value("is_dry_run", false);

    if (is_dry_run) {
        if (tx_hash.empty())
            return {ExecutionOutcome::Rejected, "", "dry_run_result_on_submit"};
        return {ExecutionOutcome::Indeterminate, tx_hash, "dry_run_with_tx_hash"};
    }

    if (success && !tx_hash.empty() && error.empty())
        return {ExecutionOutcome::Accepted, tx_hash, ""};

    if (!success && tx_hash.empty() && !error.empty())
        return {ExecutionOutcome::Rejected, "", "lez_error"};

    return {ExecutionOutcome::Indeterminate, tx_hash, "ambiguous_result"};
}

} // namespace field
