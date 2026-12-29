#pragma once

#include "account_readiness.h"
#include "token_definition_codec.h"
#include "token_holding_codec.h"

#include <cerrno>
#include <filesystem>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>


namespace field {

// Legacy external receive requests reconstruct a historical commitment
// for an initialized, zero-token holding from the default private state.
// A zero native/token balance is not enough: the entire actor list must
// be empty and the account nonce must still be zero. The caller is
// responsible for a successful, owned, synchronized private-state read.
inline const char* privateTokenReceiveLinkSetupState(const std::string& raw)
{
    if (!isLezPublicAccountJson(raw))
        return "unable_to_verify";
    const auto account = nlohmann::json::parse(raw);
    return account["nonce"] == "0" && account["actor_states"].empty()
        ? "eligible" : "requires_fresh_account";
}

inline std::optional<std::string> tokenActorData(
    const std::string& raw,
    const std::string& program)
{
    if (!isLezPublicAccountJson(raw))
        return std::nullopt;

    const auto account = nlohmann::json::parse(raw);
    std::optional<std::string> selected;

    for (const auto& actor : account["actor_states"]) {
        if (actor["program"] != program)
            continue;
        if (selected.has_value())
            return std::nullopt;
        selected = actor["data"].get<std::string>();
    }
    return selected;
}

// Structural loader compatibility only, not program authentication.
inline bool hasCompatibleProgramHeader(const std::string& raw)
{
    std::string loader;
    for (unsigned i = 0; i < 32; ++i)
        loader += "fe";

    const auto state = tokenActorData(raw, loader);

    return state &&
        detail::isLowerHexString(*state, 132) &&
        state->substr(0, 2) == "00" &&
        (state->substr(130, 2) == "00" ||
         state->substr(130, 2) == "01");
}

struct TokenProgramDeployment {
    std::string zone_id;
    std::string program_id;
    std::string loader_header;
};

using TokenProgramRegistry = std::vector<TokenProgramDeployment>;

// Parses explicitly trusted configuration. Parsing does not establish
// the provenance of the registry itself.
inline std::optional<TokenProgramRegistry> parseTokenProgramRegistry(
    const std::string& raw)
{
    if (raw.empty() || raw.size() > 65536)
        return std::nullopt;

    const auto doc = nlohmann::json::parse(raw, nullptr, false);

    if (!doc.is_object() || doc.size() != 2 ||
        !doc.contains("version") || doc["version"] != 1 ||
        !doc.contains("deployments") ||
        !doc["deployments"].is_array() ||
        doc["deployments"].size() > 128)
        return std::nullopt;

    TokenProgramRegistry registry;

    for (const auto& item : doc["deployments"]) {
        if (!item.is_object() || item.size() != 4)
            return std::nullopt;

        for (const auto* key :
             {"zoneId", "programId", "loaderHeader", "abi"}) {
            if (!item.contains(key) || !item[key].is_string())
                return std::nullopt;
        }

        if (item["abi"] != "actor_v04")
            return std::nullopt;

        TokenProgramDeployment deployment{
            item["zoneId"].get<std::string>(),
            item["programId"].get<std::string>(),
            item["loaderHeader"].get<std::string>()
        };

        if (!detail::isLowerHexString(deployment.zone_id, 64) ||
            !detail::isLowerHexString(deployment.program_id, 64) ||
            deployment.zone_id == std::string(64, '0') ||
            deployment.program_id == std::string(64, '0') ||
            !detail::isLowerHexString(deployment.loader_header, 132) ||
            deployment.loader_header.substr(0, 2) != "00" ||
            (deployment.loader_header.substr(130, 2) != "00" &&
             deployment.loader_header.substr(130, 2) != "01"))
            return std::nullopt;

        for (const auto& existing : registry) {
            if (existing.zone_id == deployment.zone_id &&
                existing.program_id == deployment.program_id)
                return std::nullopt;
        }

        registry.push_back(std::move(deployment));
    }

    return registry;
}

// Local deployment policy, supplied independently of wallet code.
// Missing, malformed or unsafe files grant no program trust.
inline std::optional<TokenProgramRegistry> loadTokenProgramRegistry(
    const std::filesystem::path& instance_directory)
{
    if (instance_directory.empty() ||
        !instance_directory.is_absolute())
        return std::nullopt;

    const auto file = instance_directory / "token-programs.json";

    const int fd = ::open(
        file.c_str(),
        O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);

    if (fd < 0)
        return std::nullopt;

    struct RegistryFile {
        int fd;
        ~RegistryFile() { ::close(fd); }
    } guard{fd};

    struct stat info {};

    if (::fstat(fd, &info) != 0 ||
        !S_ISREG(info.st_mode) ||
        info.st_uid != ::geteuid() ||
        (info.st_mode & 077) != 0 ||
        info.st_size <= 0 ||
        info.st_size > 65536)
        return std::nullopt;

    std::string raw;
    char buffer[4096];

    while (true) {
        const auto count = ::read(fd, buffer, sizeof(buffer));

        if (count < 0) {
            if (errno == EINTR)
                continue;
            return std::nullopt;
        }

        if (count == 0)
            break;

        if (raw.size() + static_cast<std::size_t>(count) > 65536)
            return std::nullopt;

        raw.append(buffer, static_cast<std::size_t>(count));
    }

    if (raw.size() != static_cast<std::size_t>(info.st_size))
        return std::nullopt;

    return parseTokenProgramRegistry(raw);
}

inline bool matchesTrustedTokenProgram(
    const TokenProgramRegistry& registry,
    const std::string& zone_id,
    const std::string& program_id,
    const std::string& program_state)
{
    if (!hasCompatibleProgramHeader(program_state))
        return false;

    std::string loader;
    for (unsigned i = 0; i < 32; ++i)
        loader += "fe";

    const auto header = tokenActorData(program_state, loader);

    if (!header)
        return false;

    for (const auto& deployment : registry) {
        if (deployment.zone_id == zone_id &&
            deployment.program_id == program_id &&
            deployment.loader_header == *header)
            return true;
    }

    return false;
}

inline std::optional<FungibleTokenDefinition> discoverTokenDefinition(
    const std::string& raw,
    const std::string& program_id,
    std::string* reason = nullptr)
{
    const auto fail = [&](const char* code)
        -> std::optional<FungibleTokenDefinition> {
        if (reason)
            *reason = code;
        return std::nullopt;
    };

    if (reason)
        reason->clear();

    if (!detail::isLowerHexString(program_id, 64))
        return fail("invalid_token_program");

    if (raw.empty())
        return fail("token_account_unavailable");

    if (!isLezPublicAccountJson(raw))
        return fail("token_account_malformed");

    const auto account = nlohmann::json::parse(raw);
    unsigned matches = 0;

    for (const auto& actor : account["actor_states"])
        if (actor["program"] == program_id)
            ++matches;

    if (matches == 0)
        return fail("token_actor_missing");

    if (matches != 1)
        return fail("token_actor_ambiguous");

    const auto state = tokenActorData(raw, program_id);

    if (!state || state->empty())
        return fail("token_state_empty");

    if (state->size() > 236)
        return fail("token_state_oversized");

    const auto nibble = [](char c) -> unsigned {
        return c <= '9' ? c - '0' : c - 'a' + 10;
    };

    std::vector<std::uint8_t> bytes;
    bytes.reserve(state->size() / 2);

    for (std::size_t i = 0; i < state->size(); i += 2)
        bytes.push_back(static_cast<std::uint8_t>(
            (nibble((*state)[i]) << 4) | nibble((*state)[i + 1])));

    // LEZ v0.4 actor schema, consistent with observed testnet state.
    // Read-only compatibility, not deployment authentication.
    const auto definition = decodeTokenDefinition(
        bytes, TokenDefinitionLayout::ActorV04);

    if (!definition)
        return fail("token_definition_invalid");

    return definition;
}


struct TokenHoldingInspection {
    std::string status;
    std::optional<std::string> balance_raw;
};

inline TokenHoldingInspection inspectTokenHolding(
    const std::string& raw,
    const std::string& definition_id,
    const std::string& program_id)
{
    const TokenHoldingInspection unknown{
        "unable_to_verify", std::nullopt};

    if (!detail::isLowerHexString(program_id, 64) ||
        !detail::isLowerHexString(definition_id, 64) ||
        !isLezPublicAccountJson(raw))
        return unknown;

    const auto account = nlohmann::json::parse(raw);
    unsigned matches = 0;

    for (const auto& actor : account["actor_states"]) {
        if (actor["program"] == program_id)
            ++matches;
    }

    if (matches == 0)
        return {"not_initialized", std::nullopt};

    if (matches != 1)
        return unknown;

    const auto state = tokenActorData(raw, program_id);

    if (!state)
        return unknown;

    if (state->empty())
        return {"not_initialized", std::nullopt};

    if (state->size() != 98)
        return unknown;

    const auto nibble = [](char c) -> unsigned {
        return c <= '9' ? c - '0' : c - 'a' + 10;
    };

    std::vector<std::uint8_t> bytes;
    bytes.reserve(49);

    for (std::size_t i = 0; i < state->size(); i += 2)
        bytes.push_back(static_cast<std::uint8_t>(
            (nibble((*state)[i]) << 4) |
            nibble((*state)[i + 1])));

    const auto holding = decodeTokenHolding(
        bytes, TokenHoldingLayout::ActorV04);

    if (!holding)
        return unknown;

    constexpr char hex[] = "0123456789abcdef";
    std::string actual_definition;

    for (const auto byte : holding->definition_id) {
        actual_definition += hex[byte >> 4];
        actual_definition += hex[byte & 15];
    }

    if (actual_definition != definition_id)
        return {"conflicting_token", std::nullopt};

    return {
        "initialized",
        tokenQuantityDecimal(holding->quantity_le)
    };
}

} // namespace field
