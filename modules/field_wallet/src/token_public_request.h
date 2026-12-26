// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once

#include "token_review_intent.h"
#include "token_deployment.h"
#include "token_transfer_preflight.h"

namespace field::token_review {

inline std::optional<Intent> parsePublicCall(const std::string& holder,
    const std::string& program, const std::string& definition, const std::string& message)
{
    if (programCallRefusal(program, message)) return std::nullopt;
    Intent i;
    i.definition = definition;
    if (message == "01" + definition &&
        buildTokenInitializationPlan(holder, definition, program)) {
        i.kind = "token_initialize";
        i.counterparty = definition;
    } else if (message.size() == 98 && message.starts_with("02")) {
        i.kind = "token_transfer";
        i.counterparty = message.substr(2, 64);
        i.amount_le16 = message.substr(66);
        if (!buildTokenTransferPlan(holder, i.counterparty, definition, program, i.amount_le16))
            return std::nullopt;
    } else return std::nullopt;
    return i;
}

inline bool registeredReference(const ProgramRegistryLookup& lookup)
{
    return lookup.immutable && std::string_view(lookup.status) == "fresh" &&
        lookup.live_image == kTokenDeployment.image && lookup.entry &&
        lookup.entry->image_id == lookup.live_image && lookup.entry->idl.sha256 == kIdlSha256;
}

// Call only after checking all input addresses against the wallet's private
// inventory. The definition is a read dependency, not a transfer mention.
template<class Read>
bool preparePair(Intent& i, const std::string& sender, const std::string& program,
                 const std::string& sender_raw, Read&& read, nlohmann::json& input)
{
    const auto def = read(i.definition);
    if (!def || !discoverTokenDefinition(*def, program)) return false;
    const auto definition_data = tokenActorData(*def, program);
    const auto definition_bytes = definition_data ? decodeProgramActorHex(*definition_data) : std::nullopt;
    if (!definition_bytes || definition_bytes->empty()) return false;
    i.definition_state_hash = programArtifactSha256(*definition_bytes);
    auto other = def;
    if (i.kind == "token_transfer") {
        other = read(i.counterparty);
        if (!other || tokenTransferAccountError(sender_raw, *other, sender, i.counterparty,
                                                i.definition, program, i.amount_le16)) return false;
    } else if (i.kind != "token_initialize" ||
               inspectTokenHolding(sender_raw, i.definition, program).status != "not_initialized") {
        return false;
    }
    auto data = tokenActorData(*other, program);
    if (!data) return false;
    auto bytes = decodeProgramActorHex(*data);
    if (!bytes || bytes->empty()) return false;
    i.counterparty_state_hash = programArtifactSha256(*bytes);
    input["format"] = "field-official-pair-quote/1";
    input["counterparty"] = {{"account", i.counterparty}, {"actor_state", *data}};
    return true;
}
} // namespace field::token_review
