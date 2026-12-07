#pragma once

// Transaction submission master switch.
//
// Submission stays closed independently of zone binding, fee review and the
// approval flow: a verified zone pin alone must never open broadcast. Every
// ordinary build keeps it closed, and the matching unit tests assert it.
//
// The only exception is the explicitly enabled testnet-only build
// configuration (CMake -DFIELD_WALLET_TESTNET_SUBMISSION=ON). That build
// still refuses submission outside its intended environment: an explicit
// per-run opt-in, a disposable wallet environment and the reviewed testnet
// zone (testnet_activation.h), checked on every execution.

namespace field {

#if defined(FIELD_WALLET_TESTNET_SUBMISSION_BUILD)
inline constexpr bool kTransactionSubmissionEnabled = true;
#else
inline constexpr bool kTransactionSubmissionEnabled = false;
#endif

} // namespace field
