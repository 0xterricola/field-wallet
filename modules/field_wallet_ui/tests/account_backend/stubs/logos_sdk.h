#pragma once
#include "logos_api.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QStringList>
#include <functional>
#include <map>
#include <vector>
#include <string>

struct Timeout { explicit Timeout(int ms): milliseconds(ms) {} int milliseconds; };
namespace logos {
template<class T> struct AsyncResult {
    T value;
    struct { std::string message; } error;
    bool ok() const { return error.message.empty(); }
};
}

namespace account_test {
inline QString encode(const QJsonObject& value) {
    return QString::fromUtf8(QJsonDocument(value).toJson(QJsonDocument::Compact));
}
inline QJsonObject account(const QString& id, const QString& kind) {
    return {{"accountId", id}, {"accountKind", kind}};
}
struct State {
    QString storage = "/test/vault-a/storage.json";
    QMap<QString, QJsonArray> inventories;
    QString inventoryReply;
    QString statusReply;
    bool deferStatus = false;
    int statusCalls = 0;
    std::function<void()> pendingStatus;
    QString savedWalletsReply;
    // The core's profile-local display metadata file; empty = unavailable.
    QString displayFile;
    QString displayLocationReply;
    int displayLocationCalls = 0;
    QString balanceReply;
    bool deferBalance=false;
    std::function<void()> pendingBalance;
    QString creationReply;
    bool creationTransportFailure = false;
    int creates = 0;
    int switches = 0;
    bool openPasswordForwarded = false;
    bool switchPasswordForwarded = false;
    QString balanceAccount;

    bool keycardAvailable = false;
    QString keycardAccountId;

    QString createReply;
    int createCalls = 0;
    int restoreCalls = 0;
    QString reviewReply;
    QString unsignedReviewReply;
    int signingReviews = 0;
    int unsignedReviews = 0;
    QString lastReviewMaximum;
    int approvedExecutes = 0;
    QString lastApprovedMaximum;
    QString transactionsReply;
    bool deferTransactionList = false;
    std::function<void()> pendingTransactionList;
    QString zonePreviewReply=encode({{"ok",true},{"code","zone_already_bound"},{"pendingReopen",false},
        {"network","lez-testnet"},{"sequencer","https://testnet.lez.logos.co"},{"channelId",QString(64,'4')},
        {"genesisHash",QString(64,'e')},{"zoneId",QString(64,'a')},{"source","verified from synthetic node"}});
    bool deferZonePreview=false;
    int zonePreviewCalls=0;
    std::vector<std::function<void()>> pendingZonePreviews;
    int backupConfirms = 0;
    QString lastBackupPath;
    QString backupConfirmReply;
    QString zoneBindReply;
    int zoneBinds = 0;
    QString lastBoundZone;
    int transactionLists = 0;
    int polls = 0;
    QString pollReply;
    qulonglong lastPollId = 0;
    std::function<void()> pendingPoll;
    int reviews = 0;
    bool reviewTransportFailure = false;
    qulonglong lastReviewId = 0;
    std::function<void()> pendingReview;
    // Wallet-owned execution (wallet_execute_transaction).
    QString walletExecuteReply;
    bool walletExecuteTransportFailure = false;
    int walletExecutes = 0;
    int activityLists = 0;
    int activitySyncs = 0;
    QString lastActivityBatch;
    QString activityListReply;
    QString activitySyncReply;
    std::function<void()> pendingActivity;
    qulonglong lastWalletExecuteId = 0;
    std::function<void()> pendingWalletExecute;
    // Test-only: report the core execution gates as open in wallet_status.
    // The real gates stay closed; this exercises the UI path only.
    bool executionGatesOpen = false;
    // Replaces the wallet_status "execution" object; Null = core default.
    QJsonValue executionStatusOverride;

    QString approvalListReply;
    QString approvalRejectReply;
    QString approvalExecuteReply;
    QString approvalKeycardExecuteReply;
    QString connectionListReply;
    QString connectedAppsReply;
    QString disconnectReply;
    int connectedAppsLists = 0;
    int disconnects = 0;
    QStringList lastDisconnect;
    QString connectionApprovalReply;
    QString programSourceReply;
    int programSourceTimeout=0, programSourceLatency=0;
    bool deferProgramSource=false;
    std::function<void()> programSourceCallback;
    QString programQuoteReply;
    QString privateTokenExecuteReply;
    int privateTokenPrepares = 0, privateTokenReviews = 0, privateTokenExecutes = 0;
    int privateTokenReviewTimeout = 0;
    int foreignPrivatePrepares = 0;
    QString lastForeignKeys;
    bool foreignSenderPrivate = false;
    QString foreignKindOverride;
    QJsonObject statusExtra;   // merged into wallet_get_transaction_status replies
    int adoptions = 0;
    qulonglong lastAdoptionSource = 0;
    QString adoptionReply;
    int connectionApprovals = 0;
    int connectionRejections = 0;
    int sourceVerifications = 0;
    QString lastConnectionAccount;

    int approvalRejects = 0;
    int approvalExecutes = 0;
    int approvalKeycardExecutes = 0;

    qulonglong lastApprovalRequestId = 0;
    qulonglong lastKeycardRequestId = 0;


    QString sendRecoveryReply;
    bool deferSendRecovery = false;
    int sendRecoveryReads = 0;
    std::vector<std::function<void()>> pendingSendRecovery;
    int sendCancellations = 0;
    qulonglong lastSendCancellationId = 0;

    int sendPrepares = 0;
    int sendStatusQueries = 0;

    qulonglong sendRequestId = 42;
    QString sendCancelReply;   // empty: {"ok":true,"status":"rejected"}
    QString adoptionKind;      // empty: public_native_transfer

    QString sendSender;
    QString sendRecipient;
    QString sendAmount;
    QString sendKind = "public_native_transfer";
    int shieldingPrepares = 0;
    int privatePrepares = 0;
    int deshieldingPrepares = 0;
    int walletSyncs = 0;
    QString walletSyncReply;
    int autoSyncs = 0;
    QString autoSyncReply;                       // empty: complete success
    bool autoSyncTransportFailure = false;
    bool deferAutoSync = false;                  // hold the reply until runPendingAutoSync
    std::function<void()> pendingAutoSync;
    QJsonValue privateSyncStatus{QJsonValue::Undefined};// wallet_status privateSync (Undefined: omitted)
    QString explorerPrefixStatus;                // wallet_status explorerTransactionPrefix

