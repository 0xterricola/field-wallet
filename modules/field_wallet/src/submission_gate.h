#pragma once

// Mutually exclusive submission build modes.
// Neither mode bypasses transaction execution safeguards.
// Builds selecting neither mode remain preview-only.

#if defined(FIELD_WALLET_TESTNET_SUBMISSION_BUILD) && \
    defined(FIELD_WALLET_TESTNET_RELEASE_BUILD)
#error "Conflicting Field Wallet submission modes"
#endif

// Loopback-only demo build (local_devnet.h). Never combined with either
// testnet mode, never released or catalogued.
#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD) && \
    (defined(FIELD_WALLET_TESTNET_SUBMISSION_BUILD) || \
     defined(FIELD_WALLET_TESTNET_RELEASE_BUILD))
#error "The local devnet build excludes every testnet submission mode"
#endif

namespace field {

#if defined(FIELD_WALLET_TESTNET_SUBMISSION_BUILD)
inline constexpr bool kIsolatedTestnetSubmissionBuild = true;
#else
inline constexpr bool kIsolatedTestnetSubmissionBuild = false;
#endif

#if defined(FIELD_WALLET_TESTNET_RELEASE_BUILD)
inline constexpr bool kTestnetReleaseBuild = true;
#else
inline constexpr bool kTestnetReleaseBuild = false;
#endif

#if defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
inline constexpr bool kLocalDevnetBuild = true;
#else
inline constexpr bool kLocalDevnetBuild = false;
#endif

#if defined(FIELD_WALLET_LOCAL_DEVNET_ALL_ROUTES) && !defined(FIELD_WALLET_LOCAL_DEVNET_BUILD)
#error "The all-routes acceptance variant exists only inside the local devnet build"
#endif

// Loopback devnet acceptance variant (CMake FIELD_WALLET_LOCAL_DEVNET_ALL_ROUTES):
// the devnet build with every wallet-owned native route enabled, for
// end-to-end tests against a disposable local sequencer.
#if defined(FIELD_WALLET_LOCAL_DEVNET_ALL_ROUTES)
inline constexpr bool kLocalDevnetAllRoutes = true;
#else
inline constexpr bool kLocalDevnetAllRoutes = false;
#endif

inline constexpr bool kTransactionSubmissionEnabled =
    kIsolatedTestnetSubmissionBuild || kTestnetReleaseBuild || kLocalDevnetBuild;

} // namespace field
