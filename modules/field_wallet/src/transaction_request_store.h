#ifndef FIELD_TRANSACTION_REQUEST_STORE_H
#define FIELD_TRANSACTION_REQUEST_STORE_H

#include "fee_review.h"
#include "receipt_evidence.h"
#include "provider_validation.h"

#include "provider_permissions.h"
#include "program_call_review.h"
#include "generic_approval_intent.h"
#include "token_foreign_private_intent.h"
#include "token_receive_link_intent.h"
#include "token_associated_proposal.h"
#include "token_associated_private_intent.h"
#include "private_recipient_keys.h"

#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace field {

enum class TransactionRequestStatus {
    Pending,
    Executing,
    Succeeded,
    Rejected,
    ExecutionFailed,
    Indeterminate,
    // Seen on chain by a status poll after submission (or after an
    // indeterminate outcome that carried a hash). Inclusion is not proof
    // of successful execution: a reverted public action is included too.
    Included
};

enum class TransactionRequestKind {
    PublicNativeTransfer,
    PrivateToPublicNativeTransfer,
    PublicToOwnedPrivateNativeTransfer,
    PrivateToOwnedPrivateNativeTransfer,
    // App-origin public program call; separate generic approval barrier.
    PublicProgramCallReview,
    // Wallet-owned sends to another user's account (foreign_transfer.h):
    // public -> foreign private (LEZ Core transfer_shielded), owned private ->
    // foreign private (transfer_private), both by the recipient's public
    // receive keys; and owned private -> another user's public account that
    // is already in the public state (transfer_deshielded).
    PublicToForeignPrivateNativeTransfer,
    PrivateToForeignPrivateNativeTransfer,
    PrivateToForeignPublicNativeTransfer
};

enum class TransactionOrigin {
    Provider,
    Wallet
};

inline bool isProviderTransaction(TransactionOrigin origin)
{
    return origin == TransactionOrigin::Provider;
}

inline bool isWalletTransaction(TransactionOrigin origin)
{
    return origin == TransactionOrigin::Wallet;
}

enum class SigningSource {
    Unknown,
    Software,
    Keycard
};

struct TransactionRequest {
    TransactionOrigin origin = TransactionOrigin::Provider;
    std::uint64_t id = 0;
    // Empty for requests written before wallet scoping was introduced.
    std::string wallet_storage_path;

    TransactionRequestKind kind =
        TransactionRequestKind::PublicNativeTransfer;

    std::string caller_key;
    std::string module_name;
    std::string module_instance;

    std::string account_id;
    AccountKind account_kind = AccountKind::Public;

    // Independent of active hardware connection state.
    SigningSource signing_source = SigningSource::Unknown;

    // For the two foreign private kinds destination_account_id is the
    // recipient's nullifier public key (64 hex) and this is its ML-KEM-768
    // viewing public key (2368 hex). Public keys only; empty for every other
    // kind.
    std::string destination_account_id;
    std::string destination_viewing_key_hex;
    std::string amount_le16_hex;

    // App-origin native transfer (public -> public): the verified zone the
    // app's grant was bound to when it proposed. A wallet request adopted
    // from such a proposal carries the same zone and the proposal's ID
    // (source_request_id); the proposal records the wallet request it was
    // adopted into (adopted_request_id). Links are mutual and immutable.
    std::string app_zone_id;
    std::uint64_t source_request_id = 0;
    std::uint64_t adopted_request_id = 0;

    // App-origin public program call; excluded from native transfer execution.
    std::string program_zone_id;
    std::string program_id;
    std::string program_instruction_hex;
    std::string token_definition;
    std::optional<token_review::Intent> token_approval;
    // V9 distinct public→owned-private fungible-token request. Legacy V8
    // readers cannot reinterpret this as a public token transfer.
    std::string token_route;
    std::string token_private_recipient;
    std::optional<token_review::OwnedPrivateIntent> private_token_approval;
    // Durable unsigned preview in flight, or unverifiable outcome from it.
    // This is NOT an execution approval and must never authorize a retry.
    bool private_token_preview = false;
    // V10 canonical, bounded public receive envelope for revalidation on resume.
    // The wallet journal is owner-only; never project this field into Activity.
    std::string token_receive_request, token_receive_request_sha256;
    std::optional<token_review::ForeignPrivateIntent> foreign_token_approval;
    std::optional<token_review::ReceiveLinkIntent> token_link_approval;
    std::optional<nlohmann::json> token_link_metadata;
    std::string associated_token_payload;
    std::optional<token_review::AssociatedIntent> associated_token_approval;
    std::optional<token_review::AssociatedPrivateIntent> associated_private_approval;
    // Set atomically only immediately before a generic submission attempt.
    // A pending app proposal or fee quote is never an execution approval.
    std::optional<generic_approval::Review> program_approval;
    std::string program_approval_digest;

    TransactionRequestStatus status =
        TransactionRequestStatus::Pending;

    std::string result;
    // Presentation only: set by the initial fee-check path when its result
    // is durably indeterminate. Never used to authorize retry or recovery.
    bool initial_fee_check_unverified = false;

    // Dry-run fee review for this exact request (gate 4). Requests without
    // one, including every request written before journal v5, are not
    // eligible for execution.
    std::optional<FeeReview> fee_review;
    // Public Send: the user's approved maximum, reviewed without signing.
    std::optional<UserMaximumReview> user_maximum_review;
};

inline bool ownedPrivateTokenRequest(const TransactionRequest& q)
{
    return q.kind==TransactionRequestKind::PublicProgramCallReview &&
        token_review::privateTokenRoute(q.token_route) &&
        (!token_review::privateInitializeRoute(q.token_route)||q.origin==TransactionOrigin::Wallet) &&
        q.account_kind==(token_review::privateSourceRoute(q.token_route)?AccountKind::Private:AccountKind::Public)&&q.signing_source==SigningSource::Software&&
        token_review::validOwnedPrivateCallerKey(q.caller_key)&&
        (q.origin==TransactionOrigin::Wallet?q.caller_key=="wallet:token":
            q.caller_key=="module|"+std::to_string(q.module_name.size())+":"+q.module_name+
                "|"+std::to_string(q.module_instance.size())+":"+q.module_instance)&&
        token_review::ownedPrivateCallShape(q.program_zone_id,q.program_id,q.account_id,
            q.token_private_recipient,q.token_definition,q.program_instruction_hex,q.token_route);
}

// Draft structural check only. Core must decode and independently verify
// the envelope against the selected request before review or attempt.
inline bool foreignPrivateTokenRequest(const TransactionRequest& q) {
    const bool priv=q.token_route==token_review::kForeignPrivateSource;
    if(!priv&&q.token_route!=token_review::kForeignPublicSource)return false;
    if(!token_review::foreignTokenReceiveRequestSyntax(q.token_receive_request)||
       sha256Hex(q.token_receive_request)!=q.token_receive_request_sha256)return false;
    if(q.program_instruction_hex.size()!=98)return false;
    auto plan=buildTokenTransferPlan(q.account_id,q.token_private_recipient,q.token_definition,q.program_id,
                                     q.program_instruction_hex.substr(66));
    return q.kind==TransactionRequestKind::PublicProgramCallReview&&
        token_review::validOwnedPrivateCallerKey(q.caller_key)&&
        (q.origin==TransactionOrigin::Wallet?
            q.caller_key=="wallet:token"&&q.module_name=="Field Wallet"&&q.module_instance.empty():
            q.caller_key!="wallet:token"&&!q.module_name.empty()&&
            q.caller_key=="module|"+std::to_string(q.module_name.size())+":"+q.module_name+
            "|"+std::to_string(q.module_instance.size())+":"+q.module_instance)&&
        q.program_zone_id==kTokenDeployment.zone&&q.program_id==kTokenDeployment.program&&
        q.signing_source==SigningSource::Software&&q.account_kind==(priv?AccountKind::Private:AccountKind::Public)&&
        q.token_private_recipient!=q.account_id&&q.token_private_recipient!=q.token_definition&&
        plan&&loaderBytesHex(plan->message)==q.program_instruction_hex;
}

inline bool receiveLinkTokenRequest(const TransactionRequest& q) {
    const auto plan=buildTokenInitializationPlan(q.token_private_recipient,q.token_definition,q.program_id);
    return q.token_route==token_review::kReceiveLinkRoute&&q.kind==TransactionRequestKind::PublicProgramCallReview&&
        q.origin==TransactionOrigin::Wallet&&q.caller_key=="wallet:token"&&q.module_name=="Field Wallet"&&
        q.module_instance.empty()&&q.account_kind==AccountKind::Public&&q.signing_source==SigningSource::Software&&
        q.program_zone_id==kTokenDeployment.zone&&q.program_id==kTokenDeployment.program&&
        q.account_id!=q.token_private_recipient&&q.account_id!=q.token_definition&&q.account_id!=q.program_id&&
        plan&&loaderBytesHex(plan->message)==q.program_instruction_hex;
}

inline std::optional<token_review::AssociatedCall> associatedTokenCall(const TransactionRequest& q){
    if(q.token_route!=token_review::kAtaRoute||q.kind!=TransactionRequestKind::PublicProgramCallReview||
       q.account_kind!=AccountKind::Public||q.signing_source!=SigningSource::Software||
       q.program_zone_id!=token_review::kAtaDeployment.zone||!token_review::validOwnedPrivateCallerKey(q.caller_key)||
       !(q.origin==TransactionOrigin::Wallet?q.caller_key=="wallet:token"&&q.module_name=="Field Wallet"&&q.module_instance.empty():
          q.caller_key!="wallet:token"&&q.caller_key=="module|"+std::to_string(q.module_name.size())+":"+q.module_name+
          "|"+std::to_string(q.module_instance.size())+":"+q.module_instance))return std::nullopt;
    auto c=token_review::parseAssociatedProposal(q.account_id,q.program_id,q.associated_token_payload);
    auto p=c?token_review::associatedPlan(*c):std::nullopt;
    if(!c||!p||c->definition!=q.token_definition||loaderBytesHex(p->call.message)!=q.program_instruction_hex)return std::nullopt;
    return c;
}
inline bool associatedTokenRequest(const TransactionRequest& q){return associatedTokenCall(q).has_value();}

inline bool associatedPrivateTokenRequest(const TransactionRequest& q){
    const bool foreign=q.token_route==token_review::kAssociatedForeignPrivateRoute;
    if(!foreign&&q.token_route!=token_review::kAssociatedOwnedPrivateRoute)return false;
    if(q.kind!=TransactionRequestKind::PublicProgramCallReview||q.account_kind!=AccountKind::Public||
       q.signing_source!=SigningSource::Software||q.program_zone_id!=token_review::kAtaDeployment.zone||
       q.program_id!=token_review::kAtaDeployment.program||!token_review::validOwnedPrivateCallerKey(q.caller_key)||
       !(q.origin==TransactionOrigin::Wallet?q.caller_key=="wallet:token"&&q.module_name=="Field Wallet"&&q.module_instance.empty():
          q.caller_key!="wallet:token"&&q.caller_key=="module|"+std::to_string(q.module_name.size())+":"+q.module_name+
          "|"+std::to_string(q.module_instance.size())+":"+q.module_instance))return false;
    const auto instruction=token_review::associatedPrivateInstruction(q.account_id,q.token_private_recipient,q.token_definition,
         q.program_instruction_hex.size()==226?q.program_instruction_hex.substr(194):std::string{});
    if(!instruction||*instruction!=q.program_instruction_hex)return false;
    return foreign?(token_review::foreignTokenReceiveRequestSyntax(q.token_receive_request)&&sha256Hex(q.token_receive_request)==q.token_receive_request_sha256):
         q.token_receive_request.empty()&&q.token_receive_request_sha256.empty();
}

