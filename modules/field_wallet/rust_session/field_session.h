/* SPDX-License-Identifier: MIT OR Apache-2.0
 * Experimental Field-owned ABI. Not linked into ordinary release yet.
 * Handles and output allocations are valid only with this library.
 */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef struct FieldSession FieldSession;
typedef uint32_t FieldSessionStatus;
enum { FIELD_SESSION_SUCCESS=0, FIELD_SESSION_BUSY=1, FIELD_SESSION_UNSAFE_PATH=2,
    FIELD_SESSION_STORAGE=3, FIELD_SESSION_WRONG_PASSWORD=4, FIELD_SESSION_RESTORE=5,
    FIELD_SESSION_NETWORK=6, FIELD_SESSION_POISONED=7, FIELD_SESSION_CLOSED=8,
    FIELD_SESSION_INVALID_INPUT=9,FIELD_SESSION_ACCOUNT_NOT_FOUND=10,FIELD_SESSION_KEY_NOT_FOUND=11,FIELD_SESSION_SERIALIZATION=12,FIELD_SESSION_SYNC=13,FIELD_SESSION_HISTORY_PENDING=14,FIELD_SESSION_NO_COMPATIBLE_HISTORY=15, FIELD_SESSION_HEAD_ADVANCED=16, FIELD_SESSION_MISSING_HISTORY=17 };
typedef struct {
    uint64_t position;
    uint8_t commitment[32],recipient[32],receipt_nullifier_hash[32],from_account[32],from_program[32],to_account[32],to_program[32];
    uint8_t* message; size_t message_len;
} FieldPendingEntry;
typedef struct { FieldPendingEntry* entries; size_t count; } FieldPendingList;
FieldSessionStatus field_session_open(const char*,const char*,const char*,FieldSession**);
FieldSessionStatus field_session_create(const char*,const char*,const char*,bool,FieldSession**,char**);
FieldSessionStatus field_session_restore_new(const FieldSession*,const char*,uint32_t);
FieldSessionStatus field_session_save(const FieldSession*);
FieldSessionStatus field_session_open_state(const FieldSession*,bool*,bool*);
FieldSessionStatus field_session_close(const FieldSession*);
void field_session_destroy(FieldSession*);
void field_session_free_mnemonic(char*);
FieldSessionStatus field_session_pending(const FieldSession*,FieldPendingList*);
void field_session_free_pending(FieldPendingList*);
typedef struct { uint8_t id[32]; bool is_public; } FieldAccountEntry;
typedef struct { FieldAccountEntry* entries; size_t count; } FieldAccountList;
typedef struct { uint8_t program[32]; uint8_t* data; size_t len; } FieldActorState;
typedef struct { FieldActorState* actors; size_t count; uint8_t nonce[16]; } FieldAccountSnapshot;
typedef struct { uint8_t npk[32],vpk[1184]; } FieldPrivateReceiveKeys;
typedef struct { uint64_t height,base_fee_exec,base_fee_stor,next_base_fee_exec_floor,next_base_fee_exec_ceiling,
    next_base_fee_stor_floor,next_base_fee_stor_ceiling,max_gas_exec,max_gas_stor; } FieldFeeState;
typedef struct { bool has_gas_limit; uint64_t gas_limit; bool has_max_fee; uint8_t max_fee[16]; uint64_t tip;
    bool has_headroom_blocks; uint64_t headroom_blocks; bool has_payer,payer_is_public; uint8_t payer[32];
    bool has_refund_to; uint8_t refund_to[32]; bool dry_run,allow_revert; } FieldOptions;
