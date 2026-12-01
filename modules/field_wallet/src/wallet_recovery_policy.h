#pragma once

#include "transaction_request_store.h"

namespace field {

inline bool isPendingWalletRequest(
    const TransactionRequest& request)
{
    return request.origin == TransactionOrigin::Wallet &&
           request.status == TransactionRequestStatus::Pending;
}

} // namespace field