// Both pinned public-source foreign-token quote paths enter a keyless,
// read-only Rust branch before any signing or submission. Keep this narrowly
// scoped to wallet-origin typed requests, never a private-source stock preview.
inline bool keylessPublicForeignPreview(const TransactionRequest& q){
    return q.origin==TransactionOrigin::Wallet&&q.account_kind==AccountKind::Public&&
       ((q.token_route==token_review::kAssociatedForeignPrivateRoute&&associatedPrivateTokenRequest(q))||
        (q.token_route==token_review::kForeignPublicSource&&foreignPrivateTokenRequest(q)));
}
// Recognize only the exact no-hash result envelope from the keyless adapter:
// either a known categorical refusal or a successful dry quote that could not
// be used as a fee review. This releases the preview marker, NOT the fee review.
// Unexpected result shapes, generic internal/poisoned errors, and any hash
// remain indeterminate. The legacy status code labels are pinned.
inline bool keylessPublicForeignPreviewFailure(const TransactionRequest& q,const std::string& payload)try{
    if(!keylessPublicForeignPreview(q))return false;
    const auto r=nlohmann::json::parse(payload,nullptr,false);
    if(!r.is_object()||r.size()!=6||!r.contains("success")||!r["success"].is_boolean()||
       !r.contains("tx_hash")||r["tx_hash"]!=""||!r.contains("is_dry_run")||!r["is_dry_run"].is_boolean()||
       !r.contains("dry_run")||!r.contains("fee")||!r.contains("error")||!r["error"].is_string())return false;
    if(r["success"]==true)return r["is_dry_run"]==true&&r["dry_run"].is_object()&&
        r["fee"].is_object()&&r["error"]=="";
    if(r["is_dry_run"]!=false||!r["dry_run"].is_null()||!r["fee"].is_null())return false;
    const auto prefix=q.token_route==token_review::kAssociatedForeignPrivateRoute?
        std::string("associated private token result: "):std::string("async token result: ");
    const auto error=r["error"].get<std::string>();
    for(int code:{3,8,10,11,12,16,17,20,21,26})
        if(error==prefix+std::to_string(code))return true;
    return false;
}catch(...){return false;}
// Pinned WalletCore 34782113 enters send_proven for private mentions.
// Its dry-run exits before proving/signing/sending, and the Session holds its
// mutex while setting/resetting dry_run. Only the exact completed stock RPC
// refusal is recognizable; interrupted, transport-unknown, generic internal,
// malformed or hash-bearing results are deliberately not recoverable.
inline bool privateForeignPreview(const TransactionRequest& q){
    return q.origin==TransactionOrigin::Wallet&&q.account_kind==AccountKind::Private&&
        q.token_route==token_review::kForeignPrivateSource&&foreignPrivateTokenRequest(q);
}
inline bool privateForeignPreviewRpcFailure(const TransactionRequest& q,const std::string& payload)try{
    if(!privateForeignPreview(q))return false;
    const auto r=nlohmann::json::parse(payload,nullptr,false);
    return r.is_object()&&r==nlohmann::json{{"success",false},{"tx_hash",""},
        {"is_dry_run",false},{"dry_run",nullptr},{"fee",nullptr},{"error","async token result: 8"}};
}catch(...){return false;}
inline bool supportsUnsignedForeignPreviewRecovery(const TransactionRequest& q){
    return keylessPublicForeignPreview(q)||privateForeignPreview(q);
}
inline bool recognizableUnsignedForeignPreviewFailure(const TransactionRequest& q,const std::string& payload){
    return keylessPublicForeignPreviewFailure(q,payload)||privateForeignPreviewRpcFailure(q,payload);
}
inline bool recoverableUnsignedForeignPreview(const TransactionRequest& q){
    return supportsUnsignedForeignPreviewRecovery(q)&&q.status==TransactionRequestStatus::Indeterminate&&
        q.private_token_preview&&q.initial_fee_check_unverified&&
        !q.program_approval&&!q.private_token_approval&&!q.token_approval&&!q.foreign_token_approval&&
        !q.token_link_approval&&!q.associated_token_approval&&!q.associated_private_approval&&
        q.program_approval_digest.empty()&&recognizableUnsignedForeignPreviewFailure(q,q.result);
}

inline bool typedPrivateDeliveryRequest(const TransactionRequest& q) {
    return ownedPrivateTokenRequest(q)||foreignPrivateTokenRequest(q)||receiveLinkTokenRequest(q)||associatedPrivateTokenRequest(q);
}

// The durable review must be bound to the exact app proposal and storage
// scope. Session and freshness checks are enforced by the adapter.
inline bool programApprovalMatches(const TransactionRequest& q,
    const generic_approval::Review& review,const std::string& digest)
{
    const auto& i=review.identity;
    std::optional<std::string> calculated;
    if(associatedPrivateTokenRequest(q)){
        if(q.token_approval||q.private_token_approval||q.foreign_token_approval||q.token_link_approval||q.associated_token_approval||
           q.private_token_preview||!q.associated_private_approval)return false;
        const auto& a=*q.associated_private_approval;
        if(a.route!=q.token_route||a.recipient!=q.token_private_recipient||a.definition!=q.token_definition||
           a.request_hash!=q.token_receive_request_sha256||generic_approval::canonicalTerms(a.root)!=generic_approval::canonicalTerms(review))return false;
        calculated=token_review::digest(a);
    } else if(q.associated_private_approval)return false;
    else if(associatedTokenRequest(q)){
        if(q.token_approval||q.private_token_approval||q.foreign_token_approval||q.token_link_approval||q.private_token_preview||!q.associated_token_approval)return false;
        const auto& a=*q.associated_token_approval;
        if(associatedTokenCall(q)!=a.call||generic_approval::canonicalTerms(a.root)!=generic_approval::canonicalTerms(review))return false;
        calculated=token_review::digest(a);
    } else if(q.associated_token_approval||!q.associated_token_payload.empty())return false;
    else if(receiveLinkTokenRequest(q)){
        if(q.token_approval||q.private_token_approval||q.foreign_token_approval||q.private_token_preview||!q.token_link_approval)return false;
        const auto& i=*q.token_link_approval;
        if(i.holder!=q.token_private_recipient||i.definition!=q.token_definition||
           generic_approval::canonicalTerms(i.root)!=generic_approval::canonicalTerms(review))return false;
        calculated=token_review::digest(i);
    } else if(foreignPrivateTokenRequest(q)) {
        if(q.token_approval||q.private_token_approval||q.private_token_preview||!q.foreign_token_approval)return false;
        const auto& f=*q.foreign_token_approval;
        if(f.route!=q.token_route||f.recipient!=q.token_private_recipient||f.definition!=q.token_definition||
           f.request_hash!=q.token_receive_request_sha256||
           generic_approval::canonicalTerms(f.root)!=generic_approval::canonicalTerms(review))return false;
        calculated=token_review::digest(f);
    } else if (ownedPrivateTokenRequest(q)) {
        if(q.token_approval||q.private_token_preview||!q.private_token_approval||
           q.private_token_approval->route!=q.token_route||
           q.private_token_approval->definition!=q.token_definition||
           q.private_token_approval->recipient!=q.token_private_recipient||
           q.private_token_approval->payer!=q.account_id||
           generic_approval::canonicalTerms(q.private_token_approval->root)!=generic_approval::canonicalTerms(review))
            return false;
        calculated=token_review::digest(*q.private_token_approval);
    } else {
        if(!q.token_route.empty()||!q.token_private_recipient.empty()||q.private_token_approval||
           q.private_token_preview||q.token_definition.empty() != !q.token_approval) return false;
        if (q.token_approval && (q.token_approval->definition != q.token_definition ||
            generic_approval::canonicalTerms(q.token_approval->root) != generic_approval::canonicalTerms(review) ||
            i.image != kTokenDeployment.image || i.idl_sha256 != token_review::kIdlSha256))
            return false;
        calculated=q.token_approval ? token_review::digest(*q.token_approval) : generic_approval::digest(review);
    }
    return calculated&&*calculated==digest&&i.request_id==q.id&&
        i.caller_key==q.caller_key&&i.wallet_scope_hash==sha256Hex(q.wallet_storage_path)&&
        i.zone==q.program_zone_id&&i.signer==q.account_id&&i.program==q.program_id&&
        i.instruction_hex==q.program_instruction_hex;
}

// The result an Executing request receives when a restart recovers it as
// Indeterminate without any recorded outcome.
inline constexpr const char* kRecoveredAfterRestart = "recovered_after_restart";

// The hash a submitted or indeterminate request can be polled by: the
// stored LEZ result's 64-hex tx_hash. Requests without one stay as they are.
inline std::optional<std::string> pollableTxHash(const TransactionRequest& request)
{
    if (request.status != TransactionRequestStatus::Succeeded &&
        request.status != TransactionRequestStatus::Indeterminate)
        return std::nullopt;

    const auto doc = nlohmann::json::parse(request.result, nullptr, false);
    if (!doc.is_object() || !doc.contains("tx_hash") || !doc["tx_hash"].is_string())
        return std::nullopt;

    const std::string hash = doc["tx_hash"].get<std::string>();
    if (!isCanonicalTxHash(hash))
        return std::nullopt;
    return hash;
}

inline TransferRoute transferRouteFor(TransactionRequestKind kind)
{
    return kind == TransactionRequestKind::PublicNativeTransfer
        ? TransferRoute::PublicTransaction
        : TransferRoute::PrivacyPreserving;
}

inline bool isWalletRequestForStorage(
    const TransactionRequest& request,
    const std::string& storage_path)
{
    return request.origin == TransactionOrigin::Wallet &&
           !storage_path.empty() &&
           request.wallet_storage_path == storage_path;
}

inline bool walletTokenRequest(const TransactionRequest& request)
{
    return request.origin == TransactionOrigin::Wallet &&
        request.kind == TransactionRequestKind::PublicProgramCallReview &&
        !request.token_definition.empty() && request.caller_key == "wallet:token" &&
        request.module_name == "Field Wallet" && request.module_instance.empty();
}

inline bool isProviderRequestForStorage(
    const TransactionRequest& request,
    const std::string& storage_path)
{
    return request.origin == TransactionOrigin::Provider &&
           !storage_path.empty() &&
           request.wallet_storage_path == storage_path;
}

// The wallet owner can inspect attempts from any app in the same wallet and
// zone, even if that app's grant was later revoked. Pending/rejected approvals
// are not transactions and remain separate from Activity.
inline bool isProviderProgramActivity(const TransactionRequest& request,
                                      const std::string& storage_path,
                                      const std::string& zone)
{
    return (isProviderRequestForStorage(request,storage_path) ||
        (walletTokenRequest(request) && isWalletRequestForStorage(request,storage_path))) && !zone.empty() &&
        request.kind==TransactionRequestKind::PublicProgramCallReview &&
        (request.account_kind==AccountKind::Public||typedPrivateDeliveryRequest(request)) && request.program_zone_id==zone &&
        ((request.program_approval.has_value() &&
          programApprovalMatches(request,*request.program_approval,request.program_approval_digest)) ||
         (typedPrivateDeliveryRequest(request)&&request.private_token_preview&&
          request.status!=TransactionRequestStatus::Pending&&request.status!=TransactionRequestStatus::Rejected)) &&
        request.adopted_request_id==0 &&
        request.status!=TransactionRequestStatus::Pending &&
        request.status!=TransactionRequestStatus::Rejected;
}

inline bool isWalletActivityRequestForStorage(const TransactionRequest& request,
    const std::string& storage_path,const std::string& zone)
{
    return (isWalletRequestForStorage(request,storage_path) && !walletTokenRequest(request))||
        isProviderProgramActivity(request,storage_path,zone);
}



