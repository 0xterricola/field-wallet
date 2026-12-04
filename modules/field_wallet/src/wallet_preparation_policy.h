#ifndef FIELD_WALLET_PREPARATION_POLICY_H
#define FIELD_WALLET_PREPARATION_POLICY_H

#include "approval_authorization.h"
#include "provider_validation.h"

#include <string>

namespace field {

inline bool mayPrepareWalletPublicTransfer(
    const logos::LogosCaller& caller,
    const std::string& account_id,
    const std::string& destination_account_id,
    const std::string& amount_le16_hex)
{
    return isTrustedApprovalCaller(caller) &&
           isAccountIdHex(account_id) &&
           isAccountIdHex(destination_account_id) &&
           isAmountLe16Hex(amount_le16_hex) &&
           amount_le16_hex.find_first_not_of('0') !=
               std::string::npos;
}

} // namespace field

#endif
