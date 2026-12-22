#pragma once

#include "builtin_program_artifacts.h"
#include "program_artifact_state_reader.h"

namespace field {

inline constexpr std::uint8_t kTestimonialReferenceElf[] = {
#include "testimonial_reference_bytes.inc"
};

static_assert(
    sizeof(kTestimonialReferenceElf) ==
        kTestimonialTestnetV1.user_elf_size
);

inline std::span<const std::uint8_t> builtinProgramReference(
    std::string_view zone,
    std::string_view program)
{
    if (zone == kTestimonialTestnetV1.zone &&
        program == kTestimonialTestnetV1.program)
        return kTestimonialReferenceElf;

    return {};
}

// Verification status is not execution eligibility.
// These statuses describe artifact identity only.
inline const char* programArtifactStatus(ProgramArtifactMatch result)
{
    using R = ProgramArtifactMatch;

    switch (result) {
    case R::MatchImmutable:
        return "artifact_match_immutable";

    case R::MatchMutable:
        return "artifact_match_mutable";

    case R::EvidenceUnavailable:
    case R::BudgetExceeded:
        return "evidence_unavailable";

    case R::ContextMismatch:
        return "context_mismatch";

    case R::MalformedHeader:
    case R::ImageMismatch:
    case R::MalformedSegment:
    case R::SegmentCycle:
    case R::SegmentLimit:
    case R::BytecodeMismatch:
        return "artifact_mismatch";
    }

    return "evidence_unavailable";
}

template<class Read, class ContextValid>
const char* verifyBuiltinProgramSource(
    std::string_view zone,
    std::string_view program,
    Read&& read,
    ContextValid&& context_valid)
{
    try {
        if (!context_valid())
            return "context_unavailable";

        if (!isProgramIdentityHex(zone, 64) ||
            !isProgramIdentityHex(program, 64))
            return "context_mismatch";

        const auto expected =
            findBuiltinProgramArtifact(zone, program);

        if (!expected)
            return "not_registered";

        const auto reference =
            builtinProgramReference(zone, program);

        if (reference.empty())
            return "evidence_unavailable";

        return programArtifactStatus(
            verifyPinnedProgramState(
                *expected,
                zone,
                program,
                reference,
                read,
                context_valid
            )
        );

    } catch (const std::exception&) {
        return "evidence_unavailable";
    }
}


// The LEZ Program Registry on the official testnet zone: an
// application-controlled pin, never a provider-supplied claim. The registry
// program is MUTABLE (its owner can redeploy it), so its loader identity is
// rechecked around every lookup and nothing it holds is trusted otherwise.
//   program 6yM4pBfzJfKFXGzrnUF4GPurGfCnVDYRJfdnCqDLGiCP
//   image   reproducible LEZ v0.4.1 registry build, pinned upstream at 094d1f2
struct ProgramRegistryPin {
    std::string_view zone;
    std::string_view program;
    std::string_view loader;
    std::string_view image;
};

inline constexpr ProgramRegistryPin kLezProgramRegistryTestnet{
    "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb",
    "58b9a5faab50416a4b0bdb78b5861d2c62dcb604c49249dc5f7792f76f5bf5e0",
    "fefefefefefefefefefefefefefefefefefefefefefefefefefefefefefefefe",
    "b234bacfc4b8bd52b83334ab682e50f84d0be20f619e9560ffb19bf44474850f"
};

// Registry status is separate from artifact status (bytecode identity) and
// from any rebuild evidence. A "fresh" entry only means the author's claimed
// image equals the image the program runs now; the source and build claims
// stay claims.
//   fresh          deployer entry whose claimed image equals the live header
//   stale          deployer entry claiming another image than the live header
//   not_registered no registry state on the program account
//   unavailable    anything that cannot be read or trusted (see reason)
struct ProgramRegistryLookup {
    const char* status = "unavailable";
    const char* reason = "";
    std::optional<RegistryEntry> entry; // only for fresh and stale
    std::string live_image;             // target header image, when read
};

namespace registry_detail {

inline ProgramRegistryLookup unavailable(const char* reason)
{
    ProgramRegistryLookup out;
    out.reason = reason;
    return out;
}

inline std::optional<std::string> pinnedRegistryHeader(
    const ProgramRegistryPin& pin, const std::string& raw, const char*& reason)
{
    const auto selected = selectPublicActorStateBounded(true, raw,
        std::string(pin.loader), kProgramActorResponseLimit, 132);
    if (!selected.code.empty()) {
        reason = "registry_response_malformed";
        return std::nullopt;
    }
    const auto header = selected.data_hex ?
        decodeProgramLoaderHeader(*selected.data_hex) : std::nullopt;
    if (!header || header->image_id != pin.image) {
        reason = "registry_identity_mismatch";
        return std::nullopt;
    }
    return *selected.data_hex;
}

} // namespace registry_detail

// Read returns an optional native get_account_public JSON response (nullopt on
// transport failure). ContextValid must check the same trusted wallet and zone
// context; it is called after every read. Neither may come from a provider.
// Reads: the registry account, the target account once (its loader header
// and registry entry come from that same response), the registry account again.
template<class Read, class ContextValid>
ProgramRegistryLookup lookupProgramRegistry(
    const ProgramRegistryPin& pin, std::string_view zone, std::string_view program,
    Read&& read, ContextValid&& context_valid)
{
    using namespace registry_detail;
    try {
        if (!context_valid()) return unavailable("context_changed");
        for (auto v : {pin.zone, pin.program, pin.loader, pin.image})
            if (!isProgramIdentityHex(v, 64)) return unavailable("registry_pin_invalid");
        if (!isProgramIdentityHex(zone, 64) || !isProgramIdentityHex(program, 64))
            return unavailable("invalid_request");
        if (zone != pin.zone) return unavailable("registry_zone_unsupported");
        if (program == pin.program || program == pin.loader)
            return unavailable("invalid_request");

        const char* reason = "";
        // 1. The mutable registry still runs the pinned image.
        const auto before_raw = read(pin.program);
        if (!context_valid()) return unavailable("context_changed");
        if (!before_raw || before_raw->empty()) return unavailable("registry_unavailable");
        const auto before = pinnedRegistryHeader(pin, *before_raw, reason);
        if (!before) return unavailable(reason);

        // 2. One read of the target: loader header and registry entry together.
        const auto target_raw = read(program);
        if (!context_valid()) return unavailable("context_changed");
        // LEZ Core answers "" both for an absent account and a failed query.
        if (!target_raw || target_raw->empty()) return unavailable("program_unavailable");
        const auto header_state = selectPublicActorStateBounded(true, *target_raw,
            std::string(pin.loader), kProgramActorResponseLimit, 132);
        const auto entry_state = selectPublicActorStateBounded(true, *target_raw,
            std::string(pin.program), kProgramActorResponseLimit,
            kRegistryEntryMaxBytes * 2);
        if (header_state.code == "public_state_malformed" ||
            entry_state.code == "public_state_malformed")
            return unavailable("program_response_malformed");
        if (entry_state.code == "public_state_too_large")
            return unavailable("record_too_large");
        if (!header_state.code.empty() || !entry_state.code.empty())
            return unavailable("program_response_malformed");
        if (!header_state.data_hex) return unavailable("program_header_missing");
        const auto header = decodeProgramLoaderHeader(*header_state.data_hex);
        if (!header) return unavailable("program_header_malformed");

        // 3. The registry identity did not change around the read.
        const auto after_raw = read(pin.program);
        if (!context_valid()) return unavailable("context_changed");
        if (!after_raw || after_raw->empty()) return unavailable("registry_unavailable");
        const auto after = pinnedRegistryHeader(pin, *after_raw, reason);
        if (!after) return unavailable(reason);
        if (*after != *before) return unavailable("registry_changed");

        ProgramRegistryLookup out;
        out.live_image = header->image_id;
        if (!entry_state.data_hex || entry_state.data_hex->empty()) {
            out.status = "not_registered";
            return out;
        }
        const auto bytes = decodeProgramActorHex(*entry_state.data_hex);
        if (!bytes) return unavailable("record_malformed");
        auto decoded = decodeRegistryEntryV1(*bytes);
        if (!decoded.entry) return unavailable(registryDecodeErrorCode(decoded.error));
        // A deployer entry lives at its own program's account (read.rs Kind::check).
        if (decoded.entry->kind != kKindDeployer || decoded.entry->program != program)
            return unavailable("record_wrong_program");
        out.status = decoded.entry->image_id == header->image_id ? "fresh" : "stale";
        out.entry = std::move(decoded.entry);
        return out;
    } catch (const std::exception&) {
        return unavailable("registry_lookup_failed");
    }
}

// JSON for the approval endpoint. Every value is a registry CLAIM except
// status, reason and liveImage. Never a verified rebuild.
inline nlohmann::json programRegistryJson(
    const ProgramRegistryPin& pin, const ProgramRegistryLookup& lookup)
{
    nlohmann::json out{{"status", lookup.status}, {"reason", lookup.reason},
        {"registryProgram", std::string(pin.program)},
        {"registryImage", std::string(pin.image)},
        {"liveImage", lookup.live_image.empty() ? nlohmann::json(nullptr)
                                                : nlohmann::json(lookup.live_image)},
        {"claimVerified", false}, {"claim", nullptr}};
    if (const auto& e = lookup.entry) {
        nlohmann::json features = nlohmann::json::array();
        for (const auto& f : e->build.features) features.push_back(f);
        out["claim"] = {{"name", e->name}, {"version", e->version},
            {"revision", e->revision}, {"frozen", (e->flags & 1) != 0},
            {"author", e->author}, {"imageId", e->image_id},
            {"sourceRepo", e->source.repo}, {"sourceCommit", e->source.commit},
            {"sourceRoot", e->source.docker_root},
            {"sourceArchive", e->source.archive.has_value()},
            {"build", {{"builderImageDigest", e->build.image_digest},
                {"builderImageTag", e->build.image_tag},
                {"risc0Build", e->build.risc0_build},
                {"hostRisc0Rust", e->build.host_risc0_rust},
                {"manifestPath", e->build.manifest_path},
                {"binary", e->build.binary}, {"features", features},
                {"lockSha256", e->build.lock_sha256},
                {"dockerEnvCount", e->build.docker_env.size()}}}};
    }
    return out;
}

// Recorded source-rebuild evidence for the approval endpoint, reported beside
// (never inside) artifactStatus and the registry result. "recorded_match"
// means a recorded no-cache rebuild from source produced the pinned bytes; it
// says nothing about the live chain, which artifactStatus checks, and nothing
// was rebuilt on this device (localRebuild is always false).
inline nlohmann::json recordedSourceRebuildJson(std::string_view zone, std::string_view program)
{
    const auto record = findRecordedSourceRebuild(zone, program);
    if (!record)
        return {{"status", "none"}, {"localRebuild", false}};
    return {{"status", "recorded_match"}, {"localRebuild", false},
        {"completed", std::string(record->completed)},
        {"receiptPath", std::string(record->receipt_path)},
        {"receiptSha256", std::string(record->receipt_sha256)},
        {"sourceRevision", std::string(record->source_revision)},
        {"builderImageId", std::string(record->builder_image_id)},
        {"r0bfSha256", std::string(record->r0bf_sha256)},
        {"userElfSha256", std::string(record->user_elf_sha256)},
        {"imageId", std::string(record->image)}};
}

} // namespace field
