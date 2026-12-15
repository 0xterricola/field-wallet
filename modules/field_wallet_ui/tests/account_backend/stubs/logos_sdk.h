#pragma once
#include "logos_api.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QStringList>
#include <functional>
#include <vector>
#include <string>

struct Timeout { explicit Timeout(int) {} };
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
    QString savedWalletsReply;
    // The core's profile-local display metadata file; empty = unavailable.
    QString displayFile;
    QString displayLocationReply;
    int displayLocationCalls = 0;
    QString balanceReply;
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
    QString transactionsReply;
    QString zonePreviewReply;
    int backupConfirms = 0;
    QString lastBackupPath;
    QString backupConfirmReply;
    QString zoneBindReply;
    int zoneBinds = 0;
    QString lastBoundZone;
    int transactionLists = 0;
    int polls = 0;
    qulonglong lastPollId = 0;
    std::function<void()> pendingPoll;
    int reviews = 0;
    bool reviewTransportFailure = false;
    qulonglong lastReviewId = 0;
    QString lastReviewTip;
    std::function<void()> pendingReview;
    // Wallet-owned execution (wallet_execute_transaction).
    QString walletExecuteReply;
    bool walletExecuteTransportFailure = false;
    int walletExecutes = 0;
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

    int approvalRejects = 0;
    int approvalExecutes = 0;
    int approvalKeycardExecutes = 0;

    qulonglong lastApprovalRequestId = 0;
    qulonglong lastKeycardRequestId = 0;


    QString sendRecoveryReply;
    int sendCancellations = 0;
    qulonglong lastSendCancellationId = 0;

    int sendPrepares = 0;
    int sendStatusQueries = 0;

    qulonglong sendRequestId = 42;

    QString sendSender;
    QString sendRecipient;
    QString sendInitialKey;
    QString sendKind = "public_native_transfer";
    int shieldingPrepares = 0;
    int privatePrepares = 0;
    int deshieldingPrepares = 0;
    int keyedSendPrepares = 0;
    QString sendAmount;

    QString sendPrepareReply;
    QString sendStatusReply;

    bool sendPrepareTransportFailure = false;
    bool sendStatusTransportFailure = false;

    std::vector<std::function<void()>> pendingSendPrepares;
    std::function<void()> pendingSendStatus;

    std::function<void()> pending;

    // wallet_get_public_account_initial_key: replies keyed by account id
    // (default: initial_key_unavailable), delivered when the test chooses.
    QMap<QString, QString> initialKeyReplies;
    bool initialKeyTransportFailure = false;
    QStringList initialKeyRequests;
    std::vector<std::function<void()>> pendingInitialKeys;

    // wallet_get_public_account_readiness: replies keyed by account id
    // (default: unable_to_verify / existence_ambiguous, as LEZ Core 0.8.0
    // answers for an account it cannot confirm), delivered when the test
    // chooses.
    QMap<QString, QString> readinessReplies;
    QStringList readinessTransportFailures;
    QStringList readinessRequests;

    QString tokenPreflightReply;
    QStringList tokenPreflightRequests;
    bool tokenPreflightTransportFailure = false;
    std::vector<std::function<void()>> pendingTokenPreflights;
    QString tokenTransferPrepareReply;
    QStringList tokenTransferPrepareRequests;
    bool tokenTransferPrepareTransportFailure = false;
    std::vector<std::function<void()>> pendingTokenTransferPrepares;
    QString tokenDiscoveryReply;
    QString tokenInitializationReply;
    QStringList tokenInitializationRequests;
    bool tokenInitializationTransportFailure = false;
    std::vector<std::function<void()>> pendingTokenInitializations;

    bool tokenDiscoveryTransportFailure = false;
    QStringList tokenDiscoveryRequests;
    std::vector<std::function<void()>> pendingTokenDiscoveries;
    std::vector<std::pair<QString, std::function<void()>>> pendingReadiness;
};
inline State state;

