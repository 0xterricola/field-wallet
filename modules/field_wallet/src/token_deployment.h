#pragma once

#include "program_artifact_state_reader.h"
#include "program_registry_evidence.h"

namespace field {

// lez-programs c4a66918, DEPLOYMENTS.md. Read-only identity. This mutable
// deployment was observed mutable. Read-only verification also accepts a
// subsequent freeze of exactly the same image and segment chain.
inline constexpr std::array<std::string_view, 3> kTokenSegments{
    "ff923a5a8db08c7fb2cfaa992708681aac22c719286f10a7a79bf213795ca85b",
    "e75e90fe4abe0d6169f2b3b96f9d236db0c302ecebe994ef423d08782ddc0f6f",
    "9f45f39892be90da102efec59927a02082e2e4a41a552c2fe1dfd04c78ad3144"
};

inline constexpr PinnedProgramArtifact kTokenDeployment{
    kLezProgramRegistryTestnet.zone,
    "d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9",
    kLezProgramRegistryTestnet.loader,
    "f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170",
    "543b39e2c967ba5b92356933c9e9864e4315e4f19fb177b72491e2d2a597d313",
    225476, kTokenSegments
};

// Off-chain metadata from the same deployment record. Never infer units
// from names or apply native precision to fungible tokens.
inline std::string_view publishedTokenSymbol(std::string_view definition)
{
    if (definition == "044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8")
        return "TKNA";
    if (definition == "69f1cc53f040cac4e131e9e5ede5c70e7159fb1c6fb475f4ec6bd6561d85db9c")
        return "TKNB";
    return {};
}

inline std::optional<bool> tokenDeploymentHeaderImmutable(const std::string& header_hex)
{
    const auto prefix = "00" + std::string(kTokenDeployment.image) +
        std::string(kTokenSegments.front());
    if (header_hex == prefix + "00") return false;
    if (header_hex == prefix + "01") return true;
    return std::nullopt;
}

// Only request fixed, public segment addresses. Never follow arbitrary
// pointers from a mutable loader, even when checking a private holding.
template<class Read, class Current>
bool verifyTokenDeployment(std::string_view zone, std::string_view program,
                           const std::string& initial, Read&& read, Current&& current,
                           std::string* verified_elf_hex = nullptr, bool* immutable = nullptr)
{
    const auto& pin = kTokenDeployment;
    if (zone != pin.zone || program != pin.program || !current())
        return false;
    const std::string loader(pin.loader);
    const auto header = selectProgramLoaderEvidence(true, initial, loader);
    if (!header) return false;
    const auto header_immutable = tokenDeploymentHeaderImmutable(loaderBytesHex(*header));
    if (!header_immutable.has_value()) return false;

    std::vector<std::uint8_t> elf;
    for (size_t i = 0; i < kTokenSegments.size(); ++i) {
        if (!current()) return false;
        const auto raw = read(std::string(kTokenSegments[i]));
        if (!raw || !current()) return false;
        const auto bytes = selectProgramLoaderEvidence(true, *raw, loader);
        if (!bytes) return false;
        const auto segment = decodeProgramLoaderSegment(*bytes);
        const auto expected = std::min(kProgramSegmentPayloadLimit, pin.user_elf_size - elf.size());
        if (!segment || segment->bytecode.size() != expected) return false;
        if (i + 1 == kTokenSegments.size()) {
            if (segment->next) return false;
        } else if (segment->next != kTokenSegments[i + 1]) {
            return false;
        }
        elf.insert(elf.end(), segment->bytecode.begin(), segment->bytecode.end());
    }
    if (elf.size() != pin.user_elf_size || programArtifactSha256(elf) != pin.user_elf_sha256 ||
        !current()) return false;
    const auto last = read(std::string(program));
    if (!last || !current() || selectProgramLoaderEvidence(true, *last, loader) != header)
        return false;
    if (verified_elf_hex) *verified_elf_hex = loaderBytesHex(elf);
    if (immutable) *immutable = *header_immutable;
    return true;
}

} // namespace field