// Wallet-owned, software-signed transfer between two distinct private
// accounts of this wallet (LEZ Core transfer_private_owned). The fee is a
// private fee paid inside the proof by the sender (see
// privatePreviewFeeSafetyError in public_fee_safety.h).
inline bool isValidWalletPrivateTransferRequest(
    const TransactionRequest& request)
{
    return request.origin == TransactionOrigin::Wallet &&
           request.kind ==
               TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer &&
           request.account_kind == AccountKind::Private &&
           request.signing_source == SigningSource::Software &&
           !request.wallet_storage_path.empty() &&
           request.caller_key.empty() &&
           request.module_name.empty() &&
           request.module_instance.empty() &&
           isAccountIdHex(request.account_id) &&
           isAccountIdHex(request.destination_account_id) &&
           request.account_id != request.destination_account_id &&
           isAmountLe16Hex(request.amount_le16_hex) &&
           request.amount_le16_hex.find_first_not_of('0') !=
               std::string::npos;
}

// Wallet-owned, software-signed deshielding: from an owned private account
// to an owned public account of this wallet (LEZ Core transfer_deshielded).
// It reuses the PrivateToPublicNativeTransfer kind with wallet origin;
// provider requests of that kind keep their shape and are never executed.
// The recipient must already be in the public state (no first credit).
inline bool isValidWalletDeshieldingRequest(
    const TransactionRequest& request)
{
    return request.origin == TransactionOrigin::Wallet &&
           request.kind ==
               TransactionRequestKind::PrivateToPublicNativeTransfer &&
           request.account_kind == AccountKind::Private &&
           request.signing_source == SigningSource::Software &&
           !request.wallet_storage_path.empty() &&
           request.caller_key.empty() &&
           request.module_name.empty() &&
           request.module_instance.empty() &&
           isAccountIdHex(request.account_id) &&
           isAccountIdHex(request.destination_account_id) &&
           request.account_id != request.destination_account_id &&
           isAmountLe16Hex(request.amount_le16_hex) &&
           request.amount_le16_hex.find_first_not_of('0') !=
               std::string::npos;
}

namespace detail {
inline bool walletOwnedSoftwareSend(const TransactionRequest& request, AccountKind source)
{
    return request.origin == TransactionOrigin::Wallet &&
           request.account_kind == source &&
           request.signing_source == SigningSource::Software &&
           !request.wallet_storage_path.empty() &&
           request.caller_key.empty() &&
           request.module_name.empty() &&
           request.module_instance.empty() &&
           // A wallet Send adopted from an app proposal carries the
           // proposal's zone and ID together; nothing else carries either.
           request.app_zone_id.empty() == (request.source_request_id == 0) &&
           request.adopted_request_id == 0 &&
           isAccountIdHex(request.account_id) &&
           isAmountLe16Hex(request.amount_le16_hex) &&
           request.amount_le16_hex.find_first_not_of('0') != std::string::npos;
}
} // namespace detail

// Wallet-owned, software-signed send to another user's private account by
// its public receive keys: from a public account (transfer_shielded) or an
// owned private account (transfer_private). LEZ delivers the credit as a
// pending message; it is the recipient's wallet that receives it.
inline bool isValidWalletForeignPrivateRequest(const TransactionRequest& request)
{
    const bool shielded =
        request.kind == TransactionRequestKind::PublicToForeignPrivateNativeTransfer;
    const bool private_source =
        request.kind == TransactionRequestKind::PrivateToForeignPrivateNativeTransfer;
    if (!shielded && !private_source)
        return false;
    return detail::walletOwnedSoftwareSend(request,
               shielded ? AccountKind::Public : AccountKind::Private) &&
           makePrivateRecipientKeys(request.destination_account_id,
                                    request.destination_viewing_key_hex).has_value() &&
           request.destination_account_id == detail::canonicalHex(
               request.destination_account_id, kNullifierPublicKeyHexLength).value_or("") &&
           request.destination_viewing_key_hex == detail::canonicalHex(
               request.destination_viewing_key_hex, kViewingPublicKeyHexLength).value_or("");
}

// Wallet-owned, software-signed deshielding to another user's public account
// that is already in the public state (checked at preparation and again
// before execution; no first credit).
inline bool isValidWalletForeignDeshieldingRequest(const TransactionRequest& request)
{
    return request.kind == TransactionRequestKind::PrivateToForeignPublicNativeTransfer &&
           detail::walletOwnedSoftwareSend(request, AccountKind::Private) &&
           isAccountIdHex(request.destination_account_id) &&
           request.account_id != request.destination_account_id &&
           request.destination_viewing_key_hex.empty();
}

inline bool isForeignTransferKind(TransactionRequestKind kind)
{
    return kind == TransactionRequestKind::PublicToForeignPrivateNativeTransfer ||
           kind == TransactionRequestKind::PrivateToForeignPrivateNativeTransfer ||
           kind == TransactionRequestKind::PrivateToForeignPublicNativeTransfer;
}

// The wallet-owned routes whose source is a private account: the fee is a
// private fee paid inside the proof by the sender.
inline bool isValidWalletPrivateSourceRequest(
    const TransactionRequest& request)
{
    return isValidWalletPrivateTransferRequest(request) ||
           isValidWalletDeshieldingRequest(request) ||
           (request.kind == TransactionRequestKind::PrivateToForeignPrivateNativeTransfer &&
            isValidWalletForeignPrivateRequest(request)) ||
           isValidWalletForeignDeshieldingRequest(request);
}

inline bool isValidWalletShieldingRequest(
    const TransactionRequest& request)
{
    return request.origin == TransactionOrigin::Wallet &&
           request.kind ==
               TransactionRequestKind::PublicToOwnedPrivateNativeTransfer &&
           request.account_kind == AccountKind::Public &&
           request.signing_source == SigningSource::Software &&
           !request.wallet_storage_path.empty() &&
           request.caller_key.empty() &&
           request.module_name.empty() &&
           request.module_instance.empty() &&
           isAccountIdHex(request.account_id) &&
           isAccountIdHex(request.destination_account_id) &&
           request.account_id != request.destination_account_id &&
           isAmountLe16Hex(request.amount_le16_hex) &&
           request.amount_le16_hex.find_first_not_of('0') !=
               std::string::npos;
}

// ---- App-proposed native transfers (every supported native route) ----
//
// An app holding the zone-bound transaction-proposal grant may propose any
// supported native route. It never executes one: the wallet user adopts the
// exact proposal into a wallet-owned Send (adoptProviderTransfer), which is
// reviewed, approved and executed like any Send (app_transfer_authority.h).
// A private source or an owned private destination additionally needs the
// separate private-account approval (provider_permissions.h).
inline bool isAppNativeTransferKind(TransactionRequestKind kind)
{
    switch (kind) {
    case TransactionRequestKind::PublicNativeTransfer:
    case TransactionRequestKind::PublicToOwnedPrivateNativeTransfer:
    case TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer:
    case TransactionRequestKind::PrivateToPublicNativeTransfer:
    case TransactionRequestKind::PublicToForeignPrivateNativeTransfer:
    case TransactionRequestKind::PrivateToForeignPrivateNativeTransfer:
        return true;
    default:
        return false;
    }
}

inline AccountKind appSourceKind(TransactionRequestKind kind)
{
    return kind == TransactionRequestKind::PublicNativeTransfer ||
                   kind == TransactionRequestKind::PublicToOwnedPrivateNativeTransfer ||
                   kind == TransactionRequestKind::PublicToForeignPrivateNativeTransfer
        ? AccountKind::Public : AccountKind::Private;
}

inline bool appForeignPrivateKind(TransactionRequestKind kind)
{
    return kind == TransactionRequestKind::PublicToForeignPrivateNativeTransfer ||
           kind == TransactionRequestKind::PrivateToForeignPrivateNativeTransfer;
}

// The shape of an app proposal of any native route. Zone-bound; a foreign
// private recipient is named by its complete public receive keys only.
inline bool isValidAppTransferProposal(const TransactionRequest& request)
{
    if (request.origin != TransactionOrigin::Provider ||
        !isAppNativeTransferKind(request.kind) ||
        request.account_kind != appSourceKind(request.kind) ||
        request.caller_key.empty() || request.module_name.empty() ||
        request.wallet_storage_path.empty() ||
        !isProgramCallId(request.app_zone_id) || request.source_request_id != 0 ||
        !isAccountIdHex(request.account_id) ||
        !isAmountLe16Hex(request.amount_le16_hex) ||
        request.amount_le16_hex.find_first_not_of('0') == std::string::npos)
        return false;
    // Keycard signs Public Send only.
    if (request.signing_source != SigningSource::Software &&
        !(request.kind == TransactionRequestKind::PublicNativeTransfer &&
          request.signing_source == SigningSource::Keycard))
        return false;
    if (appForeignPrivateKind(request.kind))
        return makePrivateRecipientKeys(request.destination_account_id,
                                        request.destination_viewing_key_hex).has_value() &&
               request.destination_account_id == detail::canonicalHex(
                   request.destination_account_id, kNullifierPublicKeyHexLength).value_or("") &&
               request.destination_viewing_key_hex == detail::canonicalHex(
                   request.destination_viewing_key_hex, kViewingPublicKeyHexLength).value_or("");
    return request.destination_viewing_key_hex.empty() &&
           isAccountIdHex(request.destination_account_id) &&
           request.account_id != request.destination_account_id;
}

// The wallet kind a proposal is adopted as: the same route, except that an
// app's private -> public proposal becomes owned deshielding or deshielding
// to another user's account, as the wallet's own inventory decides.
inline bool adoptedKindMatches(TransactionRequestKind proposal, TransactionRequestKind wallet)
{
    return proposal == wallet ||
           (proposal == TransactionRequestKind::PrivateToPublicNativeTransfer &&
            wallet == TransactionRequestKind::PrivateToForeignPublicNativeTransfer);
}

inline bool isValidWalletExecutionRequest(
    const TransactionRequest& request)
{
    return request.origin == TransactionOrigin::Wallet &&
           request.kind ==
               TransactionRequestKind::PublicNativeTransfer &&
           request.account_kind == AccountKind::Public &&
           request.caller_key.empty() &&
           request.module_name.empty() &&
           request.module_instance.empty() &&
           isAccountIdHex(request.account_id) &&
           isAccountIdHex(request.destination_account_id) &&
           isAmountLe16Hex(request.amount_le16_hex) &&
           request.amount_le16_hex.find_first_not_of('0') !=
               std::string::npos &&
           (request.signing_source == SigningSource::Software ||
            request.signing_source == SigningSource::Keycard);
}

