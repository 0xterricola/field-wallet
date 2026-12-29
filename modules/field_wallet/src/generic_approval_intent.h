// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
// Prototype of the generic public intent binding. The digest binds reviewed
// terms, NOT a raw serialized LEZ transaction (the official FFI builds it).
// This file does not sign, submit, or enable any execution route.
#include "zone_binding.h"
#include "program_call_review.h"
#include "fee_integer.h"
#include <nlohmann/json.hpp>
#include <cstdint>
#include <charconv>
#include <optional>
#include <string>

namespace field::generic_approval {
struct Identity {
    std::uint64_t request_id = 0;
    std::uint64_t session_generation = 0;
    std::string caller_key;
    std::string wallet_scope_hash;
    std::string zone;
    std::string signer;
    std::string program;
    std::string image;
    std::string idl_sha256;
    std::string instruction_hex;
    std::string nonce;
    std::string root_state_hash;
    // The native-balance actor is NOT in the program's authorized actor list.
    // Its current balance is read separately to check the fee cap.
    bool operator==(const Identity&) const = default;
};

struct Review {
    Identity identity;
    std::uint64_t height=0, gas_limit=0, wire_bytes=0;
    std::string estimated_fee, reserve_at_head, approved_maximum;
    // Private payer quotes deliberately have no enforceable maximum.
    bool reserve_only=false;
};

struct FreshQuote {
    Identity identity;
    std::uint64_t height=0, cycles=0, wire_bytes=0;
    std::string reserve_at_head, balance;
    bool account_and_grant_verified=false;
    bool program_and_idl_verified=false;
    bool coherent_snapshot=false;
    bool unsigned_simulation_succeeded=false;
};

inline bool canonicalDecimal(const std::string& v) {
    return detail::parseU128Decimal(v).has_value() &&
        (v=="0" || (!v.empty() && v.front()!='0'));
}

inline bool identityValid(const Identity& i) {
    return i.request_id!=0 && i.session_generation!=0 &&
        !i.caller_key.empty() && i.caller_key.size()<=256 &&
        isProgramCallId(i.wallet_scope_hash) &&
        isProgramCallId(i.zone) && isProgramCallId(i.signer) &&
        isProgramCallId(i.image) && isProgramCallId(i.idl_sha256) &&
        isProgramCallId(i.root_state_hash) &&
        !programCallRefusal(i.program,i.instruction_hex) && canonicalDecimal(i.nonce);
}

inline bool reviewValid(const Review& r) {
    if (!identityValid(r.identity)||!r.height||!r.gas_limit||!r.wire_bytes||
        !canonicalDecimal(r.estimated_fee)||!canonicalDecimal(r.reserve_at_head)||
        (!r.reserve_only && !canonicalDecimal(r.approved_maximum)) ||
        (r.reserve_only && !r.approved_maximum.empty())) return false;
    const auto est=*detail::parseU128Decimal(r.estimated_fee);
    const auto reserve=*detail::parseU128Decimal(r.reserve_at_head);
    if(r.reserve_only)return reserve>0 && est<=reserve;
    const auto maximum=*detail::parseU128Decimal(r.approved_maximum);
    return reserve>0 && est<=reserve && reserve<=maximum;
}

inline std::optional<nlohmann::json> canonicalTerms(const Review& r) {
    if (!reviewValid(r)) return std::nullopt;
    const auto& i=r.identity;
    // Canonical JSON with sorted keys (nlohmann::json's ordered map), decimal
    // text for amounts and exact hex bytes for message; domain/version prefix.
    nlohmann::json j={
        {"request",std::to_string(i.request_id)},{"session",std::to_string(i.session_generation)},
        {"caller",i.caller_key},{"wallet",i.wallet_scope_hash},{"zone",i.zone},
        {"signer",i.signer},{"program",i.program},{"image",i.image},{"idl",i.idl_sha256},
        {"instruction",i.instruction_hex},{"nonce",i.nonce},{"root_state",i.root_state_hash},
        {"authority","single_owned_root_only"},{"payer",i.signer},{"tip","0"},
        {"height",std::to_string(r.height)},{"gas",std::to_string(r.gas_limit)},
        {"wire",std::to_string(r.wire_bytes)},{"estimate",r.estimated_fee},
        {"reserve",r.reserve_at_head},{"maximum",r.approved_maximum}
    };
    if(r.reserve_only){j.erase("maximum");j["fee_model"]="private_reserve_not_cap";}
    return j;
}

inline std::optional<std::string> digest(const Review& r) {
    auto terms=canonicalTerms(r);
    if(!terms||r.reserve_only) return std::nullopt;
    std::string domain="Field/generic-public-intent/v1";
    domain.push_back('\0');
    return sha256Hex(domain+terms->dump());
}

// Persist the full canonical reviewed intent alongside its digest. No
// signatures, keys or transaction bytes are persisted by this mechanism.
inline std::optional<Review> parseTerms(const nlohmann::json& j) {
    if(!j.is_object()) return std::nullopt;
    Review r;
    auto text=[&](const char* k,std::string& out) {
        if(!j.contains(k)||!j[k].is_string()) return false;
        out=j[k].get<std::string>();return true;
    };
    auto number=[&](const char* k,std::uint64_t& out) {
        std::string v;if(!text(k,v)||v.empty()||v.size()>20) return false;
        auto result=std::from_chars(v.data(),v.data()+v.size(),out);
        return result.ec==std::errc{}&&result.ptr==v.data()+v.size();
    };
    auto& i=r.identity;
    if(!number("request",i.request_id)||!number("session",i.session_generation)||
       !text("caller",i.caller_key)||!text("wallet",i.wallet_scope_hash)||
       !text("zone",i.zone)||!text("signer",i.signer)||!text("program",i.program)||
       !text("image",i.image)||!text("idl",i.idl_sha256)||!text("instruction",i.instruction_hex)||
       !text("nonce",i.nonce)||!text("root_state",i.root_state_hash)||
       !number("height",r.height)||!number("gas",r.gas_limit)||!number("wire",r.wire_bytes)||
        !text("estimate",r.estimated_fee)||!text("reserve",r.reserve_at_head)) return std::nullopt;
    if(j.contains("fee_model")){if(j["fee_model"]!="private_reserve_not_cap")return std::nullopt;r.reserve_only=true;}
    else if(!text("maximum",r.approved_maximum))return std::nullopt;
    auto canonical=canonicalTerms(r);
    if(!canonical||*canonical!=j) return std::nullopt;
    return r;
}

inline const char* refusal(const Review& review,const std::string& approved_digest,
                           const FreshQuote& fresh,bool approval_already_consumed,
                           bool request_still_pending) {
    if (approval_already_consumed) return "approval_already_attempted";
    if (!request_still_pending) return "request_not_pending";
    auto expected=digest(review);
    if (!expected || *expected!=approved_digest) return "generic_approval_mismatch";
    if (!identityValid(fresh.identity)||!(review.identity==fresh.identity))
        return "generic_context_changed";
    if (!fresh.account_and_grant_verified||!fresh.program_and_idl_verified||
        !fresh.coherent_snapshot||!fresh.unsigned_simulation_succeeded)
        return "generic_review_unavailable";
    if (fresh.height<review.height||fresh.wire_bytes!=review.wire_bytes||
        fresh.cycles>review.gas_limit)
        return "generic_quote_changed";
    if (!canonicalDecimal(fresh.reserve_at_head)||!canonicalDecimal(fresh.balance))
        return "generic_quote_invalid";
    auto reserve=*detail::parseU128Decimal(fresh.reserve_at_head);
    auto max=*detail::parseU128Decimal(review.approved_maximum);
    if (!reserve||reserve>max) return "fee_exceeds_review";
    if (*detail::parseU128Decimal(fresh.balance)<max) return "insufficient_balance";
    return nullptr;
}
} // namespace field::generic_approval