FieldSessionStatus field_session_create_account(const FieldSession*,bool,uint8_t (*)[32]);
FieldSessionStatus field_session_accounts(const FieldSession*,FieldAccountList*);
void field_session_free_accounts(FieldAccountList*);
FieldSessionStatus field_session_account(const FieldSession*,const uint8_t (*)[32],bool,FieldAccountSnapshot*);
void field_session_free_account(FieldAccountSnapshot*);
FieldSessionStatus field_session_public_display_accounts(const FieldSession*,const uint8_t (*)[32],size_t,char**);
FieldSessionStatus field_session_balance(const FieldSession*,const uint8_t (*)[32],bool,uint8_t (*)[16]);
FieldSessionStatus field_session_height(const FieldSession*,bool,uint64_t*);
FieldSessionStatus field_session_sync(const FieldSession*,uint64_t);
FieldSessionStatus field_session_head_identity(const FieldSession*,uint64_t*,uint8_t (*)[32]);
FieldSessionStatus field_session_initial_key(const FieldSession*,const uint8_t (*)[32],uint8_t (*)[33]);
FieldSessionStatus field_session_private_keys(const FieldSession*,const uint8_t (*)[32],FieldPrivateReceiveKeys*);
FieldSessionStatus field_session_sequencer(const FieldSession*,char**);
void field_session_free_string(char*);
FieldSessionStatus field_session_fee_state(const FieldSession*,FieldFeeState*);
FieldSessionStatus field_session_poll(const FieldSession*,const uint8_t (*)[32],bool*);
FieldSessionStatus field_session_options(const FieldSession*,const FieldOptions*);
/* These transport functions must only be called by the reviewed C++ Session.
 * Status is adapter transport status; stock_code preserves pinned LEZ error
 * classification. A false/unknown result must never authorize a retry. */
typedef struct {
    uint8_t from[32]; bool source_public; uint32_t recipient_kind; /* 0 public, 1 owned private, 2 foreign private */
    uint8_t to[32],npk[32],vpk[1184],amount[16];
} FieldNativeRequest;
typedef struct { uint32_t kind; uint8_t account[32],program[32]; bool authorizes; } FieldMention;
typedef struct { uint8_t account[32],image[32]; const uint8_t* bytes; size_t len; } FieldDisclosedProgram;
typedef struct { uint32_t kind; uint8_t payer[32]; uint64_t gas_limit,tip; uint8_t max_fee[16],reserve[16];
    bool has_refund_to; uint8_t refund_to[32]; } FieldDeclared;
typedef struct {
    FieldFeeState state; uint64_t cycles; uint8_t fee_at_head[16],reserve_at_head[16]; uint64_t wire_bytes; bool reverted;
    uint64_t headroom_blocks,exec_ceiling,stor_ceiling; uint8_t headroom_reserve[16]; uint64_t claims; uint8_t swept[16]; uint64_t signer_actor_count;
} FieldQuote;
typedef struct { uint32_t stock_code; bool success,is_dry_run,has_hash; uint8_t hash[32]; FieldDeclared fee; FieldQuote dry_run; uint64_t secret_count; } FieldSendResult;
typedef struct {
    uint64_t position; uint8_t commitment[32],receipt_nullifier_hash[32],from_account[32],from_program[32],to_account[32],to_program[32];
    uint8_t recipient[32],definition[32],amount[16],image[32],payer[32]; uint64_t gas; uint8_t max_fee[16];
    const uint8_t* message; size_t message_len; const uint8_t* packed_program; size_t packed_program_len; bool dry_run;
} FieldExactReceiptRequest;
FieldSessionStatus field_session_native_send(const FieldSession*,const FieldNativeRequest*,const FieldOptions*,FieldSendResult*);
FieldSessionStatus field_session_generic_public(const FieldSession*,const FieldMention*,size_t,size_t,const uint8_t*,size_t,const uint8_t (*)[32],const FieldOptions*,FieldSendResult*);
FieldSessionStatus field_session_generic_private(const FieldSession*,const FieldMention*,size_t,size_t,const uint8_t*,size_t,const FieldDisclosedProgram*,const FieldOptions*,FieldSendResult*);
FieldSessionStatus field_session_receive_exact(const FieldSession*,const FieldExactReceiptRequest*,FieldSendResult*);


#ifdef __cplusplus
}
#endif