// Delivers the oldest pending readiness answer for `id`; false if none.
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
    void wallet_zone_binding_previewAsyncResult(Callback cb, Timeout)
    {
        cb(logos::AsyncResult<QString>{account_test::state.zonePreviewReply, {}});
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
        cb(logos::AsyncResult<QString>{reply, {}});
    }

    template<class Callback>
    void wallet_poll_transactionAsyncResult(qulonglong requestId, Callback cb, Timeout)
    {
        auto& st = account_test::state;
        ++st.polls;
        st.lastPollId = requestId;
        st.pendingPoll = [cb, requestId]() {
            cb(logos::AsyncResult<QString>{account_test::encode({
                {"ok", true}, {"requestId", static_cast<qint64>(requestId)},
                {"status", "included"}}), {}});
        };
    }

    template<class Callback>
    void wallet_review_transferAsyncResult(
        qulonglong requestId, Callback cb, Timeout)
    {
        auto& st = account_test::state;
        ++st.reviews;
        st.lastReviewId = requestId;
        const QString reply = st.reviewReply.isEmpty()
            ? account_test::encode({
                {"ok", true}, {"requestId", static_cast<qint64>(requestId)},
                {"feeReview", QJsonObject{
                    {"kind", "public"}, {"maxCharge", "1200"}, {"tip", "5"},
                    {"payer", "Payer1111"}, {"feeAtHead", "900"}, {"height", "1667"}}}})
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

    // The tip-carrying review the backend calls; the default reply echoes
    // the requested tip, as the core's validated review does.
    template<class Callback>
    void wallet_review_transfer_with_tipAsyncResult(
        qulonglong requestId, const QString& tip, Callback cb, Timeout)
    {
        auto& st = account_test::state;
        ++st.reviews;
        st.lastReviewId = requestId;
        st.lastReviewTip = tip;
        const QString reply = st.reviewReply.isEmpty()
            ? account_test::encode({
                {"ok", true}, {"requestId", static_cast<qint64>(requestId)},
                {"feeReview", QJsonObject{
                    {"kind", "public"}, {"maxCharge", "1200"}, {"tip", tip},
                    {"payer", "Payer1111"}, {"feeAtHead", "900"}, {"height", "1667"},
                    {"reserveAtHead", "1000"}, {"maxChargeEnforceable", true}}}})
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
    void wallet_prepare_public_transfer_with_initial_keyAsyncResult(
        const QString& sender, const QString& recipient, const QString& key,
        const QString& amount, Callback cb, Timeout t)
    {
        ++account_test::state.keyedSendPrepares;
        wallet_prepare_public_transferAsyncResult(sender, recipient, amount, cb, t);
        account_test::state.sendInitialKey = key;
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
        st.sendInitialKey.clear();
        st.sendKind = "public_native_transfer";
        st.sendAmount = amount;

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
    void wallet_list_pending_transactionsAsyncResult(
        Callback cb,
        Timeout)
    {
        const QString reply =
            account_test::state.sendRecoveryReply.isEmpty()
                ? QStringLiteral(R"({"ok":true,"requests":[]})")
                : account_test::state.sendRecoveryReply;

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
                {"destinationAccountId", st.sendRecipient}, {"destinationInitialKey", st.sendInitialKey},
                {"amountLe16Hex", st.sendAmount},
                {"signingSource", "software"},
                {"status", "pending"}
            })
            : st.sendStatusReply;

        const bool fail = st.sendStatusTransportFailure;

        st.pendingSendStatus = [cb, reply, fail]() {
            if (fail) {
                cb(logos::AsyncResult<QString>{{}, {"timeout"}});
                return;
            }

            cb(logos::AsyncResult<QString>{reply, {}});
        };
    }

    QString wallet_status() {
        const auto& st = account_test::state;
        if (!st.statusReply.isEmpty())
            return st.statusReply;
        QJsonObject status{{"ok", true}, {"state", "open"},
            {"configPath", st.storage + ".config"},
            {"storagePath", st.storage}, {"syncComplete", true}};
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
    template<class Callback>
    void wallet_prepare_token_initializationAsyncResult(
        const QString& account, const QString& definition,
        Callback cb, Timeout)
    {
        auto& s = account_test::state;
        s.tokenInitializationRequests << account << definition;

        const QString reply = s.tokenInitializationReply;
        const bool fail = s.tokenInitializationTransportFailure;

        s.pendingTokenInitializations.emplace_back(
            [cb, reply, fail]() mutable {
                if (fail) {
                    cb(logos::AsyncResult<QString>{{}, {"timeout"}});
                    return;
                }
                cb(logos::AsyncResult<QString>{reply, {}});
            });
    }

    template<class Callback>
    void wallet_preflight_token_transferAsyncResult(
        const QString& sender,
        const QString& recipient,
        const QString& definition,
        const QString& program,
        const QString& amount,
        const QString& zone,
        Callback cb, Timeout)
    {
        auto& s = account_test::state;

        s.tokenPreflightRequests
            << sender << recipient << definition
            << program << amount << zone;

        const QString reply = s.tokenPreflightReply;
        const bool fail = s.tokenPreflightTransportFailure;

        s.pendingTokenPreflights.emplace_back([cb, reply, fail]() {
            if (fail) {
                cb(logos::AsyncResult<QString>{{}, {"timeout"}});
                return;
            }
            cb(logos::AsyncResult<QString>{reply, {}});
        });
    }

    template<class Callback>
    void wallet_prepare_token_transferAsyncResult(
        const QString& sender, const QString& recipient,
        const QString& definition, const QString& program,
        const QString& amount, const QString& zone,
        Callback cb, Timeout)
    {
        auto& s = account_test::state;
        s.tokenTransferPrepareRequests << sender << recipient << definition
                                       << program << amount << zone;
        const QString reply = s.tokenTransferPrepareReply;
        const bool fail = s.tokenTransferPrepareTransportFailure;
        s.pendingTokenTransferPrepares.emplace_back([cb, reply, fail]() {
            if (fail)
                cb(logos::AsyncResult<QString>{{}, {"timeout"}});
            else
                cb(logos::AsyncResult<QString>{reply, {}});
        });
    }

    template<class Callback>
    void wallet_discover_tokenAsyncResult(
        const QString& id, const QString& definition,
        Callback cb, Timeout)
    {
        auto& s = account_test::state;
        s.tokenDiscoveryRequests << id << definition;

        const QString reply = s.tokenDiscoveryReply;
        const bool fail = s.tokenDiscoveryTransportFailure;

        s.pendingTokenDiscoveries.emplace_back([cb, reply, fail]() {
            if (fail) {
                cb(logos::AsyncResult<QString>{{}, {"timeout"}});
                return;
            }
            cb(logos::AsyncResult<QString>{reply, {}});
        });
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
            if (fail) {
                cb(logos::AsyncResult<QString>{{}, {"timeout"}});
                return;
            }
            cb(logos::AsyncResult<QString>{reply, {}});
        });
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
            if (fail) {
                cb(logos::AsyncResult<QString>{{}, {"timeout"}});
                return;
            }
            cb(logos::AsyncResult<QString>{reply, {}});
        });
    }
    template<class Callback>
    void wallet_syncAsyncResult(const QString&, Callback cb, Timeout) {
        cb(logos::AsyncResult<QString>{
            account_test::encode({{"ok", true}, {"syncComplete", true}}), {}});
    }

    QString wallet_get_balance(const QString& id) {
        auto& s = account_test::state;
        s.balanceAccount = id;
        if (!s.balanceReply.isEmpty()) return s.balanceReply;
        return account_test::encode({{"ok", true}, {"balance", id.endsWith('b') ? "22" : "11"}});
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
