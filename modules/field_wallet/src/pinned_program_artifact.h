#pragma once

#include "program_source_identity.h"

namespace field {

// Construct exclusively from a trusted, application-controlled registry.
// Never populate from provider proposals or application-supplied metadata.
struct PinnedProgramArtifact {
    std::string_view zone;
    std::string_view program;
    std::string_view loader;
    std::string_view image;
    std::string_view user_elf_sha256;
    std::size_t user_elf_size;
    std::span<const std::string_view> segment_accounts;
};

// Hash: trusted SHA256 implementation returning canonical lowercase hex.
// Resolve: trusted public-chain reader accepting (account, loader).
// Transport failures must return nullopt, not fabricated empty state.
//
// This verifies artifact identity only. It does not establish independent
// source reproducibility, contract safety or execution authorization.
template<class Hash, class Resolve>
ProgramArtifactMatch comparePinnedProgramArtifact(
    const PinnedProgramArtifact& expected,
    std::string_view observed_zone,
    std::string_view observed_program,
    std::span<const std::uint8_t> reference,
    Hash&& sha256,
    Resolve&& resolve)
{
    using R = ProgramArtifactMatch;

    for (auto value : {
        expected.zone, expected.program, expected.loader,
        expected.image, expected.user_elf_sha256
    }) {
        if (!isProgramIdentityHex(value, 64))
            return R::ContextMismatch;
    }

    if (expected.zone != observed_zone ||
        expected.program != observed_program)
        return R::ContextMismatch;

    if (expected.segment_accounts.empty())
        return R::ContextMismatch;

    if (expected.segment_accounts.size() > kLoaderSegmentCountLimit)
        return R::SegmentLimit;

    std::set<std::string_view> accounts;

    for (auto account : expected.segment_accounts) {
        if (!isProgramIdentityHex(account, 64) ||
            account == expected.program ||
            !accounts.insert(account).second)
            return R::ContextMismatch;
    }

    if (reference.empty())
        return R::EvidenceUnavailable;

    if (reference.size() > kProgramEvidenceByteBudget ||
        expected.user_elf_size > kProgramEvidenceByteBudget)
        return R::BudgetExceeded;

    if (reference.size() != expected.user_elf_size ||
        sha256(reference) != expected.user_elf_sha256)
        return R::BytecodeMismatch;

    auto header = resolve(expected.program, expected.loader);

    if (!header)
        return R::EvidenceUnavailable;

    if (header->size() != 66)
        return R::MalformedHeader;

    const auto header_hex = loaderBytesHex(*header);

    std::size_t index = 0;
    bool unexpected_account = false;

    auto read_segment =
        [&](const std::string& account)
            -> std::optional<std::vector<std::uint8_t>> {
        if (index >= expected.segment_accounts.size() ||
            account != expected.segment_accounts[index]) {
            unexpected_account = true;
            return std::nullopt;
        }

        ++index;
        return resolve(account, expected.loader);
    };

    auto result = compareProgramArtifact(
        expected.zone,
        observed_zone,
        expected.program,
        observed_program,
        header_hex,
        expected.image,
        reference,
        read_segment
    );

    if (unexpected_account)
        return R::ContextMismatch;

    if ((result == R::MatchImmutable ||
         result == R::MatchMutable) &&
        index != expected.segment_accounts.size())
        return R::ContextMismatch;

    return result;
}

} // namespace field
