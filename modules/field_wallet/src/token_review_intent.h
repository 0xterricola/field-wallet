// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once

// Typed, two-actor public token terms. This is a review contract only;
// no journal, signer or submitter is activated by constructing these terms.
#include "generic_approval_intent.h"
#include "token_initialization_plan.h"
#include "token_transfer_plan.h"
#include "token_trust.h"

namespace field::token_review {
struct Intent {
    generic_approval::Review root;
    std::string kind, definition, counterparty, amount_le16;
    std::string counterparty_state_hash, header_sha256, definition_state_hash;
    TokenTrust trust;
};

inline bool validTrust(const Intent& i)
{
    const auto& r=i.root.identity;
    const auto& t=i.trust;
    if (r.zone!=activeProgramRegistryPin().zone || !isProgramCallId(r.program) ||
        r.image!=kTokenDeployment.image || r.idl_sha256!=kIdlSha256 ||
        t.elf_sha256!=kTokenDeployment.user_elf_sha256 || t.header_sha256!=i.header_sha256 ||
        !isProgramCallId(t.registry_snapshot_sha256) || !isProgramCallId(i.definition_state_hash)) return false;
    if (t.category!=kRegisteredImmutable && t.category!=kMutableTestnet) return false;
    if(t.category==kRegisteredImmutable) return isProgramCallId(t.header_sha256);
    if(r.zone!=kTokenDeployment.zone || r.program!=kTokenDeployment.program) return false;
    const auto header = decodeProgramActorHex("00"+std::string(kTokenDeployment.image)+
        std::string(kTokenSegments.front())+(t.category==kRegisteredImmutable?"01":"00"));
    return header && programArtifactSha256(*header)==i.header_sha256;
}

// The UI sends the explicit risk acknowledgment together with the exact
// digest only for this review. No extra confirmation token is accepted for
// ordinary immutable programs. The raw digest is kept in the durable journal.
inline std::optional<std::string> executionDigest(const Intent& i, const std::string& command)
{
    if (i.trust.category == kMutableTestnet) {
        if (!command.starts_with(kMutableAcknowledgmentPrefix)) return std::nullopt;
        const auto raw=command.substr(std::char_traits<char>::length(kMutableAcknowledgmentPrefix));
        return isProgramCallId(raw)?std::optional<std::string>(raw):std::nullopt;
    }
    return isProgramCallId(command)?std::optional<std::string>(command):std::nullopt;
}

inline std::optional<nlohmann::json> canonicalTerms(const Intent& i)
{
    const auto root = generic_approval::canonicalTerms(i.root);
    if (!root || !isProgramCallId(i.counterparty_state_hash) ||
        !validTrust(i)) return std::nullopt;
    const auto& r = i.root.identity;
    std::optional<GenericPublicPlan> plan;
    if (i.kind == "token_transfer")
        plan = buildTokenTransferPlan(r.signer, i.counterparty, i.definition,
                                      r.program, i.amount_le16);
    else if (i.kind == "token_initialize" && i.counterparty == i.definition &&
             i.amount_le16.empty())
        plan = buildTokenInitializationPlan(r.signer, i.definition, r.program);
    if (!plan || r.instruction_hex != loaderBytesHex(plan->message)) return std::nullopt;
    return nlohmann::json{
        {"root", *root}, {"kind", i.kind}, {"definition", i.definition},
        {"amount_le16", i.amount_le16}, {"header_sha256", i.header_sha256},
        {"counterparty_state", i.counterparty_state_hash}, {"definition_state",i.definition_state_hash},
        {"token_trust", tokenTrustJson(i.trust,r.zone,r.program)},
        {"actors", plan->account_ids}, {"authorizes", plan->signing_requirements},
        {"actor_programs", plan->actor_program_ids},
        {"root_mention", plan->root_mention}, {"payer", plan->payer_account_id}
    };
}

inline std::optional<std::string> digest(const Intent& i)
{
    const auto terms = canonicalTerms(i);
    if (!terms) return std::nullopt;
    std::string domain = "Field/token-public-intent/v2";
    domain.push_back('\0');
    return sha256Hex(domain + terms->dump());
}

inline std::optional<Intent> parseTerms(const nlohmann::json& j)
{
    if (!j.is_object() || !j.contains("root")) return std::nullopt;
    const auto r = generic_approval::parseTerms(j["root"]);
    if (!r) return std::nullopt;
    Intent i;
    i.root = *r;
    auto read = [&](const char* k, std::string& v) {
        if (!j.contains(k) || !j[k].is_string()) return false;
        v = j[k].get<std::string>(); return true;
    };
    if (!j.contains("actors") || !j["actors"].is_array() || j["actors"].size() != 2 ||
        !j["actors"][1].is_string()) return std::nullopt;
    i.counterparty = j["actors"][1].get<std::string>();
    if (!read("kind", i.kind) || !read("definition", i.definition) ||
        !read("amount_le16", i.amount_le16) || !read("header_sha256", i.header_sha256) ||
        !read("counterparty_state", i.counterparty_state_hash) ||
        !read("definition_state", i.definition_state_hash) || !j.contains("token_trust") ||
        !j["token_trust"].is_object()) return std::nullopt;
    const auto& trust=j["token_trust"];
    for (const auto* key : {"category","registrySnapshotSha256","headerSha256","elfSha256"})
        if (!trust.contains(key) || !trust[key].is_string()) return std::nullopt;
    i.trust={trust["category"].get<std::string>(),trust["registrySnapshotSha256"].get<std::string>(),
        trust["headerSha256"].get<std::string>(),trust["elfSha256"].get<std::string>()};
    const auto expected = canonicalTerms(i);
    if (!expected || *expected != j) return std::nullopt;
    return i;
}

// Separate identity gate from gas freshness, but neither establishes a
// protocol-level binding. The exact canonical testnet mutable program is
// exceptional only after explicit user disclosure and acknowledgment; no
// arbitrary mutable or unregistered program is admitted.
inline const char* refusal(const Intent& review, const std::string& approved_digest,
                           const Intent& fresh, const generic_approval::FreshQuote& quote,
                           bool consumed, bool pending,
                           bool deployment_binding_verified, bool mutable_risk_acknowledged=false)
{
    if (consumed) return "approval_already_attempted";
    if (!pending) return "request_not_pending";
    if (!deployment_binding_verified) return "token_deployment_unverified";
    if (review.trust.category==kMutableTestnet && !mutable_risk_acknowledged)
        return "token_mutable_risk_not_acknowledged";
    const auto expected = digest(review);
    if (!expected || *expected != approved_digest) return "token_approval_mismatch";
    if (review.kind != fresh.kind || review.definition != fresh.definition ||
        review.amount_le16 != fresh.amount_le16 || review.counterparty != fresh.counterparty ||
        review.counterparty_state_hash != fresh.counterparty_state_hash ||
        review.header_sha256 != fresh.header_sha256 || review.trust != fresh.trust ||
        review.definition_state_hash != fresh.definition_state_hash ||
        !(fresh.root.identity == quote.identity) || !canonicalTerms(fresh))
        return "token_context_changed";
    const auto generic_digest = generic_approval::digest(review.root);
    if (!generic_digest) return "token_approval_mismatch";
    return generic_approval::refusal(review.root, *generic_digest, quote, consumed, pending);
}
}
