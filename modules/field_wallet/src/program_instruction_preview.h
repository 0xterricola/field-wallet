#pragma once
#include <nlohmann/json.hpp>
#include <string>
namespace field {
// Exact requested bytes only. Registry identity evidence is separate; an IDL
// must be independently fetched, hash-checked and decoded before any decoded
// fields can be displayed. No execution is authorized by this preview.
inline nlohmann::json programEffectPreview(const std::string&, const std::string&,
                                           const std::string& instruction_hex)
{
    return {{"kind", "raw_instruction"}, {"instructionHex", instruction_hex},
        {"instructionBytes", instruction_hex.size() / 2}, {"adapter", nullptr},
        {"decoded", nullptr}, {"decodeStatus", "no_adapter"}};
}
} // namespace field
