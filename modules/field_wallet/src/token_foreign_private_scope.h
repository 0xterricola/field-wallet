// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
#include "permission_store.h"
#include "token_foreign_private_intent.h"

namespace field {
// Caller key must originate from the verified application identity, never
// from the application envelope. This checks source authority only: a foreign
// recipient has no owned-account grant and is independently verified by Core.
inline bool authorizedForeignPrivateTokenSource(const PermissionStore& store,
    const std::string& caller,const std::string& source,const std::string& wallet,
    const std::string& zone,bool private_source) {
    if(caller=="wallet:token"||!token_review::validOwnedPrivateCallerKey(caller)||
       wallet.empty()||!validPermissionZone(zone)||!isProgramCallId(source))return false;
    const auto grant=store.find(caller,source,wallet,zone);
    if(!grant||grant->account_kind!=(private_source?AccountKind::Private:AccountKind::Public)||
       !connectionCapabilitiesAllowed(grant->capabilities)||
       !grant->allows(Capability::AccountIdentityRead)||
       !grant->allows(private_source?Capability::TransactionPropose:Capability::PublicProgramPropose)||
       (!private_source&&privateAccessRequest(grant->capabilities)))return false;
    if(!private_source)return true;
    for(const auto& public_grant:store.all())
        if(public_grant.caller_key==caller&&public_grant.wallet_storage_path==wallet&&public_grant.zone_id==zone&&
           public_grant.account_kind==AccountKind::Public&&
           connectionCapabilitiesAllowed(public_grant.capabilities)&&
           !privateAccessRequest(public_grant.capabilities)&&public_grant.allows(Capability::AccountIdentityRead))return true;
    return false;
}
}