inline bool foreignSenderReceiptMatches(const token_review::ForeignPrivateIntent& i,
    const std::string& expected_hash,const nlohmann::json& d,const nlohmann::json& receipt,
    const nlohmann::json& evidence) try {
        if(!d.is_object()||!d.contains("tx_hash")||d["tx_hash"]!=expected_hash||
           !token_review::canonicalTerms(i)||!validSequencerReceipt(receipt,expected_hash,i.root.identity.zone)||
           (d.contains("field_receipt_v1")&&d["field_receipt_v1"]!=receipt))return false;
        const auto charge=detail::parseU128Decimal(receipt["charged"].get<std::string>());
        const auto refund=detail::parseU128Decimal(receipt["refund"].get<std::string>());
        if(!charge||!refund||!*charge||*charge>~detail::u128(0)-*refund)return false;
        const bool priv=token_review::foreignPrivateSource(i);
        const auto tip=detail::parseU128Decimal(receipt["tip"].get<std::string>());
        // Pinned LEZ 0.4.1 private-refund threshold: a settlement dust tip
        // below this limit is protocol behavior, not a declared user tip.
        constexpr detail::u128 minimum_private_refund=1000000;
        if(!tip||(!priv&&*tip!=0)||
           (priv&&((*refund>0&&(*tip!=0||*refund<=minimum_private_refund))||
                   (*refund==0&&*tip>minimum_private_refund))))return false;
        if(!evidence.is_object()||evidence.size()!=(priv?9:11)||
           evidence.value("route",std::string{})!=i.route||evidence.value("deliveryMode",std::string{})!=i.delivery||
           evidence.value("transactionKind",std::string{})!=(priv||!i.recovery_bound?"privacy_preserving":"public")||
           !evidence.contains("sourceRootVerified")||evidence["sourceRootVerified"]!=!priv||
           !evidence.contains("imageBound")||!evidence["imageBound"].is_boolean()||
           (priv&&evidence["imageBound"]!=true)||(!priv&&i.recovery_bound&&evidence["imageBound"]!=false)||
           evidence.value("deliveryEvidence",std::string{})!=(priv?"sealed_publication":i.recovery_bound?"public_root_only":"public_root_recovery")||
           !evidence.contains("recipientCreditVerified")||evidence["recipientCreditVerified"]!=false||
           evidence.value("feeModel",std::string{})!=(priv?"private_reserve_not_cap":"public_maximum")||
           !generic_approval::canonicalDecimal(evidence.value("reserve",std::string{}))||detail::parseU128Decimal(evidence.value("reserve",std::string{}))!=*charge+*refund)return false;
        if(priv){
            if(std::stoull(receipt["gas_exec"].get<std::string>())<kPrivateVerifyGas||!d.contains("fee"))return false;
            const auto f=detail::parseDeclaredFee(d["fee"]);
            const auto payer=detail::base58AccountId(i.root.identity.signer);
            if(!f||!payer||f->kind!=FeeKind::Private||f->payer!=*payer||f->tip!="0"||!f->refund_to.empty())return false;
            const auto reserve=detail::parseU128Decimal(f->reserve);
            if(!reserve||*reserve!=*charge+*refund)return false;
        }else{
            const auto cap=detail::parseU128Decimal(i.root.approved_maximum);
            if(!cap||evidence.value("maxFee",std::string{})!=i.root.approved_maximum||
               evidence.value("gasLimit",std::string{})!=std::to_string(i.root.gas_limit)||*charge+*refund>*cap||
               std::stoull(receipt["gas_exec"].get<std::string>())>i.root.gas_limit||
               std::stoull(receipt["gas_stor"].get<std::string>())!=i.root.wire_bytes)return false;
        }
    return true;
} catch(const std::exception&) { return false; }

// Read-only helper input is derived from the persisted review, never from
// caller-provided transaction fields. Both programs are mutable; the public
// transaction does not cryptographically bind their images at settlement.
inline std::optional<nlohmann::json> associatedReceiptQuery(const token_review::AssociatedIntent& i){
    const auto p=token_review::associatedPlan(i.call);
    if(!p||!token_review::canonicalTerms(i))return std::nullopt;
    return nlohmann::json{{"route",token_review::kAtaRoute},{"operation",i.call.operation},
        {"sourceKind",i.call.source_kind},{"destinationKind",i.call.destination_kind},{"owner",i.call.owner},
        {"sourceHolding",p->source_holding},{"destinationHolding",p->destination_holding},{"definition",i.call.definition},
        {"tokenProgram",kTokenDeployment.program},{"ataProgram",token_review::kAtaDeployment.program},
        {"destinationInput",i.call.destination_owner},{"amountLe16",i.call.amount_le16},
        {"instructionHex",i.root.identity.instruction_hex},{"gasLimit",std::to_string(i.root.gas_limit)},{"maxFee",i.root.approved_maximum}};
}
inline bool associatedReceiptMatches(const token_review::AssociatedIntent& i,const std::string& hash,
    const nlohmann::json& d,const nlohmann::json& receipt,const nlohmann::json& evidence)try{
    auto expected=associatedReceiptQuery(i);
    const auto p=token_review::associatedPlan(i.call);
    if(!expected||!p||!d.is_object()||!d.contains("tx_hash")||d["tx_hash"]!=hash||
       !validSequencerReceipt(receipt,hash,i.root.identity.zone)||
       (d.contains("field_receipt_v1")&&d["field_receipt_v1"]!=receipt))return false;
    nlohmann::json actors=nlohmann::json::array();
    for(size_t n=0;n<p->call.account_ids.size();++n)actors.push_back({
        {"account",p->call.account_ids[n]},{"program",p->call.actor_program_ids[n]},{"authorizes",p->call.signing_requirements[n]}});
    expected->update(nlohmann::json{{"transactionKind","public"},{"rootMention",p->call.root_mention},{"actors",actors},
        {"feePayer",i.call.owner},{"tip","0"},{"imageBound",false},{"recipientCreditVerified",false}});
    if(*expected!=evidence)return false;
    const auto cap=detail::parseU128Decimal(i.root.approved_maximum);
    const auto charge=detail::parseU128Decimal(receipt.at("charged").get<std::string>());
    const auto refund=detail::parseU128Decimal(receipt.at("refund").get<std::string>());
    const auto tip=detail::parseU128Decimal(receipt.at("tip").get<std::string>());
    if(!cap||!charge||!refund||!tip||*tip!=0||!*charge||*charge>~detail::u128(0)-*refund||
       *charge+*refund>*cap||std::stoull(receipt.at("gas_exec").get<std::string>())>i.root.gas_limit||
       std::stoull(receipt.at("gas_stor").get<std::string>())!=i.root.wire_bytes)return false;
    // If dispatch journal carries fee declaration, it must agree. Recovered
    // hash-only journals rely on the independently checked tx declaration.
    if(d.contains("fee")){
        auto f=detail::parseDeclaredFee(d["fee"]);auto payer=detail::base58AccountId(i.call.owner);
        if(!f||!payer||f->kind!=FeeKind::Public||f->payer!=*payer||f->tip!="0"||
           f->gas_limit!=std::to_string(i.root.gas_limit)||f->max_fee!=i.root.approved_maximum)return false;
    }
    return true;
}catch(...){return false;}

inline std::optional<nlohmann::json> associatedPrivateReceiptQuery(const token_review::AssociatedPrivateIntent& i){
    if(!token_review::canonicalTerms(i))return std::nullopt;
    return nlohmann::json{{"route",i.route},{"owner",i.root.identity.signer},{"sourceHolding",i.source_holding},
        {"recipient",i.recipient},{"definition",i.definition},{"tokenProgram",kTokenDeployment.program},
        {"ataProgram",token_review::kAtaDeployment.program},{"amountLe16",i.amount_le16},{"instructionHex",i.root.identity.instruction_hex},
        {"recoveryBound",i.recovery_bound},{"gasLimit",std::to_string(i.root.gas_limit)},{"maxFee",i.root.approved_maximum}};
}
inline bool associatedPrivateReceiptMatches(const token_review::AssociatedPrivateIntent& i,const std::string& hash,
    const nlohmann::json& d,const nlohmann::json& receipt,const nlohmann::json& evidence)try{
    auto expected=associatedPrivateReceiptQuery(i);const auto owner=i.root.identity.signer;
    if(!expected||!d.is_object()||!d.contains("tx_hash")||d["tx_hash"]!=hash||!validSequencerReceipt(receipt,hash,i.root.identity.zone)||
       (d.contains("field_receipt_v1")&&d["field_receipt_v1"]!=receipt))return false;
    const bool owned=!token_review::associatedPrivateForeign(i),proof=owned||!i.recovery_bound;
    nlohmann::json actors=nlohmann::json::array({
        {{"account",owner},{"program",token_review::kAtaDeployment.program},{"authorizes",true}},
        {{"account",i.source_holding},{"program",kTokenDeployment.program},{"authorizes",false}}});
    if(proof)actors.push_back({{"account",owner},{"program",std::string(64,'0')},{"authorizes",false}});
    expected->update(nlohmann::json{{"transactionKind",proof?"privacy_preserving":"public"},{"rootMention",0},{"actors",actors},
        {"feePayer",owner},{"tip","0"},{"ataImageBound",false},{"tokenImageBound",owned},{"recipientCreditVerified",false},
        {"deliveryEvidence",owned?"atomic_private_proof":i.recovery_bound?"public_root_applied":"public_root_recovery_bound"}});
    if(*expected!=evidence)return false;
    const auto cap=detail::parseU128Decimal(i.root.approved_maximum),charge=detail::parseU128Decimal(receipt.at("charged").get<std::string>()),
        refund=detail::parseU128Decimal(receipt.at("refund").get<std::string>()),tip=detail::parseU128Decimal(receipt.at("tip").get<std::string>());
    const auto exec=std::stoull(receipt.at("gas_exec").get<std::string>());
    if(!cap||!charge||!refund||!tip||*tip!=0||!*charge||*charge>~detail::u128(0)-*refund||*charge+*refund>*cap||
       exec>i.root.gas_limit||(proof&&exec<kPrivateVerifyGas)||std::stoull(receipt.at("gas_stor").get<std::string>())!=i.root.wire_bytes)return false;
    if(d.contains("fee")){
        auto f=detail::parseDeclaredFee(d["fee"]);auto payer=detail::base58AccountId(owner);
        if(!f||!payer||f->kind!=FeeKind::Public||f->payer!=*payer||f->tip!="0"||f->gas_limit!=std::to_string(i.root.gas_limit)||f->max_fee!=i.root.approved_maximum)return false;
    }
    return true;
}catch(...){return false;}

class TransactionRequestStore {
public:

    std::optional<std::uint64_t> createProgramCallReview(TransactionRequest request)
    {
        request.id = next_id_;
        if (request.kind != TransactionRequestKind::PublicProgramCallReview ||
            request.status != TransactionRequestStatus::Pending ||
            !restore(request))
            return std::nullopt;
        return request.id;
    }

