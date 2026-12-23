#pragma once

// App-origin public program call, review only (app-neutral).
//
// An app connected with the public_program.propose scope may ask Field to
// review one call to a public program: the zone it expects, the program ID
// and the exact instruction bytes the app encoded. Field binds the request to
// the app, wallet, approved account and verified zone, persists it durably,
// and shows the user the exact bytes, plus any decoding an evidence adapter
// provides (program_instruction_preview.h). Field never rewrites the instruction.
//
// This is not an execution route. Official lez_core 0.8.1 cannot safely
// authorize a signer-gated public program call (its generic adapter drops
// the account authorization), so supportedExecutionRoute() refuses this kind
// and the store never moves it out of Pending or Rejected.

#include <cstddef>
#include <string>

namespace field {

// Upper bound for one reviewed instruction, in bytes (hex is twice as long).
inline constexpr std::size_t kProgramInstructionMaxBytes = 2048;

namespace program_call_detail {
inline bool lowerHex(const std::string& value)
{
    for (const char c : value)
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f')))
            return false;
    return true;
}
} // namespace program_call_detail

// A canonical, nonzero 64-hex zone or program ID.
inline bool isProgramCallId(const std::string& value)
{
    return value.size() == 64 && program_call_detail::lowerHex(value) &&
           value.find_first_not_of('0') != std::string::npos;
}

// nullptr when the program ID and instruction can be reviewed as given;
// otherwise the named reason.
inline const char* programCallRefusal(const std::string& program_id,
                                      const std::string& instruction_hex)
{
    if (!isProgramCallId(program_id))
        return "program_id_invalid";
    if (instruction_hex.empty())
        return "program_instruction_empty";
    if (instruction_hex.size() % 2 != 0 || !program_call_detail::lowerHex(instruction_hex))
        return "program_instruction_invalid";
    if (instruction_hex.size() > 2 * kProgramInstructionMaxBytes)
        return "program_instruction_too_long";
    return nullptr;
}

} // namespace field
