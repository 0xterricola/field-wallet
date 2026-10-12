#ifndef FIELD_TRANSACTION_SIGNING_POLICY_H
#define FIELD_TRANSACTION_SIGNING_POLICY_H

#include "transaction_request_store.h"

namespace field {

inline const char* signingRouteError(
    SigningSource source,
    bool using_keycard)
{
    if (source == SigningSource::Unknown)
        return "signing_source_unknown";

    if (!using_keycard && source != SigningSource::Software)
        return "hardware_signing_required";

    if (using_keycard && source != SigningSource::Keycard)
        return "signing_source_mismatch";

    return nullptr;
}

} // namespace field

#endif