    std::optional<std::uint64_t> createWalletShieldingTransfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        const std::string& wallet_storage_path)
    {
        TransactionRequest request;
        request.id = next_id_;
        request.origin = TransactionOrigin::Wallet;
        request.kind =
            TransactionRequestKind::PublicToOwnedPrivateNativeTransfer;
        request.account_kind = AccountKind::Public;
        request.signing_source = SigningSource::Software;
        request.wallet_storage_path = wallet_storage_path;
        request.account_id = account_id;
        request.destination_account_id = destination_account_id;
        request.amount_le16_hex = amount_le16_hex;

        if (!isValidWalletShieldingRequest(request) || !restore(request))
            return std::nullopt;

        return request.id;
    }

    std::optional<std::uint64_t> createWalletPrivateTransfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        const std::string& wallet_storage_path)
    {
        TransactionRequest request;
        request.id = next_id_;
        request.origin = TransactionOrigin::Wallet;
        request.kind =
            TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer;
        request.account_kind = AccountKind::Private;
        request.signing_source = SigningSource::Software;
        request.wallet_storage_path = wallet_storage_path;
        request.account_id = account_id;
        request.destination_account_id = destination_account_id;
        request.amount_le16_hex = amount_le16_hex;

        if (!isValidWalletPrivateTransferRequest(request) || !restore(request))
            return std::nullopt;

        return request.id;
    }

    std::optional<std::uint64_t> createWalletDeshieldingTransfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        const std::string& wallet_storage_path)
    {
        TransactionRequest request;
        request.id = next_id_;
        request.origin = TransactionOrigin::Wallet;
        request.kind =
            TransactionRequestKind::PrivateToPublicNativeTransfer;
        request.account_kind = AccountKind::Private;
        request.signing_source = SigningSource::Software;
        request.wallet_storage_path = wallet_storage_path;
        request.account_id = account_id;
        request.destination_account_id = destination_account_id;
        request.amount_le16_hex = amount_le16_hex;

        if (!isValidWalletDeshieldingRequest(request) || !restore(request))
            return std::nullopt;

        return request.id;
    }

    // The three foreign routes. For the private-recipient kinds `recipient`
    // carries the receive keys; for foreign deshielding it is unused and
    // destination_account_id names the public account.
    std::optional<std::uint64_t> createWalletForeignTransfer(
        TransactionRequestKind kind,
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::optional<PrivateRecipientKeys>& recipient,
        const std::string& amount_le16_hex,
        const std::string& wallet_storage_path)
    {
        TransactionRequest request;
        request.id = next_id_;
        request.origin = TransactionOrigin::Wallet;
        request.kind = kind;
        request.account_kind = kind == TransactionRequestKind::PublicToForeignPrivateNativeTransfer
            ? AccountKind::Public : AccountKind::Private;
        request.signing_source = SigningSource::Software;
        request.wallet_storage_path = wallet_storage_path;
        request.account_id = account_id;
        if (kind == TransactionRequestKind::PrivateToForeignPublicNativeTransfer) {
            if (recipient)
                return std::nullopt;
            request.destination_account_id = destination_account_id;
        } else {
            if (!recipient)
                return std::nullopt;
            request.destination_account_id = recipient->npk_hex;
            request.destination_viewing_key_hex = recipient->vpk_hex;
        }
        request.amount_le16_hex = amount_le16_hex;
        if (!(isValidWalletForeignPrivateRequest(request) ||
              isValidWalletForeignDeshieldingRequest(request)) ||
            !restore(request))
            return std::nullopt;
        return request.id;
    }

    std::optional<std::uint64_t> createWalletPublicTransfer(
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        SigningSource signing_source,
        const std::string& wallet_storage_path = {})
    {
        if (!isAccountIdHex(account_id) ||
            !isAccountIdHex(destination_account_id) ||
            !isAmountLe16Hex(amount_le16_hex) ||
            amount_le16_hex.find_first_not_of('0') ==
                std::string::npos ||
            signing_source == SigningSource::Unknown) {
            return std::nullopt;
        }

        // Zero marks an exhausted allocator: never wrap to an old ID.
        if (next_id_ == 0)
            return std::nullopt;
        const std::uint64_t id = next_id_;

        TransactionRequest request;
        request.id = id;
        request.origin = TransactionOrigin::Wallet;
        request.wallet_storage_path = wallet_storage_path;
        request.kind = TransactionRequestKind::PublicNativeTransfer;
        request.account_id = account_id;
        request.account_kind = AccountKind::Public;
        request.signing_source = signing_source;
        request.destination_account_id = destination_account_id;
        request.amount_le16_hex = amount_le16_hex;

        if (!requests_.emplace(id, std::move(request)).second)

            return std::nullopt;

        advanceId(id);
        return id;
    }

    std::optional<std::uint64_t> createPublicTransfer(
        const std::string& caller_key,
        const std::string& module_name,
        const std::string& module_instance,
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        SigningSource signing_source,
        const std::string& wallet_storage_path = {},
        const std::string& app_zone_id = {})
    {
        if (!app_zone_id.empty() && !isProgramCallId(app_zone_id))
            return std::nullopt;
        if (caller_key.empty() ||
            module_name.empty() ||
            account_id.empty() ||
            destination_account_id.empty() ||
            amount_le16_hex.empty()) {
            return std::nullopt;
        }

        // Zero marks an exhausted allocator: never wrap to an old ID.
        if (next_id_ == 0)
            return std::nullopt;
        const std::uint64_t id = next_id_;

        TransactionRequest request;
        request.id = id;
        request.wallet_storage_path = wallet_storage_path;
        request.kind =
            TransactionRequestKind::PublicNativeTransfer;
        request.caller_key = caller_key;
        request.module_name = module_name;
        request.module_instance = module_instance;
        request.account_id = account_id;
        request.account_kind = AccountKind::Public;
        request.signing_source = signing_source;
        request.destination_account_id = destination_account_id;
        request.amount_le16_hex = amount_le16_hex;
        request.app_zone_id = app_zone_id;

        if (!requests_.emplace(id, std::move(request)).second)

            return std::nullopt;

        advanceId(id);

        return id;
    }

    // Adopts one pending app proposal (public -> public, zone-bound) into a
    // wallet-owned Public Send with exactly its terms. The proposal is linked
    // to the new request and can never be adopted again; the new request goes
    // through the ordinary wallet review, approval and execution.
    // An app proposal of any native route (isValidAppTransferProposal).
    std::optional<std::uint64_t> createAppTransfer(TransactionRequest proposal)
    {
        if (next_id_ == 0)
            return std::nullopt;
        proposal.origin = TransactionOrigin::Provider;
        proposal.id = next_id_;
        proposal.status = TransactionRequestStatus::Pending;
        proposal.result.clear();
        proposal.adopted_request_id = 0;
        proposal.fee_review.reset();
        proposal.user_maximum_review.reset();
        if (!isValidAppTransferProposal(proposal))
            return std::nullopt;
        const auto id = proposal.id;
        if (!requests_.emplace(id, std::move(proposal)).second)
            return std::nullopt;
        advanceId(id);
        return id;
    }

    // The wallet Send a pending proposal would be adopted as, or nullopt.
    static std::optional<TransactionRequest> adoptionCandidate(
        const TransactionRequest& source, const std::string& wallet_storage_path,
        TransactionRequestKind wallet_kind)
    {
        if (!isValidAppTransferProposal(source) ||
            source.status != TransactionRequestStatus::Pending ||
            source.adopted_request_id != 0 ||
            source.wallet_storage_path != wallet_storage_path ||
            source.signing_source != SigningSource::Software ||
            !adoptedKindMatches(source.kind, wallet_kind))
            return std::nullopt;
        TransactionRequest adopted = source;
        adopted.origin = TransactionOrigin::Wallet;
        adopted.kind = wallet_kind;
        adopted.id = 0;
        adopted.caller_key.clear();
        adopted.module_name.clear();
        adopted.module_instance.clear();
        adopted.source_request_id = source.id;
        adopted.adopted_request_id = 0;
        return adopted;
    }

    // Adopts one pending app proposal (zone-bound, any supported native route)
    // into a wallet-owned Send with exactly its terms. The proposal is linked
    // to the new request and can never be adopted again; the new request goes
    // through the ordinary wallet review, approval and execution.
    std::optional<std::uint64_t> adoptProviderTransfer(
        std::uint64_t provider_id, const std::string& wallet_storage_path,
        TransactionRequestKind wallet_kind = TransactionRequestKind::PublicNativeTransfer)
    {
        const auto it = requests_.find(provider_id);
        if (it == requests_.end() || next_id_ == 0)
            return std::nullopt;
        auto adopted = adoptionCandidate(it->second, wallet_storage_path, wallet_kind);
        if (!adopted)
            return std::nullopt;
        adopted->id = next_id_;
        if (!validAdoptedWalletRequest(*adopted))
            return std::nullopt;
        const auto id = adopted->id;
        if (!requests_.emplace(id, std::move(*adopted)).second)
            return std::nullopt;
        advanceId(id);
        requests_.at(provider_id).adopted_request_id = id;
        return id;
    }

    static bool validAdoptedWalletRequest(const TransactionRequest& r)
    {
        if (r.origin != TransactionOrigin::Wallet || r.source_request_id == 0 ||
            !isProgramCallId(r.app_zone_id) || r.signing_source != SigningSource::Software)
            return false;
        switch (r.kind) {
        case TransactionRequestKind::PublicNativeTransfer:
            return isValidWalletExecutionRequest(r) && r.destination_viewing_key_hex.empty() &&
                   r.account_id != r.destination_account_id;
        case TransactionRequestKind::PublicToOwnedPrivateNativeTransfer:
            return isValidWalletShieldingRequest(r) && r.destination_viewing_key_hex.empty();
        case TransactionRequestKind::PrivateToOwnedPrivateNativeTransfer:
        case TransactionRequestKind::PrivateToPublicNativeTransfer:
            return isValidWalletPrivateSourceRequest(r) && r.destination_viewing_key_hex.empty();
        case TransactionRequestKind::PublicToForeignPrivateNativeTransfer:
        case TransactionRequestKind::PrivateToForeignPrivateNativeTransfer:
            return isValidWalletForeignPrivateRequest(r);
        case TransactionRequestKind::PrivateToForeignPublicNativeTransfer:
            return isValidWalletForeignDeshieldingRequest(r);
        default:
            return false;
        }
    }

    // An adopted wallet request and its app proposal close together while
    // neither has started: rejecting one rejects the other if still pending.
    void rejectLinkedPending(const TransactionRequest& request)
    {
        for (const auto linked : {request.adopted_request_id, request.source_request_id}) {
            if (linked == 0)
                continue;
            const auto other = requests_.find(linked);
            if (other != requests_.end() &&
                other->second.status == TransactionRequestStatus::Pending)
                other->second.status = TransactionRequestStatus::Rejected;
        }
    }

    // Mutual, exact links between adopted wallet requests and their app
    // proposals. A journal that breaks them is refused as a whole.
    bool linksConsistent() const
    {
        for (const auto& [id, request] : requests_) {
            if (request.source_request_id != 0) {
                const auto source = requests_.find(request.source_request_id);
                if (source == requests_.end() ||
                    source->second.origin != TransactionOrigin::Provider ||
                    source->second.adopted_request_id != id ||
                    !sameAdoptedTerms(source->second, request))
                    return false;
            }
            if (request.adopted_request_id != 0) {
                const auto adopted = requests_.find(request.adopted_request_id);
                if (adopted == requests_.end() ||
                    adopted->second.origin != TransactionOrigin::Wallet ||
                    adopted->second.source_request_id != id)
                    return false;
            }
        }
        return true;
    }

    static bool sameAdoptedTerms(const TransactionRequest& source,
                                 const TransactionRequest& adopted)
    {
        return isAppNativeTransferKind(source.kind) &&
               adoptedKindMatches(source.kind, adopted.kind) &&
               source.account_id == adopted.account_id &&
               source.account_kind == adopted.account_kind &&
               source.destination_account_id == adopted.destination_account_id &&
               source.destination_viewing_key_hex == adopted.destination_viewing_key_hex &&
               source.amount_le16_hex == adopted.amount_le16_hex &&
               source.signing_source == adopted.signing_source &&
               source.wallet_storage_path == adopted.wallet_storage_path &&
               !source.app_zone_id.empty() &&
               source.app_zone_id == adopted.app_zone_id;
    }

    // Earlier zone-less private-route proposal creators: kept so that
    // journals written by earlier versions restore. They can never be
    // adopted (adoptionCandidate needs a zone-bound proposal); new proposals
    // use createAppTransfer.
    std::optional<std::uint64_t> createPrivateToPublicTransfer(
        const std::string& caller_key,
        const std::string& module_name,
        const std::string& module_instance,
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        SigningSource signing_source,
        const std::string& wallet_storage_path = {})
    {
        if (caller_key.empty() ||
            module_name.empty() ||
            account_id.empty() ||
            destination_account_id.empty() ||
            amount_le16_hex.empty()) {
            return std::nullopt;
        }

        // Zero marks an exhausted allocator: never wrap to an old ID.
        if (next_id_ == 0)
            return std::nullopt;
        const std::uint64_t id = next_id_;

        TransactionRequest request;
        request.id = id;
        request.wallet_storage_path = wallet_storage_path;
        request.kind =
            TransactionRequestKind::PrivateToPublicNativeTransfer;
        request.caller_key = caller_key;
        request.module_name = module_name;
        request.module_instance = module_instance;
        request.account_id = account_id;
        request.account_kind = AccountKind::Private;
        request.signing_source = signing_source;
        request.destination_account_id =
            destination_account_id;
        request.amount_le16_hex = amount_le16_hex;

        if (!requests_.emplace(id, std::move(request)).second)

            return std::nullopt;

        advanceId(id);

        return id;
    }

    std::optional<std::uint64_t> createPublicToOwnedPrivateTransfer(
        const std::string& caller_key,
        const std::string& module_name,
        const std::string& module_instance,
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        SigningSource signing_source,
        const std::string& wallet_storage_path = {})
    {
        if (caller_key.empty() ||
            module_name.empty() ||
            account_id.empty() ||
            destination_account_id.empty() ||
            amount_le16_hex.empty()) {
            return std::nullopt;
        }

        // Zero marks an exhausted allocator: never wrap to an old ID.
        if (next_id_ == 0)
            return std::nullopt;
        const std::uint64_t id = next_id_;

        TransactionRequest request;
        request.id = id;
        request.wallet_storage_path = wallet_storage_path;
        request.kind =
            TransactionRequestKind::
                PublicToOwnedPrivateNativeTransfer;
        request.caller_key = caller_key;
        request.module_name = module_name;
        request.module_instance = module_instance;
        request.account_id = account_id;
        request.account_kind = AccountKind::Public;
        request.signing_source = signing_source;
        request.destination_account_id =
            destination_account_id;
        request.amount_le16_hex = amount_le16_hex;

        if (!requests_.emplace(id, std::move(request)).second)

            return std::nullopt;

        advanceId(id);

        return id;
    }

    std::optional<std::uint64_t> createPrivateToOwnedPrivateTransfer(
        const std::string& caller_key,
        const std::string& module_name,
        const std::string& module_instance,
        const std::string& account_id,
        const std::string& destination_account_id,
        const std::string& amount_le16_hex,
        SigningSource signing_source,
        const std::string& wallet_storage_path = {})
    {
        if (caller_key.empty() ||
            module_name.empty() ||
            account_id.empty() ||
            destination_account_id.empty() ||
            amount_le16_hex.empty()) {
            return std::nullopt;
        }

        // Zero marks an exhausted allocator: never wrap to an old ID.
        if (next_id_ == 0)
            return std::nullopt;
        const std::uint64_t id = next_id_;

        TransactionRequest request;
        request.id = id;
        request.wallet_storage_path = wallet_storage_path;
        request.kind =
            TransactionRequestKind::
                PrivateToOwnedPrivateNativeTransfer;
        request.caller_key = caller_key;
        request.module_name = module_name;
        request.module_instance = module_instance;
        request.account_id = account_id;
        request.account_kind = AccountKind::Private;
        request.signing_source = signing_source;
        request.destination_account_id =
            destination_account_id;
        request.amount_le16_hex = amount_le16_hex;

        if (!requests_.emplace(id, std::move(request)).second)

            return std::nullopt;

        advanceId(id);

        return id;
    }

    std::optional<TransactionRequest> find(
        std::uint64_t id) const
    {
        const auto it = requests_.find(id);

        if (it == requests_.end())
            return std::nullopt;

        return it->second;
    }

    // Attach or replace the fee review of a pending request owned by the
    // open wallet. Executing or finished requests keep the review they ran
    // with.
    bool attachFeeReview(
        std::uint64_t id,
        const std::string& wallet_storage_path,
        const FeeReview& review)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() ||
            it->second.status != TransactionRequestStatus::Pending ||
            wallet_storage_path.empty() ||
            it->second.wallet_storage_path != wallet_storage_path) {
            return false;
        }

        it->second.fee_review = review;
        return true;
    }

    // A pending request records the maximum fee its owner approved, without
    // any LEZ transfer call. Replaces any earlier maximum.
    bool attachUserMaximumReview(
        std::uint64_t id,
        const std::string& wallet_storage_path,
        const UserMaximumReview& review)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() ||
            it->second.status != TransactionRequestStatus::Pending ||
            it->second.kind != TransactionRequestKind::PublicNativeTransfer ||
            wallet_storage_path.empty() ||
            it->second.wallet_storage_path != wallet_storage_path ||
            !userMaximumReviewValid(review)) {
            return false;
        }

        it->second.user_maximum_review = review;
        return true;
    }

    bool beginExecution(
        std::uint64_t id)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() ||
            it->second.kind == TransactionRequestKind::PublicProgramCallReview ||
            it->second.status !=
                TransactionRequestStatus::Pending) {
            return false;
        }

        it->second.status =
            TransactionRequestStatus::Executing;

        return true;
    }

    // The unsigned private-destination ABI invocation must be durable
    // before it is entered. Unlike an approved dispatch, this marker holds no
    // approved fee terms and does not permit signing or retry.
    bool beginOwnedPrivatePreview(uint64_t id)
    {
        auto it=requests_.find(id);
        if(it==requests_.end())return false;
        auto& q=it->second;
        if(!typedPrivateDeliveryRequest(q)||q.status!=TransactionRequestStatus::Pending||
           q.private_token_preview||q.private_token_approval||q.foreign_token_approval||q.token_link_approval||q.associated_private_approval||q.program_approval)return false;
        for(const auto& [other_id,other]:requests_) {
            if(other_id==id||other.kind!=q.kind||other.wallet_storage_path!=q.wallet_storage_path||
               other.account_id!=q.account_id||other.program_zone_id!=q.program_zone_id||
               other.program_id!=q.program_id)continue;
            if(other.status==TransactionRequestStatus::Executing||
               other.status==TransactionRequestStatus::Indeterminate||
               other.status==TransactionRequestStatus::Succeeded||
               (other.status==TransactionRequestStatus::Included&&other.private_token_preview))return false;
        }
        q.private_token_preview=true;q.status=TransactionRequestStatus::Executing;
        return true;
    }

    // Only after the trusted Session supplies a proven unsigned result with no
    // hash. A malformed result or interrupted preview must remain quarantined.
    bool completeOwnedPrivatePreview(uint64_t id)
    {
        auto it=requests_.find(id);
        if(it==requests_.end())return false;
        auto& q=it->second;
        if(!typedPrivateDeliveryRequest(q)||!q.private_token_preview||
           q.status!=TransactionRequestStatus::Executing||q.program_approval||
           q.private_token_approval||q.foreign_token_approval||q.token_link_approval||q.associated_private_approval)return false;
        q.private_token_preview=false;q.status=TransactionRequestStatus::Pending;
        return true;
    }

    // Atomically replace the unsigned marker with the exact reviewed approval.
    // This is the only route-specific transition into approved dispatch.
    // Caller must also prove no matching durable attempt or quarantine in
    // the current wallet's locked journal before releasing the legacy marker.
    bool recoverUnsignedForeignPreview(uint64_t id){
        auto it=requests_.find(id);if(it==requests_.end()||!recoverableUnsignedForeignPreview(it->second))return false;
        auto& q=it->second;q.status=TransactionRequestStatus::Pending;
        q.private_token_preview=false;q.initial_fee_check_unverified=false;q.result.clear();
        return true;
    }

    bool beginOwnedPrivateExecution(uint64_t id,const token_review::OwnedPrivateIntent& review,
                                   const std::string& digest)
    {
        auto it=requests_.find(id);
        if(it==requests_.end())return false;
        auto q=it->second;
        if(!typedPrivateDeliveryRequest(q)||!q.private_token_preview||
           q.status!=TransactionRequestStatus::Executing||q.program_approval||
           q.private_token_approval||q.foreign_token_approval||q.token_link_approval||q.associated_private_approval)return false;
        q.private_token_preview=false;q.private_token_approval=review;
        if(!programApprovalMatches(q,review.root,digest))return false;
        q.program_approval=review.root;q.program_approval_digest=digest;
        it->second=std::move(q);
        return true;
    }

    // Called only after fresh verified evidence and durable attempt marker
    // reservation by the wallet-locked state transition. No execution here.
    bool beginForeignPrivateExecution(uint64_t id,const token_review::ForeignPrivateIntent& review,
                                      const std::string& digest) {
        const auto it=requests_.find(id);
        if(it==requests_.end())return false;
        auto q=it->second;
        if(!foreignPrivateTokenRequest(q)||q.status!=TransactionRequestStatus::Executing||!q.private_token_preview||
           q.program_approval||q.foreign_token_approval)return false;
        q.private_token_preview=false;q.foreign_token_approval=review;
        if(!programApprovalMatches(q,review.root,digest))return false;
        for(const auto& [other_id,other]:requests_) {
            if(other_id==id||other.wallet_storage_path!=q.wallet_storage_path||
               other.account_id!=q.account_id||other.program_zone_id!=q.program_zone_id)continue;
            if(other.status==TransactionRequestStatus::Executing||other.status==TransactionRequestStatus::Indeterminate||
               other.status==TransactionRequestStatus::Succeeded)return false;
        }
        q.program_approval=review.root;q.program_approval_digest=digest;
        q.status=TransactionRequestStatus::Executing;
        it->second=std::move(q);return true;
    }

    bool beginReceiveLinkExecution(uint64_t id,const token_review::ReceiveLinkIntent& review,const std::string& digest) {
        const auto it=requests_.find(id);if(it==requests_.end())return false;
        auto q=it->second;
        if(!receiveLinkTokenRequest(q)||q.status!=TransactionRequestStatus::Executing||!q.private_token_preview||q.program_approval||q.token_link_approval)return false;
        q.private_token_preview=false;q.token_link_approval=review;
        if(!programApprovalMatches(q,review.root,digest))return false;
        for(const auto& [other_id,other]:requests_) {
            if(other_id==id||other.wallet_storage_path!=q.wallet_storage_path||other.program_zone_id!=q.program_zone_id)continue;
            if(other.account_id!=q.account_id&&other.token_private_recipient!=q.token_private_recipient)continue;
            if(other.status==TransactionRequestStatus::Executing||other.status==TransactionRequestStatus::Indeterminate||
               other.status==TransactionRequestStatus::Succeeded)return false;
        }
        q.program_approval=review.root;q.program_approval_digest=digest;q.status=TransactionRequestStatus::Executing;
        it->second=std::move(q);return true;
    }

    // The same predicate is used before an unsigned review and at the
    // durable attempt boundary. Native requests have no program zone.
    bool associatedExecutionBlocked(uint64_t id) const {
        auto it=requests_.find(id);if(it==requests_.end())return true;
        const auto& q=it->second;
        for(const auto& [other_id,other]:requests_){
            if(other_id==id||other.wallet_storage_path!=q.wallet_storage_path||other.account_id!=q.account_id||
               (!other.program_zone_id.empty()&&other.program_zone_id!=q.program_zone_id))continue;
            if(other.status==TransactionRequestStatus::Executing||other.status==TransactionRequestStatus::Indeterminate||
               other.status==TransactionRequestStatus::Succeeded)return true;
        }
        return false;
    }

    bool beginAssociatedPrivateExecution(uint64_t id,const token_review::AssociatedPrivateIntent& review,const std::string& digest){
        auto it=requests_.find(id);if(it==requests_.end())return false;
        auto q=it->second;
        if(!associatedPrivateTokenRequest(q)||q.status!=TransactionRequestStatus::Executing||!q.private_token_preview||q.program_approval||q.associated_private_approval)return false;
        q.private_token_preview=false;q.associated_private_approval=review;
        if(!programApprovalMatches(q,review.root,digest))return false;
        if(associatedExecutionBlocked(id))return false;
        q.program_approval=review.root;q.program_approval_digest=digest;it->second=std::move(q);return true;
    }

    bool beginAssociatedExecution(uint64_t id,const token_review::AssociatedIntent& review,const std::string& digest){
        auto it=requests_.find(id);if(it==requests_.end())return false;
        auto q=it->second;q.associated_token_approval=review;
        if(!associatedTokenRequest(q)||q.status!=TransactionRequestStatus::Pending||q.program_approval||
           !programApprovalMatches(q,review.root,digest))return false;
        if(associatedExecutionBlocked(id))return false;
        q.program_approval=review.root;q.program_approval_digest=digest;q.status=TransactionRequestStatus::Executing;
        it->second=std::move(q);return true;
    }

    // App-origin generic program calls may enter Executing only through this
    // separate durable intent barrier. The native execution path stays closed.
    bool beginProgramExecution(std::uint64_t id,const generic_approval::Review& review,
                               const std::string& digest,
                               const std::optional<token_review::Intent>& token = std::nullopt)
    {
        const auto it=requests_.find(id);
        if(it==requests_.end()) return false;
        auto q=it->second;
        q.token_approval=token;
        if(q.kind!=TransactionRequestKind::PublicProgramCallReview||!q.token_route.empty()||
           q.status!=TransactionRequestStatus::Pending||q.program_approval||
           !programApprovalMatches(q,review,digest)) return false;
        for(const auto& [other_id,other]:requests_) {
            if(other_id==id||other.kind!=q.kind||other.wallet_storage_path!=q.wallet_storage_path||
               other.account_id!=q.account_id||other.program_zone_id!=q.program_zone_id||
               other.program_id!=q.program_id) continue;
            if(other.status==TransactionRequestStatus::Executing||
               other.status==TransactionRequestStatus::Indeterminate||
               other.status==TransactionRequestStatus::Succeeded||
               (other.status==TransactionRequestStatus::Included&&other.private_token_preview)) return false;
        }
        q.program_approval=review;q.program_approval_digest=digest;
        q.status=TransactionRequestStatus::Executing;
        it->second=std::move(q);
        return true;
    }

    // Returns an Executing request to Pending. Only for a request whose
    // execution provably sent nothing (the final dry run proved it), so it
    // keeps its review state and may be reviewed or cancelled again.
    bool abortUnsentExecution(
        std::uint64_t id)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() ||
            it->second.kind == TransactionRequestKind::PublicProgramCallReview ||
            it->second.status !=
                TransactionRequestStatus::Executing) {
            return false;
        }

        it->second.status =
            TransactionRequestStatus::Pending;

        return true;
    }

    // Ends a fee preview that provably sent nothing: Executing -> Pending
    // with the validated review attached, in one step.
    bool completeUnsentPreview(
        std::uint64_t id,
        const std::string& wallet_storage_path,
        const FeeReview& review)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() ||
            it->second.kind == TransactionRequestKind::PublicProgramCallReview ||
            it->second.status != TransactionRequestStatus::Executing ||
            wallet_storage_path.empty() ||
            it->second.wallet_storage_path != wallet_storage_path) {
            return false;
        }

        it->second.status = TransactionRequestStatus::Pending;
        it->second.fee_review = review;
        return true;
    }

    bool markSucceeded(
        std::uint64_t id,
        const std::string& result)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() || it->second.private_token_preview ||
            it->second.status !=
                TransactionRequestStatus::Executing) {
            return false;
        }

        it->second.status =
            TransactionRequestStatus::Succeeded;

        it->second.result = result;

        return true;
    }

    bool markExecutionFailed(
        std::uint64_t id,
        const std::string& result)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() || it->second.private_token_preview ||
            it->second.status !=
                TransactionRequestStatus::Executing) {
            return false;
        }

        it->second.status =
            TransactionRequestStatus::ExecutionFailed;

        it->second.result = result;

        return true;
    }

    bool markIndeterminate(
        std::uint64_t id,
        const std::string& result,
        bool initial_fee_check_unverified = false)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() ||
            it->second.status !=
                TransactionRequestStatus::Executing) {
            return false;
        }

        it->second.status =
            TransactionRequestStatus::Indeterminate;

        it->second.result = result;
        it->second.initial_fee_check_unverified = initial_fee_check_unverified &&
            it->second.origin == TransactionOrigin::Wallet &&
            !pollableTxHash(it->second).has_value();

        return true;
    }

    // A request recovered as Indeterminate after a restart carries only the
    // recovery marker; durable quarantine evidence for it (the unrecorded
    // LEZ result, with any transaction hash) replaces that marker so the
    // hash stays pollable. Nothing else is ever overwritten.
    bool attachRecoveredEvidence(std::uint64_t id, const std::string& evidence)
    {
        const auto it = requests_.find(id);
        if (it == requests_.end() ||
            it->second.status != TransactionRequestStatus::Indeterminate ||
            it->second.result != kRecoveredAfterRestart)
            return false;
        it->second.result = evidence;
        return true;
    }

    // Only a positive poll moves a request forward; nothing here ever
    // downgrades or fails a submitted or indeterminate request.
    bool markIncluded(std::uint64_t id)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() || !pollableTxHash(it->second).has_value())
            return false;

        it->second.status = TransactionRequestStatus::Included;
        it->second.initial_fee_check_unverified = false;
        return true;
    }

    // Private internal presentation evidence, validated by the caller. It
    // never authorizes a new payment or establishes recipient credit.
    bool recordSequencerReceipt(std::uint64_t id, const std::string& expected_hash,
                                const nlohmann::json& receipt)
    {
        const auto it=requests_.find(id);
        if(it==requests_.end())return false;
        auto& q=it->second;
        if(q.origin!=TransactionOrigin::Wallet &&
           (!receipt.is_object()||!receipt.contains("zone")||!receipt["zone"].is_string()||
            !isProviderProgramActivity(q,q.wallet_storage_path,receipt["zone"].get<std::string>())))return false;
        if(q.status!=TransactionRequestStatus::Included && !pollableTxHash(q))return false;
        auto d=nlohmann::json::parse(q.result,nullptr,false);
        if(!d.is_object()||!d.contains("tx_hash")||d["tx_hash"]!=expected_hash||
           !receipt.is_object()||!receipt.contains("zone")||!receipt["zone"].is_string()||
           !validSequencerReceipt(receipt,expected_hash,receipt["zone"].get<std::string>()))return false;
        if(foreignPrivateTokenRequest(q)||associatedTokenRequest(q)||associatedPrivateTokenRequest(q))return false;
        if(receiveLinkTokenRequest(q)&&(!q.token_link_approval||q.token_link_metadata||receipt["success"]!=false||
           !token_review::receiveLinkReceiptWithinReview(*q.token_link_approval,expected_hash,receipt)))return false; // separate async receipt contract required
        if(ownedPrivateTokenRequest(q)&&(!q.private_token_approval||
           !token_review::ownedPrivateReceiptWithinReview(*q.private_token_approval,expected_hash,receipt)||
           !token_review::privateSourceReceiptMatchesDispatch(*q.private_token_approval,d,receipt)))return false;
        // Never replace a previous observation with a differing receipt.
        if(d.contains("field_receipt_v1")&&d["field_receipt_v1"]!=receipt)return false;
        d["field_receipt_v1"]=receipt;
        q.result=d.dump();q.status=TransactionRequestStatus::Included;
        q.initial_fee_check_unverified=false;
        return true;
    }

    // Sender receipt only; no recipient claim or balance inference. The
    // trusted runtime must establish the reviewed sender route/publication
    // independently of the generic sequencer fee receipt.
    bool recordAssociatedPrivateReceipt(uint64_t id,const std::string& expected_hash,const nlohmann::json& receipt,const nlohmann::json& evidence){
        auto it=requests_.find(id);if(it==requests_.end())return false;
        auto& q=it->second;if(!associatedPrivateTokenRequest(q)||!q.associated_private_approval||(q.status!=TransactionRequestStatus::Included&&!pollableTxHash(q)))return false;
        auto d=nlohmann::json::parse(q.result,nullptr,false);
        if(!associatedPrivateReceiptMatches(*q.associated_private_approval,expected_hash,d,receipt,evidence)||
           (d.contains("field_associated_private_v1")&&d["field_associated_private_v1"]!=evidence))return false;
        d["field_associated_private_v1"]=evidence;d["field_receipt_v1"]=receipt;q.result=d.dump();
        q.status=TransactionRequestStatus::Included;q.initial_fee_check_unverified=false;return true;
    }
    bool recordAssociatedReceipt(uint64_t id,const std::string& expected_hash,const nlohmann::json& receipt,const nlohmann::json& evidence){
        auto it=requests_.find(id);if(it==requests_.end())return false;
        auto& q=it->second;
        if(!associatedTokenRequest(q)||!q.associated_token_approval||(q.status!=TransactionRequestStatus::Included&&!pollableTxHash(q)))return false;
        auto d=nlohmann::json::parse(q.result,nullptr,false);
        if(!associatedReceiptMatches(*q.associated_token_approval,expected_hash,d,receipt,evidence)||
           (d.contains("field_associated_token_v1")&&d["field_associated_token_v1"]!=evidence))return false;
        d["field_associated_token_v1"]=evidence;d["field_receipt_v1"]=receipt;q.result=d.dump();
        q.status=TransactionRequestStatus::Included;q.initial_fee_check_unverified=false;return true;
    }

    bool recordForeignPrivateSenderReceipt(uint64_t id,const std::string& expected_hash,
        const nlohmann::json& receipt,const nlohmann::json& evidence) {
        const auto it=requests_.find(id);if(it==requests_.end())return false;
        auto& q=it->second;
        if(!foreignPrivateTokenRequest(q)||!q.foreign_token_approval||
           (q.status!=TransactionRequestStatus::Included&&!pollableTxHash(q)))return false;
        const auto& i=*q.foreign_token_approval;
        auto d=nlohmann::json::parse(q.result,nullptr,false);
        if(!foreignSenderReceiptMatches(i,expected_hash,d,receipt,evidence)||
           (d.contains("field_foreign_sender_v1")&&d["field_foreign_sender_v1"]!=evidence))return false;
        d["field_foreign_sender_v1"]=evidence;
        d["field_receipt_v1"]=receipt;q.result=d.dump();q.status=TransactionRequestStatus::Included;
        q.initial_fee_check_unverified=false;return true;
    }

    bool recordReceiveLinkCapture(uint64_t id,const std::string& expected_hash,
        const nlohmann::json& receipt,const token_review::ReceiveLinkCapture& capture) {
        const auto it=requests_.find(id);if(it==requests_.end())return false;
        auto& q=it->second;
        if(!receiveLinkTokenRequest(q)||!q.token_link_approval||
           (q.status!=TransactionRequestStatus::Included&&!pollableTxHash(q)))return false;
        auto d=nlohmann::json::parse(q.result,nullptr,false);
        if(!d.is_object()||!d.contains("tx_hash")||d["tx_hash"]!=expected_hash||
           (d.contains("field_receipt_v1")&&d["field_receipt_v1"]!=receipt))return false;
        auto metadata=token_review::initializedReceiveLinkMetadata(*q.token_link_approval,expected_hash,receipt,capture);
        if(!metadata||(q.token_link_metadata&&q.token_link_metadata!=metadata))return false;
        d["field_receipt_v1"]=receipt;q.result=d.dump();q.status=TransactionRequestStatus::Included;
        q.token_link_metadata=*metadata;return true;
    }

    bool cancelWalletPending(std::uint64_t id)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() ||
            it->second.origin != TransactionOrigin::Wallet ||
            it->second.status !=
                TransactionRequestStatus::Pending) {
            return false;
        }

        it->second.status =
            TransactionRequestStatus::Rejected;
        rejectLinkedPending(it->second);

        return true;
    }

    bool reject(std::uint64_t id)
    {
        const auto it = requests_.find(id);

        if (it == requests_.end() ||
            it->second.status !=
                TransactionRequestStatus::Pending) {
            return false;
        }

        it->second.status =
            TransactionRequestStatus::Rejected;
        rejectLinkedPending(it->second);

        return true;
    }

    // Rejects every pending app proposal of one app in one wallet (and the
    // still-pending wallet requests adopted from them). Requests already
    // executing or finished are never touched: a submission cannot be undone.
    std::size_t rejectCallerProposals(const std::string& caller_key,
                                      const std::string& wallet_storage_path)
    {
        std::size_t rejected = 0;
        for (auto& [id, request] : requests_) {
            if (request.origin != TransactionOrigin::Provider ||
                request.status != TransactionRequestStatus::Pending ||
                request.caller_key != caller_key ||
                request.wallet_storage_path != wallet_storage_path)
                continue;
            request.status = TransactionRequestStatus::Rejected;
            rejectLinkedPending(request);
            ++rejected;
        }
        return rejected;
    }

    bool remove(std::uint64_t id)
    {
        return requests_.erase(id) != 0;
    }

    std::size_t size() const
    {
        return requests_.size();
    }

    std::vector<TransactionRequest> all() const
    {
        std::vector<TransactionRequest> result;
        result.reserve(requests_.size());

        for (const auto& [id, request] : requests_)
            result.push_back(request);

        return result;
    }

    bool restore(
        const TransactionRequest& request)
    {
        if (request.initial_fee_check_unverified &&
            (request.status != TransactionRequestStatus::Indeterminate ||
             request.origin != TransactionOrigin::Wallet ||
             pollableTxHash(request).has_value()))
            return false;
        const bool program_call =
            request.kind == TransactionRequestKind::PublicProgramCallReview;
        const bool owned_private=ownedPrivateTokenRequest(request);
        const bool foreign_private=foreignPrivateTokenRequest(request);
        const bool link=receiveLinkTokenRequest(request);
        const bool associated=associatedTokenRequest(request);
        const bool associated_private=associatedPrivateTokenRequest(request);
        if(request.associated_private_approval&&!associated_private)return false;
        if(associated_private&&(request.token_approval||request.private_token_approval||request.foreign_token_approval||
           request.token_link_approval||request.associated_token_approval||request.token_link_metadata||
           !request.associated_token_payload.empty()))return false;
        if((!request.associated_token_payload.empty()||request.associated_token_approval)&&!associated)return false;
        if(associated&&(request.token_approval||request.private_token_approval||request.foreign_token_approval||request.token_link_approval||
                       request.private_token_preview||!request.token_private_recipient.empty()||request.token_link_metadata||
                       !request.token_receive_request.empty()||!request.token_receive_request_sha256.empty()))return false;
        if((request.token_link_approval||request.token_link_metadata)&&!link)return false;
        if(link&&(request.private_token_approval||request.token_approval))return false;
        if((!request.token_receive_request.empty()||!request.token_receive_request_sha256.empty()||
            request.foreign_token_approval)&&!foreign_private&&!associated_private)return false;
        if(foreign_private&&(request.private_token_approval||request.token_approval))return false;
        if ((!request.token_route.empty()||!request.token_private_recipient.empty()||
             request.private_token_approval||request.private_token_preview)&&!owned_private&&!foreign_private&&!link&&!associated&&!associated_private)
            return false;
        if (!program_call && (request.token_approval || !request.token_definition.empty()))
            return false;
        if (program_call) {
            if (owned_private && request.token_approval) return false;
            if (!owned_private && !foreign_private && !link && !associated && !associated_private && !request.token_definition.empty() && !token_review::parsePublicCall(
                request.account_id, request.program_id, request.token_definition, request.program_instruction_hex))
                return false;
            if ((request.origin != TransactionOrigin::Provider && !walletTokenRequest(request)) ||
                (request.account_kind != AccountKind::Public && !owned_private && !foreign_private) ||
                request.signing_source != SigningSource::Software ||
                request.wallet_storage_path.empty() ||
                request.caller_key.empty() || request.module_name.empty() ||
                !isAccountIdHex(request.account_id) ||
                !isProgramCallId(request.program_zone_id) ||
                programCallRefusal(request.program_id, request.program_instruction_hex) ||
                !request.destination_account_id.empty() ||
                !request.amount_le16_hex.empty() ||
                !request.destination_viewing_key_hex.empty() || !request.app_zone_id.empty() ||
                request.source_request_id || request.adopted_request_id ||
                request.fee_review || request.user_maximum_review)
                return false;
            const bool undecided=request.status==TransactionRequestStatus::Pending||
                                 request.status==TransactionRequestStatus::Rejected;
            if (request.id == 0) return false;
            if(request.private_token_preview) {
                if(!typedPrivateDeliveryRequest(request)||request.token_approval||request.private_token_approval||
                   request.foreign_token_approval||request.token_link_approval||request.associated_private_approval||request.program_approval||!request.program_approval_digest.empty()||
                   (request.status!=TransactionRequestStatus::Executing&&
                    request.status!=TransactionRequestStatus::Indeterminate&&
                    request.status!=TransactionRequestStatus::Included))return false;
            } else if ((undecided && (request.token_approval||request.private_token_approval||request.foreign_token_approval||request.token_link_approval||request.associated_token_approval||request.associated_private_approval||
                      request.program_approval||!request.program_approval_digest.empty()||!request.result.empty())) ||
                (!undecided && (!request.program_approval||
                    !programApprovalMatches(request,*request.program_approval,request.program_approval_digest))))
                return false;
            if(associated_private&&!undecided){
                auto d=nlohmann::json::parse(request.result,nullptr,false);
                if(d.is_object()&&(d.contains("field_receipt_v1")||d.contains("field_associated_private_v1"))){
                    if(request.status!=TransactionRequestStatus::Included||!request.associated_private_approval||
                       !d.contains("field_receipt_v1")||!d.contains("field_associated_private_v1")||!d.contains("tx_hash")||!d["tx_hash"].is_string()||
                       !associatedPrivateReceiptMatches(*request.associated_private_approval,d["tx_hash"].get<std::string>(),d,d["field_receipt_v1"],d["field_associated_private_v1"]))return false;
                }
            }
            if(associated&&!undecided){
                auto d=nlohmann::json::parse(request.result,nullptr,false);
                if(d.is_object()&&(d.contains("field_receipt_v1")||d.contains("field_associated_token_v1"))){
                    if(request.status!=TransactionRequestStatus::Included||!request.associated_token_approval||
                       !d.contains("field_receipt_v1")||!d.contains("field_associated_token_v1")||
                       !d.contains("tx_hash")||!d["tx_hash"].is_string()||
                       !associatedReceiptMatches(*request.associated_token_approval,d["tx_hash"].get<std::string>(),d,d["field_receipt_v1"],d["field_associated_token_v1"]))
                        return false;
                }
            }
            if(foreign_private&&!undecided){
                const auto d=nlohmann::json::parse(request.result,nullptr,false);
                if(d.is_object()&&(d.contains("field_receipt_v1")||d.contains("field_foreign_sender_v1"))){
                    if(request.status!=TransactionRequestStatus::Included||!request.foreign_token_approval||
                       !d.contains("field_receipt_v1")||!d.contains("field_foreign_sender_v1")||
                       !d.contains("tx_hash")||!d["tx_hash"].is_string()||
                       !foreignSenderReceiptMatches(*request.foreign_token_approval,d["tx_hash"].get<std::string>(),
                            d,d["field_receipt_v1"],d["field_foreign_sender_v1"]))return false;
                }
            }
            if(link&&!undecided){
                const auto d=nlohmann::json::parse(request.result,nullptr,false);
                if(d.is_object()&&d.contains("field_receipt_v1")){
                    if(request.status!=TransactionRequestStatus::Included||!request.token_link_approval||
                       !d.contains("tx_hash")||!d["tx_hash"].is_string()||
                       !token_review::receiveLinkReceiptWithinReview(*request.token_link_approval,
                           d["tx_hash"].get<std::string>(),d["field_receipt_v1"])||
                       (d["field_receipt_v1"]["success"]==true)!=request.token_link_metadata.has_value())return false;
                }
            }
            if(request.token_link_metadata){
                if(request.status!=TransactionRequestStatus::Included||!request.token_link_approval)return false;
                try{
                    const auto& m=*request.token_link_metadata;
                    const auto result=nlohmann::json::parse(request.result);
                    token_review::ReceiveLinkCapture c{m.at("initTx").get<std::string>(),
                        m.at("initBlockHash").get<std::string>(),m.at("initCommitment").get<std::string>(),
                        m.at("initNonce").get<std::string>(),m.at("initHeight").get<uint64_t>(),true,true,
                        m.at("tokenReceiveLink").get<std::string>(),true};
                    auto expected=token_review::initializedReceiveLinkMetadata(*request.token_link_approval,
                        result.at("tx_hash").get<std::string>(),result.at("field_receipt_v1"),c);
                    if(!expected||*expected!=m)return false;
                }catch(const nlohmann::json::exception&){return false;}
            }
            const auto [it, inserted] = requests_.emplace(request.id, request);
            if (!inserted)
                return false;
            advanceId(request.id);
            return true;
        }
        if (!request.program_zone_id.empty() ||
            !request.program_id.empty() ||
            !request.program_instruction_hex.empty() || request.program_approval ||
            !request.program_approval_digest.empty())
            return false;
        // Foreign sends: wallet-owned only, each with its exact recipient
        // shape; the viewing key appears on the private-recipient kinds only.
        if (isForeignTransferKind(request.kind)) {
            const bool wallet = request.origin == TransactionOrigin::Wallet &&
                (isValidWalletForeignPrivateRequest(request) ||
                 isValidWalletForeignDeshieldingRequest(request));
            // An app proposal to a foreign private recipient (zone-bound).
            const bool proposal = request.origin == TransactionOrigin::Provider &&
                isValidAppTransferProposal(request);
            if (request.id == 0 || !(wallet || proposal) ||
                (request.source_request_id != 0 && request.source_request_id == request.id) ||
                (request.adopted_request_id != 0 && request.adopted_request_id == request.id))
                return false;
            const auto [it, inserted] = requests_.emplace(request.id, request);
            if (!inserted)
                return false;
            advanceId(request.id);
            return true;
        }
        if (!request.destination_viewing_key_hex.empty())
            return false;
        // App transfer binding: any supported native route; a source link only on
        // a wallet request and an adoption link only on an app proposal, each
        // with the zone. Cross-record links are checked by linksConsistent().
        if (!request.app_zone_id.empty() &&
            (!isAppNativeTransferKind(request.kind) ||
             !isProgramCallId(request.app_zone_id) ||
             (request.origin == TransactionOrigin::Provider &&
              !isValidAppTransferProposal(request))))
            return false;
        if (request.source_request_id != 0 &&
            (request.origin != TransactionOrigin::Wallet || request.app_zone_id.empty() ||
             request.source_request_id == request.id))
            return false;
        if (request.adopted_request_id != 0 &&
            (request.origin != TransactionOrigin::Provider || request.app_zone_id.empty() ||
             request.adopted_request_id == request.id))
            return false;
        if (request.origin == TransactionOrigin::Wallet && !request.app_zone_id.empty() &&
            request.source_request_id == 0)
            return false;
        if (request.id == 0 ||
            (request.origin == TransactionOrigin::Provider &&
             (request.caller_key.empty() ||
              request.module_name.empty())) ||
            (request.origin == TransactionOrigin::Wallet &&
             (!request.caller_key.empty() ||
              !request.module_name.empty() ||
              !request.module_instance.empty() ||
              (request.kind !=
                   TransactionRequestKind::PublicNativeTransfer &&
               !isValidWalletShieldingRequest(request) &&
               !isValidWalletPrivateSourceRequest(request)) ||
              (request.account_kind != AccountKind::Public &&
               !isValidWalletPrivateSourceRequest(request)) ||
              !isAccountIdHex(request.account_id) ||
              !isAccountIdHex(request.destination_account_id) ||
              !isAmountLe16Hex(request.amount_le16_hex) ||
              request.amount_le16_hex.find_first_not_of('0') ==
                  std::string::npos ||
              request.signing_source == SigningSource::Unknown)) ||
            request.account_id.empty() ||
            request.destination_account_id.empty() ||
            request.amount_le16_hex.empty()) {
            return false;
        }

        const bool source_should_be_public =
            request.kind ==
                TransactionRequestKind::PublicNativeTransfer ||
            request.kind ==
                TransactionRequestKind::
                    PublicToOwnedPrivateNativeTransfer;

        if (source_should_be_public !=
            (request.account_kind ==
                AccountKind::Public)) {
            return false;
        }

        const auto [it, inserted] =
            requests_.emplace(
                request.id,
                request);

        if (!inserted)
            return false;

        advanceId(request.id);

        return true;
    }

private:
    // Zero is an exhausted allocator, never a valid request ID. Restoring
    // older records out of order must not reopen the exhausted namespace.
    void advanceId(std::uint64_t id)
    {
        if (next_id_ != 0 && id >= next_id_)
            next_id_ = id == std::numeric_limits<std::uint64_t>::max()
                ? 0 : id + 1;
    }

    std::uint64_t next_id_ = 1;
    std::map<std::uint64_t, TransactionRequest> requests_;
};

} // namespace field

#endif
