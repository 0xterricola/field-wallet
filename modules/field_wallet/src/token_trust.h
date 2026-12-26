// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
#include "token_deployment.h"
#include "reference_token_idl.h"

namespace field::token_review {
// Canonical v2 ABI and reproducible ELF from the official deployment source.
inline constexpr auto kIdlSha256 = "11e6c3044095d33bf6d3ad47b215664e9a8a64b4b02a6a6af5ead405cd8c25a4";
inline constexpr auto kSourceCommit = "1a549ea9ef0044ca08f8b4926b85b28bdaf93010";
inline constexpr auto kRegisteredImmutable = "registered_immutable_v1";
inline constexpr auto kMutableTestnet = "canonical_testnet_mutable_public_v1";
inline constexpr auto kMutableAcknowledgmentPrefix = "mutable-testnet-v1/";

struct TokenTrust {
    std::string category, registry_snapshot_sha256, header_sha256, elf_sha256;
    bool operator==(const TokenTrust&) const = default;
};
struct TokenAttestation {
    TokenTrust trust;
    ProgramRegistryLookup lookup;
    std::string elf_hex;
};

inline RegistryContentRef referenceIdlRef()
{
    return {"", kIdlSha256, static_cast<std::uint32_t>(sizeof(kReferenceIdl)-1), std::nullopt};
}

// Only the pinned testnet zone/program/image and exact canonical header can
// use the exceptional policy. An unavailable lookup is not proof of absence.
// Registered immutable still requires a fresh deployer entry; don't downgrade
// a stale, malformed, mismatched or changed registration into the exception.
inline std::optional<TokenTrust> tokenTrustFromLookup(std::string_view zone,
    std::string_view program, const ProgramRegistryLookup& lookup)
{
    const auto pin=activeProgramRegistryPin();
    if (zone!=pin.zone || !isProgramIdentityHex(program,64) || lookup.live_image != kTokenDeployment.image ||
        sha256Hex(kReferenceIdl) != kIdlSha256) return std::nullopt;
    const auto header=decodeProgramLoaderHeader(lookup.target_header_hex);
    const auto registry_header = decodeProgramLoaderHeader(lookup.registry_header_hex);
    if (!header || header->immutable!=lookup.immutable || header->image_id!=lookup.live_image ||
        !registry_header || registry_header->image_id!=pin.image) return std::nullopt;
    const auto bytes = decodeProgramActorHex(lookup.target_header_hex);
    if (!bytes) return std::nullopt;
    std::string category;
    if (!header->immutable && zone==kTokenDeployment.zone && program==kTokenDeployment.program &&
        tokenDeploymentHeaderImmutable(lookup.target_header_hex)==std::optional<bool>(false) &&
        std::string_view(lookup.status) == "not_registered" && !lookup.entry &&
        (!lookup.registry_entry_hex || lookup.registry_entry_hex->empty()))
        category = kMutableTestnet;
    else if (header->immutable && std::string_view(lookup.status) == "fresh" && lookup.entry &&
             lookup.registry_entry_hex && !lookup.registry_entry_hex->empty() &&
             lookup.entry->kind==registry_detail::kKindDeployer && lookup.entry->program == program && lookup.entry->image_id == lookup.live_image &&
             lookup.entry->idl.sha256 == kIdlSha256 && lookup.entry->idl.size == sizeof(kReferenceIdl)-1)
        category = kRegisteredImmutable;
    else return std::nullopt;
    nlohmann::json registry_snapshot = {{"registry", pin.program},
        {"header", lookup.registry_header_hex}, {"status", lookup.status},
        {"entry", lookup.registry_entry_hex ? nlohmann::json(*lookup.registry_entry_hex) : nlohmann::json(nullptr)}};
    return TokenTrust{category, sha256Hex(registry_snapshot.dump()), programArtifactSha256(*bytes),
                      std::string(kTokenDeployment.user_elf_sha256)};
}

// Verify the actual ELF from fixed segment addresses, then re-read both the
// program and the pinned registry. Compare exact observations, not a claim.
// A read-before-dispatch check is NOT an image commitment at settlement.
template<class Read,class Current>
std::optional<TokenAttestation> verifyCanonicalTokenTrust(std::string_view zone,
    std::string_view program, Read&& read, Current&& current)
{
    const auto pin=activeProgramRegistryPin();
    if (zone != pin.zone || !current()) return std::nullopt;
    const auto before = lookupProgramRegistry(pin,zone,program,read,current);
    const auto trust = tokenTrustFromLookup(zone,program,before);
    if (!trust || !current()) return std::nullopt;
    std::string elf;
    if (trust->category==kMutableTestnet) {
        const auto initial = read(program);
        bool immutable = false;
        if (!initial || !verifyTokenDeployment(zone,program,*initial,read,current,&elf,&immutable) || immutable)
            return std::nullopt;
        const auto start = selectProgramLoaderEvidence(true,*initial,std::string(kTokenDeployment.loader));
        if (!start || programArtifactSha256(*start) != trust->header_sha256) return std::nullopt;
    } else {
        const auto artifact=readImmutableGenericUserElf(std::string(program),std::string(kTokenDeployment.image),read,current);
        if (!artifact || artifact->size()!=kTokenDeployment.user_elf_size ||
            programArtifactSha256(*artifact)!=kTokenDeployment.user_elf_sha256) return std::nullopt;
        elf=loaderBytesHex(*artifact);
    }
    const auto after = lookupProgramRegistry(pin,zone,program,read,current);
    if (tokenTrustFromLookup(zone,program,after) != trust || !current()) return std::nullopt;
    return TokenAttestation{*trust,after,std::move(elf)};
}

inline nlohmann::json tokenTrustJson(const TokenTrust& evidence,std::string_view zone,std::string_view program)
{
    return {{"category",evidence.category}, {"zone",zone},
        {"program",program}, {"image",kTokenDeployment.image},
        {"elfSha256",evidence.elf_sha256}, {"idlSha256",kIdlSha256},
        {"idlSize",sizeof(kReferenceIdl)-1}, {"sourceCommit",kSourceCommit},
        {"headerSha256",evidence.header_sha256}, {"registrySnapshotSha256",evidence.registry_snapshot_sha256},
        {"registryStatus",evidence.category==kMutableTestnet?"not_registered":"fresh"},
        {"mutable",evidence.category==kMutableTestnet}};
}
}
