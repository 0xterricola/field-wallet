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

inline std::optional<PinnedProgramArtifact> findBuiltinProgramArtifact(
    std::string_view zone, std::string_view program)
{
    if (zone == kTestimonialTestnetV1.zone &&
        program == kTestimonialTestnetV1.program)
        return kTestimonialTestnetV1;

    return std::nullopt;
}

} // namespace field
