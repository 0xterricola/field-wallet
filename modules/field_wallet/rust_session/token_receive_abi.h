/* SPDX-License-Identifier: MIT OR Apache-2.0 */
#pragma once
#include "field_session.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {
  uint8_t zone[32],program[32],image[32],definition[32]; bool immutable;
  const uint8_t* link; size_t link_len; bool has_anchor; uint64_t anchor_height; uint8_t anchor_head[32],anchor_history[32];
} FieldTokenReceiveVerify;
typedef struct {
  uint8_t link_hash[32],recipient[32],init_tx[32],init_payer[32],commitment[32],init_block[32],head_hash[32],history_hash[32];
  uint8_t init_nonce[16]; uint64_t init_height,head_height; bool recovery_bound;
} FieldTokenReceiveEvidence;
typedef struct {
  FieldTokenReceiveVerify request; FieldTokenReceiveEvidence evidence;
  uint8_t source[32],amount[16],source_state_hash[32]; bool source_public;
  const uint8_t* packed_program; size_t packed_program_len;
} FieldTokenForeignSend;
typedef struct {
  uint8_t zone[32],program[32],image[32],definition[32],recipient[32],payer[32]; bool immutable;
  const uint8_t* packed_program; size_t packed_program_len;
} FieldTokenReceiveInit;
typedef struct {FieldTokenReceiveInit init; uint8_t tx_hash[32];} FieldTokenReceiveCapture;
typedef struct {uint8_t zone[32],program[32],image[32],definition[32],recipient[32]; bool immutable;} FieldTokenReceiveRecover;
typedef struct {uint8_t bytes[2018];} FieldTokenReceiveLink;
FieldSessionStatus field_session_token_head_descendant(const FieldSession*,const FieldTokenReceiveInit*,uint64_t,const uint8_t (*)[32],uint64_t,const uint8_t (*)[32]);
FieldSessionStatus field_session_token_receive_verify(const FieldSession*,const FieldTokenReceiveVerify*,FieldTokenReceiveEvidence*);
FieldSessionStatus field_session_token_foreign_send(const FieldSession*,const FieldTokenForeignSend*,const FieldOptions*,FieldSendResult*);
FieldSessionStatus field_session_token_receive_init(const FieldSession*,const FieldTokenReceiveInit*,const FieldOptions*,FieldSendResult*);
FieldSessionStatus field_session_token_receive_capture(const FieldSession*,const FieldTokenReceiveCapture*,FieldTokenReceiveLink*);
FieldSessionStatus field_session_token_receive_recover(const FieldSession*,const FieldTokenReceiveRecover*,FieldTokenReceiveLink*);
FieldSessionStatus field_session_token_receive_get(const FieldSession*,const FieldTokenReceiveVerify*,const uint8_t (*)[32],FieldTokenReceiveLink*);
#ifdef __cplusplus
}
#endif