    QString sendPrepareReply;
    QString sendStatusReply;

    bool sendPrepareTransportFailure = false;
    bool sendStatusTransportFailure = false;

    std::vector<std::function<void()>> pendingSendPrepares;
    std::function<void()> pendingSendStatus;

    std::function<void()> pending;

    // Receive details: replies are held until the test delivers them.
    QString receiveDetailsReply;
    bool receiveDetailsTransportFailure = false;
    int receiveDetailsCalls = 0;
    QString lastReceiveDetailsAccount;
    std::vector<std::function<void()>> pendingReceiveDetails;

    // wallet_get_public_account_initial_key / _readiness (candidate stubs).
    QMap<QString, QString> initialKeyReplies;
    bool initialKeyTransportFailure = false;
    QStringList initialKeyRequests;
    std::vector<std::function<void()>> pendingInitialKeys;
    // Public-only private receive-key endpoint. Test replies are deferred
    // to prove context and capability invalidation prevents stale display.
    QJsonObject privateInboxStatus;
    QString inboxReply;
    QString receiptReviewReply;
    bool receiptReviewTransportFailure=false;
    int receiptReviewTimeoutMs=0;
    QString receiptClaimReply;
    QString receiptCheckReply;
    int inboxReads=0, receiptReviews=0, receiptClaims=0, receiptChecks=0, receiptCancels=0;
    QStringList inboxAccounts;
    std::function<void()> deferredInbox;
    std::function<void()> deferredReceiptReview;
    QMap<QString, QString> privateKeyReplies;
    QStringList privateKeyRequests;
    std::vector<std::function<void()>> pendingPrivateKeys;

    QMap<QString, QString> readinessReplies;
    QStringList readinessTransportFailures;
    QStringList readinessRequests;
    std::vector<std::pair<QString, std::function<void()>>> pendingReadiness;

    // Token discovery: replies by definition id, held until delivered.
    std::map<QString, QString> tokenReplies;
    int tokenDiscoveryCalls = 0;
    int associatedRecipientCalls = 0, associatedPrepareCalls = 0;
    QString associatedRecipientReply;
    QString associatedPrivatePrepareReply;
    QStringList associatedPrepareArgs;
    std::vector<std::function<void()>> pendingAssociatedRecipient;
    int foreignTokenPrepares=0,tokenLinkPrepares=0,tokenLinkReads=0;
    QStringList lastForeignToken;
    QString foreignTokenPrepareReply;
    QString linkReply,linkPrepareReply;
    std::function<void()> pendingTokenLink;
    std::vector<std::function<void()>> pendingTokenDiscovery;
};
inline State state;

inline bool finishReadiness(const QString& id) {
    for (auto it = state.pendingReadiness.begin(); it != state.pendingReadiness.end(); ++it) {
        if (it->first != id)
            continue;
        auto callback = std::move(it->second);
        state.pendingReadiness.erase(it);
        if (callback)
            callback();
        return true;
    }
    return false;
}

inline void finishAllReadiness() {
    while (!state.pendingReadiness.empty()) {
        auto callback = std::move(state.pendingReadiness.front().second);
        state.pendingReadiness.erase(state.pendingReadiness.begin());
        if (callback)
            callback();
    }
}

inline void finishInitialKeyAt(std::size_t index) {
    if (index >= state.pendingInitialKeys.size())
        return;
    auto callback = std::move(state.pendingInitialKeys[index]);
    state.pendingInitialKeys.erase(state.pendingInitialKeys.begin() + index);
    if (callback)
        callback();
}

inline bool finishNextTokenDiscovery() {
    if (state.pendingTokenDiscovery.empty())
        return false;
    auto callback = std::move(state.pendingTokenDiscovery.front());
    state.pendingTokenDiscovery.erase(state.pendingTokenDiscovery.begin());
    if (callback)
        callback();
    return true;
}

inline void finishReceiveDetailsAt(std::size_t index) {
    if (index >= state.pendingReceiveDetails.size())
        return;
    auto callback = std::move(state.pendingReceiveDetails[index]);
    state.pendingReceiveDetails.erase(state.pendingReceiveDetails.begin() + index);
    if (callback)
        callback();
}

inline void finishSendPrepareAt(std::size_t index) {
    if (index >= state.pendingSendPrepares.size())
        return;

    auto callback =
        std::move(state.pendingSendPrepares[index]);

    state.pendingSendPrepares.erase(
        state.pendingSendPrepares.begin() + index);

    if (callback)
        callback();
}

inline void finishSendPrepare() {
    finishSendPrepareAt(0);
}

inline void finishSendStatus() {
    auto callback = std::move(state.pendingSendStatus);
    state.pendingSendStatus = {};
    if (callback) callback();
}

inline void finish() {
    auto callback = std::move(state.pending);
    state.pending = {};
    if (callback) callback();
}
}

struct TestFieldWallet {

    template<class Callback>
    void wallet_list_activityAsyncResult(Callback cb, Timeout)
    {
        auto& st = account_test::state;
        ++st.activityLists;
        const QString reply = st.activityListReply;
        st.pendingActivity = [cb, reply]() { cb(logos::AsyncResult<QString>{reply, {}}); };
    }

    template<class Callback>
    void wallet_sync_activityAsyncResult(const QString& first, Callback cb, Timeout t)
    {
        wallet_sync_activity_batchAsyncResult(first, QStringLiteral("1"), cb, t);
    }

    template<class Callback>
    void wallet_sync_activity_batchAsyncResult(
        const QString&, const QString& batch, Callback cb, Timeout)
    {
        auto& st = account_test::state;
        ++st.activitySyncs;
        st.lastActivityBatch = batch;
        const QString reply = st.activitySyncReply;
        st.pendingActivity = [cb, reply]() { cb(logos::AsyncResult<QString>{reply, {}}); };
    }

    template<class Callback>
    void wallet_rescan_activity_batchAsyncResult(
        const QString& first, const QString& batch, Callback cb, Timeout t)
    {
        wallet_sync_activity_batchAsyncResult(first, batch, cb, t);
    }

