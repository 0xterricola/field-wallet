// SPDX-License-Identifier: MIT OR Apache-2.0
#include "token_receive_verification_status.h"
#ifdef NDEBUG
#undef NDEBUG // These regression assertions are required in Release too.
#endif
#include <cassert>
#ifdef FIELD_ATA_EMBEDDED_TESTS
#include <logos_test.h>
#endif
#include <iostream>
using namespace field::token_review;
#ifdef FIELD_ATA_EMBEDDED_TESTS
LOGOS_TEST(recipient_verification_status_regression)
#else
int main()
#endif
{
    const nlohmann::json marker={{"code",kRecipientVerificationInProgress},{"retryable",true}};
    assert(recipientVerificationPending(marker));assert(!recipientVerificationPending(std::nullopt));
    auto forged=marker;forged["recipient"]=std::string(64,'a');assert(!recipientVerificationPending(forged));
    forged=marker;forged["retryable"]=false;assert(!recipientVerificationPending(forged));
    const nlohmann::json op={{"success",false},{"tx_hash",""},{"error",kRecipientVerificationInProgress},{"is_dry_run",false}};
    assert(recipientVerificationPendingOperation(false,true,op.dump()));
    assert(!recipientVerificationPendingOperation(true,true,op.dump()));
    assert(!recipientVerificationPendingOperation(false,false,op.dump()));
    forged=op;forged["tx_hash"]=std::string(64,'a');assert(!recipientVerificationPendingOperation(false,true,forged.dump()));
    forged=op;forged["success"]=true;assert(!recipientVerificationPendingOperation(false,true,forged.dump()));
    assert(!recipientVerificationPendingOperation(false,true,"malformed"));
    assert(nlohmann::json::parse(recipientVerificationPendingResponse())==nlohmann::json({{"ok",false},{"code",kRecipientVerificationInProgress},{"retryable",true}}));
    std::cout<<"Recipient verification pending classification PASS\n";
}
