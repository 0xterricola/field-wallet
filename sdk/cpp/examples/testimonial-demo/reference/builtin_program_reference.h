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