    template<class Callback>
    void wallet_get_public_account_readinessAsyncResult(
        const QString& id, Callback cb, Timeout)
    {
        auto& s = account_test::state;
        s.readinessRequests << id;
        const QString reply = s.readinessReplies.value(
            id, account_test::encode({{"ok", true}, {"accountId", id}, {"owned", false}, {"zoneId", ""},
                                      {"readiness", "unable_to_verify"},
                                      {"code", "existence_ambiguous"}}));
        const bool fail = s.readinessTransportFailures.contains(id);
        s.pendingReadiness.emplace_back(id, [cb, reply, fail]() {
            logos::AsyncResult<QString> result{reply, {}};
            if (fail)
                result.error.message = "timeout";
            cb(result);
        });
    }

    template<class Callback>
    void wallet_list_private_inboxAsyncResult(const QString& account, Callback cb, Timeout)
    {
        auto& s=account_test::state; ++s.inboxReads; s.inboxAccounts << account;
        const auto reply=s.inboxReply;
        s.deferredInbox=[cb,reply]{ cb(logos::AsyncResult<QString>{reply,{}}); };
    }
    template<class Callback>
    void wallet_review_private_receiptAsyncResult(const QString&, const QString&, const QString&, const QString&, Callback cb, Timeout timeout)
    {
        auto& s=account_test::state; ++s.receiptReviews;s.receiptReviewTimeoutMs=timeout.milliseconds;
        const auto reply=s.receiptReviewReply;
        s.deferredReceiptReview=[cb,reply,fail=s.receiptReviewTransportFailure]{
            cb(fail?logos::AsyncResult<QString>{{},{"timeout"}}:logos::AsyncResult<QString>{reply,{}});
        };
    }
    template<class Callback>
    void wallet_cancel_private_receipt_reviewAsyncResult(const QString&, const QString&, const QString&, Callback cb, Timeout)
    { ++account_test::state.receiptCancels; cb(logos::AsyncResult<QString>{QStringLiteral("{\"ok\":true}"), {}}); }
    template<class Callback>
    void wallet_claim_private_receiptAsyncResult(const QString&, const QString&, const QString&, Callback cb, Timeout)
    {
        auto& s=account_test::state; ++s.receiptClaims;
        cb(logos::AsyncResult<QString>{s.receiptClaimReply,{}});
    }
    template<class Callback>
    void wallet_check_private_receiptAsyncResult(const QString&, const QString&, Callback cb, Timeout)
    {
        auto& s=account_test::state; ++s.receiptChecks;
        cb(logos::AsyncResult<QString>{s.receiptCheckReply,{}});
    }

    template<class Callback>
    void wallet_get_public_account_initial_keyAsyncResult(
        const QString& id, Callback cb, Timeout)
    {
        auto& s = account_test::state;
        s.initialKeyRequests << id;
        const QString reply = s.initialKeyReplies.value(
            id, QStringLiteral("{\"ok\":false,\"code\":\"initial_key_unavailable\"}"));
        const bool fail = s.initialKeyTransportFailure;
        s.pendingInitialKeys.emplace_back([cb, reply, fail]() {
            logos::AsyncResult<QString> result{reply, {}};
            if (fail)
                result.error.message = "timeout";
            cb(result);
        });
    }

    template<class Callback>
    void wallet_get_private_account_receive_keysAsyncResult(
        const QString& id, Callback cb, Timeout)
    {
        auto& s=account_test::state;
        s.privateKeyRequests << id;
        const QString reply=s.privateKeyReplies.value(id, QStringLiteral("{\"ok\":false}"));
        s.pendingPrivateKeys.emplace_back([cb,reply]() {
            cb(logos::AsyncResult<QString>{reply, {}});
        });
    }

    template<class Callback>
    void wallet_discover_tokenAsyncResult(
        const QString& account, const QString& definition, Callback cb, Timeout)
    {
        auto& st = account_test::state;
        ++st.tokenDiscoveryCalls;
        const auto found = st.tokenReplies.find(definition);
        const QString reply = found == st.tokenReplies.end() ? QString() : found->second;
        Q_UNUSED(account);
        st.pendingTokenDiscovery.push_back([cb, reply]() {
            logos::AsyncResult<QString> result{reply, {}};
            if (reply.isEmpty())
                result.error.message = "transport";
            cb(result);
        });
    }

    template<class Callback>
    void wallet_discover_tokensAsyncResult(
        const QString& account, const QString& definitions, Callback cb, Timeout)
    {
        auto& st=account_test::state;
        ++st.tokenDiscoveryCalls;
        const auto ids=QJsonDocument::fromJson(definitions.toUtf8()).array();
        QJsonArray results;
        for(const auto& id:ids) {
            auto found=st.tokenReplies.find(id.toString());
            QJsonObject result;
            if(found!=st.tokenReplies.end())
                result=QJsonDocument::fromJson(found->second.toUtf8()).object();
            results.append(QJsonObject{{"definitionId",id},{"result",result}});
        }
        const auto reply=account_test::encode(QJsonObject{{"ok",true},{"results",results}});
        Q_UNUSED(account);
        st.pendingTokenDiscovery.push_back([cb,reply]() {
            cb(logos::AsyncResult<QString>{reply, {}});
        });
    }

    template<class Callback>
    void wallet_get_receive_detailsAsyncResult(const QString& id, Callback cb, Timeout)
    {
        auto& st = account_test::state;
        ++st.receiveDetailsCalls;
        st.lastReceiveDetailsAccount = id;
        const QString reply = st.receiveDetailsReply;
        const bool fail = st.receiveDetailsTransportFailure;
        st.pendingReceiveDetails.push_back([cb, reply, fail]() {
            logos::AsyncResult<QString> result{reply, {}};
            if (fail)
                result.error.message = "transport";
            cb(result);
        });
    }

    template<class Callback>
    void wallet_zone_binding_previewAsyncResult(Callback cb, Timeout)
    {
        auto& st=account_test::state;++st.zonePreviewCalls;
        auto reply=st.zonePreviewReply;
        if(st.deferZonePreview){st.pendingZonePreviews.push_back([cb,reply]{cb(logos::AsyncResult<QString>{reply,{}});});return;}
        cb(logos::AsyncResult<QString>{reply, {}});
    }

    template<class Callback>
    void wallet_bind_zoneAsyncResult(const QString& zoneId, Callback cb, Timeout)
    {
        auto& st = account_test::state;
        ++st.zoneBinds;
        st.lastBoundZone = zoneId;
        cb(logos::AsyncResult<QString>{st.zoneBindReply, {}});
    }

