/* SPDX-License-Identifier: MIT OR Apache-2.0 */
#pragma once
#include "ata_abi.h"
#include "token_receive_abi.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct{
 FieldAtaRequest base; /* route 6 ATA->owned private, 7 ATA->foreign private */
 const uint8_t* receive_link;size_t receive_link_len;
 FieldTokenReceiveEvidence receive_evidence;
} FieldAtaPrivateRequest;
FieldSessionStatus field_session_ata_private_send(const FieldSession*,const FieldAtaPrivateRequest*,const FieldOptions*,FieldAtaCommitAttempt,void*,FieldSendResult*);
#ifdef __cplusplus
}
#endif
