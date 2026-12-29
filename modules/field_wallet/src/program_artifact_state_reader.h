#pragma once

#include "pinned_program_artifact.h"
#include "public_actor_state.h"
#include "zone_binding.h"

namespace field {

// LEZ v0.4.1 permits 96 KiB of bytecode in one loader segment.
// Borsh framing adds at most 38 bytes.
//
// These are internal verification resource bounds. They are not
// provider wire limits, transaction limits or application fee policies.
inline constexpr std::size_t kProgramSegmentPayloadLimit = 96 * 1024;
inline constexpr std::size_t kProgramActorStateLimit =
    kProgramSegmentPayloadLimit + 38;

inline constexpr std::size_t kProgramActorResponseLimit = 512 * 1024;

inline std::optional<std::vector<std::uint8_t>>
decodeProgramActorHex(std::string_view hex)
{
    if (hex.size() % 2 != 0 ||
        hex.size() > kProgramActorStateLimit * 2)
        return std::nullopt;

    if (!isProgramIdentityHex(hex, hex.size()))
        return std::nullopt;

    auto nibble = [](char c) -> unsigned {
        return c <= '9' ? unsigned(c - '0') :
            unsigned(c - 'a' + 10);
    };

    std::vector<std::uint8_t> out;
    out.reserve(hex.size() / 2);

    for (std::size_t i = 0; i < hex.size(); i += 2)
        out.push_back(static_cast<std::uint8_t>(
            (nibble(hex[i]) << 4) | nibble(hex[i + 1])));

    return out;
}

inline std::optional<std::vector<std::uint8_t>>
selectProgramLoaderEvidence(
    bool call_ok,
    const std::string& raw,
    const std::string& loader)
{
    auto selected = selectPublicActorStateBounded(
        call_ok, raw, loader,
        kProgramActorResponseLimit,
        kProgramActorStateLimit * 2
    );

    if (!selected.code.empty() || !selected.data_hex)
        return std::nullopt;

    return decodeProgramActorHex(*selected.data_hex);
}

inline std::string programArtifactSha256(
    std::span<const std::uint8_t> data)
{
    if (data.empty())
        return sha256Hex(std::string_view{});

    return sha256Hex(std::string_view(
        reinterpret_cast<const char*>(data.data()),
        data.size()
    ));
}

// Read returns an optional native get_account_public JSON response.
// ContextValid must validate the same trusted zone and runtime context
// throughout the operation, including after every transport call.
//
// Neither callback may be supplied by a provider application.
template<class Read, class ContextValid>
ProgramArtifactMatch verifyPinnedProgramState(
    const PinnedProgramArtifact& expected,
    std::string_view observed_zone,
    std::string_view observed_program,
    std::span<const std::uint8_t> reference,
    Read&& read,
    ContextValid&& context_valid)
{
    using R = ProgramArtifactMatch;

    try {
        if (!context_valid())
            return R::ContextMismatch;

        bool context_lost = false;

        auto resolve =
            [&](std::string_view account,
                std::string_view loader)
                -> std::optional<std::vector<std::uint8_t>> {

            if (!context_valid()) {
                context_lost = true;
                return std::nullopt;
            }

            auto raw = read(account);

            if (!context_valid()) {
                context_lost = true;
                return std::nullopt;
            }

            if (!raw)
                return std::nullopt;

            return selectProgramLoaderEvidence(
                true, *raw, std::string(loader)
            );
        };

        auto result = comparePinnedProgramArtifact(
            expected,
            observed_zone,
            observed_program,
            reference,
            programArtifactSha256,
            resolve
        );

        if (context_lost || !context_valid())
            return R::ContextMismatch;

        return result;

    } catch (const std::exception&) {
        return R::EvidenceUnavailable;
    }
}

// Collect exactly the user ELF from a fresh immutable loader chain. This is
// not source reproducibility; the pinned quote engine separately recomputes
// the program image from these bytes and the fixed protocol kernel.
inline constexpr std::size_t kGenericUserElfLimit=2*1024*1024;
template<class Read,class ContextValid>
std::optional<std::vector<std::uint8_t>> readImmutableGenericUserElf(
    const std::string& program,const std::string& image,Read&& read,ContextValid&& current)
{
    std::string loader_id;for(int i=0;i<32;++i) loader_id+="fe";
    if(!isProgramIdentityHex(program,64)||!isProgramIdentityHex(image,64)||
       program==loader_id||program==std::string(64,'0')) return std::nullopt;
    auto get=[&](const std::string& account)->std::optional<std::vector<std::uint8_t>> {
        if(!current()) return std::nullopt;
        auto raw=read(account);
        if(!current()||!raw) return std::nullopt;
        return selectProgramLoaderEvidence(true,*raw,loader_id);
    };
    auto header=get(program);if(!header) return std::nullopt;
    auto h=decodeProgramLoaderHeader(loaderBytesHex(*header));
    if(!h||!h->immutable||h->image_id!=image) return std::nullopt;
    std::set<std::string> seen{program};
    std::optional<std::string> next=h->first_segment;
    std::vector<std::uint8_t> elf;
    while(next){
        if(*next==loader_id||*next==std::string(64,'0')||seen.size()>kLoaderSegmentCountLimit||
           !seen.insert(*next).second) return std::nullopt;
        auto bytes=get(*next);if(!bytes) return std::nullopt;
        auto segment=decodeProgramLoaderSegment(*bytes);
        if(!segment||segment->bytecode.empty()||segment->bytecode.size()>kProgramSegmentPayloadLimit||
           segment->bytecode.size()>kGenericUserElfLimit-elf.size()) return std::nullopt;
        elf.insert(elf.end(),segment->bytecode.begin(),segment->bytecode.end());
        next=std::move(segment->next);
    }
    auto last=get(program);
    if(!last||*last!=*header||elf.empty()||!current()) return std::nullopt;
    return elf;
}

} // namespace field