    template<class Callback>
    void wallet_list_transactionsAsyncResult(Callback cb, Timeout)
    {
        auto& st = account_test::state;
        ++st.transactionLists;
        const QString reply = st.transactionsReply.isEmpty()
            ? QStringLiteral("{\"ok\":true,\"requests\":[]}")
            : st.transactionsReply;
        if (st.deferTransactionList) {
            st.pendingTransactionList = [cb, reply]() { cb(logos::AsyncResult<QString>{reply, {}}); };
            return;
        }
        cb(logos::AsyncResult<QString>{reply, {}});
    }

    template<class Callback>
    void wallet_poll_transactionAsyncResult(qulonglong requestId, Callback cb, Timeout)
    {
        auto& st = account_test::state;
        ++st.polls;
        st.lastPollId = requestId;
        const auto reply=st.pollReply.isEmpty()?account_test::encode({
                {"ok", true}, {"requestId", static_cast<qint64>(requestId)},
                {"status", "included"}}):st.pollReply;
        st.pendingPoll = [cb, reply]() {
            cb(logos::AsyncResult<QString>{reply, {}});
        };
    }

    template<class Callback>
    void wallet_review_transfer_unsignedAsyncResult(
        qulonglong requestId, const QString& maxFee, Callback cb, Timeout)
    {
        auto& st = account_test::state;
        ++st.reviews;
        ++st.unsignedReviews;
        st.lastReviewId = requestId;
        st.lastReviewMaximum = maxFee;
        const bool modeled = maxFee.startsWith(QStringLiteral("buffer:"));
        const QString reply = !st.unsignedReviewReply.isEmpty() ? st.unsignedReviewReply :
            modeled ? account_test::encode({{"ok", true}, {"requestId", static_cast<qint64>(requestId)},
                {"feeReview", QJsonObject{
                    {"kind", "public"}, {"maxCharge", "990"}, {"tip", "0"}, {"payer", "Payer1111"},
                    {"limitChosenBy", "network_buffer"}, {"estimateUnavailable", false},
                    {"feeAtHead", "900"}, {"reserveAtHead", "900"}, {"nextReserveCeiling", "1013"},
                    {"quoteNonce", "1"}, {"quoteZone", QString(64, 'f')},
                    {"bufferPercent", maxFee.mid(7)}, {"height", "1667"}}}})
            : account_test::encode({
                {"ok", true}, {"requestId", static_cast<qint64>(requestId)},
                {"feeReview", QJsonObject{
                    {"kind", "public"}, {"maxCharge", maxFee}, {"tip", "0"},
                    {"payer", "Payer1111"}, {"limitChosenBy", "network_exact"},
                    {"estimateUnavailable", false}, {"feeAtHead", "900"}, {"reserveAtHead", "900"},
                    {"nextReserveCeiling", "1013"}, {"quoteNonce", "1"}, {"quoteZone", QString(64, 'f')},
                    {"height", "1667"}}}});
        const bool fail = st.reviewTransportFailure;
        st.pendingReview = [cb, reply, fail]() {
            if (fail) {
                cb(logos::AsyncResult<QString>{{}, {"timeout"}});
                return;
            }
            cb(logos::AsyncResult<QString>{reply, {}});
        };
    }

    template<class Callback>
    void wallet_review_transfer_with_bufferAsyncResult(
        qulonglong requestId, quint64 percent, const QString& maximum, Callback cb, Timeout)
    {
        auto& st = account_test::state;
        ++st.reviews;
        ++st.signingReviews;
        st.lastReviewId = requestId;
        // Like the core: a private-sender route reviews a private reserve,
        // marked as not a maximum; shielding a public, capped fee.
        const bool privateFee =
            st.sendKind == QStringLiteral("private_to_owned_private_native_transfer") ||
            st.sendKind == QStringLiteral("private_to_public_native_transfer") ||
            st.sendKind == QStringLiteral("private_to_foreign_private_native_transfer") ||
            st.sendKind == QStringLiteral("private_to_foreign_public_native_transfer");
        const QString reply = st.reviewReply.isEmpty()
            ? account_test::encode({
                {"ok", true}, {"requestId", static_cast<qint64>(requestId)},
                {"feeReview", QJsonObject{
                    {"kind", privateFee ? "private" : "public"},
                    {"maxCharge", maximum.isEmpty() ? QString("1200") : maximum}, {"tip", "5"},
                    {"payer", "Payer1111"}, {"feeAtHead", "900"}, {"height", "1667"},
                    {"chargeIsMaximum", !privateFee}, {"bufferPercent", QString::number(percent)},
                    {"reserveAtHead", "900"}, {"gasLimit", "409764"}}}})
            : st.reviewReply;
        const bool fail = st.reviewTransportFailure;
        st.pendingReview = [cb, reply, fail]() {
            if (fail) {
                cb(logos::AsyncResult<QString>{{}, {"timeout"}});
                return;
            }
            cb(logos::AsyncResult<QString>{reply, {}});
        };
    }

    template<class Callback>
    void wallet_prepare_token_callAsyncResult(const QString&, const QString&, const QString&,
        const QString&, const QString&, Callback cb, Timeout)
    {
        cb(logos::AsyncResult<QString>{QStringLiteral(R"({"ok":true,"requestId":88})"), {}});
    }

    template<class Callback>
    void wallet_resolve_associated_token_recipientAsyncResult(const QString&,const QString&,const QString&,
        const QString&,const QString&,Callback cb,Timeout)
    {
        auto& st=account_test::state;
        ++st.associatedRecipientCalls;
        const auto reply=st.associatedRecipientReply;
        st.pendingAssociatedRecipient.push_back([cb,reply](){cb(logos::AsyncResult<QString>{reply,{}});});
    }
    template<class Callback>
    void wallet_prepare_associated_token_callAsyncResult(const QString& owner,const QString& zone,const QString& program,
        const QString& definition,const QString& operation,const QString& sourceKind,const QString& destinationKind,
        const QString& destinationOwner,const QString& amount,Callback cb,Timeout)
    {
        auto& st=account_test::state;
        ++st.associatedPrepareCalls;st.associatedPrepareArgs={owner,zone,program,definition,operation,sourceKind,destinationKind,destinationOwner,amount};
        cb(logos::AsyncResult<QString>{QStringLiteral(R"({"ok":true,"requestId":99})"),{}});
    }

