#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace field {

// The arguments consumed by LEZ Core's generic public transaction FFI.
// The route-specific builders validate and populate this plan.
struct GenericPublicPlan {
    std::vector<std::string> account_ids;
    std::uint64_t root_mention = 0;
    std::vector<bool> signing_requirements;
    std::vector<std::uint8_t> message;
    std::string payer_account_id;
    std::vector<std::string> actor_program_ids;
};

} // namespace field
