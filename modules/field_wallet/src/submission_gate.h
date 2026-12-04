#pragma once

// Transaction submission master switch.
//
// Submission stays closed independently of zone binding, fee review and the
// approval flow: a verified zone pin alone must never open broadcast. Flipping
// this requires a reviewed commit after end-to-end execution validation, and
// the matching unit test asserts it is still closed.

namespace field {

inline constexpr bool kTransactionSubmissionEnabled = false;

} // namespace field