    template<class Callback>
    void wallet_prepare_associated_private_token_callAsyncResult(const QString& owner,const QString& zone,const QString& program,
        const QString& definition,const QString& recipient,const QString& amount,const QString& route,Callback cb,Timeout)
    {
        auto& st=account_test::state;
        ++st.associatedPrepareCalls;st.associatedPrepareArgs={owner,zone,program,definition,recipient,amount,route};
        cb(logos::AsyncResult<QString>{st.associatedPrivatePrepareReply.isEmpty()?QStringLiteral(R"({"ok":true,"requestId":100})"):st.associatedPrivatePrepareReply,{}});
    }
    template<class Callback>
    void wallet_prepare_owned_private_token_callAsyncResult(const QString&, const QString&, const QString&,
        const QString&, const QString&, const QString&, Callback cb, Timeout)
    {
        ++account_test::state.privateTokenPrepares;
        cb(logos::AsyncResult<QString>{QStringLiteral(R"({"ok":true,"requestId":89})"), {}});
    }
    template<class Callback>
    void wallet_prepare_foreign_private_token_callAsyncResult(const QString& account,const QString& zone,
        const QString& program,const QString& definition,const QString& request,const QString& amount,Callback cb,Timeout)
    {
        auto& st=account_test::state;
        ++st.foreignTokenPrepares;st.lastForeignToken={account,zone,program,definition,request,amount};
        cb(logos::AsyncResult<QString>{st.foreignTokenPrepareReply.isEmpty()?QStringLiteral(R"({"ok":true,"requestId":90})"):st.foreignTokenPrepareReply, {}});
    }
    template<class Callback>
    void wallet_prepare_token_receive_linkAsyncResult(const QString&,const QString&,const QString&,
        const QString&,const QString&,Callback cb,Timeout)
    {
        ++account_test::state.tokenLinkPrepares;
        const auto reply=account_test::state.linkPrepareReply;
        cb(logos::AsyncResult<QString>{reply.isEmpty()?QStringLiteral(R"({"ok":true,"requestId":91})"):reply, {}});
    }
    template<class Callback>
    void wallet_get_token_receive_linkAsyncResult(const QString&,const QString&,const QString&,
        const QString&,Callback cb,Timeout)
    {
        ++account_test::state.tokenLinkReads;
        const auto reply=account_test::state.linkReply;
        account_test::state.pendingTokenLink=[cb,reply]() mutable {cb(logos::AsyncResult<QString>{reply,{}});};
    }
    template<class Callback>
    void approval_review_owned_private_token_callAsyncResult(qulonglong, qulonglong, Callback cb, Timeout timeout)
    {
        account_test::state.privateTokenReviewTimeout=timeout.milliseconds;
        ++account_test::state.privateTokenReviews;
        cb(logos::AsyncResult<QString>{account_test::state.programQuoteReply, {}});
    }
    template<class Callback>
    void approval_execute_owned_private_token_callAsyncResult(qulonglong, const QString&, Callback cb, Timeout)
    {
        ++account_test::state.privateTokenExecutes;
        cb(logos::AsyncResult<QString>{account_test::state.privateTokenExecuteReply.isEmpty()?QStringLiteral(R"({"ok":false,"code":"token_review_again"})"):account_test::state.privateTokenExecuteReply, {}});
    }

    template<class Callback>
    void wallet_prepare_public_transferAsyncResult(
        const QString& sender,
        const QString& recipient,
        const QString& amount,
        Callback cb,
        Timeout)
    {
        auto& st = account_test::state;

        ++st.sendPrepares;
        st.sendSender = sender;
        st.sendRecipient = recipient;
        st.sendAmount = amount;
        st.sendKind = "public_native_transfer";

        const QString reply = st.sendPrepareReply.isEmpty()
            ? account_test::encode({
                {"ok", true},
                {"requestId", static_cast<qint64>(st.sendRequestId)}
            })
            : st.sendPrepareReply;

        const bool fail = st.sendPrepareTransportFailure;

        st.pendingSendPrepares.emplace_back([cb, reply, fail]() {
            if (fail) {
                cb(logos::AsyncResult<QString>{{}, {"timeout"}});
                return;
            }

            cb(logos::AsyncResult<QString>{reply, {}});
        });
    }

    template<class Callback>
    void approval_adopt_provider_transferAsyncResult(
        qulonglong sourceId, const QString& sender, const QString& recipient,
        const QString& amount, Callback cb, Timeout)
    {
        auto& st = account_test::state;
        ++st.adoptions;
        st.lastAdoptionSource = sourceId;
        st.sendSender = sender;
        st.sendRecipient = recipient;
        st.sendAmount = amount;
        st.sendKind = st.adoptionKind.isEmpty() ? QStringLiteral("public_native_transfer")
                                                : st.adoptionKind;
        const QString reply = st.adoptionReply.isEmpty()
            ? account_test::encode({{"ok", true},
                {"requestId", static_cast<qint64>(st.sendRequestId)},
                {"sourceRequestId", static_cast<qint64>(sourceId)}})
            : st.adoptionReply;
        cb(logos::AsyncResult<QString>{reply, {}});
    }

    template<class Callback>
    void wallet_prepare_shielding_transferAsyncResult(
        const QString& sender, const QString& recipient,
        const QString& amount, Callback cb, Timeout t)
    {
        wallet_prepare_public_transferAsyncResult(
            sender, recipient, amount, cb, t);
        auto& st = account_test::state;
        ++st.shieldingPrepares;
        st.sendKind = "public_to_owned_private_native_transfer";
    }

    template<class Callback>
    void wallet_prepare_private_transferAsyncResult(
        const QString& sender, const QString& recipient,
        const QString& amount, Callback cb, Timeout t)
    {
        wallet_prepare_public_transferAsyncResult(
            sender, recipient, amount, cb, t);
        auto& st = account_test::state;
        ++st.privatePrepares;
        st.sendKind = "private_to_owned_private_native_transfer";
    }

    template<class Callback>
    void wallet_prepare_deshielding_transferAsyncResult(
        const QString& sender, const QString& recipient,
        const QString& amount, Callback cb, Timeout t)
    {
        wallet_prepare_public_transferAsyncResult(
            sender, recipient, amount, cb, t);
        auto& st = account_test::state;
        ++st.deshieldingPrepares;
        st.sendKind = "private_to_public_native_transfer";
    }

