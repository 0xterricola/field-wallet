#pragma once
#include "transaction_request_store.h"

namespace field {

inline bool isProviderApprovalOrigin(
    const TransactionRequest& request)
{
    return request.origin == TransactionOrigin::Provider;
}

inline bool isPendingProviderApproval(
    const TransactionRequest& request)
{
    return isProviderApprovalOrigin(request) &&
           request.status == TransactionRequestStatus::Pending;
}

} // namespace field
