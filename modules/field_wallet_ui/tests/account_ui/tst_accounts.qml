import QtQuick
import QtTest
import "../../src/qml" as Wallet

Item {
    id: fixture
    width: 1000
    height: 720
    property QtObject logos: QtObject {
        function module(name) { return fakeBackend }
        signal viewModuleReadyChanged(string moduleName, bool isReady)
    }
    QtObject {
        id: fakeBackend
        property bool ready: true
        property string buildLabel: "test"
        property string walletState: "open"
        property string configPath: "/test/config.json"
        property string storagePath: "/test/storage.json"
        property string recoveryPhrase: ""
        property string savedWalletsJson: "[]"
        property string walletDiscoveryState: "ready"
        property string sharedWalletState: "absent"
        property string preferredWalletKey: ""
        property string accountsJson: '[{"accountId":"aaaaaaaaaaaaaaaa","accountKind":"public"}]'
        property bool accountsLoaded: true
        property bool accountBusy: false
        property bool assetsRefreshInFlight: false
        property string assetsRefreshError: ""
        property bool walletBusy: false
        property bool walletSwitchBusy: false
        property bool keycardAvailable: false
        property bool keycardBusy: false
        property string keycardAccountId: ""
        property string keycardError: ""
        property bool sendBusy: false
        property string sendError: ""
        property string sendRecipientKeysError: ""
        function clearRecipientKeysError() { sendRecipientKeysError = "" }
        property string sendPreparedJson: ""
        property bool sendCancelBusy: false
        property string sendCancelError: ""
        property string sendCancelResult: ""
        property bool sendRecoveryBusy: false
        property string sendRecoveryError: ""
        property string sendPendingTransactionsJson: "[]"
        property string approvalTransactionsJson: "[]"
        property bool approvalBusy: false
        property bool approvalSubmitting: false
        property bool approvalStatusUncertain: false
        property string approvalError: ""
        property string approvalResult: ""
        property string approvalFeeReviewJson: ""

        property string approvalProgramVerificationJson: ""
        property bool approvalProgramVerificationBusy: false
        property int programVerificationCalls: 0
        property var programVerificationArguments: []

        function clearApprovalProgramVerification() {
            approvalProgramVerificationJson = ""
            approvalProgramVerificationBusy = false
        }

        property string releaseRoutesJson: '{"publicNativeSend":true,"shielding":true,"deshielding":true,"privateTransfer":true,"foreignPrivateSend":true,"foreignDeshielding":true,"tokenInitialization":true,"tokenTransfer":true}'

        property int reviewProgramFeeCalls: 0
        function reviewApprovalProgramFee(requestId, buffer) { reviewProgramFeeCalls++ }
        property var associatedExecuteArguments: []
        function executeApprovalProgram(requestId, digest) {associatedExecuteArguments=[requestId,digest]}
        property int privateTokenReviewCalls: 0
        property int privateTokenExecuteCalls: 0
        property string privateTokenExecuteDigest: ""
        function reviewOwnedPrivateTokenFee(requestId, buffer) { privateTokenReviewCalls++ }
        function executeOwnedPrivateToken(requestId, digest) { privateTokenExecuteCalls++;privateTokenExecuteDigest=digest }
        property var ownedPrivateTokenPrepareArguments: []
        function prepareOwnedPrivateTokenTransfer(recipient, units) {ownedPrivateTokenPrepareArguments=[recipient,units]}
        property var foreignTokenProposal: []
        property string linkPayer: ""
        property int tokenLinkLoads: 0
        function prepareForeignPrivateTokenTransfer(request, units) { foreignTokenProposal=[request,units] }
        function prepareTokenReceiveLink(payer) { linkPayer=payer }
        function loadTokenReceiveLink() { tokenLinkLoads++ }
        function verifyApprovalProgramSource(requestId, programId, zoneId) {
            programVerificationCalls++
            programVerificationArguments = [requestId, programId, zoneId]
        }

        property string connectionSnapshotJson: "{}"
        property bool connectionBusy: false
        property string connectionError: ""
        property string connectionResult: ""
        property int connectionActionCount: 0
        property var lastConnectionArguments: []
        function refreshConnections() {}
        function approveConnection(snapshot, requestId, accountId, accountKind) {
            connectionActionCount++
            lastConnectionArguments = ["approve", snapshot, requestId, accountId, accountKind]
        }
        function rejectConnection(snapshot, requestId) {
            connectionActionCount++
            lastConnectionArguments = ["reject", snapshot, requestId]
        }
        function disconnectApp(snapshot, moduleName, moduleInstance) {
            connectionActionCount++
            lastConnectionArguments = ["disconnect", snapshot, moduleName, moduleInstance]
        }

        property string accountId: "aaaaaaaaaaaaaaaa"
        property string accountKind: "public"
        property string receiveInitialKeyJson: ""
        property string receivePrivateKeysJson: ""
        property var privateKeysRequests: []
        function refreshReceivePrivateKeys(id) {
            privateKeysRequests = privateKeysRequests.concat([id])
        }
        property string accountReadinessJson: ""
        property string recipientReadinessJson: ""
        property string trackedAssetsJson: "[]"
        property bool trackedAssetsLoaded: true
        property string tokenDiscoveryJson: ""
        property string tokenTransferPreflightJson: ""
        property int tokenPreflightCalls: 0
        property int tokenTrackCalls: 0

        function trackDiscoveredToken() {
            tokenTrackCalls++
        }
        property string tokenPreflightRecipient: ""
        property string tokenPreflightAmount: ""

        function clearTokenTransferPreflight() {
            tokenTransferPreflightJson = ""
        }

        function preflightTokenTransfer(recipient, amount) {
            tokenPreflightCalls++
            tokenPreflightRecipient = recipient
            tokenPreflightAmount = amount
            tokenTransferPreflightJson = '{"state":"checking"}'
        }
        property int tokenTransferPrepareCalls: 0
        property int tokenTransferReviewCalls: 0
        property int tokenTransferExecuteCalls: 0
        property string tokenTransferReviewTip: ""
        property int holdingRequests: 0
        function prepareTokenInitialization() { holdingRequests++ }
        function prepareTokenTransfer() { tokenTransferPrepareCalls++ }
        property string associatedTokenRecipientJson: ""
        property var associatedResolveArguments: []
        property var associatedPrepareArguments: []
        function clearAssociatedTokenRecipient() { associatedTokenRecipientJson="" }
        function resolveAssociatedTokenRecipient(owner,kind) { associatedResolveArguments=[owner,kind] }
        function prepareAssociatedTokenCall(operation,sourceKind,destinationKind,owner,units) {
            associatedPrepareArguments=[operation,sourceKind,destinationKind,owner,units]
        }
        function prepareAssociatedPrivateTokenCall(recipient,units,route) {
            associatedPrepareArguments=[recipient,units,route]
        }
        function resumePendingTokenTransfer(id) { tokenTransferPrepareCalls++ }
        function reviewTokenTransferWithTip(tip) {
            tokenTransferReviewCalls++
            tokenTransferReviewTip = tip
        }
        function executeTokenTransfer(attempt) { tokenTransferExecuteCalls++ }
        function cancelPendingTokenTransfer(id) {}

        property int tokenExecuteCalls: 0
        function executeTokenInitialization(attempt) { tokenExecuteCalls += 1 }
        function reviewTokenInitialization() {}
        property string tokenReviewTip: ""
        function reviewTokenInitializationWithTip(tip) { tokenReviewTip = tip }
        function clearTokenDiscovery() {
            clearTokenTransferPreflight()
            tokenDiscoveryJson = ""
        }

        property var tokenDiscoveryArguments: []
        function discoverToken(accountId, definitionAddress) {
            tokenDiscoveryArguments = [accountId, definitionAddress]
            tokenDiscoveryJson = '{"state":"checking"}'
        }
        property var prepareCalls: []
        function prepareWalletSend(a, r, amount) { prepareCalls = prepareCalls.concat([[a, r, "", amount]]) }
        property var adoptCalls: []
        function adoptProviderTransfer(id, a, r, amount) { adoptCalls = adoptCalls.concat([[id, a, r, amount]]) }
        function prepareWalletSendWithInitialKey(a, r, k, amount) { prepareCalls = prepareCalls.concat([[a, r, k, amount]]) }
        property var recipientRequests: []
        function refreshRecipientReadiness(r) { recipientRequests = recipientRequests.concat([r]) }
        property int readinessRefreshes: 0
        function refreshAccountReadiness() { readinessRefreshes++ }
        property var initialKeyRequests: []
        function refreshReceiveInitialKey(id) {
            initialKeyRequests = initialKeyRequests.concat([id])
            receiveInitialKeyJson = JSON.stringify({accountId: id.toLowerCase(), state: "loading"})
        }
        property string balanceRaw: "0"
        property string walletError: ""
        property string walletFolderSelection: ""
        property bool walletFolderHasConfig: false
        property bool walletFolderHasStorage: false
        property string confirmedBackupPath: ""
        function confirmWalletBackup(path) { confirmedBackupPath = path }
        property int namedCreates: 0
        property bool namedCreatePasswordForwarded: false
        property int executes: 0
        // Wallet-owned execution (executeWalletSend), separate from the
        // provider approval path counted by executes.
        property bool walletExternalFirstCreditAvailable: false
        property bool walletExecutionAvailable: false
        property bool walletProviderTransferAvailable: false
        property bool walletShieldingAvailable: false
        property bool walletPrivateTransferAvailable: false
        property bool walletDeshieldingAvailable: false
        property bool walletForeignPrivateSendAvailable: false
        property bool walletForeignDeshieldingAvailable: false
        property var foreignPrepareCalls: []
        function prepareForeignPrivateSend(a, keys, amount) {
            foreignPrepareCalls = foreignPrepareCalls.concat([[a, keys, amount]])
        }
        property bool backgroundSyncInFlight: false
        property bool remoteActivityBusy: false
        property string remoteActivityJson: ""
        property string remoteActivityError: ""
        property string remoteActivitySyncStatus: ""
        property bool executionStatusPending: false
        property string privateInboxJson: ""
        property bool privateInboxBusy: false
        property bool privateInboxRefreshPending: false
        property string privateReceiptReviewJson: ""
        property string privateReceiptOutcomeJson: ""
        property bool privateReceiptBusy: false
        property var inboxReads: []
        property var receiptReviews: []
        property var receiptClaims: []
        property var receiptChecks: []
        function refreshPrivateInbox(id) { inboxReads = inboxReads.concat([id]) }
        function reviewPrivateReceipt(id,position,payer,buffer) { receiptReviews = receiptReviews.concat([[id,position,payer,buffer]]) }
        function claimPrivateReceipt(id,position,digest) { receiptClaims = receiptClaims.concat([[id,position,digest]]); privateReceiptBusy=true }
        function checkPrivateReceipt(id,position) { receiptChecks = receiptChecks.concat([[id,position]]) }
        function clearPrivateReceiptReview() { privateReceiptReviewJson = ""; privateReceiptOutcomeJson = "" }
        property bool foregroundActive: false
        function setForegroundActive(value) { foregroundActive = value }
        property string walletExecutionBlocker: "submission_disabled"
        property int executionAvailabilityRefreshes: 0
        property var queuedExecutionStatus: null

        function refreshExecutionAvailability() {
            executionAvailabilityRefreshes++
            if (queuedExecutionStatus !== null) {
                walletExecutionAvailable = queuedExecutionStatus.available
                walletShieldingAvailable =
                    queuedExecutionStatus.shielding === true
                walletExecutionBlocker = queuedExecutionStatus.blocker
                queuedExecutionStatus = null
            }
        }
        property bool sendExecuteBusy: false
        property string sendExecuteOutcome: ""
        property bool sendReviewBusy: false
        property string sendReviewError: ""
        property string sendFeeReviewJson: ""
        property int walletExecutes: 0
        property string lastExecuteAttempt: ""
        property string lastExecuteRequest: ""
        property int reviews: 0
        property string resumedRequest: ""
        property string sendReviewUnresolvedJson: ""
        property int reconciles: 0
        property string reconciledRequest: ""
        function reconcileWalletReview(id) { reconciles++; reconciledRequest = String(id) }
        function executeWalletSend(attempt, id) {
            walletExecutes++
            lastExecuteAttempt = attempt
            lastExecuteRequest = String(id)
            sendExecuteBusy = true
        }
        function reviewWalletSend(id) { reviews++; lastReviewTip = "0" }
        property string lastReviewTip: ""
        function reviewWalletSendWithBuffer(id, percent) { reviews++; lastReviewTip = "0" }
        function reviewWalletSendWithTip(id, tip) { reviews++; lastReviewTip = tip }
        property int maximumReviews: 0
        property string lastReviewMaximum: ""
        function reviewWalletSendWithMaximum(id, maximum) {
            reviews++; maximumReviews++; lastReviewMaximum = maximum; lastReviewTip = "0"
        }
        function resumePendingWalletSend(id) { resumedRequest = String(id) }
        function finishExecute(attempt, state, code) {
            sendExecuteBusy = false
            sendFeeReviewJson = ""
            if (state !== "refused")
                sendPreparedJson = ""
            sendExecuteOutcome = JSON.stringify({attempt: attempt, requestId: "42",
                state: state, code: code || "", reason: "", txHash: state === "submitted" ? "e".repeat(64) : ""})
        }
        property int sharedCreates: 0
        property bool sharedCreatePasswordForwarded: false
        property string sharedCreateSequencer: "unset"
        function createWallet(password, sequencer) {
            sharedCreates++
            sharedCreatePasswordForwarded = password === "test-shared-pass"
            sharedCreateSequencer = sequencer
        }
        function createNamedWallet(name, password, sequencer) {
            namedCreates++
            namedCreatePasswordForwarded = password === "test-create-pass"
        }
        function clearProviderReview() { approvalFeeReviewJson = "" }
        function executeTransaction(id, token) { executes++ }
        function executeKeycardTransaction(id, pin) { executes++ }
        property string lastRejectedProviderId: ""
        function rejectTransaction(id) { lastRejectedProviderId = id }
        property int recoveryClears: 0
        function clearRecoveryPhrase() { recoveryClears++; recoveryPhrase = "" }
        property bool walletExecutionUnsafe: false
        property int walletUnmatchedQuarantine: 0
        property string zoneBindingJson: ""
        property string zoneBindingResult: ""
        property string zoneBindingError: ""
        property bool zoneBindingBusy: false
        property string boundZone: ""
        property int zoneRefreshes: 0
        function refreshZoneBinding() { zoneRefreshes++ }
        function bindWalletZone(z) { boundZone = z; zoneBindingResult = "zone_bound" }
        property string walletTransactionsJson: "[]"
        property bool walletActivityLoaded: true
        property string privateSyncState: ""
        property string privateScanProgressJson: ""
        property bool privateScanInFlight: false
        property double privateLastSyncedMs: 0
        property string privateSyncFailureCode: ""
        property string explorerTransactionPrefix: ""
        property string walletTransactionsError: ""
        property bool walletPollBusy: false
        property int historyRefreshes: 0
        property string polledRequest: ""
        function refreshWalletTransactions() { historyRefreshes++ }
        function pollWalletTransaction(id) { polledRequest = String(id); walletPollBusy = true }
        property int privateCreates: 0
        property int publicCreates: 0
        property string selected: ""
        property int opens: 0
        property bool unlockPasswordForwarded: false
        property int restores: 0
        property bool restoreForwarded: false
        property bool syncIncomplete: false
        function restoreNamedWallet(name, phrase, password, sequencer) {
            restores++
            restoreForwarded = name === "restoretest"
                && phrase === "test seed words only"
                && password === "test-restore-pass"
                && sequencer === ""
            walletBusy = true
        }
        property int walletRefreshes: 0
        function refreshWallet() { walletRefreshes++ }
        function refreshAssets() { refreshWallet() }
        function refreshKeycard() {}
        function refreshApprovals() {}
        property int draftCancellationCalls: 0
        function cancelPendingWalletTransaction(id) { draftCancellationCalls++ }
        property int pendingDraftRefreshes: 0
        function refreshPendingWalletTransactions() { pendingDraftRefreshes++ }
        function createPrivateAccount() { privateCreates++ }
        function createPublicAccount() { publicCreates++ }
        function renameAccount(id, name) {}
        function selectAccount(id) { selected = id; accountId = id }
        // Replica behaviour: the call returns at once; walletState,
        // walletError and then walletOpenOutcome arrive later, when the test
        // calls finishOpen().
        property string walletOpenOutcome: ""
        property int openAttempts: 0
        property var pendingOpens: []
        function openWalletAttempt(attemptId, config, storage, password) {
            openAttempts++
            unlockPasswordForwarded = password === "test-unlock-phrase"
            var list = pendingOpens.slice()
            list.push({attempt: attemptId, config: config, storage: storage,
                       password: password})
            pendingOpens = list
        }
        function finishOpen(ok, code) {
            var list = pendingOpens.slice()
            var attempt = list.shift()
            pendingOpens = list
            if (ok) {
                walletError = ""
                walletState = "open"
                configPath = attempt.config
                storagePath = attempt.storage
            } else {
                walletError = "open: " + code
            }
            walletOpenOutcome = JSON.stringify({attempt: attempt.attempt, ok: ok,
                                                code: ok ? "" : code})
        }
        function openWallet(config, storage, password) {
            walletError = ""
            opens++
            if (password === "test-wrong-phrase") {
                walletError = "open: wallet_open_failed"
                return
            }
            unlockPasswordForwarded =
                password === "test-unlock-phrase"
            walletState = "open"
            configPath = config
            storagePath = storage
        }
    }
    Wallet.FieldWalletView { id: view; anchors.fill: parent }
    // Reads back what the view put on the clipboard.
    TextEdit { id: pasteTarget; visible: false }
    TestCase {
        name: "AccountControls"
        when: windowShown

        function initTestCase() {
            tryCompare(view, "startupComplete", true, 10000)
        }

        function test_startupRevealCompletesWithoutReplay() {
            compare(view.startupStarted, true)
            compare(view.startupComplete, true)
            compare(view.startupBackgroundOpacity, 1)
            compare(view.startupContentOpacity, 1)

            view.returnToWalletSetup()
            view.beginStartupReveal()

            compare(view.startupComplete, true)
            compare(view.startupBackgroundOpacity, 1)
            compare(view.startupContentOpacity, 1)

            view.walletHomeVisible = false
        }

        function init() {
            fakeBackend.connectionSnapshotJson = "{}"
            fakeBackend.connectionBusy = false
            fakeBackend.connectionError = ""
            fakeBackend.connectionResult = ""
            fakeBackend.connectionActionCount = 0
            fakeBackend.lastConnectionArguments = []
            view.privacyMode = false
            fakeBackend.accountBusy = false
            fakeBackend.assetsRefreshInFlight = false
            fakeBackend.assetsRefreshError = ""
            fakeBackend.accountsLoaded = true
            fakeBackend.accountsJson = '[{"accountId":"aaaaaaaaaaaaaaaa","accountKind":"public"}]'
            fakeBackend.accountId = "aaaaaaaaaaaaaaaa"
            fakeBackend.privateCreates = 0
            fakeBackend.publicCreates = 0
            fakeBackend.opens = 0
            fakeBackend.unlockPasswordForwarded = false
            view.operationPending = false
            fakeBackend.walletExecutionUnsafe = false
            fakeBackend.walletUnmatchedQuarantine = 0
            fakeBackend.recoveryPhrase = ""
            fakeBackend.confirmedBackupPath = ""
            fakeBackend.zoneBindingJson = ""
            fakeBackend.zoneBindingResult = ""
            fakeBackend.boundZone = ""
            fakeBackend.walletTransactionsJson = "[]"
            fakeBackend.walletTransactionsError = ""
            fakeBackend.walletPollBusy = false
            fakeBackend.polledRequest = ""
            fakeBackend.syncIncomplete = false
            fakeBackend.walletError = ""
            fakeBackend.walletState = "open"
            fakeBackend.savedWalletsJson = "[]"
            fakeBackend.walletDiscoveryState = "ready"
            fakeBackend.sharedWalletState = "absent"
            fakeBackend.preferredWalletKey = ""
            fakeBackend.configPath = "/test/config.json"
            view.existingWalletOptionsVisible = false
            view.createKind = ""
            view.advancedCreateOptions = false
            view.showCreateAnother = false
            view.importMode = ""
            view.walletHomeVisible = false
            view.walletHomeNotice = ""
            view.keycardActionsEnabled = false
            fakeBackend.pendingOpens = []
            fakeBackend.openAttempts = 0
            fakeBackend.walletExternalFirstCreditAvailable = false
            fakeBackend.walletExecutionAvailable = false
            fakeBackend.walletProviderTransferAvailable = false
            fakeBackend.walletShieldingAvailable = false
            fakeBackend.walletPrivateTransferAvailable = false
            fakeBackend.walletDeshieldingAvailable = false
            fakeBackend.walletForeignPrivateSendAvailable = false
            fakeBackend.walletForeignDeshieldingAvailable = false
            fakeBackend.foreignPrepareCalls = []
            fakeBackend.sendRecipientKeysError = ""
            fakeBackend.executionAvailabilityRefreshes = 0
            fakeBackend.queuedExecutionStatus = null
            fakeBackend.walletExecutionBlocker = "submission_disabled"
            fakeBackend.sendExecuteBusy = false
            fakeBackend.sendExecuteOutcome = ""
            fakeBackend.sendReviewBusy = false
            fakeBackend.sendReviewError = ""
            fakeBackend.sendError = ""
            fakeBackend.sendFeeReviewJson = ""
            fakeBackend.sendPreparedJson = ""
            fakeBackend.sendPendingTransactionsJson = "[]"
            fakeBackend.walletExecutes = 0
            fakeBackend.reviews = 0
            fakeBackend.maximumReviews = 0
            fakeBackend.lastReviewMaximum = ""
            fakeBackend.resumedRequest = ""
            fakeBackend.sendReviewUnresolvedJson = ""
            fakeBackend.reconciles = 0
            fakeBackend.reconciledRequest = ""
            fakeBackend.executes = 0
            fakeBackend.accountKind = "public"
            fakeBackend.receiveInitialKeyJson = ""
            fakeBackend.initialKeyRequests = []
            fakeBackend.privateKeysRequests = []
            fakeBackend.receivePrivateKeysJson = ""
            fakeBackend.privateInboxJson = ""
            fakeBackend.privateInboxBusy = false
            fakeBackend.privateInboxRefreshPending = false
            fakeBackend.privateReceiptReviewJson = ""
            fakeBackend.privateReceiptOutcomeJson = ""
            fakeBackend.privateReceiptBusy = false
            fakeBackend.inboxReads = []
            fakeBackend.receiptReviews = []
            fakeBackend.receiptClaims = []
            fakeBackend.receiptChecks = []
            fakeBackend.accountReadinessJson = ""
            fakeBackend.recipientReadinessJson = ""
            fakeBackend.prepareCalls = []
            fakeBackend.recipientRequests = []
            fakeBackend.storagePath = "/test/storage.json"
            // Each test starts after the settled dashboard entrance, just as
            // a user must wait for the account switch animation to finish.
            fakeBackend.walletActivityLoaded = true
            fakeBackend.trackedAssetsLoaded = true
            tryCompare(findChild(view,"dashboardEntryOverlay"),"visible",false,9000)
        }


        function openConnectionTestPanel() {
            compare(view.walletState, "open")

            var accounts = JSON.parse(fakeBackend.accountsJson)
            verify(accounts.length > 0)

            var account = accounts[0]

            fakeBackend.connectionSnapshotJson = JSON.stringify({
                ok: true,
                walletScope: fakeBackend.storagePath,
                zoneId: "a".repeat(64),
                generation: "1",
                sessionId: "c".repeat(32),
                requests: [{
                    requestId: "b".repeat(32),
                    moduleName: "ExampleApp",
                    moduleInstance: "instance:1",
                    capabilities: [
                        "account.identity.read",
                        "account.balance.read"
                    ]
                }],
                apps: [{
                    moduleName: "ExistingApp",
                    moduleInstance: "instance|2",
                    grants: [{
                        accountId: account.accountId,
                        accountKind: account.accountKind,
                        capabilities: ["account.balance.read"]
                    }]
                }]
            })

            var panel = findChild(view, "connectedAppsPanel")
            verify(panel !== null)
            panel.openPanel()
            tryCompare(panel, "visible", true)

            return panel
        }

        function test_scopedAssetsRefreshDoesNotShowAccountLoading() {
            fakeBackend.walletState = "open"
            fakeBackend.accountKind = "public"
            fakeBackend.assetsRefreshInFlight = true
            fakeBackend.accountBusy = true
            wait(0)
            verify(!findChild(view,"operationOverlay").visible)
            verify(findChild(view,"refreshTrackedAssetsButton").refreshing)
            verify(findChild(view,"assetsRefreshStatus").visible)
            verify(!findChild(view,"accountRecoveryPanel").visible)
            fakeBackend.accountBusy = false
            fakeBackend.assetsRefreshInFlight = false
            fakeBackend.assetsRefreshError = "Refresh failed · last known balances may be out of date. Retry Refresh."
            verify(findChild(view,"assetsRefreshStatus").visible)
            verify(findChild(view,"assetsRefreshStatus").text.indexOf("last known")>=0)
            verify(!findChild(view,"refreshTrackedAssetsButton").refreshing)
            fakeBackend.assetsRefreshError = ""
            fakeBackend.accountKind = "private"
            fakeBackend.assetsRefreshInFlight = true
            fakeBackend.accountBusy = true
            fakeBackend.privateSyncState = "syncing"
            verify(!findChild(view,"operationOverlay").visible)
            verify(findChild(view,"refreshTrackedAssetsButton").refreshing)
            fakeBackend.assetsRefreshInFlight = false
            fakeBackend.privateSyncState = "synced"
            fakeBackend.accountBusy = false
        }

        function test_connectionReviewShowsEligibleAccountCardsWithoutPrivateAddress() {
            var original = fakeBackend.accountsJson
            var pub = "aa".repeat(32), pub2 = "bb".repeat(32), priv = "cc".repeat(32)
            fakeBackend.accountsJson = JSON.stringify([
                {accountId: pub, accountKind: "public", name: "Public account 1"},
                {accountId: pub2, accountKind: "public", name: "Public account 2"},
                {accountId: priv, accountKind: "private", name: "Private account"}])
            var panel = openConnectionTestPanel()
            try {
                panel.reviewRequest(panel.requests[0])
                var rows = findChild(panel, "connectionEligibleAccounts")
                tryCompare(rows, "count", 2)
                var one = rows.itemAt(0), two = rows.itemAt(1)
                verify(one.enabled && two.enabled && !one.chosen && !two.chosen)
                compare(panel.selectedAccount, "")
                verify(one.text.indexOf("Public account 1") >= 0)
                verify(two.text.indexOf("Public account 2") >= 0)
                verify(one.text.indexOf(priv) < 0 && two.text.indexOf(priv) < 0)
                verify(findChild(one, "ownedRecipientCard").border.width > 0)
                two.forceActiveFocus()
                keyClick(Qt.Key_Space)
                tryVerify(function() { return two.chosen && !one.chosen })
                compare(panel.selectedAccount, pub2)
                compare(fakeBackend.connectionActionCount, 0)
                verify(!findChild(panel, "connectionChoiceAddress").visible)
                findChild(panel, "connectionAdvancedToggle").clicked()
                compare(findChild(panel, "connectionChoiceAddress").text, view.base58FromAccountHex(pub2))
            } finally {
                panel.closePanel()
                fakeBackend.accountsJson = original
            }
        }

        function test_pendingConnectionReviewIsPrimaryRightAlignedAndStillExplicit() {
            var originalWidth=fixture.width
            fixture.width=480
            var panel=openConnectionTestPanel()
            try {
                var row=findChild(panel,"pendingConnectionRequestRow")
                var identity=findChild(row,"pendingConnectionRequestIdentity")
                var review=findChild(row,"reviewConnectionRequestButton")
                var refresh=findChild(panel,"refreshConnectionsButton")
                var advanced=findChild(panel,"connectionAdvancedToggle")
                tryVerify(function(){return row.width>0 && review.width>0
                    && Math.abs(review.x+review.width-row.width)<2 && identity.x+identity.width<=review.x})
                compare(review.visualRole,"primary")
                compare(review.background.color,Qt.color("#52D2F1"))
                compare(review.contentItem.color,Qt.color("#060B15"))
                verify(refresh.background.color!==review.background.color && advanced.visualRole==="secondary")
                fakeBackend.connectionBusy=true
                tryVerify(function(){return !review.enabled})
                compare(review.background.color,Qt.color("#172C43"))
                verify(!refresh.enabled)
                fakeBackend.connectionBusy=false
                tryVerify(function(){return review.enabled})
                review.forceActiveFocus()
                keyClick(Qt.Key_Space)
                tryCompare(panel,"reviewAction","request")
                compare(fakeBackend.connectionActionCount,0)
                verify(!findChild(panel,"approveConnectionButton").enabled)
            } finally {
                panel.closePanel()
                fakeBackend.connectionBusy=false
                fixture.width=originalWidth
            }
        }

        function test_connectionCompactViewportKeepsFooterAndScrollsFinalCard() {
            var originalWidth = fixture.width, originalHeight = fixture.height
            var originalAccounts = fakeBackend.accountsJson
            var inventory = []
            for (var i = 1; i <= 8; ++i)
                inventory.push({accountId: String(i).repeat(64), accountKind: "public", name: "Public account " + i})
            fakeBackend.accountsJson = JSON.stringify(inventory)
            fixture.width = 480
            fixture.height = 400
            var panel = openConnectionTestPanel()
            try {
                var dialog = findChild(panel, "connectionDialog")
                var scroll = findChild(panel, "connectionScroll")
                var bar = findChild(panel, "connectionScrollBar")
                var body = scroll.contentItem
                var snapshot = JSON.parse(fakeBackend.connectionSnapshotJson)
                snapshot.apps[0].grants = inventory.slice(0, 6).map(function(account) {
                    return {accountId: account.accountId, accountKind: account.accountKind,
                        capabilities: ["account.identity.read", "account.balance.read"]}
                })
                fakeBackend.connectionSnapshotJson = JSON.stringify(snapshot)
                tryVerify(function() { return scroll.contentHeight > scroll.availableHeight && bar.visible })
                body.contentY = body.contentHeight - body.height
                var disconnect = findChild(panel, "reviewDisconnectButton")
                tryVerify(function() {
                    var p = disconnect.mapToItem(scroll, 0, 0)
                    return p.y >= 0 && p.y + disconnect.height <= scroll.height + 1
                })
                mouseClick(disconnect)
                tryCompare(panel, "reviewAction", "disconnect")
                var footer = findChild(panel, "connectionFooter")
                var confirm = findChild(panel, "confirmDisconnectButton")
                function fits(button) {
                    var p = button.mapToItem(dialog, 0, 0)
                    return button.visible && p.x >= 0 && p.y >= 0 && p.x + button.width <= dialog.width + 1
                        && p.y + button.height <= dialog.height + 1
                }
                tryVerify(function() { return fits(confirm) && fits(findChild(panel, "cancelDisconnectButton")) })
                mouseClick(findChild(panel, "cancelDisconnectButton"))
                tryCompare(panel, "reviewAction", "")
                panel.reviewRequest(panel.requests[0])
                tryVerify(function() { return scroll.contentHeight > scroll.availableHeight })
                var approve = findChild(panel, "approveConnectionButton")
                verify(!approve.enabled)
                var y = footer.mapToItem(dialog, 0, 0).y
                body.contentY = body.contentHeight - body.height
                tryVerify(function() { return fits(approve) && fits(findChild(panel, "rejectConnectionButton")) && fits(findChild(panel, "connectionBackButton")) })
                compare(footer.mapToItem(dialog, 0, 0).y, y)
                findChild(panel, "connectionAdvancedToggle").clicked()
                tryVerify(function() { return fits(approve) && fits(findChild(panel, "rejectConnectionButton")) })
                verify(!approve.enabled)
                compare(fakeBackend.connectionActionCount, 0)
                mouseClick(findChild(panel, "connectionBackButton"))
                tryCompare(panel, "reviewAction", "")
            } finally {
                panel.closePanel()
                fixture.width = originalWidth
                fixture.height = originalHeight
                fakeBackend.accountsJson = originalAccounts
            }
        }

        function test_connectionRequiresExplicitAccountSelection() {
            var panel = openConnectionTestPanel()
            panel.reviewRequest(panel.requests[0])

            compare(panel.selectedAccount, "")
            compare(fakeBackend.connectionActionCount, 0)

            var approve = findChild(panel, "approveConnectionButton")
            verify(approve !== null)
            verify(!approve.enabled)
            compare(approve.visualRole, "secondary")
            compare(approve.background.color, Qt.color("#172C43"))

            var select = findChild(panel, "chooseConnectionAccountButton")
            verify(select !== null)
            verify(select.enabled)

            select.clicked()

            verify(panel.selectedAccount !== "")
            verify(!findChild(panel, "connectionChoiceAddress").visible)
            findChild(panel, "connectionAdvancedToggle").clicked()
            compare(findChild(panel, "connectionChoiceAddress").text,
                view.transactionDisplayAddress(panel.selectedAccount))
            tryCompare(approve, "enabled", true)
            compare(approve.visualRole, "primary")
            compare(approve.background.color, Qt.color("#52D2F1"))
            compare(approve.contentItem.color, Qt.color("#060B15"))
            verify(findChild(panel, "rejectConnectionButton").background.color !== approve.background.color)

            var reviewed = panel.reviewedSnapshot
            var requestId = panel.requestId
            var accountId = panel.selectedAccount
            var accountKind = panel.selectedKind

            approve.clicked()

            compare(fakeBackend.connectionActionCount, 1)
            compare(fakeBackend.lastConnectionArguments[0], "approve")
            compare(fakeBackend.lastConnectionArguments[1], reviewed)
            compare(fakeBackend.lastConnectionArguments[2], requestId)
            compare(fakeBackend.lastConnectionArguments[3], accountId)
            compare(fakeBackend.lastConnectionArguments[4], accountKind)
            compare(panel.reviewedSnapshot, "")
        }

        // Least privilege: an app that asks for identity and balance is shown
        // exactly those two scopes, never program proposals or transfers, and
        // only public accounts can be chosen.
        function test_connectionPublisherClaimCannotVerifyCaller() {
            var panel = openConnectionTestPanel()
            var forged = JSON.parse(fakeBackend.connectionSnapshotJson)
            forged.requests[0].author = "lns:terricola"
            forged.requests[0].publisher = "terricola"
            forged.requests[0].publisherVerified = true
            forged.requests[0].publisherStatus = "verified"
            forged.requests[0].moduleName = "Copycat\nVerified publisher\u202e"
            fakeBackend.connectionSnapshotJson = JSON.stringify(forged)
            tryVerify(function() { return panel.requests[0].moduleName === forged.requests[0].moduleName })
            panel.reviewRequest(panel.requests[0])
            var status = findChild(panel, "connectionAppPublisherStatus")
            tryCompare(status, "visible", true)
            compare(status.textFormat, Text.PlainText)
            compare(status.text, "Publisher verification: unavailable")
            findChild(panel, "connectionAdvancedToggle").clicked()
            compare(status.text, "Publisher verification: unavailable\nThe installed app has not been verified against an LNS publisher.")
            compare(view.safeAppIdentity(forged.requests[0].moduleName),
                "Copycat\\u000aVerified publisher\\u202e")
            compare(fakeBackend.connectionActionCount, 0)
            verify(!findChild(panel, "approveConnectionButton").enabled)
        }

        function test_connectionReviewShowsOnlyTheRequestedScopes() {
            var panel = openConnectionTestPanel()
            panel.reviewRequest(panel.requests[0])
            var list = findChild(panel, "connectionRequestedPermissions")
            verify(list !== null)
            tryCompare(list, "count", 2)
            compare(list.itemAt(0).text, "Read this account's address")
            compare(list.itemAt(1).text, "Read this account's balance")
            for (var i = 0; i < list.count; ++i) {
                verify(list.itemAt(i).text.indexOf("Propose") < 0)
            }
            var identityOnly = JSON.parse(fakeBackend.connectionSnapshotJson)
            identityOnly.requests[0].capabilities = ["account.identity.read"]
            identityOnly.generation = "2"
            fakeBackend.connectionSnapshotJson = JSON.stringify(identityOnly)
            tryVerify(function() { return panel.requests.length === 1 && panel.requests[0].capabilities.length === 1 })
            panel.reviewRequest(panel.requests[0])
            tryCompare(list, "count", 1)
            compare(list.itemAt(0).text, "Read this account's address")
            compare(fakeBackend.connectionActionCount, 0)
        }

        function test_connectionProgramPermissionDescribesReviewedProposal() {
            var panel = openConnectionTestPanel()
            var snapshot = JSON.parse(fakeBackend.connectionSnapshotJson)
            snapshot.requests[0].capabilities = ["public_program.propose"]
            snapshot.apps[0].grants[0].capabilities = ["public_program.propose"]
            fakeBackend.connectionSnapshotJson = JSON.stringify(snapshot)
            var expected = "Propose public program calls for you to review and approve"
            try {
                tryVerify(function() {
                    var label = findChild(panel, "connectionGrantPermission")
                    return label && label.visible && label.text === expected
                })
                compare(panel.capabilityLabel("program.public.propose"), expected)
                panel.reviewRequest(panel.requests[0])
                var list = findChild(panel, "connectionRequestedPermissions")
                tryCompare(list, "count", 1)
                tryCompare(list.itemAt(0), "text", expected)
                verify(!findChild(panel, "approveConnectionButton").enabled)
                compare(fakeBackend.connectionActionCount, 0)
            } finally {
                panel.closePanel()
            }
        }

        function test_connectionDisconnectDestructiveInteractiveStates() {
            var panel = openConnectionTestPanel()
            var normal = Qt.color("#1AF281A0")
            var pink = Qt.color("#F281A0")
            function checkInteractions(button) {
                tryVerify(function() { return button.visible && button.enabled })
                mouseMove(view, 5, 5, 50)
                tryVerify(function() { return !button.hoverActive })
                compare(button.visualRole, "dangerSecondary")
                compare(button.background.color, normal)
                compare(button.contentItem.color, pink)
                var p = button.mapToItem(view, button.width / 2, button.height / 2)
                mouseMove(view, p.x, p.y, 50)
                tryVerify(function() { return button.hoverActive && button.background.color !== normal })
                compare(button.background.color, Qt.color("#66F281A0"))
                button.forceActiveFocus()
                tryVerify(function() { return button.activeFocus && button.background.border.width === 2 })
                mousePress(button, button.width / 2, button.height / 2)
                verify(button.down)
                tryCompare(button.background, "color", Qt.color("#172C43"))
                mouseRelease(button, button.width / 2, button.height / 2)
            }
            try {
                checkInteractions(findChild(panel, "reviewDisconnectButton"))
                tryCompare(panel, "reviewAction", "disconnect")
                compare(fakeBackend.connectionActionCount, 0)
                var cancel = findChild(panel, "cancelDisconnectButton")
                verify(cancel.contentItem.color !== pink)
                checkInteractions(findChild(panel, "confirmDisconnectButton"))
                compare(fakeBackend.connectionActionCount, 1)
                compare(fakeBackend.lastConnectionArguments[0], "disconnect")
            } finally {
                panel.closePanel()
            }
        }

        function test_connectionDisconnectRequiresConfirmation() {
            var panel = openConnectionTestPanel()
            compare(findChild(panel, "reviewDisconnectButton").text, "Disconnect application")
            compare(findChild(panel, "connectionGrantAccount").text,
                    panel.grantAccountLabel(panel.apps[0].grants[0]))
            compare(findChild(panel, "connectionGrantAddress").text,
                    view.base58FromAccountHex(panel.apps[0].grants[0].accountId)
                        ? view.shortAccount(view.base58FromAccountHex(panel.apps[0].grants[0].accountId))
                        : "Address unavailable")

            panel.reviewDisconnect(panel.apps[0])
            compare(fakeBackend.connectionActionCount, 0)

            var cancel = findChild(panel, "cancelDisconnectButton")
            verify(cancel !== null)
            cancel.clicked()

            compare(fakeBackend.connectionActionCount, 0)
            compare(panel.reviewAction, "")

            panel.reviewDisconnect(panel.apps[0])

            var reviewed = panel.reviewedSnapshot
            var confirm = findChild(panel, "confirmDisconnectButton")

            verify(confirm !== null)
            tryCompare(confirm, "enabled", true)

            confirm.clicked()

            compare(fakeBackend.connectionActionCount, 1)
            compare(fakeBackend.lastConnectionArguments[0], "disconnect")
            compare(fakeBackend.lastConnectionArguments[1], reviewed)
            compare(fakeBackend.lastConnectionArguments[2], "ExistingApp")
            compare(fakeBackend.lastConnectionArguments[3], "instance|2")
        }

        // Background polls that find the same inventory (the backend keeps the
        // same snapshot text) leave the request review and the chosen account
        // in place; a changed snapshot (scopes) still clears it.
        function test_connectionUnchangedPollsKeepRequestReviewAndAccount() {
            var panel = openConnectionTestPanel()
            panel.reviewRequest(panel.requests[0])
            findChild(panel, "chooseConnectionAccountButton").clicked()
            var account = panel.selectedAccount
            verify(account !== "")
            var reviewed = panel.reviewedSnapshot
            var approve = findChild(panel, "approveConnectionButton")
            tryCompare(approve, "enabled", true)
            for (var poll = 0; poll < 2; ++poll) {
                fakeBackend.connectionBusy = true
                compare(approve.enabled, false)
                compare(approve.visualRole, "secondary")
                compare(approve.background.color, Qt.color("#172C43"))
                fakeBackend.connectionSnapshotJson = reviewed   // same text: no change
                fakeBackend.connectionBusy = false
                wait(20)
                compare(panel.reviewAction, "request")
                compare(panel.reviewedSnapshot, reviewed)
                compare(panel.selectedAccount, account)
                tryCompare(approve, "enabled", true)
            }
            var changed = JSON.parse(reviewed)
            changed.requests[0].capabilities = ["account.identity.read"]
            changed.generation = "2"
            fakeBackend.connectionSnapshotJson = JSON.stringify(changed)
            tryCompare(panel, "reviewedSnapshot", "")
            compare(panel.selectedAccount, "")
            verify(!approve.enabled)
            compare(fakeBackend.connectionActionCount, 0)
        }

        function test_connectionChangedInventoryClearsReview() {
            var panel = openConnectionTestPanel()

            panel.reviewDisconnect(panel.apps[0])
            verify(panel.reviewedSnapshot !== "")

            var changed = JSON.parse(fakeBackend.connectionSnapshotJson)
            changed.sessionId = "d".repeat(32)
            fakeBackend.connectionSnapshotJson = JSON.stringify(changed)

            tryCompare(panel, "reviewedSnapshot", "")
            compare(panel.reviewAction, "")
            compare(fakeBackend.connectionActionCount, 0)

            verify(!findChild(panel, "confirmDisconnectButton").enabled)
        }

        function test_connectionTransientRefusalKeepsReview() {
            var panel = openConnectionTestPanel()
            panel.reviewDisconnect(panel.apps[0])

            var reviewed = panel.reviewedSnapshot
            var confirm = findChild(panel, "confirmDisconnectButton")
            tryCompare(confirm, "enabled", true)

            // A background poll runs, then reports a transient refusal; the
            // backend keeps the reviewed inventory unchanged.
            fakeBackend.connectionBusy = true
            compare(confirm.enabled, false)
            fakeBackend.connectionError = "operation_in_progress"
            fakeBackend.connectionBusy = false

            compare(panel.reviewAction, "disconnect")
            compare(panel.reviewedSnapshot, reviewed)
            tryCompare(confirm, "enabled", true)

            confirm.clicked()
            compare(fakeBackend.connectionActionCount, 1)
            compare(fakeBackend.lastConnectionArguments[1], reviewed)
        }

        function test_connectionUnknownOutcomeIsExplained() {
            var panel = openConnectionTestPanel()
            var text = findChild(panel, "connectionOutcomeText")
            verify(text !== null)
            verify(!text.visible)

            fakeBackend.connectionResult = JSON.stringify({
                action: "disconnect",
                target: "ExistingApp\u202e",
                instance: "instance|2",
                state: "unknown",
                code: "connection_outcome_unknown"
            })

            tryCompare(text, "visible", true)
            verify(text.text.indexOf("disconnect of ExistingApp\\u202e") !== -1)
            verify(text.text.indexOf("will not be retried") !== -1)
            compare(fakeBackend.connectionActionCount, 0)
        }

        function test_connectionDeferredProposalCleanupIsExplained() {
            var panel = openConnectionTestPanel()
            var text = findChild(panel, "connectionOutcomeText")
            verify(text !== null)

            fakeBackend.connectionResult = JSON.stringify({
                action: "disconnect",
                target: "ExistingApp",
                state: "applied",
                cleanupPending: true
            })

            tryCompare(text, "visible", true)
            verify(text.text.indexOf("Access revoked") !== -1)
            verify(text.text.indexOf("transaction journal could not be written") !== -1)
            verify(text.text.indexOf("may not have been cleared") !== -1)
            verify(text.text.indexOf("before transaction access can be granted again") !== -1)
        }

        function test_connectionRejectedProposalCountIsShown() {
            var panel = openConnectionTestPanel()
            var text = findChild(panel, "connectionOutcomeText")

            fakeBackend.connectionResult = JSON.stringify({
                action: "approve", target: "b".repeat(32), state: "applied",
                cleanupPending: false, rejectedProposals: 2
            })
            tryCompare(text, "visible", true)
            verify(text.text.indexOf("2 older pending proposals from this app were rejected") !== -1)

            fakeBackend.connectionResult = JSON.stringify({
                action: "disconnect", target: "ExistingApp", state: "applied",
                cleanupPending: false, rejectedProposals: 1
            })
            tryVerify(function() {
                return text.text.indexOf("1 older pending proposal from this app was rejected") !== -1
            })

            fakeBackend.connectionResult = JSON.stringify({
                action: "disconnect", target: "ExistingApp", state: "applied",
                cleanupPending: false, rejectedProposals: null
            })
            tryCompare(text, "text", "Action confirmed by wallet.")
        }

        function test_connectionPersistenceRefusalsAreExplained() {
            var panel = openConnectionTestPanel()
            var error = findChild(panel, "connectionErrorText")
            verify(error !== null)

            fakeBackend.connectionError = "transaction_rejection_not_saved"
            tryCompare(error, "visible", true)
            verify(error.text.indexOf("Nothing changed") !== -1)
            verify(error.text.indexOf("transaction journal cannot be written") !== -1)

            fakeBackend.connectionError = "permission_revocation_not_saved"
            tryVerify(function() { return error.text.indexOf("blocked until Field restarts") !== -1 })

            fakeBackend.connectionError = "wallet_context_changed"
            tryCompare(error, "text", "wallet_context_changed")
            compare(fakeBackend.connectionActionCount, 0)
        }

        function test_connectionWalletChangeClearsReview() {
            var panel = openConnectionTestPanel()
            panel.reviewRequest(panel.requests[0])

            var previous = fakeBackend.storagePath
            fakeBackend.storagePath = previous + ".other"

            tryCompare(panel, "opened", false)
            compare(panel.reviewedSnapshot, "")
            compare(panel.selectedAccount, "")
            compare(fakeBackend.connectionActionCount, 0)

            fakeBackend.storagePath = previous
        }


        function test_connectionPrivacyModeClosesReview() {
            var panel = openConnectionTestPanel()
            panel.reviewRequest(panel.requests[0])

            try {
                view.privacyMode = true

                tryCompare(panel, "opened", false)
                compare(panel.reviewedSnapshot, "")
                compare(fakeBackend.connectionActionCount, 0)
            } finally {
                view.privacyMode = false
            }
        }

        function cleanup() {
            findChild(view, "upstreamHelpPopup").close()
            findChild(view, "connectedAppsPanel").closePanel()
            fakeBackend.connectionSnapshotJson = "{}"
            fakeBackend.connectionActionCount = 0
            fakeBackend.lastConnectionArguments = []
            findChild(view, "walletMenu").close()
            findChild(view, "accountMenu").close()
            findChild(view, "accountManager").close()
            findChild(view, "zoneBindDialog").close()
            findChild(view, "pendingBackupDialog").close()
            findChild(view, "restoreRecoveryDialog").close()
            findChild(view, "unlockWalletDialog").close()
            findChild(view, "receiveDialog").close()
            findChild(view, "emptyRequestsDialog").close()
            findChild(view, "emptyDraftsDialog").close()
            var send = findChild(view, "sendDialog")
            fakeBackend.sendExecuteBusy = false
            fakeBackend.sendExecuteOutcome = ""
            send.executeAttempt = ""
            send.close()
        }
        function test_privateActionAvailableWithExistingPublicAccount() {
            var button = findChild(view, "accountSelector")
            verify(button.visible)
            verify(button.enabled)
            mouseClick(button)
            var menu = findChild(view, "accountMenu")
            tryCompare(menu, "opened", true)
            var action = findChild(view, "createPrivateAccountAction")
            verify(action.visible)
            mouseClick(action)
            tryCompare(fakeBackend, "privateCreates", 1)
        }
        function test_accountMenuListsPublicAndPrivateAccounts() {
            fakeBackend.accountsJson = '[{"accountId":"aaaaaaaaaaaaaaaa","accountKind":"public"},{"accountId":"bbbbbbbbbbbbbbbb","accountKind":"private"}]'
            var button = findChild(view, "accountSelector")
            mouseClick(button)
            var menu = findChild(view, "accountMenu")
            tryCompare(menu, "opened", true)
            compare(menu.count, 8) // Two accounts, two separators, two creation actions, management, refresh.
            compare(menu.itemAt(0).checked, true)
            verify(menu.itemAt(1).text.indexOf("Private") >= 0)
            // Account entries are inserted by an Instantiator; wait until the
            // menu has laid them out before clicking one.
            tryVerify(function() { return menu.itemAt(1).y >= menu.itemAt(0).y + menu.itemAt(0).height })
            mouseClick(menu.itemAt(1))
            tryCompare(fakeBackend, "selected", "bbbbbbbbbbbbbbbb")
        }
        function test_failedInventoryHasVisibleRecoveryAction() {
            fakeBackend.accountsLoaded = false
            fakeBackend.accountsJson = "[]"
            fakeBackend.accountId = ""
            fakeBackend.walletError = "accounts: unavailable"
            var recovery = findChild(view, "accountRecoveryPanel")
            verify(recovery.visible)
            verify(!findChild(view, "walletScroll").visible)
            var previous = fakeBackend.walletRefreshes
            mouseClick(findChild(view, "retryAccountInventoryButton"))
            compare(fakeBackend.walletRefreshes, previous + 1)
            fakeBackend.accountsLoaded = true
            fakeBackend.accountsJson = '[{"accountId":"aaaaaaaaaaaaaaaa","accountKind":"public"}]'
            verify(recovery.visible)
            fakeBackend.accountId = "aaaaaaaaaaaaaaaa"
            verify(!recovery.visible)
            verify(findChild(view, "walletScroll").visible)
        }
        function test_failedInventoryDoesNotShowFirstAccountPrompt() {
            fakeBackend.accountsLoaded = false
            fakeBackend.accountsJson = "[]"
            fakeBackend.accountId = ""
            verify(!findChild(view, "emptyWalletAccountPrompt").visible)
            verify(!findChild(view, "createPublicAccountAction").enabled)
            fakeBackend.accountsLoaded = true
            verify(findChild(view, "emptyWalletAccountPrompt").visible)
        }
        function test_managerShowsAllAccountsAndPrivacyClosesIt() {
            fakeBackend.accountsJson = '[{"accountId":"aaaaaaaaaaaaaaaa","accountKind":"public","name":"Everyday"},{"accountId":"bbbbbbbbbbbbbbbb","accountKind":"private","name":"Private savings"}]'
            var manager = findChild(view, "accountManager")
            manager.open()
            tryCompare(manager, "opened", true)
            compare(findChild(view, "managedAccountList").count, 2)
            view.privacyMode = true
            tryCompare(manager, "opened", false)
        }
        function test_busyPreventsDuplicateActions() {
            fakeBackend.accountBusy = true
            verify(!findChild(view, "createPublicAccountAction").enabled)
            verify(!findChild(view, "accountSelector").enabled)
        }
        function test_seedImportClearsSecretsAndShowsRestoreLabel() {
            fakeBackend.walletState = "configured"
            view.importMode = "seed"
            var name = findChild(view, "seedWalletName")
            var phrase = findChild(view, "seedPhrase")
            var password = findChild(view, "seedPassword")
            var button = findChild(view, "seedImportButton")
            tryVerify(function() { return button.visible })
            var confirmField = findChild(view, "seedPasswordConfirm")
            name.text = "restoretest"
            phrase.text = "test seed words only"
            password.text = "test-restore-pass"
            confirmField.text = "test-restore-pass"

            clickOnboardingAction(button)

            // Cleared synchronously, before the branded loading page draws.
            compare(phrase.text, "")
            compare(password.text, "")
            compare(confirmField.text, "")
            compare(name.text, "restoretest")

            var overlay = findChild(view, "dashboardEntryOverlay")
            var label = findChild(view, "dashboardEntryLabel")
            var detail = findChild(view, "dashboardEntryDetail")
            verify(overlay.visible)
            compare(overlay.opacity, 1)
            verify(!findChild(view, "operationOverlay").visible)
            verify(!phrase.enabled && !password.enabled && !button.enabled)
            compare(label.text, "Restoring wallet…")
            verify(detail.text.indexOf("Keep Field open") >= 0)
            tryCompare(fakeBackend, "restores", 1)
            verify(fakeBackend.restoreForwarded)

            // The async restore keeps walletBusy set after dispatch; the
            // label must not fall back to "Creating wallet…".
            tryCompare(view, "operationPending", false)
            compare(label.text, "Restoring wallet…")
            verify(overlay.visible)
            // An unrelated dashboard deadline cannot dismiss a restore.
            findChild(view, "dashboardLoadDeadline").triggered()
            verify(overlay.visible)
            verify(!findChild(view, "operationOverlay").visible)

            fakeBackend.walletBusy = false
            compare(view.walletBusyLabel, "")
            verify(!view.restorePresentation)
            verify(!view.restorePresentationRequested)
            verify(!overlay.visible)

            view.importMode = ""
            name.text = ""
            fakeBackend.walletState = "open"
        }

        function activityEntry(id, outcome, hash, pollable) {
            // Activity is a verified Core surface; use canonical fixture IDs.
            if (fakeBackend.accountId === "aaaaaaaaaaaaaaaa") {
                fakeBackend.accountId = "aa".repeat(32)
                fakeBackend.accountsJson = JSON.stringify([{accountId: fakeBackend.accountId, accountKind: "public"}])
            }
            return {requestId: String(id), outcome: outcome, kind: "public_native_transfer",
                    accountId: fakeBackend.accountId, destinationAccountId: "22".repeat(32),
                    amountLe16Hex: "e8030000000000000000000000000000",
                    txHash: hash, pollable: pollable, feeReviewed: false}
        }
        function activityStatusTexts() {
            var list = findChild(view, "activityList")
            var texts = []
            for (var i = 0; i < list.count; ++i) {
                list.positionViewAtIndex(i, ListView.Contain)
                tryVerify(function() { return list.itemAtIndex(i) !== null })
                texts.push(findChild(list.itemAtIndex(i), "activityStatus").text)
            }
            return texts
        }
        // The Activity panel can sit below the fold of the test window.
        function revealInWallet(item) {
            var scroll = findChild(view, "walletScroll")
            var flick = scroll.contentItem
            var p = item.mapToItem(scroll, 0, 0)
            console.log("activity item at", p.y, "of", scroll.height)
            if (p.y < 0 || p.y + item.height > scroll.height) {
                flick.contentY = Math.max(0, flick.contentY + p.y - 20)
                wait(50)
            }
        }
        function test_primaryActionsAlignWithAssetsAtBothWidths() {
            fakeBackend.approvalTransactionsJson = "[]"
            view.openedProviderApprovalKey = ""
            var oldWidth = fixture.width
            var actions = findChild(view, "primaryActions")
            var assets = findChild(view, "assetsPanel")
            var activity = findChild(view, "activityPanel")
            var panels = findChild(view, "walletPanels")
            var send = findChild(view, "sendButton")
            var receive = findChild(view, "receiveButton")
            var requests = findChild(view, "pendingProviderApprovalButton")
            compare(requests.text, "Requests")
            verify(requests.visible && requests.enabled)
            var drafts = findChild(view, "draftsButton")
            var secondary = findChild(view, "secondaryActions")
            var placeholders = ["bridgeButton", "stakeButton", "empowerButton", "zonesButton"].map(
                function(name) { return findChild(view, name) })
            verify(drafts.visible && drafts.enabled)
            placeholders.forEach(function(button) { verify(button.visible && !button.enabled) })
            var allActions = [send, receive, drafts, requests].concat(placeholders)
            var expectedIcons = ["send", "receive", "draft", "request", "bridge", "stake", "empower", "zones"]
            allActions.forEach(function(button, i) {
                var icon = findChild(button, "dashboardActionIcon")
                verify(icon !== null && icon.visible)
                compare(icon.kind, expectedIcons[i])
                compare(icon.width, 14)
                compare(icon.height, 14)
                compare(icon.ink, button.fg)
            })
            try {
                for (var i = 0; i < 3; ++i) {
                    fixture.width = i === 0 ? 1200 : i === 1 ? 720 : 520
                    tryCompare(panels, "columns", i === 0 ? 2 : 1)
                    tryVerify(function() {
                        var s = send.mapToItem(view, 0, 0)
                        var r = receive.mapToItem(view, 0, 0)
                        // Send and Receive split the left cell evenly above Assets.
                        return Math.abs(actions.width - assets.width) < 2
                            && Math.abs(actions.mapToItem(view, 0, 0).x
                                - assets.mapToItem(view, 0, 0).x) < 2
                            && Math.abs(send.width - receive.width) < 2
                            && Math.abs(send.height - receive.height) < 2
                            && Math.abs(requests.width - receive.width) < 2
                            && Math.abs(requests.height - receive.height) < 2
                            && Math.abs(drafts.width - receive.width) < 2
                            && Math.abs(drafts.height - receive.height) < 2
                            && Math.abs(secondary.width - activity.width) < 2
                            && Math.abs(secondary.mapToItem(view, 0, 0).x - activity.mapToItem(view, 0, 0).x) < 2
                            && secondary.mapToItem(view, 0, secondary.height).y <= activity.mapToItem(view, 0, 0).y
                            && placeholders.every(function(button) {
                                return Math.abs(button.width - receive.width) < 2
                                    && Math.abs(button.height - receive.height) < 2 && !button.enabled
                            })
                            && Math.abs(requests.mapToItem(view, requests.width, 0).x
                                - actions.mapToItem(view, actions.width, 0).x) < 2
                            && requests.mapToItem(view, 0, 0).x > r.x + receive.width
                            && Math.abs(s.x - actions.mapToItem(view, 0, 0).x) < 2
                            && send.width > 0
                            && allActions.every(function(button) {
                                var icon = findChild(button, "dashboardActionIcon")
                                var local = icon.mapToItem(button, 0, 0)
                                return icon.visible && local.x >= 0 && local.x + icon.width <= button.width
                            })
                    })
                    var scope = findChild(activity, "activityScopeToggle")
                    var activityRefresh = findChild(activity, "activityRefreshButton")
                    var assetsRefresh = findChild(assets, "refreshTrackedAssetsButton")
                    var header = findChild(activity, "activityHeader")
                    var title = findChild(activity, "activityHeaderTitle")
                    verify(header.height <= (header.stacked ? 75 : 34) + 1)
                    if (header.stacked) {
                        verify(scope.mapToItem(activity, 0, 0).y >= title.mapToItem(activity, 0, title.height).y)
                        verify(Math.abs(scope.mapToItem(activity, 0, 0).x - title.mapToItem(activity, 0, 0).x) < 2)
                    } else {
                        var titleRight = title.mapToItem(activity, title.width, 0).x
                        var scopeLeft = scope.mapToItem(activity, 0, 0).x
                        verify(scopeLeft >= titleRight && scopeLeft - titleRight <= 10)
                        verify(scope.mapToItem(activity, scope.width, 0).x <= activityRefresh.mapToItem(activity, 0, 0).x)
                    }
                    tryVerify(function() {
                        var refreshRight = activityRefresh.mapToItem(activity, activityRefresh.width, 0).x
                        return Math.abs(refreshRight - (activity.width - 16)) < 2
                    })
                    verify(assetsRefresh.mapToItem(assets, assetsRefresh.width, 0).x <= assets.width)
                    if (i === 0) {
                        verify(actions.mapToItem(view, actions.width, 0).x <
                               activity.mapToItem(view, 0, 0).x)
                    }
                }
            } finally {
                fixture.width = oldWidth
            }
        }








        function test_unverifiedTokenRoutesAreOffInThisRelease() {
            var saved = fakeBackend.releaseRoutesJson
            fakeBackend.releaseRoutesJson = '{"publicNativeSend":true,"shielding":true,"deshielding":true,"privateTransfer":false,"tokenInitialization":false,"tokenTransfer":false}'
            verify(!view.tokenInitializationReleased)
            verify(!view.tokenTransferReleased)
            compare(findChild(view, "tokenTransferReleaseNotice").text,
                    "Token transfers are not available yet.")
            compare(findChild(view, "tokenInitializationPreviewNotice").text,
                    "Token holding initialization is not available yet.")
            fakeBackend.releaseRoutesJson = "not json"
            verify(!view.tokenInitializationReleased && !view.tokenTransferReleased)
            fakeBackend.releaseRoutesJson = saved
            verify(view.tokenInitializationReleased && view.tokenTransferReleased)
        }

        function test_assetsHeaderContainsAddTokenAndRefresh() {
            var assets = findChild(view, "assetsPanel")
            var activity = findChild(view, "activityPanel")
            var add = findChild(assets, "inspectTokenButton")
            var assetsRefresh = findChild(assets, "refreshTrackedAssetsButton")
            var activityRefresh = findChild(activity, "activityRefreshButton")
            verify(add !== null && add.visible && add.enabled)
            compare(add.text, "+ Add token")
            compare(assetsRefresh.actionLabel, "Refresh assets")
            compare(activityRefresh.actionLabel, "Refresh activity")
            compare(assetsRefresh.text, activityRefresh.text)
            compare(assetsRefresh.width, activityRefresh.width)
            compare(assetsRefresh.height, activityRefresh.height)
            verify(findChild(assets, "connectedAppsButton") === null)
            var before = fakeBackend.walletRefreshes
            revealInWallet(assetsRefresh)
            mouseClick(assetsRefresh)
            tryVerify(function() { return fakeBackend.walletRefreshes > before })
        }

        // Private accounts can inspect token holdings: shown from the
        // synchronized private state, labelled as such; a stale state is
        // explained. Writes stay closed.
        function test_addTokenInspectPreservesPastedBase58Case_data() {return [{tag:"public",kind:"public"},{tag:"private",kind:"private"}]}
        function test_addTokenInspectPreservesPastedBase58Case(data) {
            var oldKind=fakeBackend.accountKind;fakeBackend.accountKind=data.kind
            var add=findChild(findChild(view,"assetsPanel"),"inspectTokenButton")
            var dialog=findChild(view,"tokenDiscoveryDialog")
            var address="HmECYnR1VwgxM61FcoFPvx2JCF9MDx9jmYKapVx1VGb"
            try {
                tryVerify(function(){return add.visible && add.enabled})
                revealInWallet(add);mouseClick(add)
                tryCompare(dialog,"opened",true)
                var input=findChild(dialog,"tokenDefinitionInput")
                verify(input.placeholderText.indexOf("Base58")>=0)
                verify(input.placeholderText.indexOf("hex")>=0)
                input.text=address
                var inspect=findChild(dialog,"discoverTokenButton"), close=findChild(dialog,"closeTokenButton")
                var scroll=findChild(dialog,"tokenDialogScroll"), footer=findChild(dialog,"tokenFooter")
                tryCompare(inspect,"enabled",true)
                compare(inspect.text,"Inspect token");compare(close.text,"Cancel")
                compare(inspect.parent,footer);compare(close.parent,footer)
                verify(inspect.x>close.x);verify(dialog.height<300, String(dialog.height))
                tryVerify(function(){return scroll.contentHeight<=scroll.height+1})
                inspect.clicked()
                compare(fakeBackend.tokenDiscoveryArguments,[dialog.accountId,address])
                tryCompare(findChild(dialog,"tokenLoadingProgress"),"visible",true)
                verify(!footer.visible && !scroll.visible)
                compare(findChild(dialog,"tokenHeader").title,"Inspecting token…")
                fakeBackend.tokenDiscoveryJson=JSON.stringify({state:"unable_to_verify",code:"invalid_address"})
                var error=findChild(dialog,"tokenDiscoveryError")
                tryCompare(error,"visible",true)
                verify(error.text.indexOf("Base58 or 64 hex characters")>=0)
                verify(error.text.indexOf("invalid_address")<0)
            } finally {dialog.close();tryCompare(dialog,"opened",false);fakeBackend.accountKind=oldKind}
        }

        function test_privateTokenHoldingIsLabelledAndReadOnly() {
            var previousKind = fakeBackend.accountKind
            var assets = findChild(view, "assetsPanel")
            var add = findChild(assets, "inspectTokenButton")
            var dialog = findChild(view, "tokenDiscoveryDialog")
            try {
                fakeBackend.accountKind = "private"
                tryVerify(function() { return add.visible && add.enabled })
                revealInWallet(add)
                mouseClick(add)
                tryCompare(dialog, "opened", true)
                verify(dialog.contextValid)
                var label = findChild(view, "tokenHoldingSourceText")
                fakeBackend.tokenDiscoveryJson = JSON.stringify({state: "ready",
                    accountId: fakeBackend.accountId.toLowerCase(), zoneId: "ab".repeat(32),
                    definitionId: "11".repeat(32), programId: "77".repeat(32),
                    programVerified: true, holdingStatus: "initialized", balanceRaw: "42",
                    name: "Field Test Token", totalSupplyRaw: "1000", mintable: false,
                    accountKind: "private", holdingSource: "private_state_synced",
                    previewSupported: false, executionSupported: false})
                tryCompare(label, "visible", true)
                verify(label.text.indexOf("Verified sync") >= 0)
                verify(label.text.indexOf("Not visible to apps") >= 0)
                verify(label.text.indexOf("One token per account") >= 0)
                var initialized=JSON.parse(fakeBackend.tokenDiscoveryJson)
                initialized.balanceRaw="0"
                fakeBackend.tokenDiscoveryJson=JSON.stringify(initialized)
                verify(label.text.indexOf("One token per account") >= 0)
                var advanced=findChild(dialog,"tokenDetailsAdvanced")
                var toggle=findChild(dialog,"tokenDetailsAdvancedButton")
                toggle.clicked()
                tryCompare(advanced,"visible",true)
                verify(advanced.text.indexOf("even when the balance is zero")>=0)
                verify(findChild(dialog,"trackDiscoveredTokenButton").enabled)
                initialized.holdingStatus="conflicting_token"
                delete initialized.balanceRaw
                fakeBackend.tokenDiscoveryJson=JSON.stringify(initialized)
                tryCompare(findChild(dialog,"tokenHoldingStatus"),"text",
                    "This private account is already bound to another token. Create a separate private account to receive this token.")
                verify(!findChild(dialog,"trackDiscoveredTokenButton").visible)
                verify(!findChild(dialog,"initializeTokenButton").visible)
                verify(advanced.text.indexOf("separate private account")>=0)
                toggle.clicked()
                tryCompare(advanced,"visible",false)
                var uninitialized=JSON.parse(fakeBackend.tokenDiscoveryJson)
                uninitialized.holdingStatus="not_initialized"
                delete uninitialized.balanceRaw
                fakeBackend.tokenDiscoveryJson=JSON.stringify(uninitialized)
                verify(!findChild(view,"initializeTokenButton").visible)
                verify(findChild(view,"tokenInitializationPreviewNotice").text.indexOf("Private holding initialization could not be verified")>=0)
                uninitialized.tokenReviewAvailable=true
                fakeBackend.tokenDiscoveryJson=JSON.stringify(uninitialized)
                var initialize=findChild(view,"initializeTokenButton")
                tryVerify(function(){return initialize.visible && initialize.enabled})
                var before=fakeBackend.holdingRequests
                initialize.clicked()
                compare(fakeBackend.holdingRequests,before+1)
                fakeBackend.tokenDiscoveryJson = JSON.stringify({state: "unable_to_verify",
                    code: "private_sync_stale"})
                tryVerify(function() { return label.text.indexOf("not synchronized") >= 0 })
                dialog.close()
                tryCompare(dialog, "opened", false)
            } finally {
                fakeBackend.tokenDiscoveryJson = ""
                fakeBackend.accountKind = previousKind
            }
        }

        function test_privateTokenSetupShowsOnlyChosenPrivacyPath() {
            var oldKind=fakeBackend.accountKind, oldAccount=fakeBackend.accountId, oldAccounts=fakeBackend.accountsJson
            var owner="11".repeat(32), payer="22".repeat(32)
            var definition="044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8"
            var zone="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"
            var program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
            var dialog=findChild(view,"tokenDiscoveryDialog")
            fakeBackend.accountKind="private";fakeBackend.accountId=owner
            fakeBackend.accountsJson=JSON.stringify([{accountId:owner,accountKind:"private"},
                {accountId:payer,accountKind:"public"}])
            var token={state:"ready",accountId:owner,accountKind:"private",zoneId:zone,definitionId:definition,
                programId:program,name:"Token A",symbol:"TKNA",decimals:18,holdingSource:"private_state_synced",
                holdingStatus:"not_initialized",programVerified:true,tokenReviewAvailable:true,
                programEvidence:"published_mutable_artifact",tokenReceiveLinkAvailable:true,tokenReceiveLinkSetupState:"eligible"}
            try {
                tryVerify(function(){return view.accountControlsEnabled && view.liveAccountId===owner})
                view.openTokenAsset(definition,false);tryCompare(dialog,"opened",true)
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                var own=findChild(dialog,"initializeTokenButton"), external=findChild(dialog,"prepareTokenReceiveLinkButton")
                var warning=findChild(dialog,"privateTokenPermanentBinding"), disclosure=findChild(dialog,"tokenReceiveLinkPrivacyWarning")
                var choices=findChild(dialog,"privateTokenSetupChoices"), payers=findChild(dialog,"tokenReceiveLinkPayers")
                var ownChoice=findChild(dialog,"privateTokenOwnTransfersChoice"), externalChoice=findChild(dialog,"privateTokenExternalReceiveChoice")
                var unavailable=findChild(dialog,"privateTokenExternalSetupUnavailable")
                tryVerify(function(){return choices.visible && own.visible && own.enabled})
                verify(ownChoice.chosen);verify(!externalChoice.chosen)
                verify(warning.visible && warning.text.indexOf("permanent")>=0)
                verify(!external.visible && !disclosure.visible && payers.count===0)
                compare(own.text,"Review holding initialization")
                var before=fakeBackend.holdingRequests
                var oldPayer=fakeBackend.linkPayer
                externalChoice.clicked()
                tryVerify(function(){return external.visible && disclosure.visible && payers.count===1})
                verify(!own.visible && !external.enabled && warning.visible)
                verify(disclosure.text.indexOf("public fee payer")>=0)
                verify(externalChoice.chosen)
                compare(fakeBackend.linkPayer,oldPayer)
                compare(fakeBackend.holdingRequests,before)
                payers.itemAt(0).clicked();tryCompare(external,"enabled",true)
                fakeBackend.backgroundSyncInFlight=true
                tryCompare(external,"enabled",false)
                tryCompare(findChild(dialog,"tokenSyncNotice"),"visible",true)
                verify(external.text.indexOf("Waiting")>=0)
                compare(fakeBackend.linkPayer,oldPayer)
                fakeBackend.backgroundSyncInFlight=false
                tryCompare(external,"enabled",true)
                tryCompare(findChild(dialog,"tokenSyncNotice"),"visible",false)

                ownChoice.clicked()
                tryVerify(function(){return own.visible && own.enabled && !external.visible && !disclosure.visible})
                compare(dialog.tokenLinkPayer,"")
                own.clicked();compare(fakeBackend.holdingRequests,before+1)
                externalChoice.clicked();tryVerify(function(){return external.visible && !external.enabled && payers.count===1})
                payers.itemAt(0).clicked();tryCompare(external,"enabled",true)
                compare(external.text,own.text)
                external.clicked();compare(fakeBackend.linkPayer,payer)
                compare(fakeBackend.holdingRequests,before+1)
                token.tokenReceiveLinkAvailable=false
                token.tokenReceiveLinkSetupState="requires_fresh_account"
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryVerify(function(){return unavailable.visible && own.visible && own.enabled})
                verify(!choices.visible && !external.visible && !disclosure.visible && payers.count===0)
                verify(unavailable.text.indexOf("fresh, unused private account")>=0)
                token.requestState="refused";token.requestCode="program_proposal_pending"
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                compare(dialog.requestRefusalText(),"This public fee payer already has an unresolved review for this program. Check its Drafts or Activity. Nothing was signed or sent.")
                delete token.requestState;delete token.requestCode
                token.holdingStatus="conflicting_token";fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryVerify(function(){return !choices.visible && !own.visible && !external.visible && !disclosure.visible})
                // Initialized private holdings expose the link action only in Receive.
                token.holdingStatus="initialized";token.balanceRaw="0"
                token.tokenReceiveLinkAvailable=true;token.tokenReceiveLinkSetupState="unavailable"
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                verify(!findChild(dialog,"loadTokenReceiveLinkButton").visible)
                dialog.close();tryCompare(dialog,"opened",false)
                view.openTokenAsset(definition,false,true);tryCompare(dialog,"opened",true)
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryCompare(dialog,"receiveLinkStage",true)
                verify(!findChild(dialog,"loadTokenReceiveLinkButton").visible && !warning.visible && !choices.visible)
            } finally {
                dialog.close();tryCompare(dialog,"opened",false)
                fakeBackend.accountKind=oldKind;fakeBackend.accountId=oldAccount;fakeBackend.accountsJson=oldAccounts
                fakeBackend.linkPayer=""
            }
        }

        function test_privateTokenReceiveRequestPrepareSpinnerAndExplicitCopy() {
            var oldKind=fakeBackend.accountKind, oldAccount=fakeBackend.accountId, oldAccounts=fakeBackend.accountsJson
            var owner="11".repeat(32), definition="044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8"
            var zone="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"
            var program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
            var request="field-token-receive:v1:"+"A".repeat(1995)
            var dialog=findChild(view,"tokenDiscoveryDialog")
            var token={state:"ready",accountId:owner,accountKind:"private",zoneId:zone,definitionId:definition,
                programId:program,name:"Token A",symbol:"TKNA",decimals:18,holdingSource:"private_state_synced",
                holdingStatus:"initialized",balanceRaw:"0",programVerified:true,tokenReviewAvailable:true,
                programEvidence:"published_mutable_artifact",tokenReceiveLinkAvailable:true,tokenReceiveLinkSetupState:"unavailable"}
            fakeBackend.accountKind="private";fakeBackend.accountId=owner
            fakeBackend.accountsJson=JSON.stringify([{accountId:owner,accountKind:"private"}])
            try {
                tryVerify(function(){return view.accountControlsEnabled && view.liveAccountId===owner})
                view.openTokenAsset(definition,false,true);tryCompare(dialog,"opened",true)
                view.copyToClipboard("clipboard-before-receive")
                var before=fakeBackend.tokenLinkLoads
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                var prepare=findChild(dialog,"loadTokenReceiveLinkButton"), copy=findChild(dialog,"copyTokenReceiveLinkButton")
                var status=findChild(dialog,"tokenReceiveLinkReadyStatus"), spinner=findChild(dialog,"tokenLoadingProgress"), header=findChild(dialog,"tokenHeader")
                var unavailable=findChild(dialog,"tokenReceiveLinkUnavailable"), retry=findChild(dialog,"retryTokenReceiveLinkButton")
                var inspect=findChild(dialog,"discoverTokenButton"), stage=findChild(dialog,"receiveRequestStage"), scroll=findChild(dialog,"tokenDialogScroll")
                tryCompare(fakeBackend,"tokenLinkLoads",before+1)
                verify(!prepare.visible && !inspect.visible && !scroll.visible && !copy.visible && !status.visible)
                compare(readClipboard(),"clipboard-before-receive")
                token.receiveLinkState="loading";fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryVerify(function(){return spinner.visible && spinner.running && !prepare.visible && !copy.visible})
                compare(header.title,"Checking token program history…")
                verify(!inspect.visible && !scroll.visible && findChild(dialog,"closeTokenButton").visible)
                token.receiveLinkState="ready";token.receiveRequest=request;fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryVerify(function(){return copy.visible && copy.enabled && status.visible && !spinner.visible && !prepare.visible})
                compare(status.text,"Ready to share");compare(copy.text,"Copy receive request");compare(copy.visualRole,"primary")
                compare(readClipboard(),"clipboard-before-receive")
                copy.clicked();compare(readClipboard(),request);compare(status.text,"Copied to clipboard")
                token.receiveLinkState="unavailable";token.receiveLinkCode="private_sync_stale";delete token.receiveRequest
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryVerify(function(){return retry.visible && unavailable.visible && !copy.visible && !status.visible && !scroll.visible})
                compare(retry.text,"Retry preparation");verify(unavailable.text.indexOf("sync")>=0)
                token.tokenReceiveLinkEvidence="search_history";delete token.receiveLinkState;delete token.receiveLinkCode
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                verify(!prepare.visible && stage.visible)
                token.receiveLinkState="unavailable";token.receiveLinkCode="token_receive_history_pending"
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryCompare(retry,"text","Retry preparation")
                verify(retry.enabled && !copy.visible && unavailable.text.indexOf("resume")>=0)
                token.receiveLinkCode="token_receive_history_unsupported";fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryCompare(retry,"visible",false)
                verify(unavailable.text.indexOf("No compatible")>=0 && !copy.visible)
                token.receiveLinkState="ready";token.receiveRequest="invalid";delete token.receiveLinkCode
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryVerify(function(){return !copy.visible && !status.visible && retry.visible && unavailable.visible})
                compare(readClipboard(),request)
            } finally {
                dialog.close();tryCompare(dialog,"opened",false)
                fakeBackend.accountKind=oldKind;fakeBackend.accountId=oldAccount;fakeBackend.accountsJson=oldAccounts
                fakeBackend.tokenDiscoveryJson=""
            }
        }

        function test_privateTrackedTokenSendEntersOrdinaryTokenComposer() {
            var previousKind=fakeBackend.accountKind
            var previousAssets=fakeBackend.trackedAssetsJson
            var previousState=fakeBackend.tokenDiscoveryJson
            var dialog=findChild(view,"tokenDiscoveryDialog")
            var send=findChild(view,"sendButton")
            try {
                fakeBackend.accountKind="private"
                fakeBackend.trackedAssetsJson=JSON.stringify([{
                    accountId:fakeBackend.accountId,definitionId:"55".repeat(32),state:"ready",
                    holdingStatus:"initialized",name:"Tracked token",balanceRaw:"42"}])
                tryVerify(function(){return send.visible && send.enabled})
                revealInWallet(send)
                mouseClick(send)
                var composer=findChild(view,"sendDialog")
                tryCompare(composer,"opened",true)
                var picker=findChild(composer,"sendTokenAssetPicker") || findChild(view,"sendTokenAssetPicker")
                verify(picker !== null)
                tryCompare(picker,"assetCount",1)
                tryCompare(picker,"visible",true)
                var choice
                tryVerify(function(){choice=findChild(picker,"tokenAssetSendChoice"); return !!choice && choice.visible && choice.enabled})
                choice.clicked()
                tryCompare(dialog,"opened",true)
                verify(dialog.contextValid)
                compare(findChild(view,"tokenDefinitionInput").text,view.base58FromAccountHex("55".repeat(32)))
                dialog.close()
            } finally {
                if(dialog.opened)dialog.close()
                var composer=findChild(view,"sendDialog")
                if(composer.opened)composer.close()
                fakeBackend.trackedAssetsJson=previousAssets
                fakeBackend.tokenDiscoveryJson=previousState
                fakeBackend.accountKind=previousKind
            }
        }

        function test_tokenSendKeepsSelectedOwnedPublicRecipient() {
            var oldAccount=fakeBackend.accountId,oldKind=fakeBackend.accountKind,oldAccounts=fakeBackend.accountsJson
            var oldAssets=fakeBackend.trackedAssetsJson
            var priv="aa".repeat(32),pub="bb".repeat(32),dest="cc".repeat(32)
            var definition="044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8"
            var zone="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"
            var program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
            var dialog=findChild(view,"tokenDiscoveryDialog"),composer=findChild(view,"sendDialog")
            try {
                fakeBackend.accountId=priv;fakeBackend.accountKind="private"
                fakeBackend.accountsJson=JSON.stringify([{accountId:priv,accountKind:"private",name:"Private account 1"},{accountId:pub,accountKind:"public",name:"Public account 2"}])
                fakeBackend.trackedAssetsJson=JSON.stringify([{accountId:priv,definitionId:definition,state:"ready",holdingStatus:"initialized",symbol:"TKNA",name:"Token A",balanceRaw:"100000000000000000"}])
                tryVerify(function(){return view.accountControlsEnabled&&view.liveAccountId===priv})
                findChild(view,"sendButton").clicked()
                tryCompare(composer,"opened",true)
                composer.setRecipientChoice("public","mine")
                var owned=findChild(composer,"sendOwnedAccountRepeater")
                tryVerify(function(){return owned.itemAt(0)!==null})
                owned.itemAt(0).clicked()
                compare(composer.recipientAccountId,pub)
                var picker=findChild(composer,"sendTokenAssetPicker")
                var asset=findChild(picker,"tokenAssetSendChoice")
                tryVerify(function(){return asset&&asset.enabled})
                asset.clicked()
                tryCompare(dialog,"opened",true)
                tryCompare(dialog,"ownedPublicTokenRecipient",pub)
                verify(dialog.ownedPublicTokenDestination)
                var address=findChild(dialog,"tokenTransferRecipient")
                compare(address.text,view.base58FromAccountHex(pub))
                verify(!address.visible)
                var token={state:"ready",accountId:priv,accountKind:"private",zoneId:zone,definitionId:definition,programId:program,
                    name:"Token A",symbol:"TKNA",decimals:18,holdingStatus:"initialized",holdingSource:"private_state_synced",balanceRaw:"100000000000000000",
                    programVerified:true,programEvidence:"published_mutable_artifact",tokenReviewAvailable:true,publicTokenRecipientResolutionAvailable:true}
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryVerify(function(){return fakeBackend.associatedResolveArguments[0]===address.text})
                fakeBackend.associatedTokenRecipientJson=JSON.stringify({state:"checking",accountId:priv,zoneId:zone,programId:program,definitionId:definition,destinationInput:pub})
                tryCompare(findChild(dialog,"tokenHeader"),"title","Checking recipient…")
                verify(findChild(dialog,"tokenLoadingProgress").running)
                verify(!findChild(dialog,"tokenFooter").visible)
                fakeBackend.associatedTokenRecipientJson=JSON.stringify({state:"ready",accountId:priv,zoneId:zone,programId:program,definitionId:definition,
                    destinationInput:pub,ownerDerivedRequiresConfirmation:true,holdings:[{holdingKind:"associated",ownerAccountId:pub,holdingAccountId:dest,holdingStatus:"initialized",balanceRaw:"0"}]})
                findChild(dialog,"tokenTransferAmount").text="0.01"
                var review=findChild(dialog,"prepareOwnedPrivateTokenTransferButton")
                tryCompare(review,"enabled",true)
                review.clicked()
                compare(fakeBackend.ownedPrivateTokenPrepareArguments,[dest,"10000000000000000"])
                findChild(dialog,"externalPublicTokenDestinationButton").clicked()
                verify(address.visible);compare(address.text,"")
                verify(!review.enabled)
            } finally {
                if(dialog.opened)dialog.close()
                if(composer.opened)composer.close()
                fakeBackend.accountId=oldAccount;fakeBackend.accountKind=oldKind;fakeBackend.accountsJson=oldAccounts
                fakeBackend.trackedAssetsJson=oldAssets
            }
        }

        function test_dashboardEntryWaitsForExplicitDataOutcomesAndBoundsDelay() {
            var home=view.walletHomeVisible
            var activity=fakeBackend.walletActivityLoaded, assets=fakeBackend.trackedAssetsLoaded
            var overlay=findChild(view,"dashboardEntryOverlay")
            var deadline=findChild(view,"dashboardLoadDeadline")
            try {
                view.walletHomeVisible=true
                fakeBackend.walletActivityLoaded=false
                fakeBackend.trackedAssetsLoaded=false
                view.walletHomeVisible=false
                tryCompare(overlay,"visible",true)
                compare(view.dashboardEntryHolding,true)
                compare(overlay.opacity,1)
                verify(!findChild(view,"walletScroll").enabled)
                compare(deadline.interval,8000)
                verify(deadline.running)
                fakeBackend.walletActivityLoaded=true
                wait(350)
                verify(overlay.visible) // legitimate empty activity alone isn't enough
                fakeBackend.trackedAssetsLoaded=true
                tryCompare(overlay,"visible",false,2000)
                verify(findChild(view,"walletScroll").enabled)
                compare(view.dashboardEntryOpacity,0)
                // A slow/failing endpoint cannot block the dashboard forever.
                view.walletHomeVisible=true
                fakeBackend.walletActivityLoaded=false
                fakeBackend.trackedAssetsLoaded=false
                view.walletHomeVisible=false
                tryCompare(overlay,"visible",true)
                deadline.triggered()
                tryCompare(overlay,"visible",false,2000)
                verify(findChild(view,"walletScroll").enabled)
                compare(findChild(view,"activityEmpty").text,"Loading activity…")
                verify(findChild(view,"trackedAssetsLoading").visible)
            } finally {
                fakeBackend.walletActivityLoaded=activity
                fakeBackend.trackedAssetsLoaded=assets
                view.walletHomeVisible=home
                if(view.dashboardEntryHolding)view.revealDashboard()
                tryCompare(overlay,"visible",false,2000)
            }
        }

        function test_dashboardPrivateEntryRetainsLandscapeDuringBoundedScan() {
            var home=view.walletHomeVisible,kind=fakeBackend.accountKind
            var oldActivity=fakeBackend.walletActivityLoaded,oldAssets=fakeBackend.trackedAssetsLoaded
            var overlay=findChild(view,"dashboardEntryOverlay"),deadline=findChild(view,"dashboardLoadDeadline")
            var label=findChild(view,"dashboardEntryLabel")
            try {
                view.walletHomeVisible=true;fakeBackend.accountKind="private"
                fakeBackend.walletActivityLoaded=false;fakeBackend.trackedAssetsLoaded=false
                fakeBackend.privateScanInFlight=true;fakeBackend.backgroundSyncInFlight=true
                view.walletHomeVisible=false;tryCompare(overlay,"visible",true)
                compare(label.text,"Synchronizing private account…")
                deadline.triggered();verify(overlay.visible);verify(deadline.running)
                fakeBackend.privateScanInFlight=false;fakeBackend.backgroundSyncInFlight=false
                fakeBackend.walletActivityLoaded=true;fakeBackend.trackedAssetsLoaded=true
                tryCompare(overlay,"visible",false,2000)
            } finally {
                fakeBackend.privateScanInFlight=false;fakeBackend.backgroundSyncInFlight=false
                fakeBackend.accountKind=kind;fakeBackend.walletActivityLoaded=oldActivity;fakeBackend.trackedAssetsLoaded=oldAssets
                view.walletHomeVisible=home;if(view.dashboardEntryHolding)view.revealDashboard()
                tryCompare(overlay,"visible",false,2000)
            }
        }

        function test_dashboardAccountSwitchWaitsForScopedData() {
            var overlay=findChild(view,"dashboardEntryOverlay")
            var old=fakeBackend.accountId,kind=fakeBackend.accountKind
            var oldActivity=fakeBackend.walletActivityLoaded,oldAssets=fakeBackend.trackedAssetsLoaded
            var target="ab".repeat(32)
            try {
                tryVerify(function(){return view.dashboardEntry && !view.operationPending})
                fakeBackend.walletActivityLoaded=false
                fakeBackend.trackedAssetsLoaded=false
                view.selectDashboardAccount(target)
                tryCompare(overlay,"visible",true)
                compare(view.dashboardTargetAccount,target)
                verify(!findChild(view,"operationOverlay").visible)
                tryCompare(fakeBackend,"accountId",target)
                fakeBackend.walletActivityLoaded=true
                wait(350)
                verify(overlay.visible)
                fakeBackend.trackedAssetsLoaded=true
                tryCompare(overlay,"visible",false,2000)
                compare(view.dashboardTargetAccount,"")
                // Ordinary refresh does not replay entrance animation.
                fakeBackend.walletActivityLoaded=false
                wait(100)
                verify(!overlay.visible)
            } finally {
                fakeBackend.accountId=old;fakeBackend.accountKind=kind
                fakeBackend.walletActivityLoaded=oldActivity;fakeBackend.trackedAssetsLoaded=oldAssets
                if(view.dashboardEntryHolding)view.revealDashboard()
                tryCompare(overlay,"visible",false,2000)
            }
        }

        function test_dashboardMenusUseExplicitDarkHighlight() {
            var selectors = ["activeWalletSelector", "accountSelector"]
            var menus = ["walletMenu", "accountMenu"]
            for (var m = 0; m < menus.length; ++m) {
                var selector = findChild(view, selectors[m])
                var menu = findChild(view, menus[m])
                revealInWallet(selector)
                mouseClick(selector)
                tryCompare(menu, "opened", true)
                compare(menu.background.color, Qt.color("#101D2E"))
                var tested = 0
                for (var i = 0; i < menu.count; ++i) {
                    var entry = menu.itemAt(i)
                    if (!entry || entry.highlighted === undefined || !entry.enabled)
                        continue
                    verify(entry.hoverEnabled)
                    entry.highlighted = true
                    compare(entry.background.color, Qt.color("#203850"))
                    compare(entry.contentItem.color, Qt.color("#E6F3FA"))
                    entry.highlighted = false
                    tested++
                }
                verify(tested >= 2)
                menu.close()
                tryCompare(menu, "opened", false)
            }
        }

        function test_walletConnectionRequestAttentionIsActionableAndScoped() {
            var selector=findChild(view,"activeWalletSelector"), menu=findChild(view,"walletMenu")
            var badge=findChild(selector,"walletConnectionRequestBadge")
            var label=findChild(selector,"walletConnectionRequestBadgeText")
            var row=findChild(menu,"connectedAppsButton")
            var requestsButton=findChild(view,"pendingProviderApprovalButton")
            var oldWidth=fixture.width, oldSnapshot=fakeBackend.connectionSnapshotJson, oldApprovals=fakeBackend.approvalTransactionsJson
            var oldWallets=fakeBackend.savedWalletsJson
            var nameLabel=findChild(selector,"activeWalletNameLabel")
            var zone=findChild(view,"lezZoneBadge")
            var snapshot={ok:true,walletScope:fakeBackend.storagePath,zoneId:"a".repeat(64),
                generation:"1",sessionId:"c".repeat(32),requests:[],
                apps:[{moduleName:"ExistingApp",moduleInstance:"1",grants:[{accountId:zerosId,accountKind:"public",
                    capabilities:["account.identity.read"]}]}]}
            try {
                fakeBackend.approvalTransactionsJson="[]"
                fakeBackend.savedWalletsJson=JSON.stringify([{walletId:"default",id:"default",
                    name:"development",configPath:fakeBackend.configPath,storagePath:fakeBackend.storagePath}])
                compare(view.currentWalletLabel,"development")
                fakeBackend.connectionSnapshotJson=JSON.stringify(snapshot)
                verify(!badge.visible && !row.requestAttention)
                var inactiveWidth=selector.width
                var zoneX=zone.x
                compare(row.text,"Connected apps")
                snapshot.requests=[{requestId:"b".repeat(32),moduleName:"Testimonial",moduleInstance:"",
                    capabilities:["account.identity.read"]}]
                fakeBackend.connectionSnapshotJson=JSON.stringify(snapshot)
                tryVerify(function(){return badge.visible && row.requestAttention})
                compare(label.text,"1 request")
                tryVerify(function(){return selector.width > inactiveWidth && !nameLabel.truncated})
                compare(zone.x,zoneX)
                compare(selector.background.border.color,Qt.color("#52D2F1"))
                verify(row.text.indexOf("1 connection request")>=0)
                verify(!requestsButton.pending) // transaction proposals are separate
                fixture.width=660
                revealInWallet(selector)
                tryVerify(function(){return badge.width > 0 && badge.x+badge.width <= selector.contentItem.width && !nameLabel.truncated})
                mouseClick(selector);tryCompare(menu,"opened",true)
                verify(row.requestAttention)
                row.highlighted=true
                compare(row.background.color,Qt.color("#203850"))
                row.highlighted=false
                menu.close();tryCompare(menu,"opened",false)
                snapshot.requests.push({requestId:"d".repeat(32),moduleName:"AnotherApp",moduleInstance:"",
                    capabilities:["account.balance.read"]})
                fakeBackend.connectionSnapshotJson=JSON.stringify(snapshot)
                compare(label.text,"2 requests")
                verify(row.text.indexOf("2 connection requests")>=0)
                view.privacyMode=true;verify(!badge.visible && !row.requestAttention)
                view.privacyMode=false
                snapshot.ok=false;fakeBackend.connectionSnapshotJson=JSON.stringify(snapshot)
                verify(!badge.visible && !row.requestAttention)
                snapshot.ok=true;snapshot.requests=[];fakeBackend.connectionSnapshotJson=JSON.stringify(snapshot)
                verify(!badge.visible && !row.requestAttention)
                compare(row.text,"Connected apps")
            } finally {
                menu.close();view.privacyMode=false;fixture.width=oldWidth
                fakeBackend.connectionSnapshotJson=oldSnapshot
                fakeBackend.approvalTransactionsJson=oldApprovals
                fakeBackend.savedWalletsJson=oldWallets
            }
        }

        function test_walletMenuRoutesAndClosesForPrivacy() {
            var selector = findChild(view, "activeWalletSelector")
            var menu = findChild(view, "walletMenu")
            revealInWallet(selector)
            mouseClick(selector)
            tryCompare(menu, "opened", true)
            verify(!view.walletHomeVisible)
            verify(findChild(menu, "developerResourcesMenuItem").enabled)
            view.privacyMode = true
            tryCompare(menu, "opened", false)
            view.privacyMode = false
            mouseClick(selector)
            tryCompare(menu, "opened", true)
            mouseClick(findChild(menu, "connectedAppsButton"))
            var panel = findChild(view, "connectedAppsPanel")
            tryCompare(panel, "visible", true)
            verify(!view.walletHomeVisible)
            panel.closePanel()
            tryCompare(menu, "opened", false)
            mouseClick(selector)
            tryCompare(menu, "opened", true)
            mouseClick(findChild(menu, "manageWalletsMenuItem"))
            tryCompare(view, "walletHomeVisible", true)
            tryCompare(menu, "opened", false)
            view.walletHomeVisible = false
        }

        function test_dashboardPanelsShareBackground() {
            var summary = findChild(view, "accountSummaryPanel")
            var assets = findChild(view, "assetsPanel")
            var activity = findChild(view, "activityPanel")

            verify(summary !== null)
            verify(assets !== null)
            verify(activity !== null)

            compare(assets.color, summary.color)
            compare(activity.color, summary.color)
            compare(summary.color, Qt.color("#D9101D2E"))

            compare(summary.opacity, 1)
            compare(assets.opacity, 1)
            compare(activity.opacity, 1)
            // Lift only the landscape layer; its original art, card colors
            // and the independent opaque Privacy Mode screen are untouched.
            compare(findChild(view,"dashboardLandscape").opacity,0.34)
            compare(findChild(view,"dashboardLandscapeScrim").opacity,0.76)
            compare(findChild(view,"dashboardEntryLandscapeScrim").opacity,0.23)
        }

        function test_walletPanelsUseAvailableHeight() {
            // Renamed intent: panels size to their content (no stretched
            // empty Assets card), Activity is bounded and scrolls, nothing
            // overlaps, and the dashboard stays top-aligned.
            var oldWidth = fixture.width
            var oldHeight = fixture.height
            var scroll = findChild(view, "walletScroll")
            var panels = findChild(view, "walletPanels")
            var assets = findChild(view, "assetsPanel")
            var activity = findChild(view, "activityPanel")
            var badge = findChild(view, "experimentalBadge")
            var list = findChild(view, "activityList")
            var actions = findChild(view, "primaryActions")

            try {
                fixture.width = 1200
                fixture.height = 1080

                var entries = []
                for (var i = 1; i <= 9; ++i)
                    entries.push(activityEntry(
                        i, "included", "ab".repeat(32), true))
                entries[8].outcome = "indeterminate"
                entries[8].pollable = false
                fakeBackend.walletTransactionsJson = JSON.stringify(entries)

                tryCompare(panels, "columns", 2)
                tryCompare(list, "count", 9)
                tryVerify(function() {
                    // Assets: one native row, no tracked tokens → compact.
                    return assets.height < 200 && assets.height >= 100
                        // Activity bounded: the list scrolls instead of growing.
                        && list.height <= 232 + 1 && list.contentHeight > list.height
                        // Top-aligned side by side, no overlap.
                        && Math.abs(assets.mapToItem(view, 0, 0).y - activity.mapToItem(view, 0, 0).y) < 2
                        && assets.mapToItem(view, assets.width, 0).x < activity.mapToItem(view, 0, 0).x
                        // Actions directly above Assets.
                        && actions.mapToItem(view, 0, actions.height).y <= assets.mapToItem(view, 0, 0).y
                })
                verify(activity.mapToItem(view, 0, activity.height).y <= badge.y - 8)
                // The row already warns about the unknown outcome; no duplicate banner.
                verify(!findChild(view, "activityUnknownOutcomeBanner").visible)
                tryVerify(function() { return list.itemAtIndex(0) !== null })
                var status = findChild(list.itemAtIndex(0), "activityStatus")
                compare(status.text, "Unknown outcome · do not resend")
                compare(status.wrapMode, Text.Wrap)
                verify(!findChild(list.itemAtIndex(0), "activityCheckStatus").visible)
            } finally {
                fakeBackend.walletTransactionsJson = "[]"
                fixture.width = oldWidth
                fixture.height = oldHeight
                scroll.contentItem.contentY = 0
            }
        }

        function test_activitySeparatesNetworkScanFromWalletRequests() {
            var activity = findChild(view, "activityPanel")
            compare(findChild(view, "recentWalletRequestsTitle").text, "Recent activity")
            var note = findChild(view, "activityRecordedOnlyNote")
            var scanTitle = findChild(view, "networkScanTitle")
            var toggle = findChild(view, "scanDetailsToggle")
            fakeBackend.remoteActivityJson = JSON.stringify({discoverySdkAvailable: false, transactions: []})
            verify(note.visible)
            compare(note.text, "Showing activity recorded by Field. Full on-chain history is not yet available.")
            verify(!scanTitle.visible && !toggle.visible)
            verify(!findChild(view, "remoteActivityList").visible)
            // No declaration or malformed response is also unsupported.
            fakeBackend.remoteActivityJson = "not json"
            verify(note.visible && !scanTitle.visible)
            // A future Core that explicitly advertises discovery still
            // exposes the separate scan evidence and existing details.
            fakeBackend.remoteActivityJson = JSON.stringify({discoverySdkAvailable: true, transactions: [],
                coverage: {firstBlock: "1", lastBlock: "9", inventoryMatches: true}})
            verify(!note.visible && scanTitle.visible && toggle.visible)
            compare(scanTitle.text, "Network scan")
            var requestsTitle = findChild(view, "recentWalletRequestsTitle")
            tryVerify(function() { return requestsTitle.mapToItem(view, 0, 0).y < scanTitle.mapToItem(view, 0, 0).y })
            // Routine scan metadata lives in details, closed by default.
            var details = findChild(view, "scanDetails")
            verify(!details.visible)
            verify(!findChild(view, "remoteActivityCoverage").visible)
            revealInWallet(findChild(view, "scanDetailsToggle"))
            mouseClick(findChild(view, "scanDetailsToggle"))
            tryVerify(function() { return details.visible })
            compare(findChild(view, "scanDetailsToggle").text, "Hide details")
            revealInWallet(findChild(view, "scanDetailsToggle"))
            mouseClick(findChild(view, "scanDetailsToggle"))
            tryVerify(function() { return !details.visible })
            view.privacyMode = true
            verify(!scanTitle.visible && !toggle.visible && !findChild(view, "remoteActivityList").visible)
            view.privacyMode = false
            fakeBackend.remoteActivityJson = ""
            verify(note.visible && !scanTitle.visible)
            // Sync incomplete stays visible in Activity, not in details.
            fakeBackend.syncIncomplete = true
            tryVerify(function() { return findChild(view, "activitySyncIncompleteText").visible })
            fakeBackend.syncIncomplete = false
            tryVerify(function() { return !findChild(view, "activitySyncIncompleteText").visible })
            verify(!findChild(view, "activityUnknownOutcomeBanner").visible)
        }

        function test_walletPanelsStackInCompactViewport() {
            var oldWidth = fixture.width
            var oldHeight = fixture.height
            var scroll = findChild(view, "walletScroll")
            var panels = findChild(view, "walletPanels")
            var assets = findChild(view, "assetsPanel")
            var activity = findChild(view, "activityPanel")
            var actions = findChild(view, "primaryActions")
            var summary = findChild(view, "accountSummaryPanel")

            try {
                fixture.width = 720
                fixture.height = 620
                tryCompare(panels, "columns", 1)
                tryVerify(function() {
                    return activity.mapToItem(view, 0, 0).y >= assets.mapToItem(view, 0, assets.height).y
                        && Math.abs(assets.width - activity.width) < 2
                        && Math.abs(actions.width - assets.width) < 2
                        && actions.mapToItem(view, 0, actions.height).y <= assets.mapToItem(view, 0, 0).y
                        && summary.mapToItem(view, 0, summary.height).y <= actions.mapToItem(view, 0, 0).y
                })
                // Back to wide: two columns again, no leftover compact sizes.
                fixture.width = 1200
                fixture.height = 1080
                tryCompare(panels, "columns", 2)
                tryVerify(function() {
                    return assets.mapToItem(view, assets.width, 0).x < activity.mapToItem(view, 0, 0).x
                        && Math.abs(assets.mapToItem(view, 0, 0).y - activity.mapToItem(view, 0, 0).y) < 2
                })
            } finally {
                fixture.width = oldWidth
                fixture.height = oldHeight
                scroll.contentItem.contentY = 0
            }
        }

        function test_accountCardShowsFullNameChevronAndExactBalance() {
            var oldWidth = fixture.width
            var name = findChild(view, "accountSelectorName")
            var chevron = findChild(view, "accountSelectorChevron")
            var selector = findChild(view, "accountSelector")
            var address = findChild(view, "accountAddressText")
            var balance = findChild(view, "balanceText")
            var summary = findChild(view, "accountSummaryPanel")
            try {
                fixture.width = 1200
                fakeBackend.accountsJson = '[{"accountId":"aaaaaaaaaaaaaaaa","accountKind":"public","name":"Savings for the field trip"}]'
                tryCompare(name, "text", "Savings for the field trip")
                // Ordinary names are shown in full; the chevron is separate.
                tryVerify(function() { return !name.truncated && chevron.visible && chevron.text === "▾" })
                verify(chevron.mapToItem(view, 0, 0).x >= name.mapToItem(view, name.width, 0).x)
                compare(selector.Accessible.name, "Active account: Savings for the field trip. Open account picker.")
                compare(address.text, view.shortAccount(view.accountAddress("aaaaaaaaaaaaaaaa", "public")))
                verify(address.text.length > 0)
                // The exact balance hugs the card's right inset.
                fakeBackend.balanceRaw = "340282366920938463463374607431768211455"
                tryVerify(function() {
                    var right = balance.mapToItem(summary, balance.width, 0).x
                    return balance.text === "340,282,366,920,938,463,463,374,607.431768211"
                        || balance.text.indexOf("340,282,366") === 0
                })
                tryVerify(function() {
                    var r = balance.mapToItem(summary, balance.width, 0).x
                    var nameRight = chevron.mapToItem(summary, chevron.width, 0).x
                    return Math.abs(r - (summary.width - 18)) < 2
                        && nameRight < balance.mapToItem(summary, 0, 0).x
                        && balance.font.pixelSize >= 18
                        && balance.height > 0
                })
                verify(balance.text.indexOf("…") < 0)
                // A genuinely long name elides in the card but not in the
                // accessible name or the picker.
                var longName = "An account name that goes on and on ".repeat(4).trim()
                fakeBackend.accountsJson = JSON.stringify([{accountId: "aaaaaaaaaaaaaaaa",
                    accountKind: "public", name: longName}])
                tryVerify(function() { return name.text === longName && name.truncated })
                verify(chevron.visible && chevron.width > 0)
                compare(selector.Accessible.name, "Active account: " + longName + ". Open account picker.")
                mouseClick(selector)
                var menu = findChild(view, "accountMenu")
                tryCompare(menu, "opened", true)
                verify(menu.itemAt(0).text.indexOf(longName) === 0)
                verify(menu.itemAt(0).wrapLabel)
                compare(findChild(menu, "createPublicAccountAction").text, "Add public account")
                menu.close()
                tryCompare(menu, "opened", false)

                // Narrow: the balance stacks under the identity.
                fixture.width = 520
                tryVerify(function() {
                    return summary.stacked
                        && balance.mapToItem(view, 0, 0).y >= address.mapToItem(view, 0, address.height).y
                        && balance.mapToItem(summary, balance.width, 0).x <= summary.width - 18 + 1
                })
                // Nothing about readiness is shown when the account is normal.
                verify(!findChild(view, "accountReadinessLabel").visible)
                verify(!findChild(view, "accountReadinessNote").visible)
            } finally {
                fakeBackend.balanceRaw = "0"
                fakeBackend.accountsJson = '[{"accountId":"aaaaaaaaaaaaaaaa","accountKind":"public"}]'
                fixture.width = oldWidth
            }
        }

        function test_requestsActionIsGrayWhenEmptyAndTealWithAPendingDot() {
            fakeBackend.approvalTransactionsJson = "[]"
            view.openedProviderApprovalKey = ""
            var requests = findChild(view, "pendingProviderApprovalButton")
            var send = findChild(view, "sendButton")
            tryVerify(function() { return requests.visible && requests.enabled && !requests.pending })
            verify(!requests.pending)
            verify(!requests.primaryAction)
            compare(requests.Accessible.name, "Requests: none pending")
            verify(Math.abs(requests.height - send.height) < 1 && Math.abs(requests.width - send.width) < 1)
            fakeBackend.approvalTransactionsJson = JSON.stringify([{
                requestId: "5", accountId: fakeBackend.accountId, destinationAccountId: "22".repeat(32),
                amountLe16Hex: "e8030000000000000000000000000000", type: "public_native_transfer",
                accountKind: "public", moduleName: "app_a", moduleInstance: ""}])
            tryVerify(function() { return requests.enabled && requests.pending && requests.primaryAction })
            compare(requests.Accessible.name, "Requests: pending app request")
            compare(requests.background.color, send.background.color)
            fakeBackend.approvalTransactionsJson = "[]"
            tryVerify(function() { return requests.enabled && !requests.pending })
        }

        function test_appRequestsRemainAccountScopedWithExplicitHandoff() {
            var original = fakeBackend.accountsJson, owner=fakeBackend.accountId, kind=fakeBackend.accountKind
            var priv="31".repeat(32), pub="32".repeat(32)
            var request={requestId:"93",type:"public_program_proposal",accountKind:"public",accountId:pub,
                publicProgramId:"33".repeat(32),instructionBytes:2,effectPreview:{kind:"raw_instruction",instructionHex:"0a0b",instructionBytes:2},moduleName:"testimonial",moduleInstance:""}
            var second=Object.assign({},request,{requestId:"94",moduleName:"other app"})
            fakeBackend.accountsJson=JSON.stringify([{accountId:priv,accountKind:"private",name:"Private account 2"},{accountId:pub,accountKind:"public",name:"Public account 1"}])
            fakeBackend.accountId=priv;fakeBackend.accountKind="private"
            fakeBackend.approvalTransactionsJson=JSON.stringify([request,second])
            var requests=findChild(view,"pendingProviderApprovalButton"), dialog=findChild(view,"emptyRequestsDialog")
            try {
                tryVerify(function(){return requests.pending && !requests.primaryAction && requests.enabled})
                compare(view.appApprovalRecords.length,0)
                compare(view.otherAppRequestCount,2)
                mouseClick(requests);tryCompare(dialog,"opened",true)
                verify(!view.approvalVisible)
                compare(findChild(view,"emptyRequestsMessage").text,"No pending requests for this account.")
                compare(findChild(view,"otherAccountRequestsHeading").text,"Other accounts · 2")
                var groups=findChild(view,"otherAppRequestAccountsRepeater")
                tryCompare(groups,"count",1)
                var switchButton=groups.itemAt(0)
                verify(switchButton.enabled && switchButton.text.indexOf("Public account 1")>=0)
                tryVerify(function(){return switchButton.width >= dialog.availableWidth - 10})
                compare(switchButton.visualRole,"primary")
                switchButton.clicked();tryCompare(fakeBackend,"accountId",pub)
                fakeBackend.accountKind="public" // production updates kind along with selected id
                tryCompare(dialog,"opened",false)
                tryVerify(function(){return requests.enabled && requests.primaryAction})
                verify(!view.approvalVisible)
                mouseClick(requests);tryCompare(dialog,"opened",true)
                var list=findChild(view,"accountAppRequestsRepeater")
                tryCompare(list,"count",2)
                list.itemAt(1).clicked()
                tryVerify(function(){return view.approvalVisible})
                compare(view.activeApproval.requestId,"94")
                fakeBackend.accountId=priv;fakeBackend.accountKind="private"
                tryVerify(function(){return !view.approvalVisible})
                verify(!view.activeApproval)
                compare(fakeBackend.executes,0)
            } finally {
                dialog.close();view.openedProviderApprovalKey="";view.selectedApprovalRequestId=""
                fakeBackend.approvalTransactionsJson="[]";fakeBackend.accountId=owner;fakeBackend.accountKind=kind;fakeBackend.accountsJson=original
            }
        }

        function test_walletTokenDraftIndicatorIsSeparateFromAppRequests() {
            var originalAccount = fakeBackend.accountId
            var originalKind = fakeBackend.accountKind
            var owner = "11".repeat(32)
            var wallet = {requestId:"51",type:"public_program_proposal",walletToken:true,
                moduleName:"Field Wallet",moduleInstance:"",accountKind:"public",accountId:owner,
                tokenDefinition:"22".repeat(32),associatedOperation:"initialize",
                publicProgramId:"33".repeat(32),tokenRoute:"public_associated_token_v1",
                effectPreview:{kind:"raw_instruction",instructionHex:"01"+"22".repeat(32)},
                instructionBytes:33}
            var app = {requestId:"52",type:"public_native_transfer",accountId:owner,accountKind:"public",
                moduleName:"app_a",moduleInstance:"",destinationAccountId:"44".repeat(32),
                amountLe16Hex:"01000000000000000000000000000000"}
            fakeBackend.accountId = owner
            fakeBackend.accountKind = "public"
            fakeBackend.approvalTransactionsJson = JSON.stringify([wallet])
            fakeBackend.sendPendingTransactionsJson = "[]"
            try {
                var drafts = findChild(view,"draftsButton")
                var requests = findChild(view,"pendingProviderApprovalButton")
                tryVerify(function(){return drafts.pending && !requests.pending && drafts.enabled})
                mouseClick(drafts)
                tryVerify(function(){return view.approvalVisible})
                compare(view.activeApproval.requestId,"51")
                tryCompare(findChild(view,"programFeeCalculationProgress"),"visible",true)
                fakeBackend.approvalProgramVerificationJson=JSON.stringify({ok:false,requestId:"51",programId:wallet.publicProgramId,zoneId:"ab".repeat(32),executionAuthorized:false})
                tryCompare(findChild(view,"programFeeCalculationProgress"),"visible",false)
                compare(findChild(view,"providerApprovalHeader").title,"Create token holding")
                verify(!findChild(view,"approvalAppPublisherStatus").visible)
                verify(!findChild(view,"programDecodeStatusText").visible)
                verify(findChild(view,"walletReviewFeeButton").visible)
                verify(!findChild(view,"genericProgramConfirmButton").visible)
                var vp=findChild(view,"providerApprovalViewport")
                tryVerify(function() { return vp.contentHeight <= vp.height + 2 })
                var toggle = findChild(view,"programAdvancedToggle")
                toggle.clicked()
                tryVerify(function(){return !findChild(view,"genericProgramCheckFeeButton").visible})
                toggle.clicked()
                tryVerify(function(){return vp.contentHeight <= vp.height + 2 && vp.contentY === 0})
                findChild(view,"approvalLaterButton").clicked()
                tryVerify(function(){return !view.approvalVisible})
                fakeBackend.approvalTransactionsJson = JSON.stringify([wallet,app])
                tryVerify(function(){return drafts.pending && requests.pending})
                mouseClick(requests)
                tryVerify(function(){return view.approvalVisible})
                compare(view.activeApproval.requestId,"52")
                findChild(view,"approvalLaterButton").clicked()
                tryVerify(function(){return !view.approvalVisible})
                mouseClick(drafts)
                tryVerify(function(){return view.approvalVisible})
                compare(view.activeApproval.requestId,"51")
            } finally {
                view.openedProviderApprovalKey=""
                view.selectedApprovalRequestId=""
                fakeBackend.approvalTransactionsJson="[]"
                fakeBackend.accountId=originalAccount
                fakeBackend.accountKind=originalKind
            }
        }

        function test_emptyDraftsAndRequestsOpenAndIncomingProposalNeedsExplicitReview() {
            fakeBackend.approvalTransactionsJson = "[]"
            fakeBackend.sendPendingTransactionsJson = "[]"
            view.openedProviderApprovalKey = ""
            var drafts = findChild(view, "draftsButton")
            var requests = findChild(view, "pendingProviderApprovalButton")
            tryVerify(function() { return drafts.enabled && requests.enabled })
            compare(drafts.background.color, requests.background.color)
            verify(!drafts.pending && !requests.pending)
            mouseClick(drafts)
            var send = findChild(view, "sendDialog")
            var emptyDrafts = findChild(view, "emptyDraftsDialog")
            tryCompare(emptyDrafts, "opened", true)
            verify(!send.opened)
            compare(findChild(view, "emptyDraftsMessage").text, "No drafts for this account.")
            compare(findChild(view, "emptyDraftsExplanation").text,
                    "Drafts are transactions you've prepared but haven't sent. Review and send them when you're ready.")
            compare(emptyDrafts.width, findChild(view, "emptyRequestsDialog").width)
            verify(!findChild(view, "sendSourceLabel").visible)
            fakeBackend.sendPendingTransactionsJson = JSON.stringify([{requestId: "7",
                accountId: fakeBackend.accountId, status: "pending", signingSource: "software",
                kind: "public_native_transfer", destinationAccountId: sendRecipientId,
                amountLe16Hex: "00010000000000000000000000000000"}])
            var viewDrafts = findChild(view, "emptyDraftsReview")
            tryVerify(function() { return viewDrafts.visible && viewDrafts.enabled })
            mouseClick(viewDrafts)
            tryCompare(emptyDrafts, "opened", false)
            tryVerify(function() { return send.opened && send.requestsMode })
            fakeBackend.sendPendingTransactionsJson = "[]"
            tryCompare(send, "opened", false)
            tryCompare(emptyDrafts, "opened", true)
            mouseClick(findChild(view, "emptyDraftsClose"))
            tryCompare(emptyDrafts, "opened", false)

            mouseClick(requests)
            var empty = findChild(view, "emptyRequestsDialog")
            tryCompare(empty, "opened", true)
            verify(!view.approvalVisible)
            compare(findChild(view, "emptyRequestsMessage").text, "No pending app requests.")
            verify(findChild(view, "emptyRequestsExplanation").text.indexOf("never signs or sends") >= 0)
            var review = findChild(view, "emptyRequestsReview")
            verify(!review.visible)
            fakeBackend.approvalError = "approval_list_failed"
            compare(findChild(view, "emptyRequestsMessage").text, "App requests could not be checked.")
            fakeBackend.approvalError = ""
            fakeBackend.approvalTransactionsJson = JSON.stringify([{
                requestId: "5", accountId: fakeBackend.accountId, destinationAccountId: "22".repeat(32),
                amountLe16Hex: "e8030000000000000000000000000000", type: "public_native_transfer",
                accountKind: "public", moduleName: "app_a", moduleInstance: ""}])
            tryVerify(function() { return review.visible && review.enabled && requests.pending })
            verify(!view.approvalVisible)
            mouseClick(review)
            tryCompare(empty, "opened", false)
            tryVerify(function() { return view.approvalVisible })
            compare(fakeBackend.walletExecutes, 0)
            view.openedProviderApprovalKey = ""
            fakeBackend.approvalTransactionsJson = "[]"
            mouseClick(requests)
            tryCompare(empty, "opened", true)
            view.privacyMode = true
            tryCompare(empty, "opened", false)
            verify(!drafts.enabled && !requests.enabled && !requests.pending)
            view.privacyMode = false
        }

        function test_directCancelClosesAndResumedDraftCancelReturnsToList() {
            for (var i = 0; i < 2; ++i) {
                var send = openReviewedSend("public")
                send.resumedFromDrafts = i === 1
                var calls = fakeBackend.draftCancellationCalls
                clickSendAction(findChild(view, "sendCancelRequestButton"))
                var confirm = findChild(view, "confirmPendingCancellation")
                tryVerify(function() { return confirm.visible && confirm.enabled })
                mouseClick(confirm)
                tryCompare(fakeBackend, "draftCancellationCalls", calls + 1)
                if (i === 0)
                    tryCompare(send, "opened", false)
                else {
                    var empty = findChild(view, "emptyDraftsDialog")
                    tryCompare(empty, "opened", true)
                    empty.close()
                    tryCompare(empty, "opened", false)
                    verify(!send.opened)
                }
                fakeBackend.sendPreparedJson = ""
                fakeBackend.sendFeeReviewJson = ""
            }
        }

        function test_draftAndRequestIndicatorsAreIndependentAndInboxIsPrivateOnly() {
            var drafts = findChild(view, "draftsButton")
            var requests = findChild(view, "pendingProviderApprovalButton")
            var inbox = findChild(view, "privateInboxButton")
            fakeBackend.approvalTransactionsJson = "[]"
            fakeBackend.sendPendingTransactionsJson = JSON.stringify([{requestId: "7",
                accountId: fakeBackend.accountId, status: "pending", outcomeUnknown: true,
                adoptedSourceRequestId: 6, adoptedSourceApp: "app_a", signingSource: "software",
                kind: "public_native_transfer", destinationAccountId: sendRecipientId,
                amountLe16Hex: "00010000000000000000000000000000"}])
            verify(!drafts.pending && !requests.pending && !inbox.visible)
            mouseClick(drafts)
            var send = findChild(view, "sendDialog")
            tryCompare(send, "opened", true)
            var rows = findChild(view, "recoveredPendingRepeater")
            tryCompare(rows, "count", 1)
            verify(findChild(rows.itemAt(0), "draftOrigin").text.indexOf("Adopted from app app_a") >= 0)
            verify(findChild(rows.itemAt(0), "draftStatus").text.indexOf("Unknown outcome") >= 0)
            verify(!findChild(rows.itemAt(0), "resumePendingButton").visible)
            verify(!findChild(rows.itemAt(0), "cancelPendingButton").visible)
            send.close()
            tryCompare(send, "opened", false)
            var record = JSON.parse(fakeBackend.sendPendingTransactionsJson)[0]
            record.outcomeUnknown = false
            fakeBackend.sendPendingTransactionsJson = JSON.stringify([record])
            verify(drafts.pending && !requests.pending)
            view.privacyMode = true
            verify(!drafts.pending && !drafts.enabled && !requests.pending)
            view.privacyMode = false
            fakeBackend.sendPendingTransactionsJson = "[]"
            fakeBackend.accountKind = "private"
            verify(inbox.visible && !inbox.enabled)
            var inboxIcon = findChild(inbox, "fieldActionIcon")
            verify(inboxIcon !== null && inboxIcon.visible)
            compare(inboxIcon.kind, "inbox")
            compare(inboxIcon.width, 14)
            fakeBackend.accountKind = "public"
            verify(!inbox.visible)
        }


        function test_privateClaimActivityNamesTheSelectedAccountsActualRole() {
            var e={kind:"private_receipt",outcome:"applied",amountBaseUnits:"800000",
                actualFee:"5161128",accountId:zerosId,destinationAccountId:zerosId,
                feePayerId:sevensId,txHash:"a".repeat(64),creditKind:"payment"}
            fakeBackend.accountId=sevensId
            fakeBackend.accountKind="public"
            view.activityAllAccounts=false
            compare(view.privateReceiptActivityLabel(e),"Fee paid · private claim")
            verify(view.activityDetail(e).indexOf("Paid 0.005161128 TestToken fee")===0)
            fakeBackend.accountId=zerosId
            fakeBackend.accountKind="private"
            compare(view.privateReceiptActivityLabel(e),"Received · private claim")
            verify(view.activityDetail(e).indexOf("Received 0.0008 TestToken")===0)
            e.creditKind="fee_refund"
            compare(view.privateReceiptActivityLabel(e),"Refund received · private claim")
            fakeBackend.accountId=sevensId
            compare(view.privateReceiptActivityLabel(e),"Fee paid · refund claim")
        }

        function test_privateInboxRefreshesWhenAccountBecomesAvailableAndAlignsActions() {
            var savedRoutes = fakeBackend.releaseRoutesJson
            var routes = JSON.parse(savedRoutes)
            routes.foreignPrivateTransfer = true
            fakeBackend.releaseRoutesJson = JSON.stringify(routes)
            fakeBackend.accountId = zerosId
            fakeBackend.accountKind = "private"
            fakeBackend.accountsJson = JSON.stringify([{accountId:zerosId,accountKind:"private"}])
            fakeBackend.accountBusy = true
            fakeBackend.backgroundSyncInFlight = true
            wait(50)
            fakeBackend.inboxReads = []
            fakeBackend.backgroundSyncInFlight = false // account still reloading
            wait(50)
            compare(fakeBackend.inboxReads.length, 0)
            fakeBackend.accountBusy = false
            tryVerify(function() { return fakeBackend.inboxReads.indexOf(zerosId) >= 0 })
            fakeBackend.privateInboxJson = JSON.stringify({ok:true,accountId:zerosId,messages:[
                {receivingAccount:zerosId,position:"10",status:"pending",amountBaseUnits:"1000000"},
                {receivingAccount:zerosId,position:"11",status:"pending",amountBaseUnits:"800000"}]})
            tryVerify(function() { return view.privateInboxPending })
            var inbox = findChild(view,"privateInboxButton")
            mouseClick(inbox)
            var popup = findChild(view,"privateInboxDialog")
            tryCompare(popup,"opened",true)
            var entries = findChild(view,"privateInboxEntries")
            tryCompare(entries,"count",2)
            var a = findChild(entries.itemAt(0),"privateInboxEntryButton")
            var b = findChild(entries.itemAt(1),"privateInboxEntryButton")
            tryVerify(function() { return a.width > 0 && b.width > 0 && a.parent.width > 0 })
            compare(a.width,b.width)
            compare(a.mapToItem(popup.contentItem,a.width,0).x,b.mapToItem(popup.contentItem,b.width,0).x)
            compare(a.x+a.width,a.parent.width)
            compare(b.x+b.width,b.parent.width)
            fakeBackend.privateInboxJson = JSON.stringify({ok:true,accountId:zerosId,messages:[
                {receivingAccount:zerosId,position:"10",status:"pending",amountBaseUnits:"1000000",creditKind:"fee_refund"},
                {receivingAccount:zerosId,position:"11",status:"pending",amountBaseUnits:"800000",creditKind:"payment"}]})
            popup.chooseEntry("10")
            verify(popup.selectedRefund)
            popup.backToList()
            // Applied claims disappear from pending Inbox without deleting
            // their verified receipt history; remaining payment stays visible.
            fakeBackend.privateInboxJson = JSON.stringify({ok:true,accountId:zerosId,messages:[
                {receivingAccount:zerosId,position:"10",status:"included",amountBaseUnits:"1000000"},
                {receivingAccount:zerosId,position:"11",status:"pending",amountBaseUnits:"800000"}]})
            tryCompare(entries,"count",1)
            verify(view.privateInboxPending)
            fakeBackend.privateInboxJson = JSON.stringify({ok:true,accountId:zerosId,messages:[
                {receivingAccount:zerosId,position:"10",status:"included",amountBaseUnits:"1000000"},
                {receivingAccount:zerosId,position:"11",status:"included",amountBaseUnits:"800000"}]})
            tryCompare(entries,"count",0)
            verify(!view.privateInboxPending)
            popup.close()
            fakeBackend.releaseRoutesJson = savedRoutes
        }

        function test_privateInboxOpeningAndRefreshHideStaleRowsBehindCompactSpinner() {
            var savedRoutes=fakeBackend.releaseRoutesJson,routes=JSON.parse(savedRoutes)
            routes.foreignPrivateTransfer=true;fakeBackend.releaseRoutesJson=JSON.stringify(routes)
            fakeBackend.accountKind="private";fakeBackend.accountId=zerosId
            fakeBackend.accountsJson=JSON.stringify([{accountId:zerosId,accountKind:"private"}])
            fakeBackend.privateInboxJson=JSON.stringify({ok:true,accountId:zerosId,messages:[
                {receivingAccount:zerosId,position:"10",status:"pending",amountBaseUnits:"1000"}]})
            var inbox=findChild(view,"privateInboxButton"),popup=findChild(view,"privateInboxDialog")
            try {
                tryVerify(function(){return view.privateInboxPending})
                // A stale local list must never light the current pending badge.
                fakeBackend.privateSyncState="failed"
                verify(!view.privateInboxPending)
                var staleReads=fakeBackend.inboxReads.length
                view.refreshPrivateInbox()
                compare(fakeBackend.inboxReads.length,staleReads)
                fakeBackend.privateSyncState="synced"
                fakeBackend.privateInboxRefreshPending=true
                mouseClick(inbox);tryCompare(popup,"opened",true)
                verify(findChild(popup,"privateInboxCheckingView").visible)
                verify(findChild(popup,"privateInboxCheckingSpinner").running)
                verify(!findChild(popup,"privateInboxReadyView").visible)
                verify(!findChild(popup,"privateInboxFooter").visible)
                verify(popup.width<=300)
                fakeBackend.privateInboxBusy=true;fakeBackend.privateInboxRefreshPending=false
                verify(!findChild(popup,"privateInboxList").visible)
                fakeBackend.privateInboxJson=JSON.stringify({ok:true,accountId:zerosId,messages:[]})
                fakeBackend.privateInboxBusy=false
                tryVerify(function(){return findChild(popup,"privateInboxReadyView").visible})
                verify(!view.privateInboxPending)
                verify(findChild(popup,"privateInboxMessage").text.indexOf("No pending")>=0)
                // Explicit Refresh uses the same state, no click/claim possible during discovery.
                var before=fakeBackend.inboxReads.length
                findChild(popup,"privateInboxRefresh").clicked()
                compare(fakeBackend.inboxReads.length,before+1)
                fakeBackend.privateInboxBusy=true
                verify(findChild(popup,"privateInboxCheckingView").visible)
                verify(!findChild(popup,"privateInboxFooter").visible)
                fakeBackend.privateInboxJson=JSON.stringify({ok:false,accountId:zerosId})
                fakeBackend.privateInboxBusy=false
                tryVerify(function(){return findChild(popup,"privateInboxReadyView").visible})
                verify(findChild(popup,"privateInboxMessage").text.indexOf("could not be checked")>=0)
                verify(!view.privateInboxPending)
            } finally {
                fakeBackend.privateInboxBusy=false;fakeBackend.privateInboxRefreshPending=false
                popup.close();fakeBackend.releaseRoutesJson=savedRoutes
            }
        }

        function test_privateInboxOpenDuringCatchupDoesNotPauseOrDiscover() {
            var savedRoutes=fakeBackend.releaseRoutesJson,routes=JSON.parse(savedRoutes)
            routes.foreignPrivateTransfer=true;fakeBackend.releaseRoutesJson=JSON.stringify(routes)
            fakeBackend.accountKind="private";fakeBackend.accountId=zerosId
            fakeBackend.accountsJson=JSON.stringify([{accountId:zerosId,accountKind:"private"}])
            fakeBackend.privateSyncState="syncing"
            fakeBackend.privateScanProgressJson=JSON.stringify({scannedBlock:100,targetBlock:200})
            fakeBackend.privateInboxJson=JSON.stringify({ok:true,accountId:zerosId,messages:[
                {receivingAccount:zerosId,position:"10",status:"pending",amountBaseUnits:"1000"}]})
            var popup=findChild(view,"privateInboxDialog")
            try {
                wait(50)
                var reads=fakeBackend.inboxReads.length
                mouseClick(findChild(view,"privateInboxButton"));tryCompare(popup,"opened",true)
                verify(!fakeBackend.foregroundActive)
                verify(!view.privateInboxPending)
                verify(!popup.checkingList)
                verify(findChild(popup,"privateInboxClose").enabled)
                verify(findChild(popup,"privateInboxMessage").text.indexOf("Catching up")>=0)
                compare(fakeBackend.inboxReads.length,reads)
                popup.chooseEntry("10");compare(popup.selectedPosition,"")
                fakeBackend.privateSyncState="synced"
                fakeBackend.privateInboxJson=JSON.stringify({ok:true,accountId:zerosId,messages:[]})
                tryVerify(function(){ return fakeBackend.foregroundActive })
                verify(!popup.catchupListOnly)
            } finally {
                popup.close()
                fakeBackend.privateSyncState=""
                fakeBackend.privateScanProgressJson=""
                fakeBackend.releaseRoutesJson=savedRoutes
            }
        }

        function test_privateReceiptPublishedPrecisionWithoutActivityKind() {
            var oldZone=fakeBackend.zoneBindingJson
            var zone="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"
            var program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
            var definition="044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8"
            var credit={creditKind:"token",tokenDefinition:definition,tokenProgram:program,
                amountBaseUnits:"10000000000000000",symbol:"TKNB",decimals:9}
            try {
                fakeBackend.zoneBindingJson=JSON.stringify({zoneId:zone,pendingReopen:false})
                compare(view.receiptAmount(credit),"0.01 TKNA")
                credit.amountBaseUnits="10000000000000001"
                compare(view.receiptAmount(credit),"0.010000000000000001 TKNA")
                credit.tokenDefinition="69f1cc53f040cac4e131e9e5ede5c70e7159fb1c6fb475f4ec6bd6561d85db9c"
                compare(view.receiptAmount(credit),"0.010000000000000001 TKNB")
                credit.tokenDefinition="ff".repeat(32)
                compare(view.receiptAmount(credit),"Token amount · precision unavailable")
                credit.kind="private_receipt"
                compare(view.activityRawTokenAmount(credit),"10000000000000001")
                credit.tokenDefinition=definition;credit.tokenProgram="fe".repeat(32)
                compare(view.receiptAmount(credit),"Token amount · precision unavailable")
                credit.tokenProgram=program;credit.zoneId="ee".repeat(32)
                compare(view.receiptAmount(credit),"Token amount · precision unavailable")
                delete credit.zoneId
                fakeBackend.zoneBindingJson=JSON.stringify({zoneId:zone,pendingReopen:true})
                compare(view.receiptAmount(credit),"Token amount · precision unavailable")
                fakeBackend.zoneBindingJson=JSON.stringify({zoneId:"ff".repeat(32),pendingReopen:false})
                compare(view.receiptAmount(credit),"Token amount · precision unavailable")
                fakeBackend.zoneBindingJson=JSON.stringify({zoneId:zone,pendingReopen:false})
                credit.amountBaseUnits="340282366920938463463374607431768211456"
                compare(view.receiptAmount(credit),"Token amount unavailable")
                compare(view.receiptAmount({creditKind:"payment",amountBaseUnits:"1000000000"}),"1 TestToken")
            } finally {
                fakeBackend.zoneBindingJson=oldZone
            }
        }

        function test_knownTokenInboxAndReviewShowPublishedAmountNotRaw() {
            var oldZone=fakeBackend.zoneBindingJson, oldRoutes=fakeBackend.releaseRoutesJson
            var zone="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"
            var program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
            var def="044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8"
            var routes=JSON.parse(oldRoutes);routes.foreignPrivateTransfer=true
            var credit={receivingAccount:zerosId,position:"57",status:"pending",amountBaseUnits:"10000000000000000",
                creditKind:"token",tokenDefinition:def,tokenProgram:program,publicationCommitment:"ac".repeat(32)}
            fakeBackend.zoneBindingJson=JSON.stringify({zoneId:zone,pendingReopen:false})
            fakeBackend.releaseRoutesJson=JSON.stringify(routes)
            fakeBackend.walletExecutionAvailable=true
            fakeBackend.accountId=zerosId;fakeBackend.accountKind="private"
            fakeBackend.accountsJson=JSON.stringify([{accountId:zerosId,accountKind:"private",name:"Private"},
                {accountId:sevensId,accountKind:"public",name:"Public"}])
            fakeBackend.privateInboxJson=JSON.stringify({ok:true,accountId:zerosId,messages:[credit]})
            var popup=findChild(view,"privateInboxDialog")
            try {
                mouseClick(findChild(view,"privateInboxButton"));tryCompare(popup,"opened",true)
                var entries=findChild(popup,"privateInboxEntries");tryCompare(entries,"count",1)
                compare(findChild(entries.itemAt(0),"privateInboxEntryAmount").text,"0.01 TKNA")
                var entryAction=findChild(entries.itemAt(0),"privateInboxEntryButton")
                compare(entryAction.visualRole,"primary")
                compare(entryAction.background.color,Qt.color("#52D2F1"))
                fakeBackend.privateReceiptBusy=true
                tryVerify(function(){return !entryAction.enabled})
                compare(entryAction.background.color,Qt.color("#172C43"))
                fakeBackend.privateReceiptBusy=false
                credit.reviewUnverified=true
                fakeBackend.privateInboxJson=JSON.stringify({ok:true,accountId:zerosId,messages:[credit]})
                tryCompare(findChild(entries.itemAt(0),"privateInboxEntryButton"),"visualRole","secondary")
                delete credit.reviewUnverified
                fakeBackend.privateInboxJson=JSON.stringify({ok:true,accountId:zerosId,messages:[credit]})
                tryCompare(findChild(entries.itemAt(0),"privateInboxEntryButton"),"visualRole","primary")
                popup.chooseEntry("57")
                compare(findChild(popup,"privateReceiptAmountDisplay").text,"0.01 TKNA")
                var exact=findChild(popup,"privateReceiptExactTokenAmount")
                verify(!exact.visible)
                fakeBackend.privateReceiptReviewJson=JSON.stringify({ok:true,accountId:zerosId,position:"57",
                    payerId:sevensId,bufferPercent:"10",feeAtHead:"1000",reserveAtHead:"1000",maxFee:"1100",
                    amountBaseUnits:credit.amountBaseUnits,approvalDigest:"test",creditKind:"token",
                    tokenDefinition:def,tokenProgram:program,publicationCommitment:credit.publicationCommitment,
                    tokenTrust:{mutable:true,image:"f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170"}})
                var confirm=findChild(popup,"privateReceiptClaimButton")
                tryVerify(function(){return confirm.visible && confirm.enabled})
                compare(findChild(popup,"privateReceiptAmountDisplay").text,"0.01 TKNA")
                verify(!exact.visible)
                findChild(popup,"receiptGasToggle").checked=true
                tryVerify(function(){return exact.visible})
                compare(exact.text,"Exact token amount · 10000000000000000 raw units")
                verify(confirm.enabled)
            } finally {
                popup.close()
                fakeBackend.privateReceiptReviewJson=""
                fakeBackend.zoneBindingJson=oldZone
                fakeBackend.releaseRoutesJson=oldRoutes
            }
        }

        function test_privateReceiptReviewDiagnosticsAndUnknownLock() {
            var oldRoutes=fakeBackend.releaseRoutesJson,routes=JSON.parse(oldRoutes)
            routes.foreignPrivateTransfer=true;fakeBackend.releaseRoutesJson=JSON.stringify(routes)
            fakeBackend.walletExecutionAvailable=true
            fakeBackend.accountId=zerosId;fakeBackend.accountKind="private"
            fakeBackend.accountsJson=JSON.stringify([{accountId:zerosId,accountKind:"private"},
                {accountId:sevensId,accountKind:"public"}])
            var credit={receivingAccount:zerosId,position:"57",status:"pending",amountBaseUnits:"10000000000000000",
                creditKind:"token",tokenDefinition:"aa".repeat(32),
                tokenProgram:"d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9",
                publicationCommitment:"ac".repeat(32)}
            fakeBackend.privateInboxJson=JSON.stringify({ok:true,accountId:zerosId,messages:[credit]})
            var popup=findChild(view,"privateInboxDialog")
            try {
                mouseClick(findChild(view,"privateInboxButton"));tryCompare(popup,"opened",true);popup.chooseEntry("57")
                var check=findChild(popup,"privateReceiptCheckFeeButton"),err=findChild(popup,"privateReceiptReviewError")
                var refresh=findChild(popup,"privateReceiptRefreshReviewStatus")
                fakeBackend.privateReceiptReviewJson=JSON.stringify({ok:false,accountId:zerosId,position:"57",
                    code:"token_receipt_head_changed",reviewOutcome:"not_sent"})
                tryVerify(function(){return err.visible && check.visible})
                verify(err.text.indexOf("network advanced")>=0 && err.text.indexOf("Nothing submitted")>=0)
                fakeBackend.privateReceiptReviewJson=JSON.stringify({ok:false,accountId:zerosId,position:"57",
                    code:"receipt_review_transport_unavailable",reviewOutcome:"indeterminate"})
                tryVerify(function(){return refresh.visible && !check.visible})
                verify(err.text.indexOf("did not return")>=0 && err.text.indexOf("Nothing submitted")<0)
                var reads=fakeBackend.inboxReads.length;refresh.clicked()
                compare(fakeBackend.inboxReads.length,reads+1)
                credit.reviewUnverified=true
                fakeBackend.privateInboxJson=JSON.stringify({ok:true,accountId:zerosId,messages:[credit]})
                fakeBackend.privateReceiptReviewJson=""
                tryVerify(function(){return refresh.visible && !check.visible})
                verify(!findChild(popup,"privateReceiptClaimButton").visible)
                delete credit.reviewUnverified
                fakeBackend.privateInboxJson=JSON.stringify({ok:true,accountId:zerosId,messages:[credit]})
                tryVerify(function(){return check.visible && !refresh.visible})
            } finally {
                popup.close();fakeBackend.privateReceiptReviewJson=""
                fakeBackend.releaseRoutesJson=oldRoutes
            }
        }

        function test_privateTokenInboxRequiresExactTokenReview() {
            var savedRoutes=fakeBackend.releaseRoutesJson
            var routes=JSON.parse(savedRoutes);routes.foreignPrivateTransfer=true
            fakeBackend.releaseRoutesJson=JSON.stringify(routes)
            fakeBackend.walletExecutionAvailable=true
            fakeBackend.accountId=zerosId;fakeBackend.accountKind="private"
            fakeBackend.accountsJson=JSON.stringify([{accountId:zerosId,accountKind:"private",name:"Private"},
                {accountId:sevensId,accountKind:"public",name:"Public"}])
            var def="aa".repeat(32), program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
            var credit={receivingAccount:zerosId,position:"9007199254740993",status:"pending",amountBaseUnits:"5",
                creditKind:"token",tokenDefinition:def,tokenProgram:program,publicationCommitment:"ac".repeat(32)}
            fakeBackend.privateInboxJson=JSON.stringify({ok:true,accountId:zerosId,messages:[credit]})
            var inbox=findChild(view,"privateInboxButton")
            tryVerify(function(){return inbox.visible && inbox.enabled})
            mouseClick(inbox)
            var popup=findChild(view,"privateInboxDialog")
            tryCompare(popup,"opened",true)
            popup.chooseEntry("9007199254740993")
            compare(view.receiptAmount(credit),"Token amount · precision unavailable")
            var review={ok:true,accountId:zerosId,position:"9007199254740993",payerId:sevensId,bufferPercent:"10",
                feeAtHead:"1000",reserveAtHead:"1000",maxFee:"1100",amountBaseUnits:"5",approvalDigest:"test",
                creditKind:"token",tokenDefinition:def,tokenProgram:program,publicationCommitment:credit.publicationCommitment,
                tokenTrust:{mutable:true,image:"ff".repeat(32)}}
            fakeBackend.privateReceiptReviewJson=JSON.stringify(review)
            var confirm=findChild(view,"privateReceiptClaimButton")
            tryCompare(confirm,"visible",true)
            compare(confirm.text,"Confirm token claim")
            verify(findChild(view,"tokenReceiptTrustDisclosure").text.indexOf("binds the reviewed program image")>=0)
            review.tokenDefinition="bb".repeat(32);fakeBackend.privateReceiptReviewJson=JSON.stringify(review)
            tryCompare(confirm,"visible",false)
            review.tokenDefinition=def;review.amountBaseUnits="6";fakeBackend.privateReceiptReviewJson=JSON.stringify(review)
            tryCompare(confirm,"visible",false)
            review.amountBaseUnits="5";review.publicationCommitment="bc".repeat(32)
            fakeBackend.privateReceiptReviewJson=JSON.stringify(review)
            tryCompare(confirm,"visible",false)
            review.publicationCommitment=credit.publicationCommitment
            fakeBackend.privateReceiptReviewJson=JSON.stringify(review)
            tryCompare(confirm,"visible",true)
            verify(!confirm.enabled)
            verify(!findChild(view,"privateReceiptExactTokenAmount").visible)
            findChild(view,"receiptGasToggle").checked=true
            tryVerify(function(){return confirm.visible && confirm.enabled})
            compare(findChild(view,"privateReceiptExactTokenAmount").text,"Exact token amount · 5 raw units")
            confirm.clicked();tryCompare(findChild(view,"pendingProgramActivity"),"visible",true)
            verify(!popup.modal && popup.opacity===0 && !view.accountControlsEnabled)
            verify(findChild(view,"pendingProgramDetail").text.indexOf("Token claim · Token amount · precision unavailable")>=0)
            var tx="ef".repeat(32)
            fakeBackend.privateReceiptBusy=false;fakeBackend.privateReceiptReviewJson=""
            fakeBackend.privateReceiptOutcomeJson=JSON.stringify({accountId:zerosId,position:"9007199254740993",state:"submitted",code:"",txHash:tx})
            var pending={requestId:"receipt:9007199254740993",receiptPosition:"9007199254740993",kind:"private_receipt",outcome:"submitted",
                accountId:zerosId,destinationAccountId:zerosId,feePayerId:sevensId,creditKind:"token",tokenDefinition:def,tokenProgram:program,
                amountBaseUnits:"5",txHash:"ee".repeat(32),pollable:false,receiptPollable:true}
            fakeBackend.walletTransactionsJson=JSON.stringify([pending])
            wait(50);verify(popup.opened && !popup.modal)
            pending.txHash=tx;fakeBackend.walletTransactionsJson=JSON.stringify([pending])
            tryCompare(popup,"opened",false);tryCompare(findChild(view,"pendingProgramActivity"),"visible",false)
            compare(view.visibleActivityEntries.length,1)
            compare(view.visibleActivityEntries[0].outcome,"submitted")
            var list=findChild(view,"activityList")
            tryCompare(list,"count",1)
            tryVerify(function(){return list.itemAtIndex(0)!==null})
            var activityCheck=findChild(list.itemAtIndex(0),"activityCheckStatus")
            tryVerify(function(){return activityCheck.visible && activityCheck.enabled})
            var checks=fakeBackend.receiptChecks.length
            activityCheck.clicked()
            compare(fakeBackend.receiptChecks.length,checks+1)
            compare(fakeBackend.receiptChecks[checks],[zerosId,"9007199254740993"])
            compare(fakeBackend.polledRequest,"")
            fakeBackend.accountId=sevensId;fakeBackend.accountKind="public"
            compare(view.visibleActivityEntries.length,1)
            compare(view.activityHeadlineAmount(pending),"")
            tryVerify(function(){return !findChild(list.itemAtIndex(0),"activityCheckStatus").visible})
            pending.outcome="applied";pending.receiptPollable=false;pending.actualFee="1";pending.reportedRefund="0"
            fakeBackend.walletTransactionsJson=JSON.stringify([pending])
            compare(view.visibleActivityEntries.length,1)
            compare(view.visibleActivityEntries[0].outcome,"applied")
            fakeBackend.walletTransactionsJson="[]"
            popup.close()
            fakeBackend.releaseRoutesJson=savedRoutes
        }

        function test_privateInboxScopedReviewClaimAndCheck() {
            var savedRoutes = fakeBackend.releaseRoutesJson
            var routes = JSON.parse(savedRoutes)
            routes.foreignPrivateTransfer = true
            fakeBackend.releaseRoutesJson = JSON.stringify(routes)
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.accountId = zerosId
            fakeBackend.accountKind = "private"
            fakeBackend.accountsJson = JSON.stringify([{accountId: zerosId,accountKind:"private",name:"Private account 1"},
                {accountId: sevensId,accountKind:"public",name:"Public account 1"}])
            var inbox = findChild(view,"privateInboxButton")
            tryVerify(function() { return inbox.visible && inbox.enabled })
            fakeBackend.privateInboxJson = JSON.stringify({ok:true,accountId:sevensId,messages:[
                {receivingAccount:sevensId,position:"12",status:"pending",amountBaseUnits:"1000000"}]})
            verify(!view.privateInboxPending)
            fakeBackend.privateInboxJson = JSON.stringify({ok:true,accountId:zerosId,messages:[
                {receivingAccount:zerosId,position:"9007199254740993",status:"pending",amountBaseUnits:"1000000"}]})
            tryVerify(function() { return view.privateInboxPending })
            mouseClick(inbox)
            var popup = findChild(view,"privateInboxDialog")
            tryCompare(popup,"opened",true)
            popup.chooseEntry("9007199254740993")
            compare(popup.payerId, sevensId) // sole public account selected explicitly
            var payers = findChild(view,"privateReceiptPayers")
            tryCompare(payers,"count",1)
            var payer = payers.itemAt(0)
            tryVerify(function() { return payer.visible && payer.selectedPayer })
            verify(payer.text.indexOf("✓") === 0)
            var checkFee = findChild(view,"privateReceiptCheckFeeButton")
            tryVerify(function() { return checkFee.visible && checkFee.enabled })
            mouseClick(checkFee)
            compare(fakeBackend.receiptReviews.length,1)
            compare(fakeBackend.receiptClaims.length,0)
            fakeBackend.privateReceiptReviewJson = JSON.stringify({ok:true,accountId:zerosId,position:"9007199254740993",
                estimatedGas:{execution:"409764",storage:"1234"},
                payerId:sevensId,bufferPercent:"10",feeAtHead:"1000",reserveAtHead:"1000",maxFee:"1100",amountBaseUnits:"1000000",approvalDigest:"test"})
            var receiptGas=findChild(view,"receiptGas")
            verify(!receiptGas.visible)
            verify(!findChild(view,"privateReceiptFeeBuffer").visible)
            verify(!findChild(view,"privateReceiptAdvancedTerms").visible)
            compare(findChild(view,"privateReceiptMaximum").text,
                "Maximum debit (public payer): 0.0000011 TestToken")
            var receiptScroll = findChild(view,"privateInboxScroll")
            tryVerify(function() { return receiptScroll.contentHeight <= receiptScroll.availableHeight + 1 })
            var toggle=findChild(view,"receiptGasToggle")
            tryCompare(toggle,"visible",true)
            toggle.checked=true
            tryCompare(findChild(receiptGas,"gas_execution"),"text","409,764")
            verify(findChild(view,"privateReceiptAdvancedTerms").visible)
            verify(findChild(view,"privateReceiptAdvancedTerms").text.indexOf("Reviewed reserve") >= 0)
            toggle.checked=false
            var confirm = findChild(view,"privateReceiptClaimButton")
            tryVerify(function() { return confirm.visible && confirm.enabled })
            wait(100)
            mouseClick(confirm)
            compare(fakeBackend.receiptClaims,[[zerosId,"9007199254740993","test"]])
            tryCompare(findChild(view,"pendingProgramActivity"),"visible",true)
            verify(!popup.modal && popup.opacity===0 && !view.accountControlsEnabled)
            verify(findChild(view,"pendingProgramDetail").text.indexOf("Private payment claim")>=0)
            fakeBackend.privateReceiptBusy=false
            fakeBackend.privateReceiptReviewJson = ""
            fakeBackend.privateReceiptOutcomeJson = JSON.stringify({accountId:zerosId,position:"9007199254740993",state:"indeterminate"})
            var status = findChild(view,"privateReceiptCheckStatus")
            tryVerify(function() { return status.visible && status.enabled && !confirm.visible })
            mouseClick(status)
            compare(fakeBackend.receiptChecks.length,1)
            view.privacyMode = true
            tryCompare(popup,"opened",false)
            verify(!view.privateInboxPending)
            view.privacyMode = false
            fakeBackend.releaseRoutesJson = savedRoutes
        }

        function test_fieldThemeTokensDriveControls() {
            // Fallback tokens from the Basecamp "Field" palette, shipped by
            // the app itself.
            compare(view.color, Qt.color("#060B15"))
            compare(view.primary, Qt.color("#E6F3FA"))
            compare(view.cyan, Qt.color("#52D2F1"))
            fakeBackend.approvalTransactionsJson = "[]"
            view.openedProviderApprovalKey = ""
            var send = findChild(view, "sendButton")
            var requests = findChild(view, "pendingProviderApprovalButton")
            tryVerify(function() { return send.enabled })
            // Primary: cyan with dark text.
            compare(send.background.color, Qt.color("#52D2F1"))
            compare(findChild(view, "sendButtonLabel").color, Qt.color("#060B15"))
            // Requests empty: available, neutral, readable.
            tryVerify(function() { return requests.enabled && !requests.pending })
            verify(send.background.color !== requests.background.color)
            compare(requests.background.color, Qt.color("#080F1B"))
            // Requests pending: active like Send, violet dot.
            fakeBackend.approvalTransactionsJson = JSON.stringify([{
                requestId: "6", accountId: fakeBackend.accountId, destinationAccountId: "22".repeat(32),
                amountLe16Hex: "e8030000000000000000000000000000", type: "public_native_transfer",
                accountKind: "public", moduleName: "app_a", moduleInstance: ""}])
            tryVerify(function() { return requests.enabled })
            compare(requests.background.color, Qt.color("#52D2F1"))
            var dot = findChild(requests, "pendingRequestDot")
            verify(dot.visible)
            compare(dot.color, Qt.color("#9A80F0"))
            fakeBackend.approvalTransactionsJson = "[]"
            tryVerify(function() { return requests.enabled && !requests.pending })
            // Dialogs are navy, inputs dark, never default white.
            var send2 = findChild(view, "sendDialog")
            compare(send2.background.color, Qt.color("#0A1525"))
            var cap = findChild(view, "sendAmountField")
            compare(cap.background.color, Qt.color("#080F1B"))
            verify(cap.background.color !== Qt.color("#ffffff"))
            // Status colors.
            compare(findChild(view, "activityUnknownOutcomeText").parent.border.color, Qt.color("#F2CB85"))
        }

        function test_walletSwitchRestartIsExplainedBeforeSwitching() {
            var selector = findChild(view, "activeWalletSelector")
            var menu = findChild(view, "walletMenu")
            mouseClick(selector)
            tryCompare(menu, "opened", true)
            var note = findChild(menu, "walletSwitchRestartNote")
            verify(note.visible && !note.enabled)
            compare(note.text, "One wallet per session: opening another wallet needs a restart")
            compare(findChild(menu, "manageWalletsMenuItem").text, "Switch or manage wallets…")
            // The note comes before the action.
            verify(note.mapToItem(menu.contentItem, 0, 0).y
                   < findChild(menu, "manageWalletsMenuItem").mapToItem(menu.contentItem, 0, 0).y)
            mouseClick(findChild(menu, "manageWalletsMenuItem"))
            tryCompare(view, "walletHomeVisible", true)
            // On the wallet list the restart is explained up front.
            var explanation = findChild(view, "walletSwitchExplanation")
            tryVerify(function() { return explanation.visible })
            verify(explanation.text.indexOf("Restart Field Wallet") >= 0)
            view.walletHomeVisible = false
        }

        function test_activityIsAccountScopedWithScopedWarnings() {
            var mine = activityEntry(1, "included", "", false)
            var incoming = activityEntry(2, "submitted", "", false)
            incoming.accountId = "33".repeat(32)
            incoming.destinationAccountId = fakeBackend.accountId
            var other = activityEntry(3, "indeterminate", "", false)
            other.accountId = "44".repeat(32)
            fakeBackend.walletTransactionsJson = JSON.stringify([mine, incoming, other])
            var list = findChild(view, "activityList")
            var toggle = findChild(view, "activityScopeToggle")
            try {
                // This account: its own outgoing and known incoming requests.
                tryCompare(list, "count", 2)
                var thisAccount = findChild(toggle, "activityScopeThisAccount")
                var allAccounts = findChild(toggle, "activityScopeAllAccounts")
                verify(thisAccount.selected && thisAccount.Accessible.checked)
                verify(!allAccounts.selected)
                // An unrelated account must not inherit the warning.
                tryVerify(function() { return !findChild(view, "activityUnknownOutcomeBanner").visible })
                mouseClick(allAccounts)
                tryCompare(list, "count", 3)
                verify(!findChild(view, "activityUnknownOutcomeBanner").visible)
                compare(activityStatusTexts()[0], "Unknown outcome · do not resend")
                verify(allAccounts.selected && allAccounts.Accessible.checked && !thisAccount.selected)
                mouseClick(thisAccount)
                tryCompare(list, "count", 2)
                // An account with no requests says so, without inventing any.
                fakeBackend.walletTransactionsJson = JSON.stringify([other])
                tryCompare(list, "count", 0)
                verify(!findChild(view, "activityUnknownOutcomeBanner").visible)
                // A verified payer or owned recipient is an involved account.
                other.feePayerId = fakeBackend.accountId
                other.initialFeeCheckUnverified = true
                fakeBackend.walletTransactionsJson = JSON.stringify([other])
                tryCompare(list, "count", 1)
                verify(!findChild(view, "activityUnknownOutcomeBanner").visible)
                compare(activityStatusTexts()[0], "Fee check unverified · do not retry")
                delete other.feePayerId
                other.destinationAccountId = fakeBackend.accountId
                other.kind = "private_to_public_native_transfer"
                fakeBackend.walletTransactionsJson = JSON.stringify([other])
                tryCompare(list, "count", 1)
                verify(!findChild(view, "activityUnknownOutcomeBanner").visible)
                compare(activityStatusTexts()[0], "Fee check unverified · do not retry")
                other.kind = "private_to_foreign_private_native_transfer"
                fakeBackend.walletTransactionsJson = JSON.stringify([other])
                tryCompare(list, "count", 0)
                verify(!findChild(view, "activityUnknownOutcomeBanner").visible)
                other.feePayerScopeUnknown = true
                fakeBackend.walletTransactionsJson = JSON.stringify([other])
                tryCompare(list, "count", 0)
                verify(findChild(view, "activityUnknownOutcomeBanner").visible)
                verify(findChild(view, "activityUnknownOutcomeText").text.indexOf("account scope is unavailable") >= 0)
                delete other.feePayerScopeUnknown
                delete other.kind
                fakeBackend.walletTransactionsJson = JSON.stringify([other])
                tryCompare(list, "count", 0)
                verify(findChild(view, "activityUnknownOutcomeBanner").visible)
                verify(findChild(view, "activityUnknownOutcomeText").text.indexOf("account scope is unavailable") >= 0)
                var empty = findChild(view, "activityEmpty")
                verify(empty.visible)
                verify(empty.text.indexOf("No requests for this account") === 0)
                mouseClick(allAccounts)
                tryCompare(list, "count", 1)
                verify(!findChild(view, "activityUnknownOutcomeBanner").visible)
                compare(activityStatusTexts()[0], "Fee check unverified · do not retry")
                mouseClick(thisAccount)
                tryCompare(list, "count", 0)
                verify(findChild(view, "activityUnknownOutcomeBanner").visible)
                // Private selected source or owned private destination remains involved.
                fakeBackend.accountKind = "private"
                fakeBackend.accountId = "44".repeat(32)
                other.kind = "private_to_public_native_transfer"
                fakeBackend.walletTransactionsJson = JSON.stringify([other])
                tryCompare(list, "count", 1)
                verify(!findChild(view, "activityUnknownOutcomeBanner").visible)
                compare(activityStatusTexts()[0], "Fee check unverified · do not retry")
                fakeBackend.accountId = "55".repeat(32)
                other.kind = "public_to_owned_private_native_transfer"
                other.destinationAccountId = fakeBackend.accountId
                fakeBackend.walletTransactionsJson = JSON.stringify([other])
                tryCompare(list, "count", 1)
                verify(!findChild(view, "activityUnknownOutcomeBanner").visible)
                compare(activityStatusTexts()[0], "Fee check unverified · do not retry")
            } finally {
                view.activityAllAccounts = false
                fakeBackend.walletTransactionsJson = "[]"
            }
        }

        function test_activityAmountsAlignWithAndWithoutStatusAction() {
            var pending = activityEntry(1, "included", "ab".repeat(32), true)
            var applied = activityEntry(2, "applied", "cd".repeat(32), false)
            fakeBackend.walletTransactionsJson = JSON.stringify([pending, applied])
            var list = findChild(view, "activityList")
            try {
                tryCompare(list,"count",2)
                tryVerify(function() {
                    var first=list.itemAtIndex(0), second=list.itemAtIndex(1)
                    if(!first || !second) return false
                    var a=findChild(first,"activityHeadlineAmount"),b=findChild(second,"activityHeadlineAmount")
                    var check=findChild(first,"activityCheckStatus")
                    var status=findChild(first,"activityStatus")
                    if(!a || !b || !check || !check.visible || !status) return false
                    var ar=a.mapToItem(list,a.width,0),br=b.mapToItem(list,b.width,0)
                    var cr=check.mapToItem(list,check.width,0),sr=status.mapToItem(list,0,0)
                    return Math.abs(ar.x-br.x)<2 && Math.abs(cr.x-ar.x)<2 && cr.y>=ar.y+a.height-1 && Math.abs(cr.y-sr.y)<20
                })
            } finally { fakeBackend.walletTransactionsJson="[]" }
        }

        function test_activityCopiesExactHashAndOfficialExplorerLinkOnly() {
            var h = "ab".repeat(32)
            var reported = activityEntry(1, "included", h, true)
            var possible = activityEntry(2, "indeterminate", "", false)
            possible.unverifiedTxHash = "cd".repeat(32)
            var none = activityEntry(3, "pending", "", false)
            fakeBackend.walletTransactionsJson = JSON.stringify([reported, possible, none])
            var list = findChild(view, "activityList")
            try {
                tryCompare(list, "count", 3)
                function row(id) {
                    for (var i = 0; i < list.count; ++i) {
                        list.positionViewAtIndex(i, ListView.Contain)
                        var item = list.itemAtIndex(i)
                        if (item && item.modelData.requestId === id)
                            return item
                    }
                    return null
                }
                // No verified official zone: hash copy only, no link.
                fakeBackend.explorerTransactionPrefix = ""
                var r = row("1")
                verify(findChild(r, "activityHashActions").visible)
                verify(!findChild(r, "activityCopyExplorerLink").visible)
                // (the row may be scrolled out of the dashboard viewport)
                findChild(r, "activityCopyHashMouse").clicked({x: 1, y: 1})
                compare(view.copiedActivityKey, "hash:1")
                compare(findChild(r, "activityCopyHash").text, "Hash copied")
                // Verified official zone: the exact link, no 0x prefix.
                fakeBackend.explorerTransactionPrefix = "https://explorer.testnet.lez.logos.co/transaction/"
                tryVerify(function() { return findChild(r, "activityCopyExplorerLink").visible })
                compare(view.explorerLink(h), "https://explorer.testnet.lez.logos.co/transaction/" + h)
                var actionRow = findChild(r, "activityActionRow")
                var copyHash = findChild(r, "activityCopyHash")
                var copyLink = findChild(r, "activityCopyExplorerLink")
                var advanced = findChild(r, "activityGasToggle")
                verify(advanced.visible)
                tryVerify(function() {
                    var hPos = copyHash.mapToItem(actionRow, 0, 0)
                    var lPos = copyLink.mapToItem(actionRow, 0, 0)
                    var aPos = advanced.mapToItem(actionRow, 0, 0)
                    return Math.abs(hPos.y - lPos.y) < 2
                        && Math.abs(hPos.y - aPos.y) < 2
                        && aPos.x >= lPos.x + copyLink.width
                        && aPos.x + advanced.width <= actionRow.width
                })
                findChild(r, "activityCopyExplorerLinkMouse").clicked({x: 1, y: 1})
                compare(view.copiedActivityKey, "link:1")
                // Invalid hashes and unreviewed prefixes never produce a link.
                compare(view.explorerLink("0x" + "ab".repeat(31)), "")
                compare(view.explorerLink("AB".repeat(32)), "")
                compare(view.explorerLink("ab".repeat(31)), "")
                fakeBackend.explorerTransactionPrefix = "https://evil.example/tx/"
                compare(view.explorerLink(h), "")
                // A possible (unverified) hash: copy labelled as such, no link.
                var p = row("2")
                verify(!findChild(p, "activityHashActions").visible)
                verify(findChild(p, "activityCopyPossibleHash").visible)
                verify(findChild(p, "activityCopyPossibleHash").text.indexOf("unverified") > 0)
                // No hash: nothing to copy, nothing invented.
                var n = row("3")
                verify(!findChild(n, "activityHashActions").visible)
                verify(!findChild(n, "activityCopyPossibleHash").visible)
                // Privacy Mode: no copy actions.
                view.privacyMode = true
                r = row("1")
                verify(r === null || !findChild(r, "activityHashActions").visible)
                view.copyActivityValue("hash:9", h)
                verify(view.copiedActivityKey !== "hash:9")
            } finally {
                view.privacyMode = false
                fakeBackend.explorerTransactionPrefix = ""
                fakeBackend.walletTransactionsJson = "[]"
            }
        }

        function test_privateSyncFreshnessStates() {
            var text = findChild(view, "privateSyncFreshness")
            var oldKind = fakeBackend.accountKind
            try {
                fakeBackend.accountKind = "private"
                fakeBackend.privateSyncState = "never"
                tryVerify(function() { return text.visible })
                compare(text.text, "Never synced · balance may be out of date")
                verify(!view.privateBalanceCurrent)
                view.clockMs = 10 * 60000 + 5000
                fakeBackend.privateLastSyncedMs = 5000
                fakeBackend.privateSyncState = "synced"
                compare(text.text, "Last synced 10 min ago")
                verify(view.privateBalanceCurrent)
                fakeBackend.privateSyncState = "syncing"
                compare(text.text, "Private sync incomplete · last synced 10 min ago")
                fakeBackend.backgroundSyncInFlight = true
                compare(text.text, "Syncing private state… · last synced 10 min ago")
                fakeBackend.backgroundSyncInFlight = false
                verify(!view.privateBalanceCurrent)
                fakeBackend.privateSyncState = "failed"
                verify(text.text.indexOf("Sync failed · last synced 10 min ago") === 0)
                fakeBackend.privateSyncState = "stale"
                verify(text.text.indexOf("out of date") > 0)
                // Privacy Mode hides it; public accounts never show it.
                view.privacyMode = true
                verify(!text.visible)
                view.privacyMode = false
                fakeBackend.accountKind = "public"
                verify(!text.visible)
            } finally {
                fakeBackend.accountKind = oldKind
                fakeBackend.privateSyncState = ""
                fakeBackend.privateLastSyncedMs = 0
                view.clockMs = Date.now()
            }
        }

        function test_privateScanProgressStaysInlineAndVerified() {
            var bar = findChild(view, "privateScanProgressBar")
            var fill = findChild(view, "privateScanProgressFill")
            var overlay = findChild(view, "operationOverlay")
            var freshness = findChild(view, "privateSyncFreshness")
            var oldKind = fakeBackend.accountKind
            try {
                fakeBackend.accountKind = "private"
                fakeBackend.privateScanInFlight = true
                fakeBackend.accountBusy = true
                fakeBackend.backgroundSyncInFlight = true
                fakeBackend.privateSyncState = "syncing"
                tryVerify(function() { return bar.visible && !overlay.visible })
                verify(freshness.text.indexOf("checking chain") >= 0)
                fakeBackend.privateScanProgressJson = JSON.stringify({scannedBlock:22444,targetBlock:30540})
                tryVerify(function() { return Math.abs(fill.width / bar.width - 22444/30540) < 0.001 })
                verify(freshness.text.indexOf("73%") >= 0)
                verify(freshness.text.indexOf("22,444 / 30,540") >= 0)
                // Entry is allowed to yield between durably persisted batches.
                fakeBackend.privateScanInFlight = false
                fakeBackend.accountBusy = false
                fakeBackend.backgroundSyncInFlight = false
                tryVerify(function() { return bar.visible && freshness.text.indexOf("Catching up private history") >= 0 })
                verify(!view.privateBalanceCurrent && !overlay.visible)
                view.privacyMode = true
                verify(!bar.visible)
                view.privacyMode = false
                fakeBackend.privateScanProgressJson = JSON.stringify({scannedBlock:40000,targetBlock:30540})
                verify(!view.privateScanProgress)
                fakeBackend.privateSyncState = "synced"
                fakeBackend.privateScanInFlight = false
                fakeBackend.accountBusy = false
                fakeBackend.backgroundSyncInFlight = false
                verify(!bar.visible && !overlay.visible)
            } finally {
                view.privacyMode = false
                fakeBackend.accountKind = oldKind
                fakeBackend.accountBusy = false
                fakeBackend.backgroundSyncInFlight = false
                fakeBackend.privateScanInFlight = false
                fakeBackend.privateScanProgressJson = ""
                fakeBackend.privateSyncState = ""
            }
        }

        function test_assetSyncAndActivityRefreshUseActualBusyStateAndScope() {
            var asset = findChild(view, "refreshTrackedAssetsButton")
            var activity = findChild(view, "activityRefreshButton")
            var scope = findChild(view, "activityScopeToggle")
            var thisAccount = findChild(scope, "activityScopeThisAccount")
            var allAccounts = findChild(scope, "activityScopeAllAccounts")
            var oldKind = fakeBackend.accountKind
            try {
                compare(asset.text, "Refresh")
                verify(!asset.refreshing && asset.enabled)
                fakeBackend.accountBusy = true
                fakeBackend.assetsRefreshInFlight = true
                compare(asset.text, "Refreshing…")
                verify(asset.refreshing && !asset.enabled)
                fakeBackend.accountBusy = false
                fakeBackend.assetsRefreshInFlight = false
                fakeBackend.accountKind = "private"
                fakeBackend.privateSyncState = "syncing"
                compare(asset.text, "Sync")
                verify(!asset.refreshing && asset.enabled)
                var refreshes = fakeBackend.walletRefreshes
                revealInWallet(asset)
                mouseClick(asset)
                tryVerify(function() { return fakeBackend.walletRefreshes > refreshes })
                fakeBackend.backgroundSyncInFlight = true
                compare(asset.text, "Syncing…")
                verify(asset.refreshing && !asset.enabled)
                verify(findChild(asset, "dashboardRefreshSpinner").running)
                verify(!activity.enabled && !activity.refreshing)
                var historyCalls = fakeBackend.historyRefreshes
                revealInWallet(activity)
                mouseClick(activity)
                compare(fakeBackend.historyRefreshes, historyCalls)
                fakeBackend.privateSyncState = "failed"
                verify(!asset.refreshing && !asset.enabled) // lost reply waiting for status
                fakeBackend.backgroundSyncInFlight = false
                fakeBackend.privateSyncState = "syncing"
                fakeBackend.accountBusy = true
                verify(asset.refreshing && !asset.enabled)
                fakeBackend.accountBusy = false
                fakeBackend.privateSyncState = "synced"
                verify(!asset.refreshing && asset.enabled)
                fakeBackend.remoteActivityBusy = true
                compare(activity.text, "Refreshing…")
                verify(activity.refreshing && !activity.enabled)
                fakeBackend.remoteActivityBusy = false
                compare(activity.text, "Refresh")
                verify(!activity.refreshing && activity.enabled)
                // A clickable control must not silently delegate to a guard that refuses.
                fakeBackend.privateReceiptBusy = true
                verify(!activity.enabled)
                var blockedCalls=fakeBackend.historyRefreshes
                view.refreshActivity()
                compare(fakeBackend.historyRefreshes,blockedCalls)
                fakeBackend.privateReceiptBusy = false
                fakeBackend.approvalSubmitting = true
                verify(!activity.enabled)
                view.refreshActivity()
                compare(fakeBackend.historyRefreshes,blockedCalls)
                fakeBackend.approvalSubmitting = false
                verify(activity.enabled)
                verify(activity.tooltipLabel.indexOf("not a network scan") >= 0)
                view.privacyMode = true
                verify(!asset.refreshing && !asset.enabled && !activity.enabled)
                verify(!thisAccount.enabled && !allAccounts.enabled)
                view.privacyMode = false
                fakeBackend.accountKind = "public"
                compare(asset.text, "Refresh")
            } finally {
                view.privacyMode = false
                fakeBackend.accountKind = oldKind
                fakeBackend.accountBusy = false
                fakeBackend.assetsRefreshInFlight = false
                fakeBackend.backgroundSyncInFlight = false
                fakeBackend.remoteActivityBusy = false
                fakeBackend.privateReceiptBusy = false
                fakeBackend.approvalSubmitting = false
                fakeBackend.remoteActivityJson = ""
                fakeBackend.privateSyncState = ""
            }
        }

        function test_activityNeverPresentsInclusionAsSuccess() {
            var h = "ab".repeat(32)
            fakeBackend.walletTransactionsJson = JSON.stringify([
                activityEntry(1, "pending", "", false),
                activityEntry(2, "submitted", h, true),
                activityEntry(3, "included", h, true),
                activityEntry(4, "rejected", "", false),
                activityEntry(5, "indeterminate", h, true),
                activityEntry(6, "failed", "", false)])
            var list = findChild(view, "activityList")
            tryCompare(list, "count", 6)
            var texts = activityStatusTexts()
            // Unresolved first, newest within each journal group.
            compare(texts[0], "Unknown outcome · do not resend")
            compare(texts[1], "Reported included by sequencer · outcome not verified")
            compare(texts[2], "Submitted · waiting to appear on chain")
            compare(texts[3], "Prepared · not submitted")
            compare(texts[4], "Not sent")
            compare(texts[5], "Canceled · never sent")
            for (var i = 0; i < texts.length; ++i)
                verify(!/succe|confirm|complete/i.test(texts[i]), texts[i])
            compare(view.le16ToDecimal("e8030000000000000000000000000000"), "1000")
            compare(view.le16ToDecimal("ffffffffffffffffffffffffffffffff"),
                    "340282366920938463463374607431768211455")
            compare(view.le16ToDecimal("zz"), "?")
        }
        function test_pendingActivityPrecedesOlderFeeClaimsAndSortsVerifiedBlocks() {
            var included=activityEntry(40,"included","ab".repeat(32),true)
            var fee=activityEntry(41,"applied","bc".repeat(32),false)
            fee.kind="private_receipt"; fee.creditKind="fee_refund"; fee.receiptBlock="10"
            var newer=activityEntry(39,"applied","cd".repeat(32),false)
            newer.receiptBlock="101"
            var oldest=activityEntry(42,"reverted","de".repeat(32),false)
            oldest.receiptBlock="9"
            fakeBackend.walletTransactionsJson=JSON.stringify([newer,included,fee,oldest])
            var list=findChild(view,"activityList")
            tryCompare(list,"count",4)
            compare(view.unresolvedActivityCount,1)
            compare(view.visibleActivityEntries.map(function(e){return String(e.requestId)}).join(","),"40,39,41,42")
            tryVerify(function(){return list.itemAtIndex(0)!==null})
            compare(findChild(list.itemAtIndex(0),"activitySectionTitle").text,"Pending activity · 1")
            verify(findChild(list.itemAtIndex(0),"activityCheckStatus").visible)
            included.outcome="applied";included.pollable=false;included.receiptBlock="102"
            fakeBackend.walletTransactionsJson=JSON.stringify([newer,included,fee,oldest])
            tryCompare(list,"count",4)
            compare(view.unresolvedActivityCount,0)
            compare(view.visibleActivityEntries.map(function(e){return String(e.requestId)}).join(","),"40,39,41,42")
        }
        function test_activityPendingAndNeedsAttentionAreVisuallyDistinctWithoutRetry() {
            var unknown=activityEntry(1,"indeterminate","",false)
            unknown.unverifiedTxHash="ef".repeat(32)
            var pending=activityEntry(2,"submitted","ab".repeat(32),true)
            var done=activityEntry(3,"applied","cd".repeat(32),false)
            fakeBackend.walletTransactionsJson=JSON.stringify([done,pending,unknown])
            var list=findChild(view,"activityList")
            try {
                tryCompare(list,"count",3)
                compare(view.unresolvedActivityCount,2)
                compare(view.activityAttentionCount,1)
                var first=list.itemAtIndex(0),second=list.itemAtIndex(1),third=list.itemAtIndex(2)
                tryVerify(function(){first=list.itemAtIndex(0);second=list.itemAtIndex(1);third=list.itemAtIndex(2);return !!first&&!!second&&!!third})
                compare(findChild(first,"activitySectionTitle").text,"Pending activity · 2")
                verify(findChild(first,"activityNeedsAttention").visible)
                verify(!findChild(first,"activityCheckStatus").visible)
                verify(findChild(second,"activityCheckStatus").visible)
                verify(!findChild(second,"activityInvestigateButton").visible)
                verify(findChild(third,"activitySectionDivider").visible)
                compare(findChild(third,"activitySectionTitle").text,"Recent activity")
                compare(findChild(first,"activityRecordPanel").border.width,1)
                compare(findChild(second,"activityRecordPanel").border.width,1)
                compare(findChild(third,"activityRecordPanel").border.width,0)
                var investigate=findChild(first,"activityInvestigateButton")
                verify(investigate.visible)
                investigate.clicked()
                verify(findChild(first,"activityInvestigationDetails").visible)
                verify(findChild(first,"activityInvestigationDetails").text.indexOf("possible hash")>=0)
                verify(findChild(first,"activityInvestigationDetails").text.indexOf("Do not retry or resend")>=0)
                compare(fakeBackend.polledRequest,"")
                compare(view.unresolvedActivityCount,2)
                investigate.clicked()
                verify(!findChild(first,"activityInvestigationDetails").visible)
                compare(view.unresolvedActivityCount,2)
                compare(view.visibleActivityEntries[0].outcome,"indeterminate")
            } finally {fakeBackend.walletTransactionsJson="[]"}
        }

        function test_previewRecoveryInvestigationReportsOnlySafeReason() {
            var row=activityEntry(71,"indeterminate","",false)
            row.initialFeeCheckUnverified=true
            var reasons=[
                ["preview_scope_unverified","wallet or zone"],
                ["preview_quarantine","recovery evidence"],
                ["preview_phase_unverified","initial unsigned check"],
                ["preview_result_unverified","recognized unsigned check"],
                ["preview_attempt_unverified","local attempt records"],
                ["preview_recovery_pending","not been saved"]]
            for (var pair of reasons) {
                row.previewRecoveryBlocker=pair[0]
                var explanation=view.activityInvestigationText(row)
                verify(explanation.indexOf("#71")>=0)
                verify(explanation.indexOf(pair[1])>=0)
                verify(explanation.indexOf("Do not retry or resend")>=0)
            }
            row.previewRecoveryBlocker="untrusted string"
            verify(view.activityInvestigationText(row).indexOf("untrusted string")<0)
            compare(fakeBackend.polledRequest,"")
        }

        function test_receiptOutcomeDisplaysFeeWithoutClaimingFinality() {
            var h="ab".repeat(32)
            var entry=activityEntry(1,"applied",h,false)
            entry.actualFee="5163400"
            entry.reportedRefund="10"
            compare(view.activityLabel("applied",false),"Applied · sequencer receipt")
            compare(view.activityLabel("reverted",false),"Reverted · sequencer receipt")
            compare(view.activityLabel("included",false),"Reported included by sequencer · outcome not verified")
            verify(view.activityDetail(entry).indexOf("Fee 0.0051634 TestToken")!==-1)
            verify(view.activityDetail(entry).indexOf("Refund")!==-1)
            entry.accountId=view.liveAccountId
            entry.destinationAccountId="bb".repeat(32)
            view.activityAllAccounts=false
            verify(view.activityDetail(entry).indexOf("Outgoing · ")!==-1)
            entry.accountId="bb".repeat(32)
            entry.destinationAccountId=view.liveAccountId
            verify(view.activityDetail(entry).indexOf("Incoming · ")!==-1)
            view.activityAllAccounts=true
            verify(view.activityDetail(entry).indexOf("Incoming · ")===-1)
            view.activityAllAccounts=false
        }
        function test_gasIsExactScopedAndNeverInferredFromFee() {
            compare(view.gasText("18446744073709551615"),"18,446,744,073,709,551,615")
            for (var v of [0, null, "", "01", "18446744073709551616", "-1", "1.5"])
                compare(view.gasText(v),"Not available")
            var e=activityEntry(26,"applied","ab".repeat(32),false)
            e.actualFee="3912"
            e.gasUsed={execution:"0",storage:"489"}
            var list=findChild(view,"activityList")
            for (var kind of ["public_native_transfer","public_to_owned_private_native_transfer",
                    "private_to_owned_private_native_transfer","private_to_public_native_transfer",
                    "private_to_foreign_public_native_transfer","public_to_foreign_private_native_transfer",
                    "private_to_foreign_private_native_transfer","public_program_call_review","private_receipt"]) {
                e.kind=kind
                fakeBackend.walletTransactionsJson=JSON.stringify([e])
                tryVerify(function(){return list.itemAtIndex(0)!==null})
                var row=list.itemAtIndex(0)
                var toggle=findChild(row,"activityGasToggle"), gas=findChild(row,"activityGas")
                verify(!gas.visible)
                toggle.checked=true
                tryCompare(findChild(gas,"gas_execution"),"text","0")
                compare(findChild(gas,"gas_storage").text,"489")
                toggle.checked=false
            }
            e.outcome="included"
            fakeBackend.walletTransactionsJson=JSON.stringify([e])
            tryVerify(function(){return list.itemAtIndex(0)!==null})
            var pending=list.itemAtIndex(0)
            findChild(pending,"activityGasToggle").checked=true
            tryCompare(findChild(pending,"gas_execution"),"text","Not available")
            e.accountId="bb".repeat(32)
            e.feePayerId="cc".repeat(32)
            fakeBackend.walletTransactionsJson=JSON.stringify([e])
            tryCompare(list,"count",0)
        }

        function test_activityShowsAnyAppProgramCallUnderApprovingAccount() {
            var first=activityEntry(14,"included","ab".repeat(32),true)
            first.kind="public_program_call_review"
            first.moduleName="testimonial"
            first.programId="77".repeat(32)
            first.destinationAccountId=""
            first.amountLe16Hex=""
            first.feePayerId=first.accountId
            var second=JSON.parse(JSON.stringify(first))
            second.requestId="15"
            second.moduleName="another_app"
            second.accountId="bb".repeat(32)
            second.feePayerId=second.accountId
            fakeBackend.walletTransactionsJson=JSON.stringify([first,second])
            view.activityAllAccounts=false
            compare(view.visibleActivityEntries.length,1)
            verify(view.activityDetail(first).indexOf("#14 · Program call · Testimonial")===0)
            verify(view.activityDetail(first).indexOf("TestToken")===-1)
            compare(view.activityAccountScope(second),"unrelated")
            view.activityAllAccounts=true
            compare(view.visibleActivityEntries.length,2)
            verify(view.activityDetail(second).indexOf("Another_app")!==-1)
            view.activityAllAccounts=false
        }

        function test_activityShowsTokenInitializationWithoutTransferFields() {
            var token = activityEntry(8, "submitted", "cc".repeat(32), true)
            token.kind = "token_initialize_holding"
            token.destinationAccountId = ""
            token.amountLe16Hex = ""
            token.tokenDefinitionId = "dd".repeat(32)
            token.tokenProgramId = "ee".repeat(32)
            token.unverifiedTxHash = ""
            var nativeTransfer = activityEntry(7, "included", "aa".repeat(32), false)
            fakeBackend.walletTransactionsJson = JSON.stringify([nativeTransfer, token])
            var list = findChild(view, "activityList")
            tryCompare(list, "count", 2)
            tryVerify(function() { return list.itemAtIndex(0) !== null })
            var detail = findChild(list.itemAtIndex(0), "activityDetail").text
            verify(detail.indexOf("Initialize token holding") >= 0, detail)
            verify(detail.indexOf("definition dddddddddd…") >= 0, detail)
            verify(detail.indexOf(" · tx cccccccccc…") >= 0, detail)
            verify(detail.indexOf("→") < 0 && detail.indexOf("?") < 0, detail)
            list.positionViewAtIndex(1, ListView.Contain)
            tryVerify(function() { return list.itemAtIndex(1) !== null })
            var nativeDetail = findChild(list.itemAtIndex(1), "activityDetail").text
            verify(nativeDetail.indexOf("→") >= 0, nativeDetail)
            verify(nativeDetail.indexOf("Initialize token holding") < 0, nativeDetail)
            verify(!findChild(list.itemAtIndex(1), "activityUnverifiedHash").visible)

            token.outcome = "indeterminate"
            token.txHash = ""
            token.pollable = false
            token.unverifiedTxHash = "ff".repeat(32)
            fakeBackend.walletTransactionsJson = JSON.stringify([nativeTransfer, token])
            tryCompare(list, "count", 2)
            list.positionViewAtIndex(0, ListView.Contain)
            tryVerify(function() { return list.itemAtIndex(0) !== null })
            var unverified = findChild(list.itemAtIndex(0), "activityUnverifiedHash")
            verify(unverified.visible)
            verify(unverified.text.indexOf("ff".repeat(32)) >= 0, unverified.text)
            verify(unverified.text.indexOf("outcome unknown") >= 0, unverified.text)
            verify(!findChild(list.itemAtIndex(0), "activityCheckStatus").visible)
        }
        function test_activityReceiveLinkInitializationAppearsForOwnerAndPayer() {
            var oldAccount=fakeBackend.accountId, oldKind=fakeBackend.accountKind, oldAccounts=fakeBackend.accountsJson, oldZone=fakeBackend.zoneBindingJson
            var holder="11".repeat(32), payer="22".repeat(32), unrelated="33".repeat(32)
            var zone="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"
            var program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
            var definition="044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8"
            fakeBackend.accountsJson=JSON.stringify([{accountId:holder,accountKind:"private",name:"Private holder"},
                {accountId:payer,accountKind:"public",name:"Public payer"},{accountId:unrelated,accountKind:"private"}])
            fakeBackend.zoneBindingJson=JSON.stringify({zoneId:zone,pendingReopen:false})
            fakeBackend.accountKind="private";fakeBackend.accountId=holder
            var entry=activityEntry(36,"submitted","ab".repeat(32),true)
            Object.assign(entry,{kind:"public_program_call_review",accountId:payer,feePayerId:payer,destinationAccountId:"",amountLe16Hex:"",
                moduleName:"Field Wallet",programId:program,tokenRoute:"private_token_receive_link_v1",
                tokenAction:"token_initialize",tokenActor:holder,tokenDefinition:definition,tokenAmountLe16:""})
            try {
                tryVerify(function(){return view.liveAccountId===holder})
                fakeBackend.walletTransactionsJson=JSON.stringify([entry])
                compare(view.visibleActivityEntries.length,1)
                compare(view.activityAccountScope(entry),"involved")
                compare(view.activityHeadline(entry),"Token holding initialization")
                compare(view.activityCompactParty(entry),"For Private holder · Fee payer Public payer")
                entry.outcome="pending"
                fakeBackend.walletTransactionsJson=JSON.stringify([entry])
                compare(view.visibleActivityEntries.length,0)
                entry.outcome="applied";entry.pollable=false;entry.receiptZone=zone
                fakeBackend.walletTransactionsJson=JSON.stringify([entry])
                compare(view.visibleActivityEntries.length,1)
                verify(view.activityDetail(entry).indexOf("Holding ·")===-1)
                verify(view.activityDetail(entry).indexOf("Fee payer")>=0)
                fakeBackend.accountKind="public";fakeBackend.accountId=payer
                tryVerify(function(){return view.liveAccountId===payer})
                compare(view.activityAccountScope(entry),"involved")
                compare(view.activityHeadline(entry),"Token holding setup fee")
                compare(view.activityCompactParty(entry),"For Private holder · Fee payer Public payer")
                fakeBackend.accountKind="private";fakeBackend.accountId=unrelated
                tryVerify(function(){return view.liveAccountId===unrelated})
                compare(view.activityAccountScope(entry),"unrelated")
                fakeBackend.accountId=holder
                tryVerify(function(){return view.liveAccountId===holder})
                entry.receiptZone="ff".repeat(32)
                verify(!view.activityReceiveLinkInitialization(entry))
                compare(view.activityAccountScope(entry),"unrelated")
            } finally {
                fakeBackend.walletTransactionsJson="[]";fakeBackend.accountId=oldAccount;fakeBackend.accountKind=oldKind
                fakeBackend.accountsJson=oldAccounts;fakeBackend.zoneBindingJson=oldZone
            }
        }
        function test_activityFormatsOnlyCanonicalFungibleAmounts() {
            var oldZone=fakeBackend.zoneBindingJson
            var zone="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"
            var tokenProgram="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
            var ata="b1299858809b9be2983f9bb716da31c376bcc5057fb3b6ff22a30ea6e79a5541"
            var definition="044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8"
            var e=activityEntry(30,"applied","ab".repeat(32),false)
            Object.assign(e,{kind:"public_program_call_review",programId:ata,tokenRoute:"public_associated_token_v1",
                tokenAction:"token_transfer",tokenDefinition:definition,tokenAmountLe16:"000064a7b3b6e00d0000000000000000",
                tokenActor:"44".repeat(32),destinationHolding:"44".repeat(32)})
            try {
                fakeBackend.zoneBindingJson=JSON.stringify({zoneId:zone,pendingReopen:false})
                verify(view.activityDetail(e).indexOf("Send token · 1 TKNA →")>=0)
                compare(view.activityRawTokenAmount(e),"1000000000000000000")
                fakeBackend.walletTransactionsJson=JSON.stringify([e])
                var list=findChild(view,"activityList")
                tryCompare(list,"count",1)
                tryVerify(function(){return list.itemAtIndex(0)!==null})
                var row=list.itemAtIndex(0)
                var raw=findChild(row,"activityExactTokenAmount")
                tryCompare(raw,"visible",false)
                findChild(row,"activityGasToggle").checked=true
                tryCompare(raw,"visible",true)
                compare(raw.text,"Exact token amount · 1000000000000000000 raw units")
                e.tokenAmountLe16="010064a7b3b6e00d0000000000000000"
                verify(view.activityDetail(e).indexOf("1.000000000000000001 TKNA")>=0)
                e.tokenDefinition="69f1cc53f040cac4e131e9e5ede5c70e7159fb1c6fb475f4ec6bd6561d85db9c"
                verify(view.activityDetail(e).indexOf("1.000000000000000001 TKNB")>=0)
                e.programId="ee".repeat(32)
                verify(view.activityDetail(e).indexOf("1000000000000000001 raw units")>=0)
                e.programId=ata
                fakeBackend.zoneBindingJson=JSON.stringify({zoneId:"ff".repeat(32)})
                verify(view.activityDetail(e).indexOf("1000000000000000001 raw units")>=0)
                fakeBackend.zoneBindingJson=JSON.stringify({zoneId:zone,pendingReopen:false})
                e.programId=tokenProgram;e.tokenRoute="private_to_foreign_private_token_v1"
                verify(view.activityDetail(e).indexOf("TKNB → Another private wallet · Recipient claims separately")>=0)
                var receipt={kind:"private_receipt",creditKind:"token",tokenDefinition:definition,
                    tokenProgram:tokenProgram,amountBaseUnits:"1000000000000000000"}
                compare(view.receiptAmount(receipt),"1 TKNA")
            } finally {
                fakeBackend.zoneBindingJson=oldZone
                fakeBackend.walletTransactionsJson="[]"
            }
        }

        function test_activityShowsTokenTransferRawUnitsAndUnverifiedOutcome() {
            var transfer = activityEntry(9, "submitted", "cc".repeat(32), true)
            transfer.kind = "token_transfer"
            transfer.destinationAccountId = "bb".repeat(32)
            transfer.amountLe16Hex = "ff".repeat(16)
            transfer.tokenDefinitionId = "dd".repeat(32)
            transfer.tokenProgramId = "ee".repeat(32)
            transfer.unverifiedTxHash = ""
            var nativeTransfer = activityEntry(7, "included", "aa".repeat(32), false)
            fakeBackend.walletTransactionsJson = JSON.stringify([nativeTransfer, transfer])
            var list = findChild(view, "activityList")
            tryCompare(list, "count", 2)
            tryVerify(function() { return list.itemAtIndex(0) !== null })
            var detail = findChild(list.itemAtIndex(0), "activityDetail").text
            verify(detail.indexOf("Send token · 340282366920938463463374607431768211455 raw units") >= 0, detail)
            verify(detail.indexOf("definition dddddddddd…") >= 0, detail)
            verify(detail.indexOf("→") >= 0, detail)
            transfer.outcome = "indeterminate"
            transfer.txHash = ""
            transfer.pollable = false
            transfer.unverifiedTxHash = "ff".repeat(32)
            fakeBackend.walletTransactionsJson = JSON.stringify([nativeTransfer, transfer])
            tryCompare(list, "count", 2)
            tryVerify(function() { return list.itemAtIndex(0) !== null })
            var item = list.itemAtIndex(0)
            verify(findChild(item, "activityUnverifiedHash").visible)
            verify(!findChild(item, "activityCheckStatus").visible)
        }
        function test_activityCheckStatusIsManualAndSingle() {
            fakeBackend.walletTransactionsJson = JSON.stringify([
                activityEntry(7, "submitted", "cd".repeat(32), true)])
            var list = findChild(view, "activityList")
            tryCompare(list, "count", 1)
            tryVerify(function() { return list.itemAtIndex(0) !== null })
            compare(fakeBackend.polledRequest, "")
            var check = findChild(list.itemAtIndex(0), "activityCheckStatus")
            verify(check.visible)
            // The bounded list sizes to its rows on the next layout pass.
            tryVerify(function() { return list.height >= check.height })
            revealInWallet(check)
            var inList = check.mapToItem(list, 0, 0)
            console.log("check x", inList.x, "w", check.width, "list w", list.width, "list h", list.height, "list y", list.mapToItem(view, 0, 0).y,
                        "button enabled", check.enabled, "button w", check.width)
            verify(check.enabled)
            verify(check.background !== null)
            verify(inList.x >= 0 && inList.x + check.width <= list.width)
            mouseClick(check)
            tryCompare(fakeBackend, "polledRequest", "7")
            compare(check.text, "Checking…")
            verify(findChild(check,"activityCheckSpinner").running)
            verify(!check.enabled)
            fakeBackend.polledRequest = ""
            mouseClick(check)
            wait(50)
            compare(fakeBackend.polledRequest, "")
        }
        function test_activityAttributesOwnedAssociatedDestination() {
            var previousAccount=fakeBackend.accountId, previousAccounts=fakeBackend.accountsJson
            try {
                var owner="aa".repeat(32),sender="bb".repeat(32),holding="cc".repeat(32)
                fakeBackend.accountId=owner
                fakeBackend.accountsJson=JSON.stringify([
                    {accountId:owner,accountKind:"public",name:"Public account 2"},
                    {accountId:sender,accountKind:"private",name:"Private account 2"}])
                var e=activityEntry(34,"applied","dd".repeat(32),false)
                Object.assign(e,{kind:"public_program_call_review", tokenAction:"token_transfer",
                    tokenRoute:"private_to_public_token_v1",accountId:sender,tokenActor:holding,
                    activityAssociatedOwner:owner})
                fakeBackend.walletTransactionsJson=JSON.stringify([e])
                compare(view.visibleActivityEntries.length,1)
                compare(view.activityHeadline(e),"Incoming token transfer")
                compare(view.activityCompactParty(e),"From Private account 2")
                delete e.activityAssociatedOwner
                fakeBackend.walletTransactionsJson=JSON.stringify([e])
                compare(view.visibleActivityEntries.length,0)
            } finally {
                fakeBackend.accountId=previousAccount
                fakeBackend.accountsJson=previousAccounts
                fakeBackend.walletTransactionsJson="[]"
            }
        }

        function test_activityGrowsToViewportAndHighlightsDirection() {
            var priorHeight=fixture.height,priorWidth=fixture.width,priorAccount=fakeBackend.accountId
            try {
                fixture.width=1200;fixture.height=1000
                fakeBackend.accountId="aa".repeat(32)
                var e=activityEntry(1,"applied","cd".repeat(32),false)
                e.accountId="bb".repeat(32);e.destinationAccountId=fakeBackend.accountId
                e.kind="public_to_owned_private_native_transfer"
                fakeBackend.walletTransactionsJson=JSON.stringify([e])
                var list=findChild(view,"activityList")
                tryCompare(list,"count",1)
                tryVerify(function(){return list.itemAtIndex(0)!==null})
                tryCompare(findChild(list.itemAtIndex(0),"activityHeadline"),"text","Incoming transfer")
                verify(!findChild(list.itemAtIndex(0),"activityDetail").visible)
                var small=list.height, entries=[]
                for(var i=1;i<=20;i++){
                    var item=Object.assign({},e);item.requestId=i;entries.push(item)
                }
                fakeBackend.walletTransactionsJson=JSON.stringify(entries)
                tryCompare(list,"count",20)
                tryVerify(function(){return list.height>small && list.contentHeight>list.height})
                verify(list.height>232)
                var panel=findChild(view,"activityPanel"),badge=findChild(view,"experimentalBadge")
                var panelBottom=panel.mapToItem(view,0,panel.height).y
                var badgeTop=badge.mapToItem(view,0,0).y
                verify(panelBottom<=badgeTop+2)
                verify(badgeTop-panelBottom<56)
                var flick=findChild(view,"walletDashboardFlick")
                tryVerify(function(){return flick.contentHeight<=flick.height+1})
                fixture.height=720
                tryVerify(function(){return list.height<400})
            } finally {
                fixture.width=priorWidth;fixture.height=priorHeight
                fakeBackend.accountId=priorAccount
            }
        }
        function test_activityShowsErrorAndRefreshes() {
            fakeBackend.walletTransactionsError = "Transaction history failed verification."
            verify(findChild(view, "activityError").visible)
            verify(!findChild(view, "activityEmpty").visible)
            var before = fakeBackend.historyRefreshes
            revealInWallet(findChild(view, "activityRefreshButton"))
            mouseClick(findChild(view, "activityRefreshButton"))
            tryVerify(function() { return fakeBackend.historyRefreshes > before })
        }
        function zonePreview(code, pendingReopen) {
            return JSON.stringify({code: code, pendingReopen: !!pendingReopen,
                network: "lez-testnet", sequencer: "https://testnet.lez.logos.co",
                channelId: "04".repeat(32), genesisHash: "ec".repeat(32),
                zoneId: "52".repeat(32), source: "verified from own node"})
        }
        function test_zoneBindingIsReviewedThenConfirmed() {
            fakeBackend.zoneBindingJson = zonePreview("zone_bindable")
            var banner = findChild(view, "zoneBanner")
            tryVerify(function() { return banner.visible })
            var review = findChild(view, "zoneReviewButton")
            verify(review.visible)
            // Zone badge/banner transitions schedule a layout polish. Wait
            // until the review control has been laid out before clicking.
            wait(80)
            revealInWallet(review)
            mouseClick(review)
            var dialog = findChild(view, "zoneBindDialog")
            tryCompare(dialog, "opened", true)
            compare(fakeBackend.boundZone, "")
            var confirm = findChild(view, "zoneBindConfirmButton")
            verify(confirm.enabled)
            mouseClick(confirm)
            tryCompare(fakeBackend, "boundZone", "52".repeat(32))
            tryVerify(function() {
                return findChild(view, "zoneBindResult").text.indexOf("reopen") >= 0 })
        }
        function test_zoneBadgeIdentifiesTestnetAndVerifiedState() {
            fakeBackend.zoneBindingJson=zonePreview("zone_already_bound")
            var badge=findChild(view,"lezZoneBadge")
            compare(findChild(view,"lezZoneLabel").text,"LEZ Testnet")
            verify(badge.zoneVerified)
            fakeBackend.zoneBindingJson=zonePreview("wallet_zone_conflict")
            verify(!badge.zoneVerified)
            compare(findChild(view,"lezZoneLabel").text,"LEZ Testnet")
            fakeBackend.zoneBindingJson=""
            tryVerify(function(){return !findChild(view,"zoneBanner").visible})
            wait(50)
        }
        function test_zoneBannerStates() {
            fakeBackend.zoneBindingJson = zonePreview("zone_already_bound")
            tryVerify(function() { return !findChild(view, "zoneBanner").visible })
            fakeBackend.zoneBindingJson = zonePreview("zone_pin_missing")
            tryVerify(function() { return !findChild(view, "zoneBanner").visible })
            fakeBackend.zoneBindingJson = zonePreview("wallet_zone_conflict")
            tryVerify(function() { return findChild(view, "zoneBanner").visible })
            verify(findChild(view, "zoneBannerText").text.indexOf("different zone") >= 0)
            verify(!findChild(view, "zoneReviewButton").visible)
            fakeBackend.zoneBindingJson = zonePreview("zone_bindable", true)
            tryVerify(function() {
                return findChild(view, "zoneBannerText").text.indexOf("reopen") >= 0 })
            verify(!findChild(view, "zoneReviewButton").visible)
            fakeBackend.zoneBindingJson = "not json"
            tryVerify(function() { return !findChild(view, "zoneBanner").visible })
        }
        function test_privacyEyeDoesNotLockWallet() {
            var button = findChild(view, "privacyButton")
            verify(button !== null)

            compare(view.walletState, "open")
            compare(view.privacyMode, false)
            compare(button.actionLabel, "Hide wallet contents")

            mouseClick(button)
            tryCompare(view, "privacyMode", true)

            compare(view.walletState, "open")
            compare(button.actionLabel, "Show wallet contents")

            mouseClick(button)
            tryCompare(view, "privacyMode", false)

            compare(view.walletState, "open")
            compare(fakeBackend.opens, 0)
            compare(fakeBackend.openAttempts, 0)
        }

        function test_experimentalBadgeAlwaysVisible() {
            var badge = findChild(view, "experimentalBadge")
            verify(badge.visible)
            verify(badge.children[0].text.indexOf("TESTNET") >= 0)
            fakeBackend.walletState = "configured"
            verify(badge.visible)
            view.privacyMode = true
            verify(badge.visible)
            view.privacyMode = false
            fakeBackend.walletState = "open"
        }
        function test_safetyBannerGivesRecoveryGuidance() {
            var banner = findChild(view, "safetyBanner")
            verify(!banner.visible)
            fakeBackend.walletExecutionUnsafe = true
            tryVerify(function() { return banner.visible })
            var text = findChild(view, "safetyBannerText").text
            verify(text.indexOf("halted") >= 0)
            verify(text.indexOf("Do not send it again") >= 0)
            fakeBackend.walletExecutionUnsafe = false
            fakeBackend.walletUnmatchedQuarantine = 2
            tryVerify(function() {
                return findChild(view, "safetyBannerText").text.indexOf("2 transactions") >= 0 })
            verify(findChild(view, "safetyBannerText").text.indexOf("transactions.quarantine.json") >= 0)
            fakeBackend.walletUnmatchedQuarantine = 0
            tryVerify(function() { return !banner.visible })
        }
        function test_recoveryBackupRequiresWordsFromTheWrittenCopy() {
            var words = ["alpha", "bravo", "charlie", "delta", "echo", "foxtrot",
                         "golf", "hotel", "india", "juliet", "kilo", "lima",
                         "mike", "november", "oscar", "papa", "quebec", "romeo",
                         "sierra", "tango", "uniform", "victor", "whiskey", "xray"]
            fakeBackend.recoveryClears = 0
            view.copyToClipboard("clipboard-before-backup")
            fakeBackend.recoveryPhrase = words.join(" ")
            var overlay = findChild(view, "recoveryBackupOverlay")
            tryVerify(function() { return overlay.visible })
            verify(findChild(view, "recoveryWordGrid").visible)
            compare(readClipboard(), "clipboard-before-backup")
            var copy = findChild(view, "recoveryCopyButton")
            verify(copy.visible && copy.enabled)
            var copyTop = copy.mapToItem(overlay, 0, 0)
            verify(copyTop.y >= 0 && copyTop.y + copy.height <= overlay.height)
            mouseClick(copy)
            compare(readClipboard(), words.join(" "))
            verify(overlay.copied)
            compare(fakeBackend.recoveryClears, 0)
            verify(!overlay.verifying)
            // Do not leave even the synthetic phrase on the test clipboard.
            view.copyToClipboard("clipboard-after-copy")
            pasteTarget.text = ""

            mouseClick(findChild(view, "recoveryWrittenButton"))
            tryVerify(function() { return overlay.verifying })
            verify(!copy.visible)
            compare(overlay.checkIndices.length, 3)

            var f0 = findChild(view, "recoveryCheck0")
            var f1 = findChild(view, "recoveryCheck1")
            var f2 = findChild(view, "recoveryCheck2")
            f0.text = words[overlay.checkIndices[0]]
            f1.text = words[overlay.checkIndices[1]]
            f2.text = "wrong"
            mouseClick(findChild(view, "recoveryConfirmButton"))
            verify(findChild(view, "recoveryMismatch").visible)
            compare(fakeBackend.recoveryClears, 0)

            // Case and surrounding spaces are forgiven; anything else is not.
            f2.text = "  " + words[overlay.checkIndices[2]].toUpperCase() + " "
            mouseClick(findChild(view, "recoveryConfirmButton"))
            tryCompare(fakeBackend, "recoveryClears", 1)
            compare(f0.text, "")
            compare(f2.text, "")
            tryVerify(function() { return !overlay.visible })
            verify(!overlay.copied)
            verify(!copy.enabled)
            compare(fakeBackend.recoveryPhrase, "")
            compare(readClipboard(), "clipboard-after-copy")
        }
        function test_amountsAreExactAndGrouped() {
            compare(view.groupDigits("0"), "0")
            compare(view.groupDigits("1234567"), "1,234,567")
            compare(view.groupDigits("000999"), "999")
            compare(view.groupDigits("340282366920938463463374607431768211455"),
                    "340,282,366,920,938,463,463,374,607,431,768,211,455")
            compare(view.groupDigits("12a"), "—")
            compare(view.addDecimal("340282366920938463463374607431768211455", "1"),
                    "340282366920938463463374607431768211456")
            compare(view.addDecimal("999", "1"), "1000")
            compare(view.compareDecimal("9007199254740993", "9007199254740992"), 1)
            compare(view.compareDecimal("0005", "5"), 0)
            compare(view.compareDecimal("x", "5"), null)
            fakeBackend.balanceRaw = "5000000"
            tryCompare(findChild(view, "balanceText"), "text", "0.005")
            fakeBackend.balanceRaw = "1234567000000000"
            tryCompare(findChild(view, "balanceText"), "text", "1,234,567")
            fakeBackend.balanceRaw = "0"
        }
        function test_pendingBackupIsConfirmedForThatWalletBeforeUnlock() {
            fakeBackend.walletState = "configured"
            var wallet = {name: "named", configPath: "/w/wallets/named/config.json",
                          storagePath: "/w/wallets/named/storage.json", recoveryPending: true}
            view.requestWalletOpen(wallet)
            var pending = findChild(view, "pendingBackupDialog")
            tryCompare(pending, "opened", true)
            verify(!findChild(view, "unlockWalletDialog").opened)

            mouseClick(findChild(view, "pendingBackupConfirmButton"))
            tryCompare(fakeBackend, "confirmedBackupPath", "/w/wallets/named/storage.json")
            tryCompare(findChild(view, "unlockWalletDialog"), "opened", true)
            compare(findChild(view, "unlockWalletDialog").storagePath, "/w/wallets/named/storage.json")
            findChild(view, "unlockWalletDialog").close()

            // A confirmed wallet goes straight to unlock.
            wallet.recoveryPending = false
            fakeBackend.confirmedBackupPath = ""
            view.requestWalletOpen(wallet)
            tryCompare(findChild(view, "unlockWalletDialog"), "opened", true)
            compare(fakeBackend.confirmedBackupPath, "")
            fakeBackend.walletState = "open"
        }
        function test_quarantinedRestoreIsNeverOpenedAndOffersNoRecoveryAction() {
            fakeBackend.walletState = "configured"
            var dialog = findChild(view, "restoreRecoveryDialog")
            verify(!findChild(view, "restoreFinishButton"))
            verify(!findChild(view, "restoreDiscardButton"))
            var states = ["interrupted", "incomplete", "completed_unconfirmed", "unreadable"]
            // Repeated attempts: every state only explains and hands the folder over.
            for (var attempt = 0; attempt < 2; ++attempt) {
                for (var i = 0; i < states.length; ++i) {
                    var wallet = {id: "kept", name: "kept", restoreState: states[i],
                                  folder: "/w/wallets/kept",
                                  configPath: "/w/wallets/kept/config.json",
                                  storagePath: "/w/wallets/kept/storage.json"}
                    view.requestWalletOpen(wallet)
                    tryCompare(dialog, "opened", true)
                    verify(!findChild(view, "unlockWalletDialog").opened)
                    var text = findChild(view, "restoreRecoveryText").text
                    verify(text.indexOf("/w/wallets/kept") >= 0)
                    verify(text.indexOf("new name") >= 0)
                    verify(text.toLowerCase().indexOf("discard") < 0)
                    dialog.close()
                    tryCompare(dialog, "opened", false)
                }
            }
            compare(fakeBackend.opens, 0)
            fakeBackend.walletState = "open"
        }
        function test_sharedDefaultWalletIsLabelledAndNamedWalletsAreNot() {
            // The default LEZ wallet may belong to any LEZ app; Field's named
            // wallets do not carry the label. A user's own name is kept.
            compare(view.walletKindLabel({shared: true}), "  \u00b7  default wallet")
            compare(view.walletKindLabel({shared: false}), "")
            compare(view.walletKindLabel({}), "")
            fakeBackend.walletState = "configured"
            fakeBackend.savedWalletsJson = JSON.stringify([
                {walletId: "default", id: "default", name: "Everyday", shared: true,
                 configPath: "/w/config.json", storagePath: "/w/storage.json"},
                {walletId: "trip", id: "trip", name: "trip", shared: false,
                 configPath: "/w/wallets/trip/config.json", storagePath: "/w/wallets/trip/storage.json"}])
            var sharedRow = null
            var namedRow = null
            tryVerify(function() {
                sharedRow = findChild(view, "walletName_default")
                namedRow = findChild(view, "walletName_trip")
                return sharedRow !== null && namedRow !== null
            })
            compare(sharedRow.text, "Everyday  \u00b7  default wallet")
            compare(namedRow.text, "trip")
            fakeBackend.savedWalletsJson = "[]"
            fakeBackend.walletState = "open"
        }
        function test_incompleteChainSyncShowsBannerAndDisablesSend() {
            var banner = findChild(view, "syncIncompleteBanner")
            verify(!banner.visible)
            verify(!view.syncIncomplete)
            compare(findChild(view, "sendButton").opacity, 1)
            fakeBackend.syncIncomplete = true
            tryCompare(banner, "visible", true)
            verify(view.syncIncomplete)
            verify(findChild(view, "sendButton").opacity < 1)
            fakeBackend.syncIncomplete = false
            tryCompare(banner, "visible", false)
        }
        function test_createPasswordIsClearedAtDispatch() {
            fakeBackend.walletState = "configured"
            fakeBackend.savedWalletsJson = '[{"id":"default","name":"LEZ Wallet","configPath":"/c","storagePath":"/s"}]'
            view.showCreateAnother = true
            var name = findChild(view, "newWalletName")
            var password = findChild(view, "newWalletPassword")
            var button = findChild(view, "createNamedWalletButton")
            tryVerify(function() { return button.visible })
            var confirmField = findChild(view, "newWalletPasswordConfirm")
            name.text = "fresh"
            password.text = "test-create-pass"
            confirmField.text = "test-create-pass"
            mouseClick(button)
            // Cleared synchronously at the click, before creation runs.
            compare(password.text, "")
            compare(confirmField.text, "")
            compare(findChild(view, "operationOverlayLabel").text, "Creating separate wallet fresh…")
            tryCompare(fakeBackend, "namedCreates", 1)
            verify(fakeBackend.namedCreatePasswordForwarded)
            view.showCreateAnother = false
            name.text = ""
            fakeBackend.savedWalletsJson = "[]"
            fakeBackend.walletState = "open"
        }
        function test_homeCreateAndImportAreLockedWhileAWalletIsOpen() {
            // Returning to the wallet selection screen leaves the backend wallet
            // open; LEZ cannot close it, so create and import must not start.
            var createsBefore = fakeBackend.namedCreates
            var restoresBefore = fakeBackend.restores
            fakeBackend.walletState = "open"
            fakeBackend.sharedWalletState = "available"
            fakeBackend.savedWalletsJson = '[{"id":"default","walletId":"default","name":"LEZ Wallet","shared":true,"configPath":"/c","storagePath":"/s"}]'
            view.walletHomeVisible = true
            var create = findChild(view, "homeCreateWalletButton")
            var importButton = findChild(view, "homeOpenFilesButton")
            var restoreButton = findChild(view, "homeRestorePhraseButton")
            function laidOut(item) {
                return item.visible && item.width > 0 && item.height > 0
            }

            var explanation = findChild(view, "walletSwitchExplanation")
            var notice = findChild(view, "walletHomeNotice")
            var back = findChild(view, "returnToActiveWalletButton")

            tryVerify(function() {
                return !create.visible
                    && !importButton.visible
                    && !restoreButton.visible
                    && laidOut(explanation)
                    && laidOut(back)
            })

            verify(!create.enabled)
            verify(!importButton.enabled)
            verify(!restoreButton.enabled)
            verify(!notice.visible)
            verify(!view.walletMutationAllowed)
            verify(!view.sharedCreationAllowed)

            // Deliberately invoke hidden controls' signals to
            // verify the retained handler-level lifecycle guards.
            create.clicked()
            verify(!view.showCreateAnother)
            compare(view.createKind, "")
            compare(view.walletHomeNotice, view.walletRestartNotice)

            view.walletHomeNotice = ""
            importButton.clicked()
            compare(view.importMode, "")
            compare(view.walletHomeNotice, view.walletRestartNotice)

            view.walletHomeNotice = ""
            restoreButton.clicked()
            compare(view.importMode, "")
            compare(view.walletHomeNotice, view.walletRestartNotice)

            compare(fakeBackend.namedCreates, createsBefore)
            compare(fakeBackend.restores, restoresBefore)
            verify(!notice.visible)

            clickOnboardingAction(back)
            tryCompare(view, "walletHomeVisible", false)
            compare(view.walletState, "open")
            compare(view.walletHomeNotice, "")
            verify(!back.visible)

            // With no wallet open, both actions start as before.
            view.walletHomeNotice = ""
            view.walletHomeVisible = false
            fakeBackend.walletState = "configured"
            enterExistingWalletOptions()
            verify(!back.visible)
            tryVerify(function() { return laidOut(create) })
            compare(create.opacity, 1)
            clickOnboardingAction(create)
            verify(view.showCreateAnother)
            view.resetCreateFlow()
            tryVerify(function() { return laidOut(importButton) })
            clickOnboardingAction(importButton)
            compare(view.importMode, "files")
            view.importMode = ""
            tryVerify(function() { return laidOut(restoreButton) })
            clickOnboardingAction(restoreButton)
            compare(view.importMode, "seed")
            view.importMode = ""
            fakeBackend.savedWalletsJson = "[]"
            fakeBackend.walletState = "open"
        }
        function test_approvalExecuteIsInertWhileSubmissionDisabled() {
            fakeBackend.accountId = "11".repeat(32)
            fakeBackend.approvalTransactionsJson = JSON.stringify([{
                requestId: "3", accountId: "11".repeat(32), destinationAccountId: "22".repeat(32),
                amountLe16Hex: "e8030000000000000000000000000000", kind: "public", status: "pending",
                moduleName: "app_a", origin: "provider"}])
            // Provider approvals require explicit opening.
            verify(!view.approvalVisible)
            var pendingButton = findChild(view, "pendingProviderApprovalButton")
            verify(pendingButton !== null)
            tryVerify(function() { return pendingButton.visible && pendingButton.enabled })
            mouseClick(pendingButton)
            tryVerify(function() { return view.approvalVisible })
            var mouse = findChild(view, "approvalExecuteMouse")
            verify(!mouse.enabled)
            verify(findChild(view, "approvalExecuteButton").children[0].text.indexOf("disabled") >= 0)
            mouseClick(findChild(view, "approvalExecuteButton"))
            wait(50)
            compare(fakeBackend.executes, 0)
            fakeBackend.approvalTransactionsJson = "[]"
            tryVerify(function() { return !view.approvalVisible })
        }
        function test_providerApprovalFullWidthIdentityAndFooter() {
            fakeBackend.lastRejectedProviderId = ""
            var id = "18446744073709551615"
            fakeBackend.accountId = "11".repeat(32)
            fakeBackend.approvalTransactionsJson = JSON.stringify([{
                requestId: id, accountId: "11".repeat(32),
                destinationAccountId: "22".repeat(32),
                amountLe16Hex: "e8030000000000000000000000000000",
                type: "public_native_transfer", accountKind: "public",
                moduleName: "app_a", moduleInstance: "instance"}])
            var pendingButton = findChild(view, "pendingProviderApprovalButton")
            tryVerify(function() { return pendingButton.visible && pendingButton.enabled })
            mouseClick(pendingButton)
            tryVerify(function() { return view.approvalVisible })
            var later = findChild(view, "approvalLaterButton")
            var reject = findChild(view, "approvalRejectButton")
            var send = findChild(view, "approvalExecuteButton")
            tryVerify(function() {
                return later.width >= 100 && reject.width >= 100 && send.width >= 100
                    && later.x + later.width <= reject.x
                    && reject.x + reject.width <= send.x
            })
            verify(!findChild(view, "approvalExecuteMouse").enabled)
            mouseClick(findChild(view, "approvalRejectMouse"))
            compare(fakeBackend.lastRejectedProviderId, id)
            fakeBackend.approvalTransactionsJson = "[]"
            tryVerify(function() { return !view.approvalVisible })
            fakeBackend.approvalTransactionsJson = JSON.stringify([{requestId: 9007199254740992}])
            verify(!view.activeApproval)
            fakeBackend.approvalTransactionsJson = "[]"
        }

        function test_publicProgramProposalCannotExecute() {
            fakeBackend.lastRejectedProviderId = ""
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletProviderTransferAvailable = true
            fakeBackend.accountId = "11".repeat(32)
            fakeBackend.approvalTransactionsJson = JSON.stringify([{
                requestId: "41", type: "public_program_proposal", accountKind: "public",
                accountId: "11".repeat(32), publicProgramId: "22".repeat(32),
                instructionBytes: 2, effectPreview: {kind:"raw_instruction",instructionHex:"0a0b",instructionBytes:2},
                moduleName: "app_a", moduleInstance: "instance"}])
            var pending = findChild(view, "pendingProviderApprovalButton")
            tryVerify(function() { return pending.visible && pending.enabled })
            mouseClick(pending)
            tryVerify(function() { return view.approvalVisible })
            verify(view.publicProgramApproval)
            compare(findChild(view, "programSourceVerificationLabel").text,
                "Source not verified · Not executable")
            verify(!view.providerReviewCandidate)
            verify(!view.approvalExecutable)
            verify(!findChild(view, "approvalExecuteMouse").enabled)
            mouseClick(findChild(view, "approvalRejectMouse"))
            compare(fakeBackend.lastRejectedProviderId, "41")
            fakeBackend.approvalTransactionsJson = "[]"
            fakeBackend.walletExecutionAvailable = false
            fakeBackend.walletProviderTransferAvailable = false
            tryVerify(function() { return !view.approvalVisible })
        }




        // Field Core records each tracked token's zone; one tracked in
        // another zone is not listed. Field Core's program capability name
        // is labelled like the candidate's.
        function test_trackedTokensFromAnotherZoneAndCapabilityNames() {
            var list = findChild(view, "trackedAssetsList")
            var row = {accountId: view.liveAccountId, zoneId: "cc".repeat(32), programId: "77".repeat(32),
                       definitionId: "11".repeat(32), name: "Field Test Token", state: "ready",
                       holdingStatus: "initialized", balanceRaw: "0"}
            var other = JSON.parse(JSON.stringify(row))
            other.state = "other_zone"
            other.definitionId = "12".repeat(32)
            fakeBackend.trackedAssetsJson = JSON.stringify([row, other])
            tryCompare(list, "count", 1)
            row.programEvidence="published_mutable_artifact"
            row.decimals=18;row.symbol="TKNA";row.balanceRaw="9999999999999999999999"
            fakeBackend.trackedAssetsJson=JSON.stringify([row,other])
            tryVerify(function(){return !!list.itemAtIndex(0)})
            tryCompare(findChild(list.itemAtIndex(0),"trackedAssetHoldingStatus"),"text","9,999.999999999999999999 TKNA")
            row.zoneId="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"
            row.programId="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
            row.definitionId="044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8"
            row.programVerified=true;row.name="Token A"
            fakeBackend.trackedAssetsJson=JSON.stringify([row,other])
            tryVerify(function(){return !!list.itemAtIndex(0) && findChild(list.itemAtIndex(0),"trackedAssetTicker").text==="TKNA"})
            compare(findChild(list.itemAtIndex(0),"trackedAssetFullName").text,"Token A")
            tryCompare(findChild(list.itemAtIndex(0),"trackedAssetHoldingStatus"),"text","9,999.999999999999999999")
            compare(findChild(view,"nativeAssetName").text,"Native asset")
            verify(findChild(list.itemAtIndex(0),"trackedAssetHoldingStatus").horizontalAlignment===Text.AlignRight)

            row.holdingStatus="conflicting_token";delete row.balanceRaw
            fakeBackend.trackedAssetsJson=JSON.stringify([row,other])
            tryVerify(function(){
                var item=list.itemAtIndex(0)
                return !!item && findChild(item,"trackedAssetHoldingStatus").text==="Holding unavailable"
            })
            fakeBackend.trackedAssetsJson = "[]"
            var panel = findChild(view, "connectedAppsPanel")
            compare(panel.capabilityLabel("public_program.propose"),
                    panel.capabilityLabel("program.public.propose"))
        }


        function test_privateTrackedHoldingAppearsOnDashboardAndReceive() {
            var oldKind=fakeBackend.accountKind, oldAssets=fakeBackend.trackedAssetsJson
            var list=findChild(view,"trackedAssetsList")
            var dialog=findChild(view,"tokenDiscoveryDialog")
            var chooser=findChild(view,"receiveDialog")
            try {
                fakeBackend.accountKind="private"
                tryCompare(view,"liveAccountKind","private")
                var row={accountId:view.liveAccountId,zoneId:"52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb",
                    programId:"d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9",
                    definitionId:"044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8",
                    name:"Token A",symbol:"TKNA",decimals:18,state:"ready",programVerified:true,
                    programEvidence:"published_mutable_artifact",holdingStatus:"initialized",balanceRaw:"0"}
                var wrong=JSON.parse(JSON.stringify(row));wrong.accountId="fe".repeat(32)
                fakeBackend.trackedAssetsJson=JSON.stringify([row,wrong])
                tryCompare(list,"count",1)
                tryVerify(function(){return !!list.itemAtIndex(0)})
                tryCompare(findChild(list.itemAtIndex(0),"trackedAssetTicker"),"text","TKNA")
                compare(findChild(list.itemAtIndex(0),"trackedAssetFullName").text,"Token A")
                tryCompare(findChild(list.itemAtIndex(0),"trackedAssetHoldingStatus"),"text","0")
                var stale=JSON.parse(JSON.stringify(row));stale.state="unavailable";delete stale.balanceRaw
                fakeBackend.trackedAssetsJson=JSON.stringify([stale,wrong])
                tryCompare(findChild(list.itemAtIndex(0),"trackedAssetHoldingStatus"),"text","Balance unavailable")
                fakeBackend.trackedAssetsJson=JSON.stringify([row,wrong])
                tryVerify(function(){return !!findChild(view,"receiveButton").enabled})
                revealInWallet(findChild(view,"receiveButton"));mouseClick(findChild(view,"receiveButton"))
                tryCompare(chooser,"opened",true)
                var picker=findChild(chooser,"receiveTokenAssetPicker") || findChild(view,"receiveTokenAssetPicker")
                tryCompare(picker,"assetCount",1);tryCompare(picker,"visible",true)
                var choice=findChild(picker,"tokenAssetReceiveChoice")
                tryVerify(function(){return !!choice&&choice.visible&&choice.enabled})
                choice.clicked()
                tryCompare(dialog,"opened",true)
                compare(findChild(dialog,"tokenHeader").title,"Checking token holding…")
                verify(!findChild(dialog,"publicTokenReceiveControls").visible)
            } finally {
                if(dialog.opened)dialog.close()
                if(chooser.opened)chooser.close()
                fakeBackend.accountKind=oldKind
                fakeBackend.trackedAssetsJson=oldAssets
            }
        }

        function test_trackedTokenReceiveUsesReceiveTitleAndNoTrackButton() {
            var previousAssets=fakeBackend.trackedAssetsJson
            var previousKind=fakeBackend.accountKind
            var dialog=findChild(view,"tokenDiscoveryDialog")
            var receive=findChild(view,"receiveButton")
            try {
                fakeBackend.accountKind="public"
                tryVerify(function(){return view.liveAccountKind==="public"&&view.liveAccountId.length>0})
                fakeBackend.trackedAssetsJson=JSON.stringify([{accountId:view.liveAccountId,definitionId:"55".repeat(32),state:"ready",holdingStatus:"initialized",symbol:"TKNA",name:"Token A",balanceRaw:"0"}])
                tryVerify(function(){return receive.visible&&receive.enabled})
                revealInWallet(receive);mouseClick(receive)
                var chooser=findChild(view,"receiveDialog")
                tryCompare(chooser,"opened",true)
                var picker=findChild(chooser,"receiveTokenAssetPicker") || findChild(view,"receiveTokenAssetPicker")
                verify(!!picker)
                tryCompare(picker,"assetCount",1)
                tryCompare(picker,"visible",true)
                var choice
                tryVerify(function(){choice=findChild(picker,"tokenAssetReceiveChoice");return !!choice&&choice.visible&&choice.enabled})
                choice.clicked()
                tryCompare(dialog,"opened",true)
                compare(findChild(dialog,"tokenHeader").title,"Checking token holding…")
                compare(findChild(dialog,"tokenDefinitionInput").text,view.base58FromAccountHex("55".repeat(32)))
                verify(!findChild(dialog,"tokenDefinitionInput").visible && !findChild(dialog,"discoverTokenButton").visible)
                verify(!findChild(dialog,"trackDiscoveredTokenButton").visible)
            } finally { if(dialog.opened)dialog.close();fakeBackend.trackedAssetsJson=previousAssets;fakeBackend.accountKind=previousKind }
        }

        function test_trackedAssociatedZeroUsesVerifiedNestedHolding() {
            var owner=view.liveAccountId
            var row={accountId:owner,zoneId:"52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb",
                programId:"d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9",
                definitionId:"69f1cc53f040cac4e131e9e5ede5c70e7159fb1c6fb475f4ec6bd6561d85db9c",
                name:"Token B",symbol:"TKNB",decimals:18,state:"ready",programVerified:true,
                programEvidence:"published_mutable_artifact",holdingStatus:"conflicting_token",
                publicHoldings:[{holdingKind:"direct",ownerAccountId:owner,holdingAccountId:owner,holdingStatus:"conflicting_token"},
                    {holdingKind:"associated",ownerAccountId:owner,holdingAccountId:"22".repeat(32),holdingStatus:"initialized",balanceRaw:"0"}]}
            var list=findChild(view,"trackedAssetsList")
            try {
                fakeBackend.trackedAssetsJson=JSON.stringify([row])
                tryCompare(list,"count",1)
                tryVerify(function(){return !!list.itemAtIndex(0)})
                tryCompare(findChild(list.itemAtIndex(0),"trackedAssetHoldingStatus"),"text","0")
                row.publicHoldings[1].balanceRaw="1000000000000000001"
                fakeBackend.trackedAssetsJson=JSON.stringify([row])
                tryCompare(findChild(list.itemAtIndex(0),"trackedAssetHoldingStatus"),"text","1.000000000000000001")
                row.publicHoldings[1].holdingStatus="unable_to_verify";delete row.publicHoldings[1].balanceRaw
                fakeBackend.trackedAssetsJson=JSON.stringify([row])
                tryCompare(findChild(list.itemAtIndex(0),"trackedAssetHoldingStatus"),"text","Holding unavailable")
            } finally { fakeBackend.trackedAssetsJson="[]" }
        }

        // Registry evidence is shown beside the bytecode match, as the author's claim:
        // fresh, stale, not registered or unavailable, and never as a verified rebuild.

        function test_canonicalMutableTokenRequiresExactRiskAcknowledgment_data() {
            return [{tag:"sdk",wallet:false},{tag:"wallet",wallet:true}]
        }
        function test_canonicalMutableTokenRequiresExactRiskAcknowledgment(data) {
            var previousZone=fakeBackend.zoneBindingJson
            var previousAccount=fakeBackend.accountId,previousKind=fakeBackend.accountKind
            var zone="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"
            var program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
            var image="f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170"
            var idl="11e6c3044095d33bf6d3ad47b215664e9a8a64b4b02a6a6af5ead405cd8c25a4"
            var definition="dd".repeat(32), signer="11".repeat(32), recipient="22".repeat(32)
            var instruction="02"+recipient+"05"+"00".repeat(15)
            var trust={category:"canonical_testnet_mutable_public_v1", mutable:true, zone:zone, program:program, image:image,
                elfSha256:"543b39e2c967ba5b92356933c9e9864e4315e4f19fb177b72491e2d2a597d313", idlSha256:idl, idlSize:3888,
                sourceCommit:"1a549ea9ef0044ca08f8b4926b85b28bdaf93010", headerSha256:"904486403cb7f9903d24bda330f506cb6265e4c141373c9e74324bc9f58730ce",
                registrySnapshotSha256:"aa".repeat(32),registryStatus:"not_registered"}
            fakeBackend.zoneBindingJson=JSON.stringify({code:"zone_already_bound",pendingReopen:false,zoneId:zone})
            fakeBackend.accountId=signer;fakeBackend.accountKind="public"
            fakeBackend.approvalTransactionsJson=JSON.stringify([{requestId:"51",type:"public_program_proposal",
                accountKind:"public",accountId:signer,publicProgramId:program,tokenDefinition:definition,
                instructionBytes:49,effectPreview:{kind:"raw_instruction",instructionHex:instruction,instructionBytes:49},
                walletToken:data.wallet,moduleName:data.wallet?"Field Wallet":"app_a",moduleInstance:data.wallet?"":"instance"}])
            try {
                var pending=findChild(view,data.wallet?"draftsButton":"pendingProviderApprovalButton")
                tryVerify(function(){return pending.visible&&pending.enabled})
                var registryBefore=fakeBackend.programVerificationCalls
                mouseClick(pending)
                tryVerify(function(){return view.approvalVisible})
                if(data.wallet) { tryCompare(fakeBackend,"programVerificationCalls",registryBefore+1); tryCompare(findChild(view,"programFeeCalculationProgress"),"visible",true) }
                else findChild(view,"verifyProgramSourceButton").clicked()
                var r={ok:true,requestId:"51",programId:program,zoneId:zone,accountId:signer,
                    tokenDefinition:definition,publicationAvailable:true,executionAuthorized:false,tokenTrust:trust,
                    registry:{status:"not_registered",claimVerified:false,claim:null,liveImage:image,loaderImmutable:false},
                    effectPreview:{kind:"raw_instruction",instructionHex:instruction,instructionBytes:49,adapter:null,
                        decoder:"field_token_idl",decodeStatus:"decoded",idlVerified:true,idlSha256:idl,
                        decoded:{message:"Transfer",tag:2,fields:[]}},
                    feeReview:{requestId:"51",unsigned:true,bufferPercent:10,approvalDigest:"bb".repeat(32),
                        feeEstimate:"1",minimumReserve:"2",maxCharge:"3",nextReserve:"3",effectScope:"public_token_pair_v1",
                        signer:signer,program:program,zone:zone,image:image,idlSha256:idl,instructionHex:instruction,
                        tokenDefinition:definition,tokenActor:recipient,tokenAmountRaw:"5",tokenTrust:trust}}
                if(data.wallet) {
                    var calls=fakeBackend.reviewProgramFeeCalls
                    var registry=JSON.parse(JSON.stringify(r));delete registry.feeReview
                    fakeBackend.approvalProgramVerificationJson=JSON.stringify(registry)
                    tryCompare(fakeBackend,"reviewProgramFeeCalls",calls+1)
                }
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(r)
                var confirm=findChild(view,"genericProgramConfirmButton")
                var ack=findChild(view,"programMutableRiskAcknowledgment")
                tryCompare(ack,"visible",true)
                // Acknowledgment is pinned after advanced content, before confirm.
                var viewport=findChild(view,"providerApprovalViewport")
                var footer=findChild(view,"providerApprovalFooter")
                compare(ack.parent, footer.parent)
                tryVerify(function(){return ack.y + 1 >= viewport.y + viewport.height && footer.y + 1 >= ack.y + ack.height})
                verify(!confirm.enabled)
                verifyRiskReviewAccent(ack,confirm,false)
                verify(findChild(view,"programRiskWarning").text.indexOf("does not bind exact code at settlement")>=0)
                ack.clicked()
                tryCompare(confirm,"enabled",true)
                verifyRiskReviewAccent(ack,confirm,true)
                ack.clicked()
                tryCompare(confirm,"enabled",false)
                verifyRiskReviewAccent(ack,confirm,false)
                ack.clicked()
                tryCompare(confirm,"enabled",true)
                r.feeReview.approvalDigest="cc".repeat(32)
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(r)
                tryCompare(confirm,"enabled",false)
                verifyRiskReviewAccent(ack,confirm,false)
                var bad=JSON.parse(JSON.stringify(r));bad.tokenTrust.elfSha256="ff".repeat(32)
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(bad)
                tryCompare(ack,"visible",false)
                verify(!confirm.enabled)
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(r)
                tryCompare(ack,"visible",true)
                ack.clicked()
                tryCompare(confirm,"enabled",true)
                confirm.clicked()
                fakeBackend.approvalBusy=true;fakeBackend.approvalSubmitting=true
                tryCompare(findChild(view,"pendingProgramActivity"),"visible",true)
                verify(findChild(view,"pendingProgramDetail").text.indexOf("5 raw units (precision unavailable)")>=0)
                fakeBackend.approvalBusy=false;fakeBackend.approvalSubmitting=false
                r.registry.status="stale"
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(r)
                tryCompare(confirm,"enabled",false)
            } finally {
                fakeBackend.approvalTransactionsJson="[]"
                fakeBackend.clearApprovalProgramVerification()
                fakeBackend.zoneBindingJson=previousZone
                fakeBackend.accountId=previousAccount;fakeBackend.accountKind=previousKind
                tryVerify(function(){return !view.approvalVisible})
            }
        }
        function test_programVerificationIsExplicitAndContextBound() {
            var previousZone = fakeBackend.zoneBindingJson
            var zone = "ab".repeat(32), program = "22".repeat(32)
            fakeBackend.zoneBindingJson = JSON.stringify({code:"zone_already_bound", pendingReopen:false, zoneId:zone})
            fakeBackend.clearApprovalProgramVerification()
            fakeBackend.programVerificationCalls = 0
            fakeBackend.accountId = "11".repeat(32)
            fakeBackend.approvalTransactionsJson = JSON.stringify([{
                requestId:"51", type:"public_program_proposal", accountKind:"public",accountId:"11".repeat(32),
                publicProgramId:program, instructionBytes:2,effectPreview:{kind:"raw_instruction",instructionHex:"0a0b",instructionBytes:2},
                moduleName:"app_a", moduleInstance:"instance"}])
            try {
                var pending=findChild(view,"pendingProviderApprovalButton")
                tryVerify(function(){return pending.visible && pending.enabled})
                mouseClick(pending)
                tryVerify(function(){return view.approvalVisible})
                var button=findChild(view,"verifyProgramSourceButton"), label=findChild(view,"programSourceVerificationLabel")
                compare(fakeBackend.programVerificationCalls,0)
                tryVerify(function(){return button.enabled && button.visible && button.width > 0 && button.height > 0})
                compare(button.visualRole,"primary")
                compare(button.parent,findChild(view,"providerApprovalFooter"))
                tryVerify(function(){return button.x >= findChild(view,"approvalRejectButton").x + findChild(view,"approvalRejectButton").width})
                verify(!findChild(view,"approvalExecuteButton").visible)
                verify(!findChild(view,"genericProgramConfirmButton").visible)
                verify(!findChild(view,"genericProgramCheckFeeButton").visible)
                wait(40) // allow the newly opened dialog layout to settle before mouse input
                mouseClick(button)
                tryCompare(fakeBackend,"programVerificationCalls",1)
                compare(fakeBackend.programVerificationArguments,["51",program,zone])
                var result={ok:true, requestId:"51", programId:program, zoneId:zone, artifactStatus:"registry_only", executionAuthorized:false,
                    registry:{status:"fresh",claimVerified:false,claim:{name:"Example",version:"1",sourceRepo:"https://example.org",idl:{sha256:"aa".repeat(32)}}},
                    effectPreview:{kind:"raw_instruction",instructionHex:"0a0b",instructionBytes:2,adapter:"untrusted",decoded:{text:"not trusted"}}}
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(result)
                tryCompare(label,"text","Registry image matches · Not executable")
                result.publisher = "terricola"
                result.publisherVerified = true
                result.registry.claim.publisherVerified = true
                fakeBackend.approvalProgramVerificationJson = JSON.stringify(result)
                var publisher = findChild(view, "approvalAppPublisherStatus")
                tryCompare(publisher, "visible", true)
                compare(publisher.text, "Publisher verification: unavailable")
                compare(findChild(view, "programInstructionSizeLabel").text, "2 instruction bytes")
                var raw=findChild(view,"programInstructionPreviewText")
                verify(!raw.visible)
                findChild(view,"programAdvancedToggle").clicked()
                tryCompare(raw,"visible",true)
                compare(raw.text,"Instruction  2 bytes · not decoded\n0a0b")
                compare(raw.textFormat,Text.PlainText)
                compare(findChild(view,"programDecodedFieldsText").visible,false)
                compare(findChild(view,"programDecodeStatusText").text,"Not decoded")
                verify(!view.approvalExecutable)
                // A registry-verified decode bound to the fresh entry's IDL hash: shown,
                // as plain text, escaped values marked, never as an approval.
                var verified=JSON.parse(JSON.stringify(result))
                verified.effectPreview={kind:"raw_instruction",instructionHex:"0a0b",instructionBytes:2,adapter:null,
                    decoder:"registry_idl",decodeStatus:"decoded",idlVerified:true,idlSha256:"aa".repeat(32),
                    decoded:{message:"publish",tag:2,fields:[{path:"text",type:"string",value:"a\\u{202e}b",escaped:true},
                        {path:"username",type:"option<string>",value:"none",escaped:false}]}}
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(verified)
                var fields=findChild(view,"programDecodedFieldsText")
                tryCompare(fields,"visible",true)
                compare(findChild(fields,"programDecodedAdvancedText").textFormat,Text.PlainText)
                compare(fields.text,"Declared inputs · publish (tag 2)\ntext (string) [escaped]: a\\u{202e}b\nusername (option<string>): none")
                compare(raw.text,"Instruction  2 bytes · decoded below\n0a0b")
                compare(findChild(view,"programDecodeStatusText").text,"Decoded with the registered IDL (SHA-256 verified)")
                verify(findChild(view,"programDecodedNote").text.indexOf("does not authorize") >= 0)
                verify(!view.approvalExecutable)
                var gas = findChild(view,"programGas")
                tryCompare(gas,"visible",true)
                compare(findChild(gas,"gas_execution").text,"Not available")
                var quoted=JSON.parse(JSON.stringify(verified))
                quoted.publicationAvailable=true
                quoted.accountId = "11".repeat(32)
                quoted.registry.loaderImmutable = true
                quoted.registry.liveImage = "cc".repeat(32)
                quoted.feeReview={requestId:"51",unsigned:true,bufferPercent:10,approvalDigest:"aa".repeat(32),
                    feeEstimate:"100",minimumReserve:"110",maxCharge:"121",nextReserve:"111",gasLimit:"999",
                    estimatedGas:{execution:"72",storage:"94"},
                    effectScope:"single_public_actor_v1",signer:quoted.accountId,program:program,zone:zone,
                    image:quoted.registry.liveImage,idlSha256:"aa".repeat(32),instructionHex:"0a0b"}
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(quoted)
                tryCompare(findChild(gas,"gas_execution"),"text","72")
                delete quoted.feeReview.estimatedGas
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(quoted)
                tryCompare(gas,"limitOnly",true)
                compare(findChild(gas,"gas_execution").text,"999")
                compare(findChild(gas,"gas_storage").text,"Not available")
                quoted.feeReview.requestId="52"
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(quoted)
                tryCompare(findChild(gas,"gas_execution"),"text","Not available")
                var summary = findChild(view, "programEffectSummary")
                verify(summary.text.indexOf("has not verified a rebuild") >= 0)
                var risk = findChild(view, "programRiskWarning")
                verify(risk.visible && risk.text.indexOf("unlimited spending rights") >= 0)
                var reviewed = JSON.parse(JSON.stringify(verified))
                reviewed.publicationAvailable = true
                reviewed.accountId = "11".repeat(32)
                reviewed.registry.loaderImmutable = true
                reviewed.registry.liveImage = "cc".repeat(32)
                reviewed.sourceRebuild = {status:"recorded_match", localRebuild:true}
                reviewed.effectPreview.decoded.message = "safe_unlimited_approval"
                reviewed.feeReview = {requestId:"51",unsigned:true,bufferPercent:10,approvalDigest:"dd".repeat(32),
                    feeEstimate:"1",minimumReserve:"2",maxCharge:"3",nextReserve:"3",
                    effectScope:"single_public_actor_v1",signer:reviewed.accountId,program:program,zone:zone,
                    image:reviewed.registry.liveImage,idlSha256:"aa".repeat(32),instructionHex:"0a0b"}
                // Before a fee review the registry step is complete. Only
                // Check fee is cyan, and every generic input remains readable.
                var noFee=JSON.parse(JSON.stringify(reviewed));delete noFee.feeReview
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(noFee)
                findChild(view,"programAdvancedToggle").clicked()
                var nextFee=findChild(view,"genericProgramCheckFeeButton")
                tryVerify(function(){return nextFee.visible && nextFee.enabled})
                compare(nextFee.visualRole,"primary")
                compare(nextFee.parent,findChild(view,"providerApprovalFooter"))
                compare(nextFee.text,"Review fee")
                verify(!findChild(view,"genericProgramConfirmButton").visible)
                verify(!findChild(view,"approvalExecuteButton").visible)
                verify(!button.visible)
                compare(fields.text,"Action · safe_unlimited_approval\ntext [escaped] · a\\u{202e}b\nusername · none")
                var more=JSON.parse(JSON.stringify(noFee))
                var longId="ab".repeat(32), timestamp="1798533779235"
                more.effectPreview.decoded.fields.push({path:"submission_id",type:"bytes32",value:longId,escaped:false},
                    {path:"timestamp_ms",type:"u64",value:timestamp,escaped:false})
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(more)
                tryVerify(function(){return !!findChild(fields,"programDecodedValue_2") && !!findChild(fields,"programDecodedValue_3")})
                var idValue=findChild(fields,"programDecodedValue_2"),timeValue=findChild(fields,"programDecodedValue_3")
                compare(idValue.text,longId);compare(timeValue.text,timestamp)
                compare(idValue.horizontalAlignment,Text.AlignLeft);compare(timeValue.horizontalAlignment,Text.AlignLeft)
                compare(idValue.textFormat,Text.PlainText);compare(idValue.font.letterSpacing,0)
                verify(fields.text.indexOf(longId)>=0 && fields.text.indexOf(timestamp)>=0)
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(noFee)
                findChild(view,"programAdvancedToggle").clicked()
                fakeBackend.approvalProgramVerificationJson = JSON.stringify(reviewed)
                var confirm = findChild(view,"genericProgramConfirmButton")
                tryCompare(confirm,"enabled",true)
                verify(summary.text.indexOf("immutable program image") >= 0)
                verify(summary.text.indexOf("has not verified a rebuild") >= 0)
                verify(summary.text.indexOf("Only this signer's record in this program") >= 0)
                verify(summary.text.indexOf("Network fees only") >= 0)
                verify(risk.visible)
                findChild(view,"programAdvancedToggle").clicked()
                verify(!findChild(view,"programGas").visible)
                verify(!findChild(view,"programInstructionPreviewText").visible)
                verify(summary.text.indexOf("Estimated fee") < 0)
                var feeSummary=findChild(view,"genericProgramFeeSummary")
                verify(feeSummary.visible && feeSummary.text.indexOf("Maximum debit") >= 0)
                verify(risk.visible && confirm.enabled)
                compare(confirm.visualRole,"primary")
                compare(confirm.parent,findChild(view,"providerApprovalFooter"))
                verify(!nextFee.visible && !button.visible)
                verify(risk.text.indexOf("unlimited spending rights") < 0)
                verify(summary.text.indexOf("network fee only") >= 0)

                confirm.clicked()
                fakeBackend.approvalBusy=true;fakeBackend.approvalSubmitting=true
                tryCompare(findChild(view,"pendingProgramActivity"),"visible",true)
                verify(findChild(view,"pendingProgramDetail").text.indexOf("Program call")>=0)
                verify(!findChild(view,"providerApprovalDialog").visible && !view.accountControlsEnabled)
                fakeBackend.approvalBusy=false;fakeBackend.approvalSubmitting=false
                var readiness = findChild(view, "programApprovalReadiness")
                var unavailable = JSON.parse(JSON.stringify(reviewed))
                unavailable.publicationAvailable = false
                unavailable.publicationBlocker = "account_or_grant_unavailable"
                fakeBackend.approvalProgramVerificationJson = JSON.stringify(unavailable)
                tryCompare(readiness, "text", "The selected account or app permission is no longer eligible.")
                verify(!confirm.enabled)
                unavailable.publicationBlocker = "quote_helper_unavailable"
                fakeBackend.approvalProgramVerificationJson = JSON.stringify(unavailable)
                tryCompare(readiness, "text", "The installed wallet cannot measure this program's fee.")
                for (var k of ["signer","program","image","zone","idlSha256","instructionHex","effectScope"]) {
                    var changed = JSON.parse(JSON.stringify(reviewed))
                    changed.feeReview[k] = "ff".repeat(32)
                    fakeBackend.approvalProgramVerificationJson = JSON.stringify(changed)
                    tryCompare(confirm,"enabled",false)
                    verify(summary.text.indexOf("immutable program image") < 0)
                }
                reviewed.registry.loaderImmutable = false
                fakeBackend.approvalProgramVerificationJson = JSON.stringify(reviewed)
                tryCompare(label, "text", "Mutable program · Blocked")
                verify(!confirm.enabled)
                reviewed.registry.status = "not_registered"
                fakeBackend.approvalProgramVerificationJson = JSON.stringify(reviewed)
                tryCompare(label, "text", "Mutable · Not registered · Blocked")
                verify(!confirm.enabled)
                // Bound to the fresh entry: another IDL hash, or a stale entry, shows nothing decoded.
                var wrongBytes=JSON.parse(JSON.stringify(verified)); wrongBytes.effectPreview.instructionHex="0c0d"
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(wrongBytes)
                tryCompare(fields,"visible",false)
                tryCompare(raw,"visible",false)
                var mismatch=JSON.parse(JSON.stringify(verified)); mismatch.effectPreview.idlSha256="bb".repeat(32)
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(mismatch)
                tryCompare(fields,"visible",false)
                compare(findChild(view,"programDecodeStatusText").text,"Not decoded: the registered IDL is malformed")
                var staleDecode=JSON.parse(JSON.stringify(verified)); staleDecode.registry.status="stale"
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(staleDecode)
                tryCompare(fields,"visible",false)
                var notAttached=JSON.parse(JSON.stringify(result))
                notAttached.effectPreview={kind:"raw_instruction",instructionHex:"0a0b",instructionBytes:2,adapter:null,
                    decoder:"registry_idl",decodeStatus:"idl_not_attached",idlVerified:false,idlSha256:null,decoded:null}
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(notAttached)
                tryCompare(findChild(view,"programDecodeStatusText"),"text","Not decoded: registered IDL not attached. In the app, retry the IDL check for this request, then Check Registry here.")
                compare(fields.visible,false)
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(result)
                result.registry.status="stale"; fakeBackend.approvalProgramVerificationJson=JSON.stringify(result)
                tryCompare(label,"text","Registry stale · Not executable")
                result.registry.status="not_registered"; fakeBackend.approvalProgramVerificationJson=JSON.stringify(result)
                tryCompare(label,"text","Not registered · Not executable")
                result.zoneId="bc".repeat(32); fakeBackend.approvalProgramVerificationJson=JSON.stringify(result)
                tryCompare(raw,"visible",false)
                verify(!view.approvalExecutable)
            } finally {
                fakeBackend.approvalTransactionsJson="[]"
                fakeBackend.clearApprovalProgramVerification()
                fakeBackend.zoneBindingJson=previousZone
                tryVerify(function(){return !view.approvalVisible})
            }
        }
        function test_associatedTokenReviewBindsBothProgramsAndExactHolding_data() {
            return [{tag:"public",privateRoute:false,foreign:false},{tag:"owned_private",privateRoute:true,foreign:false},
                {tag:"foreign_private",privateRoute:true,foreign:true},{tag:"foreign_fee_refusal",privateRoute:true,foreign:true,feeRefusal:true}]
        }
        function test_associatedTokenReviewBindsBothProgramsAndExactHolding(data) {
            var previousZone=fakeBackend.zoneBindingJson,previousAccount=fakeBackend.accountId
            var zone="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"
            var token="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
            var ata="b1299858809b9be2983f9bb716da31c376bcc5057fb3b6ff22a30ea6e79a5541"
            var source="11".repeat(32),holding="22".repeat(32),dest="33".repeat(32),definition="044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8"
            var trust={category:"canonical_testnet_mutable_public_v1",mutable:true,zone:zone,program:token,
                image:"f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170",
                elfSha256:"543b39e2c967ba5b92356933c9e9864e4315e4f19fb177b72491e2d2a597d313",
                idlSha256:"11e6c3044095d33bf6d3ad47b215664e9a8a64b4b02a6a6af5ead405cd8c25a4",idlSize:3888,
                sourceCommit:"1a549ea9ef0044ca08f8b4926b85b28bdaf93010",headerSha256:"904486403cb7f9903d24bda330f506cb6265e4c141373c9e74324bc9f58730ce",
                registrySnapshotSha256:"aa".repeat(32),registryStatus:"not_registered"}
            var at={program:ata,image:"0506eb887d8a4c2bc137ab322e98b7f5c03f24a0582ea4de62b88fc099004465",
                elf:"f31e06c9318a556c91ab21e72bc8f38c8047001d60d2c2843af75d68f12247d9",idl:"39393cdda18b7e428bedd66007b4242955ef6579d6189465636b650d6361c5f7",
                header:"c452580819d408f68be7657c0fc1d6efa54c666d4bd53bc18426ad5065f9dbea",registry:"bb".repeat(32),mutable:true,
                sourceRebuild:"matched",artifactStatus:"deployment_image_verified",declaredSourceCommit:trust.sourceCommit}
            var terms={associatedOperation:"transfer",sourceKind:"associated",destinationKind:"holding",sourceHolding:holding,
                destinationHolding:dest,destinationOwner:"",destinationInput:dest,tokenDefinition:definition,tokenProgramId:token,
                ataProgramId:ata,tokenAmountLe16:"05"+"00".repeat(15)}
            // The actual public ATA Transfer wire starts with 01.
            var bytes="01"+token+definition+dest+terms.tokenAmountLe16,route=data.privateRoute
                ? (data.foreign?"public_associated_to_foreign_private_token_v1":"public_associated_to_owned_private_token_v1")
                : "public_associated_token_v1"
            if(data.privateRoute) {
                terms.destinationKind=data.foreign?"foreign_private":"owned_private"
                terms.tokenPrivateRecipient=dest
                terms.ataImageBound=false;terms.tokenImageBound=!data.foreign
                terms.deliveryMode=data.foreign?"clear":"atomic"
                if(data.foreign)Object.assign(terms,{asyncDeliveryRisk:true,tokenReceiveRequestSha256:"ae".repeat(32),recipientInitializationTx:"be".repeat(32),recipientInitializationPayer:"ce".repeat(32)})
            }
            var request={requestId:"51",type:"public_program_proposal",walletToken:true,accountKind:"public",accountId:source,
                publicProgramId:ata,tokenRoute:route,instructionBytes:bytes.length/2,effectPreview:{kind:"raw_instruction",instructionHex:bytes,instructionBytes:bytes.length/2},
                moduleName:"Field Wallet",moduleInstance:""}
            Object.assign(request,terms)
            fakeBackend.zoneBindingJson=JSON.stringify({code:"zone_already_bound",pendingReopen:false,zoneId:zone})
            view.openedProviderApprovalKey=""
            fakeBackend.accountId=source;fakeBackend.approvalTransactionsJson=JSON.stringify([request])
            try {
                var pending=findChild(view,"draftsButton")
                tryVerify(function(){return pending.visible && pending.enabled})
                var callsBefore=fakeBackend.reviewProgramFeeCalls
                var privateCallsBefore=fakeBackend.privateTokenReviewCalls
                var registryBefore=fakeBackend.programVerificationCalls
                mouseClick(pending);tryVerify(function(){return view.approvalVisible})
                tryCompare(fakeBackend,"programVerificationCalls",registryBefore+1)
                var progress=findChild(view,"programFeeCalculationProgress")
                tryCompare(progress,"visible",true)
                compare(findChild(view,"providerApprovalHeader").title,data.foreign?"Checking recipient…":"Calculating fee…")
                verify(findChild(view,"providerApprovalDialog").width<=320)
                verify(findChild(view,"providerApprovalDialog").height<=208)
                verify(!findChild(view,"providerApprovalViewport").visible)
                verify(!findChild(view,"providerApprovalFooter").visible)
                verify(!findChild(view,"programMutableRiskAcknowledgment").visible)
                var keep=findChild(view,"walletTokenQuoteLater")
                verify(keep.visible)
                compare(keep.text,"Keep draft")
                verify(keep.visualRole==="secondary")
                tryVerify(function(){return !keep.contentItem.truncated})
                verify(findChild(view,"programApprovalReadiness").text.indexOf("Saved in Drafts. Nothing signed or sent.")>=0)
                verify(!view.walletTokenInitialization)
                compare(view.approvalFungibleSymbol,"")
                compare(view.approvalPresentationSymbol,"TKNA")
                var unknown=Object.assign({},request,{tokenDefinition:"aa".repeat(32)})
                compare(view.requestedFungibleSymbol(unknown),"")
                var wrongProgram=Object.assign({},request,{tokenProgramId:"aa".repeat(32)})
                compare(view.requestedFungibleSymbol(wrongProgram),"")
                // Only the trusted incomplete-history marker resumes an
                // unsigned registry read. Ordinary failure requires Retry.
                if(data.foreign) {
                    fakeBackend.approvalProgramVerificationJson=JSON.stringify({ok:false,requestId:"51",programId:ata,zoneId:zone,
                        executionAuthorized:false,publicationBlocker:"recipient_verification_in_progress"})
                    tryCompare(fakeBackend,"programVerificationCalls",registryBefore+2)
                    verify(progress.visible)
                    fakeBackend.approvalProgramVerificationJson=JSON.stringify({ok:false,requestId:"51",programId:ata,zoneId:zone,
                        executionAuthorized:false,publicationBlocker:"recipient_verification_in_progress"})
                    tryCompare(fakeBackend,"programVerificationCalls",registryBefore+3)
                    verify(progress.visible)
                    fakeBackend.approvalProgramVerificationJson=JSON.stringify({ok:false,requestId:"51",programId:ata,zoneId:zone,
                        executionAuthorized:false,publicationBlocker:"source_rpc_unavailable"})
                    tryCompare(progress,"visible",false)
                    compare(findChild(view,"walletReviewFeeButton").text,"Retry verification")
                    verify(!findChild(view,"genericProgramConfirmButton").enabled)
                    compare(fakeBackend.privateTokenReviewCalls,privateCallsBefore)
                    findChild(view,"walletReviewFeeButton").clicked()
                    tryCompare(fakeBackend,"programVerificationCalls",registryBefore+4)
                } else {
                    fakeBackend.approvalProgramVerificationJson=JSON.stringify({ok:false,requestId:"51",programId:ata,zoneId:zone,executionAuthorized:false})
                    tryCompare(progress,"visible",false)
                    verify(findChild(view,"walletReviewFeeButton").visible)
                    compare(fakeBackend.reviewProgramFeeCalls,callsBefore)
                    compare(fakeBackend.privateTokenReviewCalls,privateCallsBefore)
                    findChild(view,"walletReviewFeeButton").clicked()
                    tryCompare(fakeBackend,"programVerificationCalls",registryBefore+2)
                }
                fakeBackend.approvalProgramVerificationBusy=true
                var r={ok:true,requestId:"51",accountId:source,zoneId:zone,programId:ata,tokenRoute:route,associatedTokenReviewAvailable:true,
                    mutableProgramRisk:true,tokenTrust:trust,ataTrust:at,executionAuthorized:false,ownedPrivateReviewAvailable:data.privateRoute,associatedPrivateTokenReviewAvailable:data.privateRoute,
                    effectPreview:{decodeStatus:"decoded",instructionHex:bytes,effectScope:route},
                    registry:{status:"not_registered",claimVerified:false,loaderImmutable:false,liveImage:at.image,claim:null}}
                Object.assign(r,terms);fakeBackend.approvalProgramVerificationJson=JSON.stringify(r)
                fakeBackend.approvalProgramVerificationBusy=false
                var check=findChild(view,"genericProgramCheckFeeButton"),confirm=findChild(view,"genericProgramConfirmButton")
                tryCompare(check,"enabled",true);verify(!confirm.enabled)
                if(data.privateRoute) tryCompare(fakeBackend,"privateTokenReviewCalls",privateCallsBefore+1)
                else tryCompare(fakeBackend,"reviewProgramFeeCalls",callsBefore+1)
                fakeBackend.approvalProgramVerificationBusy=true
                tryCompare(progress,"visible",true)
                verify(!findChild(view,"providerApprovalFooter").enabled)
                if(data.feeRefusal) {
                    fakeBackend.approvalProgramVerificationBusy=false
                    fakeBackend.approvalError="Fee check unverified. Check Activity; do not retry."
                    fakeBackend.approvalTransactionsJson="[]"
                    tryVerify(function(){return !view.approvalVisible})
                    var lost=findChild(view,"missingTokenReviewNotice")
                    tryCompare(lost,"opened",true)
                    verify(view.walletReviewNoticeText.indexOf("#51")>=0)
                    verify(view.walletReviewNoticeText.indexOf("Activity and Drafts")>=0)
                    verify(!confirm.enabled)
                    compare(fakeBackend.privateTokenReviewCalls,privateCallsBefore+1)
                    lost.close()
                    tryCompare(lost,"opened",false)
                    return
                }
                r.feeReview={requestId:"51",effectScope:route,unsigned:true,bufferPercent:10,approvalDigest:"dd".repeat(32),signer:source,program:ata,zone:zone,
                    image:at.image,idlSha256:at.idl,tokenAmountRaw:"5",instructionHex:bytes,tokenTrust:trust,ataTrust:at,mutableProgramRisk:true,
                    feeEstimate:"1",minimumReserve:"2",maxCharge:"3",nextReserve:"3",gasLimit:"10"}
                Object.assign(r.feeReview,terms)
                if(data.privateRoute)Object.assign(r.feeReview,{associatedPrivateTokenReviewAvailable:true,payer:source,payerKind:"public",publicFeePayerVisible:true,recipient:dest,recipientKind:terms.destinationKind})
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(r)
                fakeBackend.approvalProgramVerificationBusy=false
                tryCompare(progress,"visible",false)
                verify(findChild(view,"providerApprovalViewport").visible)
                verify(findChild(view,"providerApprovalFooter").visible)
                compare(findChild(view,"providerApprovalHeader").title,"Review token transaction")
                var risk=findChild(view,"programMutableRiskAcknowledgment")
                tryCompare(confirm,"enabled",false)
                verifyRiskReviewAccent(risk,confirm,false)
                risk.clicked();tryCompare(confirm,"enabled",true)
                verifyRiskReviewAccent(risk,confirm,true)
                compare(confirm.text,"Confirm and send")
                compare(findChild(view,"approvalLaterButton").text,"Keep draft")
                compare(findChild(view,"approvalRejectButton").text,"Cancel draft")
                verify(findChild(view,"programEffectSummary").text.indexOf("Initialize an empty")<0)
                verify(findChild(view,"programRiskWarning").text.indexOf(data.privateRoute ? (data.foreign?"Neither program image":"proof binds the token image") : "Both programs are mutable")>=0)
                if(data.privateRoute)verify(findChild(view,"programRiskWarning").text.indexOf("recipient address and amount are public")>=0)

                verify(findChild(view,"programEffectSummary").text.indexOf("Definition ·")<0)
                verify(findChild(view,"programEffectSummary").text.indexOf("Network ·")<0)
                verify(findChild(view,"programEffectSummary").text.indexOf(dest)<0)
                verify(findChild(view,"programEffectSummary").text.indexOf("Allowance")<0)
                findChild(view,"programAdvancedToggle").clicked()
                verify(findChild(view,"programEffectSummary").text.indexOf("Token and associated program sources matched by Field.")>=0)
                findChild(view,"programAdvancedToggle").clicked()
                verify(findChild(view,"programEffectSummary").text.indexOf("0.000000000000000005 TKNA")>=0)
                for(var key of ["destinationHolding","sourceHolding","destinationInput","tokenAmountLe16","instructionHex","ataTrust","tokenTrust"]){
                    var altered=JSON.parse(JSON.stringify(r));altered.feeReview[key]="ff"
                    fakeBackend.approvalProgramVerificationJson=JSON.stringify(altered);tryCompare(confirm,"enabled",false)
                }
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(r)
                tryCompare(confirm,"enabled",false);findChild(view,"programMutableRiskAcknowledgment").clicked();tryCompare(confirm,"enabled",true)
                confirm.clicked()
                if(data.privateRoute)compare(fakeBackend.privateTokenExecuteDigest,"mutable-ata-private-v1/"+r.feeReview.approvalDigest)
                else compare(fakeBackend.associatedExecuteArguments,["51","mutable-ata-v1/"+r.feeReview.approvalDigest])
                // Backend consumes the quote before starting submission.
                delete r.feeReview
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(r)
                fakeBackend.approvalBusy=true;fakeBackend.approvalSubmitting=true
                var submit=findChild(view,"walletReviewFeeButton")
                tryCompare(findChild(view,"pendingProgramActivity"),"visible",true)
                verify(findChild(view,"pendingProgramSpinner").running)
                verify(!submit.visible && !submit.enabled)
                verify(!findChild(view,"providerApprovalViewport").visible)
                verify(!findChild(view,"providerApprovalDialog").visible)
                verify(!findChild(view,"walletScroll").enabled)
                verify(!view.accountControlsEnabled)
                compare(findChild(view,"pendingProgramTitle").text,"Pending · preparing / submitting")
                fakeBackend.approvalBusy=false;fakeBackend.approvalSubmitting=false
                fakeBackend.approvalError="Outcome not confirmed. Check request status before taking further action."
                fakeBackend.approvalStatusUncertain=true
                tryCompare(submit,"text","Check status")
                verify(!findChild(view,"approvalRejectButton").enabled)
                compare(findChild(view,"approvalLaterButton").text,"Close")
                verify(!confirm.enabled)
                if(data.foreign) {
                    request.unsignedRetryCertified=false
                    fakeBackend.approvalTransactionsJson=JSON.stringify([request])
                    fakeBackend.approvalStatusUncertain=false
                    tryCompare(submit,"text","Check status")
                    verify(!findChild(view,"approvalRejectButton").enabled)
                    verify(!confirm.enabled)
                    request.unsignedRetryCertified=true
                    fakeBackend.approvalTransactionsJson=JSON.stringify([request])
                    tryCompare(submit,"text","Retry fee review")
                }
                tryCompare(findChild(view,"programApprovalReadiness"),"text","Read the result above before proceeding.")
            }finally{
                fakeBackend.approvalBusy=false;fakeBackend.approvalSubmitting=false;fakeBackend.approvalStatusUncertain=false;fakeBackend.approvalError=""
                fakeBackend.approvalTransactionsJson="[]";fakeBackend.clearApprovalProgramVerification()
                fakeBackend.zoneBindingJson=previousZone;fakeBackend.accountId=previousAccount
                tryVerify(function(){return !view.approvalVisible})
            }
        }
        function test_ownedPrivateTokenReviewUsesDedicatedConfirmation_data() {
            return [
                {tag:"public_to_owned_private",route:"public_to_owned_private_token_v1",sourceKind:"public",recipientKind:"owned_private"},
                {tag:"private_to_public",route:"private_to_public_token_v1",sourceKind:"private",recipientKind:"public"},
                {tag:"private_to_owned_private",route:"private_to_owned_private_token_v1",sourceKind:"private",recipientKind:"owned_private"},
                {tag:"private_initialize",route:"private_token_initialize_v1",sourceKind:"private",recipientKind:"token_definition"},
                {tag:"external_public",route:"public_to_foreign_private_token_v1",sourceKind:"public",recipientKind:"foreign_private"},
                {tag:"external_private",route:"private_to_foreign_private_token_v1",sourceKind:"private",recipientKind:"foreign_private"},
                {tag:"receive_link",route:"private_token_receive_link_v1",sourceKind:"public",recipientKind:"owned_private"},
                {tag:"wallet_public_to_owned_private",route:"public_to_owned_private_token_v1",sourceKind:"public",recipientKind:"owned_private",wallet:true},
                {tag:"wallet_private_to_public",route:"private_to_public_token_v1",sourceKind:"private",recipientKind:"public",wallet:true},
                {tag:"wallet_private_to_owned_private",route:"private_to_owned_private_token_v1",sourceKind:"private",recipientKind:"owned_private",wallet:true},
                {tag:"wallet_external_public",route:"public_to_foreign_private_token_v1",sourceKind:"public",recipientKind:"foreign_private",wallet:true},
                {tag:"wallet_external_private",route:"private_to_foreign_private_token_v1",sourceKind:"private",recipientKind:"foreign_private",wallet:true}
            ]
        }
        function test_ownedPrivateTokenReviewUsesDedicatedConfirmation(data) {
            var previousZone=fakeBackend.zoneBindingJson
            var previousAccount=fakeBackend.accountId, previousKind=fakeBackend.accountKind
            var zone="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb",program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9",source="11".repeat(32)
            var trust={category:"canonical_testnet_mutable_public_v1",mutable:true,zone:zone,program:program,
                image:"f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170",
                elfSha256:"543b39e2c967ba5b92356933c9e9864e4315e4f19fb177b72491e2d2a597d313",
                idlSha256:"11e6c3044095d33bf6d3ad47b215664e9a8a64b4b02a6a6af5ead405cd8c25a4",idlSize:3888,
                sourceCommit:"1a549ea9ef0044ca08f8b4926b85b28bdaf93010",headerSha256:"904486403cb7f9903d24bda330f506cb6265e4c141373c9e74324bc9f58730ce",
                registrySnapshotSha256:"aa".repeat(32),registryStatus:"not_registered"}
            var recipient="33".repeat(32),definition="44".repeat(32),units="05"+"00".repeat(15)
            var route=data.route, link=route==="private_token_receive_link_v1", foreign=data.recipientKind==="foreign_private", initializing=route==="private_token_initialize_v1"||link
            var walletMode=initializing||data.wallet===true
            if(initializing){if(!link)recipient=definition;units=""}
            fakeBackend.accountId=source;fakeBackend.accountKind=data.sourceKind
            var bytes=initializing?"01"+definition:"02"+recipient+units
            fakeBackend.zoneBindingJson=JSON.stringify({code:"zone_already_bound",pendingReopen:false,zoneId:zone})
            fakeBackend.privateTokenReviewCalls=0
            fakeBackend.privateTokenExecuteCalls=0
            var request={
                requestId:"51",type:"public_program_proposal",accountKind:data.sourceKind,accountId:source,
                publicProgramId:program,tokenRoute:route,tokenDefinition:definition,tokenPrivateRecipient:recipient,
                instructionBytes:initializing?33:49,effectPreview:{kind:"raw_instruction",instructionHex:bytes,instructionBytes:initializing?33:49},walletToken:walletMode,moduleName:walletMode?"Field Wallet":"app_a",moduleInstance:walletMode?"":"instance"}
            var terms=foreign?{asyncDeliveryRisk:true,deliveryMode:data.sourceKind==="private"?"sealed":"clear",
                tokenReceiveRequestSha256:"ae".repeat(32),recipientInitializationTx:"be".repeat(32),recipientInitializationPayer:"ce".repeat(32)}:
                link?{initializationPrivacyLink:true}:{}
            Object.assign(request,terms)
            fakeBackend.approvalTransactionsJson=JSON.stringify([request])
            try {
                var pending=findChild(view,walletMode?"draftsButton":"pendingProviderApprovalButton")
                tryVerify(function(){return pending.visible && pending.enabled})
                var registryBefore=fakeBackend.programVerificationCalls
                mouseClick(pending)
                tryVerify(function(){return view.approvalVisible})
                var bindingNotice=findChild(view,"privateTokenInitializationBindingNotice")
                if(walletMode) {
                    tryCompare(fakeBackend,"programVerificationCalls",registryBefore+1)
                    tryCompare(findChild(view,"programFeeCalculationProgress"),"visible",true)
                    verify(!bindingNotice.visible)
                } else findChild(view,"verifyProgramSourceButton").clicked()
                var r={ok:true,requestId:"51",programId:program,zoneId:zone,accountId:source,
                    tokenRoute:route,tokenPrivateRecipient:recipient,tokenDefinition:definition,tokenAmountLe16:units,
                    ownedPrivateReviewAvailable:true,publicationAvailable:false,executionAuthorized:false,
                    tokenTrust:trust,registry:{status:"not_registered",claimVerified:false,loaderImmutable:false,liveImage:trust.image,claim:null}}
                Object.assign(r,terms)
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(r)
                var check=findChild(view,"genericProgramCheckFeeButton"),confirm=findChild(view,"genericProgramConfirmButton")
                verify(!confirm.enabled)
                if(!walletMode) { tryCompare(check,"enabled",true); check.clicked() }
                tryCompare(fakeBackend,"privateTokenReviewCalls",1)
                r.feeReview={requestId:"51",unsigned:true,bufferPercent:10,approvalDigest:"dd".repeat(32),
                    feeEstimate:"1",minimumReserve:"2",maxCharge:"3",nextReserve:"3",effectScope:route,
                    signer:source,payer:source,payerKind:data.sourceKind,publicFeePayerVisible:data.sourceKind==="public",
                    tokenDefinition:definition,tokenAmountRaw:initializing?"":"5",recipient:recipient,recipientKind:data.recipientKind,
                    program:program,zone:zone,image:r.registry.liveImage,idlSha256:trust.idlSha256,tokenTrust:trust}
                Object.assign(r.feeReview,terms)
                if(data.sourceKind==="private") {
                    delete r.feeReview.maxCharge
                    delete r.feeReview.nextReserve
                    r.feeReview.feeReserve="2"
                    r.feeReview.reserveIsMaximum=false
                    r.feeReview.nativeClaimCount=4
                    r.feeReview.nativeClaimAmount="9"
                    r.feeReview.nativeClaimLimit=4
                    r.feeReview.nativeClaimsMayChange=true
                }
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(r)
                tryCompare(confirm,"enabled",false)
                findChild(view,"programMutableRiskAcknowledgment").clicked()
                tryCompare(confirm,"enabled",true)
                verify(bindingNotice.visible===initializing)
                verify(findChild(view,"programEffectSummary").text.indexOf(initializing?"Initialize":"5 raw units")>=0)
                if(data.sourceKind==="public"&&!initializing)
                    verify(findChild(view,"programRiskWarning").text.indexOf("recipient address and amount are public")>=0)

                if(data.sourceKind==="private") {
                    var feeText=findChild(view,"genericProgramFeeSummary").text
                    verify(feeText.indexOf("reserve")>=0 || feeText.indexOf("Reserve")>=0)
                    verify(feeText.indexOf("Maximum debit")<0)
                    verify(findChild(view,"programRiskWarning").text.indexOf("deployer")>=0)
                }
                for(var key of ["recipient","payer","tokenDefinition","tokenAmountRaw","effectScope","publicFeePayerVisible"].concat(Object.keys(terms))){
                    var altered=JSON.parse(JSON.stringify(r))
                    altered.feeReview[key]="ff"
                    fakeBackend.approvalProgramVerificationJson=JSON.stringify(altered)
                    tryCompare(confirm,"enabled",false)
                }
                fakeBackend.approvalProgramVerificationJson=JSON.stringify(r)
                tryCompare(confirm,"enabled",false)
                findChild(view,"programMutableRiskAcknowledgment").clicked()
                tryCompare(confirm,"enabled",true)
                confirm.clicked()
                compare(fakeBackend.privateTokenExecuteCalls,1)
                compare(fakeBackend.privateTokenExecuteDigest,(foreign?"async-token-v1/":link?"token-link-v1/":"mutable-testnet-v1/")+r.feeReview.approvalDigest)
                fakeBackend.approvalSubmitting=true;fakeBackend.approvalBusy=true
                tryCompare(findChild(view,"pendingProgramActivity"),"visible",true)
                verify(!view.accountControlsEnabled && !findChild(view,"providerApprovalDialog").visible)
                var detail=findChild(view,"pendingProgramDetail").text
                verify(detail.indexOf(initializing?"Initialize":"5 raw units (precision unavailable)")>=0,detail)
                if(foreign)verify(detail.indexOf("Another private wallet")>=0,detail)
            } finally {
                fakeBackend.approvalSubmitting=false;fakeBackend.approvalBusy=false
                fakeBackend.approvalTransactionsJson="[]"
                fakeBackend.clearApprovalProgramVerification()
                fakeBackend.zoneBindingJson=previousZone
                fakeBackend.accountId=previousAccount;fakeBackend.accountKind=previousKind
                tryVerify(function(){return !view.approvalVisible})
            }
        }
        // An app's transfer proposal: "Review in Send" opens Send with the
        // proposal's exact recipient and amount, fixed; Continue adopts it
        // (never the wallet's own prepare). Only from the requested account,
        // and only when Field marks it adoptable.
        function test_appTransferIsReviewedInSendFromTheRequestedAccount() {
            var zone = "ab".repeat(32)
            var previousAccount = fakeBackend.accountId
            var previousAccounts = fakeBackend.accountsJson
            fakeBackend.zoneBindingJson = JSON.stringify({code: "zone_already_bound",
                pendingReopen: false, zoneId: zone})
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var payer = "11".repeat(32)
            var a = {requestId: "77", accountId: payer, zoneId: zone, adoptable: true,
                destinationAccountId: sendRecipientId, amountLe16Hex: "e8030000000000000000000000000000",
                type: "public_native_transfer", accountKind: "public", moduleName: "shop", moduleInstance: "",
                publisher: "terricola", author: "lns:terricola", publisherVerified: true, publisherStatus: "verified"}
            try {
                fakeBackend.adoptCalls = []
                fakeBackend.prepareCalls = []
                fakeBackend.accountsJson = JSON.stringify([{accountId:previousAccount,accountKind:"public",name:"Public account 2"},{accountId:payer,accountKind:"public",name:"Public account 1"}])
                fakeBackend.approvalTransactionsJson = JSON.stringify([a])
                var pending = findChild(view, "pendingProviderApprovalButton")
                tryVerify(function() { return pending.visible && pending.enabled })
                mouseClick(pending)
                var otherDialog=findChild(view,"emptyRequestsDialog")
                tryCompare(otherDialog,"opened",true)
                verify(!view.approvalVisible)
                verify(!pending.primaryAction && pending.pending)
                var handoff=null
                tryVerify(function(){var list=findChild(view,"otherAppRequestAccountsRepeater");handoff=list ? list.itemAt(0) : null;return handoff && handoff.enabled && handoff.text.indexOf("Public account 1")>=0})
                handoff.clicked()
                tryCompare(fakeBackend,"accountId",payer)
                tryCompare(otherDialog,"opened",false)
                verify(!view.approvalVisible) // switching cannot open or approve the request
                tryVerify(function(){return pending.enabled && pending.primaryAction})
                mouseClick(pending)
                tryVerify(function() { return view.approvalVisible })
                var button = findChild(view, "approvalReviewInSendButton")
                var hint = findChild(view, "approvalReviewInSendHint")
                var publisher = findChild(view, "approvalAppPublisherStatus")
                tryCompare(publisher, "visible", true)
                compare(publisher.textFormat, Text.PlainText)
                compare(publisher.text, "Publisher verification: unavailable\nThe installed app has not been verified against an LNS publisher.")
                // The signer is now the selected account; review is enabled.
                tryCompare(button, "visible", true)
                tryCompare(button, "enabled", true)
                var approvalViewport = findChild(view, "providerApprovalViewport")
                // Bring the action into the scrollable viewport before clicking.
                var pos = button.mapToItem(approvalViewport.contentItem, 0, 0).y
                approvalViewport.contentY = Math.max(0, Math.min(pos, approvalViewport.contentHeight - approvalViewport.height))
                wait(100)
                mouseClick(button)
                var send = findChild(view, "sendDialog")
                tryCompare(send, "opened", true)
                verify(!view.approvalVisible)
                compare(send.adoptedFromRequest, "77")
                compare(findChild(view, "sendAdoptedFromApp").text,
                        "Requested by shop. You review and send it; the app cannot.")
                var adoptedPublisher = findChild(view, "sendAppPublisherStatus")
                tryCompare(adoptedPublisher, "visible", true)
                compare(adoptedPublisher.text, publisher.text)
                compare(adoptedPublisher.textFormat, Text.PlainText)
                var recipient = findChild(view, "sendRecipientField")
                var amount = findChild(view, "sendAmountField")
                compare(recipient.text, sendRecipientAddress)
                verify(recipient.readOnly && amount.readOnly)
                compare(send.amountBaseUnits, "1000")
                clickSendAction(findChild(view, "sendPrepareButton"))
                compare(fakeBackend.prepareCalls.length, 0)
                compare(fakeBackend.adoptCalls.length, 1)
                compare(fakeBackend.adoptCalls[0], ["77", payer, sendRecipientId, "1000"])
                compare(fakeBackend.walletExecutes, 0)
                send.close()
                tryCompare(send, "opened", false)
                compare(send.adoptedFromRequest, "")
                verify(!recipient.readOnly)

                // Not adoptable (another zone or signer): explained, no button.
                a.adoptable = false
                a.requestId = "78"
                fakeBackend.approvalTransactionsJson = JSON.stringify([a])
                tryVerify(function() { return pending.visible && pending.enabled })
                mouseClick(pending)
                tryVerify(function() { return view.approvalVisible })
                tryCompare(button, "visible", false)
                compare(hint.text, "This request cannot be sent: it was made for another network zone or signer, or the app no longer has permission for these accounts.")
                verify(!view.reviewAppTransferInSend())
                compare(fakeBackend.adoptCalls.length, 1)
                findChild(view, "approvalLaterButton").clicked()
            } finally {
                fakeBackend.accountId = previousAccount
                fakeBackend.accountsJson = previousAccounts
                fakeBackend.approvalTransactionsJson = "[]"
            }
        }

        // Send design contract: independent privacy and destination; the
        // eight route titles; the owned picker excludes the source and the
        // wrong privacy; Another wallet refuses one of the wallet's own
        // accounts; a route change clears the destination; review offers Save
        // for later, Cancel request and "Confirm <route>"; Requests lists
        // saved requests without compose.
        function test_sendDesignContractRoutesPickerAndReviewActions() {
            var original = fakeBackend.accountsJson
            var originalPending = fakeBackend.sendPendingTransactionsJson
            fakeBackend.accountsJson = JSON.stringify([
                {accountId: "aaaaaaaaaaaaaaaa", accountKind: "public"},
                {accountId: "bb".repeat(32), accountKind: "public", name: "Savings"},
                {accountId: "cc".repeat(32), accountKind: "private", name: "Vault"},
                {accountId: "ee".repeat(32), accountKind: "private"}])
            fakeBackend.walletForeignPrivateSendAvailable = true
            fakeBackend.walletForeignDeshieldingAvailable = true
            var send = findChild(view, "sendDialog")
            try {
                var titles = {}
                for (var source of ["public", "private"]) {
                    send.accountId = source === "public" ? "aaaaaaaaaaaaaaaa" : "cc".repeat(32)
                    send.accountKind = source
                    send.open()
                    tryCompare(send, "opened", true)
                    for (var privacy of ["public", "private"])
                        for (var owner of ["mine", "other"]) {
                            send.setRecipientChoice(privacy, owner)
                            titles[source + ">" + privacy + ">" + owner] = send.routeTitle
                        }
                    send.close()
                    tryCompare(send, "opened", false)
                }
                compare(titles["public>public>mine"], "Move publicly")
                compare(titles["public>public>other"], "Public send")
                compare(titles["public>private>mine"], "Shield")
                compare(titles["public>private>other"], "Private payment")
                compare(titles["private>private>mine"], "Private transfer")
                compare(titles["private>private>other"], "Private payment")
                compare(titles["private>public>mine"], "Deshield")
                compare(titles["private>public>other"], "Deshield to public")

                // Picker: Shield from the public source lists private accounts only.
                send.accountId = "aaaaaaaaaaaaaaaa"
                send.accountKind = "public"
                send.open()
                tryCompare(send, "opened", true)
                send.setRecipientChoice("private", "mine")
                compare(send.eligibleOwnedAccounts.map(function(a) { return a.accountId }),
                        ["cc".repeat(32), "ee".repeat(32)])
                verify(!findChild(view, "sendRecipientField").visible)
                send.setRecipientChoice("public", "mine")
                compare(send.eligibleOwnedAccounts.map(function(a) { return a.accountId }),
                        ["bb".repeat(32)])   // never the source itself

                // Another wallet: one of the wallet's own accounts is refused.
                send.setRecipientChoice("public", "other")
                var field = findChild(view, "sendRecipientField")
                verify(field.visible)
                field.text = "bb".repeat(32)
                tryVerify(function() { return send.destinationMismatch === "This is one of your accounts. Choose My account." })
                verify(!findChild(view, "sendPrepareButton").enabled)
                // A route change clears the destination.
                send.setRecipientChoice("private", "other")
                compare(field.text, "")
                compare(findChild(view, "sendRecipientKeysField").text, "")
                send.close()
                tryCompare(send, "opened", false)
                compare(send.recipientPrivacy, "public")
                compare(send.recipientOwner, "other")

                // Review: title, Save for later, Cancel request, Confirm <route>.
                var reviewed = openReviewedSend("public")
                compare(findChild(view, "sendHeader").title, "Review · Public send")
                compare(findChild(view, "sendCloseButton").text, "Save for later")
                verify(findChild(view, "sendCancelRequestButton").visible)
                compare(findChild(view, "sendConfirmButton").text,
                        "Confirm")
                reviewed.close()
                tryCompare(reviewed, "opened", false)
                fakeBackend.sendPreparedJson = ""
                fakeBackend.sendFeeReviewJson = ""

                // Drafts: authoritative wallet-origin pending list, no compose.
                fakeBackend.accountId = "aaaaaaaaaaaaaaaa"
                fakeBackend.approvalTransactionsJson = "[]"
                view.openedProviderApprovalKey = ""
                fakeBackend.sendPendingTransactionsJson = JSON.stringify([{requestId: "7",
                    kind: "public_native_transfer", accountId: "aaaaaaaaaaaaaaaa",
                    destinationAccountId: sendRecipientId,
                    amountLe16Hex: "00010000000000000000000000000000",
                    signingSource: "software", status: "pending", routeMismatch: false}])
                tryVerify(function() { return view.savedWalletRequestCount === 1 })
                var requests = findChild(view, "pendingProviderApprovalButton")
                var drafts = findChild(view, "draftsButton")
                verify(requests.enabled && !requests.pending)
                tryVerify(function() { return drafts.enabled && drafts.pending })
                compare(drafts.background.color, findChild(view, "sendButton").background.color)
                mouseClick(drafts)
                tryCompare(send, "opened", true)
                verify(send.requestsMode)
                compare(findChild(view, "sendHeader").title, "Drafts")
                verify(findChild(view, "sendSavedRequests").visible)
                verify(!findChild(view, "sendCompose").visible)
                send.close()
                tryCompare(send, "opened", false)
                verify(!send.requestsMode)
            } finally {
                fakeBackend.accountsJson = original
                fakeBackend.sendPendingTransactionsJson = originalPending
                fakeBackend.walletForeignPrivateSendAvailable = false
                fakeBackend.walletForeignDeshieldingAvailable = false
                if (send.opened) send.close()
            }
        }

        // CK4: an app's proposal to another user's private account is
        // reviewed in Send with exactly the public receive keys it proposed;
        // the keys are fixed, the recipient selector is hidden, and Continue
        // asks Field Core to adopt (never a new prepare).
        function test_appForeignKeysProposalIsReviewedInSendWithItsKeys() {
            var zone = "ab".repeat(32)
            var previousAccount = fakeBackend.accountId
            fakeBackend.zoneBindingJson = JSON.stringify({code: "zone_already_bound",
                pendingReopen: false, zoneId: zone})
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            fakeBackend.walletForeignPrivateSendAvailable = true
            var payer = "11".repeat(32)
            var npk = "44".repeat(32)
            var a = {requestId: "79", accountId: payer, zoneId: zone, adoptable: true,
                destinationAccountId: npk, amountLe16Hex: "e8030000000000000000000000000000",
                type: "public_to_foreign_private_native_transfer", accountKind: "public",
                recipientKeys: {nullifierPublicKey: npk, viewingPublicKey: validVpkHex()},
                moduleName: "shop", moduleInstance: ""}
            var send = findChild(view, "sendDialog")
            try {
                fakeBackend.adoptCalls = []
                fakeBackend.foreignPrepareCalls = []
                fakeBackend.accountId = payer
                fakeBackend.approvalTransactionsJson = JSON.stringify([a])
                var pending = findChild(view, "pendingProviderApprovalButton")
                tryVerify(function() { return pending.visible && pending.enabled })
                mouseClick(pending)
                tryVerify(function() { return view.approvalVisible })
                verify(view.appTransferForeignKeys)
                var button = findChild(view, "approvalReviewInSendButton")
                tryCompare(button, "enabled", true)
                mouseClick(button)
                tryCompare(send, "opened", true)
                verify(send.foreignKeysMode)
                var keysField = findChild(view, "sendRecipientKeysField")
                compare(keysField.text, npk + "\n" + validVpkHex() + "\n")
                verify(keysField.readOnly)
                verify(!findChild(view, "sendRecipientKindSelector").visible)
                compare(send.expectedTransferKind, "public_to_foreign_private_native_transfer")
                clickSendAction(findChild(view, "sendPrepareButton"))
                compare(fakeBackend.foreignPrepareCalls.length, 0)
                compare(fakeBackend.adoptCalls.length, 1)
                compare(fakeBackend.adoptCalls[0], ["79", payer, npk + "\n" + validVpkHex() + "\n", "1000"])
                send.close()
                tryCompare(send, "opened", false)

                // A foreign proposal whose keys do not match its recipient is
                // not adoptable.
                a.requestId = "80"
                a.recipientKeys = {nullifierPublicKey: "45".repeat(32), viewingPublicKey: validVpkHex()}
                fakeBackend.approvalTransactionsJson = JSON.stringify([a])
                tryVerify(function() { return pending.visible && pending.enabled })
                mouseClick(pending)
                tryVerify(function() { return view.approvalVisible })
                verify(!view.appTransferAdoptable)
                tryCompare(button, "visible", false)
                findChild(view, "approvalLaterButton").clicked()

                // A private-source proposal needs its private account selected.
                a.requestId = "81"
                a.type = "private_to_public_native_transfer"
                a.accountKind = "private"
                a.destinationAccountId = sendRecipientId
                a.recipientKeys = null
                fakeBackend.approvalTransactionsJson = JSON.stringify([a])
                tryVerify(function() { return pending.visible && pending.enabled })
                mouseClick(pending)
                var otherDialog=findChild(view,"emptyRequestsDialog")
                tryCompare(otherDialog,"opened",true)
                verify(!view.approvalVisible) // wrong account kind cannot review
                verify(!view.reviewAppTransferInSend())
                otherDialog.close()
            } finally {
                fakeBackend.accountId = previousAccount
                fakeBackend.walletForeignPrivateSendAvailable = false
                fakeBackend.approvalTransactionsJson = "[]"
                if (send.opened) send.close()
            }
        }

        // CK4: a private-access request is approved separately, only for a
        // private account, with an explicit disclosure.
        function test_privateAccessRequestIsApprovedOnlyForAPrivateAccount() {
            var original = fakeBackend.accountsJson
            fakeBackend.accountsJson = JSON.stringify([
                {accountId: "aaaaaaaaaaaaaaaa", accountKind: "public"},
                {accountId: "bbbbbbbbbbbbbbbb", accountKind: "private"}])
            try {
                var panel = openConnectionTestPanel()
                var snapshot = JSON.parse(fakeBackend.connectionSnapshotJson)
                snapshot.requests[0].capabilities = ["account.identity.read",
                    "account.private.access", "account.balance.read"]
                fakeBackend.connectionSnapshotJson = JSON.stringify(snapshot)
                tryVerify(function() { return panel.requests.length === 1 &&
                    panel.requests[0].capabilities.indexOf("account.private.access") >= 0 })
                panel.reviewRequest(panel.requests[0])
                verify(panel.privateAccessRequested())
                compare(panel.requiredAccountKind(), "private")
                tryCompare(findChild(panel, "connectionEligibleAccounts"), "count", 1)
                verify(panel.selectedAccount === "")
                tryCompare(findChild(panel, "privateAccessDisclosure"), "visible", true)
                verify(panel.capabilityLabel("account.private.access").indexOf("PRIVATE") >= 0)
                // Selecting the public account does not allow approval.
                panel.selectedAccount = "aaaaaaaaaaaaaaaa"
                panel.selectedKind = "public"
                verify(!panel.accountAvailable())
                panel.selectedAccount = "bbbbbbbbbbbbbbbb"
                panel.selectedKind = "private"
                verify(panel.accountAvailable())
                var approve = findChild(panel, "approveConnectionButton")
                tryCompare(approve, "enabled", true)
                approve.clicked()
                compare(fakeBackend.lastConnectionArguments[3], "bbbbbbbbbbbbbbbb")
                compare(fakeBackend.lastConnectionArguments[4], "private")
            } finally {
                fakeBackend.accountsJson = original
            }
        }

        function test_providerReviewIsBoundAndDiscardedWhenDismissed() {
            var zone = "ab".repeat(32)
            fakeBackend.zoneBindingJson = JSON.stringify({code: "zone_already_bound",
                pendingReopen: false, zoneId: zone})
            var a = {requestId: "18446744073709551615", accountId: "11".repeat(32),
                destinationAccountId: "22".repeat(32), amountLe16Hex: "e8030000000000000000000000000000",
                type: "public_native_transfer", accountKind: "public", moduleName: "app_a", moduleInstance: "instance"}
            fakeBackend.accountId = a.accountId
            fakeBackend.approvalTransactionsJson = JSON.stringify([a])
            var pending = findChild(view, "pendingProviderApprovalButton")
            tryVerify(function() { return pending.visible && pending.enabled })
            mouseClick(pending)
            tryVerify(function() { return view.approvalVisible })
            var review = {ok: true, origin: "provider", requestId: a.requestId,
                moduleName: a.moduleName, moduleInstance: a.moduleInstance,
                accountId: a.accountId, destinationAccountId: a.destinationAccountId,
                amountLe16Hex: a.amountLe16Hex, zoneId: zone,
                feeReview: {kind: "public", maxChargeEnforceable: true, maxCharge: "7202",
                    feeAtHead: "4432", tip: "0", payer: "Payer1111"}}
            fakeBackend.approvalFeeReviewJson = JSON.stringify(review)
            verify(!view.providerFeeReview)
            review.confirmationToken = "a".repeat(32)
            fakeBackend.approvalFeeReviewJson = JSON.stringify(review)
            tryVerify(function() { return !!view.providerFeeReview })
            verify(!view.approvalExecutable)
            review.zoneId = "cd".repeat(32)
            fakeBackend.approvalFeeReviewJson = JSON.stringify(review)
            verify(!view.providerFeeReview)
            review.zoneId = zone
            fakeBackend.approvalFeeReviewJson = JSON.stringify(review)
            tryVerify(function() { return !!view.providerFeeReview })
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletProviderTransferAvailable = true
            tryVerify(function() { return view.approvalExecutable })
            verify(findChild(view, "approvalExecuteMouse").enabled)
            fakeBackend.walletProviderTransferAvailable = false
            verify(!view.approvalExecutable)
            fakeBackend.walletExecutionAvailable = false
            mouseClick(findChild(view, "approvalLaterButton"))
            tryVerify(function() { return !view.approvalVisible })
            compare(fakeBackend.approvalFeeReviewJson, "")
            mouseClick(pending)
            tryVerify(function() { return view.approvalVisible })
            verify(!view.providerFeeReview)
            fakeBackend.approvalTransactionsJson = "[]"
            tryVerify(function() { return !view.approvalVisible })
        }

        function test_executionCapabilityMirrorsTheCorePolicy() {
            // Only wallet-originated, software-signed transfers from a public
            // account, or (T30-B) from a private account to an owned private
            // account, are executable; nothing is while submission is disabled.
            verify(view.executionPolicyAllows("wallet", "public", "software"))
            verify(!view.executionPolicyAllows("provider", "public", "software"))
            verify(!view.executionPolicyAllows("wallet", "public", "keycard"))
            verify(!view.executionPolicyAllows("wallet", "public", "unknown"))
            verify(view.executionPolicyAllows("wallet", "private", "software"))
            verify(!view.executionPolicyAllows("provider", "private", "software"))
            verify(!view.executionPolicyAllows("wallet", "private", "keycard"))
            verify(!view.executionPolicyAllows("wallet", "deshielded", "software"))
            verify(!view.executionPolicyAllows("wallet", "", "software"))
            verify(!view.executionPolicyAllows("wallet", undefined, "software"))
            verify(!view.submissionEnabled)
            verify(!view.executionRouteSupported("wallet", "public", "software"))
        }
        function test_providerApprovalNeverOffersExecutionOrAPin() {
            fakeBackend.keycardAccountId = "11".repeat(32)
            fakeBackend.accountId = "11".repeat(32)
            fakeBackend.approvalTransactionsJson = JSON.stringify([{
                requestId: "4", accountId: "11".repeat(32), destinationAccountId: "22".repeat(32),
                amountLe16Hex: "e8030000000000000000000000000000", kind: "public", status: "pending",
                moduleName: "app_a", origin: "provider"}])
            // Provider approvals require explicit opening.
            verify(!view.approvalVisible)
            var pendingButton = findChild(view, "pendingProviderApprovalButton")
            verify(pendingButton !== null)
            tryVerify(function() { return pendingButton.visible && pendingButton.enabled })
            mouseClick(pendingButton)
            tryVerify(function() { return view.approvalVisible })
            verify(view.approvalIsKeycard)
            verify(!view.approvalExecutable)
            verify(!findChild(view, "approvalPin").visible)
            verify(!findChild(view, "approvalExecuteMouse").enabled)
            // Enter in the (hidden) PIN field dispatches nothing either.
            var pin = findChild(view, "approvalPin")
            pin.text = "123456"
            pin.accepted()
            wait(50)
            compare(fakeBackend.executes, 0)
            pin.text = ""
            fakeBackend.approvalTransactionsJson = "[]"
            fakeBackend.keycardAccountId = ""
            tryVerify(function() { return !view.approvalVisible })
        }
        // ---- Wallet-owned execution confirmation ----
        readonly property string sendRecipientId: "dd".repeat(32)
        // Canonical Base58 of sendRecipientId (Bitcoin alphabet).
        readonly property string sendRecipientAddress: "Fw5KdYvFgue4q1HAQ264JTZax6VUr3jDVBJ1szuQ7dHE"
        // QML visible/enabled does not imply a control is inside a
        // clipped ScrollView. Wait for popup/layout transitions, scroll the
        // actual Flickable, then deliver a real mouse click to the control.
        // Never emit clicked() or invoke the submission method as a fallback.
        function clickSendAction(action) {
            var send = findChild(view, "sendDialog")
            var scroll = findChild(view, "sendScroll")
            verify(action !== null && scroll !== null)
            tryCompare(send, "opened", true)
            var flick = scroll.contentItem
            verify(flick !== null)
            tryVerify(function() {
                return action.visible && action.enabled && action.width > 0
                    && action.height > 0 && flick.height > 0 && flick.width > 0
            })
            wait(50)
            // Footer actions sit outside the scroll area and are always visible.
            var inScroll = false
            for (var node = action.parent; node; node = node.parent)
                if (node === flick) { inScroll = true; break }
            function inViewport() {
                if (!inScroll)
                    return action.visible && action.enabled
                var pos = action.mapToItem(flick, 0, 0)
                return action.visible && action.enabled
                    && pos.x >= -1 && pos.x + action.width <= flick.width + 1
                    && pos.y >= -1 && pos.y + action.height <= flick.height + 1
            }
            tryVerify(function() {
                if (inViewport())
                    return true
                if (!inScroll)
                    return false
                var pos = action.mapToItem(flick, 0, 0)
                flick.contentY = Math.max(flick.originY, Math.min(
                    flick.originY + Math.max(0, flick.contentHeight - flick.height),
                    flick.contentY + pos.y - (flick.height - action.height) / 2))
                return false
            }, 3000, "Send action is not reachable: " + action.objectName)
            wait(50)
            tryVerify(inViewport, 3000, "Send action left viewport: " + action.objectName)
            var executes = fakeBackend.walletExecutes
            var reviews = fakeBackend.reviews
            var prepares = fakeBackend.prepareCalls.length + fakeBackend.adoptCalls.length
                + fakeBackend.foreignPrepareCalls.length
            mouseClick(action, action.width / 2, action.height / 2)
            if (action.objectName === "sendConfirmButton")
                tryCompare(fakeBackend, "walletExecutes", executes + 1)
            else if (action.objectName === "sendReviewFeeButton")
                tryCompare(fakeBackend, "reviews", reviews + 1)
            else if (action.objectName === "sendPrepareButton")
                tryVerify(function() {
                    return fakeBackend.prepareCalls.length + fakeBackend.adoptCalls.length
                        + fakeBackend.foreignPrepareCalls.length === prepares + 1
                })
        }

        function publicReview(maximum) {
            return JSON.stringify({requestId: "42", kind: "public", maxCharge: maximum,
                tip: "0", payer: "P", limitChosenBy: "network_exact", estimateUnavailable: false, feeAtHead: "900", reserveAtHead: "900", height: "5"})
        }
        function openReviewedSend(kind, sourceId) {
            fakeBackend.zoneBindingJson = JSON.stringify({code: "zone_already_bound",
                pendingReopen: false, zoneId: "ab".repeat(32), channelId: "cd".repeat(32),
                genesisHash: "ef".repeat(32), network: "devnet", sequencer: "s", source: "pin"})
            var send = findChild(view, "sendDialog")
            send.accountId = sourceId || "aaaaaaaaaaaaaaaa"
            send.accountKind = kind || "public"
            send.open()
            findChild(view, "sendRecipientField").text = sendRecipientId
            findChild(view, "sendAmountField").text = "256"
            send.reviewing = true
            send.preparationRequested = true
            fakeBackend.sendPreparedJson = JSON.stringify({requestId: "42",
                kind: send.expectedTransferKind,
                accountId: send.accountId, destinationAccountId: sendRecipientId,
                amountLe16Hex: "00010000000000000000000000000000",
                signingSource: "software", status: "pending"})
            if (send.expectedTransferKind === "public_native_transfer") {
                findChild(view, "sendMaxFeeField").text = "0.0000012"
                fakeBackend.sendFeeReviewJson = publicReview("1200")
            } else {
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "public",
                    maxCharge: "1200", bufferPercent: "10", reserveAtHead: "1090", tip: "0", feeAtHead: "900", payer: "P", height: "5"})
            }
            tryVerify(function() { return send.feeReview !== null })
            return send
        }
        function checkSendGas(send, execution, storage) {
            var review=JSON.parse(fakeBackend.sendFeeReviewJson)
            review.gasLimit="999999"
            review.estimatedGas={execution:execution,storage:storage}
            fakeBackend.sendFeeReviewJson=JSON.stringify(review)
            var panel=findChild(view,"sendGas")
            var expanded=send.advancedReviewOpen
            send.advancedReviewOpen=true
            tryCompare(panel,"visible",true)
            tryCompare(findChild(panel,"gas_execution"),"text",view.groupDigits(execution))
            compare(findChild(panel,"gas_storage").text,view.groupDigits(storage))
            send.advancedReviewOpen=expanded
        }

        function test_shieldingConfirmationRequiresExplicitCapability() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            var originalAccounts = fakeBackend.accountsJson

            try {
                var accounts = JSON.parse(originalAccounts)
                accounts.push({
                    accountId: sendRecipientId,
                    accountKind: "private"
                })
                fakeBackend.accountsJson = JSON.stringify(accounts)

                verify(send.ownedPrivateRecipient)
                verify(!findChild(view, "sendInitialKeyField").visible)

                // A public request must not match a private recipient.
                verify(send.preparedTransaction === null)

                var prepared = JSON.parse(fakeBackend.sendPreparedJson)
                prepared.kind = "public_to_owned_private_native_transfer"
                fakeBackend.sendPreparedJson = JSON.stringify(prepared)
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "public",
                    maxCharge: "1200", bufferPercent: "10", reserveAtHead: "1090",
                    tip: "0", feeAtHead: "900", payer: "P", height: "5"})
                checkSendGas(send,"409764","235661")
                var selector = findChild(view, "sendShieldingFeeBuffer")
                verify(!selector.visible)
                var compactRows = findChild(view, "sendConfirmSummary").reviewLines.join("\n")
                verify(compactRows.indexOf("To · Private account") >= 0)
                verify(compactRows.indexOf("Maximum debit") >= 0)
                selector.text = "25"
                verify(send.feeReview === null)
                selector.text = "10"

                verify(send.preparedTransaction !== null)
                verify(send.feeReview !== null)
                verify(!send.canConfirm)

                var executions = fakeBackend.walletExecutes
                send.confirmExecution()
                compare(fakeBackend.walletExecutes, executions)

                fakeBackend.walletShieldingAvailable = true
                verify(send.canConfirm)

                fakeBackend.walletShieldingAvailable = false
                verify(!send.canConfirm)
                send.confirmExecution()
                compare(fakeBackend.walletExecutes, executions)

                fakeBackend.walletShieldingAvailable = true
                verify(send.canConfirm)
                send.confirmExecution()
                compare(fakeBackend.walletExecutes, executions + 1)
            } finally {
                fakeBackend.walletShieldingAvailable = false
                fakeBackend.accountsJson = originalAccounts
                send.close()
            }
        }

        function test_privateTransferConfirmationNeedsPrivateFeeAndCapability() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var originalAccounts = fakeBackend.accountsJson
            var send = openReviewedSend("private")
            try {
                // A private sender to a recipient it does not own never confirms.
                verify(!send.canConfirm)
                fakeBackend.accountsJson = JSON.stringify([
                    {accountId: "aaaaaaaaaaaaaaaa", accountKind: "private"},
                    {accountId: sendRecipientId, accountKind: "private"}])
                tryVerify(function() { return send.ownedPrivateRecipient })
                compare(send.expectedTransferKind, "private_to_owned_private_native_transfer")
                verify(send.preparedTransaction !== null)

                // A public fee review never confirms the private route.
                fakeBackend.walletPrivateTransferAvailable = true
                verify(!send.canConfirm)
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "private",
                    maxCharge: "5000", tip: "0", feeAtHead: "4000", payer: "P", height: "5"})
                tryVerify(function() { return send.feeReview !== null && send.feeReview.kind === "private" })
                verify(send.canConfirm)
                verify(findChild(view, "sendConfirmSummary").text.indexOf("Reviewed reserve") >= 0)
                var gasReview=JSON.parse(fakeBackend.sendFeeReviewJson)
                gasReview.estimatedGas={execution:"409764",storage:"235661"}
                fakeBackend.sendFeeReviewJson=JSON.stringify(gasReview)
                verify(!findChild(view,"sendGas").visible)
                var compact = findChild(view, "sendConfirmSummary")
                verify(compact.reviewLines.join("\n").indexOf("Reviewed reserve") >= 0)
                verify(compact.reviewLines.join("\n").indexOf("not enforceable for private fees") >= 0)
                verify(compact.reviewLines.join("\n").indexOf("Enforceable maximum fee") < 0)
                verify(compact.reviewLines.join("\n").indexOf("Potential refund") < 0)
                verify(!findChild(view, "sendShieldingFeeBuffer").visible)
                verify(!findChild(view, "sendMaxFeeField").visible)
                clickSendAction(findChild(view, "sendAdvancedToggle"))
                tryCompare(findChild(findChild(view,"sendGas"),"gas_storage"),"text","235,661")
                verify(compact.reviewLines.join("\n").indexOf("Potential refund") >= 0)
                verify(!findChild(view, "sendMaxFeeField").visible)
                verify(send.canConfirm)

                // Shielding capability alone does not admit it.
                fakeBackend.walletPrivateTransferAvailable = false
                fakeBackend.walletShieldingAvailable = true
                verify(!send.canConfirm)
                var executions = fakeBackend.walletExecutes
                send.confirmExecution()
                compare(fakeBackend.walletExecutes, executions)
            } finally {
                fakeBackend.walletShieldingAvailable = false
                fakeBackend.walletPrivateTransferAvailable = false
                fakeBackend.accountsJson = originalAccounts
                send.close()
            }
        }

        function test_deshieldingConfirmationDisclosesPublicityAndNeedsItsCapability() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var originalAccounts = fakeBackend.accountsJson
            // The recipient is one of this wallet's public accounts.
            fakeBackend.accountsJson = JSON.stringify([
                {accountId: "aaaaaaaaaaaaaaaa", accountKind: "private"},
                {accountId: sendRecipientId, accountKind: "public"}])
            var send = openReviewedSend("private")
            try {
                verify(send.ownedPublicRecipient)
                verify(send.deshieldingTransfer)
                compare(send.expectedTransferKind, "private_to_public_native_transfer")
                verify(send.preparedTransaction !== null)
                verify(!findChild(view, "sendInitialKeyField").visible)
                verify(send.recipientGuidance.indexOf("become public") >= 0)
                verify(findChild(view, "sendReviewRecipient").text.indexOf("become public") >= 0)

                // A public fee review never confirms deshielding.
                fakeBackend.walletDeshieldingAvailable = true
                verify(!send.canConfirm)
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "private",
                    maxCharge: "5000", tip: "0", feeAtHead: "4000", payer: "P", height: "5"})
                tryVerify(function() { return send.feeReview !== null && send.feeReview.kind === "private" })
                verify(send.canConfirm)

                checkSendGas(send,"409770","235662")
                // The confirmation discloses publicity and the variable reserve,
                // never an enforceable maximum.
                var summary = findChild(view, "sendConfirmSummary").text
                verify(summary.indexOf("Leaving private state") === 0)
                verify(summary.indexOf("recipient address and the amount become public") >= 0)
                verify(summary.indexOf("Reviewed reserve · 0.000005 TestToken") >= 0)
                verify(summary.indexOf("nothing held during review; not a maximum") >= 0)
                verify(summary.indexOf("reprices it at submission") >= 0)
                verify(summary.indexOf("Potential refund · about 0.000001 TestToken") >= 0)
                verify(summary.indexOf("refunds are not guaranteed") >= 0)
                verify(summary.indexOf("Amount plus reserve · 0.000005256 TestToken") >= 0)
                verify(summary.indexOf("Maximum debit · not enforceable for private fees") >= 0)
                verify(summary.indexOf("does not guarantee the fee charged") >= 0)
                verify(findChild(view, "sendConfirmSummary").reviewLines.join("\n").indexOf("Recipient address and amount become public.") >= 0)
                verify(summary.indexOf("reported after submission") >= 0)
                verify(summary.indexOf("Enforceable maximum fee") < 0)

                // Neither the private-transfer nor the shielding capability admits it.
                fakeBackend.walletDeshieldingAvailable = false
                fakeBackend.walletPrivateTransferAvailable = true
                fakeBackend.walletShieldingAvailable = true
                verify(!send.canConfirm)
                var executions = fakeBackend.walletExecutes
                send.confirmExecution()
                compare(fakeBackend.walletExecutes, executions)

                // A foreign recipient is not deshielding and is never prepared.
                fakeBackend.walletDeshieldingAvailable = true
                fakeBackend.accountsJson = JSON.stringify([
                    {accountId: "aaaaaaaaaaaaaaaa", accountKind: "private"}])
                tryVerify(function() { return !send.ownedPublicRecipient })
                verify(!send.deshieldingTransfer)
                verify(!send.canConfirm)
            } finally {
                fakeBackend.walletShieldingAvailable = false
                fakeBackend.walletPrivateTransferAvailable = false
                fakeBackend.walletDeshieldingAvailable = false
                fakeBackend.accountsJson = originalAccounts
                send.close()
            }
        }

        function validVpkHex() {
            return "011000".repeat(384) + "a".repeat(64)
        }

        // A send to another user's private account by receive keys: both keys
        // are required, the prepared request is the keys' route, the review
        // says the recipient's wallet must receive it, and after submission
        // the receipt stays pending (never "received").
        function test_foreignPrivateSendByReceiveKeys() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            fakeBackend.zoneBindingJson = JSON.stringify({code: "zone_already_bound",
                pendingReopen: false, zoneId: "ab".repeat(32), channelId: "cd".repeat(32),
                genesisHash: "ef".repeat(32), network: "devnet", sequencer: "s", source: "pin"})
            var send = findChild(view, "sendDialog")
            try {
                send.accountId = fakeBackend.accountId
                send.accountKind = "public"
                send.open()
                tryCompare(send, "opened", true)
                var selector = findChild(view, "sendRecipientKindSelector")
                var publicKind = findChild(view, "sendRecipientKindPublic")
                var privateKind = findChild(view, "sendRecipientKindPrivate")
                verify(publicKind !== null && privateKind !== null)
                // The oversized toggle is gone; the label row carries a compact
                // Public/Private selector, shown only while the route is open.
                compare(findChild(view, "sendForeignKeysToggle"), null)
                verify(findChild(view, "sendRecipientHeader").visible)
                tryCompare(selector, "visible", true)
                // Design contract: privacy and destination are chosen
                // independently; with the route closed, Private + Another
                // wallet is refused with a specific message, never hidden or
                // reclassified.
                privateKind.clicked()
                compare(send.recipientOwner, "other")
                tryVerify(function() { return send.destinationMismatch.indexOf("not available") >= 0 })
                verify(findChild(view, "sendDestinationMismatch").visible)
                publicKind.clicked()
                fakeBackend.walletForeignPrivateSendAvailable = true
                verify(selector.height <= 32)
                verify(publicKind.chosen && !privateKind.chosen)
                privateKind.clicked()
                verify(send.foreignKeysMode)
                verify(privateKind.chosen && !publicKind.chosen)
                var keysField = findChild(view, "sendRecipientKeysField")
                verify(!findChild(view, "sendRecipientField").visible)
                // A clear bordered field, explained as public receive keys only.
                var frame = findChild(view, "sendRecipientKeysFrame")
                tryVerify(function() { return frame.visible && frame.height >= 90 }, 2000, "key field height")
                verify(frame.background.border.width >= 1)
                var help = findChild(view, "sendRecipientKeysHelp")
                verify(help.visible)
                verify(help.text.indexOf("public receive keys") >= 0)
                verify(help.text.indexOf("never paste a secret") >= 0)
                findChild(view, "sendAmountField").text = "0.001"
                var next = findChild(view, "sendPrepareButton")
                var keysError = findChild(view, "sendRecipientKeysError")
                // Incomplete or malformed keys: a specific message at the
                // input, nothing to prepare.
                var malformed = "010d00" + validVpkHex().slice(6)   // coefficient 3329
                var cases = [["44".repeat(32), "Both receive keys are needed"],
                             ["44".repeat(32) + "\n" + "01".repeat(10), "2368 hexadecimal"],
                             ["44".repeat(32) + "\n" + validVpkHex().slice(0, 2366), "cut off"],
                             ["00".repeat(32) + "\n" + validVpkHex(), "all zeros"],
                             ["44".repeat(32) + "\n" + malformed, "not a valid key"],
                             [validVpkHex(), "Both receive keys"]]
                for (var c of cases) {
                    keysField.text = c[0]
                    verify(send.recipientKeys === null, c[1])
                    verify(!next.enabled)
                    tryCompare(keysError, "visible", true)
                    verify(keysError.text.indexOf(c[1]) >= 0, keysError.text)
                }
                var npk = "44".repeat(32)
                keysField.text = npk + "\n" + validVpkHex() + "\n"
                verify(send.recipientKeys !== null)
                compare(send.expectedTransferKind, "public_to_foreign_private_native_transfer")
                verify(send.recipientGuidance.indexOf("must receive") >= 0)
                tryCompare(next, "enabled", true)
                clickSendAction(next)
                compare(fakeBackend.foreignPrepareCalls.length, 1)
                compare(fakeBackend.foreignPrepareCalls[0],
                        [fakeBackend.accountId, npk + "\n" + validVpkHex() + "\n", "1000000"])
                compare(fakeBackend.prepareCalls.length, 0)

                fakeBackend.sendPreparedJson = JSON.stringify({requestId: "42",
                    kind: "public_to_foreign_private_native_transfer",
                    accountId: fakeBackend.accountId, destinationAccountId: npk,
                    amountLe16Hex: "40420f00000000000000000000000000",
                    signingSource: "software", status: "pending",
                    recipientKeysFingerprint: "0123456789abcdef",
                    recipientReceipt: {recipient: "foreign_private",
                        receipt: "pending_recipient_receive", senderCanConfirmCredit: false}})
                tryVerify(function() { return send.preparedTransaction !== null })
                verify(findChild(view, "sendReviewRecipient").text.indexOf("must receive") >= 0)
                verify(findChild(view, "sendReviewRecipient").text.indexOf("0123456789abcdef") >= 0)
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "public",
                    maxCharge: "1200", bufferPercent: "10", reserveAtHead: "1090", tip: "0", feeAtHead: "900", payer: "P", height: "5"})
                tryVerify(function() { return send.feeReview !== null })
                tryVerify(function() { return send.canConfirm })
                var summary = findChild(view, "sendConfirmSummary").text
                verify(summary.indexOf("another user's private account") >= 0)
                verify(summary.indexOf("their wallet must receive it") >= 0)
                var compactRows = findChild(view, "sendConfirmSummary").reviewLines.join("\n")
                verify(compactRows.indexOf("External private · receive keys 0123456789abcdef") >= 0)
                verify(compactRows.indexOf("Recipient must receive this payment") >= 0)
                verify(compactRows.indexOf("Maximum debit") >= 0)
                // Without the route capability: no confirmation.
                fakeBackend.walletForeignPrivateSendAvailable = false
                verify(!send.canConfirm)
                fakeBackend.walletForeignPrivateSendAvailable = true
                tryVerify(function() { return send.canConfirm })
                // A prepared request not reporting pending receipt is never confirmed.
                var prepared = JSON.parse(fakeBackend.sendPreparedJson)
                prepared.recipientReceipt.receipt = "owned"
                fakeBackend.sendPreparedJson = JSON.stringify(prepared)
                tryVerify(function() { return !send.canConfirm })
                prepared.recipientReceipt.receipt = "pending_recipient_receive"
                fakeBackend.sendPreparedJson = JSON.stringify(prepared)
                tryVerify(function() { return send.canConfirm })

                clickSendAction(findChild(view, "sendConfirmButton"))
                fakeBackend.finishExecute(send.executeAttempt, "submitted")
                var receipt = findChild(view, "sendRecipientReceiptText")
                tryCompare(receipt, "visible", true)
                verify(receipt.text.indexOf("Recipient receipt: pending") === 0)
                verify(receipt.text.indexOf("Submission is not receipt") >= 0)
                verify(receipt.text.indexOf("received") < 0 || receipt.text.indexOf("not") >= 0
                       || receipt.text.indexOf("cannot confirm") >= 0)
            } finally {
                fakeBackend.walletForeignPrivateSendAvailable = false
                fakeBackend.sendPreparedJson = ""
                fakeBackend.sendFeeReviewJson = ""
                send.close()
                tryCompare(send, "opened", false)
            }
        }

        // Acceptance (ck2): Field Core's recipient_keys_invalid came back as a
        // generic review failure. It returns to the key input with an
        // actionable message; editing the keys clears it.
        function test_coreRecipientKeysRefusalReturnsToTheInput() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            fakeBackend.walletForeignPrivateSendAvailable = true
            var send = findChild(view, "sendDialog")
            try {
                send.accountId = fakeBackend.accountId
                send.accountKind = "public"
                send.open()
                tryCompare(send, "opened", true)
                tryVerify(function() { return findChild(view, "sendRecipientKindPrivate") !== null })
                findChild(view, "sendRecipientKindPrivate").clicked()
                var keysField = findChild(view, "sendRecipientKeysField")
                keysField.text = "44".repeat(32) + "\n" + validVpkHex() + "\n"
                findChild(view, "sendAmountField").text = "0.001"
                var next = findChild(view, "sendPrepareButton")
                tryCompare(next, "enabled", true)
                clickSendAction(next)
                verify(send.reviewing)
                fakeBackend.sendRecipientKeysError = "These receive keys are not valid. Ask the recipient to share them again."
                tryCompare(send, "reviewing", false)
                verify(!send.preparationRequested)
                verify(!send.autoReviewPending)
                var keysError = findChild(view, "sendRecipientKeysError")
                tryCompare(keysError, "visible", true)
                verify(keysError.text.indexOf("Ask the recipient") >= 0)
                verify(!next.enabled)
                verify(send.preparationError === "")
                // Editing the keys clears the refusal.
                keysField.text = "45".repeat(32) + "\n" + validVpkHex() + "\n"
                compare(fakeBackend.sendRecipientKeysError, "")
                tryCompare(next, "enabled", true)
            } finally {
                fakeBackend.walletForeignPrivateSendAvailable = false
                fakeBackend.sendRecipientKeysError = ""
                send.close()
                tryCompare(send, "opened", false)
            }
        }

        // Acceptance (ck2): a valid private-recipient request reached review
        // with "Review fee again" and no fee terms. Before any fee review the
        // action is "Review fee" and the dialog says no terms exist yet;
        // nothing can be confirmed without a review.
        function test_initialFeeReviewStateHasNoTermsAndCannotConfirm() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            fakeBackend.walletForeignPrivateSendAvailable = true
            var send = findChild(view, "sendDialog")
            var npk = "44".repeat(32)
            try {
                send.accountId = fakeBackend.accountId
                send.accountKind = "public"
                send.open()
                tryCompare(send, "opened", true)
                tryVerify(function() { return findChild(view, "sendRecipientKindPrivate") !== null })
                findChild(view, "sendRecipientKindPrivate").clicked()
                findChild(view, "sendRecipientKeysField").text = npk + "\n" + validVpkHex() + "\n"
                findChild(view, "sendAmountField").text = "0.001"
                var reviewsBefore = fakeBackend.reviews
                // Basecamp replica race (report: no review_transfer op): the
                // previous attempt's error is still set when Continue runs,
                // because the backend has not executed the call yet. It must
                // not cancel the automatic review of the new preparation.
                fakeBackend.sendError = "Transaction preparation failed."
                clickSendAction(findChild(view, "sendPrepareButton"))
                verify(send.autoReviewPending)
                tryCompare(findChild(view, "sendProgressIndicator"), "visible", true)
                verify(findChild(view, "sendFeeLoadingText").visible)
                verify(findChild(view, "sendFeeLoadingText").text.indexOf("Nothing has been signed or sent.") >= 0)
                verify(!findChild(view, "sendAdvancedToggle").visible)
                verify(!findChild(view, "sendConfirmButton").visible)
                compare(send.preparationError, "")
                fakeBackend.sendError = ""   // the backend starts the new attempt
                fakeBackend.sendPreparedJson = JSON.stringify({requestId: "42",
                    kind: "public_to_foreign_private_native_transfer",
                    accountId: fakeBackend.accountId, destinationAccountId: npk,
                    amountLe16Hex: "40420f00000000000000000000000000",
                    signingSource: "software", status: "pending",
                    recipientKeysFingerprint: "0123456789abcdef",
                    recipientReceipt: {recipient: "foreign_private",
                        receipt: "pending_recipient_receive", senderCanConfirmCredit: false}})
                tryVerify(function() { return send.preparedTransaction !== null })
                // The automatic review was requested once for this preparation.
                tryVerify(function() { return fakeBackend.reviews === reviewsBefore + 1 })
                // Its answer has not arrived yet when the user looks again:
                send.autoReviewPending = false
                var button = findChild(view, "sendReviewFeeButton")
                tryCompare(button, "visible", true)
                compare(button.text, "Check fee")
                var none = findChild(view, "sendFeeNotReviewed")
                tryCompare(none, "visible", true)
                compare(none.text, "Nothing signed or sent.")
                verify(!send.canConfirm)
                compare(findChild(view, "sendConfirmSummary").text, "")
                // A refusal replaces the generic line with the reason.
                fakeBackend.sendReviewError = "review: fee_review_insufficient_funds"
                tryCompare(none, "visible", false)
                verify(findChild(view, "sendReviewRefusal").text.indexOf("does not cover") >= 0)
                compare(button.text, "Check fee")
                verify(!send.canConfirm)
                // Once terms were received, a later re-review says "again".
                fakeBackend.sendReviewError = ""
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "public",
                    maxCharge: "1200", bufferPercent: "10", reserveAtHead: "1090", tip: "0", feeAtHead: "900", payer: "P", height: "5",
                    chargeIsMaximum: true})
                tryVerify(function() { return send.feeReview !== null })
                verify(findChild(view, "sendConfirmSummary").text.indexOf("Fee payer") >= 0)
                tryCompare(findChild(view, "sendFeeNotReviewed"), "visible", false)
                tryVerify(function() { return send.canConfirm })
                fakeBackend.sendReviewError = "review: fee_state_unavailable"
                tryCompare(button, "visible", true)
                compare(button.text, "Check fee again")
            } finally {
                fakeBackend.walletForeignPrivateSendAvailable = false
                fakeBackend.sendReviewError = ""
                fakeBackend.sendPreparedJson = ""
                fakeBackend.sendFeeReviewJson = ""
                send.close()
                tryCompare(send, "opened", false)
            }
        }

        // Deshielding to another user's public account: only with its own
        // capability, disclosed as leaving private state to another user.
        function test_foreignDeshieldingNeedsItsCapability() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var originalAccounts = fakeBackend.accountsJson
            fakeBackend.accountsJson = JSON.stringify([
                {accountId: "aaaaaaaaaaaaaaaa", accountKind: "private"}])
            // Without its capability, a recipient outside the wallet is not
            // the foreign deshielding route at all.
            var closedSend = openReviewedSend("private")
            verify(!closedSend.foreignDeshieldingTransfer)
            verify(!closedSend.canConfirm)
            closedSend.close()
            tryCompare(closedSend, "opened", false)
            fakeBackend.walletForeignDeshieldingAvailable = true
            var send = openReviewedSend("private")
            try {
                verify(send.foreignDeshieldingTransfer)
                compare(send.expectedTransferKind, "private_to_foreign_public_native_transfer")
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "private",
                    maxCharge: "5000", tip: "0", feeAtHead: "4000", payer: "P", height: "5"})
                tryVerify(function() { return send.feeReview !== null && send.feeReview.kind === "private" })
                tryVerify(function() { return send.canConfirm })
                checkSendGas(send,"409780","235663")
                // The capability withdrawn: the prepared request no longer matches.
                fakeBackend.walletForeignDeshieldingAvailable = false
                tryVerify(function() { return !send.canConfirm })
                fakeBackend.walletDeshieldingAvailable = true   // the owned capability is not enough
                verify(!send.canConfirm)
                fakeBackend.walletForeignDeshieldingAvailable = true
                tryVerify(function() { return send.canConfirm })
                var summary = findChild(view, "sendConfirmSummary").text
                verify(summary.indexOf("Leaving private state") === 0)
                verify(summary.indexOf("another user's account") >= 0)
                verify(findChild(view, "sendReviewRecipient").text.indexOf("must exist on chain") >= 0)
                // After submission: no recipient action, and no pending-receive wording.
                clickSendAction(findChild(view, "sendConfirmButton"))
                fakeBackend.finishExecute(send.executeAttempt, "submitted")
                var receipt = findChild(view, "sendRecipientReceiptText")
                tryCompare(receipt, "visible", true)
                verify(receipt.text.indexOf("no action needed from the recipient") >= 0)
                verify(receipt.text.indexOf("pending") < 0)
            } finally {
                fakeBackend.walletDeshieldingAvailable = false
                fakeBackend.walletForeignDeshieldingAvailable = false
                fakeBackend.accountsJson = originalAccounts
                send.close()
            }
        }

        function test_populatedDraftCardsScrollAndHaveDistinctInteractiveActions() {
            var w = fixture.width, h = fixture.height
            var oldAccounts = fakeBackend.accountsJson, oldId = fakeBackend.accountId
            var source = "aa".repeat(32), dest = "dd".repeat(32)
            fixture.width = 520
            fixture.height = 430
            fakeBackend.accountId = source
            fakeBackend.accountsJson = JSON.stringify([{accountId: source, accountKind: "public", name: "Public account 2"}])
            var records = []
            for (var i = 1; i <= 5; ++i)
                records.push({requestId: String(i), accountId: source, destinationAccountId: dest,
                    amountLe16Hex: "00010000000000000000000000000000", status: "pending",
                    signingSource: "software", kind: "public_native_transfer"})
            fakeBackend.sendPendingTransactionsJson = JSON.stringify(records)
            var dialog = findChild(view, "sendDialog")
            dialog.accountId = source
            dialog.accountKind = "public"
            dialog.requestsMode = true
            dialog.open()
            try {
                var rows = findChild(view, "recoveredPendingRepeater")
                tryCompare(rows, "count", 5)
                var last = rows.itemAt(4)
                verify(last.border.width > 0 && last.radius > 0)
                compare(findChild(last, "draftAmount").text, view.formatBaseUnits("256"))
                compare(findChild(last, "draftDestination").text, "To · " + view.shortAccount(view.base58FromAccountHex(dest)))
                var review = findChild(last, "resumePendingButton")
                var cancel = findChild(last, "cancelPendingButton")
                compare(review.text, "Review")
                compare(cancel.text, "Cancel draft")
                compare(cancel.Accessible.name, "Cancel draft 5")
                var scroll = findChild(view, "sendScroll")
                tryVerify(function() { return scroll.contentHeight > scroll.availableHeight })
                var flick = scroll.contentItem
                flick.contentY = flick.contentHeight - flick.height
                tryVerify(function() {
                    var p = cancel.mapToItem(scroll, 0, 0)
                    return p.y >= 0 && p.y + cancel.height <= scroll.height + 1
                })
                var rp = review.mapToItem(last, 0, 0), cp = cancel.mapToItem(last, 0, 0)
                verify(Math.abs(rp.y - cp.y) < 2 && rp.x + review.width <= cp.x)
                verify(cancel.background.color !== review.background.color)
                var offscreenCancel = findChild(rows.itemAt(0), "cancelPendingButton")
                var normal = offscreenCancel.background.color
                compare(normal, Qt.color("#1AF281A0"))
                var reviewPoint = review.mapToItem(view, review.width / 2, review.height / 2)
                var cancelPoint = cancel.mapToItem(view, cancel.width / 2, cancel.height / 2)
                mouseMove(view, reviewPoint.x, reviewPoint.y, 50)
                wait(100)
                mouseMove(view, cancelPoint.x, cancelPoint.y, 50)
                tryVerify(function() { return cancel.hoverActive && cancel.background.color !== normal })
                cancel.forceActiveFocus()
                tryVerify(function() { return cancel.activeFocus && cancel.background.border.width === 2 })
                var calls = fakeBackend.draftCancellationCalls
                mousePress(cancel, cancel.width / 2, cancel.height / 2)
                verify(cancel.down)
                verify(cancel.background.color !== normal)
                mouseRelease(cancel, cancel.width / 2, cancel.height / 2)
                tryVerify(function() { return findChild(view, "confirmPendingCancellation").visible })
                compare(fakeBackend.draftCancellationCalls, calls)
                // Cancel opens an explicit confirmation; no mutation without it.
                findChild(view, "cancelPendingDialog").close()
                compare(fakeBackend.draftCancellationCalls, calls)
            } finally {
                dialog.close()
                fixture.width = w; fixture.height = h
                fakeBackend.accountsJson = oldAccounts; fakeBackend.accountId = oldId
                fakeBackend.sendPendingTransactionsJson = "[]"
            }
        }

        function test_foreignPrivateDraftResumesWithoutKeysAndRequiresFreshReview() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            fakeBackend.walletForeignPrivateSendAvailable = true
            fakeBackend.zoneBindingJson = JSON.stringify({code: "zone_already_bound",
                pendingReopen: false, zoneId: "ab".repeat(32), channelId: "cd".repeat(32),
                genesisHash: "ef".repeat(32), network: "devnet", sequencer: "s", source: "pin"})
            var send = findChild(view, "sendDialog")
            var source = "aa".repeat(32), npk = "44".repeat(32)
            for (var kind of ["public", "private"]) {
                fakeBackend.accountId = source
                fakeBackend.accountKind = kind
                fakeBackend.accountsJson = JSON.stringify([{accountId: source, accountKind: kind}])
                var saved = {requestId: "42", accountId: source, destinationAccountId: npk,
                    kind: kind + "_to_foreign_private_native_transfer",
                    amountLe16Hex: "00010000000000000000000000000000",
                    signingSource: "software", status: "pending",
                    recipientKeysFingerprint: "0123456789abcdef"}
                fakeBackend.sendPendingTransactionsJson = JSON.stringify([saved])
                fakeBackend.sendPreparedJson = ""
                fakeBackend.sendFeeReviewJson = ""
                var reviews = fakeBackend.reviews
                send.accountId = source
                send.accountKind = kind
                send.requestsMode = true
                send.open()
                tryCompare(send, "opened", true)
                var rows = findChild(view, "recoveredPendingRepeater")
                tryCompare(rows, "count", 1)
                var review = findChild(rows.itemAt(0), "resumePendingButton")
                tryVerify(function() { return review.visible && review.enabled })
                compare(findChild(rows.itemAt(0), "draftDestination").text, "Recipient key · 0123456789abcdef")
                clickSendAction(review)
                tryCompare(fakeBackend, "resumedRequest", "42")
                verify(send.reviewing && send.foreignKeysMode && send.resumedForeign)
                compare(findChild(view, "sendRecipientKeysField").text, "")
                compare(send.expectedTransferKind, saved.kind)
                verify(!send.canConfirm)
                var response = Object.assign({}, saved, {resumed: true,
                    recipientReceipt: {receipt: "pending_recipient_receive"}})
                // A wrong request, changed amount or different receive-key pair cannot review.
                for (var change of [{requestId: "43"}, {amountLe16Hex: "01010000000000000000000000000000"},
                        {recipientKeysFingerprint: "fedcba9876543210"}, {resumed: false}]) {
                    fakeBackend.sendPreparedJson = JSON.stringify(Object.assign({}, response, change))
                    wait(20)
                    compare(send.preparedTransaction, null)
                    compare(fakeBackend.reviews, reviews)
                    verify(!send.canConfirm)
                }
                fakeBackend.sendPreparedJson = JSON.stringify(response)
                tryVerify(function() { return send.preparedTransaction !== null })
                tryCompare(fakeBackend, "reviews", reviews + 1)
                verify(!send.canConfirm)
                fakeBackend.sendFeeReviewJson = JSON.stringify(kind === "public"
                    ? {requestId: "42", kind: "public", maxCharge: "1200", bufferPercent: "10",
                        reserveAtHead: "1090", tip: "0", feeAtHead: "900", payer: "P", height: "5"}
                    : {requestId: "42", kind: "private", maxCharge: "5000",
                        tip: "0", feeAtHead: "4000", payer: "P", height: "5"})
                tryVerify(function() { return send.canConfirm })
                checkSendGas(send,kind === "public" ? "0" : "409764",kind === "public" ? "489" : "235664")
                verify(send.confirmationSummary.indexOf("0123456789abcdef") >= 0)
                var compactRows = findChild(view, "sendConfirmSummary").reviewLines.join("\n")
                verify(compactRows.indexOf("Recipient must receive this payment") >= 0)
                verify(compactRows.indexOf("External private · receive keys 0123456789abcdef") >= 0)
                if (kind === "private") {
                    verify(compactRows.indexOf("Reviewed reserve") >= 0)
                    verify(compactRows.indexOf("not enforceable for private fees") >= 0)
                }
                compare(fakeBackend.walletExecutes, 0)
                compare(fakeBackend.foreignPrepareCalls.length, 0)
                fakeBackend.walletForeignPrivateSendAvailable = false
                verify(!send.canConfirm)
                fakeBackend.walletForeignPrivateSendAvailable = true
                send.close()
                tryCompare(send, "opened", false)
                verify(!send.resumedForeign)
            }
        }

        function test_deshieldingPendingRequestResumesWithItsOwnLabel() {
            var originalAccounts = fakeBackend.accountsJson
            var originalPending = fakeBackend.sendPendingTransactionsJson
            fakeBackend.accountsJson = JSON.stringify([
                {accountId: "aaaaaaaaaaaaaaaa", accountKind: "private"},
                {accountId: sendRecipientId, accountKind: "public"}])
            var send = findChild(view, "sendDialog")
            send.accountId = "aaaaaaaaaaaaaaaa"
            send.accountKind = "private"
            send.requestsMode = true   // saved requests live in Requests
            send.open()
            try {
                fakeBackend.sendPendingTransactionsJson = JSON.stringify([{requestId: "7",
                    kind: "private_to_public_native_transfer", accountId: "aaaaaaaaaaaaaaaa",
                    destinationAccountId: sendRecipientId,
                    amountLe16Hex: "00010000000000000000000000000000",
                    signingSource: "software", status: "pending", routeMismatch: false}])
                tryVerify(function() { return send.recoveredPending.length === 1 })
                // Repeater delegates are reached through the repeater.
                var repeater = findChild(view, "recoveredPendingRepeater")
                tryVerify(function() { return repeater.count === 1 })
                var resume = findChild(repeater.itemAt(0), "resumePendingButton")
                verify(resume !== null)
                compare(resume.text, "Review")
                verify(findChild(repeater.itemAt(0), "draftRoute").text.indexOf("Deshield") === 0)
                verify(resume.visible)
            } finally {
                fakeBackend.sendPendingTransactionsJson = originalPending
                fakeBackend.accountsJson = originalAccounts
                send.close()
            }
        }

        // Base58, Public/<Base58> and hex recipients all reach the backend as
        // the same canonical hex ID; invalid text never prepares anything.
        function test_sendPassesCanonicalRecipientForEveryAddressForm() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = findChild(view, "sendDialog")
            var forms = [sendRecipientAddress, "Public/" + sendRecipientAddress,
                         sendRecipientId, sendRecipientId.toUpperCase(),
                         "  " + sendRecipientAddress + "  "]
            for (var i = 0; i < forms.length; ++i) {
                fakeBackend.prepareCalls = []
                fakeBackend.sendPreparedJson = ""
                send.accountId = fakeBackend.accountId
                send.accountKind = "public"
                send.open()
                findChild(view, "sendRecipientField").text = forms[i]
                findChild(view, "sendAmountField").text = "0.001"
                compare(send.recipientAccountId, sendRecipientId, forms[i])
                clickSendAction(findChild(view, "sendPrepareButton"))
                compare(fakeBackend.prepareCalls.length, 1, forms[i])
                compare(fakeBackend.prepareCalls[0][1], sendRecipientId, forms[i])
                compare(fakeBackend.walletExecutes, 0)
                send.close()
                tryCompare(send, "opened", false)
            }
            var invalid = [sendRecipientAddress.slice(0, -1) + "0", "Public/" + sendRecipientId,
                           sendRecipientId.slice(1), "zz".repeat(32), ""]
            for (var j = 0; j < invalid.length; ++j) {
                fakeBackend.prepareCalls = []
                send.accountId = fakeBackend.accountId
                send.accountKind = "public"
                send.open()
                findChild(view, "sendRecipientField").text = invalid[j]
                findChild(view, "sendAmountField").text = "0.001"
                compare(send.recipientAccountId.length === 64 && send.recipientAccountId === sendRecipientId, false, invalid[j])
                var next = findChild(view, "sendPrepareButton")
                if (!send.recipientValid)
                    verify(!next.enabled, invalid[j])
                compare(fakeBackend.prepareCalls.length, 0, invalid[j])
                send.close()
                tryCompare(send, "opened", false)
            }
        }

        function test_composerWaitsForBackgroundSyncThenPreparesNormally() {
            fakeBackend.walletExecutionAvailable = false
            fakeBackend.walletExecutionBlocker = "execution_status_unavailable"
            fakeBackend.backgroundSyncInFlight = true
            var send = findChild(view, "sendDialog")
            send.accountId = fakeBackend.accountId
            send.accountKind = "public"
            send.open()
            try {
                findChild(view, "sendRecipientField").text = sendRecipientId
                findChild(view, "sendAmountField").text = "0.000000256"
                var next = findChild(view, "sendPrepareButton")
                var prior = fakeBackend.executionAvailabilityRefreshes
                tryVerify(function() { return fakeBackend.foregroundActive })
                verify(findChild(view, "sendSyncWaiting").visible)
                verify(!findChild(view, "sendSubmissionNotice").visible)
                verify(!next.enabled)
                compare(fakeBackend.prepareCalls.length, 0)
                compare(fakeBackend.executionAvailabilityRefreshes, prior)
                fakeBackend.executionStatusPending = true
                fakeBackend.backgroundSyncInFlight = false
                verify(!next.enabled)
                fakeBackend.walletExecutionAvailable = true
                fakeBackend.walletExecutionBlocker = ""
                fakeBackend.executionStatusPending = false
                tryVerify(function() { return next.enabled })
                verify(!findChild(view, "sendSyncWaiting").visible)
                clickSendAction(next)
                compare(fakeBackend.prepareCalls.length, 1)
            } finally {
                fakeBackend.backgroundSyncInFlight = false
                fakeBackend.executionStatusPending = false
                send.close()
            }
        }

        function test_continuePreparesAndReviewsExactlyOnceWithoutSubmitting() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = findChild(view, "sendDialog")
            send.accountId = fakeBackend.accountId
            send.accountKind = "public"
            send.open()
            findChild(view, "sendRecipientField").text = sendRecipientId
            findChild(view, "sendAmountField").text = "0.000000256"
            var next = findChild(view, "sendPrepareButton")
            var review = findChild(view, "sendReviewFeeButton")
            var confirm = findChild(view, "sendConfirmButton")
            tryVerify(function() { return next.visible && next.enabled })
            compare(next.text, "Continue")
            verify(!review.visible)
            verify(!confirm.visible)
            clickSendAction(next)
            compare(fakeBackend.prepareCalls.length, 1)
            verify(!next.visible)
            verify(!confirm.visible)
            compare(fakeBackend.reviews, 0)
            fakeBackend.sendBusy = true
            fakeBackend.sendPreparedJson = JSON.stringify({requestId: "42",
                kind: "public_native_transfer", accountId: fakeBackend.accountId,
                destinationAccountId: sendRecipientId,
                amountLe16Hex: "00010000000000000000000000000000",
                signingSource: "software", status: "pending"})
            wait(30)
            compare(fakeBackend.reviews, 0)
            fakeBackend.sendBusy = false
            // Public Send is reviewed without signing at the maximum you approve.
            var maximum = findChild(view, "sendMaxFeeField")
            verify(!maximum.visible)
            clickSendAction(findChild(view, "sendAdvancedToggle"))
            tryVerify(function() { return maximum.visible })
            wait(30)
            compare(fakeBackend.reviews, 0)
            maximum.text = "0.0000012"
            tryVerify(function() { return review.visible && review.enabled })
            compare(review.text, "Check fee")
            clickSendAction(review)
            compare(fakeBackend.reviews, 1)
            compare(fakeBackend.maximumReviews, 1)
            compare(fakeBackend.lastReviewMaximum, "1200")
            fakeBackend.sendReviewBusy = true
            tryCompare(findChild(view, "sendProgressIndicator"), "visible", true)
            compare(findChild(view, "sendHeader").title, "Public send · calculating fee")
            verify(findChild(view, "sendFeeLoadingText").visible)
            verify(!findChild(view, "sendAdvancedToggle").visible)
            verify(!findChild(view, "sendCancelRequestButton").visible)
            compare(findChild(view, "sendCloseButton").text, "Save for later")
            verify(!confirm.visible)
            verify(!review.visible)
            verify(!send.canConfirm)
            compare(fakeBackend.walletExecutes, 0)
            fakeBackend.sendFeeReviewJson = publicReview("1200")
            fakeBackend.sendReviewBusy = false
            tryVerify(function() { return confirm.visible && confirm.enabled })
            verify(!findChild(view, "sendProgressIndicator").visible)
            verify(!findChild(view, "sendFeeLoadingText").visible)
            compare(findChild(view, "sendHeader").title, "Review · Public send")
            verify(!review.visible)
            wait(30)
            compare(fakeBackend.reviews, 1)
            compare(fakeBackend.walletExecutes, 0)
            clickSendAction(confirm)
            compare(fakeBackend.walletExecutes, 1)
            fakeBackend.finishExecute(send.executeAttempt, "submitted")
            tryVerify(function() { return send.executeFinished })
            verify(!confirm.visible)
            verify(!review.visible)
            verify(!next.visible)
            send.close()
        }

        function test_compactSendReviewCanScrollToConfirmation() {
            var oldWidth = fixture.width
            var oldHeight = fixture.height
            var send = findChild(view, "sendDialog")
            try {
                fixture.width = 720
                fixture.height = 420
                fakeBackend.walletExecutionAvailable = true
                fakeBackend.walletExecutionBlocker = ""
                send = openReviewedSend()
                var scroll = findChild(view, "sendScroll")
                var summary = findChild(view, "sendConfirmSummary")
                tryCompare(send, "opened", true)
                tryVerify(function() {
                    return scroll.contentItem.contentHeight > scroll.contentItem.height
                        && summary.visible && summary.height > 0
                })
                verify(send.height <= fixture.height - 40)
                verify(summary.text.indexOf("Maximum debit") >= 0)
                compare(fakeBackend.walletExecutes, 0)
                clickSendAction(findChild(view, "sendConfirmButton"))
                compare(fakeBackend.walletExecutes, 1)
                compare(fakeBackend.lastExecuteRequest, "42")
                fakeBackend.finishExecute(send.executeAttempt, "submitted")
                tryVerify(function() { return send.executeFinished })
                verify(!findChild(view, "sendConfirmButton").visible)
            } finally {
                fakeBackend.sendExecuteBusy = false
                send.close()
                fixture.width = oldWidth
                fixture.height = oldHeight
            }
        }

        function test_closedComposeDoesNotAutomaticallyReviewLatePreparation() {
            var send = findChild(view, "sendDialog")
            send.accountId = fakeBackend.accountId
            send.accountKind = "public"
            send.open()
            findChild(view, "sendRecipientField").text = sendRecipientId
            findChild(view, "sendAmountField").text = "0.000000256"
            var next = findChild(view, "sendPrepareButton")
            tryVerify(function() { return next.enabled })
            clickSendAction(next)
            fakeBackend.sendBusy = true
            send.close()
            fakeBackend.sendPreparedJson = JSON.stringify({requestId: "42",
                kind: "public_native_transfer", accountId: fakeBackend.accountId,
                destinationAccountId: sendRecipientId,
                amountLe16Hex: "00010000000000000000000000000000",
                signingSource: "software", status: "pending"})
            fakeBackend.sendBusy = false
            wait(50)
            compare(fakeBackend.reviews, 0)
            compare(fakeBackend.walletExecutes, 0)
        }

        // Main: Public Send is reviewed without signing at the exact maximum
        // fee approved; no tip is offered (reviewed fees use a zero tip), a
        // signing preview is never accepted, and editing the maximum voids it.
        function amountText(base) { return view.formatBaseUnits(base).split(" ")[0] }

        // Main: a signed dry-run preview is never a Public Send review, and
        // the approval binds the exact maximum the user entered.
        function test_publicSendIgnoresSigningPreviewsAndEditedMaximums() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            try {
                verify(send.canConfirm)
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "public",
                    maxCharge: "1200", bufferPercent: "10", reserveAtHead: "1090", tip: "0", feeAtHead: "900", payer: "P", height: "5"})
                tryVerify(function() { return send.feeReview === null })
                verify(!send.canConfirm)
                fakeBackend.sendFeeReviewJson = publicReview("1200")
                tryVerify(function() { return send.canConfirm })
                findChild(view, "sendMaxFeeField").text = amountText("1201")
                verify(send.feeReview === null)
                verify(!send.canConfirm)
                send.confirmExecution()
                compare(fakeBackend.walletExecutes, 0)
                findChild(view, "sendMaxFeeField").text = amountText("1200")
                tryVerify(function() { return send.canConfirm })
            } finally {
                send.close()
            }
        }

        function test_publicSendMaximumRefusalsAreExplained() {
            var send = openReviewedSend()
            try {
                fakeBackend.sendFeeReviewJson = ""
                var refusal = findChild(view, "sendReviewRefusal")
                fakeBackend.sendReviewError = "review: fee_maximum_invalid"
                tryVerify(function() { return refusal.text.indexOf("maximum fee you approve") >= 0 })
                fakeBackend.sendReviewError = "review: insufficient_balance_for_fee"
                tryVerify(function() { return refusal.text.indexOf("plus the fee") >= 0 })
                fakeBackend.sendReviewError = "review: fee_state_unavailable"
                tryVerify(function() { return refusal.text.indexOf("Nothing was signed or sent") >= 0 })
                fakeBackend.sendReviewError = "review: approved_maximum_mismatch"
                tryVerify(function() { return refusal.text.indexOf("does not match this request's review") >= 0 })
            } finally {
                fakeBackend.sendReviewError = ""
                send.close()
            }
        }

        // Main: no arbitrary fee limit. A maximum above the removed 20000
        // cap is reviewed and left to the user; a fee that rises past it is
        // not sent and needs a fresh review.
        function test_publicSendAboveTheOldCapIsShownAndLeftToTheUser() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            try {
                findChild(view, "sendMaxFeeField").text = amountText("20001")
                verify(!send.canConfirm)
                var before = fakeBackend.maximumReviews
                send.requestFeeReview()
                compare(fakeBackend.maximumReviews, before + 1)
                compare(fakeBackend.lastReviewMaximum, "20001")
                fakeBackend.sendFeeReviewJson = publicReview("20001")
                tryVerify(function() { return send.canConfirm })
                verify(send.confirmationSummary.indexOf(
                    "Enforceable maximum fee · " + view.formatBaseUnits("20001")) >= 0)
                verify(send.confirmationSummary.indexOf("Estimated network fee · 0.0000009 TestToken") >= 0)
                send.confirmExecution()
                compare(fakeBackend.walletExecutes, 1)
                fakeBackend.finishExecute(send.executeAttempt, "refused", "fee_review_cap_below_reserve")
                var outcome = findChild(view, "sendExecuteOutcomeText")
                tryVerify(function() { return outcome.text.indexOf("Not sent.") === 0 })
                verify(outcome.text.indexOf("above the maximum fee you approved") >= 0)
                verify(!send.canConfirm)
            } finally {
                send.close()
            }
        }

        function test_publicSendIsReviewedAtTheApprovedMaximumWithoutSigning() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            try {
                checkSendGas(send,"0","554")
                verify(send.canConfirm)
                verify(!findChild(view, "sendTipField").visible)
                compare(send.tipBaseUnits, "0")
                var maximum = findChild(view, "sendMaxFeeField")
                verify(!maximum.visible)
                clickSendAction(findChild(view, "sendAdvancedToggle"))
                verify(maximum.visible)
                verify(findChild(view, "sendMaxFeeNotice").text.indexOf("Must cover the verified network reserve") === 0)
                verify(findChild(view, "sendConfirmSummary").text.indexOf("Enforceable maximum fee · 0.0000012 TestToken") >= 0)
                verify(findChild(view, "sendConfirmSummary").text.indexOf("Estimated network fee · 0.0000009 TestToken") >= 0)
                // A signing preview is never a Public Send review.
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "public",
                    maxCharge: "1200", bufferPercent: "10", reserveAtHead: "1090", tip: "0", feeAtHead: "900", payer: "P", height: "5"})
                tryVerify(function() { return send.feeReview === null })
                verify(!send.canConfirm)
                fakeBackend.sendFeeReviewJson = publicReview("1200")
                tryVerify(function() { return send.canConfirm })
                // Editing the maximum voids the review until it is reviewed again.
                maximum.text = "0.000001201"
                verify(send.feeReview === null)
                verify(!send.canConfirm)
                for (var bad of ["0", "abc", "-1", "0.0000000001"]) {
                    maximum.text = bad
                    compare(send.maximumFeeValue, "")
                    verify(!findChild(view, "sendReviewFeeButton").enabled)
                }
                maximum.text = "0.000001201"
                fakeBackend.reviews = 0
                clickSendAction(findChild(view, "sendReviewFeeButton"))
                compare(fakeBackend.reviews, 1)
                compare(fakeBackend.lastReviewMaximum, "1201")
                fakeBackend.sendFeeReviewJson = publicReview("1201")
                tryVerify(function() { return send.canConfirm })
            } finally {
                findChild(view, "sendMaxFeeField").text = ""
                send.close()
            }
        }

        function test_unknownOutcomesNeverSayNothingWasSent() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            // Every code, including refusal codes whose own text says nothing
            // was sent, is worded as an unknown outcome.
            var codes = ["execution_indeterminate", "submitted_fee_mismatch", "persistence_failed",
                         "generic_result_secrets_unexpected", "generic_result_invalid",
                         "fee_review_unverified", "fee_state_regressed", "fee_review_changed",
                         "insufficient_balance_for_fee", "balance_unavailable", ""]
            for (var i = 0; i < codes.length; ++i) {
                var text = view.unknownOutcomeCodeText(codes[i]).toLowerCase()
                verify(text.indexOf("nothing was sent") < 0, codes[i])
                verify(text.indexOf("sent nothing") < 0, codes[i])
                verify(text.indexOf("may or may not have been sent") >= 0, codes[i])
            }
            var send = openReviewedSend()
            try {
                clickSendAction(findChild(view, "sendConfirmButton"))
                fakeBackend.finishExecute(send.executeAttempt, "indeterminate",
                                          "generic_result_secrets_unexpected")
                var outcome = findChild(view, "sendExecuteOutcomeText")
                tryVerify(function() { return outcome.text.indexOf("Unknown outcome") === 0 })
                verify(outcome.text.toLowerCase().indexOf("nothing was sent") < 0)
                verify(outcome.text.indexOf("could not be verified") >= 0)
            } finally {
                send.close()
            }
            // An indeterminate fee preview.
            send = openReviewedSend()
            try {
                fakeBackend.sendFeeReviewJson = ""
                fakeBackend.sendReviewError = "review: indeterminate: fee_state_regressed"
                var notice = findChild(view, "sendReviewIndeterminate")
                tryVerify(function() { return notice.visible })
                verify(notice.text.toLowerCase().indexOf("nothing was sent") < 0)
                verify(findChild(view, "sendReviewRefusal").text === ""
                       || !findChild(view, "sendReviewRefusal").visible)
            } finally {
                fakeBackend.sendReviewError = ""
                send.close()
            }
        }

        function test_intentionalRepeatWarningDoesNotDisableConfirmation() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            try {
                var fee = JSON.parse(fakeBackend.sendFeeReviewJson)
                fee.equivalentUnresolved = true
                fakeBackend.sendFeeReviewJson = JSON.stringify(fee)
                var notice = findChild(view, "sendConfirmButtonRepeatNotice")
                tryVerify(function() { return notice.visible && notice.text.indexOf("both may settle") >= 0 })
                verify(notice.text.indexOf("new payment") >= 0)
                verify(findChild(view, "sendConfirmButton").enabled)
                compare(fakeBackend.walletExecutes, 0)
                clickSendAction(findChild(view, "sendConfirmButton"))
                compare(fakeBackend.walletExecutes, 1)
            } finally {
                send.close()
            }
        }

        function test_ownedRecipientCardsAreVisibleSelectableAndScopeBound() {
            var oldAccounts = fakeBackend.accountsJson
            var oldId = fakeBackend.accountId
            var oldKind = fakeBackend.accountKind
            var source = "aa".repeat(32), first = "bb".repeat(32), second = "cc".repeat(32)
            fakeBackend.accountsJson = JSON.stringify([
                {accountId: source, accountKind: "public", name: "Public account"},
                {accountId: first, accountKind: "private", name: "Private account 1"},
                {accountId: second, accountKind: "private", name: "Private account 2"},
                {accountId: "dd".repeat(32), accountKind: "public", name: "Other public"}])
            fakeBackend.accountId = source
            fakeBackend.accountKind = "public"
            var send = findChild(view, "sendDialog")
            try {
                send.accountId = source
                send.accountKind = "public"
                send.open()
                tryCompare(send, "opened", true)
                send.setRecipientChoice("private", "mine")
                var picker = findChild(view, "sendOwnedAccountRepeater")
                tryCompare(picker, "count", 2)
                var one = picker.itemAt(0), two = picker.itemAt(1)
                verify(one.enabled && two.enabled)
                verify(!one.chosen && !two.chosen && !send.recipientValid)
                compare(one.Accessible.checked, false)
                var card = findChild(one, "ownedRecipientCard")
                var radio = findChild(one, "ownedRecipientRadio")
                var dot = findChild(one, "ownedRecipientRadioDot")
                verify(card.border.width > 0 && card.color.a > 0)
                verify(card.color !== Qt.color("#FFFFFF"))
                verify(radio.visible && radio.border.width > 0 && !dot.visible)
                verify(one.height >= 40)
                verify(one.text.indexOf("Private account 1") >= 0)
                verify(one.text.indexOf(first) < 0)
                clickSendAction(one)
                tryVerify(function() { return one.chosen && !two.chosen && dot.visible })
                compare(one.Accessible.checked, true)
                compare(dot.color, view.cyan)
                compare(radio.border.color, view.cyan)
                compare(send.recipientAccountId, first)
                compare(findChild(view, "sendOwnedRecipientAddress").text, view.base58FromAccountHex(first))
                verify(!findChild(view, "sendOwnedRecipientAddress").visible)
                two.forceActiveFocus()
                keyClick(Qt.Key_Space)
                tryVerify(function() { return two.chosen && !one.chosen })
                compare(send.recipientAccountId, second)
                fakeBackend.accountId = "dd".repeat(32)
                verify(!one.enabled && !two.enabled)
                compare(card.color, Qt.color("#080F1B"))
                fakeBackend.accountId = source
                verify(one.enabled && two.enabled)
                view.privacyMode = true
                verify(!one.enabled && !two.enabled)
                verify(one.text.indexOf(first) < 0)
                view.privacyMode = false
                send.setRecipientChoice("public", "mine")
                tryCompare(picker, "count", 1)
                verify(!picker.itemAt(0).chosen && !send.recipientValid)
                compare(picker.itemAt(0).text.indexOf("Other public"), 0)
            } finally {
                send.close()
                view.privacyMode = false
                fakeBackend.accountsJson = oldAccounts
                fakeBackend.accountId = oldId
                fakeBackend.accountKind = oldKind
            }
        }

        function test_reviewedFeePayerResolvesCanonicalOwnedIdentity() {
            var pub = "aa".repeat(32), priv = "bb".repeat(32), other = "cc".repeat(32)
            fakeBackend.accountsJson = JSON.stringify([
                {accountId: pub, accountKind: "public", name: "Public account 2"},
                {accountId: priv, accountKind: "private", name: "Private account 1"}])
            fakeBackend.accountId = pub
            fakeBackend.accountKind = "public"
            var payer = view.base58FromAccountHex(pub)
            var label = "Public account 2 · " + view.shortAccount(payer)
            compare(view.reviewedFeePayerLabel(payer, pub, "public"), label)
            compare(view.reviewedFeePayerLabel(pub, pub, "public"), label)
            // Both public Send and Shield use a public sender as payer.
            compare(view.reviewedFeePayerLabel(payer, pub, "public"), label)
            var privateLabel = "Private account 1 · " + view.shortAccount(view.base58FromAccountHex(priv))
            compare(view.reviewedFeePayerLabel(view.base58FromAccountHex(priv), priv, "private"), privateLabel)
            // Assert actual summary rows in each route, not just helper output.
            var send = openReviewedSend("public", pub)
            try {
                var review = JSON.parse(fakeBackend.sendFeeReviewJson)
                review.payer = payer
                fakeBackend.sendFeeReviewJson = JSON.stringify(review)
                tryVerify(function() { return send.confirmationSummary.indexOf("Fee payer · " + label) >= 0 })
                send.advancedReviewOpen = true
                verify(findChild(view, "sendAdvancedIdentity").text.indexOf("Fee payer address · " + payer) >= 0)
                var inventory = JSON.parse(fakeBackend.accountsJson)
                inventory.push({accountId: sendRecipientId, accountKind: "private", name: "Private destination"})
                fakeBackend.accountsJson = JSON.stringify(inventory)
                var prepared = JSON.parse(fakeBackend.sendPreparedJson)
                prepared.kind = "public_to_owned_private_native_transfer"
                fakeBackend.sendPreparedJson = JSON.stringify(prepared)
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "public",
                    maxCharge: "1200", bufferPercent: "10", reserveAtHead: "1090", tip: "0",
                    feeAtHead: "900", payer: payer, height: "5"})
                tryVerify(function() { return send.confirmationSummary.indexOf("Fee payer · " + label) >= 0 })
            } finally { send.close(); tryCompare(send, "opened", false) }
            fakeBackend.accountId = priv
            fakeBackend.accountKind = "private"
            send = openReviewedSend("private", priv)
            try {
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "private",
                    maxCharge: "5000", tip: "0", feeAtHead: "4000",
                    payer: view.base58FromAccountHex(priv), height: "5"})
                tryVerify(function() { return send.confirmationSummary.indexOf("Fee payer · " + privateLabel + " (private reserve)") >= 0 })
            } finally { send.close(); tryCompare(send, "opened", false) }
            compare(view.reviewedFeePayerLabel(view.base58FromAccountHex(other), pub, "public"),
                "Fee payer does not match sender")
            compare(view.reviewedFeePayerLabel("ab…cd", pub, "public"), "Account unavailable")
            compare(view.reviewedFeePayerLabel(payer, pub, "private"), "Account unavailable")
            view.privacyMode = true
            compare(view.reviewedFeePayerLabel(payer, pub, "public"), "Hidden in Privacy Mode")
        }

        function test_saveForLaterImmediatelyRefreshesOnlyVerifiedDrafts() {
            fakeBackend.sendPendingTransactionsJson = "[]"
            var drafts = findChild(view, "draftsButton")
            var requests = findChild(view, "pendingProviderApprovalButton")
            var dialog = openReviewedSend()
            try {
                var close = findChild(view, "sendCloseButton")
                compare(close.text, "Save for later")
                var prior = fakeBackend.pendingDraftRefreshes
                clickSendAction(close)
                tryCompare(dialog, "opened", false)
                compare(fakeBackend.pendingDraftRefreshes, prior + 1)
                verify(!drafts.pending && !requests.pending)
                // A verified Core pending-list reply lights immediately, not an
                // optimistic signal from the Save click itself.
                var pending = {requestId: "42", accountId: fakeBackend.accountId,
                    destinationAccountId: sendRecipientId, amountLe16Hex: "00010000000000000000000000000000",
                    signingSource: "software", status: "pending", kind: "public_native_transfer"}
                fakeBackend.sendPendingTransactionsJson = JSON.stringify([pending])
                tryVerify(function() { return drafts.pending && !requests.pending })
                pending.outcomeUnknown = true
                fakeBackend.sendPendingTransactionsJson = JSON.stringify([pending])
                tryVerify(function() { return !drafts.pending })
                pending.outcomeUnknown = false
                fakeBackend.sendPendingTransactionsJson = JSON.stringify([pending])
                tryVerify(function() { return drafts.pending })
                // A confirmed cancellation returns a fresh empty list.
                fakeBackend.sendPendingTransactionsJson = "[]"
                tryVerify(function() { return !drafts.pending && !requests.pending })
            } finally { dialog.close() }
        }

        function test_sendAndDraftSourceLabelsUseBoundAccountAndCanonicalAddress() {
            var originalAccounts = fakeBackend.accountsJson
            var oldId = fakeBackend.accountId
            var oldKind = fakeBackend.accountKind
            var source = "aa".repeat(32)
            var other = "bb".repeat(32)
            fakeBackend.accountsJson = JSON.stringify([
                {accountId: source, accountKind: "public", name: "Public account 2"},
                {accountId: other, accountKind: "public", name: "Different account"}])
            fakeBackend.accountId = source
            fakeBackend.accountKind = "public"
            var send = findChild(view, "sendDialog")
            try {
                send.accountId = source
                send.accountKind = "public"
                send.open()
                var label = findChild(view, "sendSourceLabel")
                tryVerify(function() { return label.visible })
                var full = view.base58FromAccountHex(source)
                compare(label.text, "From · Public account 2 · " + view.shortAccount(full))
                verify(label.text.indexOf(source) < 0)
                // Current selection changing must not rename the bound source.
                fakeBackend.accountId = other
                compare(label.text, "From · Public account 2 · " + view.shortAccount(full))
                verify(label.text.indexOf("Different account") < 0)
                fakeBackend.accountId = source
                send.setRecipientChoice("public", "mine")
                var picker = findChild(view, "sendOwnedAccountRepeater")
                tryCompare(picker, "count", 1)
                clickSendAction(picker.itemAt(0))
                compare(send.recipientAccountId, other)
                compare(findChild(view, "sendOwnedRecipientAddress").text, view.base58FromAccountHex(other))
                view.privacyMode = true
                compare(label.text, "From · Hidden in Privacy Mode")
                compare(findChild(view, "sendOwnedRecipientAddress").text, "Hidden in Privacy Mode")
                view.privacyMode = false
                send.close()
                tryCompare(send, "opened", false)

                fakeBackend.sendPendingTransactionsJson = JSON.stringify([{requestId: "7",
                    accountId: source, status: "pending", signingSource: "software",
                    kind: "public_native_transfer", destinationAccountId: other,
                    amountLe16Hex: "00010000000000000000000000000000"}])
                send.accountId = source
                send.accountKind = "public"
                send.requestsMode = true
                send.open()
                tryCompare(send, "opened", true)
                compare(label.text, "From · Public account 2 · " + view.shortAccount(full))
                compare(view.transactionAccountLabel("abcd", "public"), "Account unavailable")
                compare(view.transactionDisplayAddress("abcd"), "Address unavailable")
                verify(view.transactionAccountLabel(source, "private").indexOf("Public account 2") < 0)
            } finally {
                send.close()
                view.privacyMode = false
                fakeBackend.accountsJson = originalAccounts
                fakeBackend.sendPendingTransactionsJson = "[]"
                fakeBackend.accountId = oldId
                fakeBackend.accountKind = oldKind
            }
        }

        function test_defaultNativeReviewIsCompactAndPreservesConsent() {
            var source = "aa".repeat(32)
            var previous = fakeBackend.accountsJson
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            fakeBackend.accountId = source
            fakeBackend.accountsJson = JSON.stringify([
                {accountId: source, accountKind: "public", name: "Public account 2"},
                {accountId: sendRecipientId, accountKind: "public", name: "Savings"}])
            var send = openReviewedSend("public", source)
            try {
                var zone = JSON.parse(fakeBackend.zoneBindingJson)
                zone.network = "lez-testnet"
                fakeBackend.zoneBindingJson = JSON.stringify(zone)
                var reviewed = JSON.parse(publicReview("1200"))
                reviewed.payer = view.base58FromAccountHex(source)
                reviewed.nextReserveCeiling = "1300"
                reviewed.estimatedGas = {execution:"0",storage:"554"}
                fakeBackend.sendFeeReviewJson = JSON.stringify(reviewed)
                var summary = findChild(view, "sendConfirmSummary")
                var rows = summary.reviewLines.join("\n")
                verify(rows.indexOf("To · Savings · " + view.shortAccount(sendRecipientAddress)) >= 0)
                verify(rows.indexOf(sendRecipientAddress) < 0)
                verify(rows.indexOf("Network · LEZ Testnet") >= 0)
                verify(rows.indexOf("Fee payer · Public account 2") >= 0)
                verify(rows.indexOf("Estimated network fee · 0.0000009 TestToken") >= 0)
                verify(rows.indexOf("Total estimated debit · 0.000001156 TestToken") >= 0)
                verify(rows.indexOf("Maximum debit · 0.000001456 TestToken") >= 0)
                verify(rows.indexOf("Maximum may not cover the next-block fee rise.") >= 0)
                verify(rows.indexOf("Enforceable maximum fee") < 0)
                verify(rows.indexOf("Temporary hold") < 0)
                verify(rows.indexOf("Available balance") < 0)
                verify(!findChild(view, "sendShieldingFeeBuffer").visible)
                verify(!findChild(view, "sendGas").visible)
                var scroll = findChild(view, "sendScroll")
                tryVerify(function() { return scroll.contentHeight <= scroll.availableHeight + 1 })
                verify(findChild(view,"sendConfirmButton").visible && send.canConfirm)
                clickSendAction(findChild(view,"sendAdvancedToggle"))
                tryCompare(findChild(findChild(view,"sendGas"),"gas_storage"),"text","554")
                tryVerify(function() { return scroll.contentHeight > scroll.availableHeight })
                verify(summary.reviewLines.join("\n").indexOf(sendRecipientAddress) >= 0)
                verify(findChild(view,"sendAdvancedIdentity").visible)
                verify(findChild(view,"sendAdvancedIdentity").text.indexOf("base units") >= 0)
                verify(send.canConfirm)
                compare(fakeBackend.walletExecutes,0)
            } finally {
                send.close()
                fakeBackend.accountsJson = previous
                fakeBackend.accountId = "aaaaaaaaaaaaaaaa"
            }
        }

        function test_confirmationShowsEveryAmountBeforeConfirming() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            var summary = findChild(view, "sendConfirmSummary")
            verify(summary.visible)
            verify(summary.text.indexOf("Recipient · " + sendRecipientAddress) >= 0)
            verify(summary.text.indexOf("Transaction amount · 0.000000256 TestToken") >= 0)
            verify(summary.text.indexOf("Network · devnet") >= 0)
            // Public Send, reviewed without signing (main): no estimate, an
            // enforced limit at the approved maximum, and the maximum debit.
            verify(summary.text.indexOf("Estimated network fee · 0.0000009 TestToken") >= 0)
            verify(summary.text.indexOf("Tip · none") >= 0)
            verify(summary.text.indexOf("Enforceable maximum fee · 0.0000012 TestToken") >= 0)
            verify(summary.text.indexOf("Maximum debit · 0.000001456 TestToken") >= 0)
            verify(summary.text.indexOf("Maximum debit · 0.000001456 TestToken") >= 0)
            verify(summary.text.indexOf("Available balance · ") >= 0)
            verify(summary.text.indexOf("nothing is sent and you review again") >= 0)
            // The structured visible rows preserve every reviewed term.
            var rows = findChild(summary, "sendReviewRows")
            verify(rows !== null)
            verify(rows.count < summary.text.split("\n").length)
            verify(!findChild(view, "sendMaxFeeField").visible)
            verify(!findChild(view, "sendAdvancedIdentity").visible)
            clickSendAction(findChild(view, "sendAdvancedToggle"))
            tryVerify(function() { return findChild(view, "sendAdvancedIdentity").visible })
            tryCompare(rows, "count", summary.text.split("\n").length)
            var rendered = []
            for (var i = 0; i < rows.count; ++i) {
                var row = rows.itemAt(i)
                verify(row !== null && row.visible)
                var label = findChild(row, "sendReviewRowLabel")
                var value = findChild(row, "sendReviewRowValue")
                var note = findChild(row, "sendReviewRowNote")
                verify(label !== null && value !== null && note !== null && value.visible)
                if (label.text.length)
                    verify(label.visible)
                if (note.text.length)
                    verify(note.visible)
                tryVerify(function() {
                    return row.width > 0 && value.width > 0 && value.height > 0
                        && value.x + value.width <= row.width + 1
                        && value.y + value.height <= row.height + 1
                        && (!label.text.length || (label.width > 0 && label.height > 0
                            && (row.stacked ? value.y >= label.y + label.height
                                : value.x >= label.x + label.width)))
                        && (!note.text.length || (note.y >= Math.max(value.y + value.height,
                            label.y + label.height) && note.y + note.height <= row.height + 1))
                })
                rendered.push((label.text.length ? label.text + " · " : "")
                    + value.text + (note.text.length ? " " + note.text : ""))
            }
            compare(rendered[0], "Transaction amount · 0.000000256 TestToken")
            compare(rendered.sort().join("\n"), summary.text.split("\n").sort().join("\n"))
            // No arbitrary fee limit or high-fee warning is shown: the only
            // limit is the maximum the user approved.
            compare(summary.text.split("Enforceable maximum fee").length - 1, 1)
            verify(summary.text.indexOf("high") < 0)
            // Closing the review is not cancelling the request.
            compare(findChild(view, "sendCloseButton").text, "Save for later")
            verify(!findChild(view, "sendSubmissionNotice").visible)

            var confirm = findChild(view, "sendConfirmButton")
            compare(confirm.text, "Confirm")
            verify(confirm.enabled)
            clickSendAction(confirm)
            compare(fakeBackend.walletExecutes, 1)
            compare(fakeBackend.lastExecuteRequest, "42")
            compare(fakeBackend.lastExecuteAttempt, send.executeAttempt)
            // Never the provider approval endpoint.
            compare(fakeBackend.executes, 0)

            // No duplicate submission while waiting, by click or by call.
            verify(send.executePending)
            tryVerify(function() { return findChild(view, "sendProgressIndicator").visible })
            tryVerify(function() { return send.height < 350 })
            var pendingScroll=findChild(view,"sendScroll")
            tryVerify(function() { return pendingScroll.contentHeight <= pendingScroll.availableHeight + 1 })
            verify(!findChild(view,"sendFooter").visible)
            verify(!confirm.enabled)
            compare(confirm.text, "Sending…")
            send.confirmExecution()
            verify(!confirm.visible)
            compare(fakeBackend.walletExecutes, 1)
            verify(!findChild(view, "sendCloseButton").enabled)
            verify(!findChild(view, "sendReviewFeeButton").enabled)
            compare(send.closePolicy, 0)  // Popup.NoAutoClose
        }
        function test_confirmationStaysDisabledWhileCoreGatesAreClosed() {
            var send = openReviewedSend()
            verify(findChild(view, "sendConfirmSummary").visible)
            var confirm = findChild(view, "sendConfirmButton")
            compare(confirm.text, "Confirm")
            verify(!confirm.enabled)
            send.confirmExecution()
            compare(fakeBackend.walletExecutes, 0)
            var notice = findChild(view, "sendSubmissionNotice")
            verify(notice.visible)
            verify(notice.text.indexOf("Sending is currently unavailable") >= 0)
            verify(findChild(view, "sendConfirmBlocker").text.indexOf("Sending is currently unavailable") >= 0)

            fakeBackend.walletExecutionBlocker = "testnet_isolation_stale"
            tryVerify(function() {
                return findChild(view, "sendConfirmBlocker").text.indexOf("Reopen Field Wallet") >= 0 })
            verify(!confirm.enabled)

            // Testnet-only build outside its environment: explained, disabled.
            fakeBackend.walletExecutionBlocker = "testnet_wallet_outside_disposable_root"
            tryVerify(function() {
                return findChild(view, "sendConfirmBlocker").text.indexOf("Open a supported wallet") >= 0 })
            verify(!confirm.enabled)
            fakeBackend.walletExecutionBlocker = "testnet_isolation_unverified"
            tryVerify(function() {
                return findChild(view, "sendConfirmBlocker").text.indexOf("Reopen Field Wallet") >= 0 })
            verify(!confirm.enabled)
            fakeBackend.walletExecutionBlocker = "testnet_isolation_revoked"
            tryVerify(function() {
                return findChild(view, "sendConfirmBlocker").text.indexOf("Reopen Field Wallet") >= 0 })
            verify(!confirm.enabled)
            fakeBackend.walletExecutionBlocker = "testnet_submission_not_requested"
            tryVerify(function() {
                return findChild(view, "sendSubmissionNotice").text.indexOf("Reopen Field Wallet") >= 0 })
            verify(!confirm.enabled)
            send.confirmExecution()
            compare(fakeBackend.walletExecutes, 0)
        }

        function test_liveRevocationDisablesOpenSendConfirmation() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""

            var send = openReviewedSend()
            var confirm = findChild(view, "sendConfirmButton")
            var notice = findChild(view, "sendSubmissionNotice")

            verify(confirm.enabled)
            verify(!notice.visible)

            tryVerify(function() {
                return fakeBackend.executionAvailabilityRefreshes > 0
            })

            var before = fakeBackend.executionAvailabilityRefreshes

            // Do not directly change the displayed properties.
            // The real refresh timer must deliver the new status.
            fakeBackend.queuedExecutionStatus = {
                available: false,
                blocker: "testnet_isolation_revoked"
            }

            tryVerify(function() {
                return fakeBackend.executionAvailabilityRefreshes > before
                    && !confirm.enabled && notice.visible
            }, 5000)

            tryVerify(function() {
                return findChild(view, "sendConfirmBlocker")
                    .text.indexOf("Reopen Field Wallet") >= 0
            })

            verify(send.feeReview !== null)
            send.confirmExecution()
            compare(fakeBackend.walletExecutes, 0)
            compare(fakeBackend.executes, 0)
        }

        function test_confirmationRequiresAWalletOwnedPublicSoftwareRoute() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend("private")
            verify(!send.canConfirm)
            send.close()
            send = openReviewedSend()
            verify(send.canConfirm)
            // A review of another request is not a valid review.
            fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "41", kind: "public",
                maxCharge: "1", tip: "0", feeAtHead: "1", payer: "P", height: "5"})
            tryVerify(function() { return !send.canConfirm })
            compare(findChild(view, "sendConfirmSummary").text, "")
            fakeBackend.sendFeeReviewJson = ""
            tryVerify(function() { return !send.canConfirm })
            fakeBackend.walletExecutionUnsafe = true
            fakeBackend.sendFeeReviewJson = publicReview("1200")
            tryVerify(function() { return send.feeReview !== null })
            verify(!send.canConfirm)
            compare(fakeBackend.walletExecutes, 0)
        }
        function test_nativeSubmissionUsesPendingActivity_data() {
            return [
                {tag:"public_owned",source:"public",privacy:"public",owner:"mine",kind:"public_native_transfer"},
                {tag:"public_external",source:"public",privacy:"public",owner:"other",kind:"public_native_transfer"},
                {tag:"shield",source:"public",privacy:"private",owner:"mine",kind:"public_to_owned_private_native_transfer"},
                {tag:"public_foreign_private",source:"public",privacy:"private",owner:"other",kind:"public_to_foreign_private_native_transfer"},
                {tag:"private_owned_public",source:"private",privacy:"public",owner:"mine",kind:"private_to_public_native_transfer"},
                {tag:"private_external_public",source:"private",privacy:"public",owner:"other",kind:"private_to_foreign_public_native_transfer"},
                {tag:"private_owned_private",source:"private",privacy:"private",owner:"mine",kind:"private_to_owned_private_native_transfer"},
                {tag:"private_foreign_private",source:"private",privacy:"private",owner:"other",kind:"private_to_foreign_private_native_transfer"}
            ]
        }
        function test_nativeSubmissionUsesPendingActivity(data) {
            var beforeKind=fakeBackend.accountKind,beforeAccount=fakeBackend.accountId,beforeAccounts=fakeBackend.accountsJson
            var source="11".repeat(32),destination="22".repeat(32),hash="e".repeat(64)
            fakeBackend.accountId=source;fakeBackend.accountKind=data.source
            var inventory=[{accountId:source,accountKind:data.source,name:"Sender"}]
            if(data.owner==="mine")inventory.push({accountId:destination,accountKind:data.privacy,name:"Receiver"})
            fakeBackend.accountsJson=JSON.stringify(inventory)
            fakeBackend.walletExecutionAvailable=true;fakeBackend.walletExecutionBlocker=""
            fakeBackend.walletShieldingAvailable=true;fakeBackend.walletPrivateTransferAvailable=true
            fakeBackend.walletDeshieldingAvailable=true;fakeBackend.walletForeignPrivateSendAvailable=true;fakeBackend.walletForeignDeshieldingAvailable=true
            fakeBackend.zoneBindingJson=JSON.stringify({code:"zone_already_bound",pendingReopen:false,zoneId:"ab".repeat(32)})
            var send=findChild(view,"sendDialog"), pending=findChild(view,"pendingProgramActivity")
            try {
                send.accountId=source;send.accountKind=data.source;send.open();tryCompare(send,"opened",true)
                send.setRecipientChoice(data.privacy,data.owner)
                var foreign=data.privacy==="private"&&data.owner==="other"
                if(foreign)findChild(view,"sendRecipientKeysField").text=destination+"\n"+validVpkHex()
                else findChild(view,"sendRecipientField").text=destination
                findChild(view,"sendAmountField").text="0.000000256"
                send.reviewing=true;send.preparationRequested=true
                compare(send.expectedTransferKind,data.kind)
                var req={requestId:"42",kind:data.kind,accountId:source,destinationAccountId:destination,
                    amountLe16Hex:"00010000000000000000000000000000",signingSource:"software",status:"pending"}
                if(foreign){req.recipientKeysFingerprint="0123456789abcdef";req.recipientReceipt={recipient:"foreign_private",receipt:"pending_recipient_receive",senderCanConfirmCredit:false}}
                fakeBackend.sendPreparedJson=JSON.stringify(req)
                if(data.kind==="public_native_transfer"){
                    findChild(view,"sendMaxFeeField").text="0.0000012";fakeBackend.sendFeeReviewJson=publicReview("1200")
                }else if(data.source==="private")fakeBackend.sendFeeReviewJson=JSON.stringify({requestId:"42",kind:"private",maxCharge:"5000",tip:"0",feeAtHead:"4000",payer:"P",height:"5"})
                else fakeBackend.sendFeeReviewJson=JSON.stringify({requestId:"42",kind:"public",maxCharge:"1200",bufferPercent:"10",reserveAtHead:"1090",tip:"0",feeAtHead:"900",payer:"P",height:"5"})
                tryVerify(function(){return send.canConfirm})
                verify(!pending.visible && send.modal)
                var before=fakeBackend.walletExecutes
                send.confirmExecution();compare(fakeBackend.walletExecutes,before+1)
                tryCompare(pending,"visible",true);verify(!send.modal && send.opacity===0 && !view.accountControlsEnabled)
                var detail=findChild(view,"pendingProgramDetail").text
                verify(detail.indexOf("TestToken")>=0 && detail.indexOf("Sender")>=0,detail)
                if(foreign)verify(detail.indexOf("Another private wallet")>=0 && detail.indexOf(validVpkHex())<0)
                if(data.owner==="mine")verify(detail.indexOf("Receiver")>=0,detail)
                // The same request is not duplicated if an executing row has
                // already landed in the real journal's current view.
                fakeBackend.walletTransactionsJson=JSON.stringify([{requestId:"42",kind:data.kind,accountId:source,
                    destinationAccountId:destination,amountLe16Hex:req.amountLe16Hex,outcome:"executing",txHash:"",pollable:false}])
                tryCompare(view,"visibleActivityEntries",[])
                var attempt=send.executeAttempt
                fakeBackend.finishExecute(attempt,"submitted")
                verify(send.dashboardDetached);verify(!view.accountControlsEnabled)
                // Only a matching hash-bearing Activity row closes the result.
                fakeBackend.walletTransactionsJson=JSON.stringify([{requestId:"42",kind:data.kind,accountId:source,
                    destinationAccountId:destination,amountLe16Hex:req.amountLe16Hex,outcome:"submitted",txHash:hash,pollable:true}])
                tryCompare(send,"opened",false);tryCompare(pending,"visible",false)
                tryCompare(view,"accountControlsEnabled",true)
                compare(view.visibleActivityEntries.length,1)
            } finally {
                fakeBackend.sendExecuteBusy=false;fakeBackend.walletTransactionsJson="[]";fakeBackend.sendExecuteOutcome=""
                send.close();tryCompare(send,"opened",false)
                fakeBackend.accountKind=beforeKind;fakeBackend.accountId=beforeAccount;fakeBackend.accountsJson=beforeAccounts
            }
        }

        function test_outcomesAreCorrelatedAndInclusionIsNotSuccess() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            clickSendAction(findChild(view, "sendConfirmButton"))
            var attempt = send.executeAttempt
            tryCompare(findChild(view,"pendingProgramActivity"),"visible",true)
            verify(!send.modal && send.opacity===0 && !view.accountControlsEnabled)
            verify(findChild(view,"pendingProgramDetail").text.indexOf("TestToken")>=0)
            // Another attempt's outcome is ignored.
            fakeBackend.finishExecute("other-attempt", "submitted")
            wait(20)
            verify(send.executePending)
            var outcome = findChild(view, "sendExecuteOutcomeText")
            verify(outcome.text.indexOf("Sending") === 0)

            fakeBackend.finishExecute(attempt, "submitted")
            tryVerify(function() { return !send.executePending })
            verify(outcome.text.indexOf("Submitted to the sequencer") === 0)
            verify(outcome.text.indexOf("Not yet confirmed on chain") >= 0)
            verify(!/success|succeeded|completed/i.test(outcome.text))
            verify(!findChild(view, "sendConfirmButton").visible)
            compare(findChild(view, "sendCloseButton").text, "Close")
            send.confirmExecution()
            compare(fakeBackend.walletExecutes, 1)
        }
        function test_indeterminateOutcomeOffersNoRetryOrCancel() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            clickSendAction(findChild(view, "sendConfirmButton"))
            fakeBackend.finishExecute(send.executeAttempt, "indeterminate", "execution_response_lost")
            var outcome = findChild(view, "sendExecuteOutcomeText")
            tryVerify(function() { return outcome.text.indexOf("Unknown outcome") === 0 })
            verify(outcome.text.indexOf("Do not resend") >= 0)
            verify(outcome.text.indexOf("cannot be retried or cancelled") >= 0)
            verify(!findChild(view, "sendConfirmButton").visible)
            verify(!send.canConfirm)
            // The prepared request is gone, so no review or cancel control.
            verify(!findChild(view, "sendReviewFeeButton").visible)
            // Only pending requests are listed for review; this one is not.
            compare(send.recoveredPending.length, 0)
        }
        function test_refusedAndRejectedOutcomesAreExplained() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            clickSendAction(findChild(view, "sendConfirmButton"))
            fakeBackend.finishExecute(send.executeAttempt, "refused", "fee_state_regressed")
            var outcome = findChild(view, "sendExecuteOutcomeText")
            tryVerify(function() { return outcome.text.indexOf("Not sent.") === 0 })
            verify(outcome.text.indexOf("behind the one you reviewed") >= 0)
            // Refused: only the fresh-review action is visible until fees are ready.
            var confirm = findChild(view, "sendConfirmButton")
            verify(!confirm.visible)
            verify(!confirm.enabled)
            clickSendAction(findChild(view, "sendReviewFeeButton"))
            compare(fakeBackend.reviews, 1)
            compare(send.executeAttempt, "")
            fakeBackend.sendFeeReviewJson = publicReview("1200")
            tryVerify(function() { return confirm.enabled })

            clickSendAction(confirm)
            fakeBackend.finishExecute(send.executeAttempt, "rejected", "execution_failed")
            tryVerify(function() { return outcome.text.indexOf("Rejected") === 0 })
            verify(outcome.text.indexOf("not executed") >= 0)
            verify(!findChild(view, "sendConfirmButton").visible)
        }
        function test_staleOutcomeIsNotShownAfterReopening() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            clickSendAction(findChild(view, "sendConfirmButton"))
            var attempt = send.executeAttempt
            fakeBackend.finishExecute(attempt, "submitted")
            tryVerify(function() { return !send.executePending })
            send.close()
            compare(send.executeAttempt, "")
            send = openReviewedSend()
            compare(findChild(view, "sendExecuteOutcomeText").text, "")
            verify(send.canConfirm)
        }
        function test_feePreviewRefusalsAreExplained() {
            var send = openReviewedSend()
            fakeBackend.sendFeeReviewJson = ""
            fakeBackend.sendReviewError = "review: fee_review_would_revert"
            var refusal = findChild(view, "sendReviewRefusal")
            tryVerify(function() { return refusal.visible })
            verify(refusal.text.indexOf("would fail") >= 0)
            verify(refusal.text.indexOf("fee_review_would_revert") >= 0)
            fakeBackend.sendReviewError = "review: fee_payer_mismatch"
            tryVerify(function() { return refusal.text.indexOf("exactly the tip you chose") >= 0 })
            // Admission failure only for its explicit code; generic reverts stay generic.
            fakeBackend.sendReviewError = "review: fee_review_public_actor_not_admitted"
            tryVerify(function() { return refusal.text.indexOf("has not been admitted") >= 0 })
            verify(refusal.text.indexOf("Nothing was sent") >= 0)
            verify(refusal.text.indexOf("initial-key evidence") >= 0)
            verify(refusal.text.indexOf("recipient") < 0)
            fakeBackend.sendReviewError = "review: fee_review_would_revert"
            tryVerify(function() { return refusal.text.indexOf("would fail") >= 0 })
            verify(refusal.text.indexOf("initial-key") < 0)
            // A low fee cap is not reported as a balance problem.
            // Public Send (main): a fee above the approved maximum is named as
            // such, never as a balance problem.
            fakeBackend.sendReviewError = "review: fee_review_cap_below_reserve"
            tryVerify(function() { return refusal.text.indexOf("above the maximum fee you approved") >= 0 })
            verify(refusal.text.indexOf("balance") < 0)
        }
        function test_indeterminateFeePreviewOffersNoRetry() {
            var send = openReviewedSend()
            fakeBackend.sendFeeReviewJson = ""
            fakeBackend.sendPreparedJson = ""
            fakeBackend.sendReviewError = "review: indeterminate: fee_review_unverified"
            var notice = findChild(view, "sendReviewIndeterminate")
            tryVerify(function() { return notice.visible })
            verify(notice.text.indexOf("Fee check unverified") === 0)
            verify(notice.text.indexOf("cannot be reviewed, confirmed, retried or cancelled") >= 0)
            verify(notice.text.toLowerCase().indexOf("nothing was sent") < 0)
            verify(!findChild(view, "sendReviewRefusal").visible)
            verify(!findChild(view, "sendReviewFeeButton").visible)
            verify(!send.canConfirm)
        }
        // ---- Base58 account addresses (LEZ v0.4.1 AccountId text) ----
        function test_addressCodecMatchesUpstreamVectors() {
            var pairs = [
                ["00".repeat(32), "1".repeat(32)],
                ["01".repeat(32), "4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKi"],
                ["05632aee65b44d0049d2bdef740a5528d4174a379147586752b5a3943a7bf809",
                 "N2k68narJVM21VGmt8V6nM5o9E38ASXxAwvLZzt7XjE"],
                ["6060d0087b51759e8a0c646ad897664728f32dbc1acde8f339e64c81d085890b",
                 "7VDm7YRPvimbZgCzuFqCGf6RwPsTV3XY5W9DzT71oain"],
                ["aa".repeat(32), "CVDFLCAjXhVWiPXH9nTCTpCgVzmDVoiPzNJYuccr1dqB"],
                ["ff".repeat(32), "JEKNVnkbo3jma5nREBBJCDoXFVeKkD56V3xKrvRmWxFG"],
                ["00" + "ab".repeat(31), "13cpvoZKJ28f1CDBboEmfEXMVVMcSQzBhTEMtecGWQ6v"],
                [sendRecipientId, sendRecipientAddress]]
            for (var i = 0; i < pairs.length; ++i) {
                compare(view.base58FromAccountHex(pairs[i][0]), pairs[i][1])
                compare(view.accountIdFromAddress(pairs[i][1]), pairs[i][0])
                compare(view.accountIdFromAddress(pairs[i][0].toUpperCase()), pairs[i][0])
            }
            var rejected = ["", "   ", "d".repeat(63), "d".repeat(65), "g" + "d".repeat(63),
                "1".repeat(31), "1".repeat(33),
                "4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLK",
                "14vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKi",
                "JEKNVnkbo3jma5nREBBJCDoXFVeKkD56V3xKrvRmWxFH",
                "4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLK0",
                "4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKl",
                "Private/4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKi",
                "public/4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKi",
                "Public/", "Public/" + "01".repeat(32),
                "Public/Public/4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKi",
                "Public/4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLK"]
            for (var j = 0; j < rejected.length; ++j)
                compare(view.accountIdFromAddress(rejected[j]), "", rejected[j])
            // Upstream CLI public form.
            compare(view.accountIdFromAddress("Public/4vJ9JU1bJJE96FWSJKvHsmmFADCg4gpZQff4P3bkLKi"),
                    "01".repeat(32))
            compare(view.accountIdFromAddress(" Public/" + sendRecipientAddress + " "), sendRecipientId)
            // Both account kinds display as canonical Base58.
            compare(view.accountAddress(sendRecipientId, "private"), sendRecipientAddress)
            compare(view.accountAddress(sendRecipientId, "public"), sendRecipientAddress)
        }
        function test_sendAcceptsBase58AndHexForTheSameRecipient() {
            var send = findChild(view, "sendDialog")
            send.accountId = "aaaaaaaaaaaaaaaa"
            send.accountKind = "public"
            send.open()
            var field = findChild(view, "sendRecipientField")
            field.text = " " + sendRecipientAddress + " "
            verify(send.recipientValid)
            compare(send.recipientAccountId, sendRecipientId)
            field.text = sendRecipientId.toUpperCase()
            verify(send.recipientValid)
            compare(send.recipientAccountId, sendRecipientId)
            field.text = "4PDm6ZcB8EHZ8hqyWEPSfr4kwd8p6DrSV8mduLTpqB2"   // 31 bytes
            verify(!send.recipientValid)
            field.text = sendRecipientAddress.replace("F", "0")
            verify(!send.recipientValid)
            field.text = "Public/" + sendRecipientAddress
            verify(send.recipientValid)
            compare(send.recipientAccountId, sendRecipientId)
            field.text = "Private/" + sendRecipientAddress
            verify(!send.recipientValid)

            // A request prepared from a Base58 entry is matched by its
            // internal hex recipient and reviewed as canonical Base58.
            field.text = sendRecipientAddress
            findChild(view, "sendAmountField").text = "256"
            send.reviewing = true
            send.preparationRequested = true
            fakeBackend.sendPreparedJson = JSON.stringify({requestId: "42",
                kind: "public_native_transfer",
                accountId: "aaaaaaaaaaaaaaaa", destinationAccountId: sendRecipientId,
                amountLe16Hex: "00010000000000000000000000000000",
                signingSource: "software", status: "pending"})
            tryVerify(function() { return send.preparedTransaction !== null })
            // A different recipient never matches the prepared request.
            field.text = "ee".repeat(32)
            verify(send.preparedTransaction === null)
        }
        function test_receiveShowsAndCopiesCanonicalBase58() {
            fakeBackend.accountId = sendRecipientId
            fakeBackend.accountKind = "public"
            var dialog = findChild(view, "receiveDialog")
            dialog.accountId = sendRecipientId
            dialog.addressKind = "public"
            dialog.open()
            compare(dialog.address, sendRecipientAddress)
            compare(findChild(view, "receiveAddressText").text, sendRecipientAddress)
            var copy = findChild(view, "receiveCopyButton")
            tryVerify(function() { return copy.visible && copy.enabled })
            mouseClick(copy)
            pasteTarget.text = ""
            pasteTarget.paste()
            compare(pasteTarget.text, sendRecipientAddress)
            dialog.close()
        }
        function test_accountManagerShowsBase58ForPublicAndPrivateAccounts() {
            fakeBackend.accountsJson = JSON.stringify([
                {accountId: sendRecipientId, accountKind: "public"},
                {accountId: "ee".repeat(32), accountKind: "private"}])
            compare(view.accountAddress(view.accounts[0].accountId, view.accounts[0].accountKind),
                    sendRecipientAddress)
            // Canonical Base58 of 0xee * 32.
            compare(view.accountAddress(view.accounts[1].accountId, view.accounts[1].accountKind),
                    "H5hM4fqRjygvCYXnp6dgFLgZ6o4uJ8Q9z7dAsTfapHmF")
        }
        function test_receiveShowsAndCopiesPrivateIdAsBase58() {
            var dialog = findChild(view, "receiveDialog")
            dialog.accountId = "ee".repeat(32)
            dialog.addressKind = "private"
            dialog.open()
            compare(dialog.address, "H5hM4fqRjygvCYXnp6dgFLgZ6o4uJ8Q9z7dAsTfapHmF")
            compare(findChild(view, "receiveAddressText").text, dialog.address)
            var copy = findChild(view, "receiveCopyButton")
            tryVerify(function() { return copy.visible && copy.enabled })
            mouseClick(copy)
            pasteTarget.text = ""
            pasteTarget.paste()
            compare(pasteTarget.text, "H5hM4fqRjygvCYXnp6dgFLgZ6o4uJ8Q9z7dAsTfapHmF")
            dialog.close()
        }
        // ---- Receive: initial public key ----
        // Upstream vector (account.rs): Schnorr commitment [7; 32] derives
        // N2k68narJVM21VGmt8V6nM5o9E38ASXxAwvLZzt7XjE.
        readonly property string sevensId: "05632aee65b44d0049d2bdef740a5528d4174a379147586752b5a3943a7bf809"
        readonly property string sevensKey: "00" + "07".repeat(32)
        readonly property string zerosId: "e666cd3bcd05908ab5672ea9bfb3a9d9a8c6d9ddcee1df08911e85f97741a25d"
        function openReceive(id, kind) {
            fakeBackend.accountId = id
            fakeBackend.accountKind = kind
            var dialog = findChild(view, "receiveDialog")
            dialog.accountId = id
            dialog.addressKind = kind
            dialog.open()
            tryVerify(function() { return dialog.opened })
            return dialog
        }
        function readClipboard() {
            pasteTarget.text = ""
            pasteTarget.paste()
            return pasteTarget.text
        }
        function test_upstreamHelpPublicReceiveCopiesOnlyExplicitPublicLink() {
            var dialog = openReceive(sevensId, "public")
            fakeBackend.receiveInitialKeyJson = JSON.stringify(
                {accountId: sevensId, state: "ready", initialKey: sevensKey})
            var button = findChild(view, "receivePublicProposalHelp")
            var popup = findChild(view, "upstreamHelpPopup")
            verify(button.visible && button.enabled)
            verify(!findChild(view, "receivePrivateProposalHelp").visible)
            view.copyToClipboard("clipboard-before-help")
            waitForRendering(dialog.contentItem)
            mouseClick(button)
            tryCompare(popup, "opened", true)
            compare(popup.topic, "publicReceive")
            compare(readClipboard(), "clipboard-before-help")
            var links = findChild(popup.contentItem, "upstreamLinkRepeater")
            verify(links !== null)
            tryVerify(function() { return links.itemAt(0) !== null })
            var copy = links.itemAt(0)
            verify(copy.visible)
            waitForRendering(popup.contentItem)
            mouseClick(copy)
            compare(readClipboard(), "https://github.com/logos-blockchain/logos-execution-zone/pull/1208")
            compare(copy.text, "Link copied")
            compare(links.count, 5)
            mouseClick(links.itemAt(3))
            compare(readClipboard(), "https://github.com/logos-blockchain/logos-execution-zone/pull/1199")
            mouseClick(links.itemAt(4))
            compare(readClipboard(), "https://github.com/logos-blockchain/logos-execution-zone-module/pull/86")
            mouseClick(findChild(popup.contentItem, "upstreamHelpClose"))
            tryCompare(popup, "opened", false)
            verify(dialog.opened)
            compare(dialog.initialKey, sevensKey)
        }

        function test_upstreamHelpPrivateReceiveAndPublicHistoryStayContextual() {
            var dialog = openReceive(zerosId, "private")
            var popup = findChild(view, "upstreamHelpPopup")
            var button = findChild(view, "receivePrivateProposalHelp")
            verify(button.visible && button.enabled)
            verify(!findChild(view, "receivePublicProposalHelp").visible)
            waitForRendering(dialog.contentItem)
            mouseClick(button)
            tryCompare(popup, "opened", true)
            compare(popup.topic, "privateReceive")
            var links = findChild(popup.contentItem, "upstreamLinkRepeater")
            verify(links !== null)
            tryVerify(function() { return links.itemAt(0) !== null })
            var copy = links.itemAt(0)
            waitForRendering(popup.contentItem)
            mouseClick(copy)
            compare(readClipboard(), "https://github.com/logos-blockchain/logos-execution-zone/pull/1259")
            popup.close()
            tryCompare(popup, "opened", false)
            dialog.close()
            tryCompare(dialog, "opened", false)
            fakeBackend.remoteActivityJson = JSON.stringify({discoverySdkAvailable: false, transactions: []})
            verify(findChild(view, "activityHistoryProposalHelp").visible)
            fakeBackend.remoteActivityJson = JSON.stringify({discoverySdkAvailable: true, transactions: []})
            verify(!findChild(view, "activityHistoryProposalHelp").visible)
        }

        function test_upstreamHelpLinksAreFixedPublicReferences() {
            var topics = view.upstreamHelpTopics
            compare(Object.keys(topics).length, 8)
            for (var key in topics) {
                verify(topics[key].title.length > 0 && topics[key].description.length > 0)
                for (var i=0;i<topics[key].links.length;++i)
                    verify(/^https:\/\/github\.com\/logos-blockchain\/logos-execution-zone(-module)?\/(pull|issues)\/[0-9]+$/.test(topics[key].links[i].url))
            }
        }

        function test_receiveShowsAndCopiesTheVerifiedInitialKey() {
            var dialog = openReceive(sevensId, "public")
            compare(fakeBackend.initialKeyRequests, [sevensId])
            var copyKey = findChild(view, "receiveInitialKeyCopyButton")
            verify(copyKey.visible)
            compare(copyKey.text, "Copy initial public key")
            verify(!copyKey.enabled)
            verify(findChild(view, "receiveInitialKeyStatus").text.indexOf("Loading") === 0)

            fakeBackend.receiveInitialKeyJson = JSON.stringify(
                {accountId: sevensId, state: "ready", initialKey: sevensKey})
            compare(dialog.initialKey, sevensKey)
            compare(findChild(view, "receiveInitialKeyText").text, sevensKey)
            verify(!findChild(view, "receiveInitialKeyStatus").visible)
            verify(findChild(view, "receiveInitialKeyExplanation").visible)
            tryVerify(function() { return copyKey.enabled })
            // The key's appearance re-lays out the dialog; click after it settles.
            waitForRendering(dialog.contentItem)
            mouseClick(copyKey)
            compare(readClipboard(), sevensKey)
            // The address Copy is separate and still copies the Base58 address.
            waitForRendering(dialog.contentItem)
            mouseClick(findChild(view, "receiveCopyButton"))
            compare(readClipboard(), "N2k68narJVM21VGmt8V6nM5o9E38ASXxAwvLZzt7XjE")
        }
        function test_receiveNeverShowsAKeyForAnotherAccount() {
            var dialog = openReceive(sevensId, "public")
            // An answer naming another account is ignored.
            fakeBackend.receiveInitialKeyJson = JSON.stringify(
                {accountId: zerosId, state: "ready", initialKey: "0".repeat(66)})
            compare(dialog.initialKey, "")
            verify(!findChild(view, "receiveInitialKeyText").visible)
            verify(!findChild(view, "receiveInitialKeyCopyButton").enabled)
            // A key for this account is dropped once another account is selected.
            fakeBackend.receiveInitialKeyJson = JSON.stringify(
                {accountId: sevensId, state: "ready", initialKey: sevensKey})
            compare(dialog.initialKey, sevensKey)
            fakeBackend.accountId = zerosId
            compare(dialog.initialKey, "")
            verify(!findChild(view, "receiveInitialKeyCopyButton").enabled)
            fakeBackend.accountId = sevensId
            fakeBackend.accountKind = "private"
            compare(dialog.initialKey, "")
        }
        function test_receiveUnavailableOrMalformedKeyIsNotShown() {
            var dialog = openReceive(sevensId, "public")
            var bad = [
                {accountId: sevensId, state: "unavailable", code: "initial_key_unavailable"},
                {accountId: sevensId, state: "ready", initialKey: sevensKey.substring(2)},
                {accountId: sevensId, state: "ready", initialKey: "00" + "AB".repeat(32)},
                {accountId: sevensId, state: "ready"},
                {accountId: sevensId, state: "loading", initialKey: sevensKey}]
            for (var i = 0; i < bad.length; ++i) {
                fakeBackend.receiveInitialKeyJson = JSON.stringify(bad[i])
                compare(dialog.initialKey, "", JSON.stringify(bad[i]))
                verify(!findChild(view, "receiveInitialKeyCopyButton").enabled)
                verify(findChild(view, "receiveInitialKeyStatus").visible)
            }
            fakeBackend.receiveInitialKeyJson = JSON.stringify(bad[0])
            verify(findChild(view, "receiveInitialKeyStatus").text.indexOf("unavailable") > 0)
            fakeBackend.receiveInitialKeyJson = "not json"
            compare(dialog.initialKey, "")
        }
        function test_receiveKeyTimeoutCanRetryWithoutChangingAccount() {
            var dialog = openReceive(sevensId, "public")
            var retry = findChild(view, "receiveInitialKeyRetryButton")
            var copy = findChild(view, "receiveInitialKeyCopyButton")
            verify(!retry.visible)
            // Model the UI deadline without making the suite wait 35 seconds.
            dialog.keyWaitExpired = true
            tryVerify(function() { return retry.visible && retry.enabled })
            verify(!copy.enabled)
            retry.clicked()
            compare(fakeBackend.initialKeyRequests, [sevensId, sevensId])
            verify(!retry.visible)
            fakeBackend.receiveInitialKeyJson = JSON.stringify(
                {accountId: sevensId, state: "ready", initialKey: sevensKey})
            verify(copy.enabled)
            dialog.close()
        }

        function test_receivePrivateAccountHasNoInitialKey() {
            var dialog = openReceive(zerosId, "private")
            compare(fakeBackend.initialKeyRequests, [])
            // Even a matching answer is not shown for a private account.
            fakeBackend.receiveInitialKeyJson = JSON.stringify(
                {accountId: zerosId, state: "ready", initialKey: "0".repeat(66)})
            compare(dialog.initialKey, "")
            verify(!findChild(view, "receiveInitialKeySection").visible)
            verify(!findChild(view, "receiveInitialKeyCopyButton").visible)
        }
        // Release pass: private receive keys follow the foreign private route.
        function test_receivePrivateKeysAreClosedWithTheForeignRoute() {
            var dialog = openReceive(zerosId, "private")
            compare(fakeBackend.privateKeysRequests, [])
            fakeBackend.receivePrivateKeysJson = JSON.stringify(
                {accountId: zerosId, state: "ready", shareText: "1f".repeat(32) + "\n" + "a5".repeat(1184) + "\n"})
            compare(dialog.privateKeysText, "")
            verify(findChild(view, "receivePrivateKeysSection").visible)
            compare(findChild(view, "receivePrivateInboxNotice").text,
                    "Private payments Inbox is currently unavailable. Pending payments cannot be spent until you claim them.")
            compare(findChild(view, "receivePrivateKeysExplanation").text,
                    "Wait until Inbox is available before sharing your receive keys. Incoming private payments must be claimed before they can be spent.")
            verify(!findChild(view, "receivePrivateKeysCopyButton").visible)
            dialog.close()
        }
        function test_receiveUpdatesWhenInboxCapabilityArrivesAfterOpening() {
            var saved = fakeBackend.releaseRoutesJson
            var dialog = openReceive(zerosId, "private")
            compare(fakeBackend.privateKeysRequests, [])
            var routes = JSON.parse(saved)
            routes.foreignPrivateTransfer = true
            fakeBackend.releaseRoutesJson = JSON.stringify(routes)
            tryCompare(fakeBackend, "privateKeysRequests", [zerosId])
            verify(findChild(view, "receivePrivateKeysCopyButton").visible)
            compare(findChild(view, "receivePrivateInboxNotice").text,
                    "Claim incoming private payments from Inbox before spending them.")
            verify(findChild(view, "receivePrivateKeysExplanation").text.indexOf("Copy and share both public receive keys together.") === 0)
            dialog.close()
            fakeBackend.releaseRoutesJson = saved
        }
        function test_receivePrivateKeysCopyOnlyVerifiedKeysWhenReleased() {
            var saved = fakeBackend.releaseRoutesJson
            var routes = JSON.parse(saved)
            routes.foreignPrivateTransfer = true
            fakeBackend.releaseRoutesJson = JSON.stringify(routes)
            var dialog = openReceive(zerosId, "private")
            compare(fakeBackend.privateKeysRequests, [zerosId])
            var copy = findChild(view, "receivePrivateKeysCopyButton")
            verify(copy.visible)
            verify(!copy.enabled)
            verify(!findChild(view, "receiveCopyButton").visible)
            // Malformed or another account's keys are never shown.
            fakeBackend.receivePrivateKeysJson = JSON.stringify(
                {accountId: zerosId, state: "ready", shareText: "1f".repeat(32) + "\n" + "a5".repeat(10) + "\n"})
            compare(dialog.privateKeysText, "")
            fakeBackend.receivePrivateKeysJson = JSON.stringify(
                {accountId: sevensId, state: "ready", shareText: "1f".repeat(32) + "\n" + "a5".repeat(1184) + "\n"})
            compare(dialog.privateKeysText, "")
            var keys = "1f".repeat(32) + "\n" + "a5".repeat(1184) + "\n"
            fakeBackend.receivePrivateKeysJson = JSON.stringify(
                {accountId: zerosId, state: "ready", shareText: keys})
            compare(dialog.privateKeysText, keys)
            tryVerify(function() { return copy.enabled })
            mouseClick(copy)
            compare(readClipboard().trim(), keys.trim())
            view.privacyMode = true
            compare(dialog.privateKeysText, "")
            verify(!copy.enabled)
            view.privacyMode = false
            dialog.close()
            fakeBackend.releaseRoutesJson = saved
        }
        function test_receiveInitialKeyIsHiddenInPrivacyMode() {
            var dialog = openReceive(sevensId, "public")
            fakeBackend.receiveInitialKeyJson = JSON.stringify(
                {accountId: sevensId, state: "ready", initialKey: sevensKey})
            view.privacyMode = true
            compare(findChild(view, "receiveInitialKeyText").text, "Hidden in Privacy Mode")
            verify(!findChild(view, "receiveInitialKeyCopyButton").enabled)
            view.privacyMode = false
        }
        function test_receiveRequestsAFreshKeyOnEveryOpening() {
            var dialog = openReceive(sevensId, "public")
            dialog.close()
            openReceive(sevensId, "public")
            compare(fakeBackend.initialKeyRequests, [sevensId, sevensId])
        }
        // ---- Public account readiness ----
        function readinessJson(accounts, storage) {
            return JSON.stringify({storagePath: storage || "/test/storage.json",
                                   zoneId: "ab".repeat(32), accounts: accounts})
        }
        function selectAccount(id, kind) {
            fakeBackend.accountsJson = JSON.stringify([
                {accountId: sevensId, accountKind: "public"},
                {accountId: zerosId, accountKind: "public"},
                {accountId: "bb".repeat(32), accountKind: "private"}])
            fakeBackend.accountId = id
            fakeBackend.accountKind = kind
        }
        function test_readinessShowsReadyForTheSelectedAccount() {
            selectAccount(sevensId, "public")
            var label = findChild(view, "accountReadinessLabel")
            var note = findChild(view, "accountReadinessNote")
            verify(!label.visible)
            var accounts = {}
            accounts[sevensId] = {state: "checking"}
            fakeBackend.accountReadinessJson = readinessJson(accounts)
            compare(label.text, "Checking account…")
            verify(label.visible)
            accounts[sevensId] = {state: "ready"}
            fakeBackend.accountReadinessJson = readinessJson(accounts)
            verify(!label.visible)
            verify(!note.visible)
        }
        function test_readinessUnableToVerifyExplainsTheLimit() {
            selectAccount(sevensId, "public")
            var accounts = {}
            accounts[sevensId] = {state: "unable_to_verify", code: "existence_ambiguous"}
            fakeBackend.accountReadinessJson = readinessJson(accounts)
            compare(findChild(view, "accountReadinessLabel").text, "Account not verified")
            var note = findChild(view, "accountReadinessNote")
            verify(note.visible)
            verify(note.text.indexOf("not received funds") > 0)
        }
        function test_readinessNeverShowsAnotherAccountOrWallet() {
            selectAccount(sevensId, "public")
            var label = findChild(view, "accountReadinessLabel")
            var accounts = {}
            accounts[zerosId] = {state: "ready"}
            fakeBackend.accountReadinessJson = readinessJson(accounts)
            verify(!label.visible)          // only another account's answer
            fakeBackend.accountId = zerosId // switching shows that account's own
            verify(!label.visible)
            // An answer for another wallet is ignored.
            fakeBackend.accountReadinessJson = readinessJson(accounts, "/test/other/storage.json")
            verify(!label.visible)
            // States outside the evidence are never shown.
            accounts[zerosId] = {state: "awaiting_first_credit"}
            fakeBackend.accountReadinessJson = readinessJson(accounts)
            verify(!label.visible)
            fakeBackend.accountReadinessJson = "not json"
            verify(!label.visible)
        }
        function test_readinessIsNotShownForPrivateAccounts() {
            selectAccount("bb".repeat(32), "private")
            var accounts = {}
            accounts["bb".repeat(32)] = {state: "ready"}
            fakeBackend.accountReadinessJson = readinessJson(accounts)
            verify(!findChild(view, "accountReadinessLabel").visible)
            verify(!findChild(view, "accountReadinessNote").visible)
            compare(view.readinessFor("bb".repeat(32), "private"), null)
        }
        function test_accountManagerShowsReadinessBesidePublicAccounts() {
            selectAccount(sevensId, "public")
            var accounts = {}
            accounts[sevensId] = {state: "ready"}
            accounts[zerosId] = {state: "unable_to_verify", code: "lez_unreachable"}
            accounts["bb".repeat(32)] = {state: "ready"}
            fakeBackend.accountReadinessJson = readinessJson(accounts)
            var manager = findChild(view, "accountManager")
            manager.open()
            var list = findChild(view, "managedAccountList")
            tryVerify(function() { return list.count === 3 })
            var texts = []
            for (var i = 0; i < 3; ++i) {
                tryVerify(function() { return list.itemAtIndex(i) !== null })
                var item = findChild(list.itemAtIndex(i), "managedAccountReadiness")
                texts.push(item.visible ? item.text : "")
            }
            compare(texts, ["Ready", "Unable to verify", ""])
            manager.close()
        }
        function test_receiveGuidanceFollowsVerifiedReadiness() {
            selectAccount(sevensId, "public")
            var dialog = openReceive(sevensId, "public")
            var guidance = findChild(view, "receiveAdmissionGuidance")
            verify(guidance.visible)
            verify(guidance.text.indexOf("not confirmed") > 0) // no readiness yet
            var accounts = {}
            accounts[sevensId] = {state: "checking"}
            fakeBackend.accountReadinessJson = readinessJson(accounts)
            verify(guidance.text.indexOf("Checking") === 0)
            accounts[sevensId] = {state: "ready"}
            fakeBackend.accountReadinessJson = readinessJson(accounts)
            verify(guidance.text.indexOf("Base58 address is enough") > 0)
            verify(guidance.text.indexOf("does not guarantee") > 0)
            var advanced = findChild(view, "receiveAdvancedToggle")
            var keySection = findChild(view, "receiveInitialKeySection")
            verify(advanced.visible)
            fakeBackend.receiveInitialKeyJson = JSON.stringify(
                {accountId: sevensId, state: "ready", initialKey: sevensKey})
            verify(!keySection.visible)
            verify(!findChild(view, "receiveInitialKeyCopyButton").enabled)
            verify(findChild(view, "receiveAddressText").visible)
            mouseClick(advanced)
            tryCompare(keySection, "visible", true)
            verify(findChild(view, "receiveInitialKeyCopyButton").enabled)
            compare(findChild(view, "receiveInitialKeyText").text, sevensKey)
            mouseClick(advanced)
            tryCompare(keySection, "visible", false)
            accounts[sevensId] = {state: "unable_to_verify", code: "existence_ambiguous"}
            fakeBackend.accountReadinessJson = readinessJson(accounts)
            verify(guidance.text.indexOf("may need the initial public key") > 0)
            verify(findChild(view, "receiveInitialKeyExplanation").text
                   .indexOf("supports initial-key evidence") > 0)
            // Both copy actions remain.
            verify(findChild(view, "receiveCopyButton").visible)
            verify(findChild(view, "receiveInitialKeyCopyButton").visible)
            // Another account's or wallet's readiness is never used.
            var other = {}
            other[zerosId] = {state: "ready"}
            fakeBackend.accountReadinessJson = readinessJson(other)
            verify(guidance.text.indexOf("not confirmed") > 0)
            verify(keySection.visible)
            fakeBackend.accountReadinessJson = readinessJson(accounts, "/test/other/storage.json")
            verify(guidance.text.indexOf("not confirmed") > 0)
            dialog.close()
            // Private accounts are unchanged: no guidance.
            selectAccount("bb".repeat(32), "private")
            var priv = {}
            priv["bb".repeat(32)] = {state: "ready"}
            fakeBackend.accountReadinessJson = readinessJson(priv)
            openReceive("bb".repeat(32), "private")
            verify(!guidance.visible)
        }
        function test_sendRecipientGuidanceIsCorrelatedAndNeverAGate() {
            var send = findChild(view, "sendDialog")
            send.accountId = "aaaaaaaaaaaaaaaa"
            send.accountKind = "public"
            send.open()
            var field = findChild(view, "sendRecipientField")
            var guidance = findChild(view, "sendRecipientGuidance")
            field.text = "Public/N2k68narJVM21VGmt8V6nM5o9E38ASXxAwvLZzt7XjE"
            compare(fakeBackend.recipientRequests, [sevensId])   // normalized
            verify(!guidance.visible)
            function answer(fields) {
                var v = {recipient: sevensId, storagePath: "/test/storage.json",
                         zoneId: "", owned: false, state: "checking"}
                for (var k in fields) v[k] = fields[k]
                fakeBackend.recipientReadinessJson = JSON.stringify(v)
            }
            answer({})
            verify(guidance.text.indexOf("Checking") === 0)
            answer({state: "ready", zoneId: "ab".repeat(32)})
            compare(guidance.text, "")
            verify(!guidance.visible)
            answer({state: "unable_to_verify", owned: true})
            verify(guidance.text.indexOf("account in this wallet") > 0)
            // Official Core: external first credits unavailable.
            fakeBackend.walletExternalFirstCreditAvailable = false
            answer({state: "unable_to_verify", owned: false})
            verify(guidance.text.indexOf("could not be verified") >= 0)
            verify(guidance.text.indexOf("newer supported LEZ Core") >= 0)
            verify(guidance.text.indexOf("initial public key") < 0)
            verify(guidance.text.indexOf("does not exist") < 0)
            verify(send.recipientValid)

            // Future supported Core: preserve explicit first-credit guidance.
            fakeBackend.walletExternalFirstCreditAvailable = true
            verify(guidance.text.indexOf("could not confirm") > 0)
            verify(guidance.text.indexOf("initial public key") > 0)
            verify(guidance.text.indexOf("does not exist") < 0)
            verify(send.recipientValid)

            fakeBackend.walletExternalFirstCreditAvailable = false
            // Guidance never changes whether review can start.
            verify(send.recipientValid)
            // Another recipient's or wallet's answer is never shown.
            answer({state: "ready", recipient: zerosId})
            verify(!guidance.visible)
            answer({state: "ready", storagePath: "/test/other/storage.json"})
            verify(!guidance.visible)
            answer({state: "awaiting_first_credit"})
            verify(!guidance.visible)
            field.text = ""
            verify(!guidance.visible)
        }

        function test_addTokenShowsCompactHoldingAndAdvancedExactDetailsWithoutSend() {
            tryVerify(function(){return view.accountControlsEnabled && view.liveAccountKind==="public"})
            var dialog=findChild(view,"tokenDiscoveryDialog")
            var add=findChild(findChild(view,"assetsPanel"),"inspectTokenButton")
            revealInWallet(add);mouseClick(add)
            try {
                tryCompare(dialog,"opened",true)
                var token={state:"ready",accountId:view.liveAccountId.toLowerCase(),accountKind:"public",
                    definitionId:"044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8",programId:"d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9",zoneId:"52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb",name:"Token A",
                    symbol:"TKNA",decimals:18,totalSupplyRaw:"10000000000000000000000",
                    holdingStatus:"initialized",balanceRaw:"9999999999999999999999",mintable:true,
                    programVerified:true,programEvidence:"published_mutable_artifact",tokenReviewAvailable:true,
                    holdingSource:"public_state",previewSupported:false,executionSupported:false}
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryCompare(findChild(dialog,"discoveredTokenName"),"text","TKNA")
                tryCompare(findChild(dialog,"discoveredTokenFullName"),"text","Token A")
                verify(!findChild(dialog,"discoverTokenButton").visible && !findChild(dialog,"tokenDefinitionInput").visible)
                tryCompare(findChild(dialog,"tokenHoldingStatus"),"text","Balance · 9,999.999999999999999999 TKNA")
                verify(findChild(dialog,"tokenProgramTrustStatus").visible)
                verify(findChild(dialog,"tokenProgramTrustStatus").text.indexOf("Mutable · Not registered by deployer")>=0)
                var advanced=findChild(dialog,"tokenDetailsAdvanced")
                var toggle=findChild(dialog,"tokenDetailsAdvancedButton")
                verify(!advanced.visible)
                verify(findChild(dialog,"tokenPreflightToggle") === null)
                verify(!findChild(dialog,"tokenTransferRecipient").visible)
                verify(!findChild(dialog,"tokenPreflightButton").visible)
                verify(findChild(dialog,"trackDiscoveredTokenButton").enabled)
                var scroll=findChild(dialog,"tokenDialogScroll")
                tryVerify(function(){return scroll.contentHeight<=scroll.height+1})
                toggle.clicked()
                tryCompare(advanced,"visible",true)
                verify(advanced.text.indexOf("9,999.999999999999999999 TKNA (9999999999999999999999 raw units)")>=0)
                verify(advanced.text.indexOf(token.definitionId)>=0)
                verify(advanced.text.indexOf(token.totalSupplyRaw)>=0)
                verify(advanced.text.indexOf("Mint authority present")>=0)
                token.balanceRaw="1"
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryCompare(findChild(dialog,"tokenHoldingStatus"),"text","Balance · 0.000000000000000001 TKNA")
                verify(advanced.text.indexOf("0.000000000000000001 TKNA (1 raw units)")>=0)
                toggle.clicked()
                tryCompare(advanced,"visible",false)
                token.holdingStatus="conflicting_token";delete token.balanceRaw
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryCompare(findChild(dialog,"tokenHoldingStatus"),"text","Account already holds another token")
                verify(!findChild(dialog,"trackDiscoveredTokenButton").visible)
                token.holdingStatus="not_initialized";delete token.balanceRaw
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryCompare(findChild(dialog,"tokenHoldingStatus"),"text","Token holding not initialized")
                verify(findChild(dialog,"initializeTokenButton").enabled)
            } finally {dialog.close();tryCompare(dialog,"opened",false)}
        }

        function test_fungibleHumanAmountConversionAndDirectDispatch() {
            var max="340282366920938463463374607431768211455"
            compare(view.fungibleInputToRaw("1","TKNA"),"1000000000000000000")
            compare(view.fungibleInputToRaw("0.001","TKNA"),"1000000000000000")
            compare(view.fungibleInputToRaw(".000000000000000001","TKNB"),"1")
            compare(view.fungibleInputToRaw("340282366920938463463.374607431768211455","TKNA"),max)
            compare(view.fungibleRawToInput(max,"TKNA"),"340282366920938463463.374607431768211455")
            compare(view.fungibleAmountDisplay("1000000000000000","TKNA"),"0.001 TKNA")
            compare(view.fungibleAmountDisplay("1",""),"1 raw units (precision unavailable)")
            for(var value of ["0","0.0","0.0000000000000000001","1.0000000000000000000","1e3","-1","1,000",
                "340282366920938463463.374607431768211456","340282366920938463464",".","abc"])
                compare(view.fungibleInputToRaw(value,"TKNA"),"")
            compare(view.fungibleInputToRaw(max,""),max)
            compare(view.fungibleInputToRaw("340282366920938463463374607431768211456",""),"")
            compare(view.fungibleInputToRaw("1.1",""),"")
            var previousAccount=fakeBackend.accountId
            var owner="11".repeat(32),definition="044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8"
            var zone="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb",program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
            var dialog=findChild(view,"tokenDiscoveryDialog")
            fakeBackend.accountId=owner
            try{
                tryVerify(function(){return view.accountControlsEnabled && view.liveAccountId===owner})
                view.openTokenAsset(definition,true);tryCompare(dialog,"opened",true)
                var token={state:"ready",accountId:owner,accountKind:"public",zoneId:zone,definitionId:definition,programId:program,
                    name:"Token A",symbol:"TKNA",decimals:18,holdingStatus:"initialized",balanceRaw:max,programVerified:true,
                    programEvidence:"published_mutable_artifact",tokenReviewAvailable:true}
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryCompare(dialog,"transferSymbol","TKNA")
                var amount=findChild(dialog,"tokenTransferAmount"),recipient=findChild(dialog,"tokenTransferRecipient")
                recipient.text=view.base58FromAccountHex("22".repeat(32))
                amount.text="0.001"
                var preflight=findChild(dialog,"tokenPreflightButton")
                tryCompare(preflight,"enabled",true);preflight.clicked()
                compare(fakeBackend.tokenPreflightAmount,"1000000000000000")
                amount.text="1.0000000000000000001"
                tryCompare(preflight,"enabled",false)
                amount.text="0";tryCompare(preflight,"enabled",false)
                amount.text="1";tryCompare(preflight,"enabled",true)
                preflight.clicked();compare(fakeBackend.tokenPreflightAmount,"1000000000000000000")
                // Mismatched metadata never selects human units.
                token.symbol="TKNB";fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryCompare(dialog,"transferSymbol","")
                verify(amount.placeholderText.indexOf("raw integer units")>=0)
            }finally{dialog.close();tryCompare(dialog,"opened",false);fakeBackend.accountId=previousAccount}
        }

        function verifyRiskReviewAccent(ack, confirm, accepted) {
            compare(ack.riskAccepted,accepted)
            compare(ack.text.slice(0,2),accepted?"✓ ":"□ ")
            compare(confirm.enabled,accepted)
            if(accepted) {
                compare(ack.visualRole,"secondary")
                verify(ack.background.color!==Qt.color("#52D2F1"))
                verifyTokenReviewAccent(confirm,true)
            } else {
                verifyTokenReviewAccent(ack,true)
                compare(confirm.visualRole,"secondary")
                compare(confirm.background.color,Qt.color("#172C43"))
            }
        }

        function verifyTokenReviewAccent(button, isEnabled) {
            compare(button.visualRole,"primary")
            compare(button.enabled,isEnabled)
            compare(button.background.color,Qt.color(!isEnabled?"#172C43":
                button.down?"#2AA6C9":button.hoverActive?"#83E4FA":"#52D2F1"))
        }

        function test_associatedTokenHoldingSelectionAndDiscovery() {
            var previousAccount=fakeBackend.accountId
            var owner="11".repeat(32),associated="22".repeat(32),recipient="33".repeat(32),recipientHolding="44".repeat(32)
            var zone="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"
            var definition="044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8",program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
            var dialog=findChild(view,"tokenDiscoveryDialog")
            fakeBackend.accountId=owner
            try {
                tryVerify(function(){return view.accountControlsEnabled && view.liveAccountId===owner})
                view.openTokenAsset(definition,false)
                tryCompare(dialog,"opened",true)
                var token={state:"ready",accountId:owner,accountKind:"public",zoneId:zone,definitionId:definition,programId:program,
                    name:"Token A",symbol:"TKNA",decimals:18,holdingStatus:"conflicting_token",holdingSource:"public_state",programVerified:true,
                    programEvidence:"published_mutable_artifact",tokenReviewAvailable:true,associatedTokenReviewAvailable:true,
                    publicHoldings:[{holdingKind:"direct",ownerAccountId:owner,holdingAccountId:owner,holdingStatus:"conflicting_token"},
                        {holdingKind:"associated",ownerAccountId:owner,holdingAccountId:associated,holdingStatus:"not_initialized"}]}
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                var create=findChild(dialog,"createAssociatedHoldingButton")
                tryVerify(function(){return create.visible&&create.enabled})
                compare(create.text,"Review holding initialization")
                verify(findChild(dialog,"publicTokenInitializationDescription").visible)
                verify(!findChild(dialog,"privateTokenSetupChoices").visible)
                verify(!findChild(dialog,"privateTokenPermanentBinding").visible)
                verify(!findChild(dialog,"trackDiscoveredTokenButton").visible)
                verify(!findChild(dialog,"initializeTokenButton").visible)
                create.clicked()
                compare(fakeBackend.associatedPrepareArguments,["initialize","associated","","",""])
                // A mere queued/submitted operation does not make a holding trackable.
                verify(!findChild(dialog,"trackDiscoveredTokenButton").visible)
                token.publicHoldings[1].holdingStatus="initialized";token.publicHoldings[1].balanceRaw="1000000000000000000"
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryCompare(findChild(dialog,"tokenHoldingStatus"),"text","Associated · 1 TKNA")
                verify(findChild(dialog,"trackDiscoveredTokenButton").enabled)
                dialog.close();tryCompare(dialog,"opened",false)
                // Both holdings are explicit, no aggregate and no preselected source.
                token.holdingStatus="initialized";token.balanceRaw="2000000000000000000"
                token.publicHoldings[0].holdingStatus="initialized";token.publicHoldings[0].balanceRaw=token.balanceRaw
                view.openTokenAsset(definition,true);tryCompare(dialog,"opened",true)
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryCompare(findChild(dialog,"tokenHoldingStatus"),"text","Associated · 1 TKNA\nDirect · 2 TKNA")
                compare(dialog.selectedSource,"")
                verify(!findChild(dialog,"tokenTransferRecipient").visible)
                findChild(dialog,"tokenSourceHoldingChoices").itemAt(0).clicked()
                tryCompare(dialog,"selectedSource","associated")
                verify(!findChild(dialog,"foreignPrivateTokenDestinationButton").visible)
                var address=findChild(dialog,"tokenTransferRecipient")
                address.text=view.base58FromAccountHex(recipient)
                tryVerify(function(){return fakeBackend.associatedResolveArguments[0]===address.text})
                compare(fakeBackend.associatedResolveArguments,[address.text,"auto"])
                findChild(dialog,"tokenTransferAmount").text="1"
                var prepare=findChild(dialog,"prepareAssociatedTokenTransferButton")
                verify(!prepare.enabled)
                verifyTokenReviewAccent(prepare,false)
                var response={state:"ready",accountId:owner,zoneId:zone,definitionId:definition,programId:program,
                    destinationInput:recipient,ownerDerivedRequiresConfirmation:true,holdings:[{ownerAccountId:recipient,holdingKind:"associated",holdingAccountId:recipientHolding,holdingStatus:"initialized",balanceRaw:"0"}]}
                fakeBackend.associatedTokenRecipientJson=JSON.stringify(response)
                tryCompare(prepare,"enabled",false)
                findChild(dialog,"tokenDestinationHoldingChoices").itemAt(0).clicked()
                tryCompare(prepare,"enabled",true)
                verifyTokenReviewAccent(prepare,true)
                verify(findChild(dialog,"associatedTokenRecipientStatus").text.indexOf(view.base58FromAccountHex(recipientHolding))>=0)
                prepare.clicked()
                compare(fakeBackend.associatedPrepareArguments,["transfer","associated","associated",recipient,"1000000000000000000"])
                // Stale destination is never reusable, even if another holding is initialized.
                address.text=view.base58FromAccountHex(recipientHolding)
                tryCompare(prepare,"enabled",false)
                response.destinationInput=recipientHolding
                response.holdings=[{ownerAccountId:"",holdingKind:"holding",holdingAccountId:recipientHolding,holdingStatus:"initialized",balanceRaw:"0"}]
                fakeBackend.associatedTokenRecipientJson=JSON.stringify(response)
                tryCompare(prepare,"enabled",true)
                prepare.clicked()
                compare(fakeBackend.associatedPrepareArguments,["transfer","associated","holding",recipientHolding,"1000000000000000000"])
                // Explicit choice only if two candidates.
                response.holdings.push({ownerAccountId:recipientHolding,holdingKind:"associated",holdingAccountId:recipient,holdingStatus:"initialized",balanceRaw:"0"})
                fakeBackend.associatedTokenRecipientJson=JSON.stringify(response)
                tryCompare(prepare,"enabled",false)
                findChild(dialog,"tokenDestinationHoldingChoices").itemAt(0).clicked()
                tryCompare(prepare,"enabled",true)
                findChild(dialog,"tokenSourceHoldingChoices").itemAt(1).clicked()
                compare(dialog.destinationHoldingChoice,"")
                verify(!prepare.enabled)
                verify(!findChild(dialog,"tokenPreflightButton").visible)
                dialog.close();tryCompare(dialog,"opened",false)
                view.openTokenAsset(definition,false,true);tryCompare(dialog,"opened",true)
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                var copy=findChild(dialog,"copyAssociatedTokenAddress"), directCopy=findChild(dialog,"copyDirectTokenAddress")
                verify(!copy.visible && !directCopy.visible)
                findChild(dialog,"receiveAssociatedChoice").clicked()
                tryVerify(function(){return copy.visible&&copy.enabled && !directCopy.visible})
                verify(findChild(dialog,"associatedReceiveAddress").text.indexOf(view.base58FromAccountHex(associated))>=0)
                findChild(dialog,"receiveDirectChoice").clicked()
                tryVerify(function(){return directCopy.visible&&directCopy.enabled && !copy.visible})
                verify(findChild(dialog,"directReceiveAddress").text.indexOf(view.base58FromAccountHex(owner))>=0)
                verify(!findChild(dialog,"tokenDetailsAdvancedButton").visible && !findChild(dialog,"tokenDefinitionInput").visible)
                token.requestState="verification_pending"
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                var retry=findChild(dialog,"refreshPendingRecipientVerificationButton")
                tryCompare(retry,"visible",true)
                var originalArgs=fakeBackend.associatedPrepareArguments
                retry.clicked()
                compare(fakeBackend.tokenDiscoveryArguments,[owner,definition])
                compare(fakeBackend.associatedPrepareArguments,originalArgs)

            } finally {
                dialog.close();tryCompare(dialog,"opened",false)
                fakeBackend.accountId=previousAccount
            }
        }

        function test_associatedPrivateTokenRoutesAndPrivateToResolvedPublic() {
            var oldAccount=fakeBackend.accountId,oldKind=fakeBackend.accountKind,oldAccounts=fakeBackend.accountsJson
            var owner="11".repeat(32),holding="22".repeat(32),priv="33".repeat(32),dest="44".repeat(32)
            var zone="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"
            var definition="ee".repeat(32),program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
            var dialog=findChild(view,"tokenDiscoveryDialog")
            fakeBackend.accountsJson=JSON.stringify([{accountId:owner,accountKind:"public"},{accountId:priv,accountKind:"private"}])
            fakeBackend.accountId=owner
            try {
                tryVerify(function(){return view.accountControlsEnabled&&view.liveAccountId===owner})
                view.openTokenAsset(definition,true);tryCompare(dialog,"opened",true)
                var token={state:"ready",accountId:owner,accountKind:"public",zoneId:zone,definitionId:definition,programId:program,
                    name:"Token A",symbol:"TKNA",decimals:18,holdingStatus:"conflicting_token",holdingSource:"public_state",programVerified:true,
                    programEvidence:"published_mutable_artifact",tokenReviewAvailable:true,associatedTokenReviewAvailable:true,
                    associatedPrivateTokenReviewAvailable:true,publicHoldings:[
                        {holdingKind:"direct",ownerAccountId:owner,holdingAccountId:owner,holdingStatus:"conflicting_token"},
                        {holdingKind:"associated",ownerAccountId:owner,holdingAccountId:holding,holdingStatus:"initialized",balanceRaw:"12"}]}
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryCompare(dialog,"selectedSource","associated")
                var owned=findChild(dialog,"ownedPrivateTokenDestinationButton")
                tryVerify(function(){return owned.visible&&owned.enabled});owned.clicked()
                tryCompare(dialog,"privateTokenDestination",true)
                var choices=findChild(dialog,"ownedPrivateTokenRecipientChoices")
                tryCompare(choices,"count",1);choices.itemAt(0).clicked()
                findChild(dialog,"tokenTransferAmount").text="1"
                var prepare=findChild(dialog,"prepareOwnedPrivateTokenTransferButton")
                tryCompare(prepare,"enabled",true);verifyTokenReviewAccent(prepare,true);prepare.clicked()
                compare(fakeBackend.associatedPrepareArguments,[priv,"1","public_associated_to_owned_private_token_v1"])
                var foreign=findChild(dialog,"foreignPrivateTokenDestinationButton")
                tryCompare(foreign,"visible",true);foreign.clicked()
                var request="field-token-receive:v1:"+"a".repeat(1994)+"A"
                findChild(dialog,"tokenTransferRecipient").text=request
                var transfer=findChild(dialog,"prepareForeignPrivateTokenTransferButton")
                tryCompare(transfer,"enabled",true);transfer.clicked()
                compare(fakeBackend.associatedPrepareArguments,[request,"1","public_associated_to_foreign_private_token_v1"])
                dialog.close();tryCompare(dialog,"opened",false)
                fakeBackend.accountKind="private";fakeBackend.accountId=priv
                tryVerify(function(){return view.accountControlsEnabled&&view.liveAccountId===priv})
                view.openTokenAsset(definition,true);tryCompare(dialog,"opened",true)
                var privateToken={state:"ready",accountId:priv,accountKind:"private",zoneId:zone,definitionId:definition,programId:program,
                    name:"Token A",symbol:"TKNA",decimals:18,holdingStatus:"initialized",holdingSource:"private_state_synced",balanceRaw:"15",
                    programVerified:true,programEvidence:"published_mutable_artifact",tokenReviewAvailable:true,publicTokenRecipientResolutionAvailable:true}
                fakeBackend.tokenDiscoveryJson=JSON.stringify(privateToken)
                findChild(dialog,"tokenTransferRecipient").text=view.base58FromAccountHex(owner)
                findChild(dialog,"tokenTransferAmount").text="2"
                tryCompare(prepare,"enabled",false)
                fakeBackend.associatedTokenRecipientJson=JSON.stringify({state:"ready",accountId:priv,zoneId:zone,programId:program,definitionId:definition,
                    destinationInput:owner,holdings:[{holdingKind:"associated",ownerAccountId:owner,holdingAccountId:dest,holdingStatus:"initialized",balanceRaw:"0"}]})
                tryCompare(prepare,"enabled",true);prepare.clicked()
                compare(fakeBackend.ownedPrivateTokenPrepareArguments,[dest,"2"])
                verify(!findChild(dialog,"prepareAssociatedTokenTransferButton").visible)
            }finally{
                dialog.close();tryCompare(dialog,"opened",false)
                fakeBackend.accountKind=oldKind;fakeBackend.accountId=oldAccount;fakeBackend.accountsJson=oldAccounts
            }
        }

        function test_walletTokenInitializationUsesTypedRouteAndExactDirectMessage() {
            var def="de".repeat(32)
            var r={walletToken:true,tokenDefinition:def,tokenRoute:"",
                effectPreview:{instructionHex:"01"+def}}
            verify(view.walletTokenIsInitialization(r))
            r.effectPreview.instructionHex+="00"
            verify(!view.walletTokenIsInitialization(r))
            r.effectPreview.instructionHex="01"+def
            r.tokenRoute="public_associated_token_v1"
            r.associatedOperation="transfer"
            verify(!view.walletTokenIsInitialization(r))
            r.associatedOperation="initialize"
            verify(view.walletTokenIsInitialization(r))
            r.associatedOperation="transfer"
            for(var route of ["public_associated_to_owned_private_token_v1",
                "public_associated_to_foreign_private_token_v1","private_to_public_token_v1",
                "private_to_owned_private_token_v1","private_to_foreign_private_token_v1",
                "public_to_owned_private_token_v1","public_to_foreign_private_token_v1","unknown"]){
                r.tokenRoute=route
                verify(!view.walletTokenIsInitialization(r))
            }
            r.tokenRoute="private_token_initialize_v1"
            verify(view.walletTokenIsInitialization(r))
            r.tokenRoute="private_token_receive_link_v1"
            verify(view.walletTokenIsInitialization(r))
            r.walletToken=false
            verify(!view.walletTokenIsInitialization(r))
        }

        function test_tokenQueueOpensExactReview_data() {
            return [{tag:"creation",sending:false,instruction:"00",operation:"initialize"},
                    {tag:"associated_send",sending:true,instruction:"01",operation:"transfer"},
                    {tag:"direct_send",sending:true,instruction:"02",operation:"transfer"}]
        }
        function test_tokenQueueOpensExactReview(data) {
            tryVerify(function(){return view.accountControlsEnabled && view.liveAccountKind === "public"})
            var dialog=findChild(view,"tokenDiscoveryDialog")
            var owner=view.liveAccountId.toLowerCase(), definition="de".repeat(32), program="bc".repeat(32)
            var executions=fakeBackend.tokenExecuteCalls
            var oldZone=fakeBackend.zoneBindingJson
            fakeBackend.zoneBindingJson=JSON.stringify({code:"zone_already_bound",pendingReopen:false,zoneId:"ab".repeat(32)})
            var record={requestId:"61",type:"public_program_proposal",walletToken:true,
                moduleName:"Field Wallet",moduleInstance:"",accountKind:"public",accountId:owner,
                tokenDefinition:definition,associatedOperation:data.operation,publicProgramId:program,
                tokenRoute:"public_associated_token_v1",effectPreview:{kind:"raw_instruction",instructionHex:data.instruction+definition},
                instructionBytes:33}
            var other=Object.assign({},record,{requestId:"60"})
            var wrongAccount=Object.assign({},record,{accountId:"ab".repeat(32)})
            fakeBackend.approvalTransactionsJson="[]"
            try {
                view.openTokenAsset(definition,data.sending)
                tryCompare(dialog,"opened",true)
                if(data.sending)tryCompare(findChild(dialog,"tokenLoadingProgress"),"visible",true)
                var token={state:"ready",accountId:owner,accountKind:"public",
                    definitionId:definition,programId:program,zoneId:"ab".repeat(32),
                    name:"Token A",holdingStatus:data.sending?"initialized":"not_initialized",
                    balanceRaw:"75",programVerified:true,tokenReviewAvailable:true,
                    previewSupported:false,executionSupported:false}
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryCompare(findChild(dialog,"tokenLoadingProgress"),"visible",false)
                token.requestState="saving"
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryCompare(findChild(dialog,"tokenLoadingProgress"),"visible",true)
                tryCompare(findChild(dialog,"tokenDialogScroll"),"visible",false)
                tryCompare(findChild(dialog,"tokenFooter"),"visible",false)
                verify(dialog.height <= 184)
                token.requestState="queued";token.queuedRequestId="61"
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                fakeBackend.approvalTransactionsJson=JSON.stringify([other,wrongAccount])
                wait(100)
                verify(dialog.opened)
                verify(!view.approvalVisible)
                fakeBackend.approvalTransactionsJson=JSON.stringify([other,record])
                tryCompare(dialog,"opened",false)
                tryVerify(function(){return view.approvalVisible})
                compare(view.activeApproval.requestId,"61")
                tryCompare(findChild(view,"programFeeCalculationProgress"),"visible",true)
                compare(view.walletTokenInitialization,!data.sending)
                compare(fakeBackend.tokenExecuteCalls,executions)
                findChild(view,"walletTokenQuoteLater").clicked()
                tryVerify(function(){return !view.approvalVisible})
                verify(findChild(view,"draftsButton").pending)
                // Reopen the exact saved draft, not the unrelated earlier one.
                view.openWalletProgramDraft("61")
                tryVerify(function(){return view.approvalVisible})
                compare(view.activeApproval.requestId,"61")
                tryCompare(findChild(view,"programFeeCalculationProgress"),"visible",true)
                compare(fakeBackend.tokenExecuteCalls,executions)
            } finally {
                dialog.close()
                if(view.approvalVisible)findChild(view,"walletTokenQuoteLater").clicked()
                fakeBackend.approvalTransactionsJson="[]"
                fakeBackend.zoneBindingJson=oldZone
                tryCompare(dialog,"opened",false)
            }
        }

        function test_privateTokenReceiveLinkRequiresExplicitPayerContinuation() {
            var oldKind=fakeBackend.accountKind, oldAccount=fakeBackend.accountId, oldAccounts=fakeBackend.accountsJson
            var oldZone=fakeBackend.zoneBindingJson
            var holder="11".repeat(32), payer="22".repeat(32), wrongPayer="33".repeat(32), wrongHolder="44".repeat(32)
            var definition="044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8"
            var zone="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"
            var program="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
            var dialog=findChild(view,"tokenDiscoveryDialog")
            fakeBackend.accountKind="private";fakeBackend.accountId=holder
            fakeBackend.accountsJson=JSON.stringify([{accountId:holder,accountKind:"private"},
                {accountId:payer,accountKind:"public"},{accountId:wrongPayer,accountKind:"public"},{accountId:wrongHolder,accountKind:"private"}])
            fakeBackend.zoneBindingJson=JSON.stringify({code:"zone_already_bound",pendingReopen:false,zoneId:zone})
            var token={state:"ready",accountId:holder,accountKind:"private",zoneId:zone,definitionId:definition,
                programId:program,name:"Token A",symbol:"TKNA",decimals:18,holdingSource:"private_state_synced",
                holdingStatus:"not_initialized",programVerified:true,tokenReviewAvailable:true,
                programEvidence:"published_mutable_artifact",tokenReceiveLinkAvailable:true,tokenReceiveLinkSetupState:"eligible"}
            var record={requestId:"91",type:"public_program_proposal",walletToken:true,moduleName:"Field Wallet",
                moduleInstance:"",accountKind:"public",accountId:payer,zoneId:zone,tokenDefinition:definition,
                publicProgramId:program,tokenPrivateRecipient:holder,tokenRoute:"private_token_receive_link_v1",
                initializationPrivacyLink:true,effectPreview:{kind:"raw_instruction",instructionHex:"01"+definition},instructionBytes:33}
            var wrong=Object.assign({},record,{requestId:"90"})
            var unrelated=Object.assign({},record,{requestId:"92",tokenPrivateRecipient:wrongHolder})
            var wrongSameId=Object.assign({},record,{accountId:wrongPayer})
            var executions=fakeBackend.privateTokenExecuteCalls
            try {
                tryVerify(function(){return view.accountControlsEnabled && view.liveAccountId===holder})
                view.openTokenAsset(definition,false);tryCompare(dialog,"opened",true)
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                var external=findChild(dialog,"prepareTokenReceiveLinkButton"), payers=findChild(dialog,"tokenReceiveLinkPayers")
                findChild(dialog,"privateTokenExternalReceiveChoice").clicked()
                tryCompare(payers,"count",2)
                payers.itemAt(0).clicked()
                tryCompare(external,"enabled",true)
                external.clicked();compare(fakeBackend.linkPayer,payer)
                token.requestState="queued";token.queuedRequestId="91";token.queuedFeePayerId=payer
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                var continueButton=findChild(dialog,"continueReceivePayerDraftButton")
                tryCompare(findChild(dialog,"savedReceiveLinkNotice"),"visible",true)
                verify(findChild(dialog,"savedReceiveLinkNotice").text.indexOf("review request #91")>=0)
                verify(!findChild(dialog,"tokenDialogScroll").visible)
                fakeBackend.approvalTransactionsJson=JSON.stringify([wrong,unrelated,wrongSameId])
                tryCompare(continueButton,"enabled",false)
                verify(dialog.opened && !view.approvalVisible)
                compare(view.walletProgramDrafts.length,0)
                fakeBackend.approvalTransactionsJson=JSON.stringify([wrong,unrelated,record])
                tryCompare(continueButton,"enabled",true)
                // Nothing switches or opens simply because a draft was saved.
                wait(100);verify(dialog.opened);verify(!view.approvalVisible)
                compare(view.liveAccountId,holder)
                compare(view.walletProgramDrafts.length,0)
                continueButton.clicked()
                tryCompare(dialog,"opened",false)
                tryCompare(fakeBackend,"selected",payer)
                // The fake account selector only sets id; real backend also
                // supplies the verified public kind and loaded account data.
                fakeBackend.accountKind="public"
                tryVerify(function(){return view.approvalVisible})
                compare(view.activeApproval.requestId,"91")
                compare(view.activeApproval.accountId,payer)
                compare(view.activeApproval.tokenPrivateRecipient,holder)
                compare(view.liveAccountId,payer)
                tryCompare(findChild(view,"programFeeCalculationProgress"),"visible",true)
                // Verify displayed payer/owner from the exact draft without
                // simulating an approval while the read-only quote runs.
                var summary=view.compactWalletTokenReview(view.activeApproval,null)
                verify(summary.indexOf("Network fee payer · "+view.transactionAccountLabel(payer,"public")+" (fee only)")>=0)
                verify(summary.indexOf("Holding owner · "+view.transactionAccountLabel(holder,"private"))>=0)
                compare(view.walletProgramDrafts.length,3)
                compare(fakeBackend.privateTokenExecuteCalls,executions)
                findChild(view,"walletTokenQuoteLater").clicked()
                tryVerify(function(){return !view.approvalVisible})
                verify(findChild(view,"draftsButton").pending)
                // Only the payer can reopen the draft. Holder cannot approve.
                fakeBackend.accountKind="private";fakeBackend.accountId=holder
                tryVerify(function(){return view.liveAccountId===holder})
                compare(view.walletProgramDrafts.length,0)
                view.openWalletProgramDraft("91")
                wait(100);verify(!view.approvalVisible)
                fakeBackend.accountKind="public";fakeBackend.accountId=payer
                tryVerify(function(){return view.liveAccountId===payer})
                view.openWalletProgramDraft("91")
                tryVerify(function(){return view.approvalVisible})
                compare(view.activeApproval.accountId,payer)
                compare(fakeBackend.privateTokenExecuteCalls,executions)
                // While submission is being prepared, the selected payer
                // sees the precise owner and payer attribution.
                fakeBackend.approvalSubmitting=true;fakeBackend.approvalBusy=true
                tryCompare(findChild(view,"pendingProgramActivity"),"visible",true)
                var pendingDetail=findChild(view,"pendingProgramDetail").text
                verify(pendingDetail.indexOf("Holding · "+view.transactionAccountLabel(holder,"private"))>=0)
                verify(pendingDetail.indexOf("Fee payer · "+view.transactionAccountLabel(payer,"public"))>=0)
                verify(!view.accountControlsEnabled)
                fakeBackend.approvalSubmitting=false;fakeBackend.approvalBusy=false
            } finally {
                view.receivePayerHandoff=null
                fakeBackend.approvalSubmitting=false;fakeBackend.approvalBusy=false
                dialog.close();tryCompare(dialog,"opened",false)
                if(view.approvalVisible)findChild(view,"walletTokenQuoteLater").clicked()
                fakeBackend.approvalTransactionsJson="[]"
                fakeBackend.accountKind=oldKind;fakeBackend.accountId=oldAccount;fakeBackend.accountsJson=oldAccounts
                fakeBackend.zoneBindingJson=oldZone;fakeBackend.linkPayer=""
            }
        }

        function test_registeredTokenQueuesHoldingOnceWithoutSigning() {
            tryVerify(function() { return view.accountControlsEnabled && view.liveAccountKind === "public" })
            var dialog = findChild(view,"tokenDiscoveryDialog")
            var definition = "de".repeat(32)
            view.openTokenAsset(definition,false)
            try {
                tryCompare(dialog,"opened",true)
                var token = {state:"ready", accountId:view.liveAccountId.toLowerCase(), accountKind:"public",
                    definitionId:definition, programId:"bc".repeat(32), zoneId:"ab".repeat(32),
                    name:"Registered token", totalSupplyRaw:"90", holdingStatus:"not_initialized",
                    programVerified:true, tokenReviewAvailable:true, previewSupported:false, executionSupported:false}
                fakeBackend.tokenDiscoveryJson = JSON.stringify(token)
                var button = findChild(dialog,"initializeTokenButton")
                tryCompare(button,"enabled",true)
                var requests = fakeBackend.holdingRequests
                var executions = fakeBackend.tokenExecuteCalls
                button.clicked()
                compare(fakeBackend.holdingRequests,requests+1)
                token.requestState="queued"
                fakeBackend.tokenDiscoveryJson = JSON.stringify(token)
                tryCompare(button,"enabled",false)
                compare(fakeBackend.tokenExecuteCalls,executions)
            } finally {
                dialog.close()
                tryCompare(dialog,"opened",false)
            }
        }

        function test_foreignTokenTransferUsesTokenSpecificRequest() {
            tryVerify(function(){return view.accountControlsEnabled && view.liveAccountKind==="public"})
            var dialog=findChild(view,"tokenDiscoveryDialog"),definition="de".repeat(32)
            view.openTokenAsset(definition,true)
            try {
                tryCompare(dialog,"opened",true)
                var token={state:"ready",accountId:view.liveAccountId.toLowerCase(),accountKind:"public",
                    definitionId:definition,programId:"d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9",
                    zoneId:"52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb",
                    name:"Test token",totalSupplyRaw:"90",holdingStatus:"initialized",balanceRaw:"75",
                    programVerified:true,tokenReviewAvailable:true,previewSupported:false,executionSupported:false}
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                var route=findChild(dialog,"foreignPrivateTokenDestinationButton")
                tryCompare(route,"visible",false)
                token.foreignPrivateTokenReviewAvailable=true
                fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryCompare(route,"visible",true)
                route.clicked()
                var recipient=findChild(dialog,"tokenTransferRecipient")
                var amount=findChild(dialog,"tokenTransferAmount")
                var prepare=findChild(dialog,"prepareForeignPrivateTokenTransferButton")
                tryCompare(prepare,"visible",true)
                verify(!prepare.enabled)
                verifyTokenReviewAccent(prepare,false)
                amount.text="5"
                recipient.text="aa".repeat(32)
                verify(!prepare.enabled)
                var request="field-token-receive:v1:"+"A".repeat(1995)
                recipient.text=request+"="
                verify(!prepare.enabled)
                recipient.text=request
                tryCompare(prepare,"enabled",true)
                verifyTokenReviewAccent(prepare,true)
                verify(findChild(dialog,"foreignPrivateTokenDisclosure").text.indexOf("public")>=0)
                prepare.clicked()
                compare(fakeBackend.foreignTokenProposal,[request,"5"])
                verify(!findChild(dialog,"prepareOwnedPrivateTokenTransferButton").visible)
                token.requestState="verifying_recipient";fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryCompare(findChild(dialog,"tokenLoadingProgress"),"visible",true)
                compare(findChild(dialog,"tokenHeader").title,"Checking recipient…")
                verify(!findChild(dialog,"tokenDialogScroll").visible && !prepare.visible)
                verify(findChild(dialog,"closeTokenButton").visible)
                var cancelCheck=findChild(dialog,"closeTokenButton")
                compare(cancelCheck.text,"Cancel check")
                verify(dialog.width<=320 && dialog.height<=208)
                tryVerify(function(){return !cancelCheck.contentItem.truncated})
                verify(cancelCheck.visualRole==="secondary")
                tryVerify(function(){return Math.abs(cancelCheck.x + cancelCheck.width/2 - cancelCheck.parent.width/2)<2})
                token.requestState="verification_pending";fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryCompare(findChild(dialog,"foreignRecipientPausedNotice"),"visible",true)
                verify(!findChild(dialog,"tokenDialogScroll").visible)
                verify(!findChild(dialog,"refreshPendingRecipientVerificationButton").visible)
                findChild(dialog,"resumeForeignRecipientCheck").clicked()
                compare(fakeBackend.foreignTokenProposal,[request,"5"])
                token.requestState="queued";fakeBackend.tokenDiscoveryJson=JSON.stringify(token)
                tryCompare(prepare,"enabled",false)
            } finally {dialog.close();tryCompare(dialog,"opened",false)}
        }
        function test_tokenTransferRequiresPreflightAndFeeReview() {
            tryVerify(function() {
                return view.accountControlsEnabled
                    && view.liveAccountKind === "public"
            })

            var dialog = findChild(view, "tokenDiscoveryDialog")
            verify(dialog !== null)

            fakeBackend.tokenPreflightCalls = 0
            fakeBackend.tokenTrackCalls = 0
            view.openTokenAsset("ee".repeat(32), true)

            try {
                tryCompare(dialog, "opened", true)

                var scroll = findChild(dialog, "tokenDialogScroll")
                var track = findChild(dialog, "trackDiscoveredTokenButton")

                verify(scroll !== null)
                verify(track !== null)

                var recipient = findChild(dialog, "tokenTransferRecipient")
                var amount = findChild(dialog, "tokenTransferAmount")
                var action = findChild(dialog, "tokenPreflightButton")
                var status = findChild(dialog, "tokenPreflightStatus")

                verify(findChild(dialog, "tokenPreflightToggle") === null)
                verify(dialog.sendMode)
                verify(recipient !== null)
                verify(amount !== null)
                verify(action !== null)
                verify(status !== null)

                var token = {
                    state: "ready",
                    accountId: dialog.accountId.toLowerCase(),
                    definitionId: Array(65).join("e"),
                    programId: Array(65).join("b"),
                    name: "TEST",
                    totalSupplyRaw: "340282366920938463463374607431768211455",
                    balanceRaw: "340282366920938463463374607431768211455",
                    holdingStatus: "initialized",
                    mintable: false,
                    programVerified: false,
                    previewSupported: false,
                    executionSupported: false
                }

                // Unverified deployments cannot expose preflight.
                fakeBackend.tokenDiscoveryJson = JSON.stringify(token)
                tryCompare(action, "visible", false)
                tryCompare(findChild(dialog, "tokenHoldingStatus"), "text",
                           "Balance unavailable for an unverified program")

                token.programVerified = true
                fakeBackend.tokenDiscoveryJson = JSON.stringify(token)

                tryCompare(action, "visible", true)
                // Normal Send opens the composer directly and has no Add-token
                // track action; the Close footer stays outside the scroll.
                verify(!track.visible)
                var close=findChild(dialog,"closeTokenButton")
                tryVerify(function() {
                    return action.height > 0 && close.height > 0
                        && scroll.mapToItem(dialog.contentItem, 0, scroll.height).y
                            <= close.mapToItem(dialog.contentItem, 0, 0).y + 1
                })
                compare(fakeBackend.tokenTrackCalls, 0)

                tryCompare(action, "visible", true)
                compare(action.enabled, false)

                var destination = Array(65).join("a")
                var maximum = "340282366920938463463374607431768211455"

                recipient.text = destination
                amount.text = "1.5"
                verify(!action.enabled)
                amount.text = maximum

                tryCompare(action, "enabled", true)

                verify(dialog.height <= fixture.height - 40)

                // Bring the expanded action into the visible viewport.
                var position = action.mapToItem(scroll.contentItem, 0, 0)

                scroll.contentY = Math.min(
                    Math.max(0, scroll.contentHeight - scroll.height),
                    Math.max(0, position.y + action.height
                        - scroll.height + 8))

                tryVerify(function() {
                    var p = action.mapToItem(scroll, 0, 0)
                    return p.y >= 0
                        && p.y + action.height <= scroll.height + 1
                })

                mouseClick(action)
                compare(fakeBackend.tokenTrackCalls, 0)

                compare(fakeBackend.tokenPreflightCalls, 1)
                compare(fakeBackend.tokenPreflightRecipient, destination)
                compare(fakeBackend.tokenPreflightAmount, maximum)

                tryCompare(action, "enabled", false)

                fakeBackend.tokenTransferPreflightJson = JSON.stringify({
                    state: "verified",
                    previewSupported: true,
                    executionSupported: true
                })

                tryCompare(status, "text",
                    "Holdings and token definition verified. Network fee unavailable. No transaction signed.")
                fakeBackend.tokenTransferPreflightJson = JSON.stringify({
                    state: "verified", previewSupported: true, executionSupported: true,
                    unsignedFee: {height: "20", fee_at_head: "228296", reserve_at_head: "340232",
                                  cycles: "27983", gas_limit: "41975"}
                })
                tryVerify(function() {
                    return status.text.indexOf("0.000228296 TestToken") >= 0
                        && status.text.indexOf("Estimated gas 27983") >= 0
                        && status.text.indexOf("No transaction signed") >= 0
                })

                var prepare = findChild(dialog, "prepareTokenTransferButton")
                var review = findChild(dialog, "reviewTokenTransferButton")
                var confirm = findChild(dialog, "confirmTokenTransferButton")
                var tip = findChild(dialog, "tokenTransferTipField")
                verify(prepare.visible && prepare.enabled)
                verifyTokenReviewAccent(prepare,true)
                verify(!confirm.visible)
                mouseClick(prepare)
                compare(fakeBackend.tokenTransferPrepareCalls, 1)

                var prepared = {
                    state: "prepared", requestId: "42",
                    accountId: dialog.accountId.toLowerCase(),
                    destinationAccountId: destination,
                    definitionId: token.definitionId,
                    programId: token.programId,
                    zoneId: "ab".repeat(32),
                    amountLe16Hex: "ff".repeat(16),
                    previewSupported: true, executionSupported: true
                }
                fakeBackend.tokenTransferPreflightJson = JSON.stringify(prepared)
                tryCompare(review, "visible", true)
                verify(!confirm.visible)
                tip.text = "0"
                function bringIntoView(item) {
                    var position = item.mapToItem(scroll.contentItem, 0, 0)
                    scroll.contentY = Math.min(
                        Math.max(0, scroll.contentHeight - scroll.height),
                        Math.max(0, position.y + item.height - scroll.height + 8))
                    tryVerify(function() {
                        var p = item.mapToItem(scroll, 0, 0)
                        return p.y >= 0 && p.y + item.height <= scroll.height + 1
                    })
                }
                bringIntoView(review)
                verify(review.enabled)
                review.clicked()
                compare(fakeBackend.tokenTransferReviewCalls, 1)
                compare(fakeBackend.tokenTransferReviewTip, "0")
                fakeBackend.sendPreparedJson = JSON.stringify({
                    kind: "token_transfer", requestId: "42"
                })
                fakeBackend.sendFeeReviewJson = JSON.stringify({
                    kind: "public", requestId: "42", tip: "0",
                    payer: "sender", maxCharge: "1200", feeAtHead: "900"
                })
                tryCompare(confirm, "visible", true)
                verify(!confirm.enabled)
                fakeBackend.walletExecutionAvailable = true
                tryCompare(confirm, "enabled", true)
                tip.text = "0.000000001"
                verify(!confirm.enabled)
                tip.text = "0"
                tryCompare(confirm, "enabled", true)
                bringIntoView(confirm)
                confirm.clicked()
                compare(fakeBackend.tokenTransferExecuteCalls, 1)
                verify(!confirm.enabled)

                // Reset the simulated execution before testing input
                // invalidation, which clears the prepared review context.
                dialog.transferExecutionAttempt = ""
                fakeBackend.sendPreparedJson = ""
                fakeBackend.sendFeeReviewJson = ""
                fakeBackend.walletExecutionAvailable = false

                // Changing an amount invalidates the previous result.
                amount.text = "1"
                compare(fakeBackend.tokenTransferPreflightJson, "")

                fakeBackend.tokenTransferPreflightJson = JSON.stringify({
                    state: "refused",
                    code: "token_balance_insufficient"
                })

                tryCompare(status, "text",
                    "Preflight refused: token_balance_insufficient")

                // Changing the recipient also invalidates the result.
                recipient.text = Array(65).join("c")
                compare(fakeBackend.tokenTransferPreflightJson, "")

                // Revoking deployment trust hides the controls.
                token.programVerified = false
                fakeBackend.tokenDiscoveryJson = JSON.stringify(token)

                tryCompare(action, "visible", false)
                tryCompare(action, "visible", false)

                compare(fakeBackend.tokenPreflightCalls, 1)
                compare(fakeBackend.tokenTrackCalls, 0)
            } finally {
                dialog.close()
                fakeBackend.clearTokenDiscovery()
            }

            tryCompare(dialog, "opened", false)
            compare(fakeBackend.tokenTransferPreflightJson, "")
        }

        function test_tokenInitializationShowsTheCompleteFeeReviewWithoutConfirmation() {
            tryVerify(function() {
                return view.accountControlsEnabled
                    && view.liveAccountKind === "public"
            })
            var dialog = findChild(view, "tokenDiscoveryDialog")
            dialog.accountId = view.liveAccountId
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.tokenExecuteCalls = 0
            dialog.open()
            try {
                tryCompare(dialog, "opened", true)
                var token = {
                    state: "ready", accountId: dialog.accountId.toLowerCase(),
                    definitionId: "044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8",
                    programId: "d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9",
                    zoneId: Array(65).join("d"),
                    name: "Token A", totalSupplyRaw: "1000000000000000000000",
                    holdingStatus: "not_initialized", mintable: true,
                    programVerified: true, previewSupported: true, executionSupported: false,
                    initializationState: "prepared", requestId: "42"
                }
                fakeBackend.tokenDiscoveryJson = JSON.stringify(token)
                fakeBackend.sendPreparedJson = JSON.stringify({requestId: "42",
                    kind: "token_initialize_holding", status: "pending", signingSource: "software",
                    accountId: token.accountId, tokenDefinitionId: token.definitionId,
                    tokenProgramId: token.programId, zoneId: token.zoneId})
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "public",
                    maxCharge: "400000", bufferPercent: "10", reserveAtHead: "363636", tip: "0", feeAtHead: "339720",
                    payer: "CVDFLCAjXhVWiPXH9nTCTpCgVzmDVoiPzNJYuccr1dqB", height: "16606"})

                var summary = findChild(dialog, "tokenInitializationFeeSummary")
                verify(summary !== null)
                tryVerify(function() { return summary.text.length > 0 })
                var text = summary.text
                verify(text.indexOf("Token A (name is unverified token metadata)") >= 0)
                verify(text.indexOf("Token definition · HmECYnR1VwgxM61FcoFPvx2JCF9MDx9jmYKapVx1VGb") >= 0)
                verify(text.indexOf("Token program · FWX7CEBW3fkYDYgrJUVvuhDgEP1XEk7QmnVkAjAbaK2Y") >= 0)
                verify(text.indexOf("matches your local trusted registry") >= 0)
                verify(text.indexOf("Fee paid in · TestToken (native)") >= 0)
                verify(text.indexOf("Fee payer · CVDFLCAjXhVWiPXH9nTCTpCgVzmDVoiPzNJYuccr1dqB") >= 0)
                verify(text.indexOf("Estimated network fee · 0.00033972 TestToken") >= 0)
                verify(text.indexOf("block 16606") >= 0)
                verify(text.indexOf("Enforceable maximum fee · 0.0004 TestToken") >= 0)
                verify(text.indexOf("Tip · 0 TestToken") >= 0)
                verify(text.indexOf("Token amount moved · none") >= 0)
                verify(text.indexOf("Transaction amount · none") >= 0)
                verify(text.indexOf("Total estimated debit · 0.00033972 TestToken") >= 0)
                verify(text.indexOf("Maximum debit · 0.0004 TestToken") >= 0)
                verify(text.indexOf("Available balance · ") >= 0)
                // Never described as cryptographic verification.
                verify(text.indexOf("cryptograph") < 0)

                var notice = findChild(dialog, "tokenInitializationPreviewNotice")
                verify(notice.visible)
                verify(notice.text.indexOf("Preview only") === 0)

                // Confirmation stays unavailable while submission is closed.
                var confirm = findChild(dialog, "confirmTokenInitializationButton")
                verify(confirm !== null)
                verify(!confirm.enabled)
                compare(fakeBackend.tokenExecuteCalls, 0)

                // Submission open for this token: confirmation needs no fee
                // limit, only the reviewed terms, including the reviewed tip.
                token.executionSupported = true
                fakeBackend.tokenDiscoveryJson = JSON.stringify(token)
                tryVerify(function() { return confirm.enabled })
                verify(!notice.visible)
                var tokenTip = findChild(dialog, "tokenTipField")
                verify(tokenTip !== null)
                tokenTip.text = "0.000000001"
                tryVerify(function() { return !confirm.enabled })
                // A changed nonzero tip never traps the dialog: confirmation is
                // disabled with the reason, and the fee can be reviewed again.
                var reviewButton = findChild(dialog, "reviewTokenInitializationButton")
                verify(reviewButton.enabled)
                compare(reviewButton.text, "Review network fee again")
                verify(findChild(dialog, "tokenConfirmBlocker").text.indexOf("tip changed") >= 0)
                verify(findChild(dialog, "tokenTipGuidance").text.indexOf("Review the fee again") >= 0)
                reviewButton.clicked()
                compare(fakeBackend.tokenReviewTip, "1")
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "public",
                    maxCharge: "400001", bufferPercent: "10", reserveAtHead: "363637", tip: "1", feeAtHead: "339721",
                    payer: "CVDFLCAjXhVWiPXH9nTCTpCgVzmDVoiPzNJYuccr1dqB", height: "16607"})
                tryVerify(function() { return confirm.enabled })
                verify(!dialog.tipChangedSinceReview)
                verify(summary.text.indexOf("Tip · 0.000000001 TestToken (paid to the block producer)") >= 0)
                // Changing it again (back to zero) is the same: review again.
                tokenTip.text = ""
                tryVerify(function() { return !confirm.enabled })
                verify(reviewButton.enabled)
                reviewButton.clicked()
                compare(fakeBackend.tokenReviewTip, "0")
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "public",
                    maxCharge: "400000", bufferPercent: "10", reserveAtHead: "363636", tip: "0", feeAtHead: "339720",
                    payer: "CVDFLCAjXhVWiPXH9nTCTpCgVzmDVoiPzNJYuccr1dqB", height: "16606"})
                tryVerify(function() { return confirm.enabled })
                // The dialog's actions are dark-styled, never the light default.
                verify(confirm.background.color.toString() !== "#ffffff")
                token.executionSupported = false
                fakeBackend.tokenDiscoveryJson = JSON.stringify(token)
                tryVerify(function() { return !confirm.enabled })

                // A refused review (simulated revert) is shown with its reason,
                // and the prepared request stays reviewable.
                var refusal = findChild(dialog, "tokenInitializationReviewError")
                verify(refusal !== null)
                verify(!refusal.visible)
                fakeBackend.sendReviewError = "review: fee_review_would_revert "
                    + "(guest panicked: holding account must authorize its initialization)"
                tryVerify(function() { return refusal.visible })
                verify(refusal.text.indexOf("Fee review refused: fee_review_would_revert") === 0)
                verify(refusal.text.indexOf("must authorize its initialization") > 0)
                verify(refusal.text.indexOf("Nothing was sent") > 0)
                fakeBackend.sendReviewError = ""

                // An unknown review outcome never says nothing was sent.
                fakeBackend.sendReviewError = "review: indeterminate: fee_review_unverified"
                tryVerify(function() { return refusal.text.indexOf("Unknown outcome") === 0 })
                verify(refusal.text.toLowerCase().indexOf("nothing was sent") < 0)
                verify(refusal.text.indexOf("may or may not have been sent") >= 0)
                fakeBackend.sendReviewError = ""

                // A private (non-native) fee review is never shown for a holding.
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "private",
                    maxCharge: "400000", bufferPercent: "10", reserveAtHead: "363636", tip: "0", feeAtHead: "339720", payer: "P", height: "1"})
                tryVerify(function() { return summary.text.length === 0 })
            } finally {
                fakeBackend.sendReviewError = ""
                fakeBackend.sendFeeReviewJson = ""
                fakeBackend.sendPreparedJson = ""
                fakeBackend.walletExecutionAvailable = false
                dialog.close()
                fakeBackend.clearTokenDiscovery()
            }
        }

        function test_tokenHoldingUsesPublishedPrecisionOnly() {
            var asset = {balanceRaw: "500495008841734661376", decimals: 18, symbol: "TKNB"}
            compare(view.holdingAmount(asset), "500495008841734661376 raw units")
            asset.programEvidence = "published_mutable_artifact"
            compare(view.holdingAmount(asset), "500.495008841734661376 TKNB (500495008841734661376 raw units)")
            asset.programEvidence = "published_immutable_artifact"
            compare(view.holdingAmount(asset), "500.495008841734661376 TKNB (500495008841734661376 raw units)")
            asset.symbol = "TKNA"
            asset.balanceRaw = "1"
            compare(view.holdingAmount(asset), "0.000000000000000001 TKNA (1 raw units)")
            asset.balanceRaw = "0"
            compare(view.holdingAmount(asset), "0 TKNA (0 raw units)")
            asset.balanceRaw = "1e5"
            compare(view.holdingAmount(asset), "Balance unavailable")
        }

        function test_tokenAmountsAreExactAtFullWidth() {
            var max = "340282366920938463463374607431768211455"
            compare(view.formatTokenPlain(max), "340,282,366,920,938,463,463,374,607,431.768211455")
            compare(view.tokensToBaseUnits("340282366920938463463374607431.768211455"), max)
            compare(view.baseUnitsToTokenText(max), "340282366920938463463374607431.768211455")
            compare(view.formatBaseUnits("1"), "0.000000001 TestToken")
            compare(view.formatBaseUnits("1500000000"), "1.5 TestToken")
            compare(view.formatBaseUnits("0"), "0 TestToken")
            compare(view.tokensToBaseUnits("1.5"), "1500000000")
            compare(view.tokensToBaseUnits(".5"), "500000000")
            compare(view.tokensToBaseUnits("5."), "5000000000")
            compare(view.tokensToBaseUnits("0.000000001"), "1")
            compare(view.tokensToBaseUnits("007"), "7000000000")
            // Excess precision and malformed input are refused, never rounded.
            var refused = ["1.0000000001", "0.0000000005", "1,5", "-1", "1e9", "", ".", " ", "1.2.3", "１"]
            for (var i = 0; i < refused.length; ++i)
                compare(view.tokensToBaseUnits(refused[i]), "", refused[i])
            var send = findChild(view, "sendDialog")
            send.accountId = "aaaaaaaaaaaaaaaa"
            send.accountKind = "public"
            send.open()
            var amount = findChild(view, "sendAmountField")
            amount.text = "340282366920938463463374607431.768211455"
            verify(send.amountValid)
            compare(send.amountBaseUnits, max)
            amount.text = "340282366920938463463374607431.768211456"   // u128 + 1
            verify(!send.amountValid)
            amount.text = "0.0000000001"
            verify(!send.amountValid)
            amount.text = "0"
            verify(!send.amountValid)
            amount.text = "2.25"
            verify(send.amountValid)
            compare(findChild(view, "sendAmountPreview").text, "= 2,250,000,000 base units")
            verify(!findChild(view, "sendAmountPreview").visible)
            send.close()
        }
        function test_pendingRequestsShowTokensNotRawHex() {
            fakeBackend.sendPendingTransactionsJson = JSON.stringify([{requestId: "42",
                accountId: "aaaaaaaaaaaaaaaa", destinationAccountId: sendRecipientId,
                amountLe16Hex: "002f6859000000000000000000000000",
                signingSource: "software", status: "pending"}])
            var send = findChild(view, "sendDialog")
            send.accountId = "aaaaaaaaaaaaaaaa"
            send.accountKind = "public"
            send.open()
            var repeater = findChild(view, "recoveredPendingRepeater")
            tryVerify(function() { return repeater.count === 1 })
            var text = findChild(repeater.itemAt(0), "draftAmount").text
            compare(text, "1.5 TestToken")
            verify(text.indexOf("002f6859") < 0)
            verify(text.indexOf("LE16") < 0)
            send.close()
        }
        function test_firstCreditKeyRoutesPreparationAndResetsOnClose() {
            fakeBackend.walletState = "open"
            fakeBackend.accountId = "aaaaaaaaaaaaaaaa"
            fakeBackend.accountKind = "public"
            var send = findChild(view, "sendDialog")
            send.accountId = "aaaaaaaaaaaaaaaa"
            send.accountKind = "public"
            send.open()
            var key = findChild(view, "sendInitialKeyField")
            findChild(view, "sendRecipientField").text = zerosId
            findChild(view, "sendAmountField").text = "1"
            // Official Core compatibility: keyed input is unavailable.
            verify(!key.visible)
            key.text = "0".repeat(66)
            verify(!send.initialKeyValid)
            key.text = ""

            // A future supported Core can enable the existing keyed flow.
            fakeBackend.walletExternalFirstCreditAvailable = true

            // Malformed key: preparation is blocked, never sent address-only.
            key.text = "00" + "AB".repeat(32)
            verify(!send.initialKeyValid)
            verify(findChild(view, "sendInitialKeyError").visible)
            verify(!findChild(view, "sendPrepareButton").enabled)
            // Keyed preparation uses the initial-key API.
            key.text = "0".repeat(66)
            verify(send.initialKeyValid)
            tryVerify(function() { return findChild(view, "sendPrepareButton").enabled })
            findChild(view, "sendPrepareButton").clicked()
            verify(findChild(view, "sendReviewRecipient").text.indexOf("initial public key") > 0)
            compare(fakeBackend.prepareCalls.length, 1)
            compare(fakeBackend.prepareCalls[0][2], "0".repeat(66))
            compare(fakeBackend.prepareCalls[0][3], "1000000000")
            // The prepared request must carry the same key.
            fakeBackend.sendPreparedJson = JSON.stringify({requestId: "42",
                kind: "public_native_transfer",
                accountId: "aaaaaaaaaaaaaaaa", destinationAccountId: zerosId,
                destinationInitialKey: "", amountLe16Hex: "00ca9a3b000000000000000000000000",
                signingSource: "software", status: "pending"})
            verify(send.preparedTransaction === null)
            fakeBackend.sendPreparedJson = JSON.stringify({requestId: "42",
                kind: "public_native_transfer",
                accountId: "aaaaaaaaaaaaaaaa", destinationAccountId: zerosId,
                destinationInitialKey: "0".repeat(66), amountLe16Hex: "00ca9a3b000000000000000000000000",
                signingSource: "software", status: "pending"})
            verify(send.preparedTransaction !== null)
            fakeBackend.sendPreparedJson = ""
            // Closing resets the key.
            send.close()
            compare(key.text, "")
            // Without a key the address-only API is used.
            send.accountId = "aaaaaaaaaaaaaaaa"
            send.accountKind = "public"
            send.open()
            findChild(view, "sendRecipientField").text = zerosId
            findChild(view, "sendAmountField").text = "1"
            send.preparationRequested = false
            tryVerify(function() { return findChild(view, "sendPrepareButton").enabled })
            findChild(view, "sendPrepareButton").clicked()
            compare(fakeBackend.prepareCalls.length, 2)
            compare(fakeBackend.prepareCalls[1][2], "")
            send.close()
        }
        function test_recoveredPendingRequestResumesWithAFreshReview() {
            fakeBackend.sendPendingTransactionsJson = JSON.stringify([{requestId: "42",
                accountId: "aaaaaaaaaaaaaaaa", destinationAccountId: sendRecipientId,
                amountLe16Hex: "00010000000000000000000000000000",
                signingSource: "software", status: "pending"}])
            var send = findChild(view, "sendDialog")
            send.accountId = "aaaaaaaaaaaaaaaa"
            send.accountKind = "public"
            send.requestsMode = true   // saved requests live in Requests
            send.open()
            tryCompare(send, "opened", true)
            // Repeater delegates are reached through the repeater.
            var repeater = findChild(view, "recoveredPendingRepeater")
            tryVerify(function() { return repeater.count === 1 })
            var resume = findChild(repeater.itemAt(0), "resumePendingButton")
            verify(resume !== null)
            verify(resume.visible)
            verify(resume.enabled)
            clickSendAction(resume)
            tryCompare(fakeBackend, "resumedRequest", "42")
            verify(send.reviewing)
            compare(findChild(view, "sendRecipientField").text, sendRecipientAddress)
            compare(findChild(view, "sendAmountField").text, "0.000000256")
            // Nothing can be confirmed until the resumed request is reviewed.
            verify(!send.canConfirm)
            compare(fakeBackend.reviews, 0)
            compare(fakeBackend.walletExecutes, 0)
            // A different request cannot trigger the automatically armed review.
            var prepared = {requestId: "43", kind: "public_native_transfer",
                accountId: "aaaaaaaaaaaaaaaa", destinationAccountId: sendRecipientId,
                amountLe16Hex: "00010000000000000000000000000000",
                signingSource: "software", status: "pending"}
            fakeBackend.sendPreparedJson = JSON.stringify(prepared)
            wait(30)
            compare(fakeBackend.reviews, 0)
            prepared.requestId = "42"
            fakeBackend.sendPreparedJson = JSON.stringify(prepared)
            wait(30)
            compare(fakeBackend.reviews, 0)
            findChild(view, "sendMaxFeeField").text = "0.0000012"
            clickSendAction(findChild(view, "sendReviewFeeButton"))
            compare(fakeBackend.reviews, 1)
            compare(fakeBackend.lastReviewMaximum, "1200")
            verify(!send.canConfirm)
            compare(fakeBackend.walletExecutes, 0)
        }
        function unresolved(state, code) {
            fakeBackend.sendReviewUnresolvedJson = JSON.stringify({requestId: "42",
                state: state, code: code || "fee_review_response_lost"})
        }
        function test_lostFeePreviewIsAnUnknownOutcomeWithoutRetry() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            verify(send.canConfirm)
            // The backend withdraws the confirmation state and reports it.
            fakeBackend.sendFeeReviewJson = ""
            fakeBackend.sendPreparedJson = ""
            unresolved("checking")
            var notice = findChild(view, "sendReviewUnresolved")
            tryVerify(function() { return notice.visible })
            verify(notice.text.indexOf("Unknown outcome") === 0)
            verify(send.reviewBlocked)
            verify(!send.canConfirm)
            verify(!findChild(view, "sendReviewFeeButton").visible)
            verify(!findChild(view, "sendReviewRefusal").visible)
            var check = findChild(view, "sendReviewReconcileButton")
            verify(!check.visible)
            // Even if a stale review value arrived, nothing can be confirmed.
            fakeBackend.sendPreparedJson = JSON.stringify({requestId: "42",
                kind: "public_native_transfer",
                accountId: "aaaaaaaaaaaaaaaa", destinationAccountId: sendRecipientId,
                amountLe16Hex: "00010000000000000000000000000000",
                signingSource: "software", status: "pending"})
            fakeBackend.sendFeeReviewJson = publicReview("1200")
            tryVerify(function() { return send.feeReview !== null })
            verify(!send.canConfirm)
            verify(!findChild(view, "sendReviewFeeButton").visible)
            send.confirmExecution()
            compare(fakeBackend.walletExecutes, 0)
            fakeBackend.sendFeeReviewJson = ""
            fakeBackend.sendPreparedJson = ""

            // Unreadable records or a request still processing: only a
            // status check is offered, never a new preview.
            unresolved("unresolved")
            tryVerify(function() { return check.visible })
            verify(notice.text.indexOf("cannot be reviewed, confirmed or cancelled") >= 0)
            mouseClick(check)
            compare(fakeBackend.reconciles, 1)
            compare(fakeBackend.reconciledRequest, "42")
            compare(fakeBackend.reviews, 0)
            unresolved("executing")
            tryVerify(function() { return notice.text.indexOf("still being processed") >= 0 })
            verify(check.visible)

            unresolved("indeterminate")
            tryVerify(function() { return notice.text.indexOf("Do not resend") >= 0 })
            verify(!check.visible)
            verify(!findChild(view, "sendReviewFeeButton").visible)
            verify(!send.canConfirm)
        }
        function test_reviewControlsReturnOnlyAfterTheJournalShowsNotSent() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            fakeBackend.sendFeeReviewJson = ""
            fakeBackend.sendPreparedJson = ""
            unresolved("checking")
            tryVerify(function() { return send.reviewBlocked })

            // Pending in the journal: the backend restores the prepared
            // request; confirmation still needs a fresh review.
            fakeBackend.sendPreparedJson = JSON.stringify({requestId: "42",
                kind: "public_native_transfer",
                accountId: "aaaaaaaaaaaaaaaa", destinationAccountId: sendRecipientId,
                amountLe16Hex: "00010000000000000000000000000000",
                signingSource: "software", status: "pending"})
            unresolved("restored")
            var review = findChild(view, "sendReviewFeeButton")
            tryVerify(function() { return review.visible })
            verify(review.enabled)
            verify(findChild(view, "sendReviewUnresolved").text.indexOf("sent nothing") >= 0)
            verify(!send.canConfirm)
            clickSendAction(review)
            compare(fakeBackend.reviews, 1)
            fakeBackend.sendReviewUnresolvedJson = ""
            fakeBackend.sendFeeReviewJson = publicReview("1200")
            tryVerify(function() { return send.canConfirm })

            // Not sent but no longer the same request: nothing to review.
            fakeBackend.sendFeeReviewJson = ""
            fakeBackend.sendPreparedJson = ""
            unresolved("ineligible")
            tryVerify(function() {
                return findChild(view, "sendReviewUnresolved").text.indexOf("Prepare it again") >= 0 })
            verify(!findChild(view, "sendReviewFeeButton").visible)
            verify(!send.canConfirm)
        }
        function test_unresolvedRequestOffersNoCancelOrResume() {
            fakeBackend.sendPendingTransactionsJson = JSON.stringify([{requestId: "42",
                accountId: "aaaaaaaaaaaaaaaa", destinationAccountId: sendRecipientId,
                amountLe16Hex: "00010000000000000000000000000000",
                signingSource: "software", status: "pending"}])
            unresolved("unresolved")
            var send = findChild(view, "sendDialog")
            send.accountId = "aaaaaaaaaaaaaaaa"
            send.accountKind = "public"
            send.requestsMode = true   // saved requests live in Requests
            send.open()
            var repeater = findChild(view, "recoveredPendingRepeater")
            tryVerify(function() { return repeater.count === 1 })
            var item = repeater.itemAt(0)
            verify(!findChild(item, "resumePendingButton").visible)
            verify(!findChild(item, "cancelPendingButton").visible)
            unresolved("restored")
            tryVerify(function() { return findChild(item, "cancelPendingButton").visible })
            verify(findChild(item, "resumePendingButton").visible)
        }
        function test_privatePrepareStaleSyncShowsActionableRefusalWithoutFeeOrSubmission() {
            var oldAccounts = fakeBackend.accountsJson
            var oldId = fakeBackend.accountId
            var oldKind = fakeBackend.accountKind
            var source = "aa".repeat(32)
            var recipient = "bb".repeat(32)
            fakeBackend.accountId = source
            fakeBackend.accountKind = "private"
            fakeBackend.accountsJson = JSON.stringify([
                {accountId: source, accountKind: "private", name: "Private account"},
                {accountId: recipient, accountKind: "public", name: "Public account"}])
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            fakeBackend.walletDeshieldingAvailable = true
            var send = findChild(view, "sendDialog")
            try {
                send.accountId = source
                send.accountKind = "private"
                send.open()
                tryCompare(send, "opened", true)
                send.setRecipientChoice("public", "mine")
                var picker = findChild(view, "sendOwnedAccountRepeater")
                tryCompare(picker, "count", 1)
                clickSendAction(picker.itemAt(0))
                findChild(view, "sendAmountField").text = "0.00001"
                var before = fakeBackend.prepareCalls.length
                var reviews = fakeBackend.reviews
                var executions = fakeBackend.walletExecutes
                clickSendAction(findChild(view, "sendPrepareButton"))
                compare(fakeBackend.prepareCalls.length, before + 1)
                fakeBackend.sendError = "Private balance needs syncing. Close this review, select Sync, then try again."
                var error = findChild(view, "sendPreparationError")
                tryVerify(function() { return error.visible })
                compare(error.text, fakeBackend.sendError)
                verify(!send.canConfirm && send.preparedTransaction === null)
                verify(!findChild(view, "sendConfirmButton").visible)
                verify(!findChild(view, "sendReviewFeeButton").visible)
                wait(50)
                compare(fakeBackend.prepareCalls.length, before + 1)
                compare(fakeBackend.reviews, reviews)
                compare(fakeBackend.walletExecutes, executions)
                clickSendAction(findChild(view, "sendCloseButton"))
                tryCompare(send, "opened", false)
            } finally {
                send.close()
                fakeBackend.sendError = ""
                fakeBackend.walletDeshieldingAvailable = false
                fakeBackend.accountsJson = oldAccounts
                fakeBackend.accountId = oldId
                fakeBackend.accountKind = oldKind
            }
        }

        function test_equivalentTransferRefusalIsExplained() {
            var send = findChild(view, "sendDialog")
            send.accountId = "aaaaaaaaaaaaaaaa"
            send.accountKind = "public"
            send.open()
            findChild(view, "sendRecipientField").text = sendRecipientId
            findChild(view, "sendAmountField").text = "256"
            send.reviewing = true
            send.preparationRequested = true
            fakeBackend.sendError = "An identical transfer from this wallet (same sender, recipient and amount) (request 7) was already submitted or has an unknown outcome. Sending it again could pay twice."
            var error = findChild(view, "sendPreparationError")
            tryVerify(function() { return error.visible })
            verify(error.text.indexOf("could pay twice") >= 0)
            verify(send.preparedTransaction === null)
            verify(!send.canConfirm)
            fakeBackend.sendError = ""

            // At review or execution the code is explained, with no override.
            verify(view.executionCodeText("equivalent_transfer_unresolved")
                       .indexOf("could pay twice") >= 0)
            verify(view.executionCodeText("equivalent_transfer_unresolved")
                       .indexOf("stays blocked") >= 0)
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            send.close()
            send = openReviewedSend()
            clickSendAction(findChild(view, "sendConfirmButton"))
            fakeBackend.finishExecute(send.executeAttempt, "refused", "equivalent_transfer_unresolved")
            var outcome = findChild(view, "sendExecuteOutcomeText")
            tryVerify(function() { return outcome.text.indexOf("Not sent.") === 0 })
            verify(outcome.text.indexOf("could pay twice") >= 0)
            verify(outcome.text.indexOf("equivalent_transfer_unresolved") >= 0)
            fakeBackend.sendFeeReviewJson = ""
            fakeBackend.sendReviewError = "review: equivalent_transfer_unresolved"
            var refusal = findChild(view, "sendReviewRefusal")
            tryVerify(function() { return refusal.visible })
            verify(refusal.text.indexOf("could pay twice") >= 0)
            verify(!send.canConfirm)
        }
        // ---- Onboarding and usability (discovery first) ----
        function laidOut(item) { return item.visible && item.width > 0 && item.height > 0 }
        function findText(item, wanted) {
            if (item.text !== undefined && item.text === wanted && item.visible)
                return item
            var kids = item.children
            for (var i = 0; i < kids.length; ++i) {
                var hit = findText(kids[i], wanted)
                if (hit)
                    return hit
            }
            return null
        }

        function clickOnboardingAction(item) {
            var scroll = findChild(view, "onboardingScroll")
            verify(scroll !== null)

            tryVerify(function() {
                return laidOut(item) && scroll.height > 0
            })

            verify(item.enabled)

            // Allow the new page layout to finish polishing
            // before deriving mouse coordinates.
            wait(50)

            var before = item.mapToItem(scroll, 0, 0)

            console.log("onboarding action", item.objectName,
                        "initial y", before.y,
                        "height", item.height,
                        "viewport", scroll.height)

            tryVerify(function() {
                var pos = item.mapToItem(scroll, 0, 0)

                if (pos.y >= 0
                        && pos.y + item.height <= scroll.height)
                    return true

                scroll.contentY = Math.max(
                    0, Math.min(
                        scroll.contentHeight - scroll.height,
                        scroll.contentY + pos.y
                            - (scroll.height - item.height) / 2))

                return false
            })

            wait(50)

            // Selection cards must occupy distinct hit regions.
            // Do not conceal overlapping production controls.
            if (item.objectName === "chooseSharedWallet"
                    || item.objectName === "chooseNamedWallet") {
                var shared = findChild(view, "chooseSharedWallet")
                var named = findChild(view, "chooseNamedWallet")

                if (shared.visible && named.visible) {
                    var a = shared.mapToItem(scroll, 0, 0)
                    var b = named.mapToItem(scroll, 0, 0)

                    console.log("card geometry",
                                "shared", a.y, shared.height,
                                "named", b.y, named.height)

                    verify(a.y + shared.height <= b.y + 1,
                           "Wallet selection cards overlap")
                }
            }

            var visiblePos = item.mapToItem(scroll, 0, 0)

            verify(visiblePos.x >= 0)
            verify(visiblePos.x + item.width <= scroll.width)
            verify(visiblePos.y >= 0)
            verify(visiblePos.y + item.height <= scroll.height)

            mouseClick(item)
        }

        function enterExistingWalletOptions() {
            var primary = findChild(view, "recommendedWalletAction")
            var secondary = findChild(view, "landingSecondaryAction")
            var button = primary.text === "Choose wallet"
                ? primary : secondary
            clickOnboardingAction(button)
            tryCompare(view, "existingWalletOptionsVisible", true)
        }

        function enterCreateWalletOptions() {
            var primary = findChild(view, "recommendedWalletAction")
            var secondary = findChild(view, "landingSecondaryAction")
            var button = primary.text === "Create a wallet"
                ? primary : secondary
            compare(button.text, "Create a wallet")
            clickOnboardingAction(button)
            tryCompare(view, "createKind", "choose")
            tryVerify(function() {
                return findChild(view, "createChoice").visible
            })
        }


        function test_landingRecoveryAndPersistentLabels() {
            fakeBackend.walletState = "uninitialized"
            fakeBackend.savedWalletsJson = "[]"
            fakeBackend.walletDiscoveryState = "ready"
            fakeBackend.sharedWalletState = "absent"
            view.returnToWalletSetup()

            var primary = findChild(view, "recommendedWalletAction")
            var secondary = findChild(view, "landingSecondaryAction")

            compare(primary.text, "Create a wallet")
            compare(secondary.text, "I already have a wallet")
            compare(primary.visualRole, "primary")
            compare(secondary.visualRole, "secondary")
            verify(secondary.enabled)

            enterCreateWalletOptions()
            verify(!findChild(view, "homeImportActions").visible)
            clickOnboardingAction(findChild(view, "createChoiceBack"))
            tryVerify(function() { return view.onboardingLanding })

            enterExistingWalletOptions()
            verify(!findChild(view, "createChoice").visible)
            var restore = findChild(view, "homeRestorePhraseButton")
            var before = fakeBackend.restores
            clickOnboardingAction(restore)
            tryCompare(view, "importMode", "seed")
            compare(fakeBackend.restores, before)

            var label = findChild(view, "label_seedPhrase")
            var phrase = findChild(view, "seedPhrase")
            tryVerify(function() { return label.visible })
            compare(label.text, "Recovery phrase")
            phrase.text = "test words only"
            verify(label.visible)
            phrase.text = ""

            verify(!findChild(view, "label_seedSequencer").visible)

            view.returnToWalletSetup()
            fakeBackend.walletDiscoveryState = "error"
            tryVerify(function() {
                return !primary.visible && !secondary.visible
                    && !restore.visible
            })
            verify(!view.walletMutationAllowed)
            compare(fakeBackend.restores, before)

            fakeBackend.walletDiscoveryState = "ready"
            fakeBackend.walletState = "open"
        }

        function test_onboardingRecommendationPolicy() {
            var shared = {
                id: "default", walletId: "default",
                name: "LEZ Wallet", shared: true,
                walletKey: "a".repeat(64),
                configPath: "/w/config.json",
                storagePath: "/w/storage.json",
                recoveryPending: false
            }

            var named = {
                id: "trip", walletId: "trip",
                name: "Trip", shared: false,
                walletKey: "b".repeat(64),
                configPath: "/w/wallets/trip/config.json",
                storagePath: "/w/wallets/trip/storage.json",
                recoveryPending: false
            }

            fakeBackend.walletState = "configured"
            fakeBackend.sharedWalletState = "available"
            fakeBackend.savedWalletsJson =
                JSON.stringify([named, shared])

            // First launch recommends the shared wallet.
            compare(view.recommendedWallet.walletId, "default")
            verify(!view.recommendSharedCreation)

            // Returning users retain their chosen wallet.
            fakeBackend.preferredWalletKey = named.walletKey
            compare(view.recommendedWallet.walletId, "trip")

            // A missing preference must never select a replacement.
            fakeBackend.savedWalletsJson = JSON.stringify([shared])
            verify(view.preferredWalletMissing)
            compare(view.recommendedWallet, null)
            verify(!view.recommendSharedCreation)

            // Named wallets alone do not displace shared-first setup.
            fakeBackend.preferredWalletKey = ""
            fakeBackend.sharedWalletState = "absent"
            fakeBackend.savedWalletsJson = JSON.stringify([named])
            compare(view.recommendedWallet, null)
            verify(view.recommendSharedCreation)

            // Incomplete shared storage must never be overwritten.
            fakeBackend.sharedWalletState = "incomplete"
            verify(!view.sharedCreationAllowed)
            verify(!view.recommendSharedCreation)

            // Discovery failure blocks all creation and restore actions.
            fakeBackend.sharedWalletState = "absent"
            fakeBackend.walletDiscoveryState = "error"
            compare(view.recommendedWallet, null)
            verify(!view.walletMutationAllowed)
            verify(!view.sharedCreationAllowed)
            verify(!view.recommendSharedCreation)

            // Loading is not equivalent to an empty inventory.
            fakeBackend.walletDiscoveryState = "loading"
            verify(!view.walletMutationAllowed)
            verify(!view.recommendSharedCreation)

            // Pending recovery is not a normal unlock recommendation.
            fakeBackend.walletDiscoveryState = "ready"
            fakeBackend.sharedWalletState = "available"
            shared.recoveryPending = true
            fakeBackend.savedWalletsJson = JSON.stringify([shared])
            compare(view.recommendedWallet, null)
            verify(!view.recommendSharedCreation)

            // Quarantined wallets are never recommended.
            named.restoreState = "incomplete"
            fakeBackend.savedWalletsJson = JSON.stringify([shared, named])
            fakeBackend.preferredWalletKey = named.walletKey
            verify(view.preferredWalletMissing)
            compare(view.recommendedWallet, null)

            // An open session prohibits creation.
            fakeBackend.walletState = "open"
            verify(!view.walletMutationAllowed)
            verify(!view.sharedCreationAllowed)
        }

        function test_onboardingCardSupportsKeyboardNavigation() {
            fakeBackend.walletState = "uninitialized"
            fakeBackend.savedWalletsJson = "[]"
            fakeBackend.walletDiscoveryState = "ready"
            fakeBackend.sharedWalletState = "absent"
            view.returnToWalletSetup()
            enterCreateWalletOptions()

            var shared = findChild(view, "chooseSharedWallet")
            tryVerify(function() { return laidOut(shared) })
            shared.forceActiveFocus()
            verify(shared.activeFocus)
            keyClick(Qt.Key_Space)

            tryCompare(view, "createKind", "shared")

            var back = findChild(view, "sharedCreateBack")
            tryVerify(function() { return laidOut(back) })
            var password = findChild(view, "sharedWalletPassword")
            verify(back.mapToItem(view, 0, 0).y
                < password.mapToItem(view, 0, 0).y)

            password.text = "test-password"
            mouseClick(back)
            compare(password.text, "")
            verify(!findChild(view, "sharedCreateForm").visible)
            fakeBackend.walletState = "open"
        }

        function test_firstLaunchExplainsBothTypesBeforeAskingForAPassword() {
            fakeBackend.walletState = "uninitialized"
            fakeBackend.savedWalletsJson = "[]"
            verify(view.recommendSharedCreation)
            verify(!findChild(view, "sharedCreateForm").visible)
            verify(!findChild(view, "namedCreateForm").visible)
            enterCreateWalletOptions()
            var choice = findChild(view, "createChoice")
            tryVerify(function() { return choice.visible })
            verify(findChild(view, "chooseSharedWallet").visible)
            verify(findChild(view, "chooseNamedWallet").visible)
            // No password is asked for before a type is chosen.
            verify(!findChild(view, "sharedCreateForm").visible)
            verify(!findChild(view, "namedCreateForm").visible)
            verify(!findChild(view, "sharedWalletPassword").visible)
            verify(!findChild(view, "newWalletPassword").visible)
            verify(findChild(view, "createChoiceBack").visible)
            verify(!findChild(view, "homeImportActions").visible)

            var shared = findChild(view, "chooseSharedWallet")
            tryVerify(function() { return laidOut(shared) })
            clickOnboardingAction(shared)
            compare(view.createKind, "shared")
            tryVerify(function() { return findChild(view, "sharedCreateForm").visible })
            verify(!choice.visible)
            verify(!findChild(view, "sharedWalletSequencer").visible)
            var back = findChild(view, "sharedCreateBack")
            tryVerify(function() { return laidOut(back) })
            clickOnboardingAction(back)
            tryVerify(function() { return choice.visible })

            var named = findChild(view, "chooseNamedWallet")
            tryVerify(function() { return laidOut(named) })
            clickOnboardingAction(named)
            compare(view.createKind, "named")
            tryVerify(function() { return findChild(view, "namedCreateForm").visible })
            verify(!findChild(view, "newWalletSequencer").visible)
            verify(!choice.visible)
            fakeBackend.walletState = "open"
        }
        function test_sequencerIsAnAdvancedCreationOption() {
            fakeBackend.walletState = "uninitialized"
            fakeBackend.savedWalletsJson = "[]"
            fakeBackend.sharedCreates = 0
            view.createKind = "shared"
            var form = findChild(view, "sharedCreateForm")
            tryVerify(function() { return form.visible })
            var sequencer = findChild(view, "sharedWalletSequencer")
            var toggle = findChild(view, "sharedAdvancedToggle")
            verify(!sequencer.visible)
            tryVerify(function() { return laidOut(toggle) })
            clickOnboardingAction(toggle)
            tryVerify(function() { return sequencer.visible })
            sequencer.text = "http://127.0.0.1:1"
            // Collapsing discards the hidden value.
            clickOnboardingAction(toggle)
            tryVerify(function() { return !sequencer.visible })
            compare(sequencer.text, "")
            findChild(view, "sharedWalletPassword").text = "test-shared-pass"
            findChild(view, "sharedWalletPasswordConfirm").text = "test-shared-pass"
            var create = findChild(view, "createSharedWalletButton")
            tryVerify(function() { return laidOut(create) })
            clickOnboardingAction(create)
            compare(findChild(view, "sharedWalletPassword").text, "")
            compare(findChild(view, "sharedWalletPasswordConfirm").text, "")
            // Operation-specific progress, not a generic busy message.
            compare(findChild(view, "operationOverlayLabel").text, "Creating the default Field wallet…")
            verify(findChild(view, "operationOverlayDetail").text.indexOf("recovery phrase") >= 0)
            tryCompare(fakeBackend, "sharedCreates", 1)
            verify(fakeBackend.sharedCreatePasswordForwarded)
            compare(fakeBackend.sharedCreateSequencer, "")
            fakeBackend.walletState = "open"
        }
        function test_discoveredWalletsComeFirstGroupedByStorage() {
            fakeBackend.walletState = "configured"
            fakeBackend.savedWalletsJson = JSON.stringify([
                {walletId: "trip", id: "trip", name: "trip", shared: false,
                 accountId: "a1".repeat(32), accountKind: "private",
                 configPath: "/w/wallets/trip/config.json", storagePath: "/w/wallets/trip/storage.json"},
                {walletId: "default", id: "default", name: "LEZ Wallet", shared: true,
                 accountId: "b2".repeat(32), accountKind: "public",
                 configPath: "/w/config.json", storagePath: "/w/storage.json"}])
            fakeBackend.sharedWalletState = "available"
            enterExistingWalletOptions()
            compare(view.sharedWallets.length, 1)
            compare(view.namedWallets.length, 1)
            var shared = findChild(view, "sharedWalletsHeading")
            var named = findChild(view, "namedWalletsHeading")
            tryVerify(function() { return laidOut(shared) && laidOut(named) })
            var sharedRow = null, namedRow = null
            tryVerify(function() {
                sharedRow = findChild(view, "walletName_default")
                namedRow = findChild(view, "walletName_trip")
                return sharedRow !== null && namedRow !== null
            })
            // The shared section comes before the separate-storage section,
            // although the backend listed the named wallet first.
            function y(item) { return item.mapToItem(view, 0, 0).y }
            tryVerify(function() {
                return y(shared) < y(sharedRow) && y(sharedRow) < y(named) && y(named) < y(namedRow)
            })
            function verifyWalletPrivacy(item) {
                if (typeof item.text === "string") {
                    verify(item.text.indexOf("a1a1a1a1") === -1)
                    verify(item.text.indexOf("b2b2b2b2") === -1)
                    verify(item.text.indexOf(" account · ") === -1)
                    verify(item.text.indexOf("Copy") === -1)
                }
                var children = item.children || []
                for (var i = 0; i < children.length; ++i)
                    verifyWalletPrivacy(children[i])
            }

            var sharedInfo = findChild(view, "walletInfo_default")
            var namedInfo = findChild(view, "walletInfo_trip")
            verify(sharedInfo !== null)
            verify(namedInfo !== null)
            compare(view.sharedWallets[0].accountId, "b2".repeat(32))
            compare(view.namedWallets[0].accountId, "a1".repeat(32))
            verifyWalletPrivacy(sharedInfo)
            verifyWalletPrivacy(namedInfo)

            verify(!findChild(view, "createChoice").visible)

            // Separate wallets only, no shared wallet yet: the list still comes
            // first, and creating offers both types.
            fakeBackend.walletState = "uninitialized"
            fakeBackend.sharedWalletState = "absent"
            fakeBackend.savedWalletsJson = JSON.stringify([
                {walletId: "trip", id: "trip", name: "trip", shared: false,
                 configPath: "/w/wallets/trip/config.json", storagePath: "/w/wallets/trip/storage.json"}])
            var chooser = findChild(view, "walletChooser")
            tryVerify(function() { return chooser.visible })
            verify(!shared.visible)
            verify(!findChild(view, "createChoice").visible)
            var create = findChild(view, "homeCreateWalletButton")
            tryVerify(function() { return laidOut(create) })
            clickOnboardingAction(create)
            compare(view.createKind, "choose")
            tryVerify(function() { return findChild(view, "createChoice").visible })
            verify(!chooser.visible)
            var back = findChild(view, "createChoiceBack")
            tryVerify(function() { return laidOut(back) })
            clickOnboardingAction(back)
            tryVerify(function() { return chooser.visible })

            // Configured named-only wallets must also offer shared creation.
            fakeBackend.walletState = "configured"
            verify(view.sharedCreationAllowed)
            tryVerify(function() { return laidOut(create) })
            clickOnboardingAction(create)
            compare(view.createKind, "choose")
            tryVerify(function() {
                return laidOut(findChild(view, "chooseSharedWallet"))
            })
            clickOnboardingAction(findChild(view, "chooseSharedWallet"))
            compare(view.createKind, "shared")
            tryVerify(function() {
                return laidOut(findChild(view, "sharedCreateForm"))
            })
            view.resetCreateFlow()

            fakeBackend.savedWalletsJson = "[]"
            fakeBackend.walletState = "open"
        }
        function test_openingFilesAndRestoringAPhraseAreSeparate() {
            fakeBackend.walletState = "uninitialized"
            fakeBackend.savedWalletsJson = "[]"
            enterExistingWalletOptions()
            var open = findChild(view, "homeOpenFilesButton")
            var restore = findChild(view, "homeRestorePhraseButton")
            tryVerify(function() { return laidOut(open) && laidOut(restore) })
            clickOnboardingAction(open)
            compare(view.importMode, "files")
            verify(!findChild(view, "seedPhrase").visible)
            var guide = findChild(view, "walletMigrationGuide")
            verify(guide.visible)
            verify(guide.text.indexOf("offline wallet migration guide") >= 0)
            verify(guide.text.indexOf("does not open another application's vault in place") >= 0)
            compare(fakeBackend.opens, 0)
            clickOnboardingAction(findChild(view, "fileImportBack"))
            compare(view.importMode, "")
            verify(view.existingWalletOptionsVisible)
            tryVerify(function() { return laidOut(restore) })
            clickOnboardingAction(restore)
            compare(view.importMode, "seed")
            tryVerify(function() { return findChild(view, "seedPhrase").visible })
            verify(!findChild(view, "seedSequencer").visible)
            clickOnboardingAction(findChild(view, "seedImportBack"))
            compare(view.importMode, "")
            verify(view.existingWalletOptionsVisible)
            fakeBackend.walletState = "open"
        }
        // ---- Unlock against an asynchronous replica ----
        function openUnlock() {
            fakeBackend.walletState = "configured"
            view.promptWalletUnlock("/test/config.json", "/test/storage.json", "Test")
            var dialog = findChild(view, "unlockWalletDialog")
            tryCompare(dialog, "opened", true)
            return dialog
        }
        function submitUnlock(text) {
            findChild(view, "unlockPassword").text = text
            mouseClick(findChild(view, "unlockWalletButton"))
        }
        function test_unlockDelayedSuccessClosesOnlyAfterConfirmation() {
            var dialog = openUnlock()
            var field = findChild(view, "unlockPassword")
            submitUnlock("test-unlock-phrase")
            // Dispatched once; password cleared at once; still pending.
            compare(fakeBackend.openAttempts, 1)
            verify(fakeBackend.unlockPasswordForwarded)
            compare(field.text, "")
            verify(dialog.pending)
            verify(findChild(view, "unlockProgress").visible)
            verify(!findChild(view, "unlockWalletButton").enabled)
            wait(150)
            verify(dialog.opened)
            fakeBackend.finishOpen(true, "")
            tryCompare(dialog, "opened", false)
            verify(!dialog.pending)
            compare(fakeBackend.walletState, "open")
        }
        function test_unlockDelayedFailureStaysOpenWithInlineError() {
            var dialog = openUnlock()
            var error = findChild(view, "unlockError")
            submitUnlock("test-wrong-phrase")
            wait(150)
            verify(dialog.opened)
            verify(!error.visible)
            fakeBackend.finishOpen(false, "wallet_open_failed")
            tryVerify(function() { return error.visible })
            verify(error.text.indexOf("did not open") >= 0)
            verify(dialog.opened)
            verify(!dialog.pending)
            compare(findChild(view, "unlockPassword").text, "")
            verify(findChild(view, "unlockWalletButton").enabled)
            dialog.close()
        }
        function test_unlockRepeatedIdenticalErrorsAreEachReported() {
            var dialog = openUnlock()
            var error = findChild(view, "unlockError")
            submitUnlock("test-wrong-phrase")
            fakeBackend.finishOpen(false, "wallet_open_failed")
            tryVerify(function() { return error.visible })
            // Same failure again: the new attempt shows progress, hides the
            // old message, and reports its own outcome when it arrives.
            submitUnlock("test-wrong-phrase")
            compare(fakeBackend.openAttempts, 2)
            verify(dialog.pending)
            verify(!error.visible)
            fakeBackend.finishOpen(false, "wallet_open_failed")
            tryVerify(function() { return !dialog.pending && error.visible })
            verify(error.text.indexOf("did not open") >= 0)
            dialog.close()
        }
        function test_unlockIgnoresStaleErrorsAndOutcomes() {
            // A wallet error from earlier, and an outcome of another attempt,
            // are present before this attempt; neither may resolve it.
            fakeBackend.walletError = "open: wallet_open_failed"
            fakeBackend.walletOpenOutcome = JSON.stringify(
                {attempt: "someone-else", ok: false, code: "wallet_open_failed"})
            var dialog = openUnlock()
            submitUnlock("test-unlock-phrase")
            wait(150)
            verify(dialog.pending)
            verify(!findChild(view, "unlockError").visible)
            fakeBackend.walletOpenOutcome = JSON.stringify(
                {attempt: "unlock-0-stale", ok: true, code: ""})
            wait(50)
            verify(dialog.pending)
            verify(dialog.opened)
            fakeBackend.finishOpen(true, "")
            tryCompare(dialog, "opened", false)
        }
        function test_unlockPreventsDuplicateRequests() {
            var dialog = openUnlock()
            submitUnlock("test-unlock-phrase")
            // Enter and a second click while pending dispatch nothing.
            findChild(view, "unlockPassword").accepted()
            dialog.submit()
            mouseClick(findChild(view, "unlockWalletButton"))
            compare(fakeBackend.openAttempts, 1)
            compare(fakeBackend.pendingOpens.length, 1)
            fakeBackend.finishOpen(true, "")
            tryCompare(dialog, "opened", false)
        }
        function test_unlockRetryAfterFailureSucceeds() {
            var dialog = openUnlock()
            submitUnlock("test-wrong-phrase")
            fakeBackend.finishOpen(false, "wallet_open_failed")
            tryVerify(function() { return findChild(view, "unlockError").visible })
            submitUnlock("test-unlock-phrase")
            verify(fakeBackend.unlockPasswordForwarded)
            verify(!findChild(view, "unlockError").visible)
            fakeBackend.finishOpen(true, "")
            tryCompare(dialog, "opened", false)
            compare(dialog.errorText, "")
        }
        function test_unlockCannotBeDismissedWhilePendingThenOpensWallet() {
            fakeBackend.savedWalletsJson = JSON.stringify([
                {walletId: "default", id: "default", name: "Test", shared: true,
                 configPath: "/test/config.json", storagePath: "/test/storage.json"}])
            view.walletHomeVisible = true
            var dialog = openUnlock()
            var cancel = findChild(view, "unlockCancelButton")
            verify(cancel.enabled)
            submitUnlock("test-unlock-phrase")
            verify(dialog.pending)
            verify(!cancel.enabled)
            // Cancel, Escape and a click outside the dialog all leave it open.
            mouseClick(cancel)
            keyClick(Qt.Key_Escape)
            mouseClick(view, 5, 5)
            wait(150)
            verify(dialog.opened)
            verify(dialog.pending)
            compare(fakeBackend.openAttempts, 1)
            // Delayed success: closes and shows the opened wallet.
            fakeBackend.finishOpen(true, "")
            tryCompare(dialog, "opened", false)
            verify(!view.walletHomeVisible)
            compare(view.walletState, "open")
            compare(view.currentWalletLabel, "Test")
            // The lifecycle lock now applies to creating or importing another.
            verify(view.walletLifecycleLocked)
            fakeBackend.savedWalletsJson = "[]"
        }
        function test_unlockCancelReturnsAfterFailure() {
            var dialog = openUnlock()
            var cancel = findChild(view, "unlockCancelButton")
            submitUnlock("test-wrong-phrase")
            verify(!cancel.enabled)
            fakeBackend.finishOpen(false, "wallet_open_failed")
            tryVerify(function() { return cancel.enabled })
            verify(findChild(view, "unlockWalletButton").enabled)
            mouseClick(cancel)
            tryCompare(dialog, "opened", false)
            // Escape works again too.
            dialog = openUnlock()
            keyClick(Qt.Key_Escape)
            tryCompare(dialog, "opened", false)
        }
        function test_activeWalletAndAccountAreIdentified() {
            fakeBackend.walletState = "open"
            fakeBackend.savedWalletsJson = JSON.stringify([
                {walletId: "default", id: "default", name: "Everyday", shared: true,
                 configPath: "/test/config.json", storagePath: "/test/storage.json"}])
            tryCompare(view, "currentWalletLabel", "Everyday")
            compare(findChild(view, "activeWalletLabel"), null)
            // The full name, with the chevron as its own fixed glyph.
            compare(findChild(view, "accountSelector").text, view.selectedAccountName())
            compare(findChild(view, "accountSelectorName").text, view.selectedAccountName())
            compare(findChild(view, "accountSelectorChevron").text, "▾")
            var picker = findChild(view, "accountSelector")
            tryVerify(function() {
                return picker.width > 0 &&
                    picker.width < findChild(view, "accountSummaryPanel").width / 2
            })
            verify(findText(findChild(view, "activeWalletSelector"), "Wallet · Everyday  ▾") !== null)
            fakeBackend.savedWalletsJson = "[]"
        }
        function test_restartIsExplainedBeforeSwitchingWallets() {
            fakeBackend.walletState = "open"
            fakeBackend.savedWalletsJson = JSON.stringify([
                {walletId: "default", id: "default", name: "LEZ Wallet", shared: true,
                 configPath: "/test/config.json", storagePath: "/test/storage.json"},
                {walletId: "trip", id: "trip", name: "trip", shared: false,
                 configPath: "/w/wallets/trip/config.json", storagePath: "/w/wallets/trip/storage.json"}])
            view.walletHomeVisible = true
            var explanation = findChild(view, "walletSwitchExplanation")
            tryVerify(function() { return explanation.visible })
            verify(explanation.text.indexOf("restart Basecamp") >= 0)
            var opensBefore = fakeBackend.opens
            view.requestWalletOpen(view.namedWallets[0])
            verify(view.walletHomeNotice.indexOf("restart Basecamp") >= 0)
            tryCompare(explanation, "text", view.walletHomeNotice)
            verify(!findChild(view, "walletHomeNotice").visible)
            verify(!findChild(view, "unlockWalletDialog").opened)
            compare(fakeBackend.opens, opensBefore)
            fakeBackend.savedWalletsJson = "[]"
        }
        function test_keycardConnectionIsHiddenInEveryHost() {
            // No host detection: the entry is off by default everywhere, and
            // the Keycard screens remain for a future integration.
            compare(view.hostedInBasecamp, undefined)
            fakeBackend.walletState = "configured"
            fakeBackend.savedWalletsJson = '[{"id":"default","name":"LEZ Wallet","shared":true,"configPath":"/c","storagePath":"/s"}]'
            enterExistingWalletOptions()
            var keycard = findChild(view, "keycardConnectButton")
            tryVerify(function() { return laidOut(findChild(view, "homeOpenFilesButton")) })
            verify(!keycard.visible)
            view.keycardActionsEnabled = true
            tryVerify(function() { return keycard.visible })
            view.keycardActionsEnabled = false
            tryVerify(function() { return !keycard.visible })
            fakeBackend.savedWalletsJson = "[]"
            fakeBackend.walletState = "open"
        }
        function test_sendRemainsSendWhenNetworkUnavailable() {
            verify(!view.submissionEnabled)
            compare(findChild(view, "sendButtonLabel").text, "Send")
            compare(findText(view, "Connections"), null)
            compare(findText(view, "Settings"), null)
        }

        function test_passwordConfirmationIsRequiredToCreateOrRestore() {
            fakeBackend.walletState = "uninitialized"
            fakeBackend.savedWalletsJson = "[]"
            fakeBackend.sharedCreates = 0
            var creates = fakeBackend.namedCreates
            var restores = fakeBackend.restores
            // Shared wallet.
            view.createKind = "shared"
            tryVerify(function() { return findChild(view, "sharedCreateForm").visible })
            findChild(view, "sharedWalletPassword").text = "test-shared-pass"
            findChild(view, "sharedWalletPasswordConfirm").text = "test-shared-pas"
            tryVerify(function() { return findChild(view, "sharedWalletPasswordConfirmMismatch").visible })
            var shared = findChild(view, "createSharedWalletButton")
            tryVerify(function() { return laidOut(shared) })
            mouseClick(shared)
            wait(100)
            compare(fakeBackend.sharedCreates, 0)
            compare(findChild(view, "sharedWalletPassword").text, "test-shared-pass")
            findChild(view, "sharedWalletPassword").text = ""
            findChild(view, "sharedWalletPasswordConfirm").text = ""
            view.resetCreateFlow()
            // Separate wallet.
            fakeBackend.walletState = "configured"
            fakeBackend.savedWalletsJson = '[{"id":"default","name":"LEZ Wallet","shared":true,"configPath":"/c","storagePath":"/s"}]'
            view.createKind = "named"
            view.showCreateAnother = true
            var button = findChild(view, "createNamedWalletButton")
            tryVerify(function() { return button.visible })
            findChild(view, "newWalletName").text = "fresh"
            findChild(view, "newWalletPassword").text = "test-create-pass"
            findChild(view, "newWalletPasswordConfirm").text = "different"
            verify(!button.canCreate)
            verify(findChild(view, "newWalletPasswordConfirmMismatch").visible)
            findChild(view, "newWalletPasswordConfirm").text = "test-create-pass"
            verify(button.canCreate)
            findChild(view, "newWalletName").text = ""
            findChild(view, "newWalletPassword").text = ""
            findChild(view, "newWalletPasswordConfirm").text = ""
            view.resetCreateFlow()
            // Restore.
            view.importMode = "seed"
            var restore = findChild(view, "seedImportButton")
            tryVerify(function() { return restore.visible })
            findChild(view, "seedWalletName").text = "restoretest"
            findChild(view, "seedPhrase").text = "test seed words only"
            findChild(view, "seedPassword").text = "test-restore-pass"
            findChild(view, "seedPasswordConfirm").text = ""
            verify(!restore.canImport)
            findChild(view, "seedPasswordConfirm").text = "test-restore-pas"
            verify(!restore.canImport)
            verify(findChild(view, "seedPasswordConfirmMismatch").visible)
            compare(fakeBackend.namedCreates, creates)
            compare(fakeBackend.restores, restores)
            findChild(view, "seedWalletName").text = ""
            findChild(view, "seedPhrase").text = ""
            findChild(view, "seedPassword").text = ""
            findChild(view, "seedPasswordConfirm").text = ""
            view.importMode = ""
            fakeBackend.savedWalletsJson = "[]"
            fakeBackend.walletState = "open"
        }
    }
}