    template<class Callback>
    void wallet_prepare_foreign_private_transferAsyncResult(
        const QString& sender, const QString& keys,
        const QString& amount, Callback cb, Timeout t)
    {
        auto& st = account_test::state;
        ++st.foreignPrivatePrepares;
        st.lastForeignKeys = keys;
        const QString npk = keys.section(QLatin1Char('\n'), 0, 0);
        wallet_prepare_public_transferAsyncResult(sender, npk, amount, cb, t);
        st.sendKind = st.foreignKindOverride.isEmpty()
            ? (st.foreignSenderPrivate ? "private_to_foreign_private_native_transfer"
                                       : "public_to_foreign_private_native_transfer")
            : st.foreignKindOverride;
    }

    template<class Callback>
    void wallet_auto_syncAsyncResult(const QString&, Callback cb, Timeout)
    {
        auto& st = account_test::state;
        ++st.autoSyncs;
        const QString reply = st.autoSyncReply.isEmpty()
            ? account_test::encode({{"ok", true}, {"syncComplete", true},
                  {"privateSync", QJsonObject{{"state", "synced"}, {"lastSyncedMs", 1700000000000.0},
                                              {"lastSyncedBlock", 42}}},
                  {"scanProgress", QJsonObject{{"startBlock", 42}, {"scannedBlock", 42}, {"targetBlock", 42}}}})
            : st.autoSyncReply;
        if (st.deferAutoSync) {
            st.pendingAutoSync = [cb, reply, fail = st.autoSyncTransportFailure]() { cb(fail ? logos::AsyncResult<QString>{{}, {"timeout"}} : logos::AsyncResult<QString>{reply, {}}); };
            return;
        }
        cb(st.autoSyncTransportFailure ? logos::AsyncResult<QString>{{}, {"timeout"}} : logos::AsyncResult<QString>{reply, {}});
    }

    template<class Callback>
    void wallet_syncAsyncResult(const QString&, Callback cb, Timeout)
    {
        auto& st = account_test::state;
        ++st.walletSyncs;
        cb(logos::AsyncResult<QString>{
            st.walletSyncReply.isEmpty()
                ? account_test::encode({{"ok", true}, {"syncComplete", true}})
                : st.walletSyncReply,
            {}});
    }

    template<class Callback>
    void wallet_list_pending_transactionsAsyncResult(
        Callback cb,
        Timeout)
    {
        ++account_test::state.sendRecoveryReads;
        const QString reply =
            account_test::state.sendRecoveryReply.isEmpty()
                ? QStringLiteral(R"({"ok":true,"requests":[]})")
                : account_test::state.sendRecoveryReply;

        if (account_test::state.deferSendRecovery)
            account_test::state.pendingSendRecovery.emplace_back([cb, reply]() mutable {
                cb(logos::AsyncResult<QString>{reply, {}});
            });
        else
            cb(logos::AsyncResult<QString>{reply, {}});
    }

    template<class Callback>
    void wallet_cancel_pending_transactionAsyncResult(
        qulonglong requestId,
        Callback cb,
        Timeout)
    {
        ++account_test::state.sendCancellations;
        account_test::state.lastSendCancellationId = requestId;

        if (!account_test::state.sendCancelReply.isEmpty()) {
            cb(logos::AsyncResult<QString>{account_test::state.sendCancelReply, {}});
            return;
        }
        cb(logos::AsyncResult<QString>{
            account_test::encode({
                {"ok", true},
                {"requestId", static_cast<qint64>(requestId)},
                {"status", "rejected"}
            }),
            {}
        });
    }

    template<class Callback>
    void wallet_get_transaction_statusAsyncResult(
        qulonglong requestId,
        Callback cb,
        Timeout)
    {
        auto& st = account_test::state;

        ++st.sendStatusQueries;

        const QString reply = st.sendStatusReply.isEmpty()
            ? account_test::encode({
                {"ok", true},
                {"requestId", static_cast<qint64>(requestId)},
                {"kind", st.sendKind},
                {"accountId", st.sendSender},
                {"destinationAccountId", st.sendRecipient},
                {"amountLe16Hex", st.sendAmount},
                {"signingSource", "software"},
                {"status", "pending"}
            })
            : st.sendStatusReply;
        QString merged = reply;
        if (!st.statusExtra.isEmpty() && st.sendStatusReply.isEmpty()) {
            QJsonObject object = QJsonDocument::fromJson(reply.toUtf8()).object();
            for (auto it = st.statusExtra.begin(); it != st.statusExtra.end(); ++it)
                object.insert(it.key(), it.value());
            merged = account_test::encode(object);
        }

        const bool fail = st.sendStatusTransportFailure;

        st.pendingSendStatus = [cb, merged, fail]() {
            if (fail) {
                cb(logos::AsyncResult<QString>{{}, {"timeout"}});
                return;
            }

            cb(logos::AsyncResult<QString>{merged, {}});
        };
    }

    template<class Callback> void wallet_statusAsyncResult(Callback cb, Timeout) {
        auto& st = account_test::state;
        const QString reply = wallet_status();
        if (st.deferStatus)
            st.pendingStatus = [cb, reply]() { cb(logos::AsyncResult<QString>{reply, {}}); };
        else
            cb(logos::AsyncResult<QString>{reply, {}});
    }
    QString wallet_status() {
        auto& st = account_test::state;
        ++st.statusCalls;
        if (!st.statusReply.isEmpty())
            return st.statusReply;
        QJsonObject status{{"ok", true}, {"state", "open"},
            {"configPath", st.storage + ".config"},
            {"storagePath", st.storage}, {"syncComplete", true}};
        if (!st.privateSyncStatus.isUndefined())
            status.insert("privateSync", st.privateSyncStatus);
        if (!st.privateInboxStatus.isEmpty()) {
            status.insert("zoneBinding", "verified");
            status.insert("privateInbox", st.privateInboxStatus);
        }
        status.insert("explorerTransactionPrefix",
            st.explorerPrefixStatus.isEmpty() ? QJsonValue() : QJsonValue(st.explorerPrefixStatus));
        // Mirrors the core: both gates closed unless a test opens them.
        if (st.executionStatusOverride.isUndefined()) {
            // Field omitted entirely.
        } else if (!st.executionStatusOverride.isNull()) {
            status.insert("execution", st.executionStatusOverride);
        } else if (st.executionGatesOpen) {
            status.insert("execution", QJsonObject{
                {"submissionEnabled", true}, {"feePolicyApproved", true}, {"blocker", ""}});
        } else {
            status.insert("execution", QJsonObject{
                {"submissionEnabled", false}, {"feePolicyApproved", false},
                {"blocker", "submission_disabled"}});
        }
        return account_test::encode(status);
    }

