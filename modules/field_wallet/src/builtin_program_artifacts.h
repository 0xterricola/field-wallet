#pragma once

#include "pinned_program_artifact.h"
#include <array>

namespace field {

// Application-controlled deployment pins, never provider-supplied claims.
// This record establishes expected artifact identity only.
// It does not authorize execution or attest contract safety.

inline constexpr std::array<std::string_view, 3>
    kTestimonialTestnetV1Segments{
        "222792a0a6904ebc3119470a020c4652fd7b5607e8b0b12b23efb09175c28733",
        "573c47147980ecf2afc04b1167ac51a47e07e4272836da13cde38c8afe070153",
        "47852fb96b44f8d0e4cdf79c7b30c27ac21c036f34ee87cc4681e8fc36450c7e"
    };

inline constexpr PinnedProgramArtifact kTestimonialTestnetV1{
    "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb",
    "7977543bb29c3b2fe7c6b89b4968c88b82a4e741af72cc874af47cc09ec45779",
    "fefefefefefefefefefefefefefefefefefefefefefefefefefefefefefefefe",
    "f33b1a7b43aeeb6bb4d6c79adcf2decb79d0e4204d42ca8c5e23c0c2cdff40e9",
    "dde98ef035715fb1c54f7fd812ba2c9ea7a0af6a4ba66903ac0e33e185c55a7a",
    215668,
    kTestimonialTestnetV1Segments
};

inline constexpr std::string_view kTestimonialV1ManifestSha256 =
    "745faa25fbef586836a8de2588e7df0ac949460cd1606fdd6305c93d8635373b";

// Recorded source-rebuild evidence for a pinned artifact: an operator's no-cache
// rebuild from source whose outputs equal the pinned bytes. It is RECORDED
// evidence shipped with the app (the receipt in programs/testimonial/
// deployments/lez-testnet-v1/reproduction/), never a rebuild on this device and
// never a registry claim. It describes the pinned bytes, not the live chain;
// the live bytecode match stays a separate check.
struct RecordedSourceRebuild {
    std::string_view completed;      // when the rebuild finished (local time)
    std::string_view receipt_path;   // in this repository
    std::string_view receipt_sha256;
    std::string_view source_revision; // LEZ revision the guest was built in
    std::string_view builder_image_id;
    std::string_view r0bf_sha256;
    std::string_view user_elf_sha256; // must equal the pinned artifact
    std::string_view image;           // must equal the pinned artifact
};

inline constexpr RecordedSourceRebuild kTestimonialV1RecordedRebuild{
    "2026-12-21T23:11-08:00",
    "programs/testimonial/deployments/lez-testnet-v1/reproduction/2026-12-21-nocache/receipt.json",
    "4dc0160260cb633fe72d50674ef74d0ad375f0700727034135c4dee8f080abfd",
    "347821138182b9daf09b5a8472ef003d959f51b2",
    "sha256:73cdefe78bb483a0868d54139db31153f89d4483e55b970123740a5127b70256",
    "971fb44aee0e7564fcc6c54ef01f7252b728f4b84f00e402453eebf044f17bfb",
    "dde98ef035715fb1c54f7fd812ba2c9ea7a0af6a4ba66903ac0e33e185c55a7a",
    "f33b1a7b43aeeb6bb4d6c79adcf2decb79d0e4204d42ca8c5e23c0c2cdff40e9"
};

inline std::optional<RecordedSourceRebuild> findRecordedSourceRebuild(
    std::string_view zone, std::string_view program)
{
    if (zone == kTestimonialTestnetV1.zone &&
        program == kTestimonialTestnetV1.program &&
        kTestimonialV1RecordedRebuild.user_elf_sha256 == kTestimonialTestnetV1.user_elf_sha256 &&
        kTestimonialV1RecordedRebuild.image == kTestimonialTestnetV1.image)
        return kTestimonialV1RecordedRebuild;

    return std::nullopt;
}

inline std::optional<PinnedProgramArtifact> findBuiltinProgramArtifact(
    std::string_view zone, std::string_view program)
{
    if (zone == kTestimonialTestnetV1.zone &&
        program == kTestimonialTestnetV1.program)
        return kTestimonialTestnetV1;

    return std::nullopt;
}

} // namespace field
