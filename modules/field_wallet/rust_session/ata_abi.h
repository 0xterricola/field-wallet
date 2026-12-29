/* SPDX-License-Identifier: MIT OR Apache-2.0 */
#pragma once
#include "field_session.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct{
 uint32_t route; /* 0 create, 1 direct->ATA, 2 ATA->ATA, 3 ATA->direct, 4 direct->raw, 5 ATA->raw */
 uint8_t zone[32],ata_program[32],ata_image[32],token_program[32],token_image[32],definition[32],
 owner[32],recipient_owner[32],source_holding[32],destination_holding[32],amount[16];
 bool ata_immutable,token_immutable;
 uint8_t source_state_hash[32],destination_state_hash[32],definition_state_hash[32];
 uint64_t head_height;uint8_t head_hash[32];
 const uint8_t* ata_packed;size_t ata_packed_len;
 const uint8_t* token_packed;size_t token_packed_len;
} FieldAtaRequest;
/* Synchronous, one-shot local durable journal callback; must not re-enter FieldSession. */
typedef bool (*FieldAtaCommitAttempt)(void*);
FieldSessionStatus field_session_ata_send(const FieldSession*,const FieldAtaRequest*,const FieldOptions*,FieldAtaCommitAttempt,void*,FieldSendResult*);
#ifdef __cplusplus
}
#endif