    template<class Callback>
    void wallet_execute_transactionAsyncResult(
        qulonglong requestId, Callback cb, Timeout)
    {
        auto& st = account_test::state;
        ++st.walletExecutes;
        st.lastWalletExecuteId = requestId;
        const QString reply = st.walletExecuteReply.isEmpty()
            ? account_test::encode({
                {"ok", true}, {"requestId", static_cast<qint64>(requestId)},
                {"status", "submitted"}, {"txHash", QString(64, 'e')}})
            : st.walletExecuteReply;
        const bool fail = st.walletExecuteTransportFailure;
        st.pendingWalletExecute = [cb, reply, fail]() {
            if (fail) {
                cb(logos::AsyncResult<QString>{{}, {"timeout"}});
                return;
            }
            cb(logos::AsyncResult<QString>{reply, {}});
        };
    }
    template<class Callback>
    void wallet_execute_transfer_approvedAsyncResult(
        qulonglong requestId, const QString& maxFee, Callback cb, Timeout t)
    {
        auto& st = account_test::state;
        ++st.approvedExecutes;
        st.lastApprovedMaximum = maxFee;
        wallet_execute_transactionAsyncResult(requestId, cb, t);
    }
    QString wallet_list_saved() {
        if (!account_test::state.savedWalletsReply.isEmpty())
            return account_test::state.savedWalletsReply;
        return QStringLiteral("{\"ok\":true,\"sharedWalletState\":\"absent\",\"wallets\":[]}");
    }
    QString wallet_display_metadata_location() {
        auto& s = account_test::state;
        ++s.displayLocationCalls;
        if (!s.displayLocationReply.isEmpty())
            return s.displayLocationReply;
        if (s.displayFile.isEmpty())
            return QStringLiteral("{\"ok\":false,\"code\":\"display_metadata_unavailable\"}");
        return account_test::encode({{"ok", true}, {"path", s.displayFile}});
    }
    QString wallet_list_accounts() {
        auto& s = account_test::state;
        if (!s.inventoryReply.isEmpty()) return s.inventoryReply;
        return account_test::encode({{"ok", true}, {"accounts", s.inventories.value(s.storage)}});
    }
    QString wallet_get_balance(const QString& id) {
        auto& s = account_test::state;
        s.balanceAccount = id;
        if (!s.balanceReply.isEmpty()) return s.balanceReply;
        QString kind;
        for(const auto& value:s.inventories.value(s.storage))
            if(value.toObject().value("accountId")==id)
                kind=value.toObject().value("accountKind").toString();
        return account_test::encode({{"ok", true}, {"accountId",id},{"accountKind",kind},{"balance", id.endsWith('b') ? "22" : "11"}});
    }
    template<class Callback> void wallet_get_balanceAsyncResult(const QString& id, Callback cb, Timeout) {
        const auto reply=wallet_get_balance(id);
        if(account_test::state.deferBalance)
            account_test::state.pendingBalance=[cb,reply](){cb(logos::AsyncResult<QString>{reply,{}});};
        else cb(logos::AsyncResult<QString>{reply,{}});
    }
    QString wallet_open(const QString&, const QString& storage,
                        const QString& password) {
        account_test::state.openPasswordForwarded =
            password == QStringLiteral("test-unlock-phrase");
        account_test::state.storage = storage;
        return wallet_status();
    }
    template<class Callback> void wallet_switchAsyncResult(
        const QString&, const QString& storage, const QString& password,
        Callback cb, Timeout) {
        ++account_test::state.switches;
        account_test::state.switchPasswordForwarded =
            password == QStringLiteral("test-unlock-phrase");
        account_test::state.storage = storage;
        cb(logos::AsyncResult<QString>{wallet_status(), {}});
    }
    template<class Callback> void wallet_createAsyncResult(const QString&, const QString&, Callback cb, Timeout) {
        ++account_test::state.createCalls;
        const QString& reply = account_test::state.createReply;
        cb(logos::AsyncResult<QString>{reply.isEmpty()
            ? QStringLiteral("{\"ok\":false,\"code\":\"not_used_in_test\"}")
            : reply, {}});
    }
    template<class Callback> void wallet_create_namedAsyncResult(const QString&, const QString&, const QString&, Callback cb, Timeout t) {
        wallet_createAsyncResult({}, {}, cb, t);
    }
    template<class Callback> void create(const QString& kind, Callback cb) {
        auto& s = account_test::state;
        ++s.creates;
        const QString storage = s.storage;
        s.pending = [kind, storage, cb] {
            auto& s = account_test::state;
            if (s.creationTransportFailure) {
                cb(logos::AsyncResult<QString>{{}, {"timeout"}});
                return;
            }
            if (!s.creationReply.isEmpty()) {
                cb(logos::AsyncResult<QString>{s.creationReply, {}});
                return;
            }
            const QString id(64, kind == "private" ? 'b' : 'c');
            s.inventories[storage].append(account_test::account(id, kind));
            cb(logos::AsyncResult<QString>{account_test::encode(
                {{"ok", true}, {"accountId", id}, {"accountKind", kind}}), {}});
        };
    }
    template<class Callback> void wallet_create_private_accountAsyncResult(Callback cb, Timeout) { create("private", cb); }
    template<class Callback> void wallet_create_public_accountAsyncResult(Callback cb, Timeout) { create("public", cb); }

    template<class Callback>
    void wallet_restore_namedAsyncResult(
        const QString& walletName,
        const QString&,
        const QString&,
        const QString&,
        Callback cb,
        Timeout)
    {
        auto& s = account_test::state;
        ++s.restoreCalls;
        s.storage =
            QStringLiteral("/test/") +
            walletName +
            QStringLiteral("/storage.json");

        cb(logos::AsyncResult<QString>{
            account_test::encode({
                {"ok", true},
                {"configPath", s.storage + ".config"},
                {"storagePath", s.storage},
                {"syncComplete", true}
            }),
            {}
        });
    }

    QString wallet_confirm_recovery_backup(const QString& storagePath)
    {
        auto& st = account_test::state;
        ++st.backupConfirms;
        st.lastBackupPath = storagePath;
        return st.backupConfirmReply.isEmpty()
            ? account_test::encode({{"ok", true}})
            : st.backupConfirmReply;
    }

    template<class Callback>
    void keycard_availableAsyncResult(
        Callback cb,
        Timeout)
    {
        cb(logos::AsyncResult<bool>{
            account_test::state.keycardAvailable,
            {}
        });
    }

