// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
#include "private_inbox.h"
#include <nlohmann/json.hpp>
#include <optional>
#include <string>
#include <utility>

namespace field {
// Consume the observation even on mismatch; no second invocation can reuse
// it. A new receipt context must re-read the actual current head and state.
template<class Observation>
std::optional<Observation> takeReceiptObservation(std::optional<Observation>& cached,
    const NativePendingCredit& credit,const std::string& payer,const nlohmann::json& terms,
    const std::string& scope,const std::string& zone){
    auto held=std::exchange(cached,std::nullopt);
    if(!held||held->credit!=credit||held->payer!=payer||held->terms!=terms||
        !terms.is_object()||terms.value("scopeHash",std::string{})!=scope||
        terms.value("zone",std::string{})!=zone||scope.empty()||zone.empty())
        return std::nullopt;
    return held;
}
} // namespace field