    template<class Callback>
    void keycard_get_public_accountAsyncResult(
        const QString&,
        const QString&,
        Callback cb,
        Timeout)
    {
        cb(logos::AsyncResult<QString>{
            account_test::state.keycardAccountId,
            {}
        });
    }

    template<class Callback>
    void approval_list_transaction_requestsAsyncResult(
        Callback cb,
        Timeout)
    {
        auto& s = account_test::state;

        const QString reply =
            s.approvalListReply.isEmpty()
                ? account_test::encode({
                    {"ok", true},
                    {"requests", QJsonArray{}}
                })
                : s.approvalListReply;

        cb(logos::AsyncResult<QString>{reply, {}});
    }

    template<class Callback>
    void wallet_preflight_token_transferAsyncResult(const QString&, const QString&,
        const QString&, const QString&, const QString&, const QString&, Callback cb, Timeout)
    {
        cb(logos::AsyncResult<QString>{account_test::encode(
            {{"ok", false}, {"code", "token_deployment_unverified"}}), {}});
    }

    template<class Callback>
    void approval_list_connection_requestsAsyncResult(Callback cb, Timeout)
    {
        const auto reply = account_test::state.connectionListReply.isEmpty()
            ? account_test::encode({{"ok", true}, {"requests", QJsonArray{}}})
            : account_test::state.connectionListReply;
        cb(logos::AsyncResult<QString>{reply, {}});
    }

    template<class Callback>
    void approval_approve_connectionAsyncResult(const QString&, const QString& account,
                                                 Callback cb, Timeout)
    {
        ++account_test::state.connectionApprovals;
        account_test::state.lastConnectionAccount = account;
        const auto reply = account_test::state.connectionApprovalReply.isEmpty()
            ? account_test::encode({{"ok", true}})
            : account_test::state.connectionApprovalReply;
        cb(logos::AsyncResult<QString>{reply, {}});
    }

    template<class Callback>
    void approval_list_connected_appsAsyncResult(Callback cb, Timeout)
    {
        ++account_test::state.connectedAppsLists;
        const auto reply = account_test::state.connectedAppsReply.isEmpty()
            ? account_test::encode({{"ok", true}, {"walletScope", "/test/storage.json"},
                {"zoneId", QString(64, 'a')}, {"apps", QJsonArray{}}})
            : account_test::state.connectedAppsReply;
        cb(logos::AsyncResult<QString>{reply, {}});
    }

    template<class Callback>
    void approval_disconnect_appAsyncResult(const QString& name, const QString& instance,
        const QString& scope, const QString& zone, Callback cb, Timeout)
    {
        ++account_test::state.disconnects;
        account_test::state.lastDisconnect = {name, instance, scope, zone};
        const auto reply = account_test::state.disconnectReply.isEmpty()
            ? account_test::encode({{"ok", true}, {"status", "disconnected"}})
            : account_test::state.disconnectReply;
        cb(logos::AsyncResult<QString>{reply, {}});
    }

    template<class Callback>
    void approval_reject_connectionAsyncResult(const QString&, Callback cb, Timeout)
    {
        ++account_test::state.connectionRejections;
        cb(logos::AsyncResult<QString>{account_test::encode({{"ok", true}}), {}});
    }

    template<class Callback>
    void approval_review_program_callAsyncResult(qulonglong, qulonglong, Callback cb, Timeout)
    {
        cb(logos::AsyncResult<QString>{account_test::state.programQuoteReply, {}});
    }

    template<class Callback>
    void approval_verify_program_sourceAsyncResult(qulonglong requestId,
                                                        Callback cb, Timeout timeout)
    {
        ++account_test::state.sourceVerifications;
        account_test::state.programSourceTimeout=timeout.milliseconds;
        const auto reply = account_test::state.programSourceReply.isEmpty()
            ? account_test::encode({{"ok", true},
                {"requestId", static_cast<qint64>(requestId)},
                {"artifactStatus", "artifact_match_immutable"},
                {"executionAuthorized", false}})
            : account_test::state.programSourceReply;
        auto complete=[cb,reply,timeout,latency=account_test::state.programSourceLatency]() mutable {
            if(latency>timeout.milliseconds)cb(logos::AsyncResult<QString>{QString(),{"timeout"}});
            else cb(logos::AsyncResult<QString>{reply,{}});
        };
        if(account_test::state.deferProgramSource)account_test::state.programSourceCallback=complete;
        else complete();
    }

    template<class Callback>
    void approval_reject_transactionAsyncResult(
        qulonglong requestId,
        Callback cb,
        Timeout)
    {
        auto& s = account_test::state;
        ++s.approvalRejects;
        s.lastApprovalRequestId = requestId;

        const QString reply =
            s.approvalRejectReply.isEmpty()
                ? account_test::encode({
                    {"ok", true},
                    {"requestId", static_cast<qint64>(requestId)},
                    {"status", "rejected"}
                })
                : s.approvalRejectReply;

        cb(logos::AsyncResult<QString>{reply, {}});
    }

    template<class Callback>
    void approval_execute_transactionAsyncResult(
        qulonglong requestId,
        Callback cb,
        Timeout)
    {
        auto& s = account_test::state;
        ++s.approvalExecutes;
        s.lastApprovalRequestId = requestId;

        const QString reply =
            s.approvalExecuteReply.isEmpty()
                ? account_test::encode({
                    {"ok", true},
                    {"requestId", static_cast<qint64>(requestId)},
                    {"status", "executed"}
                })
                : s.approvalExecuteReply;

        cb(logos::AsyncResult<QString>{reply, {}});
    }

    template<class Callback>
    void approval_execute_transaction_keycardAsyncResult(
        qulonglong requestId,
        const QString&,
        Callback cb,
        Timeout)
    {
        auto& s = account_test::state;
        ++s.approvalKeycardExecutes;
        s.lastKeycardRequestId = requestId;

        const QString reply =
            s.approvalKeycardExecuteReply.isEmpty()
                ? account_test::encode({
                    {"ok", true},
                    {"requestId", static_cast<qint64>(requestId)},
                    {"status", "executed"}
                })
                : s.approvalKeycardExecuteReply;

        cb(logos::AsyncResult<QString>{reply, {}});
    }
};
struct LogosModules {
    explicit LogosModules(LogosAPI*) {}
    TestFieldWallet field_wallet;
};
