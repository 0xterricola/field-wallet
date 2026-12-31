import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQml.Models

Rectangle {
    id: root
    focus: true
    implicitWidth: 900
    implicitHeight: 620
    color: fieldTheme.background

    // Semantic color tokens. Fallback values derived from the Basecamp
    // "Field" theme (terricola.field); the app ships them itself and never
    // changes or requires the user's Basecamp theme.
    QtObject {
        id: fieldTheme
        // Surfaces (navy)
        readonly property color background: "#060B15"
        readonly property color dialog: "#0A1525"
        readonly property color surface: "#101D2E"
        readonly property color surfaceTranslucent: "#D9101D2E"
        readonly property color surfaceRaised: "#13243B"
        readonly property color inset: "#080F1B"
        readonly property color muted: "#172C43"
        readonly property color hover: "#203850"
        readonly property color pressed: "#172C43"
        readonly property color selection: "#304965"
        readonly property color scrim: "#CC020606"
        // Lines
        readonly property color border: "#2C4560"
        readonly property color borderStrong: "#3A5873"
        readonly property color borderInteractive: "#547C9C"
        readonly property color focus: "#52D2F1"
        // Text
        readonly property color text: "#E6F3FA"
        readonly property color textSecondary: "#B7CDDE"
        readonly property color textTertiary: "#93ABC3"
        readonly property color textMuted: "#879CB6"
        readonly property color disabled: "#52677D"
        // Primary action: cyan with dark text
        readonly property color accent: "#52D2F1"
        readonly property color accentHover: "#83E4FA"
        readonly property color accentPressed: "#2AA6C9"
        readonly property color textOnAccent: "#060B15"
        readonly property color accentSoft: "#2652D2F1"
        readonly property color accentBorder: "#8052D2F1"
        // Status
        readonly property color success: "#4FE3C8"
        readonly property color successSoft: "#1A4FE3C8"
        readonly property color warning: "#F2CB85"
        readonly property color warningBorder: "#66F2CB85"
        readonly property color warningSoft: "#1AF2CB85"
        readonly property color error: "#F281A0"
        readonly property color errorHover: "#FFA5BA"
        readonly property color errorPressed: "#D96185"
        readonly property color errorBorder: "#66F281A0"
        readonly property color errorSoft: "#1AF281A0"
        readonly property color notification: "#9A80F0"
        readonly property color notificationSoft: "#269A80F0"
    }



    readonly property var backend: logos ? logos.module("field_wallet_ui") : null
    property bool walletHomeVisible: false
    property string walletHomeNotice: ""
    // LEZ keeps one wallet open per session and cannot close it, so while the
    // backend reports an open wallet, creating or importing another needs a
    // restart. The core refuses these anyway; the UI must not offer them.
    readonly property bool walletLifecycleLocked: walletState === "open"
    readonly property string walletRestartNotice:
        "A wallet is open in this session, and LEZ cannot close it. Restart Field Wallet "
        + "(in Basecamp, restart Basecamp) to create, import or open another wallet."

    readonly property bool walletHomeMode:
        walletState === "configured"
        || walletHomeVisible

    // Onboarding: discovered wallets first, then the two creation types.
    // createKind: "" (nothing chosen), "choose" (show both types),
    // "shared" is the historical marker for the Field-owned default; "named" for named Field storage.
    property string createKind: ""
    property bool creationFromChoice: false
    property bool advancedCreateOptions: false
    readonly property bool setupState:
        walletState === "uninitialized" || walletState === "incomplete"
    readonly property bool chooserMode: walletHomeMode || setupState
    readonly property var sharedWallets:
        savedWallets.filter(function(w) { return !!w && w.shared === true })
    readonly property var namedWallets:
        savedWallets.filter(function(w) { return !!w && w.shared !== true })
    readonly property bool sharedWalletExists: sharedWallets.length > 0
    property bool existingWalletOptionsVisible: false

    readonly property string walletDiscoveryState:
        backend && backend.walletDiscoveryState
            ? backend.walletDiscoveryState : "loading"

    readonly property string sharedWalletState:
        backend && backend.sharedWalletState
            ? backend.sharedWalletState : "error"

    readonly property string preferredWalletKey:
        backend && backend.preferredWalletKey
            ? backend.preferredWalletKey : ""

    readonly property bool discoveryReady:
        walletDiscoveryState === "ready"

    readonly property bool walletMutationAllowed:
        discoveryReady && !walletLifecycleLocked

    readonly property bool sharedCreationAllowed:
        discoveryReady
        && sharedWalletState === "absent"
        && !sharedWalletExists
        && !walletLifecycleLocked

    function isRecommendableWallet(wallet) {
        return !!wallet
            && !!wallet.configPath
            && !!wallet.storagePath
            && wallet.recoveryPending === false
            && !wallet.restoreState
    }

    readonly property var preferredWallet: {
        if (!discoveryReady || preferredWalletKey.length === 0)
            return null

        for (var i = 0; i < savedWallets.length; ++i) {
            var wallet = savedWallets[i]
            if (wallet.walletKey === preferredWalletKey
                    && isRecommendableWallet(wallet))
                return wallet
        }
        return null
    }

    readonly property bool preferredWalletMissing:
        discoveryReady
        && preferredWalletKey.length > 0
        && preferredWallet === null

    readonly property var recommendedWallet: {
        if (!discoveryReady)
            return null

        if (preferredWalletKey.length > 0)
            return preferredWallet

        if (sharedWalletState === "available"
                && sharedWallets.length === 1
                && isRecommendableWallet(sharedWallets[0]))
            return sharedWallets[0]

        return null
    }

    readonly property bool recommendSharedCreation:
        sharedCreationAllowed
        && preferredWalletKey.length === 0

    readonly property bool onboardingLanding:
        chooserMode
        && !walletLifecycleLocked
        && !existingWalletOptionsVisible
        && !showCreateAnother
        && !showKeycardConnect
        && importMode.length === 0
        && createKind.length === 0

    readonly property bool showCreateChoice:
        discoveryReady
        && !walletLifecycleLocked
        && chooserMode
        && !showCreateAnother
        && !showKeycardConnect
        && importMode.length === 0
        && createKind === "choose"

    readonly property string walletSwitchExplanation:
        "Only one wallet can be open per session. Restart Field Wallet "
        + "(in Basecamp, restart Basecamp) to switch, create, open or recover another wallet."

    // Keycard connection is not supported by this build in any host: the
    // field_wallet core's keycard_available() always reports no card until its
    // hardware integration is ported. The connection entry stays hidden; the
    // Keycard screens and backend calls are kept for that integration.
    property bool keycardActionsEnabled: false
    // A created, restored or opened wallet ends any creation flow.
    onWalletStateChanged: {
        walletMenu.close()
        if (walletState !== "open") {
            emptyRequestsDialog.close()
            emptyDraftsDialog.close()
        }
        if (!setupState && walletState !== "configured")
            resetCreateFlow()
    }

    // Creation and restore need the password twice, matching.
    function passwordsMatch(password, confirmation) {
        return password.length > 0 && password === confirmation
    }

    function returnToWalletSetup() {
        walletMenu.close()
        resetCreateFlow()
        importMode = ""
        showKeycardConnect = false
        walletHomeNotice = ""
        existingWalletOptionsVisible = false
        walletHomeVisible = true
    }

    function resetCreateFlow() {
        creationFromChoice = false
        createKind = ""
        advancedCreateOptions = false
        showCreateAnother = false
    }

    function returnFromCreateForm() {
        var fromChoice = creationFromChoice
        resetCreateFlow()
        if (fromChoice && walletMutationAllowed)
            createKind = "choose"
    }

    function activeWalletShared() {
        for (var i = 0; i < savedWallets.length; ++i) {
            if (walletMatches(savedWallets[i]))
                return savedWallets[i].shared === true
        }
        return false
    }

    // Message for one unlock attempt's outcome code (from walletOpenOutcome).
    function unlockErrorText(code) {
        var raw = code || "unknown error"
        if (raw === "wallet_relocation_required")
            return "This wallet must be moved into Field's managed storage first. Quit Basecamp and follow the offline wallet migration guide."
        if (raw === "wallet_open_failed")
            return "That password did not open this wallet. Check it and try again. "
                + "Leave it empty only for an older unencrypted wallet."
        if (raw === "wallet_in_use")
            return "This wallet is in use by another Field Wallet process. Close it, then try again."
        if (raw === "wallet_open_elsewhere")
            return "Field's wallet session could not be opened safely. Restart Basecamp, then try again."
        if (raw === "account_busy")
            return "Field is still loading accounts. Wait a moment, then try again."
        return "Field could not open this wallet (" + raw + "). Check the password and try again."
    }

    property int unlockAttemptCounter: 0
    readonly property string currentWalletLabel:
        activeWalletName()

    readonly property var approvalTransactions:
        parseSavedWallets(
            backend && backend.approvalTransactionsJson
                ? backend.approvalTransactionsJson
                : "[]")

    function validProviderApprovalId(id) {
        return typeof id === "string"
            && /^[1-9][0-9]{0,19}$/.test(id)
            && (id.length < 20 || id <= "18446744073709551615")
    }

    // A wallet-wide badge preserves attention across accounts; review and
    // rejection are scoped to the active signer, never another account.
    readonly property var allAppApprovalRecords: approvalTransactions.filter(function(r) {
        return !!r && r.walletToken !== true && validProviderApprovalId(r.requestId)
    })
    function requestMatchesAccount(r,id,kind) {
        return !!r && typeof r.accountId === "string" && !!id &&
            r.accountId.toLowerCase() === id.toLowerCase() &&
            (r.accountKind || r.kind) === kind && (kind === "public" || kind === "private")
    }
    readonly property var appApprovalRecords: allAppApprovalRecords.filter(function(r) {
        return requestMatchesAccount(r,liveAccountId,liveAccountKind)
    })
    readonly property var otherAppRequestAccounts: accounts.reduce(function(groups,a) {
        if (!a || !a.accountId || requestMatchesAccount(a,liveAccountId,liveAccountKind)) return groups
        var count=allAppApprovalRecords.filter(function(r){return requestMatchesAccount(r,a.accountId,a.accountKind)}).length
        if (count) groups.push({accountId:a.accountId,accountKind:a.accountKind,count:count,
            name:safeAppIdentity(a.name || (a.accountKind === "private" ? "Private account" : "Public account"))})
        return groups
    },[])
    readonly property int otherAppRequestCount: allAppApprovalRecords.length-appApprovalRecords.length
    readonly property int unknownAppRequestCount: Math.max(0,otherAppRequestCount-otherAppRequestAccounts.reduce(function(sum,a){return sum+a.count},0))
    readonly property var walletProgramDrafts: approvalTransactions.filter(function(r) {
        return !!r && r.walletToken === true && validProviderApprovalId(r.requestId)
            && String(r.accountId).toLowerCase() === liveAccountId.toLowerCase()
            && r.accountKind === liveAccountKind
    })
    // Continuation from a saved receive-link draft may switch to the public
    // payer only after the user clicks Continue. The exact persisted draft
    // must still match after normal account loading; no fee is approved here.
    property var receivePayerHandoff: null
    function receivePayerDraftMatches(h,r) {
        return !!h && !!r && r.requestId === h.requestId && validProviderApprovalId(r.requestId)
            && r.walletToken === true && r.type === "public_program_proposal"
            && r.moduleName === "Field Wallet" && r.moduleInstance === ""
            && r.tokenRoute === "private_token_receive_link_v1" && r.initializationPrivacyLink === true
            && r.accountId === h.payer && r.accountKind === "public" && h.payer !== h.holder
            && r.tokenPrivateRecipient === h.holder && r.tokenDefinition === h.definition
            && r.zoneId === h.zone && h.zone === "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"
            && r.publicProgramId === h.program && h.program === "d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
            && r.instructionBytes === 33 && !!r.effectPreview && r.effectPreview.instructionHex === "01" + h.definition
            && accounts.some(function(a){return a.accountId===h.payer && a.accountKind==="public"})
            && accounts.some(function(a){return a.accountId===h.holder && a.accountKind==="private"})
    }
    function continueReceivePayerDraft(h) {
        if (!h || !accountControlsEnabled || !accountsLoaded || backgroundSyncBusy || privacyMode
            || liveAccountId !== h.holder || liveAccountKind !== "private"
            || storagePath !== h.storage || !zoneBinding || zoneBinding.pendingReopen !== false
            || zoneBinding.zoneId !== h.zone
            || !approvalTransactions.some(function(r){return receivePayerDraftMatches(h,r)})) return
        receivePayerHandoff = h
        receivePayerHandoffTimer.ticks = 0
        receivePayerHandoffTimer.restart()
        selectDashboardAccount(h.payer)
    }
    Timer {
        id: receivePayerHandoffTimer
        interval: 100
        repeat: true
        property int ticks: 0
        onTriggered: {
            var h = root.receivePayerHandoff
            if (!h || ++ticks > 150 || root.walletState !== "open" || root.privacyMode
                || root.storagePath !== h.storage || !root.zoneBinding || root.zoneBinding.pendingReopen !== false
                || root.zoneBinding.zoneId !== h.zone
                || (root.liveAccountId !== h.holder && root.liveAccountId !== h.payer)) {
                root.receivePayerHandoff = null;stop();return
            }
            if (root.liveAccountId !== h.payer || root.liveAccountKind !== "public"
                || root.dashboardEntryHolding || root.operationPending || root.tokenDialogVisibleForReceiveHandoff)
                return
            // If the user starts another action after the switch, the saved
            // draft stays in Drafts rather than opening over their new workflow.
            if (root.foregroundActive) {
                root.receivePayerHandoff = null;stop();return
            }
            if (!root.pendingListsAvailable || root.backgroundSyncBusy || root.approvalError.length || root.approvalBusy)
                return
            if (!root.walletProgramDrafts.some(function(r){return root.receivePayerDraftMatches(h,r)}))
                return
            root.receivePayerHandoff = null
            stop()
            root.openWalletProgramDraft(h.requestId)
        }
    }
    // The popup must have completely closed before the payer's review opens.
    readonly property bool tokenDialogVisibleForReceiveHandoff: tokenDialog.visible || tokenDialog.opened
    property string selectedApprovalRequestId: ""
    readonly property var activeApproval:
        approvalTransactions.find(function(r) {
            return !!r && validProviderApprovalId(r.requestId) && r.requestId === selectedApprovalRequestId
                && (r.walletToken === true ? walletProgramDrafts.some(function(d) { return d.requestId === r.requestId })
                    : requestMatchesAccount(r,liveAccountId,liveAccountKind))
        }) || appApprovalRecords[0] || walletProgramDrafts[0] || null
    readonly property bool walletTokenApproval: !!activeApproval && activeApproval.walletToken === true
    // Token and ATA programs have different instruction discriminants.
    // In particular ATA Transfer starts with 01, just like direct token
    // InitializeHolding. Use the saved typed route before inspecting bytes.
    function walletTokenIsInitialization(record) {
        if (!record || record.walletToken !== true) return false
        var route = String(record.tokenRoute || "")
        if (route === "public_associated_token_v1")
            return record.associatedOperation === "initialize"
        if (route === "private_token_initialize_v1" || route === "private_token_receive_link_v1")
            return true
        if (route !== "") return false
        // Legacy direct-token proposals have no typed route. Match the exact
        // initialization instruction, including its definition, not a prefix.
        return /^[0-9a-f]{64}$/.test(record.tokenDefinition || "") &&
            !!record.effectPreview &&
            record.effectPreview.instructionHex === "01" + record.tokenDefinition
    }
    readonly property bool walletTokenInitialization: walletTokenIsInitialization(activeApproval)
    property string walletFeeEntryKey: ""
    property int walletRegistryAttempts: 0
    property double walletRegistryDeadline: 0
    property bool walletRegistryRetryPending: false
    property string walletFeeAutoPendingKey: ""
    property string walletFeeAttemptKey: ""
    property string programReviewOperation: "registry"
    function reviewProgramFee() {
        if (!approvalVisible || !activeApproval || !backend || approvalBusy ||
                programSourceVerifying || approvalStatusUncertain || backgroundSyncBusy) return
        programReviewOperation = "fee"
        if (ownedPrivateTokenApproval)
            backend.reviewOwnedPrivateTokenFee(String(activeApproval.requestId), programFeeBuffer)
        else backend.reviewApprovalProgramFee(String(activeApproval.requestId), programFeeBuffer)
    }
    function checkWalletProgramFee() {
        if (!approvalVisible || !walletTokenApproval || !backend || !activeApproval || approvalBusy || programSourceVerifying || approvalStatusUncertain || backgroundSyncBusy)
            return
        if (programExecutionAvailable) {
            walletFeeAutoPendingKey = ""
            walletFeeAttemptKey = providerApprovalKey
            reviewProgramFee()
        } else if (programVerificationPossible) {
            walletFeeAttemptKey = providerApprovalKey
            walletRegistryAttempts = 1
            walletRegistryDeadline = Date.now() + 240000
            walletRegistryRetryPending = false
            requestProgramVerification(true)
            walletFeeAutoPendingKey = providerApprovalKey
            Qt.callLater(finishWalletFeeVerification)
        }
    }
    // One read-only fee attempt for this opened wallet draft. No automatic
    // reprice after failure, buffer change, quote consumption or approval.
    function beginWalletFeeOnOpen() {
        if (!walletFeeEntryKey || walletFeeEntryKey !== providerApprovalKey || !approvalVisible || !walletTokenApproval)
            return
        if (approvalBusy || programSourceVerifying || backgroundSyncBusy || approvalStatusUncertain) return
        walletFeeEntryKey = ""
        if (!genericProgramFee && (programExecutionAvailable || programVerificationPossible))
            checkWalletProgramFee()
    }
    function finishWalletFeeVerification() {
        beginWalletFeeOnOpen()
        if (walletFeeAutoPendingKey && walletFeeAutoPendingKey === providerApprovalKey
                && approvalVisible && walletTokenApproval && !programSourceVerifying && !approvalBusy && !backgroundSyncBusy) {
            if (programExecutionAvailable) {
                walletRegistryRetryPending = false
                walletFeeAutoPendingKey = ""
                checkWalletProgramFee()
            } else if (backend && backend.approvalProgramVerificationJson) {
                // Only the trusted read-only incomplete-history blocker can
                // resume automatically. No automatic fee quote retries.
                var pendingHistory = false
                try {
                    var reply = JSON.parse(backend.approvalProgramVerificationJson)
                    pendingHistory = foreignTokenApproval && reply.ok === false &&
                        reply.executionAuthorized === false && reply.requestId === String(activeApproval.requestId) &&
                        reply.programId === activeApproval.publicProgramId && zoneBinding && reply.zoneId === zoneBinding.zoneId &&
                        reply.publicationBlocker === "recipient_verification_in_progress"
                } catch(e) {}
                if (pendingHistory && walletRegistryAttempts < 10 && Date.now() < walletRegistryDeadline) {
                    walletRegistryRetryPending = true
                } else {
                    walletRegistryRetryPending = false
                    walletFeeAutoPendingKey = ""
                }
            }
        }
    }
    Timer {
        interval: 500
        running: root.walletRegistryRetryPending && root.approvalVisible &&
            root.walletFeeAutoPendingKey === root.providerApprovalKey && !root.approvalBusy &&
            !root.programSourceVerifying && !root.backgroundSyncBusy && !root.approvalStatusUncertain
        repeat: false
        onTriggered: {
            root.walletRegistryRetryPending = false
            if (!root.approvalVisible || root.walletFeeAutoPendingKey !== root.providerApprovalKey ||
                Date.now() >= root.walletRegistryDeadline || root.walletRegistryAttempts >= 10) {
                root.walletFeeAutoPendingKey = ""
                return
            }
            root.walletRegistryAttempts++
            root.requestProgramVerification(true)
            Qt.callLater(root.finishWalletFeeVerification)
        }
    }
    onProgramExecutionAvailableChanged: Qt.callLater(finishWalletFeeVerification)
    onProgramSourceVerifyingChanged: Qt.callLater(finishWalletFeeVerification)
    onApprovalBusyChanged: Qt.callLater(finishWalletFeeVerification)
    onBackgroundSyncBusyChanged: Qt.callLater(finishWalletFeeVerification)
    Connections {
        target: root.backend
        ignoreUnknownSignals: true
        function onApprovalProgramVerificationJsonChanged() { Qt.callLater(root.finishWalletFeeVerification) }
    }




    property string programVerificationKey: ""
    property int programFeeBuffer: 10
    readonly property bool associatedPrivateTokenApproval: !!activeApproval &&
        (activeApproval.tokenRoute === "public_associated_to_owned_private_token_v1" || activeApproval.tokenRoute === "public_associated_to_foreign_private_token_v1")
    readonly property bool associatedTokenApproval: !!activeApproval && (activeApproval.tokenRoute === "public_associated_token_v1" || associatedPrivateTokenApproval)
    readonly property var associatedApprovalTerms: {
        if(!associatedTokenApproval || !backend || !zoneBinding || programVerificationKey!==providerApprovalKey) return null
        try {
            var r=JSON.parse(backend.approvalProgramVerificationJson||"{}")
            if(r.ok!==true||r.associatedTokenReviewAvailable!==true||r.mutableProgramRisk!==true||
                (associatedPrivateTokenApproval && (r.ownedPrivateReviewAvailable!==true||r.associatedPrivateTokenReviewAvailable!==true||!backend.reviewOwnedPrivateTokenFee||!backend.executeOwnedPrivateToken))||
                typeof activeApproval.walletToken!=="boolean"||r.requestId!==String(activeApproval.requestId)||
                r.accountId!==activeApproval.accountId||r.programId!==activeApproval.publicProgramId||
                r.zoneId!==zoneBinding.zoneId||r.zoneId!=="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"||
                r.executionAuthorized!==false||!r.effectPreview||r.effectPreview.decodeStatus!=="decoded"||
                r.effectPreview.effectScope!==activeApproval.tokenRoute||!activeApproval.effectPreview||
                r.effectPreview.instructionHex!==activeApproval.effectPreview.instructionHex||
                !/^(?:[0-9a-f]{2}){1,2048}$/.test(r.effectPreview.instructionHex||""))return null
            for(var key of ["associatedOperation","sourceKind","destinationKind","sourceHolding","destinationHolding","destinationOwner",
                "destinationInput","tokenDefinition","tokenProgramId","ataProgramId","tokenAmountLe16"])
                if(r[key]!==activeApproval[key])return null
            var sha=/^[0-9a-f]{64}$/
            var a=r.ataTrust,t=r.tokenTrust
            if(!a||!t||r.tokenProgramId!=="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"||
                r.ataProgramId!=="b1299858809b9be2983f9bb716da31c376bcc5057fb3b6ff22a30ea6e79a5541"||
                a.program!==r.ataProgramId||a.image!=="0506eb887d8a4c2bc137ab322e98b7f5c03f24a0582ea4de62b88fc099004465"||
                a.elf!=="f31e06c9318a556c91ab21e72bc8f38c8047001d60d2c2843af75d68f12247d9"||
                a.idl!=="39393cdda18b7e428bedd66007b4242955ef6579d6189465636b650d6361c5f7"||
                a.header!=="c452580819d408f68be7657c0fc1d6efa54c666d4bd53bc18426ad5065f9dbea"||!sha.test(a.registry||"")||
                a.mutable!==true||a.sourceRebuild!=="matched"||a.artifactStatus!=="deployment_image_verified"||
                a.declaredSourceCommit!=="1a549ea9ef0044ca08f8b4926b85b28bdaf93010"||
                t.program!==r.tokenProgramId||t.zone!==r.zoneId||t.mutable!==true||
                t.category!=="canonical_testnet_mutable_public_v1"||t.registryStatus!=="not_registered"||
                t.image!=="f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170"||
                t.elfSha256!=="543b39e2c967ba5b92356933c9e9864e4315e4f19fb177b72491e2d2a597d313"||
                t.idlSha256!=="11e6c3044095d33bf6d3ad47b215664e9a8a64b4b02a6a6af5ead405cd8c25a4"||
                t.idlSize!==3888||t.sourceCommit!==a.declaredSourceCommit||
                t.headerSha256!=="904486403cb7f9903d24bda330f506cb6265e4c141373c9e74324bc9f58730ce"||
                !sha.test(t.registrySnapshotSha256||"")||!approvalRegistry||approvalRegistry.loaderImmutable!==false||
                approvalRegistry.liveImage!==(r.programId===r.ataProgramId?a.image:t.image))return null
            if(!sha.test(r.tokenDefinition||"")||!sha.test(r.sourceHolding||"")||!sha.test(r.destinationHolding||"")||
                (r.sourceKind==="associated"?r.programId!==r.ataProgramId||r.sourceHolding===r.accountId:
                 r.sourceKind!=="direct"||r.programId!==r.tokenProgramId||r.sourceHolding!==r.accountId))return null
            if(associatedPrivateTokenApproval) {
                var foreign=activeApproval.tokenRoute==="public_associated_to_foreign_private_token_v1"
                if(r.associatedOperation!=="transfer"||r.sourceKind!=="associated"||
                    r.destinationKind!==(foreign?"foreign_private":"owned_private")||r.destinationOwner!==""||
                    (r.destinationInput!==undefined&&r.destinationInput!==""&&r.destinationInput!==r.destinationHolding)||
                    r.tokenPrivateRecipient!==r.destinationHolding||r.sourceHolding===r.destinationHolding||
                    r.ataImageBound!==false||r.tokenImageBound===foreign||typeof r.tokenImageBound!=="boolean"||
                    r.deliveryMode!==(foreign?"clear":"atomic")||!/^[0-9a-f]{32}$/.test(r.tokenAmountLe16||"")||le16ToDecimal(r.tokenAmountLe16)==="0")return null
                for(var key of ["tokenPrivateRecipient","ataImageBound","tokenImageBound","deliveryMode"])
                    if(r[key]!==activeApproval[key])return null
                if(foreign&&!foreignApprovalTermsValid(r))return null
                return r
            }
            if(r.associatedOperation==="initialize") {
                if(r.sourceKind!=="associated"||r.destinationKind!==""||r.destinationOwner!==""||r.destinationInput!==""||
                    r.destinationHolding!==r.tokenDefinition||r.tokenAmountLe16!=="")return null
            }else if(r.associatedOperation!=="transfer"||r.sourceHolding===r.destinationHolding||!sha.test(r.destinationInput||"")||
                (r.destinationKind==="holding"?r.destinationOwner!==""||r.destinationHolding!==r.destinationInput:
                  r.destinationOwner!==r.destinationInput||(r.destinationKind==="direct"?r.destinationHolding!==r.destinationInput:
                    r.destinationKind!=="associated"||r.destinationHolding===r.destinationInput))||
                !/^[0-9a-f]{32}$/.test(r.tokenAmountLe16||"")||le16ToDecimal(r.tokenAmountLe16)==="0")return null
            return r
        }catch(e){return null}
    }
    readonly property bool ownedPrivateTokenApproval: !!activeApproval &&
        (activeApproval.tokenRoute === "public_to_owned_private_token_v1" || associatedPrivateTokenApproval || privateSourceTokenApproval || foreignTokenApproval || tokenLinkApproval)
    readonly property bool foreignTokenApproval: !!activeApproval &&
        (activeApproval.tokenRoute === "public_to_foreign_private_token_v1" || activeApproval.tokenRoute === "private_to_foreign_private_token_v1" || activeApproval.tokenRoute === "public_associated_to_foreign_private_token_v1")
    readonly property bool tokenLinkApproval: !!activeApproval && activeApproval.tokenRoute === "private_token_receive_link_v1"
    readonly property bool privateTokenInitialize: !!activeApproval && activeApproval.tokenRoute === "private_token_initialize_v1"
    readonly property bool privateSourceTokenApproval: !!activeApproval &&
        (privateTokenInitialize || activeApproval.tokenRoute === "private_to_public_token_v1" || activeApproval.tokenRoute === "private_to_owned_private_token_v1" || activeApproval.tokenRoute === "private_to_foreign_private_token_v1")
    property string programRiskAcknowledgedDigest: ""
    readonly property var programTokenTrust: {
        if (!activeApproval || !activeApproval.tokenDefinition || !approvalRegistry || !zoneBinding ||
                programVerificationKey !== providerApprovalKey) return null
        try {
            var r = JSON.parse(backend.approvalProgramVerificationJson || "{}")
            var t = r.tokenTrust
            if (!t || r.ok !== true || r.requestId !== String(activeApproval.requestId) ||
                    r.programId !== activeApproval.publicProgramId || r.zoneId !== zoneBinding.zoneId ||
                    r.tokenDefinition !== activeApproval.tokenDefinition ||
                    t.zone !== zoneBinding.zoneId || !/^[0-9a-f]{64}$/.test(t.zone) ||
                    t.program !== r.programId || !/^[0-9a-f]{64}$/.test(t.program) ||
                    t.image !== approvalRegistry.liveImage || t.image !== "f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170" ||
                    t.elfSha256 !== "543b39e2c967ba5b92356933c9e9864e4315e4f19fb177b72491e2d2a597d313" ||
                    t.idlSha256 !== "11e6c3044095d33bf6d3ad47b215664e9a8a64b4b02a6a6af5ead405cd8c25a4" ||
                    t.idlSize !== 3888 || t.sourceCommit !== "1a549ea9ef0044ca08f8b4926b85b28bdaf93010" ||
                    !/^[0-9a-f]{64}$/.test(t.registrySnapshotSha256 || "")) return null
            var mut = t.category === "canonical_testnet_mutable_public_v1"
            if ((!mut && t.category !== "registered_immutable_v1") || t.mutable !== mut ||
                    approvalRegistry.loaderImmutable !== !mut || t.registryStatus !== approvalRegistry.status ||
                    t.registryStatus !== (mut ? "not_registered" : "fresh") ||
                    (mut ? (t.zone !== "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb" ||
                       t.program !== "d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9" ||
                       t.headerSha256 !== "904486403cb7f9903d24bda330f506cb6265e4c141373c9e74324bc9f58730ce") :
                       !/^[0-9a-f]{64}$/.test(t.headerSha256 || ""))) return null
            return t
        } catch(e) { return null }
    }
    readonly property bool programMutableToken: !!programTokenTrust && programTokenTrust.mutable
    readonly property bool programRiskRequired: programMutableToken || foreignTokenApproval || tokenLinkApproval || associatedTokenApproval
    readonly property string programApprovalRiskPrefix: associatedPrivateTokenApproval ? "mutable-ata-private-v1/" : associatedTokenApproval ? "mutable-ata-v1/" : foreignTokenApproval ? "async-token-v1/" : tokenLinkApproval ? "token-link-v1/" : programMutableToken ? "mutable-testnet-v1/" : ""
    function foreignApprovalTermsValid(r) {
        if (!foreignTokenApproval || !r || r.asyncDeliveryRisk !== true ||
            r.deliveryMode !== (privateSourceTokenApproval ? "sealed" : "clear") ||
            !/^[0-9a-f]{64}$/.test(r.tokenReceiveRequestSha256 || "") ||
            !/^[0-9a-f]{64}$/.test(r.recipientInitializationTx || "") ||
            !/^[0-9a-f]{64}$/.test(r.recipientInitializationPayer || "")) return false
        return !!activeApproval && activeApproval.tokenReceiveRequestSha256 === r.tokenReceiveRequestSha256
            && activeApproval.recipientInitializationTx === r.recipientInitializationTx
            && activeApproval.recipientInitializationPayer === r.recipientInitializationPayer
            && activeApproval.deliveryMode === r.deliveryMode
            && activeApproval.asyncDeliveryRisk === true
    }
    onGenericProgramFeeChanged: programRiskAcknowledgedDigest = ""
    readonly property var programExecutionContext: {
        if (!approvalVisible || !publicProgramApproval || !backend ||
                !backend.reviewApprovalProgramFee || !backend.executeApprovalProgram ||
                programVerificationKey !== providerApprovalKey || !zoneBinding || zoneBinding.pendingReopen)
            return null
        try {
            var r=JSON.parse(backend.approvalProgramVerificationJson || "{}")
            if(associatedTokenApproval) return associatedApprovalTerms
            if(r.ok !== true || r.executionAuthorized !== false ||
                (ownedPrivateTokenApproval ? r.ownedPrivateReviewAvailable !== true ||
                     ((privateTokenInitialize || tokenLinkApproval) && activeApproval.walletToken !== true) ||
                     ((foreignTokenApproval || tokenLinkApproval) && (r.zoneId !== "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb" || r.programId !== "d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9")) ||
                     (foreignTokenApproval && !foreignApprovalTermsValid(r)) ||
                     (tokenLinkApproval && (r.initializationPrivacyLink !== true || activeApproval.initializationPrivacyLink !== true)) ||
                     r.tokenRoute !== activeApproval.tokenRoute ||
                     r.tokenPrivateRecipient !== activeApproval.tokenPrivateRecipient ||
                     !activeApproval.effectPreview ||
                     activeApproval.effectPreview.instructionHex !== ((privateTokenInitialize || tokenLinkApproval) ? "01" + activeApproval.tokenDefinition : "02" + r.tokenPrivateRecipient + r.tokenAmountLe16) ||
                     !backend.reviewOwnedPrivateTokenFee || !backend.executeOwnedPrivateToken
                    : !!r.tokenRoute || r.publicationAvailable !== true || !programDecoded) ||
                r.requestId !== String(activeApproval.requestId) || r.programId !== activeApproval.publicProgramId ||
                r.zoneId !== zoneBinding.zoneId || r.accountId !== activeApproval.accountId ||
                activeApproval.accountKind !== (privateSourceTokenApproval ? "private" : "public") ||
                (activeApproval.tokenDefinition ? !programTokenTrust : approvalRegistry.loaderImmutable !== true))
                return null
            return r
        } catch(e) { return null }
    }
    readonly property bool programExecutionAvailable: !!programExecutionContext
    readonly property var genericProgramFee: {
        var f=programExecutionContext ? programExecutionContext.feeReview : null
        if(!f || f.unsigned !== true || f.bufferPercent !== programFeeBuffer ||
                String(f.requestId) !== String(activeApproval.requestId) || !/^[0-9a-f]{64}$/.test(f.approvalDigest || "")) return null
        var definition = activeApproval.tokenDefinition || ""
        if(associatedTokenApproval) {
            var r=associatedApprovalTerms
            if(!r||f.effectScope!==activeApproval.tokenRoute||f.signer!==r.accountId||f.program!==r.programId||f.zone!==r.zoneId||
                f.image!==approvalRegistry.liveImage||f.idlSha256!==(r.programId===r.ataProgramId?r.ataTrust.idl:r.tokenTrust.idlSha256)||
                f.mutableProgramRisk!==true||f.instructionHex!==r.effectPreview.instructionHex||
                JSON.stringify(f.ataTrust)!==JSON.stringify(r.ataTrust)||JSON.stringify(f.tokenTrust)!==JSON.stringify(r.tokenTrust))return null
            for(var key of ["associatedOperation","sourceKind","destinationKind","sourceHolding","destinationHolding","destinationOwner","destinationInput",
                "tokenDefinition","tokenProgramId","ataProgramId","tokenAmountLe16"])if(f[key]!==r[key])return null
            if(associatedPrivateTokenApproval) {
                if(f.associatedPrivateTokenReviewAvailable!==true||f.payer!==r.accountId||f.payerKind!=="public"||f.publicFeePayerVisible!==true||
                    f.recipient!==r.destinationHolding||f.recipientKind!==r.destinationKind) return null
                for(var key of ["tokenPrivateRecipient","ataImageBound","tokenImageBound","deliveryMode"])
                    if(f[key]!==r[key])return null
                if(foreignTokenApproval && !foreignApprovalTermsValid(f))return null
            }
            if(r.associatedOperation==="initialize"?f.tokenAmountRaw!=="":le16ToDecimal(r.tokenAmountLe16)!==f.tokenAmountRaw)return null
            if(!isDecimalString(f.feeEstimate)||!isDecimalString(f.minimumReserve)||!isDecimalString(f.maxCharge)||!isDecimalString(f.nextReserve)||
                compareDecimal(f.feeEstimate,f.minimumReserve)>0||compareDecimal(f.minimumReserve,f.maxCharge)>0)return null
            return f
        }
        if (definition && (!programTokenTrust || JSON.stringify(f.tokenTrust) !== JSON.stringify(programTokenTrust))) return null
        if (ownedPrivateTokenApproval) {
            if (f.effectScope !== activeApproval.tokenRoute || f.tokenDefinition !== definition ||
                    programExecutionContext.tokenDefinition !== definition ||
                    f.recipient !== activeApproval.tokenPrivateRecipient ||
                    f.recipient !== programExecutionContext.tokenPrivateRecipient ||
                    f.recipientKind !== (foreignTokenApproval ? "foreign_private" : tokenLinkApproval ? "owned_private" : privateTokenInitialize ? "token_definition" : activeApproval.tokenRoute === "private_to_public_token_v1" ? "public" : "owned_private") || f.payerKind !== (privateSourceTokenApproval ? "private" : "public") ||
                    f.payer !== activeApproval.accountId || f.publicFeePayerVisible !== !privateSourceTokenApproval ||
                    !/^[0-9a-f]{64}$/.test(f.recipient) ||
                    (foreignTokenApproval && !foreignApprovalTermsValid(f)) ||
                    (tokenLinkApproval && f.initializationPrivacyLink !== true) ||
                    ((privateTokenInitialize || tokenLinkApproval) ? ((!tokenLinkApproval && f.recipient !== definition) || f.tokenAmountRaw !== "" ||
                        programExecutionContext.tokenAmountLe16 !== "") :
                        (!/^[0-9a-f]{32}$/.test(programExecutionContext.tokenAmountLe16) ||
                        root.le16ToDecimal(programExecutionContext.tokenAmountLe16) !== f.tokenAmountRaw ||
                        root.le16ToDecimal(programExecutionContext.tokenAmountLe16) === "0"))) return null
        } else if (definition) {
            if (f.effectScope !== "public_token_pair_v1" || f.tokenDefinition !== definition ||
                    programExecutionContext.tokenDefinition !== definition ||
                    !/^[0-9a-f]{64}$/.test(f.tokenActor)) return null
            if (f.instructionHex === "01" + definition) {
                if (f.tokenActor !== definition || f.tokenAmountRaw !== "") return null
            } else if (f.instructionHex.length !== 98 || f.instructionHex.slice(0,66) !== "02" + f.tokenActor ||
                       root.le16ToDecimal(f.instructionHex.slice(66)) !== f.tokenAmountRaw) return null
        } else if (f.effectScope !== "single_public_actor_v1") return null
        if (f.signer !== activeApproval.accountId ||
                f.program !== activeApproval.publicProgramId || f.zone !== zoneBinding.zoneId ||
                !/^[0-9a-f]{64}$/.test(f.image || "") || f.image !== approvalRegistry.liveImage ||
                (ownedPrivateTokenApproval
                    ? !programTokenTrust || f.idlSha256 !== programTokenTrust.idlSha256
                    : !programInstructionPreview || f.idlSha256 !== programInstructionPreview.idlSha256 ||
                      f.instructionHex !== programInstructionPreview.instructionHex)) return null
        if(!isDecimalString(f.feeEstimate) || !isDecimalString(f.minimumReserve) ||
                compareDecimal(f.feeEstimate,f.minimumReserve)>0) return null
        if(privateSourceTokenApproval){
            if(f.reserveIsMaximum !== false || f.maxCharge !== undefined ||
                f.feeReserve !== f.minimumReserve || !isDecimalString(f.nativeClaimAmount) ||
                !Number.isInteger(f.nativeClaimCount) || f.nativeClaimCount<0 || f.nativeClaimCount>4 ||
                f.nativeClaimLimit!==4 || f.nativeClaimsMayChange!==true) return null
        } else if(!isDecimalString(f.maxCharge)||!isDecimalString(f.nextReserve)||
            compareDecimal(f.minimumReserve,f.maxCharge)>0) return null
        return f
    }
    function changeProgramFeeBuffer(percent) {
        if (programFeeBuffer === percent) return
        programFeeBuffer=percent
        if(backend && backend.clearApprovalProgramFee) backend.clearApprovalProgramFee()
    }


    function clearProgramVerification() {
        programVerificationKey = ""
        programRiskAcknowledgedDigest = ""
        programFeeBuffer = 10

        if (backend && backend.clearApprovalProgramVerification)
            backend.clearApprovalProgramVerification()
    }

    function requestProgramVerification(forFee) {
        if (!approvalVisible || !publicProgramApproval ||
                !backend || !backend.verifyApprovalProgramSource ||
                !zoneBinding || !zoneBinding.zoneId ||
                zoneBinding.pendingReopen)
            return

        clearProgramVerification()

        programReviewOperation = forFee === true ? (foreignTokenApproval ? "recipient" : "fee") : "registry"
        if (forFee !== true) { walletFeeAutoPendingKey = ""; walletRegistryRetryPending = false }
        programVerificationKey = providerApprovalKey

        backend.verifyApprovalProgramSource(
            String(activeApproval.requestId),
            String(activeApproval.publicProgramId),
            String(zoneBinding.zoneId))
    }

    readonly property string programVerificationLabel: {
        if (!approvalVisible || !publicProgramApproval ||
                !backend || programVerificationKey === "" ||
                programVerificationKey !== providerApprovalKey ||
                !zoneBinding || zoneBinding.pendingReopen)
            return "Source not verified · Not executable"

        if (backend.approvalProgramVerificationBusy)
            return "Checking registry · Not executable"

        if (!backend.approvalProgramVerificationJson)
            return "Source not verified · Not executable"

        try {
            var result = JSON.parse(
                backend.approvalProgramVerificationJson)

            if (result.requestId !== String(activeApproval.requestId) ||
                    result.programId !== activeApproval.publicProgramId ||
                    !zoneBinding ||
                    result.zoneId !== zoneBinding.zoneId)
                return "Source not verified · Not executable"

            if (result.ok !== true ||
                    result.executionAuthorized !== false)
                return "Unable to verify · Not executable"

            var registry = result.registry
            if (!registry || registry.claimVerified !== false)
                return "Registry unavailable · Not executable"
            if (associatedTokenApproval && associatedApprovalTerms)
                return "Reviewed program images match · Mutable"
            if (programMutableToken)
                return "Source matched by Field · Mutable · Not registered by deployer"
            if (registry.loaderImmutable === false)
                return registry.status === "not_registered" ? "Mutable · Not registered · Blocked" : "Mutable program · Blocked"
            switch (registry.status) {
            case "fresh": return programExecutionAvailable ? "Registry image matches" : "Registry image matches · Not executable"
            case "stale": return "Registry stale · Not executable"
            case "not_registered": return "Not registered · Not executable"
            default: return "Registry unavailable · Not executable"
            }
        } catch (error) {
            return "Unable to verify · Not executable"
        }
    }

    function programReadinessText() {
        try {
            var status=JSON.parse(backend.approvalProgramVerificationJson||"{}")
            if(status.publicationBlocker==="recipient_verification_in_progress")
                return "Recipient verification is still in progress. Check again when ready."
        } catch(e) {}
        if(associatedTokenApproval) return programExecutionAvailable
            ? genericProgramFee ? (associatedPrivateTokenApproval && foreignTokenApproval
                ? "Confirm sends a pending token payment. The recipient must claim it separately."
                : "Confirm approves the exact holding operation and maximum native network fee.") : "Check the fee before confirming."
            : "Check the reviewed holding and program evidence before continuing."
        if (programExecutionAvailable)
            return genericProgramFee
                ? (tokenLinkApproval ? "Confirm initializes an empty private holding using the selected public fee payer. This creates a public initialization link." : foreignTokenApproval ? "Confirm sends a pending token payment. The recipient must claim it separately." : privateSourceTokenApproval ? (privateTokenInitialize ? "Confirm initializes an empty holding for this token in your private account. The fee reserve is not a maximum; up to four eligible native credits may be claimed into your account." : "Confirm approves this token transfer, private fee reserve (not a maximum), and up to four eligible native credits to your source account. Amounts may change.") : ownedPrivateTokenApproval ? "Confirm approves this exact token transfer and the maximum public fee." : "Confirm signs this exact call; program-specific effects remain unverified.")
                : "Check the fee before confirming."
        if (!approvalRegistry)
            return "Check the registry and review the fee before confirming."
        if (approvalRegistry.loaderImmutable === false)
            return "Field requires immutable code and a current registry entry."
        if (approvalRegistry.status !== "fresh")
            return "A matching registry entry is required to send."
        if (!programDecoded)
            return "The instruction must decode with the registered IDL."
        try {
            var result = JSON.parse(backend.approvalProgramVerificationJson || "{}")
            if (result.requestId !== String(activeApproval.requestId) ||
                    result.programId !== activeApproval.publicProgramId ||
                    result.zoneId !== zoneBinding.zoneId)
                return "Check the registry again for this request."
            switch (result.publicationBlocker) {
            case "adapter_unavailable":
            case "quote_helper_unavailable":
                return "The installed wallet cannot measure this program's fee."
            case "session_not_ready":
                return "The wallet session is not ready. Reopen or finish syncing."
            case "account_or_grant_unavailable":
                return "The selected account or app permission is no longer eligible."
            case "program_mutable":
                return "Field requires immutable code and a current registry entry."
            case "submission_disabled":
                return "Sending is unavailable in this session. You can reject the request."
            default:
                return "The wallet cannot review this fee in the current session."
            }
        } catch (e) {
            return "Check the registry again for this request."
        }
    }

    readonly property bool programVerificationPossible:
        approvalVisible && publicProgramApproval && !!backend &&
        !!backend.verifyApprovalProgramSource && !backend.approvalBusy &&
        !backend.approvalProgramVerificationBusy && !!zoneBinding &&
        !!zoneBinding.zoneId && !zoneBinding.pendingReopen
    readonly property bool programSourceVerifying:
        approvalVisible && !!backend && backend.approvalProgramVerificationBusy
    // The raw instruction of a verified program request, for any program:
    // bytes as the core reports them, bound to this request, program and zone.
    readonly property var programInstructionPreview: {
        if (!approvalVisible || !publicProgramApproval || !backend ||
                !backend.approvalProgramVerificationJson || !zoneBinding ||
                programVerificationKey !== providerApprovalKey)
            return null
        try {
            var result = JSON.parse(backend.approvalProgramVerificationJson)
            var preview = result.effectPreview
            if (result.ok !== true || result.executionAuthorized !== false || result.requestId !== String(activeApproval.requestId) ||
                    result.programId !== activeApproval.publicProgramId ||
                    result.zoneId !== zoneBinding.zoneId ||
                    !preview || preview.kind !== "raw_instruction" ||
                    typeof preview.instructionHex !== "string" ||
                    !/^([0-9a-f]{2})+$/.test(preview.instructionHex) ||
                    preview.instructionBytes !== preview.instructionHex.length / 2 ||
                    (activeApproval.effectPreview && typeof activeApproval.effectPreview.instructionHex === "string"
                     && activeApproval.effectPreview.instructionHex !== preview.instructionHex))
                return null
            return preview
        } catch (error) {
            return null
        }
    }

    readonly property var programRawPreview: {
        if (!publicProgramApproval || !approvalVisible)
            return null
        if (programInstructionPreview)
            return programInstructionPreview
        // Once verification was attempted, an invalid/mismatched response
        // must not masquerade as the earlier preview.
        if (programVerificationKey !== "" && backend && backend.approvalProgramVerificationJson)
            return null
        var preview = activeApproval.effectPreview
        if (!preview || preview.kind !== "raw_instruction" ||
                typeof preview.instructionHex !== "string" ||
                !/^([0-9a-f]{2})+$/.test(preview.instructionHex) ||
                preview.instructionHex.length > 4096 ||
                preview.instructionBytes !== preview.instructionHex.length / 2)
            return null
        return preview
    }
    readonly property string programInstructionSizeText: {
        var count = programRawPreview ? programRawPreview.instructionBytes
            : publicProgramApproval ? activeApproval.instructionBytes : undefined
        return Number.isInteger(count) && count > 0 && count <= 2048
            ? count + " instruction bytes" : "Instruction size unavailable"
    }

    // Decoded fields of the instruction under review, only as Field Core reports
    // them for a registry-verified IDL: status "decoded", idlVerified, and the
    // same IDL hash as the FRESH registry entry shown beside it. A verified IDL
    // describes the data; it never authorizes or enables execution.
    readonly property var programDecoded: {
        var preview = programInstructionPreview
        var r = approvalRegistry
        if (!preview || !r || (programMutableToken ? preview.decoder !== "field_token_idl" || preview.idlSha256 !== programTokenTrust.idlSha256 :
                r.status !== "fresh" || !r.claim || !r.claim.idl || preview.decoder !== "registry_idl" || preview.idlSha256 !== r.claim.idl.sha256) ||
                preview.decodeStatus !== "decoded" ||
                preview.idlVerified !== true || typeof preview.idlSha256 !== "string" ||
                !preview.decoded ||
                typeof preview.decoded.message !== "string" || !Array.isArray(preview.decoded.fields) ||
                preview.decoded.fields.length > 128)
            return null
        for (var i = 0; i < preview.decoded.fields.length; ++i) {
            var f = preview.decoded.fields[i]
            if (!f || typeof f.path !== "string" || typeof f.type !== "string" ||
                    typeof f.value !== "string" || typeof f.escaped !== "boolean")
                return null
        }
        return preview.decoded
    }
    function idlDecodeStatusText(preview) {
        if (!preview) return ""
        switch (preview.decodeStatus) {
        case "decoded": return programMutableToken ? "Decoded with Field’s source-matched IDL (SHA-256 verified)" : "Decoded with the registered IDL (SHA-256 verified)"
        case "registry_not_fresh": return "Not decoded: no fresh registry entry for this program"
        case "idl_not_attached": return "Not decoded: registered IDL not attached. In the app, retry the IDL check for this request, then Check Registry here."
        case "idl_hash_mismatch":
        case "idl_size_mismatch": return "Not decoded: the provided IDL does not match the registry"
        case "idl_too_large": return "Not decoded: the registered IDL is too large to review"
        case "idl_malformed": return "Not decoded: the registered IDL is malformed"
        case "idl_format_unsupported":
        case "idl_type_unsupported": return "Not decoded: the IDL uses a format or type Field cannot decode"
        case "instruction_unknown_message": return "Not decoded: the instruction is not a message in the registered IDL"
        case "instruction_malformed": return "Not decoded: the instruction does not match the registered IDL"
        case "instruction_too_complex": return "Not decoded: too many values to review"
        }
        return "Not decoded"
    }
    function programDecodedText(decoded, compact) {
        if (!decoded) return ""
        var lines = [compact ? "Action · " + decoded.message : "Declared inputs · " + decoded.message + " (tag " + decoded.tag + ")"]
        for (var i = 0; i < decoded.fields.length; ++i) {
            var f = decoded.fields[i]
            lines.push(compact ? f.path.replace(/_/g, " ") + (f.escaped ? " [escaped]" : "") + " · " + f.value
                : f.path + " (" + f.type + ")" + (f.escaped ? " [escaped]" : "") + ": " + f.value)
        }
        return lines.join("\n")
    }

    // Program registry evidence for the request under review, kept apart from the
    // bytecode match: a registry entry is its author's claim about source and
    // build, never a verified rebuild. Bound to the same request, program and
    // zone as programVerificationLabel.
    readonly property var approvalRegistry: {
        if (!approvalVisible || !publicProgramApproval || !backend ||
                !backend.approvalProgramVerificationJson || !zoneBinding ||
                programVerificationKey !== providerApprovalKey)
            return null
        try {
            var result = JSON.parse(backend.approvalProgramVerificationJson)
            if (result.ok !== true || result.executionAuthorized !== false || result.requestId !== String(activeApproval.requestId) ||
                    result.programId !== activeApproval.publicProgramId ||
                    result.zoneId !== zoneBinding.zoneId)
                return null
            var r = result.registry
            if (!r || r.claimVerified !== false ||
                    ["fresh", "stale", "not_registered", "unavailable"].indexOf(r.status) < 0)
                return null
            return r
        } catch (error) {
            return null
        }
    }
    function registryStatusText(r) {
        if (!r) return ""
        switch (r.status) {
        case "fresh": return "Registry · claimed image matches the live program"
        case "stale": return "Registry · stale: the entry claims another image than the live program"
        case "not_registered": return "Registry · not registered"
        default: return "Registry · unavailable" + (typeof r.reason === "string" && r.reason.length > 0
            && r.reason.length <= 48 ? " (" + r.reason.replace(/_/g, " ") + ")" : "")
        }
    }
    function registryClaimLine(r, part) {
        var c = r && (r.status === "fresh" || r.status === "stale") ? r.claim : null
        if (!c || typeof c !== "object") return ""
        var plain = function(v) { return typeof v === "string" ? safeAppIdentity(v) : "" }
        if (part === "source")
            return "Claimed source · " + (c.sourceRepo ? plain(c.sourceRepo) : "archive only")
                + (c.sourceCommit ? "\nCommit · " + plain(c.sourceCommit) : "")
                + (c.sourceRoot ? "\nRoot · " + plain(c.sourceRoot) : "")
                + (c.imageId ? "\nImage ID · " + plain(c.imageId) : "")
        var b = c.build || {}
        return "Claimed build · " + plain(b.binary)
            + "\nBuilder · " + plain(b.builderImageTag)
            + "\nBuilder digest · " + plain(b.builderImageDigest)
            + "\nLock SHA-256 · " + plain(b.lockSha256)
            + (Array.isArray(b.features) && b.features.length ? "\nFeatures · " + b.features.map(plain).join(", ") : "")
    }

    // Publisher identity is not a program registry claim or an authorization.
    // No stock runtime binds the host caller to verified package bytes today.
    // Deliberately ignore all publisher/author fields in app request payloads.
    readonly property string appPublisherStatus: "Publisher verification: unavailable"
    readonly property string appPublisherExplanation:
        "The installed app has not been verified against an LNS publisher."

    // Render control characters and directional formatting explicitly.
    // Identity values sent to Core stay unchanged.
    function safeAppIdentity(value) {
        return String(value === undefined || value === null ? "" : value)
            .replace(/[\\\u0000-\u001f\u007f-\u009f\u00ad\u061c\u200b-\u200f\u2028-\u202e\u2060-\u206f\ufeff]/g,
                function(character) {
                    return "\\u" +
                        ("0000" + character.charCodeAt(0).toString(16)).slice(-4)
                })
    }

    property string openedProviderApprovalKey: ""
    property var walletReviewNoticeContext: null
    property string walletReviewNoticeText: ""

    readonly property string providerApprovalKey:
        activeApproval ? JSON.stringify([
            String(activeApproval.requestId),
            activeApproval.moduleName,
            activeApproval.moduleInstance,
            activeApproval.accountId,
            activeApproval.destinationAccountId,
            activeApproval.amountLe16Hex,
            activeApproval.type,
            activeApproval.publicProgramId,
            activeApproval.instructionBytes,
            activeApproval.tokenRoute, activeApproval.tokenPrivateRecipient, activeApproval.tokenDefinition,
            activeApproval.associatedOperation,activeApproval.sourceKind,activeApproval.destinationKind,activeApproval.sourceHolding,
            activeApproval.destinationHolding,activeApproval.destinationOwner,activeApproval.destinationInput,activeApproval.tokenAmountLe16,
            activeApproval.ataImageBound,activeApproval.tokenImageBound,activeApproval.deliveryMode,
            activeApproval.asyncDeliveryRisk,activeApproval.tokenReceiveRequestSha256,activeApproval.recipientInitializationTx,activeApproval.recipientInitializationPayer,
            activeApproval.effectPreview ? activeApproval.effectPreview.instructionHex : "",
            zoneBinding ? zoneBinding.zoneId : "",
            zoneBinding ? zoneBinding.pendingReopen : true
        ]) : ""

    readonly property bool approvalVisible:
        walletState === "open"
        && !privacyMode
        && providerApprovalKey.length > 0
        && openedProviderApprovalKey === providerApprovalKey

    onApprovalVisibleChanged: {
        if (!approvalVisible) {
            const lost = walletReviewNoticeContext
            walletReviewNoticeContext = null
            if (lost && openedProviderApprovalKey.length && !pendingProgramSubmission &&
                    walletState === "open" && !privacyMode && lost.storage === storagePath &&
                    lost.account === liveAccountId && lost.zone === (zoneBinding ? zoneBinding.zoneId : "") &&
                    approvalError.indexOf("Fee check unverified") === 0) {
                walletReviewNoticeText = "Fee check for draft #" + lost.id + " could not be verified. Check Activity and Drafts before retrying."
                openedProviderApprovalKey = ""
                Qt.callLater(function() {
                    if (root.walletState === "open" && !root.privacyMode &&
                            root.storagePath === lost.storage && root.liveAccountId === lost.account &&
                            (root.zoneBinding ? root.zoneBinding.zoneId : "") === lost.zone)
                        missingTokenReviewNotice.open()
                })
            }
            openedProviderApprovalKey = ""
            if (!pendingProgramSubmission) { programPendingRequestId=""; programPendingTerms="" }
            walletRegistryRetryPending = false
            walletFeeEntryKey = ""
            walletFeeAutoPendingKey = ""
            walletFeeAttemptKey = ""
            clearProgramVerification()

            if (backend && backend.clearProviderReview)
                backend.clearProviderReview()

        }
    }

    Connections {
        target: root

        function onProviderApprovalKeyChanged() {
            root.walletRegistryRetryPending = false
            root.walletFeeEntryKey = ""
            root.walletFeeAutoPendingKey = ""
            root.walletFeeAttemptKey = ""
            root.clearProgramVerification()
            // A changed request, account or zone never inherits a review.

        }

        function onStoragePathChanged() {
            root.openedProviderApprovalKey = ""
            root.walletFeeEntryKey = ""
            root.clearProgramVerification()
        }
    }

    Connections {
        target: root

        function onWalletStateChanged() {
            if (root.walletState !== "open")
                root.openedProviderApprovalKey = ""
        }
    }

    component WalletAction: Button {
        id: control
        property bool primaryAction: false
        hoverEnabled: true
        padding: 12
        background: Rectangle {
            implicitHeight: 42
            radius: 13
            color: !control.enabled ? fieldTheme.inset
                : control.primaryAction
                    ? (control.down ? fieldTheme.accentPressed : control.hovered ? fieldTheme.accentHover : fieldTheme.accent)
                    : (control.down || control.hovered ? fieldTheme.hover : fieldTheme.inset)
            border.width: control.activeFocus ? 2 : 1
            border.color: control.activeFocus ? fieldTheme.focus
                : control.enabled && control.primaryAction ? fieldTheme.accent
                : control.hovered && control.enabled ? fieldTheme.borderInteractive : fieldTheme.border
        }
        contentItem: Text {
            text: control.text
            color: !control.enabled ? fieldTheme.textMuted
                : control.primaryAction ? fieldTheme.textOnAccent : fieldTheme.text
            font.pixelSize: 13
            wrapMode: Text.WordWrap
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    // Small monochrome line icons, shared by dashboard and private Inbox.
    // No platform emoji, no independent colors: the control supplies its ink.
    component ActionLineIcon: Canvas {
        id: icon
        property string kind: ""
        property color ink: fieldTheme.text
        width: 14
        height: 14
        visible: kind.length > 0
        onInkChanged: requestPaint()
        onKindChanged: requestPaint()
        onAvailableChanged: if (available) requestPaint()
        onPaint: {
            var c = getContext("2d")
            c.clearRect(0, 0, width, height)
            c.strokeStyle = ink
            c.lineWidth = 1.25
            c.lineCap = "round"
            c.lineJoin = "round"
            function line(points) {
                c.beginPath()
                c.moveTo(points[0], points[1])
                for (var i = 2; i < points.length; i += 2)
                    c.lineTo(points[i], points[i+1])
                c.stroke()
            }
            function circle(x,y,r) {
                c.beginPath(); c.arc(x,y,r,0,Math.PI*2); c.stroke()
            }
            switch(kind) {
            case "send":
                line([3,11,11,3,5,3]); line([11,3,11,9]); break
            case "receive":
                line([7,2,7,12,3,8]); line([7,12,11,8]); break
            case "draft":
                line([3,1.5,9,1.5,12,4.5,12,12.5,3,12.5,3,1.5])
                line([9,1.5,9,4.5,12,4.5]); line([5,7,10,7]); line([5,9.5,9,9.5]); break
            case "request":
                c.strokeRect(1,3,12,8); line([4.5,7,9.5,7]); break
            case "bridge":
                line([1.5,4.5,12,4.5,9,1.5]); line([12,4.5,9,7.5])
                line([12.5,9.5,2,9.5,5,6.5]); line([2,9.5,5,12.5]); break
            case "stake":
                c.strokeRect(2.5,6,9,6.5); line([4.5,6,4.5,3,5.5,1.5,8.5,1.5,9.5,3,9.5,6])
                line([7,8.5,7,10.5]); break
            case "empower":
                line([8,1,2.5,8,7,8,5.5,13,11.5,5.5,7,5.5,8,1]); break
            case "zones":
                circle(7,7,5.5); line([1.5,7,12.5,7])
                line([7,1.5,4.5,4,4.5,10,7,12.5,9.5,10,9.5,4,7,1.5]); break
            case "inbox":
                line([1.5,7,4,2,10,2,12.5,7,12.5,12,1.5,12,1.5,7,5,7,6,9,8,9,9,7,12.5,7]); break
            }
        }
    }

    component DashboardAction: WalletAction {
        id: action
        property string iconKind: ""
        property string labelName: ""
        property bool pending: false
        readonly property color fg: !enabled ? fieldTheme.textMuted
            : primaryAction ? fieldTheme.textOnAccent : fieldTheme.text
        Layout.fillWidth: true
        Layout.fillHeight: true
        Layout.minimumWidth: 0
        Layout.preferredWidth: 1
        padding: 4
        opacity: enabled ? 1 : 0.68
        contentItem: Item {
            Row {
                id: actionLabel
                anchors.centerIn: parent
                spacing: 6
                ActionLineIcon {
                    objectName: "dashboardActionIcon"
                    kind: action.iconKind
                    ink: action.fg
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    objectName: action.labelName
                    text: action.text
                    width: Math.max(0, Math.min(implicitWidth, action.availableWidth - 20))
                    color: action.fg
                    font.pixelSize: action.availableWidth < 65 ? 10 : action.availableWidth < 90 ? 12 : 14
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
            Rectangle {
                objectName: "pendingRequestDot"
                visible: action.pending
                width: 8; height: 8; radius: 4
                // Violet pending dot with a dark ring so it reads on cyan.
                color: fieldTheme.notification
                border.width: 1
                border.color: fieldTheme.textOnAccent
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 5
            }
        }
    }

    readonly property bool approvalIsKeycard:
        !!(activeApproval
            && backend
            && backend.keycardAccountId
            && backend.keycardAccountId.length > 0
            && activeApproval.accountId === backend.keycardAccountId)

    readonly property bool approvalBusy:
        !!(backend && backend.approvalBusy)
    // A confirmed program submission stays visible on the dashboard while
    // the existing backend execution lock remains in force.
    readonly property bool pendingProgramSubmission: !!(backend && backend.approvalSubmitting)
    readonly property bool pendingNativeSubmission: sendDialog.opened && sendDialog.dashboardDetached
    readonly property bool pendingClaimSubmission: privateInboxDialog.opened && privateInboxDialog.dashboardDetached
    readonly property bool pendingDashboardSubmission: pendingProgramSubmission || pendingNativeSubmission || pendingClaimSubmission
    readonly property string pendingDashboardRequestId: pendingNativeSubmission ? sendDialog.submissionRequestId
        : pendingClaimSubmission ? "receipt:" + privateInboxDialog.selectedPosition
        : pendingProgramSubmission ? (activeApproval ? String(activeApproval.requestId) : programPendingRequestId) : ""
    property string programPendingRequestId: ""
    property string programPendingTerms: ""
    onPendingProgramSubmissionChanged: if (!pendingProgramSubmission) { programPendingRequestId=""; programPendingTerms="" }
    function programPendingDescription(a, fee) {
        if (!a) return ""
        var source=activityNamedAccount(a.accountId)
        if (!/^[0-9a-f]{64}$/.test(a.tokenDefinition || "")) return "Program call · " + safeAppIdentity(a.moduleName || "App") + " · By " + source
        var token=activityFungibleSymbol({kind:"public_program_call_review",tokenAction:walletTokenIsInitialization(a)?"token_initialize":"token_transfer",programId:a.publicProgramId,tokenRoute:a.tokenRoute,tokenDefinition:a.tokenDefinition}) || "Token"
        if(walletTokenIsInitialization(a)) {
            if(a.tokenRoute === "private_token_receive_link_v1")
                return "Initialize " + token + " · Holding · " + transactionAccountLabel(a.tokenPrivateRecipient,"private") + " · Fee payer · " + transactionAccountLabel(a.accountId,"public")
            return "Initialize " + token + " · For " + source
        }
        var raw=fee && validFungibleRaw(fee.tokenAmountRaw) ? fee.tokenAmountRaw : le16ToDecimal(a.tokenAmountLe16 || "")
        var amount=raw ? fungibleAmountDisplay(raw,token) : token
        var destination=/_foreign_private_token_v1$/.test(a.tokenRoute || "") ? "Another private wallet"
            : activityNamedAccount(a.destinationOwner || a.tokenPrivateRecipient || a.destinationHolding || a.destinationInput || (fee && (fee.tokenActor || fee.recipient)))
        return amount + " · From " + source + " → " + destination
    }
    readonly property bool approvalStatusUncertain: !!(backend && backend.approvalStatusUncertain)
        || !!(activeApproval && activeApproval.unsignedRetryCertified === false)

    readonly property string approvalError:
        backend && backend.approvalError
            ? backend.approvalError
            : ""

    property bool showOpenFields: false
    property bool showCreateAnother: false
    property bool showKeycardConnect: false
    property bool showKeycardDetails: false

    Connections {
        target: root.backend

        function onKeycardAccountIdChanged() {
            if (!root.backend
                    || root.backend.keycardAccountId.length !== 64) {
                root.showKeycardDetails = false
            }
        }
    }

    // A failed presence check locks the hardware dashboard.
    // This does not establish continuous card-identity verification.
    Timer {
        id: keycardPresenceTimer
        interval: 3000
        repeat: true
        running: !!root.backend
            && root.backend.keycardAccountId.length === 64

        onTriggered: {
            if (root.backend && !root.backend.keycardBusy)
                root.backend.refreshKeycard()
        }
    }

    readonly property string displayedAccountId:
        showKeycardDetails && backend
            ? backend.keycardAccountId
            : liveAccountId

    // Never display a software account's balance as a Keycard balance.
    // Hardware balance retrieval will be implemented separately.
    readonly property string displayedBalanceRaw:
        showKeycardDetails ? "" : liveBalanceRaw
    property bool privacyMode: false


    // Shared presentation roles for onboarding actions.
    component OnboardingButton: Button {
        id: control

        property string visualRole: "secondary"

        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        implicitHeight: 44
        leftPadding: 16
        rightPadding: 16
        topPadding: 8
        bottomPadding: 8

        background: Rectangle {
            radius: 11
            color: !control.enabled ? fieldTheme.inset
                : control.visualRole === "primary"
                    ? (control.down ? fieldTheme.accentPressed
                        : control.hovered ? fieldTheme.accentHover : fieldTheme.accent)
                    : control.down ? fieldTheme.hover
                        : control.hovered ? fieldTheme.hover : fieldTheme.dialog

            border.width: control.activeFocus ? 2 : 1
            border.color: !control.enabled ? fieldTheme.border
                : control.activeFocus ? fieldTheme.focus
                    : control.visualRole === "primary" ? fieldTheme.accent
                        : control.hovered ? fieldTheme.accent : fieldTheme.borderInteractive
        }

        contentItem: Text {
            text: control.text
            textFormat: Text.PlainText
            color: !control.enabled ? fieldTheme.textMuted
                : control.visualRole === "primary"
                    ? fieldTheme.textOnAccent : fieldTheme.accent
            font.pixelSize: 14
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.WordWrap
        }

        HoverHandler {
            enabled: control.enabled
            cursorShape: Qt.PointingHandCursor
        }
    }

    // Dark dialog action, so no button falls back to the platform's light
    // default style. Buttons use DialogActionButton
    // (roles: "primary", "secondary", "danger").
    component FieldBusyIndicator: BusyIndicator {
        id: indicator
        implicitWidth: 36
        implicitHeight: 36
        padding: 0
        contentItem: Item {
            implicitWidth: 36
            implicitHeight: 36
            Item {
                id: spinnerOrb
                anchors.centerIn: parent
                width: Math.min(parent.width,parent.height)
                height: width
                Repeater {
                    model: 8
                    Rectangle {
                        required property int index
                        readonly property real angle: index * Math.PI / 4
                        width: Math.max(2, spinnerOrb.width * 0.14)
                        height: width
                        radius: width / 2
                        x: spinnerOrb.width / 2 + Math.cos(angle) * spinnerOrb.width * 0.36 - width / 2
                        y: spinnerOrb.height / 2 + Math.sin(angle) * spinnerOrb.height * 0.36 - height / 2
                        color: fieldTheme.accent
                        opacity: 0.34 + 0.66 * index / 7
                    }
                }
                RotationAnimator on rotation {
                    from: 0
                    to: 360
                    duration: 900
                    loops: Animation.Infinite
                    running: indicator.running && indicator.visible
                }
            }
        }
    }

    component DialogActionButton: Button {
        id: action

        property string visualRole: "secondary"

        hoverEnabled: true
        readonly property bool hoverActive: hovered || actionHover.hovered
        implicitHeight: 38
        leftPadding: 14
        rightPadding: 14
        Accessible.name: text

        background: Rectangle {
            radius: 10
            color: !action.enabled ? fieldTheme.muted
                : action.visualRole === "primary"
                    ? (action.down ? fieldTheme.accentPressed : action.hoverActive ? fieldTheme.accentHover : fieldTheme.accent)
                    : action.visualRole === "dangerSecondary"
                        ? (action.down ? fieldTheme.pressed : action.hoverActive ? fieldTheme.errorBorder : fieldTheme.errorSoft)
                    : action.visualRole === "danger"
                        ? (action.down ? fieldTheme.pressed : action.hoverActive ? fieldTheme.hover : fieldTheme.errorSoft)
                        : (action.down ? fieldTheme.pressed : action.hoverActive ? fieldTheme.hover : fieldTheme.surfaceRaised)
            border.width: action.activeFocus ? 2 : 1
            border.color: !action.enabled ? fieldTheme.border
                : action.activeFocus ? fieldTheme.focus
                    : action.visualRole === "primary" ? fieldTheme.accent
                    : (action.visualRole === "danger" || action.visualRole === "dangerSecondary")
                        ? (action.visualRole === "dangerSecondary" && action.hoverActive ? fieldTheme.error : fieldTheme.errorBorder)
                    : action.hoverActive ? fieldTheme.borderInteractive : fieldTheme.borderStrong
            // A thin, low-opacity accent halo only on interactive focus/hover;
            // no blur, bright backgrounds or continuous animation.
            Rectangle {
                anchors.fill: parent
                anchors.margins: -2
                radius: parent.radius + 2
                color: "transparent"
                border.width: 1
                border.color: Qt.rgba(fieldTheme.accent.r, fieldTheme.accent.g, fieldTheme.accent.b, 0.20)
                visible: action.enabled && (action.hoverActive || action.activeFocus)
                z: -1
            }
        }

        HoverHandler {
            id: actionHover
            enabled: action.enabled
            cursorShape: Qt.PointingHandCursor
        }

        contentItem: Text {
            text: action.text
            textFormat: Text.PlainText
            color: !action.enabled ? fieldTheme.textMuted
                : action.visualRole === "primary" ? fieldTheme.textOnAccent
                : (action.visualRole === "danger" || action.visualRole === "dangerSecondary") ? fieldTheme.error
                : fieldTheme.text
            font.pixelSize: 13
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
    }

    component OnboardingBackButton: OnboardingButton {
        visualRole: "navigation"
        text: "← Back"
        Layout.fillWidth: false
        Layout.alignment: Qt.AlignLeft
        Layout.preferredHeight: 36
    }

    // One cinematic reveal per view instance.
    property real startupBackgroundOpacity: 0
    property real startupContentOpacity: 0
    property bool startupComplete: false
    property bool startupStarted: false
    property bool startupViewReady: false

    readonly property bool startupPresentationReady:
        visible && width > 0 && height > 0

    onStartupPresentationReadyChanged: beginStartupReveal()

    function beginStartupReveal() {
        if (!startupViewReady || startupStarted ||
            !startupPresentationReady)
            return

        if (onboardingHero.status !== Image.Ready &&
            onboardingHero.status !== Image.Error)
            return

        if (!startupPresentationTimer.running)
            startupPresentationTimer.start()
    }

    Timer {
        id: startupPresentationTimer
        interval: 250
        repeat: false

        onTriggered: {
            if (!root.startupPresentationReady ||
                root.startupStarted)
                return

            root.startupStarted = true
            startupReveal.start()
        }
    }

    Timer {
        interval: 8000
        running: root.startupViewReady && !root.startupComplete
        repeat: false

        onTriggered: {
            startupPresentationTimer.stop()
            startupReveal.stop()
            root.startupStarted = true
            root.startupBackgroundOpacity = 1
            root.startupContentOpacity = 1
            root.startupComplete = true
        }
    }

    SequentialAnimation {
        id: startupReveal

        NumberAnimation {
            target: root
            property: "startupBackgroundOpacity"
            to: 1
            duration: 1000
            easing.type: Easing.OutCubic
        }

        NumberAnimation {
            target: root
            property: "startupContentOpacity"
            to: 1
            duration: 1000
            easing.type: Easing.InOutCubic
        }

        ScriptAction {
            script: root.startupComplete = true
        }
    }


    // Dashboard entry uses the same Field landscape as startup. Wait
    // for the two explicit, scoped data outcomes (empty can be valid).
    // A bounded deadline releases the screen even if the network is slow.
    readonly property bool dashboardEntry: startupViewReady && walletState === "open"
        && !walletHomeVisible && !showKeycardDetails && recoveryPhrase.length === 0
    readonly property bool dashboardDataReady: !!backend && hasAccount && !!backend.accountsLoaded
        && backend.walletActivityLoaded === true && backend.trackedAssetsLoaded === true
        && !backend.walletBusy && !backend.accountBusy && !backgroundSyncBusy
        && (!dashboardTargetAccount.length || (!operationPending && liveAccountId === dashboardTargetAccount))
    property string dashboardTargetAccount: ""
    property bool dashboardEntryHolding: false
    property real dashboardEntryOpacity: 0
    onDashboardEntryChanged: {
        if (dashboardEntry) {
            if (!dashboardDataReady) {
                beginDashboardLoading()
            }
        } else {
            dashboardLoadDeadline.stop()
            dashboardMinimumHold.stop()
            dashboardEntryFade.stop()
            dashboardEntryHolding = false
            dashboardEntryOpacity = 0
            dashboardTargetAccount = ""
        }
    }
    function beginDashboardLoading() {
        dashboardEntryFade.stop()
        dashboardEntryHolding = true
        dashboardEntryOpacity = 1
        dashboardLoadDeadline.restart()
        dashboardMinimumHold.restart()
    }
    function selectDashboardAccount(selectedId) {
        if (receivePayerHandoff && selectedId !== receivePayerHandoff.payer) {
            receivePayerHandoff=null
            receivePayerHandoffTimer.stop()
        }
        if (!selectedId || selectedId === liveAccountId || operationPending || backgroundSyncBusy || !backend)
            return
        if (dashboardEntry) {
            dashboardTargetAccount = selectedId
            beginDashboardLoading()
        }
        runOperation("Selecting account…", function() {
            backend.selectAccount(selectedId)
        })
    }
    onDashboardDataReadyChanged: Qt.callLater(maybeRevealDashboard)
    function maybeRevealDashboard() {
        if (dashboardEntryHolding && dashboardDataReady && !dashboardMinimumHold.running)
            revealDashboard()
    }
    function revealDashboard() {
        if (!dashboardEntryHolding || dashboardEntryFade.running) return
        dashboardLoadDeadline.stop()
        dashboardMinimumHold.stop()
        dashboardEntryFade.restart()
    }
    Timer {
        id: dashboardMinimumHold
        interval: 300
        onTriggered: root.maybeRevealDashboard()
    }
    Timer {
        id: dashboardLoadDeadline
        objectName: "dashboardLoadDeadline"
        interval: 8000
        onTriggered: {
            // The ordinary network-read deadline remains bounded, but do
            // not reveal a private dashboard before its active, bounded scan
            // has produced a terminal result. A lost response releases the
            // scan flag and uses the existing recovery status instead.
            if (root.privateScanInFlight || (root.liveAccountKind === "private" && root.statusCheckPending))
                restart()
            else root.revealDashboard()
        }
    }
    SequentialAnimation {
        id: dashboardEntryFade
        NumberAnimation {
            target: root
            property: "dashboardEntryOpacity"
            to: 0
            duration: 650
            easing.type: Easing.InOutCubic
        }
        ScriptAction { script: { root.dashboardEntryHolding = false; root.dashboardTargetAccount = "" } }
    }

    Shortcut {
        sequences: [
            "Meta+L",
            "Ctrl+L"
        ]

        context: Qt.ApplicationShortcut

        onActivated:
            root.togglePrivacyMode()
    }

    Keys.onShortcutOverride:
        function(event) {
            if (event.key === Qt.Key_L
                    && ((event.modifiers & Qt.MetaModifier)
                        || (event.modifiers & Qt.ControlModifier))) {
                event.accepted = true
            }
        }

    Keys.onPressed:
        function(event) {
            if (event.key === Qt.Key_L
                    && ((event.modifiers & Qt.MetaModifier)
                        || (event.modifiers & Qt.ControlModifier))) {
                root.togglePrivacyMode()
                event.accepted = true
            }
        }

    // "", "seed" (restore from recovery phrase), "files" (open existing files)
    property string importMode: ""
    property string walletFolderUrl: ""

    function copyToClipboard(value) {
        clipboardProxy.text = value || ""
        clipboardProxy.selectAll()
        clipboardProxy.copy()
        clipboardProxy.text = ""
    }

    function togglePrivacyMode() {
        privacyMode = !privacyMode

        console.log(
            "[Field] privacy mode:",
            privacyMode ? "active" : "inactive")
    }

    function walletFileUrl(fileName) {
        if (!walletFolderUrl.length)
            return ""

        return walletFolderUrl.endsWith("/")
            ? walletFolderUrl + fileName
            : walletFolderUrl + "/" + fileName
    }

    function walletFolderDisplay() {
        if (!walletFolderUrl.length)
            return ""

        var value = walletFolderUrl

        if (value.startsWith("file://"))
            value = value.substring(7)

        return decodeURIComponent(value)
    }

    property bool operationPending: false
    // Survives the 60 ms dispatch so long async wallet operations keep their label.
    property string walletBusyLabel: ""
    // Second line of the progress overlay for the running operation.
    property string walletBusyDetail: ""
    property string operationLabel: ""
    // Restoration reuses the branded dashboard entrance, but its lifetime
    // follows the actual asynchronous operation, never the dashboard deadline.
    property bool restorePresentationRequested: false
    readonly property bool restorePresentation: restorePresentationRequested
        && (operationPending || !!(backend && backend.walletBusy))

    readonly property string walletState:
        (backend && backend.walletState) ? backend.walletState : "loading"

    readonly property string configPath:
        (backend && backend.configPath) ? backend.configPath : ""

    readonly property string storagePath:
        (backend && backend.storagePath) ? backend.storagePath : ""

    readonly property string recoveryPhrase:
        (backend && backend.recoveryPhrase) ? backend.recoveryPhrase : ""

    readonly property string savedWalletsJson:
        (backend && backend.savedWalletsJson)
            ? backend.savedWalletsJson
            : "[]"

    readonly property var savedWallets:
        parseSavedWallets(savedWalletsJson)

    readonly property bool hasSavedWallets:
        savedWallets.length > 0

    readonly property bool hasAccount:
        liveAccountId.length > 0

    readonly property bool accountsLoaded:
        !!(backend && backend.accountsLoaded)
    readonly property var accounts:
        parseSavedWallets(backend && backend.accountsJson ? backend.accountsJson : "[]")
    readonly property bool accountControlsEnabled:
        walletState === "open" && backend && !operationPending && !pendingDashboardSubmission
        && !backend.walletBusy && !backend.accountBusy

    // A restored wallet whose chain sync is not proven: balances may be stale
    // and the module refuses transaction preparation.
    readonly property bool pendingListsAvailable:
        accountControlsEnabled && accountsLoaded && !!liveAccountId && !privacyMode && !approvalVisible

    readonly property bool syncIncomplete:
        walletState === "open" && !!backend && backend.syncIncomplete === true

    readonly property string liveAccountId:
        (backend && backend.accountId) ? backend.accountId : ""

    // Saved, unsubmitted wallet requests of the selected account, including
    // inspectable blocked records. Only actionable Pending gets a light.
    readonly property var savedWalletRecords: {
        if (!backend || !backend.sendPendingTransactionsJson)
            return []
        try {
            var id = liveAccountId.toLowerCase()
            return JSON.parse(backend.sendPendingTransactionsJson).filter(function(r) {
                return String(r.accountId).toLowerCase() === id && r.status === "pending"
            })
        } catch (error) {
            return []
        }
    }
    readonly property int savedWalletRequestCount: savedWalletRecords.filter(function(r) {
        return r.outcomeUnknown !== true && !sendDialog.requestReviewBlocked(r.requestId)
    }).length + walletProgramDrafts.length

    readonly property string liveAccountKind:
        (backend && backend.accountKind) ? backend.accountKind : ""

    readonly property string liveBalanceRaw:
        (backend && backend.balanceRaw) ? backend.balanceRaw : ""

    readonly property string liveError:
        (backend && backend.walletError) ? backend.walletError : ""

    function walletMatches(wallet) {
        if (!backend || !wallet)
            return false

        return wallet.configPath === backend.configPath
            && wallet.storagePath === backend.storagePath
    }

    // The historical shared_default schema now identifies Field's own default vault.
    function walletKindLabel(wallet) {
        return wallet && wallet.shared === true ? "  ·  default wallet" : ""
    }

    function restoreStateLabel(state) {
        if (state === "interrupted") return "  ·  restore interrupted"
        if (state === "incomplete") return "  ·  restore not finished"
        if (state === "completed_unconfirmed") return "  ·  restore not confirmed"
        if (state === "unreadable") return "  ·  restore state unreadable"
        return ""
    }

    function restoreStateExplanation(wallet) {
        if (!wallet)
            return ""
        var name = wallet.name || "this wallet"
        var folder = wallet.folder || ""
        if (wallet.restoreState === "interrupted")
            return "The restore of " + name + " appears to have stopped before any wallet was "
                + "created, but its marker alone cannot prove where the files in its folder came "
                + "from. Field keeps them unchanged and will not open or remove them. Restore "
                + "again under a new name. The files stay in " + folder
                + ". Remove them yourself only when you are sure you no longer need them."
        if (wallet.restoreState === "completed_unconfirmed")
            return "The restore of " + name + " appears to have saved, but Field closed before "
                + "confirming it, and its marker alone cannot prove the wallet in its folder holds "
                + "the keys of your recovery phrase. Field keeps it unchanged and will not open it. "
                + "Restore again under a new name. The files stay in " + folder
                + ". Remove them yourself only when you are sure you no longer need them."
        if (wallet.restoreState === "incomplete")
            return "The restore of " + name + " did not finish, so the wallet in its folder may "
                + "not hold the keys of your recovery phrase. Field keeps it unchanged and will "
                + "not open it. Restore again under a new name. The files stay in " + folder
                + ". Remove them yourself only when you are sure you no longer need them."
        return "The restore marker of " + name + " is not one Field wrote or understands. "
            + "Field keeps the wallet unchanged and will not open it. Restore again under a new "
            + "name, or inspect the folder yourself: " + folder + "."
    }

    function requestWalletOpen(wallet) {
        if (!backend || !wallet)
            return

        walletHomeNotice = ""

        // Already-current wallet: simply return to it.
        if (walletState === "open"
                && walletMatches(wallet)) {
            walletHomeVisible = false
            return
        }

        // The runtime owns one live wallet handle per session.
        // Do not attempt a fake hot switch.
        if (walletState === "open") {
            walletHomeVisible = true
            walletHomeNotice =
                "Restart Field Wallet (in Basecamp, restart Basecamp), then open "
                + (wallet.name || "this wallet")
                + " here. Only one wallet can be open per session."
            return
        }

        // A restore that did not prove its outcome is kept as it is and never
        // opened; explain its state and offer only the safe action, if any.
        if (wallet.restoreState) {
            restoreRecoveryDialog.wallet = wallet
            restoreRecoveryDialog.open()
            return
        }

        // Backup never confirmed for this wallet (Field closed after
        // creation): ask about this wallet before it can be unlocked.
        if (wallet.recoveryPending === true) {
            pendingBackupDialog.wallet = wallet
            pendingBackupDialog.open()
            return
        }

        promptWalletUnlock(wallet.configPath,
                           wallet.storagePath,
                           wallet.name || "wallet")
    }

    function promptWalletUnlock(config, storage, name) {
        if (!backend || !config || !storage)
            return

        unlockWalletDialog.configPath = config
        unlockWalletDialog.storagePath = storage
        unlockWalletDialog.walletName = name || "wallet"
        unlockWalletDialog.open()
    }

    function activeWalletName() {
        for (var i = 0; i < savedWallets.length; ++i) {
            if (walletMatches(savedWallets[i]))
                return savedWallets[i].name || "LEZ Wallet"
        }

        return "LEZ Wallet"
    }

    function parseSavedWallets(raw) {
        try {
            var value = JSON.parse(raw)

            if (Array.isArray(value))
                return value
        } catch (error) {
        }

        return []
    }

    function validWalletName(name) {
        if (!name)
            return false

        if (name.length === 0 ||
            name.length > 48 ||
            name === "default")
            return false

        return /^[A-Za-z0-9_-]+$/.test(name)
    }

    function shortAccount(accountId) {
        if (!accountId ||
            accountId.length === 0)
            return "No account"

        if (accountId.length <= 16)
            return accountId

        return accountId.substring(0, 8)
            + "..."
            + accountId.substring(
                accountId.length - 6)
    }

    // LEZ account address text (LEZ v0.4.1 AccountId Display/FromStr, as in
    // the official wallet and CLI): Base58, Bitcoin alphabet, one '1' per
    // leading zero byte, exactly 32 bytes. Field keeps 64 lowercase hex
    // internally; these convert only for display, copying and input. The
    // backend decodes input independently (AccountAddressCodec.h) and the
    // prepared request must match both.
    readonly property string base58Alphabet:
        "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz"

    function base58FromAccountHex(hex) {
        if (typeof hex !== "string" || !/^[0-9a-fA-F]{64}$/.test(hex))
            return ""
        var bytes = []
        for (var i = 0; i < 64; i += 2)
            bytes.push(parseInt(hex.substring(i, i + 2), 16))
        var zeros = 0
        while (zeros < bytes.length && bytes[zeros] === 0)
            ++zeros
        var digits = []   // base 58, least significant first
        for (var b = 0; b < bytes.length; ++b) {
            var carry = bytes[b]
            for (var j = 0; j < digits.length; ++j) {
                carry += digits[j] * 256
                digits[j] = carry % 58
                carry = Math.floor(carry / 58)
            }
            while (carry > 0) {
                digits.push(carry % 58)
                carry = Math.floor(carry / 58)
            }
        }
        var out = ""
        for (var z = 0; z < zeros; ++z)
            out += "1"
        for (var k = digits.length - 1; k >= 0; --k)
            out += base58Alphabet.charAt(digits[k])
        return out
    }

    function accountHexFromBase58(text) {
        if (typeof text !== "string" || text.length === 0 || text.length > 44)
            return ""
        var number = []   // base 256, least significant first
        var zeros = 0
        var leading = true
        for (var i = 0; i < text.length; ++i) {
            var value = base58Alphabet.indexOf(text.charAt(i))
            if (value < 0)
                return ""
            if (leading && value === 0) {
                ++zeros
                continue
            }
            leading = false
            var carry = value
            for (var j = 0; j < number.length; ++j) {
                carry += number[j] * 58
                number[j] = carry & 0xff
                carry = carry >> 8
            }
            while (carry > 0) {
                number.push(carry & 0xff)
                carry = carry >> 8
            }
        }
        if (zeros + number.length !== 32)
            return ""
        var hex = ""
        for (var z = 0; z < zeros; ++z)
            hex += "00"
        for (var k = number.length - 1; k >= 0; --k)
            hex += (number[k] < 16 ? "0" : "") + number[k].toString(16)
        return hex
    }

    // Typed or pasted public recipient (64 hex either case, Base58, or the
    // upstream CLI's "Public/<base58>") as the internal lowercase hex, or ""
    // when it is not a valid address. "Private/..." is refused.
    function accountIdFromAddress(text) {
        var value = typeof text === "string" ? text.trim() : ""
        if (value.indexOf("Public/") === 0)
            return accountHexFromBase58(value.substring(7))
        if (value.length === 64)
            return /^[0-9a-fA-F]{64}$/.test(value) ? value.toLowerCase() : ""
        return accountHexFromBase58(value)
    }

    // Canonical Base58 address of a public account identifier.
    function publicAddress(accountId) {
        return base58FromAccountHex(accountId) || (accountId || "")
    }

    // Account identifiers of either kind show and copy as canonical Base58,
    // as upstream does for public and private AccountIds (display only).
    function accountAddress(accountId, accountKind) {
        return publicAddress(accountId)
    }

    // Send and Drafts are bound to the dialog's source, not the current
    // selection's display name. Never use the legacy hex fallback for a
    // friendly address; the internal identifier is Advanced-only.
    function transactionDisplayAddress(accountId) {
        if (privacyMode)
            return "Hidden in Privacy Mode"
        return base58FromAccountHex(accountId) || "Address unavailable"
    }

    function transactionAccountLabel(accountId, accountKind) {
        if (privacyMode)
            return "Hidden in Privacy Mode"
        var canonical = base58FromAccountHex(accountId)
        if (!canonical || (accountKind !== "public" && accountKind !== "private"))
            return "Account unavailable"
        var kindLabel = accountKind === "private" ? "Private account" : "Public account"
        var id = accountId.toLowerCase()
        for (var i = 0; i < accounts.length; ++i) {
            var entry = accounts[i]
            if (String(entry.accountId).toLowerCase() === id) {
                if (entry.accountKind !== accountKind || !accountsLoaded || walletState !== "open")
                    return "Account unavailable"
                var name = safeAppIdentity(entry.name || kindLabel)
                return name + " · " + shortAccount(canonical)
            }
        }
        return kindLabel + " · " + shortAccount(canonical) + " (label unavailable)"
    }

    // The reviewed fee payer is returned by Core as Base58. Decode only a
    // complete canonical account identity; never substitute the selected
    // account for a different or malformed payer in the review.
    function reviewedFeePayerId(payer) {
        if (typeof payer !== "string" || !payer.length)
            return ""
        if (/^[0-9a-fA-F]{64}$/.test(payer))
            return payer.toLowerCase()
        var hex = accountHexFromBase58(payer)
        return hex && base58FromAccountHex(hex) === payer ? hex : ""
    }

    function reviewedFeePayerLabel(payer, sender, kind) {
        if (privacyMode)
            return "Hidden in Privacy Mode"
        var id = reviewedFeePayerId(payer)
        if (!id || !/^[0-9a-fA-F]{64}$/.test(sender || ""))
            return "Account unavailable"
        if (id !== sender.toLowerCase())
            return "Fee payer does not match sender"
        return transactionAccountLabel(id, kind)
    }

    // Public account readiness from the backend, used only when it belongs
    // to the open wallet. LEZ Core 0.8.0 can prove that an account exists but
    // not that it does not, so the states are checking, ready and
    // unable_to_verify; nothing is ever shown as absent.
    readonly property var accountReadiness: {
        if (!backend || !backend.accountReadinessJson)
            return null
        try {
            var value = JSON.parse(backend.accountReadinessJson)
            return value && value.storagePath === backend.storagePath
                && value.accounts && typeof value.accounts === "object"
                ? value : null
        } catch (error) {
            return null
        }
    }

    // {state, code} for a public account of the open wallet, else null.
    function readinessFor(accountId, accountKind) {
        if (accountKind !== "public" || !accountReadiness || !accountId)
            return null
        var entry = accountReadiness.accounts[String(accountId).toLowerCase()]
        if (!entry || ["checking", "ready", "unable_to_verify"].indexOf(entry.state) < 0)
            return null
        return entry
    }

    function readinessLabel(entry) {
        if (!entry)
            return ""
        if (entry.state === "ready")
            return "Ready"
        if (entry.state === "checking")
            return "Checking…"
        return "Unable to verify"
    }

    function accountKindLabel() {
        if (!liveAccountKind ||
            liveAccountKind.length === 0)
            return "loading account"

        return liveAccountKind
            .charAt(0)
            .toUpperCase()
            + liveAccountKind.substring(1)
            + " account"
    }

    function selectedAccountName() {
        for (var i = 0; i < accounts.length; ++i) {
            if (accounts[i].accountId === liveAccountId)
                return accounts[i].name || accountKindLabel()
        }
        return "No account selected"
    }

    function accountSummary() {
        var privateCount = 0
        for (var i = 0; i < accounts.length; ++i) {
            if (accounts[i].accountKind === "private")
                privateCount++
        }
        return (accounts.length - privateCount) + " public · " + privateCount + " private"
    }

    onPrivacyModeChanged: {
        if (privacyMode) {
            receivePayerHandoff=null
            receivePayerHandoffTimer.stop()
            walletMenu.close()
            accountMenu.close()
            accountManager.close()
            emptyRequestsDialog.close()
            emptyDraftsDialog.close()
        }
    }

    onStoragePathChanged: {
        receivePayerHandoff=null
        receivePayerHandoffTimer.stop()
        activityAllAccounts = false
        walletMenu.close()
        accountMenu.close()
        accountManager.close()
        emptyRequestsDialog.close()
        emptyDraftsDialog.close()
    }

    readonly property bool backgroundSyncBusy: !!backend && backend.backgroundSyncInFlight === true
    readonly property bool statusCheckPending: !!backend && backend.executionStatusPending === true
    readonly property bool otherForegroundActive: sendDialog.visible || tokenDialog.visible ||
        receiveDialog.visible || accountManager.visible || zoneBindDialog.visible ||
        emptyRequestsDialog.visible || emptyDraftsDialog.visible || approvalVisible || operationPending || walletMenu.visible || accountMenu.visible
    readonly property bool foregroundActive: otherForegroundActive || privateInboxDialog.visible
    // A list-only Inbox opened during catch-up is a read-only view. Let the
    // existing idle scanner finish, while preserving the ordinary foreground
    // exclusion for all receipt details/review/claim and other dialogs.
    readonly property bool syncForegroundActive: otherForegroundActive ||
        (privateInboxDialog.visible && (!privateInboxDialog.catchupListOnly ||
            privateInboxDialog.selectedPosition.length > 0 || privateInboxDialog.busy))
    onSyncForegroundActiveChanged: {
        if (backend && backend.setForegroundActive)
            backend.setForegroundActive(syncForegroundActive)
    }
    onForegroundActiveChanged: {
        if (!foregroundActive)
            Qt.callLater(refreshPrivateInbox)
    }

    function refreshWallet() {
        if (backgroundSyncBusy || pendingDashboardSubmission || (backend && backend.privateReceiptBusy))
            return
        if (backend)
            backend.refreshWallet()
    }

    function refreshApprovals() {
        if (backgroundSyncBusy || pendingDashboardSubmission || (backend && backend.privateReceiptBusy))
            return
        if (backend && root.walletState === "open" && !root.privacyMode)
            backend.refreshConnections()

        if (backend && !backend.approvalBusy)
            backend.refreshApprovals()
    }

    function refreshExecutionAvailability() {
        if (backgroundSyncBusy || (backend && backend.privateReceiptBusy))
            return
        if (backend && walletState === "open"
                && !backend.sendExecuteBusy
                && backend.refreshExecutionAvailability)
            backend.refreshExecutionAvailability()
    }

    function runOperation(label, action, detail, brandedRestore) {
        if (operationPending || backgroundSyncBusy || pendingDashboardSubmission)
            return

        root.forceActiveFocus()

        operationLabel = label
        walletBusyLabel = label
        walletBusyDetail = detail || ""
        restorePresentationRequested = brandedRestore === true
        operationPending = true
        operationTimer.action = action
        operationTimer.restart()
    }

    Timer {
        id: operationTimer

        interval: 60
        repeat: false
        property var action: null

        onTriggered: {
            var pendingAction = action
            action = null

            if (pendingAction)
                pendingAction()

            root.operationPending = false
            root.operationLabel = ""
            if (!root.backend || !root.backend.walletBusy)
                root.restorePresentationRequested = false
        }
    }

    Connections {
        target: root.backend
        ignoreUnknownSignals: true
        function onWalletBusyChanged() {
            if (root.backend && !root.backend.walletBusy && !root.operationPending) {
                root.walletBusyLabel = ""
                root.walletBusyDetail = ""
                root.restorePresentationRequested = false
            }
        }
    }

    // Activity is read from the local request journal, so it survives
    // restarts. Status checks against the chain only run when the user asks.
    readonly property var activityEntries:
        parseActivity(backend && backend.walletTransactionsJson
            ? backend.walletTransactionsJson : "[]")

    // Activity shows the selected account's own requests (as sender or
    // recipient) unless the user chooses All accounts. Only local requests
    // are listed: no remote history and no recipient credit is invented.
    property bool activityAllAccounts: false
    // Scope only against the current verified selected account. A foreign
    // private recipient is a receive key, not an owned account identifier.
    // Older/malformed route information cannot prove an unrelated account.
    function activityReceiveLinkInitialization(entry) {
        return entry.kind === "public_program_call_review" && entry.tokenAction === "token_initialize"
            && entry.tokenRoute === "private_token_receive_link_v1" && entry.moduleName === "Field Wallet"
            && entry.programId === "d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
            && !!zoneBinding && zoneBinding.pendingReopen === false
            && zoneBinding.zoneId === "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb"
            && (!(entry.outcome === "applied" || entry.outcome === "reverted") || entry.receiptZone === zoneBinding.zoneId)
            && /^[0-9a-f]{64}$/.test(entry.tokenDefinition || "")
            && /^[0-9a-f]{64}$/.test(entry.tokenActor || "") && entry.tokenActor !== entry.tokenDefinition
            && entry.tokenActor !== entry.accountId
            && accounts.some(function(a) { return a.accountId === entry.accountId && a.accountKind === "public" })
            && accounts.some(function(a) { return a.accountId === entry.tokenActor && a.accountKind === "private" })
    }
    function activityAccountScope(entry) {
        var id = String(liveAccountId || "").toLowerCase()
        var from = String(entry.accountId || "").toLowerCase()
        var to = String(entry.destinationAccountId || "").toLowerCase()
        var payer = String(entry.feePayerId || "").toLowerCase()
        var valid = /^[0-9a-f]{64}$/
        if (!valid.test(id) || !valid.test(from))
            return "ambiguous"
        if (activityReceiveLinkInitialization(entry) && entry.outcome !== "pending" && entry.tokenActor === id) return "involved"
        if (entry.tokenAction === "token_transfer" && (entry.tokenActor === id ||
            (entry.tokenRoute==="public_associated_token_v1" && entry.destinationOwner===id) ||
            entry.activityAssociatedOwner===id)) return "involved"
        if (id === from || (valid.test(payer) && id === payer))
            return "involved"
        if (entry.kind === "private_receipt")
            return valid.test(to) && valid.test(payer) ? "unrelated" : "ambiguous"
        if (entry.kind === "public_program_call_review")
            return valid.test(from) ? "unrelated" : "ambiguous"
        var unknownPayer = entry.feePayerScopeUnknown === true || (payer && !valid.test(payer))
        var ownedOrPublic = ["public_native_transfer", "private_to_public_native_transfer",
            "public_to_owned_private_native_transfer", "private_to_owned_private_native_transfer",
            "private_to_foreign_public_native_transfer"]
        var foreign = ["public_to_foreign_private_native_transfer",
            "private_to_foreign_private_native_transfer"]
        if (ownedOrPublic.indexOf(entry.kind) >= 0) {
            if (!valid.test(to)) return "ambiguous"
            return id === to ? "involved" : unknownPayer ? "ambiguous" : "unrelated"
        }
        if (foreign.indexOf(entry.kind) >= 0)
            return valid.test(to) && !unknownPayer ? "unrelated" : "ambiguous"
        return "ambiguous"
    }
    function activityUnresolved(entry) {
        return ["pending","executing","submitted","included","indeterminate"].indexOf(entry.outcome)>=0
    }
    // A missing hash is not evidence that a request failed or was never sent.
    // Prepared drafts and active execution without a hash are normal; only
    // uncertain/submitted/included records with missing evidence need attention.
    function activityNeedsAttention(entry) {
        return !!entry && ["indeterminate","submitted","included"].indexOf(entry.outcome) >= 0
            && !isTxHash(entry.txHash)
    }
    readonly property int activityAttentionCount: visibleActivityEntries.filter(activityNeedsAttention).length
    function activityInvestigationText(entry) {
        if (!activityNeedsAttention(entry)) return ""
        var evidence = entry.initialFeeCheckUnverified === true
            ? "The initial fee check could not be verified."
            : "Field has no verified transaction hash for this request."
        if (isTxHash(entry.unverifiedTxHash))
            evidence += " A possible hash was recorded, but it is not verified."
        const previewReasons={
            preview_scope_unverified:"The current wallet or zone could not be verified for draft recovery.",
            preview_quarantine:"Local transaction recovery evidence is unresolved.",
            preview_phase_unverified:"The saved record does not confirm that the initial unsigned check completed.",
            preview_result_unverified:"The saved fee result does not match a recognized unsigned check.",
            preview_attempt_unverified:"The local attempt records do not prove that submission was never attempted.",
            preview_recovery_pending:"The draft recovery has not been saved successfully."
        }
        const reason=previewReasons[entry.previewRecoveryBlocker]
        if(reason) evidence += " Request #" + String(entry.requestId) + ": " + reason
        return evidence + " Field cannot check a receipt without a verified hash. The request remains unresolved. Do not retry or resend."
    }
    function activityHasReceiptBlock(entry) {
        return /^[1-9][0-9]{0,19}$/.test(String(entry.receiptBlock||""))
    }
    readonly property var visibleActivityEntries: {
        // The transient submission card represents the same request, never a
        // second row. Once it disappears the durable unresolved journal row
        // stays above terminal activity.
        var entries=activityEntries.filter(function(e){return !pendingDashboardRequestId || String(e.requestId)!==pendingDashboardRequestId})
        if (!activityAllAccounts && liveAccountId)
            entries=entries.filter(function(e) { return activityAccountScope(e) === "involved" })
        var pending=entries.filter(activityUnresolved)
        var recent=entries.filter(function(e){return !activityUnresolved(e)})
        // All compared heights were verified by the backend. Decimal strings
        // preserve full u64 precision. Older records lack a verified block;
        // retain journal order for them instead of inventing a timestamp.
        recent=recent.map(function(e,i){return {entry:e,index:i}}).sort(function(a,b){
            var ax=activityHasReceiptBlock(a.entry),bx=activityHasReceiptBlock(b.entry)
            if(ax!==bx)return ax?-1:1
            if(ax&&bx){
                var x=a.entry.receiptBlock,y=b.entry.receiptBlock
                if(x.length!==y.length)return y.length-x.length
                if(x!==y)return x>y?-1:1
            }
            return a.index-b.index
        }).map(function(e){return e.entry})
        return pending.concat(recent)
    }
    readonly property int unresolvedActivityCount: visibleActivityEntries.filter(activityUnresolved).length
    // Transaction hashes: exactly 64 lowercase hex, never a 0x prefix.
    function isTxHash(value) {
        return /^[0-9a-f]{64}$/.test(String(value || ""))
    }
    // Only the verified official testnet zone has an explorer (Core
    // explorer_link.h); the link is copied, never opened or fetched.
    function explorerLink(hash) {
        var prefix = backend && backend.explorerTransactionPrefix
            ? String(backend.explorerTransactionPrefix) : ""
        if (prefix !== "https://explorer.testnet.lez.logos.co/transaction/" || !isTxHash(hash))
            return ""
        return prefix + hash
    }
    property string copiedActivityKey: ""
    property string checkingActivityRequestId: ""
    Connections {
        target: root.backend
        ignoreUnknownSignals: true
        function onWalletPollBusyChanged() {
            if (!root.backend.walletPollBusy) root.checkingActivityRequestId = ""
        }
        function onPrivateReceiptBusyChanged() {
            if (!root.backend.privateReceiptBusy && root.checkingActivityRequestId.indexOf("receipt:") === 0)
                root.checkingActivityRequestId = ""
        }
    }
    function copyActivityValue(key, value) {
        if (privacyMode || !value)
            return
        copyToClipboard(value)
        copiedActivityKey = key
        copiedActivityTimer.restart()
    }
    Timer {
        id: copiedActivityTimer
        interval: 2000
        onTriggered: root.copiedActivityKey = ""
    }

    // Private balance freshness (backend privateSyncState / Core
    // sync_freshness.h). Only a verified sync moves "Last synced".
    property double clockMs: Date.now()
    Timer {
        interval: 30000
        running: root.walletState === "open"
        repeat: true
        onTriggered: root.clockMs = Date.now()
    }
    function ageText(ms) {
        if (!(ms > 0))
            return "never"
        var minutes = Math.floor(Math.max(0, clockMs - ms) / 60000)
        if (minutes < 1)
            return "just now"
        if (minutes < 60)
            return minutes + " min ago"
        var hours = Math.floor(minutes / 60)
        if (hours < 48)
            return hours + " h ago"
        return Math.floor(hours / 24) + " days ago"
    }
    readonly property string privateSyncState:
        backend && backend.privateSyncState ? String(backend.privateSyncState) : ""
    readonly property bool privateBalanceCurrent: privateSyncState === "synced"
    readonly property bool privateScanInFlight: !!backend && backend.privateScanInFlight === true
    readonly property var privateScanProgress: {
        try {
            var p = JSON.parse(backend && backend.privateScanProgressJson || "{}")
            if (Number.isSafeInteger(p.scannedBlock) && Number.isSafeInteger(p.targetBlock)
                    && p.scannedBlock >= 0 && p.targetBlock > 0 && p.scannedBlock <= p.targetBlock)
                return p
        } catch (e) {}
        return null
    }
    readonly property bool privateScanVisible: liveAccountKind === "private" && !privacyMode
        && privateSyncState === "syncing" && (privateScanInFlight || privateSyncActive || !!privateScanProgress)
    readonly property real privateScanFraction: privateScanProgress
        ? privateScanProgress.scannedBlock / privateScanProgress.targetBlock : 0

    // "syncing" can also mean verified partial progress between batches.
    // Animate only while a private operation is actually in flight.
    readonly property bool privateSyncActive:
        liveAccountKind === "private" && privateSyncState === "syncing"
        && (backgroundSyncBusy || !!(backend && backend.accountBusy))
    readonly property bool assetsRefreshActive:
        !!(backend && backend.assetsRefreshInFlight === true)
    readonly property string assetsRefreshError:
        backend && backend.assetsRefreshError ? String(backend.assetsRefreshError) : ""
    readonly property string privateSyncText: {
        var last = backend ? Number(backend.privateLastSyncedMs || 0) : 0
        switch (privateSyncState) {
        case "syncing":
            if (privateScanVisible && privateScanProgress)
                return (privateSyncActive ? "Syncing private history · " : "Catching up private history · ") + Math.floor(privateScanFraction * 100)
                    + "% · " + privateScanProgress.scannedBlock.toLocaleString(Qt.locale("en_US"), "f", 0)
                    + " / " + privateScanProgress.targetBlock.toLocaleString(Qt.locale("en_US"), "f", 0) + " blocks"
            if (privateScanInFlight)
                return "Syncing private history · checking chain…"
            return (privateSyncActive ? "Syncing private state…" : "Private sync incomplete")
                + " · last synced " + ageText(last)
        case "never":
            return "Never synced · balance may be out of date"
        case "synced":
            return "Last synced " + ageText(last)
        case "stale":
            return "Last synced " + ageText(last) + " · out of date, sync before relying on it"
        case "failed":
            return "Sync failed · last synced " + ageText(last) + " · balance may be out of date"
        }
        return ""
    }

    function parseActivity(raw) {
        try {
            var list = JSON.parse(raw)
            return Array.isArray(list) ? list.slice().reverse() : []
        } catch (e) {
            return []
        }
    }

    // Inclusion only means the transaction is in a block; lez_core cannot
    // yet tell us whether it executed, so it is never shown as success.
    function activityLabel(outcome, initialFeeCheckUnverified) {
        switch (outcome) {
        case "pending": return "Prepared · not submitted"
        case "executing": return "Sending…"
        case "submitted": return "Submitted · waiting to appear on chain"
        // Inclusion comes from the sequencer's report, not from the wallet's
        // own verification of the chain, and says nothing about success.
        case "included": return "Reported included by sequencer · outcome not verified"
        case "applied": return "Applied · sequencer receipt"
        case "reverted": return "Reverted · sequencer receipt"
        case "failed": return "Not sent"
        // Activity lists only wallet requests, which become Rejected only by
        // an explicit cancellation in this wallet (cancelWalletPending).
        case "rejected": return "Canceled · never sent"
        case "indeterminate": return initialFeeCheckUnverified === true
            ? "Fee check unverified · do not retry" : "Unknown outcome · do not resend"
        }
        return "Unknown state"
    }

    function activityColor(outcome) {
        if (outcome === "indeterminate")
            return fieldTheme.warning
        if (outcome === "reverted" || outcome === "failed")
            return fieldTheme.error
        if (outcome === "rejected" || outcome === "pending")
            return root.secondary
        if (outcome === "included")
            return fieldTheme.warning
        if (outcome === "applied")
            return fieldTheme.success
        if (outcome === "submitted" || outcome === "executing")
            return root.cyan
        return root.primary
    }

    // Direction is relative to the selected account; the execution label
    // remains separate, so a draft/canceled/unknown entry never claims credit.
    function activityAccountLabel(accountId) {
        if (privacyMode) return "Hidden in Privacy Mode"
        var id = String(accountId || "").toLowerCase()
        for (var i=0; i<accounts.length; ++i) {
            var account=accounts[i]
            if (String(account.accountId).toLowerCase()===id)
                return transactionAccountLabel(id,account.accountKind)
        }
        return shortAccount(transactionDisplayAddress(id))
    }
    function activityDirection(entry) {
        if (activityAllAccounts || !liveAccountId) return ""
        var selected=String(liveAccountId).toLowerCase()
        var sender=String(entry.accountId || "").toLowerCase()
        var receiver=String(entry.destinationAccountId || "").toLowerCase()
        if (sender===selected && receiver===selected) return "Self · "
        if (sender===selected) return "Outgoing · "
        if (receiver===selected && !/_foreign_private_/.test(entry.kind || "")) return "Incoming · "
        return String(entry.feePayerId || "").toLowerCase()===selected ? "Fee payer · " : ""
    }
    function isReceiptFeePayerView(entry) {
        return entry.kind === "private_receipt" && !activityAllAccounts
            && String(liveAccountId || "").toLowerCase() === String(entry.feePayerId || "").toLowerCase()
            && String(entry.destinationAccountId || "").toLowerCase() !== String(liveAccountId || "").toLowerCase()
    }
    // Activity is wallet/zone-scoped by Core. Only the pinned deployment and
    // exact official definitions have a known display precision. Unrecognized
    // programs/definitions, legacy unbound records and other zones stay raw.
    function activityFungibleSymbol(entry) {
        if (!entry || !zoneBinding || zoneBinding.pendingReopen === true)
            return ""
        if (entry.kind === "private_receipt") return receiptFungibleSymbol(entry)
        var program = entry.kind === "token_transfer" ? entry.tokenProgramId : entry.kind === "public_program_call_review" && entry.tokenAction
            ? entry.programId : ""
        if (entry.kind === "public_program_call_review" &&
                (entry.tokenRoute === "public_associated_token_v1" ||
                 entry.tokenRoute === "public_associated_to_owned_private_token_v1" ||
                 entry.tokenRoute === "public_associated_to_foreign_private_token_v1") &&
                program === "b1299858809b9be2983f9bb716da31c376bcc5057fb3b6ff22a30ea6e79a5541")
            program = "d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
        return canonicalFungibleDeployment(zoneBinding.zoneId, program)
            ? publishedFungibleSymbol(entry.kind === "token_transfer" ? entry.tokenDefinitionId : entry.tokenDefinition) : ""
    }
    function activityRawTokenAmount(entry) {
        if (entry && entry.kind === "private_receipt" && entry.creditKind === "token")
            return receiptTokenRaw(entry)
        if (!activityFungibleSymbol(entry)) return ""
        var raw = entry.kind === "token_transfer" ? le16ToDecimal(entry.amountLe16Hex)
            : entry.tokenAction === "token_transfer" ? le16ToDecimal(entry.tokenAmountLe16) : ""
        return validFungibleRaw(raw) ? raw : ""
    }
    function activityTokenAmount(entry) {
        return fungibleAmountDisplay(le16ToDecimal(entry.tokenAmountLe16), activityFungibleSymbol(entry))
    }
    // Inbox and claim-review records carry creditKind, tokenProgram and
    // tokenDefinition, not Activity's synthetic kind discriminator.
    // Published precision belongs to the exact definition+program+zone;
    // an identity-level display fact is not execution/source attestation.
    function receiptFungibleSymbol(entry) {
        if (!entry || entry.creditKind !== "token" || !zoneBinding
                || zoneBinding.pendingReopen !== false
                || (entry.zoneId && entry.zoneId !== zoneBinding.zoneId)
                || !canonicalFungibleDeployment(zoneBinding.zoneId, entry.tokenProgram))
            return ""
        return publishedFungibleSymbol(entry.tokenDefinition)
    }
    function receiptTokenRaw(entry) {
        if (!entry || entry.creditKind !== "token") return ""
        var raw = entry.amountBaseUnits
        return raw === "0" || validFungibleRaw(raw) ? raw : ""
    }
    function receiptAmount(entry) {
        if (!entry) return "—"
        if (entry.creditKind === "token") {
            var raw = receiptTokenRaw(entry)
            if (raw === "") return "Token amount unavailable"
            var symbol = receiptFungibleSymbol(entry)
            if (!symbol) return "Token amount · precision unavailable"
            return raw === "0" ? "0 " + symbol : fungibleAmountDisplay(raw, symbol)
        }
        return formatBaseUnits(entry.amountBaseUnits)
    }
    function privateReceiptReviewFailureText(code, unknown) {
        if (unknown) {
            if (code === "receipt_review_transport_unavailable")
                return "Fee review did not return. Refresh receipt status before trying another review."
            if (code === "receipt_attempt_already_recorded")
                return "An attempt is already recorded for this payment. Check its status before taking further action."
            if (code === "operation_in_progress")
                return "The wallet is still completing another operation. Refresh receipt status when it is ready."
            if (code === "private_sync_stale" || code === "token_receipt_sync_stale")
                return "Private synchronization is not current. Close Inbox, sync the private account, then refresh receipt status."
            if (code === "receipt_journal_unverified")
                return "The receipt attempt record could not be verified. Check receipt status before another review."
            return "Fee review outcome could not be verified. Refresh receipt status before trying another review."
        }
        var text = "The fee could not be verified."
        switch (code) {
        case "private_sync_stale": case "token_receipt_sync_stale":
            text = "Private synchronization is not current. Close Inbox, sync the private account, then review again."; break
        case "token_receipt_head_changed":
            text = "The network advanced while checking the fee. Sync if needed, then review again."; break
        case "token_receipt_artifact_unverified": case "token_receipt_catalog_unavailable":
            text = "The token program evidence could not be verified."; break
        case "token_receipt_holding_unverified":
            text = "The matching private token holding could not be verified."; break
        case "token_receipt_payer_unverified":
            text = "The selected public fee payer could not be verified."; break
        case "insufficient_public_fee_balance":
            text = "The public fee payer does not have enough native funds for the reviewed maximum."; break
        case "pending_credit_changed": case "token_receipt_message_changed":
            text = "The selected payment changed or is no longer available. Refresh Inbox before reviewing again."; break
        case "pending_list_unavailable":
            text = "The pending payments list is unavailable. Refresh Inbox when the network is ready."; break
        case "token_receipt_context_unverified": case "token_receipt_context_changed": case "wallet_changed":
            text = "The wallet or payment verification context changed. Refresh and review again."; break
        case "request_quarantined":
            text = "An unresolved wallet operation must be checked before another fee review."; break
        case "wallet_session_unavailable": case "token_receipt_message_binding_unavailable":
            text = "The required wallet receipt operation is unavailable."; break
        }
        return text + " Nothing submitted from this review."
    }
    function privateReceiptActivityLabel(entry) {
        if(entry.outcome !== "applied") return activityLabel(entry.outcome, entry.initialFeeCheckUnverified)
        if(entry.creditKind === "token") return isReceiptFeePayerView(entry) ? "Fee paid · token claim" : "Tokens received · private claim"
        if(isReceiptFeePayerView(entry)) return entry.creditKind === "fee_refund"
            ? "Fee paid · refund claim" : "Fee paid · private claim"
        return entry.creditKind === "fee_refund" ? "Refund received · private claim" : "Received · private claim"
    }
    function activityNamedAccount(id) {
        if (privacyMode) return "Hidden in Privacy Mode"
        var key = String(id || "").toLowerCase()
        if (!/^[0-9a-f]{64}$/.test(key)) return "Account unavailable"
        var owned = accounts.find(function(a) { return String(a.accountId).toLowerCase() === key })
        return owned ? String(owned.name || (owned.accountKind === "private" ? "Private account" : "Public account"))
            : activityAccountLabel(key)
    }
    function activityTransferDirection(entry) {
        var sender=String(entry.accountId || "").toLowerCase()
        var receiver=String(entry.destinationAccountId || "").toLowerCase()
        if (entry.tokenAction === "token_transfer") {
            if (/_to_foreign_private_token_v1$/.test(entry.tokenRoute || "")) receiver=""
            else receiver=String(entry.destinationOwner || entry.activityAssociatedOwner || entry.tokenActor || entry.destinationHolding || receiver).toLowerCase()
        } else if (/_foreign_private_/.test(entry.kind || "")) receiver=""
        if (activityAllAccounts || !liveAccountId) return "all"
        var selected=liveAccountId.toLowerCase()
        if (sender===selected && receiver===selected) return "self"
        if (sender===selected) return "out"
        if (receiver===selected) return "in"
        if (String(entry.feePayerId || "").toLowerCase()===selected) return "fee"
        return "all"
    }
    function activityHeadline(entry) {
        if (entry.kind === "private_receipt")
            return isReceiptFeePayerView(entry) ? "Private claim fee" : entry.creditKind === "fee_refund" ? "Fee refund claim" : "Private payment claim"
        if (activityReceiveLinkInitialization(entry) && !activityAllAccounts && liveAccountId === entry.accountId)
            return "Token holding setup fee"
        if (entry.tokenAction === "token_initialize" || entry.kind === "token_initialize_holding")
            return "Token holding initialization"
        if (entry.tokenAction === "token_transfer" || entry.kind === "token_transfer") {
            var direction=activityTransferDirection(entry)
            return direction==="in" ? "Incoming token transfer" : direction==="out" ? "Outgoing token transfer" : direction==="self" ? "Move between holdings" : direction==="fee" ? "Token transfer fee" : "Token transfer"
        }
        if (entry.kind === "public_program_call_review" || entry.kind === "public_program_proposal")
            return entry.moduleName ? "Program call · " + String(entry.moduleName) : "Program call"
        var nativeDirection=activityTransferDirection(entry)
        if (nativeDirection==="in") return "Incoming transfer"
        if (nativeDirection==="out") return "Outgoing transfer"
        if (nativeDirection==="self") return "Self-transfer"
        return nativeDirection==="fee" ? "Transfer fee" : "Transfer"
    }
    function activityHeadlineAmount(entry) {
        if (privacyMode) return ""
        if (entry.kind === "private_receipt") return isReceiptFeePayerView(entry)
            ? entry.outcome === "submitted" ? "" : formatBaseUnits(entry.actualFee) : receiptAmount(entry)
        if (entry.tokenAction === "token_initialize") return activityFungibleSymbol(entry) || ""
        if (entry.tokenAction === "token_transfer") return activityTokenAmount(entry)
        if (entry.kind === "token_transfer") return fungibleAmountDisplay(le16ToDecimal(entry.amountLe16Hex), activityFungibleSymbol(entry))
        if (entry.kind === "token_initialize_holding" || entry.kind === "public_program_call_review" || entry.kind === "public_program_proposal") return ""
        return formatBaseUnits(le16ToDecimal(entry.amountLe16Hex))
    }
    function activityCompactParty(entry) {
        if (privacyMode) return "Hidden in Privacy Mode"
        var direction=activityTransferDirection(entry)
        var receiver=entry.destinationOwner || entry.activityAssociatedOwner || entry.tokenActor || entry.destinationHolding || entry.destinationAccountId
        var foreign=/_foreign_private_/.test(entry.kind || "") || /_to_foreign_private_token_v1$/.test(entry.tokenRoute || "")
        var from=activityNamedAccount(entry.accountId)
        var to=foreign ? "Another private wallet" : activityNamedAccount(receiver)
        if (entry.kind==="private_receipt") return isReceiptFeePayerView(entry) ? "For " + activityNamedAccount(entry.destinationAccountId) : "To " + activityNamedAccount(entry.destinationAccountId)
        if (entry.tokenRoute==="private_token_receive_link_v1" && entry.tokenAction==="token_initialize")
            return (activityReceiveLinkInitialization(entry) ? "For " + activityNamedAccount(entry.tokenActor) : "Holding unavailable") + " · Fee payer " + from
        if (entry.tokenAction==="token_initialize" || entry.kind==="token_initialize_holding") return "For " + from
        if (entry.kind==="public_program_call_review" && !entry.tokenAction || entry.kind==="public_program_proposal") return "By " + from
        var party=direction==="in" ? "From " + from : direction==="out" ? "To " + to : direction==="self" ? from : from + " → " + to
        if (foreign && entry.outcome==="applied") party += " · Recipient claims separately"
        return party
    }
    function activityDetail(entry) {
        if (entry.kind === "private_receipt") {
            if (entry.outcome === "submitted")
                return "Claim submitted · awaiting verified receipt and private sync. "
                    + (isReceiptFeePayerView(entry) ? "Check from the receiving private account." :
                       root.receiptAmount(entry) + " · Fee payer " + root.activityAccountLabel(entry.feePayerId))
            if (entry.outcome === "applied" && isReceiptFeePayerView(entry))
                return "Paid " + root.formatBaseUnits(entry.actualFee) + " fee · "
                    + (entry.creditKind === "fee_refund" ? "Refund claim " : "Private claim ")
                    + root.receiptAmount(entry) + " → "
                    + root.activityAccountLabel(entry.destinationAccountId)
                    + (entry.txHash.length ? " · tx " + entry.txHash.substring(0,10) + "…" : "")
            var receipt = (entry.outcome === "applied" ? (entry.creditKind === "fee_refund" ? "Refund " : "Received ") : "Claim reverted · ")
                + root.receiptAmount(entry) + " · "
                + root.activityAccountLabel(entry.destinationAccountId)
                + " · Fee payer " + root.activityAccountLabel(entry.feePayerId)
                + " · Fee " + root.formatBaseUnits(entry.actualFee)
            if (entry.txHash.length) receipt += " · tx " + entry.txHash.substring(0,10) + "…"
            return receipt
        }
        var detail = "#" + entry.requestId + " · "
        if (entry.kind === "public_program_call_review") {
            var source = String(entry.moduleName || "")
            if (entry.tokenRoute==="public_associated_to_foreign_private_token_v1")
                detail += "Send token · " + root.activityTokenAmount(entry) + " → Another private wallet"
                    + (entry.outcome==="applied" ? " · Recipient claims separately" : "")
            else if (entry.tokenRoute==="public_associated_to_owned_private_token_v1")
                detail += "Send token · " + root.activityTokenAmount(entry) + " → " + root.activityAccountLabel(entry.destinationHolding)
            else if (entry.tokenRoute==="public_associated_token_v1")
                detail += entry.tokenAction==="token_initialize" ? "Create token holding · " + (root.activityFungibleSymbol(entry) ? root.activityFungibleSymbol(entry) + " · " : "") + root.shortAccount(root.base58FromAccountHex(entry.sourceHolding))
                    : "Send token · " + root.activityTokenAmount(entry) + " → " + root.shortAccount(root.base58FromAccountHex(entry.destinationHolding))
            else if (entry.tokenAction === "token_transfer") {
                var foreign = /_to_foreign_private_token_v1$/.test(entry.tokenRoute || "")
                detail += "Send token · " + root.activityTokenAmount(entry) + " → "
                    + (foreign ? "Another private wallet" : root.activityAccountLabel(entry.tokenActor))
                    + (foreign && entry.outcome === "applied" ? " · Recipient claims separately" : "")
                    + (!root.activityFungibleSymbol(entry) ? " · Definition " + entry.tokenDefinition : "")
            } else if (entry.tokenAction === "token_initialize") {
                detail += "Initialize holding · " + (root.activityFungibleSymbol(entry) || entry.tokenDefinition)
                if (activityReceiveLinkInitialization(entry))
                    detail += " · Holding " + root.activityAccountLabel(entry.tokenActor) + " · Fee payer " + root.activityAccountLabel(entry.accountId)
            }
            else detail += "Program call" + (source ? " · " + source.charAt(0).toUpperCase() + source.slice(1) : "")
        }
        else if (entry.kind === "public_program_proposal")
            detail += "Program proposal"
        else if (entry.kind === "token_initialize_holding")
            detail += "Initialize token holding · definition "
                + entry.tokenDefinitionId.substring(0, 10) + "…"
        else if (entry.kind === "token_transfer")
            detail += "Send token · " + root.le16ToDecimal(entry.amountLe16Hex)
                + " raw units · definition "
                + entry.tokenDefinitionId.substring(0, 10) + "…"
                + " → " + root.shortAccount(root.publicAddress(entry.destinationAccountId))
        else
            detail += root.activityDirection(entry)
                + root.formatBaseUnits(root.le16ToDecimal(entry.amountLe16Hex))
                + " · " + root.activityAccountLabel(entry.accountId)
                + " → " + (/_foreign_private_/.test(entry.kind || "")
                    ? "Another private wallet" : root.activityAccountLabel(entry.destinationAccountId))
        if (entry.txHash.length)
            detail += " · tx " + entry.txHash.substring(0, 10) + "…"
        if (entry.actualFee !== undefined) {
            detail += " · Fee " + root.formatBaseUnits(entry.actualFee)
            if (entry.reportedRefund !== undefined && entry.reportedRefund !== "0")
                detail += " · Refund " + root.formatBaseUnits(entry.reportedRefund)
        }
        return detail
    }

    // Little-endian u128 hex to a decimal string without floating point.
    function le16ToDecimal(hex) {
        if (!/^[0-9a-fA-F]{32}$/.test(hex))
            return "?"
        var bytes = []
        for (var i = 15; i >= 0; --i)
            bytes.push(parseInt(hex.substr(i * 2, 2), 16))
        var digits = ""
        for (;;) {
            var rem = 0
            var nonzero = false
            for (var j = 0; j < bytes.length; ++j) {
                var cur = rem * 256 + bytes[j]
                bytes[j] = Math.floor(cur / 10)
                rem = cur % 10
                if (bytes[j])
                    nonzero = true
            }
            digits = rem + digits
            if (!nonzero)
                break
        }
        return digits
    }

    // Exact display helpers for base-unit integers held as decimal strings.
    // No floating point: LEZ amounts are u128 and exceed 2^53. The protocol
    // and CLI publish no denomination; the official LEZ Wallet
    // (logos-execution-zone-wallet-ui src/qml/Units.js) shows one token as
    // 10^9 base units under the placeholder symbol "TestToken", and Field
    // follows it. Base units stay the only internal and wire representation.
    readonly property int tokenDecimals: 9
    readonly property string tokenSymbol: "TestToken"
    function isDecimalString(value) {
        return typeof value === "string" && /^[0-9]+$/.test(value)
    }

    function stripLeadingZeros(value) {
        var trimmed = value.replace(/^0+/, "")
        return trimmed.length ? trimmed : "0"
    }

    // Keep u64 counters as decimal strings, including measured zero.
    function gasText(value) {
        return isDecimalString(value) && value.length <= 20 && stripLeadingZeros(value) === value
            && compareDecimal(value, "18446744073709551615") <= 0
            ? groupDigits(value) : "Not available"
    }

    component GasDetails: ColumnLayout {
        id: gas
        property var counters: null
        property bool settled: false
        property var executionLimit: null
        property string helpTopic: settled ? "receipts" : ""
        readonly property bool limitOnly: !settled && (!counters || counters.execution === undefined)
            && root.gasText(executionLimit) !== "Not available"
        Layout.fillWidth: true
        spacing: 2
        RowLayout {
            Layout.fillWidth: true
            spacing: 6
            Text {
                text: gas.settled ? "Gas used" : gas.limitOnly ? "Gas limit" : "Estimated gas"
                color: root.primary
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }
            UpstreamHelp {
                objectName: "gasProposalHelp"
                topic: gas.helpTopic
                visible: gas.helpTopic.length > 0
            }
            Item { Layout.fillWidth: true }
        }
        Repeater {
            model: ["execution", "storage"]
            delegate: RowLayout {
                required property string modelData
                Layout.fillWidth: true
                Text {
                    text: modelData === "execution" ? "Execution" : "Storage"
                    color: root.secondary
                    font.pixelSize: 11
                }
                Text {
                    objectName: "gas_" + modelData
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignRight
                    text: root.gasText(gas.limitOnly && modelData === "execution"
                        ? gas.executionLimit : gas.counters && gas.counters[modelData])
                    color: root.primary
                    font.pixelSize: 11
                    font.family: "Monospace"
                }
            }
        }
    }

    function groupDigits(value) {
        if (!isDecimalString(value))
            return "—"
        var digits = stripLeadingZeros(value)
        var out = ""
        for (var i = 0; i < digits.length; ++i) {
            if (i > 0 && (digits.length - i) % 3 === 0)
                out += ","
            out += digits[i]
        }
        return out
    }

    function addDecimal(a, b) {
        if (!isDecimalString(a) || !isDecimalString(b))
            return ""
        var result = ""
        var carry = 0
        for (var i = a.length - 1, j = b.length - 1; i >= 0 || j >= 0 || carry; --i, --j) {
            var sum = carry + (i >= 0 ? a.charCodeAt(i) - 48 : 0)
                + (j >= 0 ? b.charCodeAt(j) - 48 : 0)
            result = String(sum % 10) + result
            carry = sum >= 10 ? 1 : 0
        }
        return stripLeadingZeros(result)
    }

    // -1, 0 or 1; null when either side is not a decimal string.
    function compareDecimal(a, b) {
        if (!isDecimalString(a) || !isDecimalString(b))
            return null
        var x = stripLeadingZeros(a)
        var y = stripLeadingZeros(b)
        if (x.length !== y.length)
            return x.length < y.length ? -1 : 1
        return x === y ? 0 : (x < y ? -1 : 1)
    }

    function holdingAmount(asset) {
        if (!asset || !isDecimalString(asset.balanceRaw))
            return "Balance unavailable"
        var raw = asset.balanceRaw
        if ((asset.programEvidence !== "published_mutable_artifact"
                && asset.programEvidence !== "published_immutable_artifact") || asset.decimals !== 18
                || (asset.symbol !== "TKNA" && asset.symbol !== "TKNB"))
            return raw + " raw units"
        var digits = raw.padStart(19, "0")
        var fraction = digits.slice(-18).replace(/0+$/, "")
        return groupDigits(digits.slice(0, -18)) + (fraction ? "." + fraction : "")
                + " " + asset.symbol + " (" + raw + " raw units)"
    }

    // Display all meaningful decimal digits without converting to JS Number.
    // Asset rows already identify the token on the left.
    function compactHoldingAmount(asset, includeSymbol) {
        if (!asset || !isDecimalString(asset.balanceRaw))
            return "Balance unavailable"
        var raw = stripLeadingZeros(asset.balanceRaw)
        if ((asset.programEvidence !== "published_mutable_artifact"
                && asset.programEvidence !== "published_immutable_artifact") || asset.decimals !== 18
                || (asset.symbol !== "TKNA" && asset.symbol !== "TKNB"))
            return groupDigits(raw) + " raw units (precision unavailable)"
        var digits = raw.padStart(19, "0")
        var whole = digits.slice(0, -18)
        var fraction = digits.slice(-18).replace(/0+$/, "")
        return groupDigits(whole) + (fraction ? "." + fraction : "")
            + (includeSymbol === false ? "" : " " + asset.symbol)
    }

    // Published precision belongs to these exact official testnet definitions,
    // not the mutable token name, a caller's symbol or native TestToken scale.
    function publishedFungibleSymbol(definition) {
        if(definition==="044b4d1cae0af8fc3ab2adf709be6159f40e01bd2ebb04ffd6befb509fc537a8") return "TKNA"
        if(definition==="69f1cc53f040cac4e131e9e5ede5c70e7159fb1c6fb475f4ec6bd6561d85db9c") return "TKNB"
        return ""
    }

    function canonicalFungibleDeployment(zone,program) {
        return zone==="52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb" &&
            program==="d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
    }

    function verifiedFungibleSymbol(asset) {
        if(!asset||asset.programVerified!==true||asset.decimals!==18||
            (asset.programEvidence!=="published_mutable_artifact"&&asset.programEvidence!=="published_immutable_artifact")||
            !canonicalFungibleDeployment(asset.zoneId,asset.programId))return ""
        var symbol=publishedFungibleSymbol(asset.definitionId)
        return symbol===asset.symbol?symbol:""
    }

    function reviewedFungibleSymbol(definition,trust) {
        // trust is the already validated typed-program review, never raw app metadata.
        return trust && canonicalFungibleDeployment(trust.zone,trust.program) &&
            trust.image==="f55beffbaebed497c90ad487eab990d9d975987f37e215ec42418aa096536170" ? publishedFungibleSymbol(definition) : ""
    }

    readonly property string approvalFungibleSymbol: activeApproval ? reviewedFungibleSymbol(
        activeApproval.tokenDefinition,associatedTokenApproval && associatedApprovalTerms ? associatedApprovalTerms.tokenTrust : programTokenTrust) : ""

    // Published precision is an identity-level display fact, not a live
    // program verification. Before fee review show the requested amount using
    // the exact pinned definition/zone/program only. The existing source,
    // simulation and consent gates remain independent.
    function requestedFungibleSymbol(record) {
        if (!record || record.walletToken !== true || !zoneBinding || zoneBinding.pendingReopen !== false
                || (record.zoneId && record.zoneId !== zoneBinding.zoneId))
            return ""
        var route = String(record.tokenRoute || "")
        var program = record.publicProgramId
        if (route === "public_associated_token_v1" ||
                route === "public_associated_to_owned_private_token_v1" ||
                route === "public_associated_to_foreign_private_token_v1") {
            if (record.tokenProgramId !== "d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9"
                    || record.ataProgramId !== "b1299858809b9be2983f9bb716da31c376bcc5057fb3b6ff22a30ea6e79a5541"
                    || (program !== record.tokenProgramId && program !== record.ataProgramId))
                return ""
            program = record.tokenProgramId
        }
        return canonicalFungibleDeployment(zoneBinding.zoneId, program)
            ? publishedFungibleSymbol(record.tokenDefinition) : ""
    }

    function compactWalletTokenReview(record, quote) {
        if (!record || record.walletToken !== true) return ""
        var owner = transactionAccountLabel(record.accountId, record.accountKind)
        var feeOnly = record.tokenRoute === "private_token_receive_link_v1"
        if (walletTokenIsInitialization(record))
            return (feeOnly ? "Network fee payer · " : "Fee payer · ") + owner +
                (feeOnly ? " (fee only)\nHolding owner · " + transactionAccountLabel(record.tokenPrivateRecipient,"private") : "") +
                "\nInitialize an empty " + (associatedTokenApproval ? "associated " : "") + "holding. No tokens transferred or minted."
        var amount = quote && validFungibleRaw(quote.tokenAmountRaw) ? quote.tokenAmountRaw : requestedTokenRaw(record)
        var destination = record.destinationHolding || record.tokenPrivateRecipient ||
            (quote && (quote.recipient || quote.tokenActor)) ||
            (record.effectPreview && String(record.effectPreview.instructionHex||"").slice(2,66))
        var recipientKind = record.destinationKind === "foreign_private" || record.destinationKind === "owned_private" ||
            foreignTokenApproval || (ownedPrivateTokenApproval && record.tokenRoute !== "private_to_public_token_v1") ? "private" : "public"
        var recipient = foreignTokenApproval ? "Another private wallet · " + shortAccount(transactionDisplayAddress(destination))
            : record.destinationKind==="associated" ? transactionAccountLabel(record.destinationOwner,"public") +
                " · associated holding " + shortAccount(transactionDisplayAddress(destination))
            : transactionAccountLabel(destination,recipientKind)
        return (quote ? "Send · " : "Requested · ") + (amount ? fungibleAmountDisplay(amount,approvalPresentationSymbol) : "Amount unavailable") +
            "\nFrom · " + owner + (record.sourceKind==="associated" ? " · associated holding" : "") +
            "\nTo · " + recipient
    }

    function requestedTokenRaw(record) {
        if (!record || record.walletToken !== true || walletTokenIsInitialization(record)) return ""
        var hex = record.effectPreview ? String(record.effectPreview.instructionHex || "") : ""
        var units = String(record.tokenAmountLe16 || "")
        // Legacy direct token transfer carries exact u128 in the instruction.
        if (!units && /^02[0-9a-f]{96}$/.test(hex)) units = hex.slice(66)
        if (!/^[0-9a-f]{32}$/.test(units) || !hex.endsWith(units)) return ""
        var raw = le16ToDecimal(units)
        return validFungibleRaw(raw) ? raw : ""
    }

    readonly property string approvalPresentationSymbol: approvalFungibleSymbol ||
        (!genericProgramFee ? requestedFungibleSymbol(activeApproval) : "")

    function validFungibleRaw(raw) {
        return isDecimalString(raw)&&raw===stripLeadingZeros(raw)&&raw!=="0"&&
            compareDecimal(raw,"340282366920938463463374607431768211455")<=0
    }

    // Convert only human-input amounts; SDK, stored drafts and quotes already
    // carry raw u128. No floating point, rounding or extra precision.
    function fungibleInputToRaw(text,symbol) {
        if(typeof text!=="string")return ""
        var t=text.trim(), raw=""
        if(symbol==="TKNA"||symbol==="TKNB") {
            var m=/^([0-9]*)(?:\.([0-9]*))?$/.exec(t)
            if(!m||(!m[1].length&&!(m[2]||"").length))return ""
            var fraction=m[2]||""
            if(fraction.length>18)return ""
            raw=stripLeadingZeros((m[1]||"0")+fraction.padEnd(18,"0"))
        }else {
            if(!/^[0-9]+$/.test(t))return ""
            raw=stripLeadingZeros(t)
        }
        return validFungibleRaw(raw)?raw:""
    }

    function fungibleRawToInput(raw,symbol) {
        if(!validFungibleRaw(raw))return ""
        if(symbol!=="TKNA"&&symbol!=="TKNB")return raw
        var digits=raw.padStart(19,"0"),fraction=digits.slice(-18).replace(/0+$/,"")
        return stripLeadingZeros(digits.slice(0,-18))+(fraction?"."+fraction:"")
    }

    function fungibleAmountDisplay(raw,symbol) {
        if(!validFungibleRaw(raw))return "Amount unavailable"
        var input=fungibleRawToInput(raw,symbol)
        if(symbol!=="TKNA"&&symbol!=="TKNB")return input+" raw units (precision unavailable)"
        var parts=input.split(".")
        return groupDigits(parts[0])+(parts.length>1?"."+parts[1]:"")+" "+symbol
    }

    function tokenHoldingLabel(kind) {
        return kind === "associated" ? "Associated holding" : "Direct holding"
    }

    function tokenPublicHolding(asset, kind) {
        // ListView delegates wrap nested JSON arrays as QVariant sequences,
        // which need not satisfy Array.isArray or expose Array.filter.
        var rows = asset && asset.publicHoldings
        if (!rows || typeof rows.length !== "number" || rows.length < 1 || rows.length > 2)
            return null
        var matched = null
        for (var i = 0; i < rows.length; ++i) {
            var h = rows[i]
            if (h && h.holdingKind === kind && h.ownerAccountId === asset.accountId
                    && /^[0-9a-f]{64}$/.test(h.holdingAccountId || "")
                    && (kind === "direct" ? h.holdingAccountId === h.ownerAccountId : h.holdingAccountId !== h.ownerAccountId)) {
                if (matched !== null) return null
                matched = h
            }
        }
        return matched
    }

    function tokenHoldingPresentation(asset, kind, exact, includeSymbol) {
        var h=tokenPublicHolding(asset,kind)
        if(!h) return "Holding unavailable"
        if(h.holdingStatus === "initialized") {
            var balance=Object.assign({},asset,{balanceRaw:h.balanceRaw})
            return exact ? holdingAmount(balance) : compactHoldingAmount(balance, includeSymbol)
        }
        return h.holdingStatus === "not_initialized" ? "Not initialized" : "Holding unavailable"
    }

    function hasTokenHolding(asset) {
        if (!asset || asset.programVerified !== true) return false
        if (asset.holdingStatus === "initialized") return true
        var associated=tokenPublicHolding(asset,"associated")
        return asset.accountKind === "public" && associated && associated.holdingStatus === "initialized"
    }

    // Base units -> "1,234.5" (grouped whole part, fraction trimmed), exact.
    function formatTokenPlain(value) {
        if (!isDecimalString(value))
            return "—"
        var digits = stripLeadingZeros(value)
        while (digits.length <= tokenDecimals)
            digits = "0" + digits
        var whole = digits.substring(0, digits.length - tokenDecimals)
        var fraction = digits.substring(digits.length - tokenDecimals).replace(/0+$/, "")
        return groupDigits(whole) + (fraction.length ? "." + fraction : "")
    }

    // Base units -> "1234.5": ungrouped, for putting back into the amount field.
    function baseUnitsToTokenText(value) {
        var plain = formatTokenPlain(value)
        return plain === "—" ? "" : plain.replace(/,/g, "")
    }

    // "1234.5" tokens -> base-unit digits, exact; "" for malformed input or
    // more than tokenDecimals fractional digits (refused, never truncated).
    function tokensToBaseUnits(text) {
        var t = typeof text === "string" ? text.trim() : ""
        var m = /^([0-9]*)(?:\.([0-9]*))?$/.exec(t)
        if (!m || (m[1].length === 0 && (m[2] || "").length === 0))
            return ""
        var fraction = m[2] || ""
        if (fraction.length > tokenDecimals)
            return ""
        while (fraction.length < tokenDecimals)
            fraction += "0"
        return stripLeadingZeros((m[1].length ? m[1] : "0") + fraction)
    }

    function formatBaseUnits(value) {
        return isDecimalString(value) ? formatTokenPlain(value) + " " + tokenSymbol : "—"
    }

    // a - b for decimal strings with a >= b; "" otherwise. Exact.
    function subtractDecimal(a, b) {
        var order = compareDecimal(a, b)
        if (order === null || order < 0)
            return ""
        var x = stripLeadingZeros(a)
        var y = stripLeadingZeros(b)
        var result = ""
        var borrow = 0
        for (var i = x.length - 1, j = y.length - 1; i >= 0; --i, --j) {
            var d = (x.charCodeAt(i) - 48) - borrow - (j >= 0 ? y.charCodeAt(j) - 48 : 0)
            borrow = d < 0 ? 1 : 0
            result = String(d < 0 ? d + 10 : d) + result
        }
        return stripLeadingZeros(result)
    }

    // The largest tip LEZ accepts (u64 base units).
    readonly property string maxTipBaseUnits: "18446744073709551615"

    // Tip text in TestToken -> base units; "0" when empty, "" when invalid
    // (malformed, more than tokenDecimals digits, or above a u64).
    function tipTextToBaseUnits(text) {
        var t = typeof text === "string" ? text.trim() : ""
        if (!t.length)
            return "0"
        var base = tokensToBaseUnits(t)
        if (!base.length || compareDecimal(base, maxTipBaseUnits) === 1)
            return ""
        return base
    }

    // Every cost of a reviewed transaction, without implying guarantees the
    // network does not make. `review` is the validated fee review, `amount`
    // the base units moved ("0" for none), `balance` the payer's balance.
    // Public fee: max_fee is an enforceable cap; admission holds a reserve
    // at the fee state of inclusion and refunds what is not charged.
    // Private fee: the reserve is not a maximum; LEZ prices it again when it
    // submits, and the surplus returns privately.
    function feeBreakdownText(review, amount, balance) {
        if (!review || !isDecimalString(amount))
            return ""
        var isPrivate = review.kind === "private"
        var lines = []
        lines.push("Transaction amount · "
            + (stripLeadingZeros(amount) === "0" ? "none" : formatBaseUnits(amount)))
        // Public Send reviewed without signing (main): no estimate exists,
        // and the maximum the user approved is the enforced limit.
        if (review.estimateUnavailable === true && review.kind === "public") {
            lines.push("Estimated network fee · Not available (LEZ can only estimate this fee"
                + " by signing; nothing is signed until you confirm)")
            lines.push("Tip · none")
            lines.push("Fee limit (enforced) · " + formatBaseUnits(review.maxCharge)
                + " (the fee charged can never exceed this; if the network needs more, nothing is sent)")
            lines.push("Maximum debit · " + formatBaseUnits(addDecimal(amount, review.maxCharge))
                + " (amount plus the fee limit)")
            lines.push("Available balance · " + formatBaseUnits(balance))
            lines.push("The transaction is sent with this fee limit. If the network needs more,"
                + " nothing is sent and you review again.")
            return lines.join("\n")
        }
        lines.push("Estimated network fee · " + formatBaseUnits(review.feeAtHead)
            + " (includes the tip; at the fee state of block " + (review.height || "unknown") + ")")
        if ((review.limitChosenBy === "network_buffer" || review.limitChosenBy === "network_exact")
                && stripLeadingZeros(review.tip || "0") === "0")
            lines.push("Tip · none")
        else
            lines.push("Tip · " + formatBaseUnits(review.tip)
                + (stripLeadingZeros(review.tip || "0") === "0" ? " (none)" : " (paid to the block producer)"))
        if (isPrivate) {
            var refund = subtractDecimal(review.maxCharge, review.feeAtHead)
            lines.push("Reviewed reserve · " + formatBaseUnits(review.maxCharge)
                + " (nothing held during review; not a maximum: LEZ reprices it at submission,"
                + " so the fee charged may be higher than this review)")
            if (refund.length)
                lines.push("Potential refund · about " + formatBaseUnits(refund)
                    + " at the current quote; refunds are not guaranteed")
            lines.push("Total estimated debit · " + formatBaseUnits(addDecimal(amount, review.feeAtHead)))
            lines.push("Amount plus reserve · " + formatBaseUnits(addDecimal(amount, review.maxCharge))
                + " (what your private balance must cover)")
            lines.push("Maximum debit · not enforceable for private fees")
        } else {
            if (isDecimalString(review.nextReserveCeiling || ""))
                lines.push(compareDecimal(review.maxCharge, review.nextReserveCeiling) >= 0
                    ? "Maximum covers the next-block fee ceiling"
                    : "Maximum may not cover the next-block fee ceiling")
            else if (review.nextReserveCeilingUnavailable === true)
                lines.push("Next-block fee coverage · Not available")
            if (isDecimalString(review.bufferPercent || ""))
                lines.push("Fee buffer · " + review.bufferPercent + "% above the network reserve")
            lines.push("Enforceable maximum fee · " + formatBaseUnits(review.maxCharge)
                + " (LEZ never charges more)")
            if (isDecimalString(review.reserveAtHead || "")) {
                var held = subtractDecimal(review.reserveAtHead, review.feeAtHead)
                lines.push("Temporary hold · " + formatBaseUnits(review.reserveAtHead)
                    + " at current fees, never above the maximum"
                    + (held.length ? "; about " + formatBaseUnits(held) + " of it is refunded" : ""))
            }
            lines.push("Total estimated debit · " + formatBaseUnits(addDecimal(amount, review.feeAtHead)))
            lines.push("Maximum debit · " + formatBaseUnits(addDecimal(amount, review.maxCharge)))
        }
        lines.push("Available balance · " + formatBaseUnits(balance))
        lines.push(isPrivate
            ? "If the reserve changes before submission, nothing is sent and you review again. This does not guarantee the fee"
              + " charged. Any difference from this review is reported after submission."
            : review.limitChosenBy === "network_buffer" || review.limitChosenBy === "network_exact"
              ? "Field checks the network fee again before sending. If the fee would exceed the maximum, nothing is sent and you review again."
              : "A final simulation runs before sending. If the fee terms would exceed or"
                + " differ from this review, nothing is sent and you review again.")
        return lines.join("\n")
    }


    readonly property var remoteActivity: {
        if (!root.backend ||
                typeof root.backend.remoteActivityJson !== "string" ||
                !root.backend.remoteActivityJson)
            return null
        try {
            return JSON.parse(root.backend.remoteActivityJson)
        } catch (e) {
            return null
        }
    }

    readonly property bool remoteActivityBusy:
        !!(root.backend && root.backend.remoteActivityBusy)
    // Only the Core-provided capability field opens the chain-history UI.
    // A missing/failed response is never interpreted as a supported scan.
    readonly property bool remoteActivityDiscoveryAvailable:
        !!root.remoteActivity && root.remoteActivity.discoverySdkAvailable === true

    function remoteActivityDescription(entry) {
        if (entry.inclusionConflict || entry.receiptConflict ||
                entry.transferConflict)
            return "Conflicting network evidence (" +
                   entry.observations.length + " observations)"

        for (var i = 0; i < entry.observations.length; ++i) {
            var observation = entry.observations[i]
            var transfer = observation.nativeTransfer

            if (!transfer || transfer.direction === "unrelated")
                continue

            var label = transfer.direction === "self"
                ? "Self-transfer"
                : transfer.direction === "incoming"
                    ? "Incoming intent" : "Outgoing intent"

            var fee = "Network fee: " +
                      formatBaseUnits(observation.receipt.chargedFee)

            if (transfer.feePayerOwned === true)
                fee += " (wallet payer)"
            else if (transfer.feePayerOwned === false)
                fee += " (external payer)"

            return label + " · " + formatBaseUnits(transfer.rawAmount) + "\n" +
                   "Execution: " + observation.receipt.outcome +
                   " · Credit delivery unverified\n" + fee
        }

        return "Transfer details unavailable"
    }

    readonly property bool activityRefreshBlocked: backgroundSyncBusy || pendingDashboardSubmission || !!(backend && backend.privateReceiptBusy)

    function refreshActivity() {
        if (activityRefreshBlocked)
            return
        if (root.backend && root.walletState === "open"
                && root.backend.refreshWalletTransactions)
            root.backend.refreshWalletTransactions()
        if (root.backend && root.walletState === "open"
                && root.backend.refreshZoneBinding)
            root.backend.refreshZoneBinding()
    }

    readonly property var zoneBinding: {
        try {
            var raw = backend && backend.zoneBindingJson ? backend.zoneBindingJson : ""
            var parsed = raw.length ? JSON.parse(raw) : {}
            return parsed && typeof parsed === "object" ? parsed : {}
        } catch (e) {
            return {}
        }
    }

    // Mirrors the core's execution gates (the submission master switch in
    // submission_gate.h and the approved fee policy) as wallet_status reports
    // them. Experimental testnet submission may become unavailable
    // at any time. The core re-checks both gates
    // on every execution whatever the UI shows.
    readonly property bool submissionEnabled:
        !!(backend && backend.walletExecutionAvailable === true)
    // Release route policy reported by the backend (ReleaseRoutes.h). A
    // missing or unreadable policy keeps every gated route off.
    readonly property var releaseRoutes: {
        try {
            var parsed = backend && backend.releaseRoutesJson
                ? JSON.parse(backend.releaseRoutesJson) : null
            return parsed && typeof parsed === "object" ? parsed : ({})
        } catch (e) { return ({}) }
    }
    readonly property bool tokenInitializationReleased: releaseRoutes.tokenInitialization === true
    readonly property bool tokenTransferReleased: releaseRoutes.tokenTransfer === true
    readonly property bool foreignPrivateTransferReleased: releaseRoutes.foreignPrivateTransfer === true
    readonly property var privateInboxSnapshot: {
        try {
            var value = backend && backend.privateInboxJson ? JSON.parse(backend.privateInboxJson) : null
            return foreignPrivateTransferReleased && liveAccountKind === "private" && !privacyMode
                && value && value.accountId === liveAccountId.toLowerCase() ? value : null
        } catch (error) { return null }
    }
    readonly property var privateInboxMessages: privateInboxSnapshot && privateInboxSnapshot.ok === true
        && Array.isArray(privateInboxSnapshot.messages) ? privateInboxSnapshot.messages.filter(function(entry) {
            return entry.receivingAccount === root.liveAccountId.toLowerCase() && typeof entry.position === "string"
        }) : []
    // Retain completed entries for an already-open result's details, but
    // never clutter the actionable Inbox once the claim is verified.
    readonly property var privateInboxActionable: privateInboxMessages.filter(function(entry) {
        return entry.status === "pending" || entry.status === "submitted" || entry.status === "indeterminate"
    })
    readonly property bool privateInboxAvailable: pendingListsAvailable && foreignPrivateTransferReleased
        && liveAccountKind === "private" && !backgroundSyncBusy
    // AccountBusy clears after the final private sync/balance refresh.
    // The earlier background-sync signal can fire before that; recheck on
    // the actual availability edge so the pending dot never needs a click.
    onPrivateInboxAvailableChanged: if (privateInboxAvailable) Qt.callLater(refreshPrivateInbox)
    readonly property bool privateInboxSyncStale: backend && ["failed","stale","never","syncing"].indexOf(backend.privateSyncState) >= 0
    readonly property bool privateInboxCatchup: privateSyncState === "syncing" ||
        (privateSyncState === "failed" && !!privateScanProgress)
    onPrivateInboxSnapshotChanged: {
        if (privateInboxDialog.visible && privateInboxDialog.catchupListOnly &&
                !privateInboxSyncStale && privateInboxSnapshot)
            privateInboxDialog.catchupListOnly = false
    }
    readonly property bool privateInboxPending: !privacyMode && foreignPrivateTransferReleased && liveAccountKind === "private"
        && !privateInboxSyncStale
        && !(backend && (backend.privateInboxBusy || backend.privateInboxRefreshPending === true))
        && privateInboxMessages.some(function(entry) {
        return entry.status === "pending" || entry.status === "submitted" || entry.status === "indeterminate"
    })
    function refreshPrivateInbox() {
        if (privateInboxAvailable && !privateInboxCatchup && backend && backend.refreshPrivateInbox && !backend.privateReceiptBusy
                && !backend.privateInboxBusy && (!foregroundActive || privateInboxDialog.visible)
                && (!privateInboxSyncStale || privateInboxDialog.visible))
            backend.refreshPrivateInbox(liveAccountId)
    }
    onForeignPrivateTransferReleasedChanged: {
        Qt.callLater(refreshPrivateInbox)
        // Receive may already be open while the first verified wallet status
        // returns. Fetch keys only once capability has become available.
        if (foreignPrivateTransferReleased && receiveDialog.visible)
            Qt.callLater(receiveDialog.requestPrivateKeys)
    }

    readonly property bool externalFirstCreditAvailable:
        !!(backend && backend.walletExternalFirstCreditAvailable === true)

    readonly property bool shieldingSubmissionEnabled:
        submissionEnabled &&
        !!(backend && backend.walletShieldingAvailable === true)
    // Owned private -> owned private (fee paid privately inside the proof).
    readonly property bool privateTransferSubmissionEnabled:
        submissionEnabled &&
        !!(backend && backend.walletPrivateTransferAvailable === true)
    // Owned private -> owned public (deshielding; fee paid privately inside
    // the proof, the recipient and amount become public).
    readonly property bool deshieldingSubmissionEnabled:
        submissionEnabled &&
        !!(backend && backend.walletDeshieldingAvailable === true)
    // Sends to another user's account: to a private account by its public
    // receive keys, and deshielding to another user's public account that
    // already exists on chain.
    readonly property bool foreignPrivateSendEnabled:
        submissionEnabled && releaseRoutes.foreignPrivateSend === true &&
        !!(backend && backend.walletForeignPrivateSendAvailable === true)
    readonly property bool foreignDeshieldingEnabled:
        submissionEnabled && releaseRoutes.foreignDeshielding === true &&
        !!(backend && backend.walletForeignDeshieldingAvailable === true)
    readonly property string executionBlocker:
        backend && backend.walletExecutionBlocker
            ? backend.walletExecutionBlocker : "submission_disabled"

    // Plain explanation for a core refusal, fee-preview refusal or
    // execution blocker code. The code is kept for support.
    // An unknown outcome: the transaction may or may not have been sent.
    // Never says that nothing was sent, whatever the code.
    function unknownOutcomeCodeText(code) {
        var text
        switch (code) {
        case "submitted_fee_mismatch":
            text = "LEZ accepted the transaction with a fee that differs from your review."; break
        case "persistence_failed":
            text = "The wallet could not save this request's state."; break
        case "generic_result_invalid":
        case "generic_result_secrets_missing":
        case "generic_result_secrets_unexpected":
            text = "LEZ returned a transaction result that could not be verified."; break
        case "request_quarantined":
            text = "A transaction with an unknown outcome is unresolved."; break
        default:
            text = "The outcome could not be verified."
        }
        return text + " The transaction may or may not have been sent. Do not resend."
            + (code ? " (" + code + ")" : "")
    }

    // ML-KEM-768 encapsulation key form (FIPS 203 ByteEncode12): 384 byte
    // triples, each two 12-bit coefficients below 3329, then a 32-byte rho.
    function wellFormedViewingPublicKey(hex) {
        if (!/^[0-9a-fA-F]{2368}$/.test(hex))
            return false
        for (var i = 0; i < 1152; i += 3) {
            var b0 = parseInt(hex.substr(2 * i, 2), 16)
            var b1 = parseInt(hex.substr(2 * i + 2, 2), 16)
            var b2 = parseInt(hex.substr(2 * i + 4, 2), 16)
            if ((b0 | ((b1 & 0x0f) << 8)) >= 3329 || ((b1 >> 4) | (b2 << 4)) >= 3329)
                return false
        }
        return true
    }

    function executionCodeText(code, unsignedPublicRoute) {
        var text = ""
        switch (code) {
        case "submission_disabled":
            return "Sending is currently unavailable. Your transaction has not been submitted."
        case "testnet_submission_not_requested":
            return "Sending is unavailable in this session. Reopen Field Wallet."
        case "testnet_disposable_root_required":
        case "testnet_wallet_outside_disposable_root":
            return "Sending is unavailable from this wallet. Open a supported wallet."
        case "testnet_wallet_not_open":
            text = "Open a wallet to send."; break
        case "testnet_session_unbound":
        case "testnet_isolation_unverified":
            return "Sending is unavailable in this session. Reopen Field Wallet."
        case "testnet_isolation_revoked":
        case "testnet_isolation_stale":
        case "testnet_isolation_monitor_lost":
            return "Sending is unavailable in this session. Reopen Field Wallet."
        case "testnet_zone_unverified":
        case "testnet_pin_unavailable":
            text = "Field could not verify the wallet network. Check the network in Field Wallet and reopen the wallet."; break
        case "fee_route_unsupported":
            text = "This wallet cannot review fees for this kind of transaction, so it cannot be sent. Nothing was sent."; break
        case "execution_status_unavailable":
            text = "Field could not check the wallet or network. Try refreshing."; break
        case "wallet_not_open":
            text = "Open a wallet to send."; break
        case "execution_in_progress":
        case "operation_in_progress":
            text = "Another wallet operation is in progress. Wait for it to finish."; break
        case "equivalent_transfer_unresolved":
            text = "An identical transfer has an active or quarantined conflict. Sending it again could pay twice. This request stays blocked; check Activity."; break
        case "request_already_attempted":
            text = "This request was already submitted once and is never sent again."; break
        case "request_not_prepared":
            text = "Prepare the transaction again before confirming."; break
        case "fee_review_required":
            text = "Review the fee before confirming."; break
        case "fee_state_regressed":
            text = "The network's fee state is behind the one you reviewed. Nothing was sent. Review the fee again."; break
        case "fee_review_changed":
        case "fee_exceeds_review":
        case "fee_kind_changed":
        case "fee_tip_changed":
        case "fee_payer_changed":
        case "fee_refund_changed":
        case "fee_gas_limit_changed":
            text = "The fee changed since your review. Nothing was sent. Review the fee again."; break
        case "fee_tip_invalid":
            text = "Enter a tip of at most 9 decimals, or leave it empty for no tip."; break
        case "first_credit_unsupported":
            text = "Official LEZ Core 0.8.1 cannot send a first credit to an external public account. Nothing was sent."; break
        case "public_recipient_unverified":
            text = "The recipient could not be verified as an initialized public account or an eligible account owned by this wallet. Nothing was sent."; break
        case "recipient_not_admitted":
            text = "This public account has not received funds on chain yet, so it cannot receive funds from a private account. Nothing was sent."; break
        case "private_sync_stale":
            text = "This wallet is not synchronized with the chain. Refresh balances, then review again. Nothing was sent."; break
        case "private_accounts_unverified":
            text = "The private accounts could not be verified in this wallet. Nothing was sent."; break
        case "insufficient_balance_for_fee":
        case "fee_review_insufficient_funds":
        case "fee_review_payer_cannot_fund":
            text = "Your balance does not cover the amount plus the fee (the maximum fee, or for a private send the fee reserve). Nothing was sent."; break
        case "fee_review_cap_below_reserve":
            text = unsignedPublicRoute === true
                ? "The network fee is now above the maximum fee you approved. Nothing was sent. Review the fee again to see and approve the current fee."
                : "The maximum fee LEZ proposed is below the network's current fee reserve, so the transfer would not be accepted. Nothing was sent. Review the fee again."; break
        case "public_review_requires_user_maximum":
            text = "Public sends are reviewed with a maximum fee you choose; nothing is simulated or signed before you confirm."; break
        case "fee_maximum_invalid":
            text = "Enter the maximum fee you approve in " + root.tokenSymbol + ", greater than zero, with at most "
                + root.tokenDecimals + " decimal places."; break
        case "approved_maximum_required":
        case "approved_maximum_mismatch":
            text = "The maximum fee you approved does not match this request's review. Nothing was sent. Review the fee again."; break
        case "private_payment_fee_quote_unavailable":
            text = "The private payment fee could not be verified. Nothing was sent. Try reviewing again."; break
        case "public_fee_quote_unavailable":
            text = "Field could not verify this fee without signing. Both public accounts must be present on the verified network. Nothing was sent."; break
        case "fee_buffer_invalid":
            text = "The selected fee buffer cannot be represented. Enter a different percentage and check the fee again."; break
        case "fee_state_unavailable":
            text = "The network fee state could not be read. Nothing was signed or sent. Try reviewing again later."; break
        case "balance_unavailable":
            text = "Your balance could not be read, so nothing was sent."; break
        case "amount_overflow":
            text = "The amount plus the maximum fee is too large. Nothing was sent."; break
        case "fee_preview_route_unsupported":
            text = "Field Wallet cannot review the fee for this kind of transfer, so it cannot be sent. Nothing was sent."; break
        case "fee_tip_unsupported":
        case "tip_not_supported":
            text = "LEZ proposed a fee with a tip; Field reviews fees only without a tip. Nothing was sent."; break
        case "fee_policy_unapproved":
            text = "This transfer has no approved fee policy, so it cannot be sent. Nothing was sent."; break
        case "shielding_accounts_unverified":
            text = "The sending account or the recipient could not be verified in this wallet. Nothing was sent."; break
        case "dependency_not_ready":
            text = "LEZ Core is not ready. Nothing was sent. Try reviewing again shortly."; break
        case "recipient_keys_invalid":
            text = "The recipient's receive keys are not valid. Nothing was prepared or sent."; break
        case "fee_kind_unsupported":
        case "fee_tip_mismatch":
        case "fee_payer_mismatch":
        case "fee_refund_unsupported":
            text = "LEZ proposed a fee that does not match this transaction: the fee must be paid by your account, of the kind this route uses, with exactly the tip you chose. Nothing was sent."; break
        case "fee_state_height_unavailable":
        case "fee_reserve_inconsistent":
        case "fee_invalid":
        case "fee_missing":
        case "fee_review_invalid_fee":
        case "fee_review_missing_fee":
        case "fee_review_invalid_payload":
        case "fee_review_missing_report":
            text = "LEZ returned an incomplete or inconsistent fee. Nothing was sent."; break
        case "fee_review_would_revert":
            text = "The simulation shows this transfer would fail. Nothing was sent."; break
        case "fee_review_public_actor_not_admitted":
            text = "The simulation shows that a public account involved in this transaction has not been admitted on chain. Nothing was sent. If an account has never received funds, a first credit that carries its initial-key evidence (from a compatible sender, or from the wallet that holds it) may resolve this."; break
        case "fee_review_account_not_found":
        case "fee_review_key_not_found":
            text = "LEZ could not find this account or its signing key. Nothing was sent."; break
        case "fee_review_network_error":
        case "fee_review_dry_run_failed":
            text = "The sequencer could not simulate this transfer. Nothing was sent. Try reviewing again later."; break
        case "fee_review_not_saved":
            text = "The fee review could not be saved. Review the fee again."; break
        case "request_not_pending":
            text = "This request is no longer pending."; break
        case "request_not_found":
            text = "This request no longer exists."; break
        case "request_quarantined":
            text = "Sending is blocked while a transaction with an unknown outcome is unresolved. Do not resend."; break
        case "zone_identity_unavailable":
            text = "This wallet is not bound to a verified zone, so it cannot send."; break
        case "wallet_sync_incomplete":
            text = "Chain sync is incomplete for this wallet. Restart Field Wallet and reopen it before sending."; break
        case "wallet_not_ready":
        case "wallet_context_mismatch":
        case "request_identity_mismatch":
            text = "The wallet or account changed. Reopen the send dialog."; break
        case "keycard_execution_unsupported":
        case "keycard_runtime_migration_required":
        case "keycard_pin_required":
            text = "Keycard signing is not supported for sending yet."; break
        case "provider_execution_unsupported":
            text = "Requests from apps cannot be executed by Field Wallet."; break
        case "signing_source_unsupported":
        case "execution_route_unsupported":
        case "account_kind_mismatch":
        case "transaction_origin_mismatch":
            text = "Only supported transfers prepared and signed by this wallet can be sent."; break
        case "persistence_failed":
            text = "The wallet could not save this request's state. Do not resend. Restart Field Wallet and check Activity."; break
        case "execution_failed":
            text = "LEZ rejected the transaction. It was not executed."; break
        case "submitted_fee_mismatch":
            text = "LEZ accepted the transaction with a fee that differs from your review. Check Activity. Do not resend."; break
        case "execution_indeterminate":
        case "execution_response_lost":
        case "execution_response_mismatch":
        case "fee_review_unverified":
        case "fee_review_refresh_unverified":
        case "fee_review_has_tx_hash":
        case "fee_review_not_dry_run":
            text = "The outcome could not be verified. The transaction may or may not have been sent. Do not resend."; break
        default:
            text = "The request was refused."
        }
        return code ? text + " (" + code + ")" : text
    }

    // Network the confirmation applies to: the verified zone this wallet is
    // bound to, or a plain statement that it is not bound.
    readonly property string sendNetworkLabel: {
        if (zoneBinding.code === "zone_already_bound" && !zoneBinding.pendingReopen
                && zoneBinding.network)
            return zoneBinding.network + " · zone " + shortAccount(zoneBinding.zoneId || "")
        return "Not bound to a verified zone"
    }

    // Friendly network label; the verified zone identifier remains Advanced-only.
    readonly property string compactNetworkLabel: zoneBinding.code === "zone_already_bound"
        && !zoneBinding.pendingReopen && zoneBinding.network
        ? (zoneBinding.network === "lez-testnet" ? "LEZ Testnet" : zoneBinding.network)
        : "Not bound to a verified zone"

    // Mirrors the core's execution eligibility policy
    // (execution_eligibility.h): only wallet-originated, software-signed
    // transfers from a public account, or from a private account to another
    // owned private account or to an owned public account (deshielding), can
    // be executed, and only while submission is
    // enabled. Provider public transfers additionally require the explicit
    // core capability; Keycard execution is not enabled.
    function executionPolicyAllows(origin, kind, signingSource) {
        return signingSource === "software" && (
            (origin === "wallet" && (kind === "public" || kind === "private")) ||
            (origin === "provider" && kind === "public" &&
                !!(backend && backend.walletProviderTransferAvailable === true)))
    }

    function executionRouteSupported(origin, kind, signingSource) {
        return submissionEnabled
            && executionPolicyAllows(origin, kind, signingSource)
    }

    // Only an explicitly advertised provider route with a bound fee review
    // can be confirmed; the core independently revalidates authority.

    readonly property bool publicProgramApproval:
        !!activeApproval && activeApproval.type === "public_program_proposal"

    readonly property bool providerReviewCandidate:
        !!activeApproval
        && activeApproval.type === "public_native_transfer"
        && activeApproval.accountKind === "public"
        && !approvalIsKeycard

    // Every native route an app may propose (CK4). Private sources and owned
    // private recipients were separately approved for the app; foreign
    // private recipients are named by public receive keys only.
    readonly property var appNativeTransferTypes: [
        "public_native_transfer", "public_to_private_native_transfer",
        "private_to_private_native_transfer", "private_to_public_native_transfer",
        "public_to_foreign_private_native_transfer",
        "private_to_foreign_private_native_transfer"]
    readonly property bool appTransferCandidate:
        !!activeApproval && appNativeTransferTypes.indexOf(String(activeApproval.type)) >= 0
        && !approvalIsKeycard
    readonly property bool appTransferForeignKeys:
        appTransferCandidate && /_foreign_private_/.test(String(activeApproval.type))
        && !!activeApproval.recipientKeys
        && /^[0-9a-f]{64}$/.test(String(activeApproval.recipientKeys.nullifierPublicKey))
        && /^[0-9a-f]{2368}$/.test(String(activeApproval.recipientKeys.viewingPublicKey))
        && String(activeApproval.recipientKeys.nullifierPublicKey)
            === String(activeApproval.destinationAccountId)

    // An app's transfer proposal is reviewed and sent in Send, by the wallet
    // user, from the requested account: Field adopts the exact proposal into
    // a wallet Send. The app never sends it.
    readonly property bool appTransferAdoptable:
        appTransferCandidate && activeApproval.adoptable === true
        && (!/_foreign_private_/.test(String(activeApproval.type)) || appTransferForeignKeys)
    readonly property bool appTransferAccountSelected:
        appTransferAdoptable && !!liveAccountId &&
        String(activeApproval.accountId).toLowerCase() === liveAccountId.toLowerCase()

    function reviewAppTransferInSend() {
        if (!appTransferAccountSelected || approvalBusy || !backend ||
                !backend.adoptProviderTransfer)
            return false
        var a = activeApproval
        var baseUnits = stripLeadingZeros(le16ToDecimal(a.amountLe16Hex))
        var text = baseUnitsToTokenText(baseUnits)
        var keys = appTransferForeignKeys
        var destination = String(a.destinationAccountId).toLowerCase()
        // The amount and recipient shown must be exactly the proposed ones.
        if (!text || tokensToBaseUnits(text) !== baseUnits ||
                (!keys && accountIdFromAddress(publicAddress(destination)) !== destination) ||
                String(a.accountKind) !== String(liveAccountKind))
            return false
        openedProviderApprovalKey = ""
        sendDialog.accountId = liveAccountId
        sendDialog.accountKind = String(a.accountKind)
        sendDialog.adoptedFromRequest = String(a.requestId)
        sendDialog.adoptedFromApp = root.safeAppIdentity(a.moduleName) +
            (a.moduleInstance ? " / " + root.safeAppIdentity(a.moduleInstance) : "")
        sendDialog.open()
        sendDialog.applyRouteOfKind(
            keys ? String(a.type)
                 : String(a.type) === "public_to_private_native_transfer" ? "public_to_owned_private_native_transfer"
                 : String(a.type) === "private_to_private_native_transfer" ? "private_to_owned_private_native_transfer"
                 : String(a.type), destination)
        if (keys) {
            sendDialog.foreignKeysMode = true
            sendRecipientKeys.text = a.recipientKeys.nullifierPublicKey + "\n"
                + a.recipientKeys.viewingPublicKey + "\n"
        } else {
            // Display canonical addresses for either kind; preparation still
            // checks the exact canonical account ID independently.
            sendRecipient.text = base58FromAccountHex(destination)
        }
        sendAmount.text = text
        return true
    }

    readonly property var providerFeeReview: {
        if (!approvalVisible || !providerReviewCandidate || !backend ||
                !backend.approvalFeeReviewJson)
            return null

        try {
            var r = JSON.parse(backend.approvalFeeReviewJson)
            var a = activeApproval

            if (r.ok !== true || r.origin !== "provider"
                    || r.requestId !== String(a.requestId)
                    || r.moduleName !== a.moduleName
                    || r.moduleInstance !== String(a.moduleInstance || "")
                    || r.accountId !== a.accountId
                    || r.destinationAccountId !== a.destinationAccountId
                    || r.amountLe16Hex !== a.amountLe16Hex
                    || !zoneBinding
                    || r.zoneId !== zoneBinding.zoneId)
                return null

            var f = r.feeReview
            var decimal = /^(0|[1-9][0-9]*)$/

            if (typeof r.confirmationToken !== "string"
                    || !/^[0-9a-f]{32}$/.test(r.confirmationToken)
                    || /^0+$/.test(r.confirmationToken)
                    || !f || f.kind !== "public"
                    || f.maxChargeEnforceable !== true
                    || typeof f.maxCharge !== "string"
                    || typeof f.feeAtHead !== "string"
                    || typeof f.tip !== "string"
                    || typeof f.payer !== "string"
                    || !decimal.test(f.maxCharge)
                    || !decimal.test(f.feeAtHead)
                    || !decimal.test(f.tip)
                    || !f.payer.length
                    || compareDecimal(f.feeAtHead, f.maxCharge) === 1)
                return null

            f.confirmationToken = r.confirmationToken
            return f
        } catch (error) {
            return null
        }
    }

    readonly property bool approvalExecutable:
        !!activeApproval && providerReviewCandidate && !!providerFeeReview
        && providerFeeReview.tip === providerApprovalTip.text
        && executionRouteSupported("provider", "public", "software")
        && !approvalBusy && !executionUnsafe && !syncIncomplete && walletState === "open"

    readonly property bool executionUnsafe:
        !!(backend && backend.walletExecutionUnsafe)
    readonly property int unmatchedQuarantine:
        backend && backend.walletUnmatchedQuarantine ? backend.walletUnmatchedQuarantine : 0

    readonly property string safetyBannerText: {
        if (walletState !== "open")
            return ""
        var parts = []
        if (executionUnsafe)
            parts.push("Field Wallet could not save the record of a transaction that may have "
                + "been sent, so all sending is halted until you restart. Do not send it again. "
                + "Quit Field Wallet, check free disk space and folder permissions, then reopen it.")
        if (unmatchedQuarantine > 0)
            parts.push(unmatchedQuarantine + (unmatchedQuarantine === 1
                    ? " transaction that may have been sent is" : " transactions that may have been sent are")
                + " missing from your history. Do not repeat similar transfers until you have "
                + "checked the recipient's balance. Keep transactions.quarantine.json in the "
                + "Field Wallet data folder for support.")
        return parts.join("\n\n")
    }

    readonly property string zoneBannerText: {
        if (walletState !== "open")
            return ""
        if (zoneBinding.pendingReopen)
            return "Zone bound. Close and reopen this wallet to apply it."
        if (zoneBinding.code === "zone_bindable")
            return "This wallet is not bound to a verified zone yet."
        if (zoneBinding.code === "wallet_zone_conflict")
            return "This wallet is bound to a different zone than the verified one. Sending stays blocked."
        return ""
    }

    Connections {
        target: root.backend
        ignoreUnknownSignals: true
        function onAccountIdChanged() { Qt.callLater(root.refreshActivity); Qt.callLater(root.refreshPrivateInbox) }
        function onWalletStateChanged() { Qt.callLater(root.refreshActivity); Qt.callLater(root.refreshPrivateInbox) }
        function onBackgroundSyncInFlightChanged() {
            if (!root.backgroundSyncBusy)
                Qt.callLater(function() {
                    root.refreshExecutionAvailability()
                    root.refreshApprovals()
                    root.refreshActivity()
                    root.refreshPrivateInbox()
                    if (receiveDialog.visible) {
                        receiveDialog.requestInitialKey()
                        receiveDialog.requestPrivateKeys()
                    }
                })
        }
    }

    Connections {
        target: sendDialog
        function onOpened() { root.refreshExecutionAvailability() }
        function onClosed() { root.refreshActivity() }
    }

    Component.onCompleted: {
        startupViewReady = true
        beginStartupReveal()
        Qt.callLater(function() {
            root.refreshWallet()
            root.refreshApprovals()
            root.refreshActivity()
        })
    }

    Timer {
        interval: 2000
        repeat: true
        running: root.walletState === "open" && !!root.backend && !root.backgroundSyncBusy

        onTriggered: {
            if (!root.approvalVisible) root.refreshApprovals()
            if (sendDialog.visible || tokenDialog.visible)
                root.refreshExecutionAvailability()
        }
    }

    Connections {
        target: logos

        function onViewModuleReadyChanged(
            moduleName,
            isReady) {
            if (moduleName ===
                    "field_wallet_ui" &&
                isReady) {
                Qt.callLater(function() {
                    root.refreshWallet()
                    root.refreshApprovals()
                })
            }
        }
    }

    readonly property color panel: fieldTheme.surface
    readonly property color dashboardPanel: fieldTheme.surfaceTranslucent
    readonly property color line: fieldTheme.border
    readonly property color primary: fieldTheme.text
    readonly property color secondary: fieldTheme.textTertiary
    readonly property color cyan: fieldTheme.accent
    readonly property color violet: fieldTheme.notification

    Image {
        id: openWalletHero
        objectName: "dashboardLandscape"
        visible: root.walletState === "open" || root.showKeycardDetails
        anchors.fill: parent
        source: Qt.resolvedUrl(
            "assets/branding/field-hero.png")
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        cache: true
        smooth: true
        mipmap: true
        // Lift only the landscape beneath the wallet; preserve card colors
        // and the opaque visual privacy screen above it.
        opacity: root.showKeycardDetails ? 0.18 : 0.34
    }

    Rectangle {
        visible: root.walletState === "open" || root.showKeycardDetails
        anchors.fill: parent
        objectName: "dashboardLandscapeScrim"
        color: fieldTheme.scrim
        opacity: root.showKeycardDetails ? 1.0 : 0.76
    }


    // Explicit delegates: host Qt styles must never supply light hover fills.
    component FieldMenu: Menu {
        padding: 5
        background: Rectangle {
            radius: 10
            color: root.panel
            border.width: 1
            border.color: root.line
        }
    }

    component FieldMenuItem: MenuItem {
        id: entry
        // Long labels (account names) wrap instead of eliding in menus, so
        // the full name is always readable there.
        property bool wrapLabel: false
        property bool requestAttention: false
        Accessible.name: text
        hoverEnabled: true
        leftPadding: entry.checkable ? 32 : 12
        rightPadding: 12
        topPadding: 10
        bottomPadding: 10
        background: Rectangle {
            implicitHeight: 36
            radius: 6
            color: !entry.enabled ? "transparent"
                : entry.down ? fieldTheme.pressed
                : entry.highlighted || entry.hovered || entry.activeFocus
                    ? fieldTheme.hover : entry.requestAttention ? fieldTheme.accentSoft : "transparent"
            border.width: entry.enabled && (entry.activeFocus || entry.requestAttention) ? 1 : 0
            border.color: root.cyan
        }
        contentItem: Text {
            text: entry.text
            color: entry.enabled ? root.primary : root.secondary
            font: entry.font
            textFormat: Text.PlainText
            elide: entry.wrapLabel ? Text.ElideNone : Text.ElideRight
            wrapMode: entry.wrapLabel ? Text.WrapAtWordBoundaryOrAnywhere : Text.NoWrap
            verticalAlignment: Text.AlignVCenter
        }
        indicator: Text {
            x: 12
            y: (entry.height - height) / 2
            visible: entry.checkable && entry.checked
            text: "✓"
            color: entry.enabled ? root.cyan : root.secondary
            font.pixelSize: 14
        }
    }

    component FieldMenuSeparator: MenuSeparator {
        contentItem: Rectangle {
            implicitHeight: 1
            color: root.line
        }
    }

    // Shared dark controls for every dialog: Send, Receive, Requests, token
    // management, recovery. Buttons use DialogActionButton
    // (roles: "primary", "secondary", "danger").
    component FieldTextField: TextField {
        id: field
        hoverEnabled: true
        color: enabled ? root.primary : root.secondary
        placeholderTextColor: root.secondary
        selectionColor: fieldTheme.selection
        selectedTextColor: root.primary
        selectByMouse: true
        leftPadding: 10
        rightPadding: 10
        background: Rectangle {
            implicitHeight: 38
            radius: 8
            color: !field.enabled ? fieldTheme.inset : field.readOnly ? fieldTheme.inset : fieldTheme.inset
            border.width: field.activeFocus ? 2 : 1
            border.color: field.activeFocus ? root.cyan
                : field.hovered && field.enabled ? fieldTheme.borderInteractive : root.line
        }
    }

    // One header for all dialogs: title, optional subtitle, same spacing.
    component DialogHeader: ColumnLayout {
        id: header
        property string title: ""
        property string subtitle: ""
        property bool centered: false
        spacing: 4
        Text {
            objectName: "dialogHeaderTitle"
            Layout.fillWidth: true
            text: header.title
            horizontalAlignment: header.centered ? Text.AlignHCenter : Text.AlignLeft
            textFormat: Text.PlainText
            color: root.primary
            font.pixelSize: 19
            font.weight: Font.DemiBold
            wrapMode: Text.WordWrap
            Accessible.role: Accessible.Heading
        }
        Text {
            objectName: "dialogHeaderSubtitle"
            Layout.fillWidth: true
            visible: text.length > 0
            text: header.subtitle
            horizontalAlignment: header.centered ? Text.AlignHCenter : Text.AlignLeft
            textFormat: Text.PlainText
            color: root.secondary
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }
    }

    Timer {
        interval: 30000
        repeat: true
        running: root.privateInboxAvailable && !root.foregroundActive
        onTriggered: root.refreshPrivateInbox()
    }

    component FieldActionButton: Button {
        id: action
        hoverEnabled: true
        leftPadding: 12
        rightPadding: 12
        topPadding: 8
        bottomPadding: 8
        background: Rectangle {
            implicitWidth: 76
            implicitHeight: 32
            radius: 10
            color: action.down ? fieldTheme.pressed : action.hovered ? fieldTheme.hover : fieldTheme.dialog
            border.width: 1
            border.color: action.activeFocus ? root.cyan : root.line
        }
        contentItem: Text {
            text: action.text
            color: action.enabled ? root.cyan : root.secondary
            font.pixelSize: 13
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            opacity: action.enabled ? 1.0 : 0.5
        }
    }

    // Static, public upstream references. No network requests or wallet data
    // are involved in opening this help or copying a link.
    readonly property var upstreamHelpTopics: ({
        publicReceive: {
            title: "Public first credit and LEZ Code",
            description: "A first credit can require both an address and an initial public key. First-credit support merged into LEZ dev; its Core integration is separate. Experimental LEZ Code v0 proposes a single interoperable receive identifier.",
            links: [
                { label: "LEZ Code v0 · LEZ #1208", url: "https://github.com/logos-blockchain/logos-execution-zone/pull/1208" },
                { label: "Core integration · #91", url: "https://github.com/logos-blockchain/logos-execution-zone-module/pull/91" },
                { label: "Design discussion · #1197", url: "https://github.com/logos-blockchain/logos-execution-zone/issues/1197" },
                { label: "First-credit Rust · #1199 (merged)", url: "https://github.com/logos-blockchain/logos-execution-zone/pull/1199" },
                { label: "First-credit Core · #86", url: "https://github.com/logos-blockchain/logos-execution-zone-module/pull/86" }
            ]
        },
        privateReceive: {
            title: "Simpler private receive identifiers",
            description: "External private payments currently require two public receive keys. Field's experimental LEZ Code v1 proposes bundling them into one zone-bound identifier. It does not remove the need to claim private payments.",
            links: [
                { label: "LEZ Code v1 · LEZ #1259", url: "https://github.com/logos-blockchain/logos-execution-zone/pull/1259" },
                { label: "Core integration · #102", url: "https://github.com/logos-blockchain/logos-execution-zone-module/pull/102" }
            ]
        },
        receipts: {
            title: "Transaction outcomes and receipts",
            description: "Inclusion alone is not execution success or recipient credit. Field contributes receipt lookup interfaces upstream so wallets can retrieve execution outcomes and actual fees through standard Core APIs.",
            links: [
                { label: "LEZ receipt lookup · #1221", url: "https://github.com/logos-blockchain/logos-execution-zone/pull/1221" },
                { label: "Core receipt lookup · #97", url: "https://github.com/logos-blockchain/logos-execution-zone-module/pull/97" }
            ]
        },
        history: {
            title: "Discovering wallet history",
            description: "Field's recorded activity is not a complete network history. The upstream chain-discovery work exposes block and transaction queries with structural validation, a step toward discovering incoming activity.",
            links: [
                { label: "LEZ chain discovery · #1223", url: "https://github.com/logos-blockchain/logos-execution-zone/pull/1223" },
                { label: "Core chain discovery · #98", url: "https://github.com/logos-blockchain/logos-execution-zone-module/pull/98" }
            ]
        },
        privateSync: {
            title: "Reliable private credit discovery",
            description: "Private accounts must synchronize before relying on balances. Field's upstream contribution checks complete, ordered block ranges before offering private credits to claim.",
            links: [
                { label: "Private block-range checks · #1220", url: "https://github.com/logos-blockchain/logos-execution-zone/pull/1220" }
            ]
        },
        inbox: {
            title: "Private payment Inbox",
            description: "Incoming private payments must be discovered, reviewed and claimed. Field's upstream Core contribution exposes the existing pending-message discovery and receipt operations to wallet applications.",
            links: [
                { label: "Core private message receipt · #101", url: "https://github.com/logos-blockchain/logos-execution-zone-module/pull/101" }
            ]
        },
        privateFees: {
            title: "Clearer private fee errors",
            description: "Private fees reserve funds for settlement. Field's upstream contribution distinguishes an insufficient fee reserve from an unrelated internal error; it does not change network fees.",
            links: [
                { label: "Private fee errors · #1225", url: "https://github.com/logos-blockchain/logos-execution-zone/pull/1225" }
            ]
        },
        simulation: {
            title: "Review before signing",
            description: "Fee simulation should not create a signature before approval. Field's upstream contribution returns public dry-run reports without signing, while preserving the normal execution path.",
            links: [
                { label: "Unsigned public simulation · #1232", url: "https://github.com/logos-blockchain/logos-execution-zone/pull/1232" }
            ]
        }
    })

    component UpstreamHelp: Button {
        id: upstreamButton
        required property string topic
        readonly property var help: root.upstreamHelpTopics[topic] || null
        enabled: !!help
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        implicitWidth: 26
        implicitHeight: 26
        Layout.preferredWidth: 26
        Layout.preferredHeight: 26
        padding: 0
        text: "?"
        Accessible.name: help ? "Upstream work: " + help.title : "Upstream work"
        Accessible.description: "Learn about related contributions and copy public pull request links"
        ToolTip.visible: hovered
        ToolTip.delay: 400
        ToolTip.text: Accessible.name
        contentItem: Text {
            text: upstreamButton.text
            color: upstreamButton.enabled ? root.cyan : fieldTheme.disabled
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            font.pixelSize: 13
            font.weight: Font.DemiBold
        }
        background: Rectangle {
            radius: width / 2
            color: upstreamButton.down ? fieldTheme.pressed
                : upstreamButton.hovered ? fieldTheme.hover : fieldTheme.inset
            border.color: upstreamButton.activeFocus ? fieldTheme.focus : fieldTheme.borderInteractive
            border.width: 1
        }
        onClicked: {
            if (!help) return
            upstreamHelpPopup.topic = topic
            upstreamHelpPopup.copiedIndex = -1
            upstreamHelpPopup.open()
        }
    }

    Popup {
        id: upstreamHelpPopup
        objectName: "upstreamHelpPopup"
        parent: Overlay.overlay
        anchors.centerIn: parent
        z: 100
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        width: Math.min(440, root.width - 32)
        padding: 18
        property string topic: ""
        property int copiedIndex: -1
        readonly property var help: root.upstreamHelpTopics[topic] || null
        onClosed: { copiedIndex = -1; topic = "" }
        background: Rectangle {
            color: fieldTheme.dialog
            radius: 12
            border.color: fieldTheme.borderInteractive
        }
        ColumnLayout {
            width: parent.width
            spacing: 10
            Text {
                objectName: "upstreamHelpTitle"
                Layout.fillWidth: true
                text: upstreamHelpPopup.help ? upstreamHelpPopup.help.title : ""
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: root.primary
                font.pixelSize: 16
                font.weight: Font.DemiBold
            }
            Text {
                Layout.fillWidth: true
                text: upstreamHelpPopup.help ? upstreamHelpPopup.help.description : ""
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: root.secondary
                font.pixelSize: 12
            }
            Text {
                Layout.fillWidth: true
                text: "Upstream contributions by terricola. Discussion and feedback welcome; links do not imply adoption."
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: root.secondary
                font.pixelSize: 11
            }
            Repeater {
                id: upstreamLinks
                objectName: "upstreamLinkRepeater"
                model: upstreamHelpPopup.help ? upstreamHelpPopup.help.links : []
                delegate: DialogActionButton {
                    required property var modelData
                    required property int index
                    objectName: "upstreamCopyLink" + index
                    Layout.fillWidth: true
                    text: upstreamHelpPopup.copiedIndex === index ? "Link copied"
                        : "Copy " + modelData.label + " link"
                    Accessible.name: "Copy " + modelData.label + " link"
                    onClicked: {
                        root.copyToClipboard(modelData.url)
                        upstreamHelpPopup.copiedIndex = index
                    }
                }
            }
            DialogActionButton {
                objectName: "upstreamHelpClose"
                text: "Close"
                Layout.alignment: Qt.AlignRight
                onClicked: upstreamHelpPopup.close()
            }
        }
    }

    component DashboardRefreshButton: Button {
        id: refreshAction
        property string actionLabel: "Refresh"
        property bool refreshing: false
        property bool syncAction: false
        property string busyLabel: "Operation in progress"
        property string tooltipLabel: actionLabel
        text: refreshing ? (syncAction ? "Syncing…" : "Refreshing…")
            : syncAction ? "Sync" : "Refresh"
        Accessible.name: actionLabel
        Accessible.description: refreshing ? busyLabel : tooltipLabel
        hoverEnabled: true
        Layout.preferredWidth: refreshing ? 110 : 85
        Layout.preferredHeight: 34
        leftPadding: 7
        rightPadding: 7
        topPadding: 5
        bottomPadding: 5
        ToolTip.visible: hovered
        ToolTip.delay: 500
        ToolTip.text: refreshing ? busyLabel : tooltipLabel
        background: Rectangle {
            radius: 10
            color: !refreshAction.enabled ? fieldTheme.dialog
                : refreshAction.down ? fieldTheme.pressed
                : refreshAction.hovered ? fieldTheme.hover : fieldTheme.dialog
            border.width: 1
            border.color: refreshAction.activeFocus ? root.cyan : root.line
        }
        contentItem: Item {
            Row {
                anchors.centerIn: parent
                spacing: 5
                Canvas {
                    id: refreshGlyph
                    objectName: "dashboardRefreshGlyph"
                    width: 16
                    height: 16
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !refreshAction.refreshing
                    property bool active: refreshAction.enabled
                    property bool sync: refreshAction.syncAction
                    onActiveChanged: requestPaint()
                    onSyncChanged: requestPaint()
                    onPaint: {
                        var ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        ctx.strokeStyle = refreshAction.enabled ? root.cyan : root.secondary
                        ctx.lineWidth = 1.4
                        ctx.lineCap = "round"
                        ctx.lineJoin = "round"
                        ctx.beginPath()
                        if (sync) {
                            // Two directed arcs distinguish synchronization.
                            ctx.arc(8, 8, 5, Math.PI, 1.8 * Math.PI, false)
                            ctx.stroke()
                            ctx.beginPath()
                            ctx.moveTo(13, 2); ctx.lineTo(12, 5); ctx.lineTo(9, 4)
                            ctx.stroke()
                            ctx.beginPath()
                            ctx.arc(8, 8, 5, 0, .8 * Math.PI, false)
                            ctx.stroke()
                            ctx.beginPath()
                            ctx.moveTo(3, 14); ctx.lineTo(4, 11); ctx.lineTo(7, 12)
                        } else {
                            ctx.arc(8, 8, 5, -Math.PI / 4, 3 * Math.PI / 2, false)
                            ctx.stroke()
                            ctx.beginPath()
                            ctx.moveTo(6, 1); ctx.lineTo(8, 3); ctx.lineTo(5.5, 4.5)
                        }
                        ctx.stroke()
                    }
                }
                FieldBusyIndicator {
                    objectName: "dashboardRefreshSpinner"
                    anchors.verticalCenter: parent.verticalCenter
                    width: 18
                    height: 18
                    padding: 0
                    running: refreshAction.refreshing
                    visible: running
                }
                Text {
                    objectName: "dashboardRefreshLabel"
                    text: refreshAction.text
                    color: refreshAction.enabled || refreshAction.refreshing ? root.cyan : root.secondary
                    font.pixelSize: 11
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
        }
    }

    // Account rows are distinct cards, not the adjoining compact
    // segments above. An unselected account must look selectable even
    // without a mouse hover, and choosing one never changes the route.
    component OwnedRecipientButton: Button {
        id: row
        property bool chosen: false
        implicitHeight: Math.max(40, contentItem.implicitHeight + topPadding + bottomPadding)
        leftPadding: 12
        rightPadding: 12
        topPadding: 8
        bottomPadding: 8
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Accessible.role: Accessible.RadioButton
        Accessible.checkable: true
        Accessible.checked: chosen
        Accessible.name: text
        background: Rectangle {
            objectName: "ownedRecipientCard"
            radius: 8
            color: !row.enabled ? fieldTheme.inset
                : row.down ? fieldTheme.pressed
                : row.chosen ? fieldTheme.accentSoft
                : row.hovered ? fieldTheme.hover : fieldTheme.inset
            border.width: row.activeFocus ? 2 : 1
            border.color: row.activeFocus ? fieldTheme.focus
                : !row.enabled ? fieldTheme.border
                : row.chosen ? fieldTheme.accent
                : row.hovered ? fieldTheme.borderInteractive : fieldTheme.borderStrong
        }
        contentItem: RowLayout {
            spacing: 9
            Rectangle {
                objectName: "ownedRecipientRadio"
                Layout.preferredWidth: 16
                Layout.preferredHeight: 16
                Layout.alignment: Qt.AlignVCenter
                radius: 8
                color: "transparent"
                border.width: 1
                border.color: !row.enabled ? fieldTheme.textMuted
                    : row.chosen ? fieldTheme.accent : fieldTheme.textSecondary
                Rectangle {
                    objectName: "ownedRecipientRadioDot"
                    anchors.centerIn: parent
                    width: 8
                    height: 8
                    radius: 4
                    color: row.enabled ? fieldTheme.accent : fieldTheme.textMuted
                    visible: row.chosen
                }
            }
            Text {
                objectName: "ownedRecipientLabel"
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: row.text
                textFormat: Text.PlainText
                color: !row.enabled ? fieldTheme.textMuted
                    : row.chosen ? fieldTheme.accent : fieldTheme.text
                font.pixelSize: 12
                font.weight: row.chosen ? Font.DemiBold : Font.Normal
                wrapMode: Text.WrapAnywhere
                verticalAlignment: Text.AlignVCenter
            }
        }
    }

    component ActivityScopeChoice: Button {
        id: scopeChoice
        property bool selected: false
        readonly property bool checkedScope: selected
        checkable: false
        hoverEnabled: true
        padding: 6
        Accessible.role: Accessible.RadioButton
        Accessible.checkable: true
        Accessible.checked: selected
        Accessible.name: text
        background: Rectangle {
            radius: 7
            color: scopeChoice.selected ? fieldTheme.accentSoft
                : !scopeChoice.enabled ? fieldTheme.inset
                : scopeChoice.down ? fieldTheme.pressed
                : scopeChoice.hovered ? fieldTheme.hover : fieldTheme.inset
            border.color: scopeChoice.activeFocus || scopeChoice.selected ? fieldTheme.accentBorder : "transparent"
            border.width: 1
        }
        contentItem: Text {
            text: scopeChoice.text
            color: !scopeChoice.enabled ? root.secondary : scopeChoice.selected ? root.cyan : root.primary
            font.pixelSize: 11
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    // Wallet setup / import layout
    readonly property int onboardingWidth: 540
    readonly property int onboardingPageGap: 16
    readonly property int onboardingSectionGap: 10
    readonly property int onboardingControlHeight: 42
    readonly property int onboardingWalletCardHeight: 76
    readonly property int onboardingChoiceCardHeight: 68
    readonly property int onboardingControlRadius: 12
    readonly property int onboardingCardRadius: 14
    readonly property int onboardingFooterHeight: 34

    TextInput {
        id: clipboardProxy
        x: -10000
        y: -10000
        width: 1
        height: 1
        opacity: 0
        focus: false
    }

    ScrollView {
        id: walletScroll
        objectName: "walletScroll"
        enabled: !root.restorePresentation && !root.dashboardEntryHolding && !root.pendingDashboardSubmission

        visible:
            root.recoveryPhrase.length === 0
            && (root.showKeycardDetails
                ? !!root.backend
                  && root.backend.keycardAccountId.length === 64
                : root.walletState === "open" && root.hasAccount)

        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: experimentalBadge.top
        anchors.bottomMargin: 4
        clip: true

        // Supply the viewport explicitly. The control observes the
        // Flickable's content size rather than deriving it from a child
        // whose height in turn depends on ScrollView.contentHeight.
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ScrollBar.vertical.policy: ScrollBar.AsNeeded

        Flickable {
            id: walletFlick
            objectName: "walletDashboardFlick"
            contentWidth: width
            contentHeight: Math.max(height, openWalletContent.implicitHeight + 28)
            boundsBehavior: Flickable.StopAtBounds
            flickableDirection: Flickable.VerticalFlick

            ColumnLayout {
                id: openWalletContent
                objectName: "openWalletContent"

                x: 24
                y: 24
                width: Math.max(0, walletFlick.width - 48)
                height: Math.max(0, walletFlick.contentHeight - 28)
                spacing: 16

        RowLayout {
            Layout.fillWidth: true

            Rectangle {
                Layout.preferredWidth: 174
                Layout.preferredHeight: 42
                radius: 21
                color: fieldTheme.surfaceTranslucent

                border.width: 1
                border.color: fieldTheme.accentBorder

                Text {
                    anchors.centerIn: parent
                    text: "Field Wallet"
                    color: root.primary
                    font.pixelSize: 21
                    font.weight: Font.DemiBold
                }
            }

            Item { Layout.fillWidth: true }

            Button {
                id: walletSelector
                objectName: "activeWalletSelector"
                // Grow toward the flexible spacer, not over the zone badge.
                // Natural text width is independent of the arranged layout.
                Layout.preferredWidth: Math.max(210, Math.ceil(walletNameLabel.implicitWidth
                    + walletSelectorChevron.implicitWidth + leftPadding + rightPadding
                    + 6 + (pendingConnection ? walletConnectionBadge.Layout.preferredWidth + 6 : 0)) + 2)
                Layout.minimumWidth: walletSelectorChevron.implicitWidth + leftPadding + rightPadding
                    + 6 + (pendingConnection ? walletConnectionBadge.Layout.preferredWidth + 6 : 0)
                Layout.preferredHeight: 40
                hoverEnabled: true
                readonly property bool pendingConnection: connectedAppsPanel.pendingRequestCount > 0
                text: "Wallet · " + root.currentWalletLabel + (pendingConnection
                    ? " · " + connectedAppsPanel.pendingRequestLabel : "") + "  ▾"
                Accessible.name: "Wallet · " + root.currentWalletLabel + (pendingConnection
                    ? " · " + connectedAppsPanel.pendingRequestLabel + " awaiting review" : "")
                enabled: !root.privacyMode && !root.walletHomeVisible
                onClicked: walletMenu.open()
                background: Rectangle {
                    radius: 20
                    color: walletSelector.hovered ? fieldTheme.hover
                        : walletSelector.pendingConnection ? fieldTheme.accentSoft : root.panel
                    border.width: walletSelector.pendingConnection ? 2 : 1
                    border.color: walletSelector.activeFocus || walletSelector.pendingConnection ? root.cyan : root.line
                }
                contentItem: RowLayout {
                    spacing: 6
                    Text {
                        id: walletNameLabel
                        objectName: "activeWalletNameLabel"
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        text: "Wallet · " + root.currentWalletLabel
                        color: root.primary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        textFormat: Text.PlainText
                        elide: Text.ElideMiddle
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    Rectangle {
                        id: walletConnectionBadge
                        objectName: "walletConnectionRequestBadge"
                        visible: walletSelector.pendingConnection
                        Layout.preferredWidth: Math.min(94, connectionBadgeText.implicitWidth + 12)
                        Layout.preferredHeight: 22
                        radius: 11
                        color: root.cyan
                        Text {
                            id: connectionBadgeText
                            objectName: "walletConnectionRequestBadgeText"
                            anchors.fill: parent
                            anchors.leftMargin: 6
                            anchors.rightMargin: 6
                            text: connectedAppsPanel.pendingRequestCount + (connectedAppsPanel.pendingRequestCount === 1
                                ? " request" : " requests")
                            color: fieldTheme.textOnAccent
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                    Text {
                        id: walletSelectorChevron
                        text: "▾"
                        color: root.primary
                        font.pixelSize: 12
                        verticalAlignment: Text.AlignVCenter
                    }
                }
                FieldMenu {
                    id: walletMenu
                    objectName: "walletMenu"
                    popupType: Popup.Item
                    y: walletSelector.height
                    width: 230
                    palette.window: root.panel
                    palette.text: root.primary
                    palette.windowText: root.primary
                    palette.buttonText: root.primary
                    palette.highlight: fieldTheme.selection
                    palette.highlightedText: root.primary
                    // Said before the user picks another wallet, not after.
                    FieldMenuItem {
                        objectName: "walletSwitchRestartNote"
                        enabled: false
                        wrapLabel: true
                        text: "One wallet per session: opening another wallet needs a restart"
                    }
                    FieldMenuItem {
                        objectName: "manageWalletsMenuItem"
                        text: "Switch or manage wallets…"
                        onTriggered: root.returnToWalletSetup()
                    }
                    FieldMenuItem {
                        objectName: "connectedAppsButton"
                        requestAttention: connectedAppsPanel.pendingRequestCount > 0
                        wrapLabel: requestAttention
                        text: "Connected apps" + (requestAttention
                            ? "\n" + connectedAppsPanel.pendingRequestLabel : "")
                        enabled: !root.privacyMode && root.walletState === "open"
                        onTriggered: connectedAppsPanel.openPanel()
                    }
                    FieldMenuSeparator {}
                    FieldMenuItem {
                        objectName: "developerResourcesMenuItem"
                        text: "Developer resources ↗"
                        // Fixed project documentation only. Never include wallet context.
                        onTriggered: Qt.openUrlExternally("https://github.com/0xterricola/field-wallet#readme")
                    }
                }
            }

            Rectangle {
                id: lezBadge
                objectName: "lezZoneBadge"
                readonly property bool zoneVerified: root.zoneBinding.code === "zone_already_bound"
                    && !root.zoneBinding.pendingReopen && !!root.zoneBinding.network
                readonly property string networkName: root.zoneBinding.network && root.zoneBinding.network !== "lez-testnet"
                    ? root.zoneBinding.network : "LEZ Testnet"
                Layout.preferredWidth: Math.max(72, lezBadgeRow.implicitWidth + 24)
                Layout.preferredHeight: 34
                Accessible.name: networkName + (zoneVerified ? ", zone verified" : ", zone not verified")
                radius: 17
                color: fieldTheme.surfaceTranslucent
                border.width: 1
                border.color: root.line

                Row {
                    id: lezBadgeRow
                    anchors.centerIn: parent
                    spacing: 7

                    Text {
                        objectName: "lezZoneDot"
                        text: "●"
                        color: lezBadge.zoneVerified ? root.cyan : root.secondary
                        font.pixelSize: 9
                    }

                    Text {
                        objectName: "lezZoneLabel"
                        text: lezBadge.networkName
                        color: root.primary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }
                }
            }


        }

        Rectangle {
            id: accountSummaryPanel
            objectName: "accountSummaryPanel"
            Layout.fillWidth: true
            // Grows with its content (readiness note, stacked balance).
            Layout.preferredHeight: Math.max(96, accountCardRow.implicitHeight + 36)
            radius: 22
            color: root.dashboardPanel
            border.width: 1
            border.color: root.line

            // Narrow cards stack the balance under the account identity.
            readonly property bool stacked: width < 560
            // Widths for the card's children come from the card itself, never
            // from the layout they sit in (self-referencing layout sizes
            // re-enter the layout while it arranges).
            readonly property real innerWidth: Math.max(0, width - 36)
            readonly property real balanceMaxWidth: stacked ? innerWidth : innerWidth * 0.6
            readonly property real nameMaxWidth: stacked ? innerWidth
                : Math.max(0, innerWidth - 16 - Math.min(balanceMaxWidth, balanceMetrics.advanceWidth))

            GridLayout {
                id: accountCardRow
                objectName: "accountCardLayout"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 18
                anchors.rightMargin: 18
                columns: accountSummaryPanel.stacked ? 1 : 2
                columnSpacing: 16
                rowSpacing: 10

                ColumnLayout {
                    id: accountIdentity
                    objectName: "accountIdentity"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 0
                    Layout.alignment: Qt.AlignLeft | Qt.AlignVCenter
                    spacing: 3

                    Button {
                        id: accountSelector
                        visible: !root.showKeycardDetails
                        objectName: "accountSelector"
                        readonly property string accountName: root.selectedAccountName()
                        text: accountName
                        Layout.alignment: Qt.AlignLeft
                        Layout.minimumWidth: 0
                        // The full name when it fits; only a genuinely long
                        // name is elided (the chevron never is).
                        Layout.preferredWidth: Math.min(accountSummaryPanel.nameMaxWidth,
                            accountNameMetrics.advanceWidth + 32 + leftPadding + rightPadding)
                        Layout.maximumWidth: accountSummaryPanel.nameMaxWidth
                        leftPadding: 8
                        rightPadding: 8
                        hoverEnabled: true
                        TextMetrics {
                            id: accountNameMetrics
                            text: accountSelector.accountName
                            font: accountSelectorName.font
                        }
                        Accessible.name: "Active account: " + accountName + ". Open account picker."
                        enabled: root.accountControlsEnabled
                        onClicked: accountMenu.open()
                        contentItem: RowLayout {
                            spacing: 8
                            Text {
                                id: accountSelectorName
                                objectName: "accountSelectorName"
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                text: accountSelector.accountName
                                textFormat: Text.PlainText
                                color: root.primary
                                elide: Text.ElideRight
                                font.pixelSize: 19
                                font.weight: Font.DemiBold
                                verticalAlignment: Text.AlignVCenter
                            }
                            Text {
                                objectName: "accountSelectorChevron"
                                Layout.preferredWidth: 16
                                text: "▾"
                                color: accountSelector.enabled ? root.secondary : root.line
                                font.pixelSize: 14
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                        background: Rectangle {
                            color: accountSelector.down ? fieldTheme.pressed
                                : accountSelector.hovered ? fieldTheme.hover : "transparent"
                            radius: 8
                            border.width: accountSelector.activeFocus ? 1 : 0
                            border.color: root.cyan
                        }

                        FieldMenu {
                            id: accountMenu
                            popupType: Popup.Item
                            objectName: "accountMenu"
                            y: accountSelector.height
                            width: Math.min(380, Math.max(310, accountSummaryPanel.width - 36))
                            palette.window: root.panel
                            palette.text: root.primary
                            palette.windowText: root.primary
                            palette.buttonText: root.primary
                            palette.highlight: fieldTheme.selection
                            palette.highlightedText: root.primary

                            Instantiator {
                                model: root.accounts
                                delegate: FieldMenuItem {
                                    id: accountMenuEntry
                                    required property var modelData
                                    wrapLabel: true
                                    text: (modelData.name || "Account")
                                        + " · " + (modelData.accountKind === "private" ? "Private" : "Public")
                                        + " · " + root.shortAccount(root.accountAddress(modelData.accountId, modelData.accountKind))
                                    checkable: true
                                    checked: modelData.accountId === root.liveAccountId
                                    onTriggered: {
                                        var selectedId = modelData.accountId
                                        root.selectDashboardAccount(selectedId)
                                    }
                                }
                                onObjectAdded: function(index, object) { accountMenu.insertItem(index, object) }
                                onObjectRemoved: function(index, object) { accountMenu.removeItem(object) }
                            }

                            FieldMenuSeparator {}
                            FieldMenuItem {
                                objectName: "createPublicAccountAction"
                                text: "Add public account"
                                enabled: root.accountControlsEnabled && root.accountsLoaded
                                onTriggered: root.runOperation("Creating public account…", function() {
                                    root.backend.createPublicAccount()
                                })
                            }
                            FieldMenuItem {
                                objectName: "createPrivateAccountAction"
                                text: "Add private account"
                                enabled: root.accountControlsEnabled && root.accountsLoaded
                                onTriggered: root.runOperation("Creating private account…", function() {
                                    root.backend.createPrivateAccount()
                                })
                            }
                            FieldMenuSeparator {}
                            FieldMenuItem {
                                id: manageAccountsEntry
                                text: "Manage accounts…"
                                onTriggered: accountManager.open()
                            }
                            FieldMenuItem {
                                id: refreshAccountsEntry
                                text: "Refresh accounts"
                                onTriggered: root.runOperation("Refreshing accounts…", root.refreshWallet)
                            }
                        }
                }
                    Text {
                        visible: root.showKeycardDetails
                        text: "Keycard · Hardware-backed account"
                        color: root.primary
                        font.pixelSize: 14
                    }
                    Text {
                        objectName: "accountAddressText"
                        Layout.leftMargin: root.showKeycardDetails ? 0 : 8
                        text: root.shortAccount(root.showKeycardDetails
                            ? root.publicAddress(root.displayedAccountId)
                            : root.accountAddress(root.displayedAccountId, root.liveAccountKind))
                        color: root.secondary
                        font.family: "Monospace"
                        font.pixelSize: 13
                    }
                    // Readiness of the selected software public account only.
                    Text {
                        objectName: "accountReadinessLabel"
                        readonly property var entry: root.showKeycardDetails ? null
                            : root.readinessFor(root.liveAccountId, root.liveAccountKind)
                        visible: !!entry && entry.state !== "ready"
                        text: entry && entry.state === "checking" ? "Checking account…" : "Account not verified"
                        color: root.secondary
                        font.pixelSize: 12
                    }
                    Text {
                        objectName: "accountReadinessNote"
                        readonly property var entry: root.showKeycardDetails ? null
                            : root.readinessFor(root.liveAccountId, root.liveAccountKind)
                        visible: !!entry && entry.state === "unable_to_verify"
                        Layout.fillWidth: true
                        Layout.maximumWidth: 420
                        text: "A new account that has not received funds can also show this status."
                        color: root.secondary
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                    }
            }

                ColumnLayout {
                    id: accountBalance
                    objectName: "accountBalance"
                    Layout.fillWidth: accountSummaryPanel.stacked
                    Layout.minimumWidth: 0
                    // Desktop: pinned to the card's right inset, never wider
                    // than 60% of the card so the name keeps its room.
                    Layout.maximumWidth: accountSummaryPanel.balanceMaxWidth
                    Layout.alignment: accountSummaryPanel.stacked
                        ? Qt.AlignLeft | Qt.AlignTop
                        : Qt.AlignRight | Qt.AlignVCenter
                    spacing: 2
                    Text {
                        objectName: "balanceText"
                        Layout.alignment: accountSummaryPanel.stacked ? Qt.AlignLeft : Qt.AlignRight
                        Layout.maximumWidth: accountSummaryPanel.balanceMaxWidth
                        text: root.formatTokenPlain(root.displayedBalanceRaw)
                        textFormat: Text.PlainText
                        color: root.primary
                        // Exact balances are never rounded: long ones shrink,
                        // then wrap, instead of being cut.
                        font.pixelSize: accountSummaryPanel.balanceMaxWidth > 0
                                && balanceMetrics.advanceWidth > accountSummaryPanel.balanceMaxWidth
                            ? Math.max(18, Math.floor(36 * accountSummaryPanel.balanceMaxWidth / balanceMetrics.advanceWidth))
                            : 36
                        wrapMode: Text.WrapAnywhere
                        horizontalAlignment: accountSummaryPanel.stacked ? Text.AlignLeft : Text.AlignRight
                        font.weight: Font.DemiBold
                        Accessible.name: "Balance " + text + " " + root.tokenSymbol
                        TextMetrics {
                            id: balanceMetrics
                            text: root.formatTokenPlain(root.displayedBalanceRaw)
                            font.pixelSize: 36
                            font.weight: Font.DemiBold
                        }
                    }
                    Text {
                        objectName: "balanceUnitText"
                        Layout.alignment: accountSummaryPanel.stacked ? Qt.AlignLeft : Qt.AlignRight
                        text: "LEZ balance · " + root.tokenSymbol
                        color: root.secondary
                        font.pixelSize: 12
                    }
                }
            }
        }

        Text {
            objectName: "dashboardWalletError"
            visible: root.liveError.length > 0
            Layout.fillWidth: true
            text: root.liveError
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: root.secondary
            font.pixelSize: 11
        }

        // A possibly sent transaction that could not be recorded. Shown above
        // everything else, with what to do, and never dismissible.
        Rectangle {
            id: safetyBanner
            objectName: "safetyBanner"
            Layout.fillWidth: true
            Layout.preferredHeight: safetyText.implicitHeight + 24
            visible: root.safetyBannerText.length > 0
            radius: 12
            color: fieldTheme.errorSoft
            border.width: 1
            border.color: fieldTheme.error

            Text {
                id: safetyText
                objectName: "safetyBannerText"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                wrapMode: Text.WordWrap
                text: root.safetyBannerText
                color: root.primary
                font.pixelSize: 12
            }
        }

        Rectangle {
            id: syncBanner
            objectName: "syncIncompleteBanner"
            Layout.fillWidth: true
            Layout.preferredHeight: 44
            visible: root.syncIncomplete
            radius: 12
            color: fieldTheme.warningSoft
            border.width: 1
            border.color: fieldTheme.warningBorder

            Text {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
                text: "Chain sync incomplete: balances may be out of date and sending is disabled. "
                    + "Restart Field Wallet and reopen this wallet to retry."
                color: root.primary
                font.pixelSize: 12
            }
        }

        // Gate 2: an existing wallet without a zone_id trusts whatever zone
        // its sequencer reports until the user binds it to the reviewed pin.
        Rectangle {
            id: zoneBanner
            objectName: "zoneBanner"
            Layout.fillWidth: true
            Layout.preferredHeight: 44
            visible: root.zoneBannerText.length > 0
            radius: 12
            color: fieldTheme.warningSoft
            border.width: 1
            border.color: root.zoneBinding.code === "wallet_zone_conflict" ? fieldTheme.error : fieldTheme.warningBorder

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 14
                anchors.rightMargin: 14
                spacing: 12

                Text {
                    objectName: "zoneBannerText"
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    text: root.zoneBannerText
                    color: root.primary
                    font.pixelSize: 12
                }

                Text {
                    objectName: "zoneReviewButton"
                    visible: root.zoneBinding.code === "zone_bindable"
                        && !root.zoneBinding.pendingReopen
                    text: "Review zone"
                    color: zoneReviewMouse.enabled ? root.cyan : root.secondary
                    font.pixelSize: 12
                    font.weight: Font.DemiBold

                    MouseArea {
                        id: zoneReviewMouse
                        anchors.fill: parent
                        anchors.margins: -6
                        enabled: root.walletState === "open" && !!root.backend
                            && !root.backend.zoneBindingBusy
                        cursorShape: Qt.PointingHandCursor
                        onClicked: zoneBindDialog.open()
                    }
                }
            }
        }

        GridLayout {
            id: walletPanels
            objectName: "walletPanels"
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            columns: width >= 740 ? 2 : 1
            columnSpacing: 14
            rowSpacing: 14

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.minimumWidth: 0
                Layout.preferredWidth: 1
                Layout.alignment: Qt.AlignTop
                spacing: 12
                RowLayout {
                id: primaryActions
                objectName: "primaryActions"
                Layout.fillWidth: true
                Layout.minimumHeight: 52
                Layout.preferredHeight: 52
                Layout.maximumHeight: 52
                Layout.fillHeight: false
                spacing: 8

                DashboardAction {
                    objectName: "sendButton"
                    labelName: "sendButtonLabel"
                    iconKind: "send"
                    text: "Send"
                    primaryAction: true
                    enabled: root.accountControlsEnabled && !root.syncIncomplete
                    onClicked: {
                        if (!root.liveAccountId.length)
                            return
                        sendDialog.accountId = root.liveAccountId
                        sendDialog.accountKind = root.liveAccountKind
                        sendDialog.open()
                        if (root.backend)
                            root.backend.refreshPendingWalletTransactions()
                    }
                }

                DashboardAction {
                    objectName: "receiveButton"
                    iconKind: "receive"
                    text: "Receive"
                    enabled: root.liveAccountId.length > 0
                    onClicked: {
                        receiveDialog.accountId = root.liveAccountId
                        receiveDialog.addressKind = root.liveAccountKind
                        receiveDialog.accountKind = root.accountKindLabel()
                        receiveDialog.open()
                    }
                }

                // This list is the Core wallet-list endpoint, which
                // filters on authoritative Wallet origin (not signer labels).
                DashboardAction {
                    objectName: "draftsButton"
                    iconKind: "draft"
                    text: "Drafts"
                    visible: root.walletState === "open"
                    enabled: root.pendingListsAvailable
                    pending: !root.privacyMode && root.savedWalletRequestCount > 0
                    primaryAction: pending
                    Accessible.name: pending ? "Drafts: saved transaction" : "Drafts"
                    onClicked: root.openDraftsEntry(root.liveAccountId, root.liveAccountKind)
                }

                DashboardAction {
                    objectName: "pendingProviderApprovalButton"
                    iconKind: "request"
                    pending: !root.privacyMode && root.allAppApprovalRecords.length > 0 && !root.approvalError.length
                    visible: root.walletState === "open"
                    enabled: root.pendingListsAvailable
                    primaryAction: pending && root.appApprovalRecords.length > 0
                    text: "Requests"
                    Accessible.name: pending ? (root.appApprovalRecords.length ? "Requests: pending app request" : "Requests: another account has a pending request") : "Requests: none pending"
                    onClicked: {
                        if (pending && root.appApprovalRecords.length === 1 && !root.otherAppRequestCount)
                            root.openFirstAppApproval()
                        else
                            emptyRequestsDialog.open()
                    }
                }
            }


            Rectangle {
                id: assetsPanel
                objectName: "assetsPanel"
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                Layout.minimumWidth: 0
                Layout.preferredWidth: 1
                // Sized by its rows: no stretched empty card.
                Layout.preferredHeight: assetsColumn.implicitHeight + 32
                radius: 18
                color: root.dashboardPanel
                border.width: 1
                border.color: root.line

                Column {
                    id: assetsColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 12

                    RowLayout {
                        width: parent.width

                        Text {
                            text: "Assets"
                            color: root.primary
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                        }
                        FieldActionButton {
                            id: addTokenAction
                            objectName: "inspectTokenButton"
                            text: "+ Add token"
                            // Public holdings from the public state; private
                            // holdings from this wallet's synchronized private
                            // state (display only; token writes stay closed).
                            visible: (root.liveAccountKind === "public"
                                    || root.liveAccountKind === "private")
                                && root.accountControlsEnabled
                            enabled: visible
                            onClicked: {
                                tokenDialog.accountId = root.liveAccountId
                                tokenDialog.pendingDefinition = ""
                                tokenDialog.pendingSend = false
                                tokenDialog.open()
                            }
                        }
                        FieldActionButton {
                            id: inboxAction
                            objectName: "privateInboxButton"
                            text: "Inbox"
                            visible: root.liveAccountKind === "private"
                            enabled: root.privateInboxAvailable && !root.backend.privateReceiptBusy
                            Accessible.name: !root.foreignPrivateTransferReleased ? "Private Inbox: unavailable"
                                : root.privateInboxPending ? "Inbox: pending payment" : "Inbox"
                            contentItem: Item {
                                implicitWidth: inboxLabel.implicitWidth + (root.privateInboxPending ? 12 : 0)
                                implicitHeight: inboxLabel.implicitHeight
                                Row {
                                    id: inboxLabel
                                    anchors.centerIn: parent
                                    spacing: 6
                                    opacity: inboxAction.enabled ? 1.0 : 0.5
                                    ActionLineIcon {
                                        objectName: "fieldActionIcon"
                                        kind: "inbox"
                                        ink: inboxAction.enabled ? root.cyan : root.secondary
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    Text {
                                        text: "Inbox"
                                        color: inboxAction.enabled ? root.cyan : root.secondary
                                        font.pixelSize: 13
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }
                                Rectangle {
                                    objectName: "privateInboxPendingDot"
                                    visible: root.privateInboxPending
                                    width: 8; height: 8; radius: 4
                                    color: fieldTheme.notification
                                    border.width: 1
                                    border.color: fieldTheme.textOnAccent
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                }
                            }
                            onClicked: {
                                privateInboxDialog.expectedAccount = root.liveAccountId.toLowerCase()
                                privateInboxDialog.expectedStorage = root.storagePath
                                privateInboxDialog.open()
                            }
                        }
                        Item { Layout.fillWidth: true }
                        DashboardRefreshButton {
                            objectName: "refreshTrackedAssetsButton"
                            syncAction: root.liveAccountKind === "private" && !root.privacyMode
                            actionLabel: syncAction ? "Sync private balance" : "Refresh assets"
                            tooltipLabel: syncAction ? "Synchronize this private account's balance" : "Refresh assets and balance"
                            busyLabel: syncAction ? "Synchronizing private state" : "Refreshing assets"
                            refreshing: !root.privacyMode && (root.privateSyncActive || root.assetsRefreshActive)
                            enabled: root.accountControlsEnabled && !root.backgroundSyncBusy
                                && !refreshing && !root.privacyMode
                            onClicked: root.backend.refreshAssets()
                        }
                    }
                    Rectangle { width: parent.width; height: 1; color: root.line }

                    Text {
                        objectName: "assetsRefreshStatus"
                        width: parent.width
                        visible: !root.privacyMode && (root.assetsRefreshActive || root.assetsRefreshError.length > 0)
                        text: root.assetsRefreshActive ? "Refreshing · last known balances until verified"
                            : root.assetsRefreshError
                        color: root.assetsRefreshActive ? root.secondary : fieldTheme.warning
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        font.pixelSize: 11
                    }
                    RowLayout {
                        width: parent.width
                        visible: root.liveAccountKind === "private" && !root.privacyMode
                            && root.privateSyncText.length > 0
                        spacing: 6
                        Text {
                            Layout.fillWidth: true
                            objectName: "privateSyncFreshness"
                            wrapMode: Text.WordWrap
                            textFormat: Text.PlainText
                            text: root.privateSyncText
                            color: root.privateBalanceCurrent || root.privateSyncActive
                                ? root.secondary : fieldTheme.warning
                            font.pixelSize: 11
                        }
                        UpstreamHelp { objectName: "privateSyncProposalHelp"; topic: "privateSync" }
                    }

                    Rectangle {
                        id: privateScanBar
                        objectName: "privateScanProgressBar"
                        width: parent.width
                        height: 4
                        radius: 2
                        visible: root.privateScanVisible
                        color: fieldTheme.accentSoft
                        clip: true
                        Rectangle {
                            id: privateScanFill
                            objectName: "privateScanProgressFill"
                            height: parent.height
                            radius: 2
                            width: root.privateScanProgress
                                ? parent.width * root.privateScanFraction : parent.width * 0.22
                            x: 0
                            color: root.cyan
                            NumberAnimation on x {
                                running: privateScanBar.visible && !root.privateScanProgress
                                from: -privateScanFill.width
                                to: privateScanBar.width
                                duration: 1200
                                loops: Animation.Infinite
                                onRunningChanged: if (!running) privateScanFill.x = 0
                            }
                        }
                    }

                    Repeater {
                        model: [
                            {
                                name: root.tokenSymbol,
                                amount: root.formatTokenPlain(root.displayedBalanceRaw)
                            }
                        ]

                        RowLayout {
                            required property var modelData
                            width: parent.width
                            height: 48

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                Text {
                                    objectName: "nativeAssetTicker"
                                    Layout.fillWidth: true
                                    text: modelData.name
                                    color: root.primary
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                }
                                Text {
                                    objectName: "nativeAssetName"
                                    Layout.fillWidth: true
                                    text: "Native asset"
                                    color: root.secondary
                                    font.pixelSize: 11
                                }
                            }
                            Text {
                                text: modelData.amount
                                color: root.primary
                                font.pixelSize: 13
                                font.weight: Font.Medium
                            }
                        }
                    }
                    Text {
                        width: parent.width
                        visible: text.length > 0
                        text: root.backend
                            ? root.backend.trackedAssetsError || ""
                            : ""
                        color: root.secondary
                        textFormat: Text.PlainText
                        elide: Text.ElideRight
                        font.pixelSize: 11
                    }

                    Text {
                        objectName: "trackedAssetsLoading"
                        width: parent.width
                        visible: !!root.backend && root.backend.trackedAssetsLoaded === false
                        text: "Loading token holdings…"
                        color: root.secondary
                        font.pixelSize: 11
                    }

                    ListView {
                        objectName: "trackedAssetsList"
                        width: parent.width
                        // At most five tracked tokens before it scrolls.
                        // Rows are 48 high with 4 spacing.
                        height: Math.min(contentHeight, 5 * 68)
                        clip: true
                        spacing: 4
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {
                            policy: ScrollBar.AsNeeded
                        }

                        model: {
                            if (!root.backend ||
                                (root.liveAccountKind !== "public" && root.liveAccountKind !== "private"))
                                return []

                            try {
                                var items = JSON.parse(
                                    root.backend.trackedAssetsJson || "[]")
                                return Array.isArray(items)
                                    ? items.filter(function(item) {
                                        return item.state !== "other_zone" && item.accountId === root.liveAccountId
                                    })
                                    : []
                            } catch (error) {
                                return []
                            }
                        }

                        delegate: Button {
                            id: trackedRow
                            objectName: "trackedAssetRow"
                            required property var modelData
                            width: ListView.view.width
                            readonly property bool associatedReady: !!root.tokenPublicHolding(modelData,"associated") && root.tokenPublicHolding(modelData,"associated").holdingStatus === "initialized"
                            readonly property bool directReady: modelData.holdingStatus === "initialized"
                            readonly property string ticker: modelData.state === "ready"
                                && root.canonicalFungibleDeployment(modelData.zoneId,modelData.programId)
                                && (modelData.programEvidence === "published_mutable_artifact" || modelData.programEvidence === "published_immutable_artifact")
                                && modelData.symbol === root.publishedFungibleSymbol(modelData.definitionId)
                                ? (modelData.symbol || "") : ""
                            height: Math.max(associatedReady && directReady ? 64 : 48, trackedHoldingText.paintedHeight + 12)
                            enabled: root.accountControlsEnabled && !root.privacyMode
                            hoverEnabled: true
                            padding: 0
                            Accessible.name: "Open " + (modelData.name || ticker || "token") + " details"
                            background: Rectangle {
                                radius: 9
                                color: trackedRow.down ? fieldTheme.pressed : trackedRow.hovered ? fieldTheme.hover : "transparent"
                                border.color: trackedRow.activeFocus ? fieldTheme.focus : "transparent"
                            }
                            contentItem: RowLayout {
                                spacing: 8
                                ColumnLayout {
                                    Layout.minimumWidth: 0
                                    Layout.fillWidth: true
                                    spacing: 2
                                    Text {
                                        objectName: "trackedAssetTicker"
                                        Layout.fillWidth: true
                                        text: trackedRow.ticker || modelData.name || "Unknown token"
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        color: root.primary
                                        font.pixelSize: 13
                                        font.weight: Font.Medium
                                    }
                                    Text {
                                        objectName: "trackedAssetFullName"
                                        Layout.fillWidth: true
                                        text: trackedRow.ticker ? (modelData.name || "Token") : "Ticker unavailable"
                                        textFormat: Text.PlainText
                                        elide: Text.ElideRight
                                        color: root.secondary
                                        font.pixelSize: 11
                                    }
                                }
                                Text {
                                    id: trackedHoldingText
                                    objectName: "trackedAssetHoldingStatus"
                                    Layout.minimumWidth: 0
                                    Layout.maximumWidth: Math.max(90, trackedRow.width * 0.6)
                                    horizontalAlignment: Text.AlignRight
                                    text: {
                                        if (root.privacyMode) return "Hidden"
                                        if (modelData.state === "ready") {
                                            var associated=root.tokenPublicHolding(modelData,"associated")
                                            if (associated && associated.holdingStatus === "initialized")
                                                return (modelData.holdingStatus === "initialized" ? "Associated · " : "") + root.tokenHoldingPresentation(modelData,"associated",false, !trackedRow.ticker)
                                                    + (modelData.holdingStatus === "initialized"
                                                        ? "\nDirect · " + root.compactHoldingAmount(modelData, !trackedRow.ticker) : "")
                                            if (modelData.holdingStatus === "initialized")
                                                return root.compactHoldingAmount(modelData, !trackedRow.ticker)
                                            if (modelData.holdingStatus === "not_initialized")
                                                return "Holding not initialized"
                                            return "Holding unavailable"
                                        }
                                        if (modelData.state === "unverified_program")
                                            return "Unverified program"
                                        return modelData.state === "unverified"
                                            ? "Awaiting verification"
                                            : "Balance unavailable"
                                    }
                                    textFormat: Text.PlainText
                                    wrapMode: Text.WrapAnywhere
                                    color: root.primary
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                }
                            }
                            onClicked: root.openTokenAsset(modelData.definitionId, false, false, modelData)
                        }
                    }

                }
            }

            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: false
                Layout.minimumWidth: 0
                Layout.preferredWidth: 1
                Layout.alignment: Qt.AlignTop
                spacing: 12

                RowLayout {
                    objectName: "secondaryActions"
                    Layout.fillWidth: true
                    Layout.minimumHeight: 52
                    Layout.preferredHeight: 52
                    Layout.maximumHeight: 52
                    Layout.fillHeight: false
                    spacing: 8
                    DashboardAction {
                        objectName: "bridgeButton"
                        iconKind: "bridge"
                        text: "Bridge"
                        enabled: false
                        Accessible.name: "Bridge: not available yet"
                    }
                    DashboardAction {
                        objectName: "stakeButton"
                        iconKind: "stake"
                        text: "Stake"
                        enabled: false
                        Accessible.name: "Stake: not available yet"
                    }
                    DashboardAction {
                        objectName: "empowerButton"
                        iconKind: "empower"
                        text: "EmPoWer"
                        enabled: false
                        Accessible.name: "EmPoWer: not available yet"
                    }
                    DashboardAction {
                        objectName: "zonesButton"
                        iconKind: "zones"
                        text: "Zones"
                        enabled: false
                        Accessible.name: "Zones: not available yet"
                    }
                }

            Rectangle {
                id: activityPanel
                objectName: "activityPanel"
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                Layout.minimumWidth: 0
                Layout.preferredWidth: 1
                Layout.preferredHeight: activityColumn.implicitHeight + 32
                radius: 18
                color: root.dashboardPanel
                border.width: 1
                border.color: root.line

                // Scoped rows already explain their own unresolved outcomes.
                // A banner is necessary only when an unresolved entry cannot
                // be attributed to the selected account and is therefore hidden.
                readonly property bool ambiguousUnknownScope: !root.activityAllAccounts && !!root.liveAccountId &&
                    root.activityEntries.some(function(e) {
                        return e.outcome === "indeterminate" && root.activityAccountScope(e) === "ambiguous"
                    })
                property bool scanDetailsOpen: false
                readonly property bool showNetworkScan: root.remoteActivityDiscoveryAvailable && !root.privacyMode
                onShowNetworkScanChanged: if (!showNetworkScan) scanDetailsOpen = false

                ColumnLayout {
                    id: activityColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 10

                    GridLayout {
                        id: activityHeader
                        objectName: "activityHeader"
                        Layout.fillWidth: true
                        Layout.fillHeight: false
                        Layout.minimumHeight: stacked ? 75 : 34
                        Layout.preferredHeight: stacked ? 75 : 34
                        Layout.maximumHeight: stacked ? 75 : 34
                        columnSpacing: 8
                        rowSpacing: 7
                        // Reserve the widest Refresh state to avoid shifting
                        // the selector when a refresh begins.
                        readonly property bool stacked: activityColumn.width <
                            activityTitle.implicitWidth + activityScopeChoices.implicitWidth + 4 + 110 + 24
                        columns: stacked ? 2 : 4

                        Text {
                            id: activityTitle
                            objectName: "activityHeaderTitle"
                            Layout.row: 0
                            Layout.column: 0
                            text: "Activity"
                            color: root.primary
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                        }
                        Rectangle {
                            objectName: "activityScopeToggle"
                            Layout.row: activityHeader.stacked ? 1 : 0
                            Layout.column: activityHeader.stacked ? 0 : 1
                            Layout.columnSpan: activityHeader.stacked ? 2 : 1
                            Layout.alignment: Qt.AlignLeft
                            visible: root.walletState === "open" && !!root.liveAccountId
                            Layout.preferredWidth: activityScopeChoices.implicitWidth + 4
                            Layout.preferredHeight: 34
                            radius: 9
                            color: fieldTheme.inset
                            border.color: root.line
                            Row {
                                id: activityScopeChoices
                                anchors.centerIn: parent
                                spacing: 2
                                ActivityScopeChoice {
                                    objectName: "activityScopeThisAccount"
                                    text: "This account"
                                    selected: !root.activityAllAccounts
                                    enabled: !root.privacyMode
                                    onClicked: root.activityAllAccounts = false
                                }
                                ActivityScopeChoice {
                                    objectName: "activityScopeAllAccounts"
                                    text: "All accounts"
                                    selected: root.activityAllAccounts
                                    enabled: !root.privacyMode
                                    onClicked: root.activityAllAccounts = true
                                }
                            }
                        }
                        Item {
                            visible: !activityHeader.stacked
                            Layout.row: 0
                            Layout.column: 2
                            Layout.fillWidth: true
                        }
                        DashboardRefreshButton {
                            objectName: "activityRefreshButton"
                            Layout.row: 0
                            Layout.column: activityHeader.stacked ? 1 : 3
                            Layout.fillWidth: false
                            Layout.alignment: Qt.AlignRight
                            actionLabel: "Refresh activity"
                            tooltipLabel: "Refresh recorded activity (not a network scan)"
                            busyLabel: "Activity operation in progress"
                            refreshing: (root.remoteActivityBusy || !!root.backend && root.backend.walletActivityLoaded === false) && !root.privacyMode
                            enabled: root.walletState === "open" && !!root.backend
                                && !root.activityRefreshBlocked && !refreshing && !root.privacyMode
                            onClicked: root.refreshActivity()
                        }
                    }
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: root.line }

                    // Only warn here about unresolved rows hidden by the account filter.
                    Rectangle {
                        objectName: "activityUnknownOutcomeBanner"
                        Layout.fillWidth: true
                        visible: activityPanel.ambiguousUnknownScope
                        Layout.preferredHeight: unknownBannerText.implicitHeight + 16
                        radius: 10
                        color: fieldTheme.warningSoft
                        border.width: 1
                        border.color: fieldTheme.warning
                        Text {
                            id: unknownBannerText
                            objectName: "activityUnknownOutcomeText"
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: 10
                            wrapMode: Text.WordWrap
                            textFormat: Text.PlainText
                            color: root.primary
                            font.pixelSize: 12
                            text: "This wallet has an unresolved request whose account scope is unavailable. Review All accounts; do not retry it."
                        }
                    }
                    Text {
                        objectName: "activitySyncIncompleteText"
                        Layout.fillWidth: true
                        visible: root.syncIncomplete
                        wrapMode: Text.WordWrap
                        color: fieldTheme.warning
                        font.pixelSize: 12
                        text: "Sync incomplete: this list and balances may be out of date."
                    }

                    Text {
                        objectName: "activityError"
                        visible: text.length > 0
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: root.backend && root.backend.walletTransactionsError
                            ? root.backend.walletTransactionsError : ""
                        color: fieldTheme.warning
                        font.pixelSize: 11
                    }

                    Rectangle {
                        objectName: "pendingProgramActivity"
                        Layout.fillWidth: true
                        Layout.preferredHeight: pendingProgramColumn.implicitHeight + 18
                        visible: root.pendingDashboardSubmission && !root.privacyMode
                        radius: 10
                        color: Qt.rgba(root.cyan.r, root.cyan.g, root.cyan.b, 0.07)
                        border.width: 1
                        border.color: Qt.rgba(root.cyan.r, root.cyan.g, root.cyan.b, 0.46)
                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 9
                            spacing: 12
                            FieldBusyIndicator {
                                objectName: "pendingProgramSpinner"
                                Layout.preferredWidth: 26
                                Layout.preferredHeight: 26
                                running: parent.parent.visible
                            }
                            ColumnLayout {
                                id: pendingProgramColumn
                                Layout.fillWidth: true
                                spacing: 3
                                Text {
                                    objectName: "pendingProgramTitle"
                                    text: root.pendingNativeSubmission && sendDialog.executionSubmittedExact
                                        || root.pendingClaimSubmission && privateInboxDialog.claimHandoffExact
                                        ? "Verifying Activity update…" : "Pending · preparing / submitting"
                                    color: root.cyan
                                    font.pixelSize: 12
                                    font.weight: Font.DemiBold
                                }
                                Text {
                                    Layout.fillWidth: true
                                    objectName: "pendingProgramDetail"
                                    text: (root.pendingNativeSubmission ? sendDialog.submissionTerms
                                        : root.pendingClaimSubmission ? privateInboxDialog.submissionTerms
                                        : root.programPendingTerms && (!root.activeApproval || root.programPendingRequestId===String(root.activeApproval.requestId))
                                            ? root.programPendingTerms : root.programPendingDescription(root.activeApproval))
                                        + "\n" + (root.pendingNativeSubmission && sendDialog.executionSubmittedExact
                                            ? "Submitted · waiting for Activity."
                                            : root.pendingClaimSubmission && privateInboxDialog.claimHandoffExact
                                            ? (privateInboxDialog.outcome.state === "included"
                                                ? "Claim verified · waiting for Activity."
                                                : "Claim submitted · waiting for Activity.")
                                            : "Awaiting submission confirmation. Keep Field Wallet open.")
                                    wrapMode: Text.WordWrap
                                    color: root.secondary
                                    font.pixelSize: 11
                                }
                            }
                        }
                    }

                    Text {
                        objectName: "recentWalletRequestsTitle"
                        visible: root.unresolvedActivityCount === 0
                        text: "Recent activity"
                        color: root.primary
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }

                    Text {
                        objectName: "activityEmpty"
                        visible: root.visibleActivityEntries.length === 0
                            && !(root.backend && root.backend.walletTransactionsError)
                        text: root.backend && root.backend.walletActivityLoaded === false
                            ? "Loading activity…"
                            : root.activityEntries.length === 0 || root.activityAllAccounts
                                ? "No wallet transactions yet."
                                : "No requests for this account. Select All accounts to see the whole wallet."
                        color: root.secondary
                        font.pixelSize: 11
                    }

                    ListView {
                        id: activityList
                        objectName: "activityList"
                        Layout.fillWidth: true
                        clip: true
                        spacing: 8
                        // Always laid out (zero high when empty), so new rows
                        // never wait for a relayout to get their width.
                        // Grow with entries to the dashboard viewport floor.
                        // On narrow/short screens keep the outer wallet scroll usable.
                        readonly property real availableHeight: Math.max(64,
                            walletFlick.height - openWalletContent.y - walletPanels.y - activityPanel.y
                            - activityColumn.y - y - 16 - 4 - openWalletContent.spacing
                            - (activityRecordedFooter.visible ? activityRecordedFooter.implicitHeight + activityColumn.spacing : 0)
                            - (activityPanel.showNetworkScan ? 200 : 0))
                        Layout.preferredHeight: count > 0 ? Math.min(availableHeight, Math.max(64, contentHeight)) : 0
                        interactive: contentHeight > height
                        model: root.visibleActivityEntries
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {
                            policy: ScrollBar.AsNeeded
                        }

                        delegate: ColumnLayout {
                            required property var modelData
                            required property int index
                            width: Math.max(0, activityList.width - 12)
                            id: activityEntryDelegate
                            readonly property bool unresolved: root.activityUnresolved(modelData)
                            readonly property bool needsAttention: root.activityNeedsAttention(modelData)
                            property bool investigateOpen: false
                            onModelDataChanged: investigateOpen = false
                            onNeedsAttentionChanged: if (!needsAttention) investigateOpen = false
                            onVisibleChanged: if (!visible) investigateOpen = false
                            spacing: 6
                            Rectangle {
                                objectName: "activitySectionDivider"
                                Layout.fillWidth: true
                                Layout.preferredHeight: 1
                                visible: root.unresolvedActivityCount > 0 && index === root.unresolvedActivityCount
                                color: root.line
                            }
                            Text {
                                objectName: "activitySectionTitle"
                                Layout.fillWidth: true
                                visible: root.unresolvedActivityCount > 0 &&
                                    (index === 0 || index === root.unresolvedActivityCount)
                                text: index === 0 ? "Pending activity · " + root.unresolvedActivityCount : "Recent activity"
                                color: index === 0 ? root.cyan : root.primary
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                            Rectangle {
                                objectName: "activityRecordPanel"
                                Layout.fillWidth: true
                                Layout.preferredHeight: activityRowContent.implicitHeight + 12
                                radius: 8
                                color: activityEntryDelegate.needsAttention ? fieldTheme.warningSoft
                                    : activityEntryDelegate.unresolved ? Qt.rgba(root.cyan.r, root.cyan.g, root.cyan.b, 0.07) : "transparent"
                                border.width: activityEntryDelegate.unresolved ? 1 : 0
                                border.color: activityEntryDelegate.needsAttention ? fieldTheme.warning
                                    : Qt.rgba(root.cyan.r, root.cyan.g, root.cyan.b, 0.36)
                            ColumnLayout {
                                id: activityRowContent
                                anchors.fill: parent
                                anchors.margins: 6
                                spacing: 2

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    Text {
                                        objectName: "activityHeadline"
                                        textFormat: Text.PlainText
                                        Layout.fillWidth: true
                                        text: root.activityHeadline(modelData)
                                        color: root.primary
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                        wrapMode: Text.Wrap
                                    }
                                    Text {
                                        objectName: "activityHeadlineAmount"
                                        textFormat: Text.PlainText
                                        visible: text.length > 0
                                        text: root.activityHeadlineAmount(modelData)
                                        color: root.primary
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                        wrapMode: Text.WrapAnywhere
                                        Layout.maximumWidth: Math.max(80, activityList.width * 0.45)
                                        Layout.alignment: Qt.AlignRight
                                        horizontalAlignment: Text.AlignRight
                                    }
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 5
                                    Text {
                                        objectName: "activityStatus"
                                        Layout.fillWidth: true
                                        wrapMode: Text.Wrap
                                        textFormat: Text.PlainText
                                        text: (modelData.kind === "private_receipt" ? root.privateReceiptActivityLabel(modelData)
                                            : root.activityLabel(modelData.outcome, modelData.initialFeeCheckUnverified))
                                            + (modelData.outcome === "pending" && modelData.feeReviewed
                                                ? " · fee reviewed" : "")
                                            + (modelData.feeDiscrepancy
                                                ? " · fee differs from review" : "")
                                        color: root.activityColor(modelData.outcome)
                                        font.pixelSize: 12
                                        font.weight: Font.Medium
                                    }
                                    UpstreamHelp {
                                        objectName: "activityReceiptProposalHelp"
                                        topic: "receipts"
                                        visible: modelData.outcome === "included" && !root.privacyMode
                                    }
                                    FieldActionButton {
                                        id: activityCheckButton
                                        objectName: "activityCheckStatus"
                                        readonly property bool receiptCheck: modelData.kind === "private_receipt" &&
                                            modelData.receiptPollable === true && modelData.outcome === "submitted" &&
                                            root.liveAccountKind === "private" && root.liveAccountId.toLowerCase() === modelData.destinationAccountId &&
                                            /^(0|[1-9][0-9]{0,19})$/.test(modelData.receiptPosition || "") &&
                                            modelData.requestId === "receipt:" + modelData.receiptPosition
                                        visible: (modelData.kind === "private_receipt" ? receiptCheck : modelData.pollable) && root.isTxHash(modelData.txHash)
                                        readonly property bool checking: !!root.backend &&
                                            (receiptCheck ? root.backend.privateReceiptBusy : root.backend.walletPollBusy) &&
                                            root.checkingActivityRequestId === String(modelData.requestId)
                                        Layout.preferredWidth: 105
                                        Layout.preferredHeight: 26
                                        Layout.alignment: Qt.AlignRight
                                        text: checking ? "Checking…" : "Check status"
                                        enabled: !!root.backend && !root.backend.walletPollBusy && !root.backend.privateReceiptBusy
                                            && (!receiptCheck || (!root.backend.privateInboxBusy && !root.backgroundSyncBusy
                                                && !root.privateInboxCatchup && !root.pendingDashboardSubmission))
                                            && root.walletState === "open" && !root.privacyMode
                                        Accessible.name: "Check transaction status"
                                        Accessible.description: checking ? "Checking this transaction" : "Read the sequencer execution receipt"
                                        contentItem: Item {
                                          Row {
                                            spacing: 4
                                            anchors.centerIn: parent
                                            FieldBusyIndicator {
                                                objectName: "activityCheckSpinner"
                                                width: 14; height: 14; padding: 0
                                                anchors.verticalCenter: parent.verticalCenter
                                                running: activityCheckButton.checking
                                                visible: running
                                            }
                                            Text {
                                                text: activityCheckButton.text
                                                color: activityCheckButton.enabled || activityCheckButton.checking ? root.cyan : root.secondary
                                                font.pixelSize: 11
                                                anchors.verticalCenter: parent.verticalCenter
                                            }
                                          }
                                        }
                                        onClicked: {
                                            root.checkingActivityRequestId = String(modelData.requestId)
                                            if (receiptCheck)
                                                root.backend.checkPrivateReceipt(modelData.destinationAccountId,modelData.receiptPosition)
                                            else root.backend.pollWalletTransaction(Number(modelData.requestId))
                                        }
                                    }
                                    FieldActionButton {
                                        objectName: "activityInvestigateButton"
                                        visible: activityEntryDelegate.needsAttention && !root.privacyMode
                                        enabled: visible && root.walletState === "open"
                                        Layout.preferredWidth: 105
                                        Layout.preferredHeight: 26
                                        Layout.alignment: Qt.AlignRight
                                        text: activityEntryDelegate.investigateOpen ? "Hide details" : "Investigate"
                                        onClicked: activityEntryDelegate.investigateOpen = !activityEntryDelegate.investigateOpen
                                    }
                                }
                                Text {
                                    objectName: "activityNeedsAttention"
                                    Layout.fillWidth: true
                                    visible: activityEntryDelegate.needsAttention
                                    text: "Needs attention · unresolved"
                                    color: fieldTheme.warning
                                    font.pixelSize: 10
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.Wrap
                                }
                                Text {
                                    objectName: "activityInvestigationDetails"
                                    Layout.fillWidth: true
                                    visible: activityEntryDelegate.needsAttention && activityEntryDelegate.investigateOpen && !root.privacyMode
                                    text: visible ? root.activityInvestigationText(modelData) : ""
                                    color: root.secondary
                                    font.pixelSize: 11
                                    wrapMode: Text.WordWrap
                                    textFormat: Text.PlainText
                                }
                                Text {
                                    objectName: "activityCounterparty"
                                        textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    text: root.activityCompactParty(modelData)
                                    color: root.secondary
                                    font.pixelSize: 11
                                    wrapMode: Text.Wrap
                                }
                                Text {
                                    objectName: "activityCompactFee"
                                        textFormat: Text.PlainText
                                    Layout.fillWidth: true
                                    visible: modelData.actualFee !== undefined && !root.privacyMode
                                    text: visible ? "Network fee " + root.formatBaseUnits(modelData.actualFee) : ""
                                    color: root.secondary
                                    font.pixelSize: 10
                                    wrapMode: Text.Wrap
                                }
                                Text {
                                    objectName: "activityDetail"
                                    Layout.fillWidth: true
                                    visible: activityGasToggle.checked && !root.privacyMode
                                    wrapMode: Text.Wrap
                                    textFormat: Text.PlainText
                                    text: root.activityDetail(modelData)
                                    color: root.secondary
                                    font.pixelSize: 10
                                }
                                GasDetails {
                                    objectName: "activityGas"
                                    visible: activityGasToggle.visible && activityGasToggle.checked && !root.privacyMode
                                    settled: true
                                    counters: visible && (modelData.outcome === "applied" || modelData.outcome === "reverted")
                                        ? modelData.gasUsed || null : null
                                }
                                Text {
                                    objectName: "activityExactTokenAmount"
                                    Layout.fillWidth: true
                                    readonly property string rawAmount: root.activityRawTokenAmount(modelData)
                                    visible: activityGasToggle.visible && activityGasToggle.checked
                                        && !root.privacyMode && rawAmount.length > 0
                                    text: visible ? "Exact token amount · " + rawAmount + " raw units" : ""
                                    color: root.secondary
                                    font.pixelSize: 10
                                    wrapMode: Text.Wrap
                                }
                                // Reported hash: copy it, or the official
                                // explorer link (verified official zone only).
                                // Inclusion is not proof of applied execution.
                                Flow {
                                    objectName: "activityActionRow"
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: implicitHeight
                                    spacing: 12
                                    visible: !root.privacyMode
                                        && (root.isTxHash(modelData.txHash)
                                            || root.isTxHash(modelData.unverifiedTxHash)
                                            || root.activityAllAccounts
                                            || root.activityAccountScope(modelData) === "involved")
                                    Row {
                                        objectName: "activityHashActions"
                                        spacing: 12
                                        visible: root.isTxHash(modelData.txHash) && !root.privacyMode
                                        Text {
                                            objectName: "activityCopyHash"
                                            text: root.copiedActivityKey === "hash:" + modelData.requestId
                                                ? "Hash copied" : "Copy hash"
                                            color: root.cyan
                                            font.pixelSize: 10
                                            Accessible.role: Accessible.Button
                                            MouseArea {
                                                objectName: "activityCopyHashMouse"
                                                anchors.fill: parent
                                                anchors.margins: -4
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: root.copyActivityValue(
                                                    "hash:" + modelData.requestId, modelData.txHash)
                                            }
                                        }
                                        Text {
                                            objectName: "activityCopyExplorerLink"
                                            visible: root.explorerLink(modelData.txHash).length > 0
                                            text: root.copiedActivityKey === "link:" + modelData.requestId
                                                ? "Link copied" : "Copy explorer link"
                                            color: root.cyan
                                            font.pixelSize: 10
                                            Accessible.role: Accessible.Button
                                            MouseArea {
                                                objectName: "activityCopyExplorerLinkMouse"
                                                anchors.fill: parent
                                                anchors.margins: -4
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: root.copyActivityValue(
                                                    "link:" + modelData.requestId,
                                                    root.explorerLink(modelData.txHash))
                                            }
                                        }
                                    }
                                    ToolButton {
                                        id: activityGasToggle
                                        objectName: "activityGasToggle"
                                        visible: !root.privacyMode
                                            && (root.activityAllAccounts || root.activityAccountScope(modelData) === "involved")
                                        checkable: true
                                        onVisibleChanged: if (!visible) checked = false
                                        padding: 0
                                        text: checked ? "Hide advanced details" : "Advanced details"
                                        contentItem: Text {
                                            text: activityGasToggle.text
                                            color: activityGasToggle.hovered ? root.primary : root.cyan
                                            font.pixelSize: 10
                                        }
                                        background: Rectangle {
                                            color: activityGasToggle.down ? fieldTheme.pressed : "transparent"
                                            border.color: activityGasToggle.activeFocus ? fieldTheme.focus : "transparent"
                                        }
                                    }
                                    Text {
                                        objectName: "activityCopyPossibleHash"
                                        visible: !root.isTxHash(modelData.txHash)
                                            && root.isTxHash(modelData.unverifiedTxHash) && !root.privacyMode
                                        text: root.copiedActivityKey === "possible:" + modelData.requestId
                                            ? "Possible hash copied" : "Copy possible hash (unverified)"
                                        color: root.secondary
                                        font.pixelSize: 10
                                        Accessible.role: Accessible.Button
                                        MouseArea {
                                            objectName: "activityCopyPossibleHashMouse"
                                            anchors.fill: parent
                                            anchors.margins: -4
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: root.copyActivityValue(
                                                "possible:" + modelData.requestId, modelData.unverifiedTxHash)
                                        }
                                    }
                                }
                                TextEdit {
                                    objectName: "activityUnverifiedHash"
                                    Layout.fillWidth: true
                                    visible: !!modelData.unverifiedTxHash
                                    wrapMode: TextEdit.WrapAnywhere
                                    readOnly: true
                                    selectByMouse: true
                                    text: "Unverified hash · " + (modelData.unverifiedTxHash || "")
                                        + " · outcome unknown"
                                    color: root.secondary
                                    font.pixelSize: 10
                                }
                            }


                            }
                        }
                    }

                    RowLayout {
                        id: activityRecordedFooter
                        Layout.fillWidth: true
                        visible: !root.remoteActivityDiscoveryAvailable
                        spacing: 6
                        Text {
                            Layout.fillWidth: true
                            objectName: "activityRecordedOnlyNote"
                            text: "Showing activity recorded by Field. Full on-chain history is not yet available."
                            color: root.secondary
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                            textFormat: Text.PlainText
                        }
                        UpstreamHelp { objectName: "activityHistoryProposalHelp"; topic: "history" }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 1
                        color: root.line
                        visible: activityPanel.showNetworkScan
                    }

                    // Network scan: separate from this wallet's own requests.
                    RowLayout {
                        Layout.fillWidth: true
                        visible: activityPanel.showNetworkScan
                        spacing: 8
                        Text {
                            objectName: "networkScanTitle"
                            text: "Network scan"
                            color: root.primary
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                        Text {
                            objectName: "remoteActivitySummary"
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            color: root.secondary
                            font.pixelSize: 11
                            text: {
                                var view = root.remoteActivity
                                if (!view)
                                    return root.remoteActivityBusy ? "Loading…" : "Unavailable"
                                if (!view.coverage)
                                    return "Not scanned yet"
                                return "Blocks " + view.coverage.firstBlock + "–" + view.coverage.lastBlock
                            }
                        }
                        Text {
                            objectName: "scanDetailsToggle"
                            text: activityPanel.scanDetailsOpen ? "Hide details" : "Details"
                            color: root.cyan
                            font.pixelSize: 11
                            Accessible.role: Accessible.Button
                            Accessible.name: text + " for network scan"
                            MouseArea {
                                objectName: "scanDetailsToggleMouse"
                                anchors.fill: parent
                                anchors.margins: -6
                                cursorShape: Qt.PointingHandCursor
                                onClicked: activityPanel.scanDetailsOpen = !activityPanel.scanDetailsOpen
                            }
                        }
                    }

                    // A rescan requirement or scan error is not routine: shown
                    // without opening details.
                    Text {
                        objectName: "remoteActivityWarning"
                        Layout.fillWidth: true
                        visible: activityPanel.showNetworkScan && text.length > 0
                        wrapMode: Text.WordWrap
                        color: fieldTheme.warning
                        font.pixelSize: 11
                        text: {
                            var parts = []
                            var view = root.remoteActivity
                            if (view && view.coverage && !view.coverage.inventoryMatches)
                                parts.push("Rescan required: saved coverage no longer matches this wallet's accounts.")
                            if (root.backend && root.backend.remoteActivityError)
                                parts.push(root.backend.remoteActivityError)
                            return parts.join(" ")
                        }
                    }

                    ListView {
                        objectName: "remoteActivityList"
                        id: remoteActivityList
                        Layout.fillWidth: true
                        visible: activityPanel.showNetworkScan
                        Layout.preferredHeight: count > 0 ? Math.min(140, Math.max(40, contentHeight)) : 0
                        clip: true
                        spacing: 8
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {
                            policy: ScrollBar.AsNeeded
                        }
                        model: root.remoteActivity
                            ? root.remoteActivity.transactions : []

                        delegate: Text {
                            required property var modelData
                            width: Math.max(0, remoteActivityList.width - 12)
                            wrapMode: Text.Wrap
                            font.pixelSize: 11
                            color: root.primary
                            text: root.remoteActivityDescription(modelData)
                        }
                    }

                    ColumnLayout {
                        objectName: "scanDetails"
                        Layout.fillWidth: true
                        visible: activityPanel.showNetworkScan && activityPanel.scanDetailsOpen
                        spacing: 8

                        Text {
                            objectName: "remoteActivityCoverage"
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: root.secondary
                            font.pixelSize: 11
                            text: {
                                var view = root.remoteActivity
                                if (!view)
                                    return root.remoteActivityBusy ? "Loading network history…"
                                        : "Network history unavailable. This wallet's requests are listed above."
                                if (!view.coverage)
                                    return "No blocks scanned yet."
                                var coverage = view.coverage
                                return "Scanned blocks " + coverage.firstBlock +
                                    "–" + coverage.lastBlock +
                                    " · Partial history · Finality unproven"
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            visible: !!root.remoteActivity &&
                                root.remoteActivity.discoverySdkAvailable

                            FieldTextField {
                                id: remoteStartBlock
                                objectName: "remoteActivityStartBlock"
                                Layout.fillWidth: true
                                placeholderText: "Starting block"
                                text: root.remoteActivity &&
                                      root.remoteActivity.coverage
                                    ? root.remoteActivity.coverage.firstBlock
                                    : "1"
                                readOnly: !!(root.remoteActivity &&
                                             root.remoteActivity.coverage)
                                enabled: !root.remoteActivityBusy
                            }

                            DialogActionButton {
                                objectName: "remoteActivitySyncButton"
                                text: root.remoteActivityBusy
                                    ? "Working…" : "Sync history"
                                enabled: root.walletState === "open" &&
                                    !!root.remoteActivity &&
                                    root.remoteActivityDiscoveryAvailable &&
                                    !root.backgroundSyncBusy && !root.privacyMode && !root.remoteActivityBusy &&
                                    (!root.remoteActivity.coverage ||
                                     root.remoteActivity.coverage.inventoryMatches)
                                onClicked: root.backend.syncRemoteActivity(
                                    remoteStartBlock.text)
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            visible: !!root.remoteActivity &&
                                !!root.remoteActivity.coverage &&
                                root.remoteActivity.discoverySdkAvailable

                            DialogActionButton {
                                objectName: "remoteActivityRescanButton"
                                text: "Rescan history"
                                enabled: root.walletState === "open" &&
                                    !!root.remoteActivity &&
                                    !!root.remoteActivity.coverage &&
                                    root.remoteActivityDiscoveryAvailable && !root.backgroundSyncBusy
                                    && !root.privacyMode && !root.remoteActivityBusy
                                onClicked: root.backend.rescanRemoteActivity(
                                    root.remoteActivity.coverage.firstBlock)
                            }

                            Text {
                                Layout.fillWidth: true
                                wrapMode: Text.WordWrap
                                color: root.secondary
                                font.pixelSize: 10
                                text: "Rebuild saved coverage without deleting existing history."
                            }
                        }

                        Text {
                            objectName: "remoteActivitySyncStatus"
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            visible: text.length > 0
                            color: root.secondary
                            font.pixelSize: 11
                            text: root.backend &&
                                  root.backend.remoteActivitySyncStatus
                                ? root.backend.remoteActivitySyncStatus : ""
                        }
                    }
                }
            }
            }

        }

        // Keeps the dashboard top-aligned when the window is taller than it.
        Item {
            objectName: "dashboardBottomSpacer"
            Layout.fillWidth: true
            Layout.fillHeight: true
        }
    }
        }
    }

    Rectangle {
        objectName: "dashboardEntryOverlay"
        anchors.fill: parent
        z: root.restorePresentation ? 101 : 19
        visible: root.restorePresentation || root.dashboardEntryHolding
        opacity: root.restorePresentation ? 1 : root.dashboardEntryOpacity
        color: root.color
        Image {
            anchors.fill: parent
            source: Qt.resolvedUrl("assets/branding/field-hero.png")
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            smooth: true
            mipmap: true
        }
        Rectangle { objectName: "dashboardEntryLandscapeScrim"; anchors.fill: parent; color: fieldTheme.scrim; opacity: 0.23 }
        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 54
            spacing: 10
            FieldBusyIndicator { anchors.horizontalCenter: parent.horizontalCenter; width: 30; height: 30; running: root.restorePresentation || root.dashboardEntryHolding }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                objectName: "dashboardEntryLabel"
                text: root.restorePresentation ? "Restoring wallet…" : root.privateScanInFlight ? "Synchronizing private account…" : root.dashboardTargetAccount.length ? "Loading account…" : "Loading wallet…"
                color: root.primary
                font.pixelSize: 13
            }
            Text {
                objectName: "dashboardEntryDetail"
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(520, Math.max(0, root.width - 48))
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: root.restorePresentation
                    ? "Scanning the chain from the start. This can take several minutes. Keep Field open."
                    : "Fetching balances and activity."
                color: root.secondary
                font.pixelSize: 11
            }
        }
        MouseArea { anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.AllButtons; preventStealing: true }
    }

    Rectangle {
        visible:
            root.recoveryPhrase.length === 0
            && (root.walletHomeVisible
                || root.walletState !== "open")
            && root.walletState !== "recovery_pending"
            && !root.showKeycardDetails
        enabled: !root.restorePresentation

        anchors.fill: parent
        color: root.color
        z: 20

        Image {
            id: onboardingHero
            onStatusChanged: root.beginStartupReveal()
            opacity: root.startupBackgroundOpacity
            anchors.fill: parent
            source: Qt.resolvedUrl(
                "assets/branding/field-hero.png")
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            smooth: true
            mipmap: true
        }

        // Keep onboarding controls readable while allowing the
        // Field landscape and ring to remain visible.
        Rectangle {
            anchors.fill: parent
            color: fieldTheme.scrim
            opacity: root.startupContentOpacity
        }

        Text {
            id: onboardingFooter
            Layout.fillWidth: true
            Layout.preferredHeight: root.onboardingFooterHeight
            Layout.minimumHeight: root.onboardingFooterHeight
            Layout.topMargin: 6
            verticalAlignment: Text.AlignVCenter
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 24

            text: "LOGOS EXECUTION ZONES"
            color: root.primary
            opacity: 0.42 * root.startupContentOpacity
            font.pixelSize: 10
            font.weight: Font.Medium
            font.letterSpacing: 4.2
            z: 2
        }

        Flickable {
            id: onboardingScroll
            objectName: "onboardingScroll"
            anchors.top: parent.top
            anchors.topMargin: 16
            anchors.bottom: onboardingFooter.top
            anchors.bottomMargin: 12
            anchors.left: parent.left
            anchors.right: parent.right
            clip: true

            contentWidth: width
            contentHeight: Math.max(height,
                                    onboardingContent.implicitHeight + 32)
            boundsBehavior: Flickable.StopAtBounds
            flickableDirection: Flickable.VerticalFlick

            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
            }

            Connections {
                target: root
                function onCreateKindChanged() {
                    onboardingScroll.contentY = 0
                }
                function onImportModeChanged() {
                    onboardingScroll.contentY = 0
                }
                function onExistingWalletOptionsVisibleChanged() {
                    onboardingScroll.contentY = 0
                }
            }

            ColumnLayout {
                id: onboardingContent
                objectName: "onboardingContent"
                opacity: root.startupContentOpacity
                enabled: root.startupComplete
                width: Math.min(root.onboardingWidth,
                                Math.max(0, onboardingScroll.width - 48))
                height: implicitHeight
                anchors.horizontalCenter: parent.horizontalCenter
                y: Math.max(16, (onboardingScroll.height - height) / 2)
                spacing: root.onboardingPageGap

                OnboardingBackButton {
                    objectName: "backToRecommendedSetup"

                    visible: root.chooserMode
                        && !root.walletLifecycleLocked
                        && root.existingWalletOptionsVisible
                        && !root.showCreateAnother
                        && !root.showKeycardConnect
                        && root.importMode.length === 0
                        && root.createKind.length === 0
                    onClicked: {
                        root.resetCreateFlow()
                        root.existingWalletOptionsVisible = false
                    }
                }

                Text {
                    id: fieldWalletTitle
                    Layout.fillWidth: true
                    text: "Field Wallet"
                    color: root.primary
                    font.pixelSize: 32
                    font.weight: Font.DemiBold
                    horizontalAlignment: Text.AlignHCenter
                }

                ColumnLayout {
                    visible: root.onboardingLanding
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 3

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: "PRIVATE BY DESIGN."
                        color: root.primary
                        opacity: 0.72
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        font.letterSpacing: 3.2
                    }

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: "BUILT FOR WHAT'S NEXT."
                        color: root.primary
                        opacity: 0.72
                        font.pixelSize: 12
                        font.weight: Font.Medium
                        font.letterSpacing: 3.2
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text:
                        root.showKeycardConnect
                            ? "Connect Keycard Card"
                            : root.importMode === "seed"
                                ? "Recover from recovery phrase"
                                : root.importMode === "files"
                                    ? "Migrate existing wallet files"
                                    : root.walletState === "loading"
                                        ? "Connecting to Field"
                                        : root.walletState === "error"
                                            ? "Field could not start"
                                            : root.showCreateChoice
                                                ? "Choose your wallet type"
                                                : root.existingWalletOptionsVisible
                                                    && root.createKind.length === 0
                                                    && !root.showCreateAnother
                                                    ? "Use an existing wallet"
                                                    : ""

                    color: root.primary
                    font.pixelSize: 26
                    font.weight: Font.DemiBold
                    horizontalAlignment: Text.AlignHCenter
                }

                Text {
                    Layout.fillWidth: true
                    objectName: "setupSubtitle"
                    visible: root.showCreateChoice
                        || (root.existingWalletOptionsVisible
                            && root.discoveryReady
                            && root.createKind.length === 0
                            && root.importMode.length === 0
                            && !root.showCreateAnother
                            && !root.showKeycardConnect
                            && !root.walletLifecycleLocked)

                    text: root.showCreateChoice
                        ? "Choose where your wallet is kept."
                        : "Open an existing wallet with its password, or recover "
                          + "from a recovery phrase and set a new password."

                    color: fieldTheme.textSecondary
                    font.pixelSize: 14
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                }

                ColumnLayout {
                    objectName: "onboardingRecommendation"
                    visible: root.onboardingLanding
                    Layout.fillWidth: true
                    spacing: root.onboardingSectionGap

                    Text {
                        Layout.fillWidth: true
                        text: !root.discoveryReady
                            ? (root.walletDiscoveryState === "error"
                                ? "Wallet discovery failed"
                                : "Checking for existing wallets…")
                            : root.preferredWalletMissing
                                ? "Your previous wallet is unavailable"
                                : root.recommendedWallet
                                    ? (root.preferredWalletKey.length > 0
                                        ? "Welcome back"
                                        : "Use your existing Logos wallet")
                                    : root.recommendSharedCreation
                                        ? "Set up your wallet"
                                        : "Choose an existing wallet"
                        color: root.primary
                        font.pixelSize: 20
                        font.weight: Font.DemiBold
                        wrapMode: Text.WordWrap
                        horizontalAlignment: Text.AlignHCenter
                    }

                    Text {
                        objectName: "recommendedWalletName"
                        Layout.fillWidth: true
                        visible: root.discoveryReady
                            && !root.preferredWalletMissing
                            && !!root.recommendedWallet

                        text: root.recommendedWallet
                            ? root.recommendedWallet.name : ""

                        textFormat: Text.PlainText
                        color: root.cyan
                        font.pixelSize: 24
                        font.weight: Font.DemiBold
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WrapAnywhere
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }

                    Text {
                        Layout.fillWidth: true
                        text: !root.discoveryReady
                            ? "Wallet setup is unavailable until discovery succeeds."
                            : root.preferredWalletMissing
                                ? "Choose a wallet manually. Field will not create or select a replacement automatically."
                                : root.recommendedWallet
                                    ? "Enter your wallet password to unlock."
                                    : root.recommendSharedCreation
                                        ? "Use the same wallet across compatible Logos applications."
                                        : "Review available wallets and recovery options."
                        color: fieldTheme.textSecondary
                        font.pixelSize: 14
                        wrapMode: Text.WordWrap
                        horizontalAlignment: Text.AlignHCenter
                    }

                    OnboardingButton {
                        visualRole: "primary"
                        objectName: "recommendedWalletAction"

                        Layout.fillWidth: true
                        visible: root.discoveryReady
                        enabled: !root.operationPending
                        text: root.recommendedWallet
                            ? "Unlock wallet"
                            : root.recommendSharedCreation
                                ? "Create a wallet"
                                : "Choose wallet"

                        onClicked: {
                            if (!root.discoveryReady || root.walletLifecycleLocked)
                                return

                            if (root.recommendedWallet)
                                root.requestWalletOpen(root.recommendedWallet)
                            else if (root.recommendSharedCreation)
                                root.createKind = "choose"
                            else
                                root.existingWalletOptionsVisible = true
                        }
                    }

                    OnboardingButton {
                        objectName: "landingSecondaryAction"
                        Layout.fillWidth: true
                        Layout.preferredHeight: root.onboardingControlHeight
                        visible: root.discoveryReady
                        enabled: root.walletMutationAllowed
                            && !root.operationPending

                        text: root.recommendedWallet
                            ? "Other wallets"
                            : root.recommendSharedCreation
                                ? "I already have a wallet"
                                : "Create a wallet"

                        onClicked: {
                            if (!root.walletMutationAllowed
                                    || root.operationPending)
                                return

                            root.advancedCreateOptions = false

                            if (root.recommendedWallet
                                    || root.recommendSharedCreation)
                                root.existingWalletOptionsVisible = true
                            else
                                root.createKind = "choose"
                        }
                    }

                }


                ColumnLayout {
                    objectName: "walletChooser"
                    visible:
                        root.discoveryReady
                        && !root.onboardingLanding
                        && root.chooserMode
                        && root.hasSavedWallets
                        && root.importMode.length === 0
                        && !root.showKeycardConnect
                        && !root.showCreateAnother
                        && root.createKind.length === 0

                    Layout.fillWidth: true
                    spacing: root.onboardingSectionGap

                    Text {
                        visible:
                            root.importMode.length === 0
                        Layout.fillWidth: true
                        text: "Your wallets"
                        color: root.primary
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }
                    ScrollView {
                        id: walletChooserListScroll

                        Layout.fillWidth: true

                        Layout.preferredHeight: Math.min(
                            walletChooserListColumn.implicitHeight,
                            Math.max(
                                180,
                                root.height
                                    - 430
                                    - root.onboardingFooterHeight))

                        Layout.maximumHeight:
                            Math.max(
                                180,
                                root.height
                                    - 430
                                    - root.onboardingFooterHeight)

                        clip: true
                        contentWidth: availableWidth

                        ScrollBar.horizontal.policy:
                            ScrollBar.AlwaysOff

                        ScrollBar.vertical.policy:
                            ScrollBar.AsNeeded

                        ColumnLayout {
                            id: walletChooserListColumn

                            width:
                                walletChooserListScroll.availableWidth

                            spacing:
                                root.onboardingSectionGap

    Text {
                        objectName: "sharedWalletsHeading"
                        visible: root.sharedWallets.length > 0
                        Layout.fillWidth: true
                        text: "Default Field wallet"
                        color: root.primary
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    Text {
                        visible: root.sharedWallets.length > 0
                        Layout.fillWidth: true
                        text: "The default wallet managed by Field in this profile."
                        color: fieldTheme.textSecondary
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                    }
                    Repeater {
                        model: root.importMode.length > 0 ? [] : root.sharedWallets
                        delegate: walletCardDelegate
                    }
                    Text {
                        objectName: "namedWalletsHeading"
                        visible: root.namedWallets.length > 0
                        Layout.fillWidth: true
                        Layout.topMargin: root.sharedWallets.length > 0 ? 6 : 0
                        text: "Field wallets · separate storage"
                        color: root.primary
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    Text {
                        visible: root.namedWallets.length > 0
                        Layout.fillWidth: true
                        text: "Each is kept in its own folder managed by Field. Other apps do not "
                            + "open it unless they are pointed at its files."
                        color: fieldTheme.textSecondary
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                    }
                    Repeater {
                        model: root.importMode.length > 0 ? [] : root.namedWallets
                        delegate: walletCardDelegate
                    }
                    Component {
                        id: walletCardDelegate

                        Rectangle {
                            id: walletCard
                            required property var modelData
                            readonly property bool isCurrent:
                                root.walletState === "open"
                                && root.walletMatches(modelData)

                            readonly property bool requiresRestart:
                                root.walletState === "open"
                                && !isCurrent

                            property bool renaming: false

                            Layout.fillWidth: true
                            Layout.preferredHeight: root.onboardingWalletCardHeight

                            radius: 14
                            color: fieldTheme.muted
                            border.width: 1
                            border.color: fieldTheme.borderStrong

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 14
                                spacing: 12

                                Item {
                                    id: walletInfoArea
                                    objectName: "walletInfo_" + (modelData.walletId || "")

                                    Layout.fillWidth: true
                                    Layout.fillHeight: true

                                    HoverHandler {
                                        id: walletInfoHover
                                    }

                                    ColumnLayout {
                                        anchors.fill: parent
                                        spacing: 4

                                        Item {
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: 22

                                            Text {
                                                id: walletNameText
                                                objectName: "walletName_" + (modelData.walletId || "")

                                                anchors.left: parent.left
                                                anchors.verticalCenter:
                                                    parent.verticalCenter

                                                text:
                                                    (modelData.name === "Default"
                                                        ? "Default"
                                                        : modelData.name)
                                                    + root.walletKindLabel(modelData)
                                                    + (modelData.recoveryPending === true
                                                        ? "  ·  backup not confirmed" : "")
                                                    + root.restoreStateLabel(modelData.restoreState)

                                                visible: !walletCard.renaming
                                                color: root.primary
                                                font.pixelSize: 15
                                                font.weight: Font.DemiBold
                                            }

                                            TextField {
                                                id: renameField

                                                visible: walletCard.renaming

                                                anchors.left: parent.left
                                                anchors.verticalCenter:
                                                    parent.verticalCenter

                                                width: Math.min(
                                                    260,
                                                    parent.width - 8)

                                                height: 26

                                                color: root.primary
                                                font.pixelSize: 14

                                                leftPadding: 8
                                                rightPadding: 8

                                                placeholderText: "Display name"
                                                placeholderTextColor:
                                                    root.secondary

                                                background: Rectangle {
                                                    radius: 7
                                                    color: fieldTheme.inset
                                                    border.width: 1
                                                    border.color:
                                                        renameField.activeFocus
                                                            ? root.cyan
                                                            : fieldTheme.disabled
                                                }

                                                function commitRename() {
                                                    var value =
                                                        text.trim()

                                                    if (!value.length
                                                            || !root.backend)
                                                        return

                                                    root.backend.renameWallet(
                                                        modelData.storagePath,
                                                        value)

                                                    walletCard.renaming = false
                                                }

                                                Keys.onPressed:
                                                    function(event) {
                                                        if (event.key
                                                                === Qt.Key_Return
                                                                || event.key
                                                                === Qt.Key_Enter) {
                                                            commitRename()
                                                            event.accepted = true
                                                            return
                                                        }

                                                        if (event.key
                                                                === Qt.Key_Escape) {
                                                            walletCard.renaming =
                                                                false
                                                            event.accepted = true
                                                        }
                                                    }
                                            }

                                            Rectangle {
                                                id: renameButton

                                                anchors.left: walletNameText.right
                                                anchors.leftMargin: 8
                                                anchors.verticalCenter:
                                                    parent.verticalCenter

                                                width: 80
                                                height: 22
                                                radius: 7

                                                opacity:
                                                    walletInfoHover.hovered
                                                    && !walletCard.renaming
                                                        ? 1
                                                        : 0

                                                enabled:
                                                    walletInfoHover.hovered
                                                    && !walletCard.renaming

                                                color: renameMouse.containsMouse
                                                    ? fieldTheme.borderStrong
                                                    : fieldTheme.hover

                                                border.width: 1
                                                border.color:
                                                    renameMouse.containsMouse
                                                        ? fieldTheme.disabled
                                                        : fieldTheme.borderStrong

                                                Behavior on opacity {
                                                    NumberAnimation {
                                                        duration: 100
                                                    }
                                                }

                                                Text {
                                                    anchors.centerIn: parent
                                                    text: "Edit name  ✎"
                                                    color: fieldTheme.textSecondary
                                                    font.pixelSize: 11
                                                    font.weight: Font.Medium
                                                }

                                                MouseArea {
                                                    id: renameMouse
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    cursorShape:
                                                        Qt.PointingHandCursor

                                                    onClicked: {
                                                        renameField.text =
                                                            modelData.name
                                                            || modelData.walletId
                                                            || ""

                                                        walletCard.renaming = true

                                                        Qt.callLater(
                                                            function() {
                                                                renameField
                                                                    .forceActiveFocus()
                                                                renameField
                                                                    .selectAll()
                                                            })
                                                    }
                                                }
                                            }
                                        }

                                    }

                                }

                                Rectangle {
                                    Layout.preferredWidth: 132
                                    Layout.preferredHeight: 34

                                    radius: 11
                                    color:
                                        walletCard.requiresRestart
                                            ? fieldTheme.warningSoft
                                            : fieldTheme.accentSoft
                                    border.width: 1
                                    border.color:
                                        walletCard.requiresRestart
                                            ? fieldTheme.warningBorder
                                            : fieldTheme.accentBorder

                                    Text {
                                        anchors.centerIn: parent
                                        text:
                                            walletCard.isCurrent
                                                ? "Current"
                                                : walletCard.requiresRestart
                                                    ? "Restart required"
                                                    : "Open"
                                        color: root.primary
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                    }

                                    MouseArea {
                                        cursorShape: Qt.PointingHandCursor
                                        anchors.fill: parent

                                        onClicked:
                                            root.requestWalletOpen(
                                                walletCard.modelData)
                                    }
                                }
                            }
                        }
                    }
                        }
                    }




                }

                // ------------------------------------------------------
                // First launch: the two creation types, explained before
                // any password is asked for.
                // ------------------------------------------------------

                ColumnLayout {
                    objectName: "createChoice"
                    visible: root.showCreateChoice
                    Layout.fillWidth: true
                    spacing: root.onboardingSectionGap

                    OnboardingBackButton {
                        objectName: "createChoiceBack"
                        visible: true
                        onClicked: {
                            root.resetCreateFlow()
                        }
                    }

                    OnboardingButton {
                        id: chooseSharedWalletControl
                        objectName: "chooseSharedWallet"
                        visualRole: "secondary"
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.max(82,
                            contentItem.implicitHeight + 24)
                        text: "Default Field wallet"
                        Accessible.name: text
                        Accessible.description: "Recommended. One default wallet managed by Field in this profile."
                        visible: root.sharedCreationAllowed

                        contentItem: RowLayout {
                            spacing: 14

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 5

                                Text {
                                    Layout.fillWidth: true
                                    text: chooseSharedWalletControl.text
                                    color: root.primary
                                    font.pixelSize: 15
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.WordWrap
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: chooseSharedWalletControl.Accessible.description
                                    color: fieldTheme.textSecondary
                                    font.pixelSize: 13
                                    wrapMode: Text.WordWrap
                                }
                            }

                            Text {
                                text: "›"
                                color: root.cyan
                                font.pixelSize: 26
                            }
                        }

                        onClicked: {
                            root.advancedCreateOptions = false
                            root.creationFromChoice = true
                            root.createKind = "shared"
                        }
                    }

                    OnboardingButton {
                        id: chooseNamedWalletControl
                        objectName: "chooseNamedWallet"
                        visualRole: "secondary"
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.max(82,
                            contentItem.implicitHeight + 24)
                        text: "Separate Field wallet"
                        Accessible.name: text
                        Accessible.description: "Keep multiple named wallets in separate Field-managed folders."

                        contentItem: RowLayout {
                            spacing: 14

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 5

                                Text {
                                    Layout.fillWidth: true
                                    text: chooseNamedWalletControl.text
                                    color: root.primary
                                    font.pixelSize: 15
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.WordWrap
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: chooseNamedWalletControl.Accessible.description
                                    color: fieldTheme.textSecondary
                                    font.pixelSize: 13
                                    wrapMode: Text.WordWrap
                                }
                            }

                            Text {
                                text: "›"
                                color: root.cyan
                                font.pixelSize: 26
                            }
                        }

                        onClicked: {
                            newWalletNameField.text = ""
                            newWalletPasswordField.text = ""
                            newWalletPasswordConfirmField.text = ""
                            newWalletSequencerField.text = ""
                            root.advancedCreateOptions = false
                            root.creationFromChoice = true
                            root.createKind = "named"
                            root.showCreateAnother = true
                        }
                    }

                }

                ColumnLayout {
                    objectName: "sharedCreateForm"
                    visible:
                        root.sharedCreationAllowed
                        && root.chooserMode
                        && root.createKind === "shared"
                        && !root.showKeycardConnect
                        && root.importMode.length === 0

                    Layout.fillWidth: true
                    spacing: root.onboardingSectionGap

                    OnboardingBackButton {
                        objectName: "sharedCreateBack"
                        onClicked: {
                            passwordField.text = ""
                            sharedPasswordConfirmField.text = ""
                            sequencerField.text = ""
                            root.returnFromCreateForm()
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: "Create the default Field wallet"
                        color: root.primary
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }

                    Text {
                        Layout.fillWidth: true
                        text: "Field keeps this wallet in its managed storage. Choose a strong password."
                        color: fieldTheme.textSecondary
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }

                    Text {
                        objectName: "label_sharedWalletPassword"
                        Layout.fillWidth: true
                        visible: passwordField.visible
                        text: "Wallet password"
                        color: fieldTheme.textSecondary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }

                    TextField {
                        id: passwordField
                        objectName: "sharedWalletPassword"
                        Accessible.name: "Wallet password"
                        Layout.fillWidth: true
                        placeholderText: "Wallet password"
                        echoMode: TextInput.Password
                        color: root.primary
                        placeholderTextColor: root.secondary

                        background: Rectangle {
                            radius: 12
                            color: root.panel
                            border.width: 1
                            border.color: root.line
                        }
                    }

                    Text {
                        objectName: "label_sharedWalletPasswordConfirm"
                        Layout.fillWidth: true
                        visible: sharedPasswordConfirmField.visible
                        text: "Confirm password"
                        color: fieldTheme.textSecondary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }

                    TextField {
                        id: sharedPasswordConfirmField
                        objectName: "sharedWalletPasswordConfirm"
                        Accessible.name: "Confirm password"

                        Layout.fillWidth: true
                        placeholderText: "Confirm wallet password"
                        echoMode: TextInput.Password
                        color: root.primary
                        placeholderTextColor: root.secondary

                        background: Rectangle {
                            radius: 11
                            color: root.panel
                            border.width: 1
                            border.color:
                                sharedPasswordConfirmField.text.length > 0
                                && sharedPasswordConfirmField.text !== passwordField.text
                                    ? fieldTheme.errorBorder
                                    : root.line
                        }
                    }

                    Text {
                        objectName: "sharedWalletPasswordConfirmMismatch"
                        visible: sharedPasswordConfirmField.text.length > 0
                            && sharedPasswordConfirmField.text !== passwordField.text
                        Layout.fillWidth: true
                        text: "The passwords do not match."
                        color: fieldTheme.error
                        font.pixelSize: 12
                    }

                    OnboardingButton {
                        objectName: "sharedAdvancedToggle"
                        Layout.fillWidth: true
                        text: root.advancedCreateOptions
                            ? "Advanced options ▾"
                            : "Advanced options ▸"
                        onClicked: {
                            // Collapsing discards a custom sequencer so no
                            // hidden value is used.
                            if (root.advancedCreateOptions)
                                sequencerField.text = ""
                            root.advancedCreateOptions = !root.advancedCreateOptions
                        }
                    }

                    Text {
                        objectName: "label_sharedWalletSequencer"
                        Layout.fillWidth: true
                        visible: sequencerField.visible
                        text: "Sequencer URL (optional)"
                        color: fieldTheme.textSecondary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }

                    TextField {
                        id: sequencerField
                        objectName: "sharedWalletSequencer"
                        Accessible.name: "Sequencer URL (optional)"
                        visible: root.advancedCreateOptions

                        Layout.fillWidth: true
                        placeholderText:
                            "Sequencer URL (blank = Logos testnet)"
                        color: root.primary
                        placeholderTextColor: root.secondary

                        background: Rectangle {
                            radius: 12
                            color: root.panel
                            border.width: 1
                            border.color: root.line
                        }
                    }

                    OnboardingButton {
                        visualRole: "primary"
                        Layout.fillWidth: true
                        Layout.preferredHeight: root.onboardingControlHeight
                        objectName: "createSharedWalletButton"
                        text: "Create wallet"
                        enabled: root.sharedCreationAllowed && root.passwordsMatch(passwordField.text, sharedPasswordConfirmField.text)
                        onClicked: {
                            if (!root.backend)
                                return

                            // Copy, then clear the password before the
                            // translucent overlay draws and while creation runs.
                            const password = passwordField.text
                            const sequencer = sequencerField.text
                            passwordField.text = ""
                            sharedPasswordConfirmField.text = ""

                            root.runOperation(
                                "Creating the default Field wallet…",
                                function() {
                                    if (!root.backend || !root.sharedCreationAllowed) {
                                        root.walletHomeNotice = "Wallet setup is unavailable. Check wallet discovery and try again."
                                        return
                                    }
                                    root.backend.createWallet(
                                        password,
                                        sequencer)
                                },
                                "Generating keys and saving the wallet in LEZ Core. "
                                + "Your recovery phrase is shown next.")
                        }
                    }

                }

                // ------------------------------------------------------
                // Create another named wallet
                // ------------------------------------------------------

                Text {
                    objectName: "walletSwitchExplanation"
                    visible: root.walletLifecycleLocked
                        && root.walletHomeVisible
                    Layout.fillWidth: true
                    text: root.walletHomeNotice.length > 0
                        ? root.walletHomeNotice
                        : root.walletSwitchExplanation
                    color: fieldTheme.warning
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                }

                OnboardingButton {
                    objectName: "returnToActiveWalletButton"
                    Layout.fillWidth: true
                    visible: root.walletLifecycleLocked
                        && root.walletHomeVisible
                    enabled: visible && !root.operationPending
                    text: "Return to wallet"
                    onClicked: {
                        root.walletHomeNotice = ""
                        root.walletHomeVisible = false
                    }
                }

                Text {
                    objectName: "walletHomeNotice"
                    visible:
                        root.chooserMode
                        && !root.walletLifecycleLocked
                        && root.walletHomeNotice.length > 0
                        && !root.showCreateAnother
                        && !root.showKeycardConnect
                        && root.importMode.length === 0

                    Layout.fillWidth: true

                    text: root.walletHomeNotice
                    color: fieldTheme.warning
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                }

                OnboardingButton {
                    visualRole: "secondary"
                    Layout.fillWidth: true
                    Layout.preferredHeight: root.onboardingControlHeight
                    id: namedWalletCreateButton
                    objectName: "homeCreateWalletButton"
                    enabled: root.walletMutationAllowed
                             && !root.onboardingLanding

                    visible:
                        root.chooserMode
                        && !root.walletLifecycleLocked
                        && !root.onboardingLanding
                        && root.discoveryReady
                        && root.hasSavedWallets
                        && !root.showCreateAnother
                        && root.createKind.length === 0
                        && !root.showKeycardConnect
                        && root.importMode.length === 0
                    text: "+ Create wallet"
                    onClicked: {
                        if (root.walletLifecycleLocked) {
                            root.walletHomeNotice = root.walletRestartNotice
                            return
                        }
                        newWalletNameField.text = ""
                        newWalletPasswordField.text = ""
                        newWalletPasswordConfirmField.text = ""
                        newWalletSequencerField.text = ""
                        root.advancedCreateOptions = false
                        // Without a shared LEZ wallet yet, offer both types.
                        if (root.sharedCreationAllowed) {
                            root.createKind = "choose"
                            return
                        }
                        root.createKind = "named"
                        root.showCreateAnother = true
                    }
                }

                ColumnLayout {
                    objectName: "namedCreateForm"
                    visible:
                        root.chooserMode
                        && root.showCreateAnother
                        && !root.showKeycardConnect
                        && root.importMode.length === 0

                    Layout.fillWidth: true
                    spacing: root.onboardingSectionGap

                    OnboardingBackButton {
                        onClicked: {
                            newWalletNameField.text = ""
                            newWalletPasswordField.text = ""
                            newWalletPasswordConfirmField.text = ""
                            newWalletSequencerField.text = ""
                            root.returnFromCreateForm()
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: "Create a separate Field wallet"
                        color: root.primary
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }

                    Text {
                        Layout.fillWidth: true
                        text: "Kept in its own named folder managed by Field. Use letters, digits, "
                            + "- or _ for the name."
                        color: fieldTheme.textSecondary
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }

                    Text {
                        objectName: "label_newWalletName"
                        Layout.fillWidth: true
                        visible: newWalletNameField.visible
                        text: "Wallet name"
                        color: fieldTheme.textSecondary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }

                    TextField {
                        id: newWalletNameField
                        objectName: "newWalletName"
                        Accessible.name: "Wallet name"

                        Layout.fillWidth: true
                        placeholderText: "Wallet name, e.g. switchtest"
                        color: root.primary
                        placeholderTextColor: root.secondary

                        background: Rectangle {
                            radius: 11
                            color: root.panel
                            border.width: 1

                            border.color:
                                newWalletNameField.text.length === 0
                                || root.validWalletName(
                                    newWalletNameField.text.trim())
                                    ? root.line
                                    : fieldTheme.errorBorder
                        }
                    }

                    Text {
                        objectName: "label_newWalletPassword"
                        Layout.fillWidth: true
                        visible: newWalletPasswordField.visible
                        text: "Wallet password"
                        color: fieldTheme.textSecondary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }

                    TextField {
                        id: newWalletPasswordField
                        objectName: "newWalletPassword"
                        Accessible.name: "Wallet password"

                        Layout.fillWidth: true
                        placeholderText: "Wallet password"
                        echoMode: TextInput.Password
                        color: root.primary
                        placeholderTextColor: root.secondary

                        background: Rectangle {
                            radius: 11
                            color: root.panel
                            border.width: 1
                            border.color: root.line
                        }
                    }

                    Text {
                        objectName: "label_newWalletPasswordConfirm"
                        Layout.fillWidth: true
                        visible: newWalletPasswordConfirmField.visible
                        text: "Confirm password"
                        color: fieldTheme.textSecondary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }

                    TextField {
                        id: newWalletPasswordConfirmField
                        objectName: "newWalletPasswordConfirm"
                        Accessible.name: "Confirm password"

                        Layout.fillWidth: true
                        placeholderText: "Confirm wallet password"
                        echoMode: TextInput.Password
                        color: root.primary
                        placeholderTextColor: root.secondary

                        background: Rectangle {
                            radius: 11
                            color: root.panel
                            border.width: 1
                            border.color:
                                newWalletPasswordConfirmField.text.length > 0
                                && newWalletPasswordConfirmField.text !== newWalletPasswordField.text
                                    ? fieldTheme.errorBorder
                                    : root.line
                        }
                    }

                    Text {
                        objectName: "newWalletPasswordConfirmMismatch"
                        visible: newWalletPasswordConfirmField.text.length > 0
                            && newWalletPasswordConfirmField.text !== newWalletPasswordField.text
                        Layout.fillWidth: true
                        text: "The passwords do not match."
                        color: fieldTheme.error
                        font.pixelSize: 12
                    }

                    OnboardingButton {
                        objectName: "namedAdvancedToggle"
                        Layout.fillWidth: true
                        text: root.advancedCreateOptions
                            ? "Advanced options ▾"
                            : "Advanced options ▸"
                        onClicked: {
                            // Collapsing discards a custom sequencer so no
                            // hidden value is used.
                            if (root.advancedCreateOptions)
                                newWalletSequencerField.text = ""
                            root.advancedCreateOptions = !root.advancedCreateOptions
                        }
                    }

                    Text {
                        objectName: "label_newWalletSequencer"
                        Layout.fillWidth: true
                        visible: newWalletSequencerField.visible
                        text: "Sequencer URL (optional)"
                        color: fieldTheme.textSecondary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }

                    TextField {
                        id: newWalletSequencerField
                        objectName: "newWalletSequencer"
                        Accessible.name: "Sequencer URL (optional)"
                        visible: root.advancedCreateOptions

                        Layout.fillWidth: true
                        placeholderText:
                            "Sequencer URL (blank = Logos testnet)"
                        color: root.primary
                        placeholderTextColor: root.secondary

                        background: Rectangle {
                            radius: 11
                            color: root.panel
                            border.width: 1
                            border.color: root.line
                        }
                    }

                    OnboardingButton {
                        visualRole: "primary"
                        Layout.fillWidth: true
                        Layout.preferredHeight: root.onboardingControlHeight
                        id: createNamedWalletButton
                        objectName: "createNamedWalletButton"

                        property bool canCreate:
                            root.backend
                            && root.validWalletName(
                                newWalletNameField.text.trim())
                            && root.passwordsMatch(newWalletPasswordField.text,
                                                   newWalletPasswordConfirmField.text)
                            && !root.backend.walletBusy
                            && !root.backend.walletSwitchBusy

                        text: "Create wallet"
                        enabled: root.walletMutationAllowed && canCreate
                        onClicked: {
                            // Copy, then clear the password before the
                            // translucent overlay draws and while creation runs.
                            const walletName = newWalletNameField.text.trim()
                            const password = newWalletPasswordField.text
                            const sequencer = newWalletSequencerField.text.trim()
                            newWalletPasswordField.text = ""
                            newWalletPasswordConfirmField.text = ""

                            root.runOperation(
                                "Creating separate wallet " + walletName + "…",
                                function() {
                                    if (!root.backend || !root.walletMutationAllowed) {
                                        root.walletHomeNotice = "Wallet setup is unavailable. Check wallet discovery and try again."
                                        return
                                    }
                                    root.backend.createNamedWallet(
                                        walletName,
                                        password,
                                        sequencer)
                                },
                                "Generating keys and saving the wallet in its own folder. "
                                + "Your recovery phrase is shown next.")
                        }
                    }

                }

                // Connected Keycard hardware account.
                // Kept separate from saved software wallets.
                Rectangle {
                    visible: root.walletHomeMode
                        && !root.showKeycardConnect
                        && root.importMode.length === 0
                        && !!root.backend
                        && root.backend.keycardAccountId.length === 64

                    Layout.fillWidth: true
                    Layout.preferredHeight: root.onboardingWalletCardHeight
                    radius: 14
                    color: fieldTheme.notificationSoft
                    border.width: 1
                    border.color: fieldTheme.notification

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 5

                            Text {
                                text: "KEYCARD 4.0"
                                color: fieldTheme.notification
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                            }

                            Text {
                                text: "Hardware account · "
                                    + root.shortAccount(
                                        root.backend
                                            ? root.publicAddress(root.backend.keycardAccountId)
                                            : "")
                                color: fieldTheme.textSecondary
                                font.family: "Monospace"
                                font.pixelSize: 12
                            }
                        }

                        Rectangle {
                            Layout.preferredWidth: 100
                            Layout.preferredHeight: 36
                            radius: 10
                            color: fieldTheme.notification

                            Text {
                                anchors.centerIn: parent
                                text: "Open"
                                color: fieldTheme.text
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    root.showKeycardDetails = true
                                }
                            }
                        }
                    }
                }

                // ------------------------------------------------------
                // Keycard hardware wallet
                // ------------------------------------------------------

                Rectangle {
                    objectName: "keycardConnectButton"
                    visible:
                        root.keycardActionsEnabled
                        && !root.showKeycardConnect
                        && root.importMode.length === 0
                        && !root.showCreateAnother
                        && root.createKind.length === 0
                        && root.walletState !== "loading"
                        && root.walletState !== "error"

                    Layout.fillWidth: true
                    Layout.preferredHeight:
                        root.onboardingControlHeight

                    radius: root.onboardingControlRadius
                    color: fieldTheme.notification
                    border.width: 0

                    Row {
                        anchors.centerIn: parent
                        spacing: 8

                        Text {
                            text: "Connect Keycard Card"
                            color: fieldTheme.text
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }

                        Text {
                            text: "USB reader"
                            color: fieldTheme.text
                            opacity: 0.82
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                    }

                    MouseArea {
                        cursorShape: Qt.PointingHandCursor; anchors.fill: parent

                        onClicked: {
                            keycardPinField.text = ""
                            root.showKeycardConnect = true

                            if (root.backend)
                                root.backend.refreshKeycard()
                        }
                    }
                }

                ColumnLayout {
                    visible: root.showKeycardConnect
                    Layout.fillWidth: true
                    spacing: root.onboardingSectionGap

                    Text {
                        Layout.fillWidth: true
                        text:
                            "Insert your Keycard Card 4.0 into a compatible "
                            + "USB smart-card reader. Keep the card inserted "
                            + "while Field communicates with it."
                        color: fieldTheme.textSecondary
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight:
                            root.onboardingChoiceCardHeight

                        radius: root.onboardingCardRadius
                        color: root.panel
                        border.width: 1
                        border.color:
                            backend && backend.keycardAvailable
                                ? root.cyan
                                : root.line

                        RowLayout {
                            anchors.fill: parent
                            anchors.margins: 14
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4

                                Text {
                                    text: "Keycard Card 4.0"
                                    color: root.primary
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                }

                                Text {
                                    text:
                                        backend && backend.keycardBusy
                                            ? "Checking USB smart-card reader…"
                                            : backend && backend.keycardAvailable
                                                ? "Compatible card detected"
                                                : "No compatible card detected"
                                    color:
                                        backend && backend.keycardAvailable
                                            ? root.cyan
                                            : root.secondary
                                    font.pixelSize: 12
                                }
                            }

                            Text {
                                text:
                                    backend && backend.keycardAvailable
                                        ? "Ready"
                                        : "Refresh"
                                color: root.cyan
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }

                        }

                        MouseArea {
                            anchors.fill: parent
                            enabled:
                                root.backend
                                && !root.backend.keycardBusy
                            cursorShape:
                                enabled
                                    ? Qt.PointingHandCursor
                                    : Qt.ArrowCursor

                            onClicked:
                                root.backend.refreshKeycard()
                        }
                    }

                    TextField {
                        id: keycardPinField

                        Layout.fillWidth: true
                        placeholderText: "Keycard PIN"
                        echoMode: TextInput.Password
                        color: root.primary
                        placeholderTextColor: root.secondary

                        enabled:
                            backend
                            && backend.keycardAvailable
                            && !backend.keycardBusy

                        background: Rectangle {
                            radius: root.onboardingControlRadius
                            color: root.panel
                            border.width: 1
                            border.color:
                                keycardPinField.activeFocus
                                    ? root.cyan
                                    : root.line
                        }

                        Keys.onReturnPressed: {
                            if (!root.backend
                                    || !root.backend.keycardAvailable
                                    || root.backend.keycardBusy
                                    || keycardPinField.text.length === 0) {
                                return
                            }

                            var pin = keycardPinField.text
                            keycardPinField.text = ""
                            root.backend.connectKeycard(pin)
                            pin = ""
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight:
                            root.onboardingControlHeight

                        radius: root.onboardingControlRadius

                        readonly property bool canConnect:
                            backend
                            && backend.keycardAvailable
                            && !backend.keycardBusy
                            && keycardPinField.text.length > 0

                        color:
                            canConnect
                                ? fieldTheme.notification
                                : fieldTheme.inset

                        border.width:
                            canConnect ? 0 : 1

                        border.color: root.line

                        Text {
                            anchors.centerIn: parent

                            text:
                                backend && backend.keycardBusy
                                    ? "Connecting…"
                                    : "Connect Keycard Card"

                            color:
                                parent.canConnect
                                    ? fieldTheme.text
                                    : root.secondary

                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }

                        MouseArea {
                            anchors.fill: parent
                            enabled: parent.canConnect

                            cursorShape:
                                enabled
                                    ? Qt.PointingHandCursor
                                    : Qt.ArrowCursor

                            onClicked: {
                                var pin = keycardPinField.text
                                keycardPinField.text = ""
                                root.backend.connectKeycard(pin)
                                pin = ""
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true

                        visible:
                            backend
                            && backend.keycardAccountId.length > 0

                        // backend is null while the replica attaches or detaches.
                        text:
                            backend
                                ? "Connected hardware account · "
                                  + root.shortAccount(root.publicAddress(backend.keycardAccountId))
                                : ""

                        color: root.cyan
                        font.pixelSize: 12
                        horizontalAlignment: Text.AlignHCenter
                    }

                    Text {
                        Layout.fillWidth: true

                        visible:
                            backend
                            && backend.keycardError.length > 0

                        text:
                            backend
                                ? backend.keycardError
                                : ""

                        color: fieldTheme.warning
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        horizontalAlignment: Text.AlignHCenter
                    }

                    Text {
                        Layout.fillWidth: true

                        text:
                            "The Keycard stays the signing device. "
                            + "Field only derives the public LEE account; "
                            + "no Keycard secret key is imported."

                        color: fieldTheme.textSecondary
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                        horizontalAlignment: Text.AlignHCenter
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight:
                            root.onboardingControlHeight

                        radius: root.onboardingControlRadius
                        color: "transparent"
                        border.width: 1
                        border.color: root.line

                        Text {
                            anchors.centerIn: parent
                            text: "Cancel"
                            color: fieldTheme.textSecondary
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }

                        MouseArea {
                            cursorShape: Qt.PointingHandCursor
                            anchors.fill: parent

                            onClicked: {
                                keycardPinField.text = ""
                                root.showKeycardConnect = false
                            }
                        }
                    }
                }

                // ------------------------------------------------------
                // Existing wallets: opening files and restoring from a
                // recovery phrase are separate actions.
                // ------------------------------------------------------

                ColumnLayout {
                    objectName: "homeImportActions"
                    visible: root.chooserMode
                        && root.existingWalletOptionsVisible
                        && root.walletMutationAllowed
                        && !root.showKeycardConnect
                        && root.importMode.length === 0
                        && !root.showCreateAnother
                        && root.createKind.length === 0
                        && root.walletState !== "loading"
                        && root.walletState !== "error"

                    Layout.fillWidth: true
                    spacing: 10

                    OnboardingButton {
                        visualRole: "secondary"
                        Layout.fillWidth: true
                        Layout.preferredHeight: root.onboardingControlHeight
                        objectName: "homeOpenFilesButton"
                        enabled: root.walletMutationAllowed
                        text: "Migrate existing wallet files"
                        onClicked: {
                            if (root.walletLifecycleLocked) {
                                root.walletHomeNotice = root.walletRestartNotice
                                return
                            }
                            root.advancedCreateOptions = false
                            root.importMode = "files"
                        }
                    }

                    OnboardingButton {
                        visualRole: "secondary"
                        Layout.fillWidth: true
                        Layout.preferredHeight: root.onboardingControlHeight
                        objectName: "homeRestorePhraseButton"
                        enabled: root.walletMutationAllowed
                        text: "Recover from recovery phrase"
                        onClicked: {
                            if (root.walletLifecycleLocked) {
                                root.walletHomeNotice = root.walletRestartNotice
                                return
                            }
                            root.advancedCreateOptions = false
                            root.importMode = "seed"
                        }
                    }
                }

                // ------------------------------------------------------
                // Seed phrase import
                // ------------------------------------------------------

                ColumnLayout {
                    visible: root.importMode === "seed"
                    Layout.fillWidth: true
                    spacing: root.onboardingSectionGap

                    OnboardingBackButton {
                        objectName: "seedImportBack"
                        onClicked: {
                            seedWalletNameField.text = ""
                            seedPhraseField.text = ""
                            seedPasswordField.text = ""
                            seedPasswordConfirmField.text = ""
                            seedSequencerField.text = ""
                            root.importMode = ""
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: "Restoring creates a new separate Field wallet from your recovery "
                            + "phrase and scans the chain for its accounts. To use wallet files "
                            + "that already exist, choose Migrate existing wallet files instead."
                        color: fieldTheme.textSecondary
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        objectName: "label_seedWalletName"
                        Layout.fillWidth: true
                        visible: seedWalletNameField.visible
                        text: "Wallet name"
                        color: fieldTheme.textSecondary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }

                    TextField {
                        id: seedWalletNameField
                        objectName: "seedWalletName"
                        Accessible.name: "Wallet name"
                        Layout.fillWidth: true
                        placeholderText: "Wallet name"
                        color: root.primary
                        placeholderTextColor: root.secondary

                        background: Rectangle {
                            radius: 11
                            color: root.panel
                            border.width: 1
                            border.color: root.line
                        }
                    }

                    Text {
                        objectName: "label_seedPhrase"
                        Layout.fillWidth: true
                        visible: seedPhraseField.visible
                        text: "Recovery phrase"
                        color: fieldTheme.textSecondary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }

                    TextArea {
                        id: seedPhraseField
                        objectName: "seedPhrase"
                        Accessible.name: "Recovery phrase"

                        Layout.fillWidth: true
                        Layout.preferredHeight: 90

                        placeholderText: "Recovery phrase"
                        wrapMode: TextEdit.Wrap
                        color: root.primary
                        placeholderTextColor: root.secondary

                        background: Rectangle {
                            radius: 11
                            color: root.panel
                            border.width: 1
                            border.color: root.line
                        }
                    }

                    Text {
                        objectName: "label_seedPassword"
                        Layout.fillWidth: true
                        visible: seedPasswordField.visible
                        text: "Wallet password"
                        color: fieldTheme.textSecondary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }

                    TextField {
                        id: seedPasswordField
                        objectName: "seedPassword"
                        Accessible.name: "Wallet password"

                        Layout.fillWidth: true
                        placeholderText: "Wallet password"
                        echoMode: TextInput.Password
                        color: root.primary
                        placeholderTextColor: root.secondary

                        background: Rectangle {
                            radius: 11
                            color: root.panel
                            border.width: 1
                            border.color: root.line
                        }
                    }

                    Text {
                        objectName: "label_seedPasswordConfirm"
                        Layout.fillWidth: true
                        visible: seedPasswordConfirmField.visible
                        text: "Confirm password"
                        color: fieldTheme.textSecondary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }

                    TextField {
                        id: seedPasswordConfirmField
                        objectName: "seedPasswordConfirm"
                        Accessible.name: "Confirm password"

                        Layout.fillWidth: true
                        placeholderText: "Confirm wallet password"
                        echoMode: TextInput.Password
                        color: root.primary
                        placeholderTextColor: root.secondary

                        background: Rectangle {
                            radius: 11
                            color: root.panel
                            border.width: 1
                            border.color:
                                seedPasswordConfirmField.text.length > 0
                                && seedPasswordConfirmField.text !== seedPasswordField.text
                                    ? fieldTheme.errorBorder
                                    : root.line
                        }
                    }

                    Text {
                        objectName: "seedPasswordConfirmMismatch"
                        visible: seedPasswordConfirmField.text.length > 0
                            && seedPasswordConfirmField.text !== seedPasswordField.text
                        Layout.fillWidth: true
                        text: "The passwords do not match."
                        color: fieldTheme.error
                        font.pixelSize: 12
                    }

                    OnboardingButton {
                        objectName: "seedAdvancedToggle"
                        Layout.fillWidth: true
                        text: root.advancedCreateOptions
                            ? "Advanced options ▾"
                            : "Advanced options ▸"
                        onClicked: {
                            if (root.advancedCreateOptions)
                                seedSequencerField.text = ""
                            root.advancedCreateOptions = !root.advancedCreateOptions
                        }
                    }

                    Text {
                        objectName: "label_seedSequencer"
                        Layout.fillWidth: true
                        visible: seedSequencerField.visible
                        text: "Sequencer URL (optional)"
                        color: fieldTheme.textSecondary
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }

                    TextField {
                        id: seedSequencerField
                        objectName: "seedSequencer"
                        Accessible.name: "Sequencer URL (optional)"
                        visible: root.advancedCreateOptions
                        Layout.fillWidth: true
                        placeholderText: "Sequencer URL (blank = Logos testnet)"
                        color: root.primary
                        placeholderTextColor: root.secondary

                        background: Rectangle {
                            radius: 11
                            color: root.panel
                            border.width: 1
                            border.color: root.line
                        }
                    }

                    OnboardingButton {
                        visualRole: "primary"
                        Layout.fillWidth: true
                        Layout.preferredHeight: root.onboardingControlHeight
                        id: seedImportButton
                        objectName: "seedImportButton"

                        property bool canImport:
                            seedWalletNameField.text.trim().length > 0
                            && seedPhraseField.text.trim().length > 0
                            && root.passwordsMatch(seedPasswordField.text,
                                                   seedPasswordConfirmField.text)
                            && root.backend
                            && !root.backend.walletBusy
                            && !root.backend.walletSwitchBusy

                        text: "Restore wallet"
                        enabled: root.walletMutationAllowed && canImport
                        onClicked: {
                            // Copy, then clear the secret fields before any
                            // loading surface draws. Restore can take time.
                            const walletName = seedWalletNameField.text
                            const phrase = seedPhraseField.text
                            const password = seedPasswordField.text
                            const sequencer = seedSequencerField.text
                            seedPhraseField.text = ""
                            seedPasswordField.text = ""
                            seedPasswordConfirmField.text = ""

                            root.runOperation(
                                "Restoring wallet: scanning the chain from the start. This can take several minutes. Keep Field open.",
                                function() {
                                    if (!root.backend || !root.walletMutationAllowed) {
                                        root.walletHomeNotice = "Wallet setup is unavailable. Check wallet discovery and try again."
                                        return
                                    }
                                    root.backend.restoreNamedWallet(
                                        walletName, phrase, password, sequencer)
                                },
                                "Restoring " + walletName + " from its recovery phrase.", true)
                        }
                    }

                }

                // ------------------------------------------------------
                // Existing wallet folder
                // ------------------------------------------------------

                ColumnLayout {
                    visible: root.importMode === "files"
                    Layout.fillWidth: true
                    spacing: root.onboardingSectionGap

                    OnboardingBackButton {
                        objectName: "fileImportBack"
                        onClicked: {
                            root.walletFolderUrl = ""
                            root.importMode = ""
                        }
                    }

                    Text {
                        objectName: "walletMigrationGuide"
                        Layout.fillWidth: true
                        text: "Already have an encrypted LEZ wallet? Quit Basecamp and follow Field's offline wallet migration guide (docs/FIELD_WALLET_MIGRATION.md in the repository). The move preserves your encrypted wallet, backs it up and keeps unresolved transaction records. Field does not open another application's vault in place. Restart Basecamp and unlock the moved wallet here."
                        color: fieldTheme.textSecondary
                        font.pixelSize: 13
                        wrapMode: Text.WordWrap
                    }

                }

                Text {
                    Layout.fillWidth: true
                    visible:
                        root.liveError.length > 0
                        && root.liveError
                            !== "switch: wallet_switch_requires_restart"
                    text: root.liveError
                    color: fieldTheme.error
                    font.pixelSize: 13
                    wrapMode: Text.WordWrap
                    horizontalAlignment: Text.AlignHCenter
                }

                Rectangle {
                    visible:
                        root.walletState === "error"

                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 120
                    Layout.preferredHeight: 36
                    radius: 12
                    color: root.panel
                    border.width: 1
                    border.color: root.line

                    Text {
                        anchors.centerIn: parent
                        text: "Retry"
                        color: root.primary
                        font.pixelSize: 14
                    }

                    MouseArea {
                        cursorShape: Qt.PointingHandCursor; anchors.fill: parent
                        onClicked: root.refreshWallet()
                    }
                }
            }
        }
    }


    Popup {
        id: restoreRecoveryDialog
        objectName: "restoreRecoveryDialog"
        modal: true
        focus: true
        anchors.centerIn: parent
        width: Math.min(560, root.width - 40)
        padding: 24
        closePolicy: Popup.CloseOnEscape

        property var wallet: null

        background: Rectangle {
            color: fieldTheme.dialog
            radius: 16
            border.color: root.line
        }

        ColumnLayout {
            width: parent.width
            spacing: 12

            Text {
                Layout.fillWidth: true
                text: "Restore of "
                    + (restoreRecoveryDialog.wallet ? restoreRecoveryDialog.wallet.name : "this wallet")
                    + root.restoreStateLabel(restoreRecoveryDialog.wallet
                        ? restoreRecoveryDialog.wallet.restoreState : "")
                color: root.primary
                font.pixelSize: 19
                font.weight: Font.DemiBold
                wrapMode: Text.WordWrap
            }

            Text {
                objectName: "restoreRecoveryText"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: root.secondary
                font.pixelSize: 13
                text: root.restoreStateExplanation(restoreRecoveryDialog.wallet)
            }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                OnboardingButton {
                    text: "Close"
                    onClicked: restoreRecoveryDialog.close()
                }
            }
        }
    }

    Popup {
        id: pendingBackupDialog
        objectName: "pendingBackupDialog"
        modal: true
        focus: true
        anchors.centerIn: parent
        width: Math.min(520, root.width - 40)
        padding: 24
        closePolicy: Popup.CloseOnEscape

        property var wallet: null

        background: Rectangle {
            color: fieldTheme.dialog
            radius: 16
            border.color: root.line
        }

        ColumnLayout {
            width: parent.width
            spacing: 12

            Text {
                Layout.fillWidth: true
                text: "Backup not confirmed for "
                    + (pendingBackupDialog.wallet ? pendingBackupDialog.wallet.name : "this wallet")
                color: root.primary
                font.pixelSize: 19
                font.weight: Font.DemiBold
                wrapMode: Text.WordWrap
            }

            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: root.secondary
                font.pixelSize: 13
                text: "Field was closed before you confirmed the recovery phrase for this wallet, "
                    + "and it cannot show the phrase again. Continue only if you wrote it down. "
                    + "If you did not, do not keep funds in this wallet: create a new one and back "
                    + "up its phrase."
            }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                OnboardingButton {
                    text: "Cancel"
                    onClicked: pendingBackupDialog.close()
                }
                OnboardingButton {
                    visualRole: "primary"
                    objectName: "pendingBackupConfirmButton"
                    text: "I wrote it down"
                    enabled: !!root.backend && !!pendingBackupDialog.wallet
                    onClicked: {
                        var w = pendingBackupDialog.wallet
                        pendingBackupDialog.close()
                        root.backend.confirmWalletBackup(w.storagePath)
                        if (!root.backend.walletError)
                            root.promptWalletUnlock(w.configPath, w.storagePath, w.name || "wallet")
                    }
                }
            }
        }
    }

    Dialog {
        id: unlockWalletDialog
        objectName: "unlockWalletDialog"
        modal: true
        focus: true
        anchors.centerIn: parent
        width: Math.min(460, root.width - 40)
        padding: 24
        title: ""
        // While an attempt is pending the dialog cannot be dismissed (no
        // Cancel, Escape or outside click): it waits for that attempt's
        // outcome. After a failure, Cancel and retry are available again.
        closePolicy: pending ? Popup.NoAutoClose : Popup.CloseOnEscape

        property string configPath: ""
        property string storagePath: ""
        property string walletName: ""
        // Shown inline after a failed attempt; the dialog stays open.
        property string errorText: ""
        // Id of the attempt this dialog is waiting for, or "".
        property string pendingAttempt: ""
        readonly property bool pending: pendingAttempt.length > 0

        function submit() {
            // One attempt at a time: a second click or Enter is ignored.
            if (pending || !root.backend)
                return
            var password = unlockPassword.text
            unlockPassword.text = ""
            errorText = ""
            root.unlockAttemptCounter++
            pendingAttempt = "unlock-" + root.unlockAttemptCounter + "-" + Date.now()
            root.backend.openWalletAttempt(pendingAttempt, configPath, storagePath, password)
            password = ""
        }

        // Only the outcome carrying this dialog's attempt id counts. Earlier
        // or unrelated wallet errors, and outcomes of abandoned attempts, are
        // never read as this attempt's result.
        function handleOutcome(raw) {
            if (!pending)
                return
            var outcome = null
            try {
                outcome = JSON.parse(raw || "")
            } catch (error) {
                return
            }
            if (!outcome || outcome.attempt !== pendingAttempt)
                return
            pendingAttempt = ""
            if (outcome.ok === true) {
                close()
                root.walletHomeVisible = false
                return
            }
            errorText = root.unlockErrorText(outcome.code)
            unlockPassword.forceActiveFocus()
        }

        Connections {
            target: root.backend
            ignoreUnknownSignals: true
            function onWalletOpenOutcomeChanged() {
                unlockWalletDialog.handleOutcome(root.backend.walletOpenOutcome)
            }
        }

        onOpened: unlockPassword.forceActiveFocus()
        onClosed: {
            unlockPassword.text = ""
            configPath = ""
            storagePath = ""
            walletName = ""
            errorText = ""
            pendingAttempt = ""
        }

        background: Rectangle {
            color: fieldTheme.dialog
            radius: 16
            border.color: root.line
        }

        contentItem: ColumnLayout {
            spacing: 14

            Text {
                Layout.fillWidth: true
                text: "Unlock " + unlockWalletDialog.walletName
                color: root.primary
                font.pixelSize: 19
                font.weight: Font.DemiBold
            }

            Text {
                Layout.fillWidth: true
                text: "Enter the wallet storage password. Leave it empty only for an older unencrypted wallet."
                color: root.secondary
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            Text {
                objectName: "unlockError"
                visible: unlockWalletDialog.errorText.length > 0
                    && !unlockWalletDialog.pending
                Layout.fillWidth: true
                text: unlockWalletDialog.errorText
                color: fieldTheme.error
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            Text {
                objectName: "unlockProgress"
                visible: unlockWalletDialog.pending
                Layout.fillWidth: true
                text: "Unlocking " + unlockWalletDialog.walletName
                    + "… LEZ Core is checking the password."
                color: root.secondary
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            Text {
                objectName: "label_unlockPassword"
                Layout.fillWidth: true
                text: "Wallet password"
                color: fieldTheme.textSecondary
                font.pixelSize: 12
                font.weight: Font.Medium
            }

            FieldTextField {
                id: unlockPassword
                objectName: "unlockPassword"
                Accessible.name: "Wallet password"
                Layout.fillWidth: true
                placeholderText: "Wallet password"
                echoMode: TextInput.Password
                selectByMouse: false
                enabled: !unlockWalletDialog.pending
                onAccepted: unlockWalletDialog.submit()
            }

            OnboardingButton {
                visualRole: "primary"
                id: unlockWalletButton
                objectName: "unlockWalletButton"
                Layout.fillWidth: true
                text: unlockWalletDialog.pending ? "Unlocking…" : "Open wallet"
                enabled: !unlockWalletDialog.pending && !root.operationPending
                onClicked: unlockWalletDialog.submit()
            }

            OnboardingBackButton {
                objectName: "unlockCancelButton"
                enabled: !unlockWalletDialog.pending
                onClicked: {
                    if (!unlockWalletDialog.pending) {
                        unlockWalletDialog.close()
                        root.returnToWalletSetup()
                    }
                }
            }
        }
    }

    Dialog {
        id: cancelPendingDialog
        objectName: "cancelPendingDialog"

        modal: true
        focus: true
        anchors.centerIn: parent
        width: Math.min(480, root.width - 40)
        padding: 24

        title: ""

        property var request: null
        property string accountId: ""
        property bool closeSendAfter: false

        closePolicy: Popup.CloseOnEscape

        onClosed: {
            request = null
            accountId = ""
            closeSendAfter = false
        }

        background: Rectangle {
            color: fieldTheme.dialog
            radius: 16
            border.color: root.line
        }

        contentItem: ColumnLayout {
            spacing: 12

            Text {
                Layout.fillWidth: true
                text: "Cancel pending transaction?"
                color: root.primary
                font.pixelSize: 19
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }

            Text {
                Layout.fillWidth: true
                text: cancelPendingDialog.request
                    ? "Request " + cancelPendingDialog.request.requestId
                    : ""
                color: root.primary
                font.pixelSize: 15
            }

            Text {
                Layout.fillWidth: true
                text: cancelPendingDialog.request
                    ? "Recipient:\n"
                        + root.publicAddress(cancelPendingDialog.request.destinationAccountId)
                        + "\n\nAmount:\n"
                        + (cancelPendingDialog.request.kind === "token_transfer"
                            ? root.activityHeadlineAmount(cancelPendingDialog.request)
                            : root.formatBaseUnits(root.le16ToDecimal(cancelPendingDialog.request.amountLe16Hex)))
                    : ""
                color: root.secondary
                font.pixelSize: 12
                wrapMode: Text.WrapAnywhere
            }

            Text {
                Layout.fillWidth: true
                text: "This permanently cancels the pending request; it is shown as Canceled. "
                    + "It does not sign, submit, or broadcast a transaction."
                color: root.secondary
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            DialogActionButton {
                objectName: "keepPendingCancellation"
                Layout.fillWidth: true
                text: "Keep draft"
                onClicked: cancelPendingDialog.close()
            }

            DialogActionButton {
                Layout.fillWidth: true
                objectName: "confirmPendingCancellation"
                text: "Confirm cancellation"
                visualRole: "dangerSecondary"

                enabled: !!root.backend
                    && !!cancelPendingDialog.request
                    && !root.backend.sendCancelBusy
                    && !root.backend.sendRecoveryBusy
                    && !root.backend.sendBusy
                    && root.walletState === "open"
                    && cancelPendingDialog.accountId.toLowerCase()
                        === root.liveAccountId.toLowerCase()

                onClicked: {
                    if (!root.backend || !cancelPendingDialog.request)
                        return

                    var id = Number(
                        cancelPendingDialog.request.requestId)

                    if (!Number.isSafeInteger(id) || id <= 0)
                        return

                    root.backend.cancelPendingWalletTransaction(id)
                    var closeSend = cancelPendingDialog.closeSendAfter
                    cancelPendingDialog.close()
                    if (closeSend) {
                        sendDialog.returnToDraftsAfterClose = sendDialog.resumedFromDrafts
                        sendDialog.close()
                    }
                }
            }
        }
    }

    Popup {
        id: tokenDialog
        property string pendingDefinition: ""
        property var trackedRecord: null
        property bool pendingSend: false
        property bool pendingReceive: false
        property var pendingRecipientChoice: null
        property bool sendMode: false
        property bool receiveMode: false
        property bool tokenDetailsExpanded: false
        readonly property bool addMode: !sendMode && !receiveMode && !trackedRecord
        readonly property bool addReady: addMode && !!result && result.state === "ready"
        readonly property bool addAddressStage: addMode && !addReady
        readonly property bool reviewable: !!result && result.tokenReviewAvailable === true
        readonly property string transferSymbol: root.verifiedFungibleSymbol(result)
        readonly property string safeDiscoveredName: result ? String(result.name || "").replace(/[\u0000-\u001f\u007f-\u009f\u061c\u200e\u200f\u2028-\u202e\u2066-\u2069]/g,"\ufffd") : ""
        readonly property string transferAmountRaw: root.fungibleInputToRaw(tokenTransferAmount.text,transferSymbol)

        readonly property bool privateSource: !!result && result.accountKind === "private"
        readonly property var directHolding: root.tokenPublicHolding(result,"direct")
        readonly property var associatedHolding: root.tokenPublicHolding(result,"associated")
        readonly property bool hasAssociatedModel: !!directHolding && !!associatedHolding
        readonly property bool associatedAvailable: hasAssociatedModel && !privateSource
            && result.associatedTokenReviewAvailable === true
            && !!root.backend.resolveAssociatedTokenRecipient && !!root.backend.prepareAssociatedTokenCall
        readonly property bool directReady: !!result && result.holdingStatus === "initialized"
        readonly property bool associatedReady: associatedAvailable && associatedHolding.holdingStatus === "initialized"
        readonly property bool associatedPrivateAvailable: associatedReady && result.associatedPrivateTokenReviewAvailable === true
            && !!root.backend.prepareAssociatedPrivateTokenCall
        readonly property bool resolvedPublicRecipient: privateSource && !!result && result.publicTokenRecipientResolutionAvailable === true
            && !!root.backend.resolveAssociatedTokenRecipient
        property string sourceHoldingChoice: ""
        property string destinationHoldingChoice: ""
        readonly property string selectedSource: associatedReady && directReady ? sourceHoldingChoice
            : associatedReady ? "associated" : directReady ? "direct" : ""
        readonly property bool associatedTransfer: (associatedAvailable && selectedSource.length>0 || resolvedPublicRecipient)
            && !privateTokenDestination && !foreignTokenDestination
        readonly property var associatedRecipient: {
            if (!associatedTransfer || !root.backend.associatedTokenRecipientJson) return null
            try {
                var r=JSON.parse(root.backend.associatedTokenRecipientJson)
                if(r.accountId!==result.accountId || r.definitionId!==result.definitionId ||
                    r.programId!==result.programId || r.zoneId!==result.zoneId ||
                    r.destinationInput!==root.accountHexFromBase58(tokenTransferRecipient.text.trim())) return null
                return r
            } catch(e) {return null}
        }
        readonly property var destinationCandidates: !!associatedRecipient && associatedRecipient.state==="ready" && Array.isArray(associatedRecipient.holdings)
            ? associatedRecipient.holdings.filter(function(h) {return h.holdingStatus==="initialized" &&
                /^[0-9a-f]{64}$/.test(h.holdingAccountId||"") &&
                (h.holdingKind==="holding" && h.ownerAccountId==="" && h.holdingAccountId===associatedRecipient.destinationInput ||
                 h.holdingKind==="associated" && h.ownerAccountId===associatedRecipient.destinationInput && h.holdingAccountId!==h.ownerAccountId)}) : []
        readonly property bool destinationChoiceRequired: destinationCandidates.length>1 ||
            (destinationCandidates.length===1 && destinationCandidates[0].holdingKind==="associated" &&
                associatedRecipient.ownerDerivedRequiresConfirmation===true && !ownedPublicTokenDestination)
        readonly property var selectedDestination: destinationCandidates.length===1 && !destinationChoiceRequired
            ? destinationCandidates[0] : destinationCandidates.length>0
            ? destinationCandidates.find(function(h){return h.holdingKind===destinationHoldingChoice}) || null : null
        function resetPublicDestination() {
            destinationHoldingChoice=""
            if(root.backend && root.backend.clearAssociatedTokenRecipient) root.backend.clearAssociatedTokenRecipient()
            if(root.backend) root.backend.clearTokenTransferPreflight()
            recipientCheckTimer.restart()
        }
        Timer {
            id: recipientCheckTimer
            interval: 350
            repeat: false
            onTriggered: if(tokenDialog.opened && tokenDialog.associatedTransfer && !tokenDialog.requestStatus &&
                root.accountHexFromBase58(tokenTransferRecipient.text.trim()))
                root.backend.resolveAssociatedTokenRecipient(tokenTransferRecipient.text.trim(),"auto")
        }
        onAssociatedTransferChanged: resetPublicDestination()

        property string ownedPrivateTokenRecipient: ""
        property string ownedPublicTokenRecipient: ""
        property bool ownedPublicTokenDestination: false
        property bool privateTokenDestination: false
        property bool foreignTokenDestination: false
        readonly property bool ownedPublicRecipientValid: !ownedPublicTokenDestination ||
            (ownedPublicTokenRecipient.length === 64 &&
             root.accounts.some(function(a) { return a.accountKind === "public" && a.accountId === ownedPublicTokenRecipient }) &&
             root.accountHexFromBase58(tokenTransferRecipient.text.trim()) === ownedPublicTokenRecipient)
        function chooseTokenRecipient(privacy, owner, recipient) {
            if (!recipient && ((privacy === "private" && owner === "mine" && privateTokenDestination)
                || (privacy === "private" && owner === "other" && foreignTokenDestination)
                || (privacy === "public" && owner === "mine" && ownedPublicTokenDestination)
                || (privacy === "public" && owner === "other" && !privateTokenDestination && !foreignTokenDestination && !ownedPublicTokenDestination))) return
            privateTokenDestination = privacy === "private" && owner === "mine"
            foreignTokenDestination = privacy === "private" && owner === "other"
            ownedPublicTokenDestination = privacy === "public" && owner === "mine"
            ownedPrivateTokenRecipient = ""
            ownedPublicTokenRecipient = ""
            tokenTransferRecipient.text = ""
            if (recipient && /^[0-9a-f]{64}$/.test(recipient)) {
                if (privateTokenDestination && root.accounts.some(function(a) { return a.accountKind === "private" && a.accountId === recipient && a.accountId !== accountId }))
                    ownedPrivateTokenRecipient = recipient
                if (ownedPublicTokenDestination && root.accounts.some(function(a) { return a.accountKind === "public" && a.accountId === recipient })) {
                    ownedPublicTokenRecipient = recipient
                    tokenTransferRecipient.text = root.base58FromAccountHex(recipient)
                } else if (privacy === "public" && owner === "other" && !root.accounts.some(function(a){return a.accountId === recipient}))
                    tokenTransferRecipient.text = root.base58FromAccountHex(recipient)
            }
            resetPublicDestination()
        }
        property string tokenLinkPayer: ""
        property string privateInitializationMode: "own"
        readonly property bool privateHoldingUninitialized: !sendMode && privateSource && !!result
            && result.state === "ready" && result.programVerified === true
            && result.holdingStatus === "not_initialized"
        readonly property bool privateSetupChoices: !!result && privateHoldingUninitialized && tokenLinkAvailable
            && result.tokenReceiveLinkSetupState === "eligible"
            && reviewable && !matchingPendingInitialization && !result.initializationState
        readonly property bool externalPrivateSetup: privateSetupChoices && privateInitializationMode === "external"
        function choosePrivateInitialization(mode) {
            if (!privateSetupChoices || requestStatus || (mode !== "own" && mode !== "external")) return
            privateInitializationMode = mode
            tokenLinkPayer = ""
        }
        readonly property bool foreignTokenAvailable: selectedSource==="associated" ? associatedPrivateAvailable :
            !!result && result.foreignPrivateTokenReviewAvailable === true &&
            result.zoneId === "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb" &&
            result.programId === "d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9" &&
            !!root.backend.prepareForeignPrivateTokenTransfer
        readonly property bool tokenLinkAvailable: !!result && result.tokenReceiveLinkAvailable === true &&
            result.zoneId === "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb" &&
            result.programId === "d7938095a321baf0b3acfd5837434c0694e32afeb3a948f1725fe3215997d6c9" &&
            !!root.backend.prepareTokenReceiveLink && !!root.backend.loadTokenReceiveLink
        readonly property bool initializedReceiveLink: receiveMode && privateSource && tokenLinkAvailable
            && result.state === "ready" && result.programVerified === true && result.holdingStatus === "initialized"
        readonly property bool receiveLinkPreparing: initializedReceiveLink && result.receiveLinkState === "loading"
        readonly property bool receiveLinkReady: initializedReceiveLink && result.receiveLinkState === "ready"
            && /^field-token-receive:v1:[A-Za-z0-9_-]{1994}[AEIMQUYcgkosw048]$/.test(result.receiveRequest || "")
        property bool receiveLinkCopied: false
        property bool receiveLinkStage: false
        property string receiveHoldingChoice: ""
        readonly property string receiveTokenName: transferSymbol || safeDiscoveredName || "token"
        readonly property bool receiveAssociatedReady: !!associatedHolding && associatedHolding.holdingStatus === "initialized"
        readonly property bool receivePublicBoth: receiveMode && !privateSource && directReady && receiveAssociatedReady
        readonly property string receivePublicChoice: receivePublicBoth ? receiveHoldingChoice
            : receiveAssociatedReady ? "associated" : directReady ? "direct" : ""
        function startReceivePreparation() {
            if (!opened || !initializedReceiveLink || receiveLinkStage || !contextValid ||
                root.backgroundSyncBusy || root.privacyMode) return
            receiveLinkStage = true
            receiveLinkCopied = false
            root.backend.loadTokenReceiveLink()
        }
        onInitializedReceiveLinkChanged: {
            if (initializedReceiveLink) Qt.callLater(startReceivePreparation)
        }
        Connections {
            target: root
            function onBackgroundSyncBusyChanged() {
                if (!root.backgroundSyncBusy) Qt.callLater(tokenDialog.startReceivePreparation)
            }
        }

        onReceiveLinkReadyChanged: if (!receiveLinkReady) receiveLinkCopied = false
        function receiveLinkUnavailableText() {
            switch (result ? result.receiveLinkCode : "") {
            case "token_context_unverified":
            case "private_sync_stale":
                return "Wallet or private sync could not be verified. Close, sync, and try again."
            case "operation_in_progress":
                return "Another wallet operation is in progress. Wait, then retry."
            case "permission_denied":
            case "approval_not_authorized":
                return "This wallet action is not authorized."
            case "token_receive_history_pending":
            case "token_receive_saved_history_pending":
                return "The history check reached its time limit. Retry to resume the verified progress. Nothing was sent."
            case "token_receive_history_unsupported":
                return "No compatible public-fee initialization was found for this holding. You can keep using it; external receiving requires compatible initialization evidence."
            case "token_quote_sync_persistence_unverified":
            case "token_receive_history_storage_unverified":
                return "Recovered evidence could not be saved safely. No receive request was shared."
            case "token_receive_history_unavailable":
                return "The initialization history could not be verified. Try again when the network is available."
            case "token_receive_link_holder_unverified":
                return "The current token holding could not be verified. Sync and inspect again."
            case "token_receive_link_unavailable":
                return "No verified receive request is available for this holding. Existing funds remain available. Retry after syncing."
            default:
                return "The receive request could not be verified. Try again."
            }
        }
        readonly property bool tokenRequestSyntax: /^field-token-receive:v1:[A-Za-z0-9_-]{1994}[AEIMQUYcgkosw048]$/.test(tokenTransferRecipient.text.trim())
        readonly property string requestStatus: result && result.requestState || ""
        function requestRefusalText() {
            switch (result ? result.requestCode : "") {
            case "token_receive_link_requires_fresh_holder":
                return "Receiving from other wallets requires a fresh, unused private account. Nothing was signed or sent."
            case "token_receive_link_holder_unverified":
                return "The private account could not be verified. Sync and inspect again. Nothing was signed or sent."
            case "private_sync_stale":
                return "Private synchronization is not complete. Close, sync, then inspect again. Nothing was signed or sent."
            case "token_quote_sync_persistence_unverified":
                return "Private synchronization could not be saved safely. Close, sync, then inspect again. Nothing was signed or sent."
            case "operation_in_progress":
                return "Another wallet operation is in progress. Wait, then inspect again. Nothing was signed or sent."
            case "token_context_unverified":
                return "The wallet, network or account context could not be verified. Inspect again. Nothing was signed or sent."
            case "software_signer_required":
                return "Choose an owned public software account to pay the fee. Nothing was signed or sent."
            case "token_deployment_unverified":
                return "Token program evidence could not be verified. Inspect again. Nothing was signed or sent."
            case "program_proposal_pending":
                return "This public fee payer already has an unresolved review for this program. Check its Drafts or Activity. Nothing was signed or sent."
            case "request_failed":
                return "The draft could not be saved safely. Check Drafts before trying again. Nothing was signed or sent."
            case "approval_not_authorized":
                return "This wallet action is not authorized. Nothing was signed or sent."
            default:
                return "Request refused. Check the holding and program again."
            }
        }
        // A successful prepare returns the exact durable request ID. Wait for
        // the verified wallet-draft list before handing off, never choose a
        // different pending request based on list order.
        readonly property string queuedRequestId: result && typeof result.queuedRequestId === "string"
            && root.validProviderApprovalId(result.queuedRequestId) ? result.queuedRequestId : ""
        property bool reviewHandoffTimedOut: false
        // A receive-link is paid by the selected public account, not by this
        // private holder. Stop after saving and direct the user explicitly to
        // that payer's Drafts; do not switch or approve on their behalf.
        readonly property bool queuedReceiveLink: requestStatus === "queued" && !sendMode
            && privateSource && privateInitializationMode === "external"
        readonly property string queuedReceiveLinkPayer: !!result && result.queuedFeePayerId === tokenLinkPayer
            && /^[0-9a-f]{64}$/.test(tokenLinkPayer || "")
            && root.accounts.some(function(a){return a.accountKind==="public" && a.accountId===tokenLinkPayer})
            ? tokenLinkPayer : ""
        readonly property var receiveLinkHandoff: queuedReceiveLink && queuedRequestId && queuedReceiveLinkPayer && !!result
            ? {requestId:queuedRequestId,holder:accountId,payer:queuedReceiveLinkPayer,storage:root.storagePath,
               definition:result.definitionId,program:result.programId,zone:result.zoneId} : null
        readonly property bool payerContinueAvailable: !!receiveLinkHandoff && contextValid && !root.backgroundSyncBusy
            && !root.approvalBusy && !root.approvalError && root.approvalTransactions.some(function(r){
                return root.receivePayerDraftMatches(receiveLinkHandoff,r)
            })
        readonly property bool openingQueuedReview: requestStatus === "queued"
            && !!queuedRequestId && !queuedReceiveLink && !reviewHandoffTimedOut
        readonly property bool recipientChecking: !!associatedRecipient && associatedRecipient.state === "checking"
        readonly property bool foreignRecipientChecking: sendMode && foreignTokenDestination && requestStatus === "verifying_recipient"
        readonly property bool foreignRecipientPaused: sendMode && foreignTokenDestination && requestStatus === "verification_pending"
        function prepareForeignRecipient() {
            if (!contextValid || root.privacyMode || !tokenRequestSyntax || !transferAmountRaw.length) return
            if (selectedSource==="associated")
                root.backend.prepareAssociatedPrivateTokenCall(tokenTransferRecipient.text.trim(),transferAmountRaw,"public_associated_to_foreign_private_token_v1")
            else root.backend.prepareForeignPrivateTokenTransfer(tokenTransferRecipient.text.trim(),transferAmountRaw)
        }

        readonly property bool compactLoading: tokenLoading || recipientChecking || foreignRecipientChecking || receiveLinkPreparing || openingQueuedReview || requestStatus === "saving"
        readonly property bool tokenLoading: ((sendMode || receiveMode) && !result || !!result && result.state === "checking")
            && !root.backgroundSyncBusy
        function maybeOpenQueuedReview() {
            if (!opened || !openingQueuedReview || !contextValid ||
                    !root.pendingListsAvailable || root.approvalError.length ||
                    !root.walletProgramDrafts.some(function(r) { return r.requestId === queuedRequestId }))
                return
            var id = queuedRequestId
            var account = accountId
            var kind = root.liveAccountKind
            var storage = root.storagePath
            close()
            Qt.callLater(function() {
                if (root.liveAccountId === account && root.liveAccountKind === kind &&
                        root.storagePath === storage && root.pendingListsAvailable &&
                        !root.approvalError.length)
                    root.openWalletProgramDraft(id)
            })
        }
        onOpeningQueuedReviewChanged: if (openingQueuedReview) Qt.callLater(maybeOpenQueuedReview)
        Connections {
            target: root
            function onWalletProgramDraftsChanged() { Qt.callLater(tokenDialog.maybeOpenQueuedReview) }
            function onPendingListsAvailableChanged() { Qt.callLater(tokenDialog.maybeOpenQueuedReview) }
            function onApprovalErrorChanged() { Qt.callLater(tokenDialog.maybeOpenQueuedReview) }
        }
        Timer {
            interval: 10000
            running: tokenDialog.opened && tokenDialog.openingQueuedReview
            repeat: false
            onTriggered: tokenDialog.reviewHandoffTimedOut = true
        }
        objectName: "tokenDiscoveryDialog"
        modal: true
        focus: true
        anchors.centerIn: parent
        width: Math.min(compactLoading ? 320 : addMode ? 460 : 520, root.width - 40)
        height: Math.min(
            compactLoading ? (receiveLinkStage || foreignRecipientChecking ? 208 : 170) : tokenHeader.implicitHeight
                + (queuedReceiveLink ? savedReceiveLinkNotice.implicitHeight
                    : foreignRecipientPaused ? foreignRecipientPausedNotice.implicitHeight
                    : receiveLinkStage ? receiveRequestStage.implicitHeight
                    : addAddressStage ? tokenAddressLabel.implicitHeight + tokenDefinitionInput.implicitHeight + 9
                        + (tokenDiscoveryError.visible ? tokenDiscoveryError.implicitHeight + 9 : 0)
                        + (root.backgroundSyncBusy ? tokenSyncNotice.implicitHeight + 16 : 0) : tokenForm.implicitHeight)
                + tokenFooter.implicitHeight + 32 + topPadding + bottomPadding,
            Math.max(0, root.height - 40))
        padding: compactLoading ? 16 : 24
        closePolicy: compactLoading || (root.backend && root.backend.sendExecuteBusy)
            ? Popup.NoAutoClose : Popup.CloseOnEscape

        background: Rectangle {
            color: fieldTheme.dialog
            radius: 16
            border.color: root.line
        }

        property string accountId: ""
        property string executionAttempt: ""
        property string transferExecutionAttempt: ""

        readonly property string transferTipBaseUnits:
            root.tipTextToBaseUnits(tokenTransferTip.text)

        readonly property var transferFeeReview: {
            if (!transferPreflight || !root.backend)
                return null
            try {
                var prepared = JSON.parse(root.backend.sendPreparedJson || "{}")
                var review = JSON.parse(root.backend.sendFeeReviewJson || "{}")
                return prepared.kind === "token_transfer"
                    && prepared.requestId === transferPreflight.requestId
                    && review.requestId === prepared.requestId
                    && review.kind === "public" ? review : null
            } catch (error) {
                return null
            }
        }

        readonly property bool transferTipChangedSinceReview:
            transferFeeReview !== null &&
            transferFeeReview.tip !== transferTipBaseUnits

        readonly property var transferExecutionOutcome: {
            if (!transferExecutionAttempt || !transferPreflight || !root.backend)
                return null
            try {
                var outcome = JSON.parse(root.backend.sendExecuteOutcome || "{}")
                return outcome.attempt === transferExecutionAttempt
                    && outcome.requestId === transferPreflight.requestId
                    ? outcome : null
            } catch (error) {
                return null
            }
        }

        readonly property var matchingPendingTransfer: {
            if (!transferPreflight)
                return null
            var matches = pendingTokenTransfers.filter(function(request) {
                return request.accountId === transferPreflight.accountId
                    && request.destinationAccountId ===
                        transferPreflight.destinationAccountId
                    && request.tokenDefinitionId === transferPreflight.definitionId
                    && request.tokenProgramId === transferPreflight.programId
                    && request.amountLe16Hex === transferPreflight.amountLe16Hex
            })
            return matches.length === 1 ? matches[0] : null
        }

        readonly property var pendingTokenTransfers: {
            if (!root.backend)
                return []
            try {
                var requests = JSON.parse(
                    root.backend.tokenPendingTransactionsJson || "[]")
                return Array.isArray(requests)
                    ? requests.filter(function(request) {
                        return request.kind === "token_transfer"
                            && request.accountId === accountId.toLowerCase()
                            && request.status === "pending"
                            && result !== null
                            && request.tokenDefinitionId === result.definitionId
                            && request.tokenProgramId === result.programId
                    }) : []
            } catch (error) {
                return []
            }
        }

        // The tip the user chose for the fee review, in base units ("0"
        // when empty, "" when invalid).
        readonly property string tipBaseUnits: root.tipTextToBaseUnits(tokenTip.text)

        // The validated fee review of this dialog's prepared holding
        // initialization, or null.
        readonly property var feeReview: {
            if (!result || !root.backend)
                return null
            try {
                var prepared = JSON.parse(root.backend.sendPreparedJson || "{}")
                var review = JSON.parse(root.backend.sendFeeReviewJson || "{}")
                if (prepared.kind !== "token_initialize_holding"
                    || prepared.requestId !== result.requestId
                    || review.requestId !== prepared.requestId
                    || review.kind !== "public")
                    return null
                return review
            } catch (error) {
                return null
            }
        }

        // A tip that differs from the reviewed one (or is invalid) needs a
        // new review before confirmation; the review stays available.
        readonly property bool tipChangedSinceReview:
            feeReview !== null && feeReview.tip !== tipBaseUnits

        property bool cancellationRequested: false

        readonly property var matchingPendingInitialization: {
            if (!result)
                return null

            var matches = pendingInitializations.filter(function(request) {
                return request.accountId === result.accountId
                    && request.tokenDefinitionId === result.definitionId
                    && request.tokenProgramId === result.programId
            })

            return matches.length === 1 ? matches[0] : null
        }


        readonly property var pendingInitializations: {
            if (!root.backend)
                return []

            try {
                var requests = JSON.parse(
                    root.backend.tokenPendingTransactionsJson || "[]")

                return Array.isArray(requests)
                    ? requests.filter(function(request) {
                        return request.kind === "token_initialize_holding"
                            && request.accountId === accountId.toLowerCase()
                            && request.status === "pending"
                    })
                    : []
            } catch (error) {
                return []
            }
        }

        property int executionSequence: 0

        readonly property var executionOutcome: {
            if (!executionAttempt || !result || !root.backend)
                return null

            try {
                var outcome = JSON.parse(
                    root.backend.sendExecuteOutcome || "{}")

                if (outcome.attempt !== executionAttempt
                    || outcome.requestId !== result.requestId)
                    return null

                return outcome
            } catch (error) {
                return null
            }
        }

        readonly property bool contextValid:
            root.accountControlsEnabled
            && (root.liveAccountKind === "public" || root.liveAccountKind === "private")
            && root.liveAccountId === accountId

        onContextValidChanged: {
            if (!contextValid && visible)
                close()
        }

        readonly property bool canCheckTokenTransfer:
            sendMode && contextValid
            && result !== null
            && result.state === "ready"
            && result.programVerified === true
            && (directReady || associatedReady) && (!privateSource || reviewable)
            && !result.initializationState
            && !executionAttempt

        readonly property var transferPreflight: {
            if (!root.backend || !root.backend.tokenTransferPreflightJson)
                return null
            try {
                return JSON.parse(root.backend.tokenTransferPreflightJson)
            } catch (error) {
                return null
            }
        }

        onCanCheckTokenTransferChanged: {
            if (!canCheckTokenTransfer) {
                if (opened && root.backend)
                    root.backend.clearTokenTransferPreflight()
            }
        }

        readonly property var result: {
            if (!root.backend || !root.backend.tokenDiscoveryJson)
                return null
            try {
                var value = JSON.parse(root.backend.tokenDiscoveryJson)
                if (value.state === "ready"
                    && value.accountId !== accountId.toLowerCase())
                    return null
                return value
            } catch (error) {
                return null
            }
        }

        onOpened: {
            tokenTip.text = ""
            root.refreshExecutionAvailability()
            executionAttempt = ""
            transferExecutionAttempt = ""
            cancellationRequested = false
            root.backend.clearTokenDiscovery()
            root.backend.refreshPendingWalletTransactions()
            sendMode = pendingSend
            receiveMode = pendingReceive
            pendingSend = false
            pendingReceive = false
            tokenDetailsExpanded = false
            receiveLinkCopied = false
            receiveHoldingChoice = ""
            reviewHandoffTimedOut = false
            sourceHoldingChoice = ""
            resetPublicDestination()
            tokenScroll.contentY = 0
            privateTokenDestination = false
            foreignTokenDestination = false
            ownedPublicTokenDestination = false
            ownedPublicTokenRecipient = ""
            tokenLinkPayer = ""
            privateInitializationMode = receiveMode ? "external" : "own"
            ownedPrivateTokenRecipient = ""
            tokenTransferRecipient.text = ""
            tokenTransferAmount.text = ""
            tokenTransferTip.text = ""
            tokenDefinitionInput.text = ""
            var recipientChoice = pendingRecipientChoice
            pendingRecipientChoice = null
            if (sendMode && recipientChoice)
                chooseTokenRecipient(recipientChoice.privacy, recipientChoice.owner, recipientChoice.recipient)
            if (pendingDefinition) {
                var knownDefinition = pendingDefinition
                tokenDefinitionInput.text = root.base58FromAccountHex(knownDefinition) || knownDefinition
                pendingDefinition = ""
                root.backend.discoverToken(accountId, knownDefinition)
            } else tokenDefinitionInput.forceActiveFocus()
        }

        onClosed: {
            receiveLinkStage = false
            if (root.backend)
                root.backend.clearTokenDiscovery()
            tokenDefinitionInput.text = ""
            trackedRecord = null
            sendMode = false
            receiveMode = false
            tokenDetailsExpanded = false
        }

        contentItem: Item {
          // A layout directly as a Popup's contentItem crashes Qt 6.4 on
          // resize; the wrapper item keeps it a plain child.
          implicitWidth: sendDialogColumn.implicitWidth
          implicitHeight: sendDialogColumn.implicitHeight
        ColumnLayout {
          id: sendDialogColumn
          anchors.fill: parent
          spacing: tokenDialog.compactLoading ? 8 : 16

          DialogHeader {
              Layout.fillWidth: true
            id: tokenHeader
            objectName: "tokenHeader"
            centered: tokenDialog.compactLoading
            title: tokenDialog.receiveLinkPreparing ? "Checking token program history…" : tokenDialog.queuedReceiveLink ? "Draft saved" : tokenDialog.tokenLoading && tokenDialog.receiveMode ? "Checking token holding…" : tokenDialog.tokenLoading && tokenDialog.addMode ? "Inspecting token…" : tokenDialog.receiveMode && tokenDialog.result && tokenDialog.result.state === "ready" ? "Receive " + tokenDialog.receiveTokenName : tokenDialog.recipientChecking || tokenDialog.foreignRecipientChecking || tokenDialog.foreignRecipientPaused ? "Checking recipient…" : tokenDialog.requestStatus === "saving" ? "Saving request…" : tokenDialog.openingQueuedReview ? "Opening review…" : tokenDialog.sendMode ? "Send token" : tokenDialog.receiveMode ? "Receive token" : tokenDialog.trackedRecord ? "Token details" : "Add token"
            subtitle: tokenDialog.queuedReceiveLink ? "Nothing signed or sent." : tokenDialog.compactLoading || tokenDialog.receiveLinkStage || tokenDialog.foreignRecipientPaused ? "" : tokenDialog.sendMode ? "Choose the recipient and amount." : tokenDialog.receiveMode ? "" : tokenDialog.trackedRecord ? "Inspect this token and its holdings." : tokenDialog.addReady ? "" : "Enter its token definition address."
          }

          Text {
              id: tokenSyncNotice
              objectName: "tokenSyncNotice"
              Layout.fillWidth: true
              visible: root.backgroundSyncBusy && !tokenDialog.compactLoading && !tokenDialog.queuedReceiveLink && !tokenDialog.receiveLinkStage && !tokenDialog.foreignRecipientPaused
              text: "Waiting for private state sync. Review is available when it finishes. Nothing is being sent."
              color: root.secondary
              wrapMode: Text.Wrap
          }
          Item {
              Layout.fillHeight: true
              Layout.fillWidth: true
              visible: tokenDialog.compactLoading
              FieldBusyIndicator {
                  objectName: "tokenLoadingProgress"
                  anchors.centerIn: parent
                  width: 40
                  height: 40
                  running: tokenDialog.compactLoading
              }
          }
          Text {
              Layout.fillWidth: true
              visible: tokenDialog.compactLoading
              horizontalAlignment: Text.AlignHCenter
              text: tokenDialog.foreignRecipientChecking || tokenDialog.recipientChecking
                    ? "Checking whether the recipient can receive this token."
                    : tokenDialog.receiveLinkPreparing ? "Verifying the token holding and its history."
                    : tokenDialog.openingQueuedReview ? "Opening your saved draft."
                    : tokenDialog.requestStatus === "saving" ? "Saving this unsigned draft."
                    : "Checking token details. Nothing signed or sent."
              color: root.secondary
              font.pixelSize: 11
          }
          Text {
              id: savedReceiveLinkNotice
              objectName: "savedReceiveLinkNotice"
              Layout.fillWidth: true
              visible: tokenDialog.queuedReceiveLink
              textFormat: Text.PlainText
              wrapMode: Text.WordWrap
              color: root.primary
              text: tokenDialog.queuedReceiveLinkPayer
                  ? "Saved in Drafts for " + root.transactionAccountLabel(tokenDialog.queuedReceiveLinkPayer,"public")
                      + ".\nContinue in the public fee payer to review request #" + tokenDialog.queuedRequestId + ". Or close, switch to that account and open Drafts."
                  : "Saved in the selected public fee payer’s Drafts. Close, switch to that account, and review request #" + tokenDialog.queuedRequestId + "."
          }
          Flickable {
            id: tokenScroll
            visible: !tokenDialog.compactLoading && !tokenDialog.queuedReceiveLink && !tokenDialog.receiveLinkStage && !tokenDialog.foreignRecipientPaused
            enabled: !root.backgroundSyncBusy
            objectName: "tokenDialogScroll"
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentWidth: width
            contentHeight: tokenForm.implicitHeight
            flickableDirection: Flickable.VerticalFlick
            boundsBehavior: Flickable.StopAtBounds

            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
            }

            ColumnLayout {
                id: tokenForm
                width: Math.max(0, tokenScroll.width
                    - (tokenScroll.contentHeight > tokenScroll.height
                        ? 12 : 0))
                height: implicitHeight
                spacing: 9

                Text {
                    id: tokenAddressLabel
                    Layout.fillWidth: true
                    visible: !tokenDialog.sendMode && !tokenDialog.receiveMode && !tokenDialog.addReady
                    text: "Token address"
                    color: root.secondary
                    font.pixelSize: 13
                }

                TextField {
                    id: tokenDefinitionInput
                    objectName: "tokenDefinitionInput"
                    Layout.fillWidth: true
                    visible: !tokenDialog.sendMode && !tokenDialog.receiveMode && !tokenDialog.addReady
                    placeholderText: "Base58 or 64-character hex address"
                    maximumLength: 128
                    readOnly: !!tokenDialog.executionAttempt
                        || (tokenDialog.result !== null
                            && !!tokenDialog.result.initializationState)
                    selectByMouse: true
                    color: root.primary
                    placeholderTextColor: root.secondary
                    selectionColor: fieldTheme.selection
                    selectedTextColor: root.primary

                    background: Rectangle {
                        color: fieldTheme.inset
                        radius: 8
                        border.color: tokenDefinitionInput.activeFocus
                            ? root.cyan : root.line
                    }

                    onTextChanged: {
                        if (tokenDialog.opened && root.backend) {
                            tokenDialog.privateInitializationMode = tokenDialog.receiveMode ? "external" : "own"
                            tokenDialog.tokenLinkPayer = ""
                            root.backend.clearTokenDiscovery()
                        }
                    }
                }


                Text {
                    Layout.fillWidth: true
                    visible: text.length > 0
                    color: root.primary
                    textFormat: Text.PlainText
                    wrapMode: Text.WrapAnywhere
                    text: tokenDialog.requestStatus === "queued" && !tokenDialog.openingQueuedReview ? "Saved. Close this dialog, then open Drafts to review the network fee before signing."
                        : tokenDialog.requestStatus === "saving" ? "Saving request…"
                        : tokenDialog.requestStatus === "unknown" ? "Save status unknown. Check Requests before trying again."
                        : tokenDialog.requestStatus === "verification_pending" ? "Recipient verification is still in progress. Nothing has been signed or sent."
                        : tokenDialog.requestStatus === "refused" ? tokenDialog.requestRefusalText()
                        : !tokenDialog.requestStatus && tokenDialog.result && tokenDialog.result.requestCode === "operation_in_progress"
                            ? "The wallet was busy. Nothing was sent. When synchronization finishes, review again." : ""
                }

                DialogActionButton {
                    objectName: "refreshPendingRecipientVerificationButton"
                    Layout.fillWidth: true
                    visible: tokenDialog.requestStatus==="verification_pending" && !tokenDialog.foreignRecipientPaused
                    text: "Check again"
                    enabled: visible && tokenDialog.contextValid && !root.backend.sendExecuteBusy
                    onClicked: root.backend.discoverToken(tokenDialog.accountId,tokenDialog.result.definitionId)
                }

                Text {
                    objectName: "tokenHoldingSourceText"
                    Layout.fillWidth: true
                    visible: !tokenDialog.receiveMode && text.length > 0
                    text: tokenDialog.result && tokenDialog.result.state === "ready"
                        ? (tokenDialog.result.holdingSource === "private_state_synced"
                            ? (tokenDialog.result.programVerified === true
                                && tokenDialog.result.holdingStatus === "initialized"
                                ? "Private holding · One token per account · Verified sync · Not visible to apps"
                                : "Private holding · Verified sync · Not visible to apps")
                            : tokenDialog.result.holdingSource === "public_state"
                            ? "Public holding" : "")
                        : tokenDialog.result && tokenDialog.result.code === "private_sync_stale"
                        ? "This wallet's private state is not synchronized. Sync, then inspect again."
                        : ""
                    color: root.secondary
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }

                ColumnLayout {
                    objectName: "tokenDetailsCard"
                    Layout.fillWidth: true
                    visible: !tokenDialog.receiveMode && tokenDialog.result !== null
                        && tokenDialog.result.state === "ready"
                    spacing: 8

                    Text {
                        objectName: "discoveredTokenName"
                        Layout.fillWidth: true
                        text: tokenDialog.transferSymbol || tokenDialog.safeDiscoveredName
                        maximumLineCount: 1
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        color: root.primary
                        font.pixelSize: 20
                        font.weight: Font.DemiBold
                    }
                    Text {
                        objectName: "discoveredTokenFullName"
                        Layout.fillWidth: true
                        visible: !!tokenDialog.transferSymbol && tokenDialog.safeDiscoveredName.length > 0
                        text: tokenDialog.safeDiscoveredName
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        wrapMode: Text.WrapAnywhere
                        textFormat: Text.PlainText
                        color: root.secondary
                        font.pixelSize: 12
                    }

                    Text {
                        objectName: "tokenHoldingStatus"
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        wrapMode: Text.WrapAnywhere
                        color: root.primary

                        text: {
                            var r = tokenDialog.result
                            if (!r)
                                return ""
                            if (r.programVerified !== true)
                                return "Balance unavailable for an unverified program"
                            if (tokenDialog.hasAssociatedModel) {
                                var associated=tokenDialog.associatedHolding
                                if(associated.holdingStatus === "initialized")
                                    return "Associated · " + root.tokenHoldingPresentation(r,"associated",false)
                                        + (tokenDialog.directReady ? "\nDirect · " + root.compactHoldingAmount(r) : "")
                                if(tokenDialog.directReady)
                                    return "Direct · " + root.compactHoldingAmount(r)
                                        + (associated.holdingStatus === "not_initialized" ? "\nAssociated holding not initialized" : "\nAssociated holding unavailable")
                                return associated.holdingStatus === "not_initialized" ? "Associated holding not initialized" : "Holding unavailable"
                            }
                            switch (r.holdingStatus) {
                            case "initialized":
                                return "Balance · " + root.compactHoldingAmount(r)
                            case "not_initialized":
                                return "Token holding not initialized"
                            case "conflicting_token":
                                return tokenDialog.privateSource
                                    ? "This private account is already bound to another token. Create a separate private account to receive this token."
                                    : "Account already holds another token"
                            default:
                                return "Unable to verify token holding"
                            }
                        }
                    }


                }

                Text {
                    id: tokenDiscoveryError
                    objectName: "tokenDiscoveryError"
                    Layout.fillWidth: true
                    visible: tokenDialog.result !== null
                        && tokenDialog.result.state === "unable_to_verify"
                    textFormat: Text.PlainText
                    text: tokenDialog.result
                        ? (tokenDialog.result.code === "invalid_address"
                            ? "Enter a valid token definition address (Base58 or 64 hex characters)."
                            : "Unable to verify token: " + (tokenDialog.result.code || "unknown"))
                        : ""
                    wrapMode: Text.WordWrap
                    color: root.secondary
                }

                Text {
                    Layout.fillWidth: true
                    objectName: "tokenProgramTrustStatus"
                    visible: !tokenDialog.receiveMode && tokenDialog.result !== null
                        && tokenDialog.result.state === "ready"
                    text: tokenDialog.result
                        && tokenDialog.result.programVerified === true
                        ? (tokenDialog.result.programEvidence === "published_mutable_artifact"
                            ? (tokenDialog.reviewable ? "Source matched by Field · Mutable · Not registered by deployer" : "Published bytecode matches · Mutable program · Inspection only")
                            : tokenDialog.result.programEvidence === "published_immutable_artifact"
                                ? "Published bytecode matches · Immutable program · Source unverified"
                                : "Program header matches local configuration · Source unverified")
                        : "Unverified program · Inspection only"
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                    color: tokenDialog.result && tokenDialog.result.programVerified === true
                        && tokenDialog.result.programEvidence !== "published_mutable_artifact" ? root.secondary : fieldTheme.warning
                    font.pixelSize: 12
                }

                DialogActionButton {
                    objectName: "tokenDetailsAdvancedButton"
                    Layout.fillWidth: true
                    visible: !tokenDialog.receiveMode && !!tokenDialog.result && tokenDialog.result.state === "ready"
                    visualRole: "secondary"
                    text: tokenDialog.tokenDetailsExpanded ? "Hide advanced details" : "Advanced details"
                    onClicked: tokenDialog.tokenDetailsExpanded = !tokenDialog.tokenDetailsExpanded
                }

                Text {
                    objectName: "tokenDetailsAdvanced"
                    Layout.fillWidth: true
                    visible: !tokenDialog.receiveMode && tokenDialog.tokenDetailsExpanded && !!tokenDialog.result && tokenDialog.result.state === "ready"
                    textFormat: Text.PlainText
                    wrapMode: Text.WrapAnywhere
                    color: root.secondary
                    font.pixelSize: 12
                    text: {
                        var r = tokenDialog.result
                        if (!r) return ""
                        return (tokenDialog.hasAssociatedModel
                            ? "Associated holding · " + root.base58FromAccountHex(tokenDialog.associatedHolding.holdingAccountId) + "\n"
                              + "Associated balance · " + root.tokenHoldingPresentation(r,"associated",true) + "\n"
                              + "Direct holding · " + root.base58FromAccountHex(tokenDialog.directHolding.holdingAccountId) + "\n"
                              + "Direct balance · " + root.tokenHoldingPresentation(r,"direct",true) + "\n"
                            : (r.holdingStatus === "initialized" && r.programVerified === true
                                ? "Exact balance · " + root.holdingAmount(r) + "\n" : ""))
                            + (tokenDialog.privateSource && r.programVerified === true
                                && (r.holdingStatus === "initialized" || r.holdingStatus === "conflicting_token")
                                ? "A private account stays bound to its token, even when the balance is zero. Use a separate private account for another token.\n" : "")
                            + "Account · " + root.base58FromAccountHex(tokenDialog.accountId) + "\n"
                            + "Definition · " + r.definitionId + "\n"
                            + "Program · " + r.programId + "\n"
                            + (tokenDialog.sendMode && tokenDialog.transferSymbol && tokenDialog.transferAmountRaw
                                ? "Exact send amount · " + tokenDialog.transferAmountRaw + " raw units\n" : "")
                            + "Total supply (raw units) · " + (r.totalSupplyRaw || "Not available") + "\n"
                            + (r.mintable === null || r.mintable === undefined ? "Mint authority not verified"
                                : r.mintable ? "Mint authority present" : "No mint authority")
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: tokenDialog.receiveMode && !!tokenDialog.result && tokenDialog.result.state === "ready" &&
                        (!tokenDialog.result.programVerified || (!tokenDialog.privateHoldingUninitialized &&
                            !tokenDialog.initializedReceiveLink && !tokenDialog.directReady && !tokenDialog.receiveAssociatedReady) ||
                         (tokenDialog.privateSource && tokenDialog.directReady && !tokenDialog.initializedReceiveLink))
                    text: tokenDialog.result && tokenDialog.result.holdingStatus === "conflicting_token"
                        ? "This account already holds another token. Use a separate private account."
                        : "No verified receive address or request is available for this holding."
                    color: root.secondary
                    wrapMode: Text.WordWrap
                }
                ColumnLayout {
                    objectName: "publicTokenReceiveControls"
                    Layout.fillWidth: true
                    visible: tokenDialog.receiveMode && !tokenDialog.privateSource &&
                        !!tokenDialog.result && tokenDialog.result.programVerified === true &&
                        root.hasTokenHolding(tokenDialog.result) && !root.privacyMode
                    spacing: 6
                    Text {
                        Layout.fillWidth: true
                        text: tokenDialog.receivePublicBoth ? "Choose which holding receives this token." : "Share this token holding address."
                        color: root.secondary
                        wrapMode: Text.WordWrap
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: tokenDialog.receivePublicBoth
                        OwnedRecipientButton {
                            objectName: "receiveAssociatedChoice"
                            Layout.fillWidth: true
                            text: "Associated"
                            chosen: tokenDialog.receiveHoldingChoice === "associated"
                            onClicked: tokenDialog.receiveHoldingChoice = "associated"
                        }
                        OwnedRecipientButton {
                            objectName: "receiveDirectChoice"
                            Layout.fillWidth: true
                            text: "Direct"
                            chosen: tokenDialog.receiveHoldingChoice === "direct"
                            onClicked: tokenDialog.receiveHoldingChoice = "direct"
                        }
                    }
                    Text {
                        objectName: "associatedReceiveAddress"
                        Layout.fillWidth: true
                        visible: tokenDialog.receivePublicChoice === "associated"
                        text: visible ? root.base58FromAccountHex(tokenDialog.associatedHolding.holdingAccountId) : ""
                        textFormat: Text.PlainText
                        wrapMode: Text.WrapAnywhere
                        color: root.primary
                    }
                    Text {
                        objectName: "directReceiveAddress"
                        Layout.fillWidth: true
                        visible: tokenDialog.receivePublicChoice === "direct"
                        text: visible ? root.base58FromAccountHex(tokenDialog.result.accountId) : ""
                        textFormat: Text.PlainText
                        wrapMode: Text.WrapAnywhere
                        color: root.primary
                    }
                }
                Text {
                    objectName: "privateTokenPermanentBinding"
                    Layout.fillWidth: true
                    visible: tokenDialog.privateHoldingUninitialized
                    text: "One token per private account. This choice is permanent, even if the balance becomes zero. Use another private account for a different token."
                    color: fieldTheme.warning
                    wrapMode: Text.WordWrap
                    font.pixelSize: 11
                }
                Text {
                    objectName: "privateTokenExternalSetupUnavailable"
                    Layout.fillWidth: true
                    visible: !!tokenDialog.result && tokenDialog.privateHoldingUninitialized && !root.privacyMode &&
                        tokenDialog.result.tokenReceiveLinkSetupState === "requires_fresh_account"
                    text: "This account can initialize the token for your own transfers. Receiving this token from other wallets requires a fresh, unused private account."
                    color: root.secondary
                    wrapMode: Text.WordWrap
                    font.pixelSize: 11
                }
                ColumnLayout {
                    objectName: "privateTokenSetupChoices"
                    Layout.fillWidth: true
                    visible: tokenDialog.privateSetupChoices && !root.privacyMode
                    spacing: 6
                    Text {
                        Layout.fillWidth: true
                        text: "How will you receive this token?"
                        color: root.secondary
                        font.pixelSize: 12
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        OwnedRecipientButton {
                            objectName: "privateTokenOwnTransfersChoice"
                            Layout.fillWidth: true
                            chosen: tokenDialog.privateInitializationMode === "own"
                            text: "Own transfers"
                            enabled: !tokenDialog.requestStatus
                            onClicked: tokenDialog.choosePrivateInitialization("own")
                        }
                        OwnedRecipientButton {
                            objectName: "privateTokenExternalReceiveChoice"
                            Layout.fillWidth: true
                            chosen: tokenDialog.privateInitializationMode === "external"
                            text: "Receive from others"
                            enabled: !tokenDialog.requestStatus
                            onClicked: tokenDialog.choosePrivateInitialization("external")
                        }
                    }
                    Text {
                        objectName: "privateTokenOwnSetupDescription"
                        Layout.fillWidth: true
                        visible: !tokenDialog.externalPrivateSetup
                        text: "Initialize with your private account for transfers between your own accounts."
                        color: root.secondary
                        wrapMode: Text.WordWrap
                        font.pixelSize: 11
                    }
                }
                ColumnLayout {
                    objectName: "tokenReceiveLinkControls"
                    Layout.fillWidth: true
                    visible: !tokenDialog.sendMode && tokenDialog.tokenLinkAvailable && tokenDialog.privateSource && !root.privacyMode
                        && (tokenDialog.externalPrivateSetup || (tokenDialog.receiveMode && tokenDialog.result.holdingStatus === "initialized"))
                    spacing: 6
                    Text {
                        Layout.fillWidth: true
                        objectName: "tokenReceiveLinkPrivacyWarning"
                        text: "The receive request exposes the initialization transaction and public fee payer to the sender. Share only with a trusted sender. Claim payments in Inbox."
                        color: fieldTheme.warning
                        wrapMode: Text.WordWrap
                        font.pixelSize: 11
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: tokenDialog.externalPrivateSetup
                        text: "Choose a public fee payer"
                        color: root.secondary
                        font.pixelSize: 12
                    }
                    Repeater {
                        objectName: "tokenReceiveLinkPayers"
                        model: tokenDialog.externalPrivateSetup
                            ? root.accounts.filter(function(a) {return a.accountKind === "public" && /^[0-9a-f]{64}$/.test(a.accountId)}) : []
                        OwnedRecipientButton {
                            required property var modelData
                            Layout.fillWidth: true
                            chosen: tokenDialog.tokenLinkPayer === modelData.accountId
                            text: root.transactionAccountLabel(modelData.accountId,"public")
                            enabled: !tokenDialog.requestStatus
                            onClicked: tokenDialog.tokenLinkPayer = modelData.accountId
                        }
                    }
                    DialogActionButton {
                        objectName: "prepareTokenReceiveLinkButton"
                        Layout.fillWidth: true
                        visualRole: "primary"
                        visible: tokenDialog.externalPrivateSetup
                        enabled: visible && tokenDialog.contextValid && root.accountsLoaded && !root.backgroundSyncBusy && !tokenDialog.requestStatus && !root.backend.sendExecuteBusy
                            && root.accounts.some(function(a){return a.accountKind === "public" && a.accountId === tokenDialog.tokenLinkPayer && /^[0-9a-f]{64}$/.test(a.accountId)})
                        text: root.backgroundSyncBusy ? "Waiting for private sync…" : "Review holding initialization"
                        onClicked: root.backend.prepareTokenReceiveLink(tokenDialog.tokenLinkPayer)
                    }
                    DialogActionButton {
                        objectName: "loadTokenReceiveLinkButton"
                        Layout.fillWidth: true
                        visualRole: "primary"
                        visible: tokenDialog.initializedReceiveLink && !tokenDialog.receiveLinkStage
                        enabled: visible && tokenDialog.contextValid && !root.backgroundSyncBusy && !root.privacyMode
                        text: "Prepare receive request"
                        onClicked: {
                            tokenDialog.startReceivePreparation()
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: tokenDialog.sendMode && tokenDialog.associatedReady && tokenDialog.directReady
                    spacing: 5
                    Text {
                        Layout.fillWidth: true
                        text: "Choose the holding to send from"
                        color: root.secondary
                        font.pixelSize: 12
                    }
                    Repeater {
                        objectName: "tokenSourceHoldingChoices"
                        model: ["associated","direct"]
                        OwnedRecipientButton {
                            required property string modelData
                            objectName: "tokenSourceHolding_" + modelData
                            Layout.fillWidth: true
                            chosen: tokenDialog.sourceHoldingChoice === modelData
                            text: root.tokenHoldingLabel(modelData) + " · " + root.tokenHoldingPresentation(tokenDialog.result,modelData,false)
                            enabled: !tokenDialog.requestStatus
                            onClicked: {
                                tokenDialog.sourceHoldingChoice=modelData
                                tokenDialog.resetPublicDestination()
                            }
                        }
                    }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: tokenDialog.canCheckTokenTransfer && (tokenDialog.privateSource || tokenDialog.selectedSource.length > 0)
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: tokenDialog.transferSymbol ? "Send " + tokenDialog.transferSymbol : "Token transfer · raw units"
                        color: root.secondary
                        font.pixelSize: 12
                    }

                    Text {
                        objectName: "tokenTransferEffectPreview"
                        Layout.fillWidth: true
                        visible: !!tokenDialog.transferPreflight
                            && tokenDialog.transferPreflight.state === "verified"
                            && !!tokenDialog.transferPreflight.effectPreview
                        textFormat: Text.PlainText
                        text: visible ? String(tokenDialog.transferPreflight.effectPreview.summary) : ""
                        color: root.secondary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        DialogActionButton {
                            objectName: "ownedPublicTokenDestinationButton"
                            Layout.fillWidth: true
                            text: "My public account"
                            visualRole: tokenDialog.ownedPublicTokenDestination ? "primary" : "secondary"
                            enabled: !tokenDialog.requestStatus
                            onClicked: tokenDialog.chooseTokenRecipient("public","mine","")
                        }
                        DialogActionButton {
                            objectName: "externalPublicTokenDestinationButton"
                            Layout.fillWidth: true
                            text: "Another public account"
                            visualRole: !tokenDialog.ownedPublicTokenDestination && !tokenDialog.privateTokenDestination && !tokenDialog.foreignTokenDestination ? "primary" : "secondary"
                            enabled: !tokenDialog.requestStatus
                            onClicked: tokenDialog.chooseTokenRecipient("public","other","")
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: tokenDialog.reviewable && (tokenDialog.privateSource || tokenDialog.selectedSource === "direct" || tokenDialog.associatedPrivateAvailable)
                        DialogActionButton {
                            objectName: "ownedPrivateTokenDestinationButton"
                            Layout.fillWidth: true
                            text: "My private account"
                            visualRole: tokenDialog.privateTokenDestination ? "primary" : "secondary"
                            enabled: !tokenDialog.requestStatus && (tokenDialog.selectedSource==="associated" ? tokenDialog.associatedPrivateAvailable : !!root.backend.prepareOwnedPrivateTokenTransfer)
                            onClicked: tokenDialog.chooseTokenRecipient("private","mine","")
                        }
                        DialogActionButton {
                            objectName: "foreignPrivateTokenDestinationButton"
                            Layout.fillWidth: true
                            visible: tokenDialog.foreignTokenAvailable
                            text: "Another private account"
                            visualRole: tokenDialog.foreignTokenDestination ? "primary" : "secondary"
                            enabled: !tokenDialog.requestStatus
                            onClicked: tokenDialog.chooseTokenRecipient("private","other","")
                        }
                    }
                    Repeater {
                        objectName: "ownedPublicTokenRecipientChoices"
                        model: tokenDialog.ownedPublicTokenDestination ? root.accounts.filter(function(a) {
                            return a.accountKind === "public" && /^[0-9a-f]{64}$/.test(a.accountId)
                        }) : []
                        OwnedRecipientButton {
                            required property var modelData
                            Layout.fillWidth: true
                            chosen: tokenDialog.ownedPublicTokenRecipient === modelData.accountId
                            text: root.transactionAccountLabel(modelData.accountId, "public")
                            enabled: !tokenDialog.requestStatus
                            onClicked: tokenDialog.chooseTokenRecipient("public","mine",modelData.accountId)
                        }
                    }
                    Repeater {
                        objectName: "ownedPrivateTokenRecipientChoices"
                        model: tokenDialog.privateTokenDestination ? root.accounts.filter(function(a) {
                            return a.accountKind === "private" && a.accountId !== tokenDialog.accountId && /^[0-9a-f]{64}$/.test(a.accountId)
                        }) : []
                        OwnedRecipientButton {
                            required property var modelData
                            Layout.fillWidth: true
                            chosen: tokenDialog.ownedPrivateTokenRecipient === modelData.accountId
                            text: root.transactionAccountLabel(modelData.accountId, "private")
                            enabled: !tokenDialog.requestStatus
                            onClicked: tokenDialog.ownedPrivateTokenRecipient = modelData.accountId
                        }
                    }
                    TextField {
                        id: tokenTransferRecipient
                        visible: !tokenDialog.privateTokenDestination && !tokenDialog.ownedPublicTokenDestination
                        objectName: "tokenTransferRecipient"
                        Layout.fillWidth: true
                        placeholderText: tokenDialog.foreignTokenDestination ? "Paste token receive request"
                            : "Recipient public account or token holding address"
                        readOnly: tokenDialog.transferPreflight
                            && (tokenDialog.transferPreflight.state === "preparing"
                                || tokenDialog.transferPreflight.state === "verifying"
                                || tokenDialog.transferPreflight.state === "prepared")
                            || !!tokenDialog.transferExecutionAttempt
                        selectByMouse: true
                        color: root.primary
                        placeholderTextColor: root.secondary
                        selectionColor: fieldTheme.selection
                        selectedTextColor: root.primary

                        background: Rectangle {
                            color: fieldTheme.inset
                            radius: 8
                            border.color: tokenTransferRecipient.activeFocus
                                ? root.cyan : root.line
                        }

                        onTextChanged: {
                            if (tokenDialog.opened && root.backend) {
                                tokenDialog.resetPublicDestination()
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: tokenDialog.associatedTransfer
                        spacing: 5
                        Text {
                            Layout.fillWidth: true
                            visible: tokenDialog.destinationChoiceRequired
                            text: tokenDialog.destinationCandidates.length>1 ? "Choose the recipient's token holding."
                                : "The pasted address is not a holding of this token. Confirm it is the recipient’s owner address."
                            color: root.secondary
                            font.pixelSize: 12
                        }
                        Repeater {
                            objectName: "tokenDestinationHoldingChoices"
                            model: tokenDialog.destinationChoiceRequired ? tokenDialog.destinationCandidates : []
                            DialogActionButton {
                                required property var modelData
                                text: (modelData.holdingKind==="associated" ? "Associated holding" : tokenDialog.ownedPublicTokenDestination ? "Direct holding" : "Direct / pasted holding")
                                    + " · " + root.shortAccount(root.base58FromAccountHex(modelData.holdingAccountId))
                                Layout.fillWidth: true
                                visualRole: tokenDialog.destinationHoldingChoice===modelData.holdingKind ? "primary" : "secondary"
                                enabled: !tokenDialog.requestStatus
                                onClicked: tokenDialog.destinationHoldingChoice=modelData.holdingKind
                            }
                        }
                        Text {
                            objectName: "associatedTokenRecipientStatus"
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            color: root.secondary
                            visible: !!tokenDialog.associatedRecipient
                            text: !tokenDialog.associatedRecipient ? "" : tokenDialog.associatedRecipient.state==="checking" ? "Checking recipient…" :
                                tokenDialog.associatedRecipient.state==="raw_holding_required" ? "Cannot verify this address as a public owner. Ask the recipient for their actual token holding address." :
                                tokenDialog.associatedRecipient.state==="verification_pending" ? "Recipient verification is still in progress. Nothing has been signed or sent." :
                                tokenDialog.associatedRecipient.state!=="ready" ? "Unable to verify a recipient holding. Ask the recipient to initialize this token first." :
                                tokenDialog.selectedDestination ? (tokenDialog.selectedDestination.holdingKind==="associated"
                                    ? "Recipient owner · " + root.shortAccount(root.base58FromAccountHex(tokenDialog.selectedDestination.ownerAccountId))
                                        + "\nAssociated holding · " + root.base58FromAccountHex(tokenDialog.selectedDestination.holdingAccountId)
                                    : (tokenDialog.ownedPublicTokenDestination ? "Direct holding · " : "Pasted holding · ") + root.base58FromAccountHex(tokenDialog.selectedDestination.holdingAccountId))
                                    + (tokenDialog.privateSource && tokenDialog.selectedDestination.holdingKind==="associated" ? " · Control may change if the program upgrades" : "") :
                                "Choose a recipient holding."
                        }
                        DialogActionButton {
                            objectName: "refreshRecipientVerificationButton"
                            Layout.fillWidth: true
                            visible: !!tokenDialog.associatedRecipient && tokenDialog.associatedRecipient.state==="verification_pending"
                            enabled: visible && tokenDialog.contextValid && !tokenDialog.requestStatus
                            text: "Check again"
                            onClicked: root.backend.resolveAssociatedTokenRecipient(tokenTransferRecipient.text.trim(),"auto")
                        }
                    }
                    TextField {
                        id: tokenTransferAmount
                        objectName: "tokenTransferAmount"
                        Layout.fillWidth: true
                        placeholderText: tokenDialog.transferSymbol ? "Amount (" + tokenDialog.transferSymbol + ")" : "Amount (raw integer units)"
                        readOnly: tokenDialog.transferPreflight
                            && (tokenDialog.transferPreflight.state === "preparing"
                                || tokenDialog.transferPreflight.state === "verifying"
                                || tokenDialog.transferPreflight.state === "prepared")
                            || !!tokenDialog.transferExecutionAttempt
                        selectByMouse: true
                        color: root.primary
                        placeholderTextColor: root.secondary
                        selectionColor: fieldTheme.selection
                        selectedTextColor: root.primary

                        background: Rectangle {
                            color: fieldTheme.inset
                            radius: 8
                            border.color: tokenTransferAmount.activeFocus
                                ? root.cyan : root.line
                        }

                        onTextChanged: {
                            if (tokenDialog.opened && root.backend)
                                root.backend.clearTokenTransferPreflight()
                        }
                    }

                    Text {
                        objectName: "tokenAmountInputGuidance"
                        Layout.fillWidth: true
                        visible: tokenTransferAmount.text.trim().length>0 && !tokenDialog.transferAmountRaw
                        color: fieldTheme.warning
                        wrapMode: Text.WordWrap
                        font.pixelSize: 11
                        text: tokenDialog.transferSymbol
                            ? "Enter a positive amount with up to 18 decimal places, within the token amount range."
                            : "Enter a positive integer amount in raw units, within the token amount range."
                    }
                    Button {
                        id: tokenPreflightAction
                        visible: !tokenDialog.foreignTokenDestination && !tokenDialog.privateTokenDestination && !tokenDialog.privateSource
                            && !tokenDialog.associatedAvailable
                        objectName: "tokenPreflightButton"
                        Layout.fillWidth: true

                        text: tokenDialog.transferPreflight
                            && tokenDialog.transferPreflight.state === "checking"
                            ? "Checking..." : "Check transfer"

                        enabled: tokenDialog.canCheckTokenTransfer
                            && !tokenTransferRecipient.readOnly
                            && !tokenTransferAmount.readOnly
                            && tokenTransferRecipient.text.trim().length > 0
                            && tokenDialog.transferAmountRaw.length>0
                            && (!tokenDialog.transferPreflight
                                || tokenDialog.transferPreflight.state !== "checking")

                        onClicked: root.backend.preflightTokenTransfer(
                            tokenTransferRecipient.text.trim(),
                            tokenDialog.transferAmountRaw)

                        background: Rectangle {
                            radius: 10
                            color: tokenPreflightAction.enabled
                                ? fieldTheme.accent : fieldTheme.muted
                            border.color: tokenPreflightAction.enabled
                                ? fieldTheme.accentBorder : root.line
                        }

                        contentItem: Text {
                            text: tokenPreflightAction.text
                            color: tokenPreflightAction.enabled
                                ? fieldTheme.textOnAccent : fieldTheme.textMuted
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }

                    Text {
                        objectName: "tokenPreflightStatus"
                        visible: !tokenDialog.privateTokenDestination && !tokenDialog.foreignTokenDestination && !tokenDialog.associatedTransfer
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        color: root.secondary

                        text: {
                            var r = tokenDialog.transferPreflight

                            if (!r)
                                return (tokenDialog.transferSymbol ? "" : "Enter exact raw units. ") + "The network fee is paid separately in native "
                                    + root.tokenSymbol + "."

                            switch (r.state) {
                            case "checking":
                                return "Checking account and token state..."
                            case "verified":
                                if (r.unsignedFee) {
                                    var fee = r.unsignedFee
                                    return "Estimated network fee " + root.formatBaseUnits(fee.fee_at_head)
                                        + " · Reserve " + root.formatBaseUnits(fee.reserve_at_head)
                                        + " at block " + fee.height + "\nEstimated gas " + fee.cycles
                                        + " · Gas limit " + fee.gas_limit + " · No transaction signed"
                                }
                                return "Holdings and token definition verified. Network fee unavailable. No transaction signed."
                            case "preparing":
                            case "verifying":
                                return "Verifying the saved token transfer request..."
                            case "prepared":
                                return "Token transfer prepared. Review the network fee before confirming."
                            case "preparation_unverified":
                                return "Preparation status unknown. Check pending requests; do not prepare again yet."
                            case "refused":
                                return "Preflight refused: " + (r.code || "unknown")
                            default:
                                return "Preflight unavailable."
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: !tokenDialog.foreignTokenDestination && (tokenDialog.privateTokenDestination || tokenDialog.privateSource)
                        wrapMode: Text.WordWrap
                        color: root.secondary
                        text: tokenDialog.privateSource ? "The recipient needs an initialized token holding. Your private source pays the network fee." : "The recipient must have a synchronized holding of this token. Your public account pays the native fee. The recipient address and amount are public on-chain; the private balance remains private."
                    }
                    DialogActionButton {
                        objectName: "prepareOwnedPrivateTokenTransferButton"
                        Layout.fillWidth: true
                        visualRole: "primary"
                        visible: !tokenDialog.foreignTokenDestination && (tokenDialog.privateTokenDestination || tokenDialog.privateSource)
                        enabled: tokenDialog.reviewable && tokenDialog.contextValid && !tokenDialog.requestStatus && tokenDialog.ownedPublicRecipientValid &&
                            (tokenDialog.privateTokenDestination ? tokenDialog.ownedPrivateTokenRecipient.length === 64 :
                                tokenDialog.resolvedPublicRecipient ? !!tokenDialog.selectedDestination : !!root.accountHexFromBase58(tokenTransferRecipient.text.trim())) &&
                            (tokenDialog.selectedSource!=="associated" || tokenDialog.associatedPrivateAvailable) &&
                            tokenDialog.transferAmountRaw.length>0
                        text: "Review token payment"
                        onClicked: {
                            var recipient=tokenDialog.privateTokenDestination ? tokenDialog.ownedPrivateTokenRecipient :
                                tokenDialog.resolvedPublicRecipient ? tokenDialog.selectedDestination.holdingAccountId : root.accountHexFromBase58(tokenTransferRecipient.text.trim())
                            if(tokenDialog.selectedSource==="associated")
                                root.backend.prepareAssociatedPrivateTokenCall(recipient,tokenDialog.transferAmountRaw,"public_associated_to_owned_private_token_v1")
                            else root.backend.prepareOwnedPrivateTokenTransfer(recipient,tokenDialog.transferAmountRaw)
                        }
                    }
                    Text {
                        objectName: "foreignPrivateTokenDisclosure"
                        Layout.fillWidth: true
                        visible: tokenDialog.foreignTokenDestination
                        text: "Use a token receive request from the recipient. " +
                            (tokenDialog.privateSource ? "The payment message is encrypted." : "The recipient address and amount are public in the payment message.") +
                            " They must claim it separately; an upgrade or changed holding may strand the tokens."
                        wrapMode: Text.WordWrap
                        color: fieldTheme.warning
                    }
                    DialogActionButton {
                        objectName: "prepareForeignPrivateTokenTransferButton"
                        Layout.fillWidth: true
                        visualRole: "primary"
                        visible: tokenDialog.foreignTokenDestination && tokenDialog.foreignTokenAvailable
                        enabled: tokenDialog.contextValid && root.accountsLoaded && !root.backgroundSyncBusy && !root.privacyMode && !tokenDialog.requestStatus &&
                            tokenDialog.tokenRequestSyntax && tokenDialog.transferAmountRaw.length>0
                        text: root.backgroundSyncBusy ? "Waiting for private sync…" : "Review token payment"
                        onClicked: tokenDialog.prepareForeignRecipient()
                    }
                    DialogActionButton {
                        objectName: "prepareAssociatedTokenTransferButton"
                        Layout.fillWidth: true
                        visualRole: "primary"
                        visible: tokenDialog.associatedTransfer && !tokenDialog.privateSource
                        text: "Review token payment"
                        enabled: visible && tokenDialog.contextValid && !tokenDialog.requestStatus && tokenDialog.ownedPublicRecipientValid
                            && !!tokenDialog.selectedDestination
                            && tokenDialog.transferAmountRaw.length>0
                            && tokenDialog.selectedDestination.holdingAccountId !== (tokenDialog.selectedSource==="direct" ? tokenDialog.directHolding.holdingAccountId : tokenDialog.associatedHolding.holdingAccountId)
                        onClicked: root.backend.prepareAssociatedTokenCall("transfer",tokenDialog.selectedSource,tokenDialog.selectedDestination.holdingKind,
                            root.accountHexFromBase58(tokenTransferRecipient.text.trim()),tokenDialog.transferAmountRaw)
                    }
                    DialogActionButton {
                        objectName: "prepareTokenTransferButton"
                        Layout.fillWidth: true
                        visualRole: "primary"
                        visible: !tokenDialog.foreignTokenDestination && !tokenDialog.privateTokenDestination && !tokenDialog.privateSource
                            && !tokenDialog.associatedAvailable && tokenDialog.transferPreflight !== null
                            && tokenDialog.transferPreflight.state === "verified"
                        enabled: visible && tokenDialog.contextValid
                            && (root.tokenTransferReleased || tokenDialog.reviewable)
                            && !tokenDialog.requestStatus && !root.backend.sendBusy
                            && !root.backend.sendReviewBusy
                            && !root.backend.sendExecuteBusy
                        text: tokenDialog.matchingPendingTransfer
                            ? "Resume saved transfer" : "Prepare token transfer"
                        onClicked: {
                            if (tokenDialog.matchingPendingTransfer)
                                root.backend.resumePendingTokenTransfer(
                                    Number(tokenDialog.matchingPendingTransfer.requestId))
                            else
                                root.backend.prepareTokenTransfer()
                        }
                    }

                    Text {
                        objectName: "tokenTransferReleaseNotice"
                        Layout.fillWidth: true
                        visible: !root.tokenTransferReleased && !tokenDialog.reviewable && tokenDialog.transferPreflight !== null
                            && tokenDialog.transferPreflight.state === "verified"
                        text: "Token transfers are not available yet."
                        color: root.secondary
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }

                    TextField {
                        id: tokenTransferTip
                        objectName: "tokenTransferTipField"
                        Layout.fillWidth: true
                        visible: tokenDialog.transferPreflight !== null
                            && tokenDialog.transferPreflight.state === "prepared"
                        placeholderText: "Native fee tip (optional, default 0)"
                        color: root.primary
                        placeholderTextColor: root.secondary
                        selectByMouse: true
                        background: Rectangle {
                            color: fieldTheme.inset
                            radius: 9
                            border.color: tokenTransferTip.activeFocus
                                ? root.cyan : root.line
                        }
                    }

                    DialogActionButton {
                        objectName: "reviewTokenTransferButton"
                        Layout.fillWidth: true
                        visualRole: "primary"
                        visible: tokenTransferTip.visible
                        enabled: visible && tokenDialog.contextValid
                            && tokenDialog.transferTipBaseUnits.length > 0
                            && !root.backend.sendReviewBusy
                            && !root.backend.sendExecuteBusy
                            && !tokenDialog.transferExecutionAttempt
                            && (!root.backend.sendPreparedJson
                                || tokenDialog.transferFeeReview !== null)
                        text: root.backend.sendReviewBusy
                            ? "Reviewing fee..."
                            : tokenDialog.transferFeeReview
                                ? "Review network fee again" : "Review network fee"
                        onClicked: if (root.tokenTransferReleased)
                            root.backend.reviewTokenTransferWithTip(
                                tokenDialog.transferTipBaseUnits)
                    }

                    Text {
                        objectName: "tokenTransferReviewError"
                        Layout.fillWidth: true
                        visible: tokenTransferTip.visible
                            && !!root.backend.sendReviewError
                        text: visible ? root.backend.sendReviewError : ""
                        color: fieldTheme.error
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                    }

                    DialogActionButton {
                        objectName: "checkTokenTransferStatusButton"
                        Layout.fillWidth: true
                        visible: tokenTransferTip.visible
                            && !!tokenDialog.transferPreflight.requestId
                        enabled: visible && !root.backend.sendReviewBusy
                            && !root.backend.sendExecuteBusy
                        text: "Check request status"
                        onClicked: root.backend.reconcileWalletReview(
                            Number(tokenDialog.transferPreflight.requestId))
                    }

                    Text {
                        objectName: "tokenTransferFeeSummary"
                        Layout.fillWidth: true
                        visible: tokenDialog.transferFeeReview !== null
                        text: !visible ? "" :
                            "Action · Send "
                            + root.fungibleAmountDisplay(root.le16ToDecimal(tokenDialog.transferPreflight.amountLe16Hex),tokenDialog.transferSymbol)
                            + "\nToken definition · "
                            + root.shortAccount(root.publicAddress(tokenDialog.transferPreflight.definitionId))
                            + "\nToken program · "
                            + root.shortAccount(root.publicAddress(tokenDialog.transferPreflight.programId))
                            + "\nRecipient · "
                            + root.shortAccount(root.publicAddress(tokenDialog.transferPreflight.destinationAccountId))
                            + "\nNetwork · " + root.sendNetworkLabel
                            + "\nNative fee payer · " + root.shortAccount(tokenDialog.transferFeeReview.payer)
                            + "\n" + root.feeBreakdownText(
                                tokenDialog.transferFeeReview, "0", root.liveBalanceRaw)
                        color: root.primary
                        textFormat: Text.PlainText
                        wrapMode: Text.WrapAnywhere
                    }

                    Text {
                        objectName: "legacyTokenExactReviewDetails"
                        Layout.fillWidth: true
                        visible: tokenDialog.transferFeeReview !== null && tokenDialog.tokenDetailsExpanded
                        text: !visible ? "" : "Token definition · " + root.publicAddress(tokenDialog.transferPreflight.definitionId)
                            + "\nToken program · " + root.publicAddress(tokenDialog.transferPreflight.programId)
                            + "\nRecipient · " + root.publicAddress(tokenDialog.transferPreflight.destinationAccountId)
                            + "\nNative fee payer · " + tokenDialog.transferFeeReview.payer
                            + "\nExact token amount · " + root.le16ToDecimal(tokenDialog.transferPreflight.amountLe16Hex) + " raw units"
                        color: root.secondary
                        font.pixelSize: 11
                        textFormat: Text.PlainText
                        wrapMode: Text.WrapAnywhere
                    }

                    Text {
                        objectName: "confirmTokenTransferButtonRepeatNotice"
                        Layout.fillWidth: true
                        visible: tokenDialog.transferFeeReview !== null
                        text: tokenDialog.transferFeeReview && tokenDialog.transferFeeReview.equivalentUnresolved === true
                            ? "An identical transfer is unresolved. This is a new payment; both may settle."
                            : "If you repeat an unresolved payment, both may settle."
                        color: tokenDialog.transferFeeReview && tokenDialog.transferFeeReview.equivalentUnresolved === true
                            ? fieldTheme.warning : root.secondary
                        font.pixelSize: 11
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                    }

                    DialogActionButton {
                        objectName: "confirmTokenTransferButton"
                        Layout.fillWidth: true
                        visualRole: "primary"
                        visible: tokenDialog.transferFeeReview !== null
                        enabled: visible && tokenDialog.contextValid
                            && tokenDialog.transferPreflight.executionSupported === true
                            && root.tokenTransferReleased
                            && !tokenDialog.transferTipChangedSinceReview
                            && root.backend.walletExecutionAvailable
                            && !root.backend.sendExecuteBusy
                            && !root.backend.sendReviewBusy
                            && !tokenDialog.transferExecutionAttempt
                        text: "Confirm token transfer"
                        onClicked: {
                            tokenDialog.executionSequence += 1
                            tokenDialog.transferExecutionAttempt =
                                "token-transfer-" + Date.now() + "-"
                                + tokenDialog.executionSequence
                            root.backend.executeTokenTransfer(
                                tokenDialog.transferExecutionAttempt)
                        }
                    }

                    Text {
                        objectName: "tokenTransferOutcome"
                        Layout.fillWidth: true
                        visible: !!tokenDialog.transferExecutionAttempt
                        text: {
                            var outcome = tokenDialog.transferExecutionOutcome
                            if (!outcome)
                                return root.backend.sendExecuteBusy
                                    ? "Submitting token transfer..."
                                    : "Awaiting verified transaction outcome."
                            switch (outcome.state) {
                            case "submitted":
                                return "Transfer submitted. Inclusion and execution are not yet verified."
                            case "refused": return "Transfer refused: " + (outcome.code || "unknown")
                            case "rejected": return "Transfer rejected."
                            case "indeterminate":
                                return "Unknown outcome. Do not resend; check Activity."
                            default: return "Unable to verify transaction outcome."
                            }
                        }
                        color: root.primary
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        visible: tokenDialog.pendingTokenTransfers.length > 0
                        spacing: 6

                        Text {
                            text: "Saved pending token transfers"
                            color: root.primary
                            font.weight: Font.DemiBold
                        }

                        Repeater {
                            model: tokenDialog.pendingTokenTransfers
                            delegate: RowLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                Text {
                                    Layout.fillWidth: true
                                    text: root.fungibleAmountDisplay(root.le16ToDecimal(modelData.amountLe16Hex),tokenDialog.transferSymbol)
                                        + " → "
                                        + root.shortAccount(
                                            root.publicAddress(modelData.destinationAccountId))
                                    color: root.secondary
                                    textFormat: Text.PlainText
                                    elide: Text.ElideMiddle
                                }
                                DialogActionButton {
                                    text: "Check"
                                    enabled: tokenDialog.contextValid
                                        && !root.backend.sendReviewBusy
                                        && !root.backend.sendExecuteBusy
                                        && !tokenDialog.transferExecutionAttempt
                                    onClicked: {
                                        tokenTransferRecipient.text =
                                            root.publicAddress(modelData.destinationAccountId)
                                        var raw=root.le16ToDecimal(modelData.amountLe16Hex)
                                        tokenTransferAmount.text=root.fungibleRawToInput(raw,tokenDialog.transferSymbol)
                                        if(tokenDialog.transferAmountRaw===raw)root.backend.preflightTokenTransfer(
                                            tokenTransferRecipient.text,raw)
                                    }
                                }
                                DialogActionButton {
                                    text: "Cancel"
                                    visualRole: "danger"
                                    enabled: tokenDialog.contextValid
                                        && !root.backend.sendCancelBusy
                                        && !root.backend.sendReviewBusy
                                        && !root.backend.sendExecuteBusy
                                        && !root.backend.sendPreparedJson
                                    onClicked: root.backend.cancelPendingTokenTransfer(
                                        Number(modelData.requestId))
                                }
                            }
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: tokenDialog.sendMode && !!tokenDialog.result && tokenDialog.result.state === "ready"
                        && !tokenDialog.canCheckTokenTransfer
                    text: "This holding cannot send tokens yet. Check it in Assets."
                    color: root.secondary
                    wrapMode: Text.WordWrap
                }

                Text {
                    objectName: "publicTokenInitializationDescription"
                    Layout.fillWidth: true
                    visible: associatedInitializeAction.visible
                    text: "Initialize an empty associated holding for this token. No tokens are transferred or minted."
                    color: root.secondary
                    wrapMode: Text.WordWrap
                    font.pixelSize: 11
                }
                DialogActionButton {
                    id: associatedInitializeAction
                    objectName: "createAssociatedHoldingButton"
                    Layout.fillWidth: true
                    visualRole: "primary"
                    visible: !tokenDialog.sendMode && tokenDialog.associatedAvailable
                        && tokenDialog.associatedHolding.holdingStatus==="not_initialized"
                        && (!tokenDialog.directReady || tokenDialog.tokenDetailsExpanded)
                    enabled: visible && tokenDialog.contextValid && !tokenDialog.requestStatus && !root.backend.sendExecuteBusy
                    text: "Review holding initialization"
                    onClicked: root.backend.prepareAssociatedTokenCall("initialize","associated","","","")
                }
                Text {
                    Layout.fillWidth: true
                    visible: !tokenDialog.sendMode && tokenDialog.hasAssociatedModel
                        && tokenDialog.associatedHolding.holdingStatus!=="initialized" && !tokenDialog.associatedAvailable
                    text: "Unable to create an associated holding for this token."
                    color: root.secondary
                    wrapMode: Text.WordWrap
                }
                DialogActionButton {
                    id: initializeTokenAction
                    objectName: "initializeTokenButton"
                    Layout.fillWidth: true
                    visualRole: "primary"

                    visible: !tokenDialog.sendMode && !tokenDialog.externalPrivateSetup && !tokenDialog.hasAssociatedModel && (!tokenDialog.privateSource || tokenDialog.reviewable) && tokenDialog.result !== null
                        && tokenDialog.result.state === "ready"
                        && tokenDialog.result.holdingStatus === "not_initialized"

                    enabled: tokenDialog.contextValid
                        && visible
                        && !tokenDialog.requestStatus
                        && tokenDialog.result.programVerified === true
                        && (tokenDialog.reviewable || (root.tokenInitializationReleased && tokenDialog.result.previewSupported === true))
                        && !tokenDialog.result.initializationState

                    text: tokenDialog.matchingPendingInitialization
                        ? "Resume initialization" : "Review holding initialization"

                    onClicked: {
                        var pending = tokenDialog.matchingPendingInitialization

                        if (pending)
                            root.backend.resumePendingTokenInitialization(
                                Number(pending.requestId))
                        else
                            root.backend.prepareTokenInitialization()
                    }

                }

                Text {
                    Layout.fillWidth: true
                    visible: initializeTokenAction.visible
                        && !initializeTokenAction.enabled
                        && !tokenDialog.result.initializationState
                    text: tokenDialog.result
                        && tokenDialog.result.programVerified === true
                        ? "Holding initialization is unavailable in this version."
                        : "This token program is not trusted for transactions."
                    color: root.secondary
                    wrapMode: Text.WordWrap
                    font.pixelSize: 12
                }

                Text {
                    Layout.fillWidth: true
                    visible: tokenDialog.result !== null
                        && !!tokenDialog.result.initializationState
                    text: {
                        if (!tokenDialog.result)
                            return ""
                        switch (tokenDialog.result.initializationState) {
                        case "preparing":
                            return "Preparing holding initialization..."
                        case "verifying":
                            return "Verifying prepared request..."
                        case "prepared":
                            return "Holding initialization prepared."
                        case "preparation_unverified":
                            return "Request status unknown. Do not retry."
                        case "preparation_failed":
                            return "Preparation refused."
                        default:
                            return ""
                        }
                    }
                    color: root.secondary
                    wrapMode: Text.WordWrap
                }

                TextField {
                    id: tokenTip
                    objectName: "tokenTipField"
                    Layout.fillWidth: true
                    visible: reviewTokenAction.visible
                    placeholderText: "Tip in " + root.tokenSymbol + " (optional, default 0)"
                    selectByMouse: true
                    color: root.primary
                    placeholderTextColor: root.secondary
                    background: Rectangle {
                        color: fieldTheme.inset
                        radius: 9
                        border.color: tokenTip.activeFocus ? fieldTheme.accentBorder : root.line
                    }
                }

                Text {
                    objectName: "tokenTipGuidance"
                    Layout.fillWidth: true
                    visible: tokenTip.visible
                    text: !tokenDialog.tipBaseUnits.length
                        ? "Enter a tip of at most 9 decimals and no more than "
                          + root.formatBaseUnits(root.maxTipBaseUnits) + "."
                        : tokenDialog.tipChangedSinceReview
                            ? "The tip changed since the fee review. Review the fee again to confirm."
                            : "An optional tip paid to the block producer on top of network fees."
                    color: tokenDialog.tipBaseUnits.length && !tokenDialog.tipChangedSinceReview
                        ? root.secondary : fieldTheme.warning
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }

                DialogActionButton {
                    id: reviewTokenAction
                    objectName: "reviewTokenInitializationButton"
                    Layout.fillWidth: true

                    visible: tokenDialog.result !== null
                        && tokenDialog.result.initializationState === "prepared"

                    enabled: visible
                        && tokenDialog.contextValid
                        && root.tokenInitializationReleased
                        && tokenDialog.result.programVerified === true
                        && tokenDialog.result.previewSupported === true
                        && !root.backend.sendReviewBusy
                        && !root.backend.sendExecuteBusy
                        && !tokenDialog.executionAttempt
                        // A first review, or a new review of the reviewed
                        // request (for example after changing the tip).
                        && (!root.backend.sendPreparedJson || tokenDialog.feeReview !== null)
                        && tokenDialog.tipBaseUnits.length > 0

                    text: root.backend.sendReviewBusy
                        ? "Reviewing fee..."
                        : tokenDialog.feeReview ? "Review network fee again" : "Review network fee"

                    onClicked: root.backend.reviewTokenInitializationWithTip(
                        tokenDialog.tipBaseUnits)
                }

                // A refused fee review sent nothing; the request stays
                // pending and can be reviewed again or cancelled.
                Text {
                    objectName: "tokenInitializationReviewError"
                    Layout.fillWidth: true
                    visible: tokenDialog.result !== null
                        && tokenDialog.result.initializationState === "prepared"
                        && !!root.backend
                        && !!root.backend.sendReviewError
                    readonly property string indeterminateCode: {
                        var error = String(root.backend ? root.backend.sendReviewError || "" : "")
                        var prefix = "review: indeterminate: "
                        return error.indexOf(prefix) === 0 ? error.substring(prefix.length) : ""
                    }
                    text: !visible ? "" :
                        indeterminateCode.length
                            ? "Unknown outcome · The fee simulation could not be verified as not sent. "
                              + root.unknownOutcomeCodeText(indeterminateCode)
                              + " Check Activity."
                            : "Fee review refused: "
                              + String(root.backend.sendReviewError).replace(/^review: /, "")
                              + ". Nothing was sent. The request stays pending; "
                              + "you can review it again or cancel it."
                    color: fieldTheme.error
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                }

                DialogActionButton {
                    objectName: "checkTokenInitializationStatusButton"
                    Layout.fillWidth: true

                    text: "Check request status"

                    visible: tokenDialog.result !== null
                        && tokenDialog.result.initializationState === "prepared"
                        && !!tokenDialog.result.requestId
                        && !tokenDialog.executionAttempt

                    enabled: visible
                        && tokenDialog.contextValid
                        && !root.backend.sendReviewBusy
                        && !root.backend.sendExecuteBusy
                        && !root.backend.sendCancelBusy

                    onClicked: root.backend.reconcileWalletReview(
                        Number(tokenDialog.result.requestId))
                }

                ColumnLayout {
                    Layout.fillWidth: true

                    readonly property var fee: tokenDialog.feeReview

                    visible: fee !== null
                    spacing: 6

                    // The complete fee review: every reviewed value, in native
                    // TestToken. Token names and supply are unverified metadata.
                    Text {
                        objectName: "tokenInitializationFeeSummary"
                        text: !parent.fee || !tokenDialog.result ? "" :
                            "Action · Initialize a holding of "
                                + (tokenDialog.result.name || "this token")
                                + " (name is unverified token metadata)"
                            + "\nToken definition · " + root.publicAddress(tokenDialog.result.definitionId || "")
                            + "\nToken program · " + root.publicAddress(tokenDialog.result.programId || "")
                                + " (matches your local trusted registry)"
                            + "\nHolding account · " + root.publicAddress(tokenDialog.result.accountId || "")
                            + "\nNetwork · " + root.sendNetworkLabel
                            + "\nFee paid in · " + root.tokenSymbol
                                + " (native), from the holding account"
                            + "\nFee payer · " + parent.fee.payer
                            + "\nToken amount moved · none (only the network fee is charged)"
                            + (tokenDialog.privateSource
                                ? "\nThis private account will permanently hold only this token. To hold a different token privately, create another private account." : "")
                            + "\n" + root.feeBreakdownText(parent.fee, "0", root.liveBalanceRaw)
                        color: root.primary
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Text {
                        objectName: "tokenInitializationPreviewNotice"
                        visible: tokenDialog.result !== null && !tokenDialog.reviewable
                            && (tokenDialog.result.executionSupported !== true
                                || !root.tokenInitializationReleased)
                        text: tokenDialog.privateSource && tokenDialog.result.holdingStatus === "not_initialized"
                            ? "Private holding initialization could not be verified for this token. Check the program and synchronize the private account."
                            : !root.tokenInitializationReleased
                            ? "Token holding initialization is not available yet."
                            : "Preview only. Nothing was signed for submission or sent. "
                              + "Submitting holding initialization is not available for this token."
                        color: root.secondary
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                    }

                    DialogActionButton {
                        id: confirmTokenAction
                        objectName: "confirmTokenInitializationButton"
                        Layout.fillWidth: true
                        visualRole: "primary"

                        text: "Confirm initialization"

                        enabled: parent.fee !== null
                            && tokenDialog.contextValid
                            && tokenDialog.result !== null
                            && tokenDialog.result.programVerified === true
                            && tokenDialog.result.executionSupported === true
                            && root.tokenInitializationReleased
                            // Confirm only the tip that was reviewed.
                            && !tokenDialog.tipChangedSinceReview
                            && root.backend.walletExecutionAvailable
                            && !root.backend.sendExecuteBusy
                            && !root.backend.sendReviewBusy
                            && !tokenDialog.executionAttempt

                        onClicked: {
                            tokenDialog.executionSequence += 1
                            tokenDialog.executionAttempt =
                                "token-" + Date.now() + "-"
                                + tokenDialog.executionSequence

                            root.backend.executeTokenInitialization(
                                tokenDialog.executionAttempt)
                        }
                    }

                    Text {
                        objectName: "tokenConfirmBlocker"
                        visible: !confirmTokenAction.enabled
                            && !tokenDialog.executionAttempt
                            && tokenDialog.result !== null
                            && tokenDialog.result.executionSupported === true
                        text: tokenDialog.tipChangedSinceReview
                            ? "The tip changed since the fee review. Review the fee again to confirm."
                            : "Transaction submission is unavailable."
                        color: root.secondary
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                    }
                }

                Text {
                    objectName: "tokenInitializationOutcome"
                    Layout.fillWidth: true

                    visible: !!tokenDialog.executionAttempt

                    text: {
                        var outcome = tokenDialog.executionOutcome

                        if (!outcome)
                            return root.backend.sendExecuteBusy
                                ? "Submitting initialization..."
                                : "Awaiting verified transaction outcome."

                        switch (outcome.state) {
                        case "submitted":
                            return "Initialization submitted. "
                                + "Inclusion is not yet verified."
                        case "refused":
                            return "Initialization refused."
                        case "rejected":
                            return "Transaction rejected."
                        case "indeterminate":
                            return "Transaction outcome unknown. "
                                + root.unknownOutcomeCodeText(outcome.code || "")
                        default:
                            return "Unable to verify transaction outcome."
                        }
                    }

                    color: root.primary
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                }

                Text {
                    Layout.fillWidth: true
                    visible: tokenDialog.executionOutcome !== null
                        && !!tokenDialog.executionOutcome.txHash

                    text: visible
                        ? tokenDialog.executionOutcome.txHash : ""

                    color: root.secondary
                    textFormat: Text.PlainText
                    wrapMode: Text.WrapAnywhere
                    font.pixelSize: 12
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    visible: tokenDialog.pendingInitializations.length > 0
                    spacing: 6

                    Text {
                        text: "Pending initializations"
                        color: root.primary
                        font.weight: Font.DemiBold
                    }

                    ListView {
                        objectName: "pendingTokenInitializationList"
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(
                            126, tokenDialog.pendingInitializations.length * 42)

                        clip: true
                        spacing: 4
                        model: tokenDialog.pendingInitializations

                        delegate: RowLayout {
                            required property var modelData

                            width: ListView.view.width
                            height: 38
                            spacing: 8

                            Text {
                                Layout.fillWidth: true
                                text: modelData.tokenDefinitionId
                                textFormat: Text.PlainText
                                elide: Text.ElideMiddle
                                color: root.secondary
                                font.pixelSize: 12
                            }

                            DialogActionButton {
                                text: "Inspect"
                                enabled: tokenDialog.contextValid
                                    && !tokenDialog.executionAttempt
                                    && !root.backend.sendCancelBusy
                                    && (!tokenDialog.result
                                        || !tokenDialog.result.initializationState)

                                onClicked: {
                                    tokenDefinitionInput.text =
                                        modelData.tokenDefinitionId
                                }
                            }

                            DialogActionButton {
                                text: "Cancel"
                                visualRole: "danger"
                                enabled: tokenDialog.contextValid
                                    && !root.backend.sendCancelBusy
                                    && !root.backend.sendReviewBusy
                                    && !root.backend.sendExecuteBusy
                                    && !root.backend.sendPreparedJson
                                    && (!tokenDialog.result
                                        || !tokenDialog.result.initializationState)

                                onClicked: {
                                    tokenDialog.cancellationRequested = true
                                    root.backend.cancelPendingTokenInitialization(
                                        Number(modelData.requestId))
                                }
                            }
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: tokenDialog.cancellationRequested

                    text: root.backend.sendCancelBusy
                        ? "Verifying cancellation..."
                        : root.backend.sendCancelError
                            || root.backend.sendCancelResult || ""

                    color: root.secondary
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                }

            }
          }

          ColumnLayout {
              id: receiveRequestStage
              objectName: "receiveRequestStage"
              Layout.fillWidth: true
              visible: tokenDialog.receiveLinkStage && !tokenDialog.compactLoading
              spacing: 10
              Text {
                  objectName: "tokenReceiveLinkUnavailable"
                  Layout.fillWidth: true
                  visible: !tokenDialog.receiveLinkReady
                  text: tokenDialog.receiveLinkUnavailableText()
                  wrapMode: Text.WordWrap
                  color: root.secondary
                  font.pixelSize: 12
              }
              Text {
                  objectName: "tokenReceiveLinkReadyStatus"
                  Layout.fillWidth: true
                  visible: tokenDialog.receiveLinkReady
                  text: tokenDialog.receiveLinkCopied ? "Copied to clipboard" : "Ready to share"
                  color: fieldTheme.success
                  font.pixelSize: 12
                  font.bold: true
              }
              Text {
                  Layout.fillWidth: true
                  visible: tokenDialog.receiveLinkReady
                  text: "Shares the initialization transaction and public fee payer with the sender. Claim incoming payments in Inbox."
                  color: fieldTheme.warning
                  font.pixelSize: 11
                  wrapMode: Text.WordWrap
              }

          }

          Text {
              id: foreignRecipientPausedNotice
              objectName: "foreignRecipientPausedNotice"
              Layout.fillWidth: true
              visible: tokenDialog.foreignRecipientPaused
              text: "The recipient history check reached its time limit. Resume checking to continue. Nothing has been signed or sent."
              color: root.secondary
              wrapMode: Text.WordWrap
          }
          // Footer: Close left, Track in Assets right; always visible.
          RowLayout {
            id: tokenFooter
            visible: !tokenDialog.compactLoading || tokenDialog.receiveLinkStage || tokenDialog.foreignRecipientChecking
            objectName: "tokenFooter"
            Layout.fillWidth: true
            spacing: 10

            Item { Layout.fillWidth: true; visible: tokenDialog.compactLoading }
            DialogActionButton {
                id: closeTokenAction
                objectName: "closeTokenButton"
                visualRole: "secondary"
                Layout.preferredWidth: tokenDialog.compactLoading ? Math.max(130, implicitWidth) : 100
                enabled: !root.backend.sendExecuteBusy
                text: tokenDialog.foreignRecipientChecking || tokenDialog.receiveLinkPreparing ? "Cancel check" : tokenDialog.addAddressStage ? "Cancel" : "Close"
                onClicked: tokenDialog.close()
            }

            Item { Layout.fillWidth: true; visible: !discoverTokenAction.visible }
            DialogActionButton {
                objectName: "resumeForeignRecipientCheck"
                Layout.fillWidth: true
                visualRole: "primary"
                visible: tokenDialog.foreignRecipientPaused
                enabled: visible && tokenDialog.contextValid && !root.backgroundSyncBusy && !root.privacyMode
                text: "Resume checking"
                onClicked: tokenDialog.prepareForeignRecipient()
            }
              DialogActionButton {
                  objectName: "copyTokenReceiveLinkButton"
                  Layout.fillWidth: true
                  visualRole: "primary"
                  visible: tokenDialog.receiveLinkStage && tokenDialog.receiveLinkReady && !tokenDialog.compactLoading
                  enabled: visible && tokenDialog.contextValid && !root.privacyMode
                  text: "Copy receive request"
                  onClicked: {
                      if (!tokenDialog.receiveLinkReady || !tokenDialog.contextValid || root.privacyMode) return
                      root.copyToClipboard(tokenDialog.result.receiveRequest)
                      tokenDialog.receiveLinkCopied = true
                  }
              }
              DialogActionButton {
                  objectName: "retryTokenReceiveLinkButton"
                  Layout.fillWidth: true
                  visualRole: "primary"
                  visible: tokenDialog.receiveLinkStage && !tokenDialog.compactLoading && !tokenDialog.receiveLinkReady && tokenDialog.initializedReceiveLink &&
                      tokenDialog.result.receiveLinkCode !== "token_receive_history_unsupported"
                  enabled: visible && tokenDialog.contextValid && !root.backgroundSyncBusy && !root.privacyMode
                  text: "Retry preparation"
                  onClicked: root.backend.loadTokenReceiveLink()
              }
            DialogActionButton {
                objectName: "copyAssociatedTokenAddress"
                Layout.fillWidth: true
                visualRole: "primary"
                visible: tokenDialog.receiveMode && !tokenDialog.privateSource && tokenDialog.receivePublicChoice === "associated" &&
                    tokenDialog.result && tokenDialog.result.programVerified === true && !root.privacyMode
                enabled: visible && tokenDialog.contextValid
                text: "Copy address"
                onClicked: root.copyToClipboard(root.base58FromAccountHex(tokenDialog.associatedHolding.holdingAccountId))
            }
            DialogActionButton {
                objectName: "copyDirectTokenAddress"
                Layout.fillWidth: true
                visualRole: "primary"
                visible: tokenDialog.receiveMode && !tokenDialog.privateSource && tokenDialog.receivePublicChoice === "direct" &&
                    tokenDialog.result && tokenDialog.result.programVerified === true && !root.privacyMode
                enabled: visible && tokenDialog.contextValid
                text: "Copy address"
                onClicked: root.copyToClipboard(root.base58FromAccountHex(tokenDialog.result.accountId))
            }
            DialogActionButton {
                id: discoverTokenAction
                objectName: "discoverTokenButton"
                Layout.fillWidth: true
                visualRole: "primary"
                visible: !tokenDialog.sendMode && !tokenDialog.receiveMode && !tokenDialog.addReady && !tokenDialog.queuedReceiveLink && !tokenDialog.receiveLinkStage
                enabled: visible && tokenDialog.contextValid && !root.backgroundSyncBusy
                    && tokenDefinitionInput.text.trim().length > 0 && !tokenDialog.executionAttempt
                    && (!tokenDialog.result || !tokenDialog.result.initializationState && tokenDialog.result.state !== "checking")
                text: "Inspect token"
                onClicked: root.backend.discoverToken(tokenDialog.accountId,tokenDefinitionInput.text.trim())
            }
            DialogActionButton {
                objectName: "continueReceivePayerDraftButton"
                Layout.fillWidth: true
                visualRole: "primary"
                visible: tokenDialog.queuedReceiveLink
                enabled: visible && tokenDialog.payerContinueAvailable
                text: tokenDialog.queuedReceiveLinkPayer
                    ? "Continue in " + root.activityNamedAccount(tokenDialog.queuedReceiveLinkPayer)
                    : "Continue in fee payer"
                onClicked: {
                    var h=tokenDialog.receiveLinkHandoff
                    tokenDialog.close()
                    Qt.callLater(function(){root.continueReceivePayerDraft(h)})
                }
            }

            DialogActionButton {
                objectName: "hideTrackedTokenButton"
                text: "Hide from Assets"
                visible: !tokenDialog.queuedReceiveLink && !!tokenDialog.trackedRecord && !tokenDialog.sendMode && !tokenDialog.receiveMode
                enabled: visible && root.accountControlsEnabled
                    && String(tokenDialog.trackedRecord.accountId).toLowerCase() === root.liveAccountId.toLowerCase()
                onClicked: {
                    var tracked = tokenDialog.trackedRecord
                    root.backend.removeTrackedAsset(tracked.accountId, tracked.zoneId, tracked.programId, tracked.definitionId)
                    tokenDialog.close()
                }
            }

            DialogActionButton {
                id: trackAssetAction
                objectName: "trackDiscoveredTokenButton"
                visualRole: "primary"
                text: "Track in Assets"
                visible: !tokenDialog.trackedRecord && !tokenDialog.sendMode && !tokenDialog.receiveMode && tokenDialog.result !== null
                    && tokenDialog.result.state === "ready"
                    && root.hasTokenHolding(tokenDialog.result)
                enabled: visible
                    && tokenDialog.contextValid
                    && !root.backend.sendExecuteBusy
                onClicked: root.backend.trackDiscoveredToken()
            }
          }
        }
        }
    }

    Popup {
        id: sendDialog
        objectName: "sendDialog"

        modal: !dashboardDetached
        dim: !dashboardDetached
        focus: !dashboardDetached
        opacity: dashboardDetached ? 0 : 1
        enabled: !dashboardDetached
        anchors.centerIn: parent
        width: Math.min(520, root.width - 40)
        height: Math.min(sendHeader.implicitHeight + sendContent.implicitHeight
                             + (sendFooter.visible ? sendFooter.implicitHeight : 0) + 32 + topPadding + bottomPadding,
                         Math.max(100, root.height - 40))
        padding: 24
        // Never dismissed while a confirmation is waiting for its outcome.
        closePolicy: dashboardDetached ? Popup.NoAutoClose : Popup.CloseOnEscape

        // Recipient named by public receive keys (another user's private
        // account) instead of an address.
        property bool foreignKeysMode: false
        // The recipient's PUBLIC receive keys, checked as Field Core checks
        // them (private_recipient_keys.h): a 32-byte nullifier public key and
        // a 1184-byte ML-KEM-768 viewing public key whose 768 12-bit
        // coefficients are all below 3329. {keys, problem}: exactly one set.
        readonly property var recipientKeysCheck: {
            if (!foreignKeysMode)
                return {keys: null, problem: ""}
            var lines = sendRecipientKeys.text.split("\n").map(function(line) {
                return line.trim()
            }).filter(function(line) { return line.length > 0 })
            if (!lines.length)
                return {keys: null, problem: ""}
            if (lines.length === 1)
                return {keys: null, problem: "Both receive keys are needed: the nullifier public key "
                    + "on the first line and the viewing public key on the second. Ask the recipient "
                    + "for the complete pair."}
            if (lines.length !== 2)
                return {keys: null, problem: "Paste exactly two lines: the nullifier public key, then "
                    + "the viewing public key. Nothing else."}
            if (!/^[0-9a-fA-F]{64}$/.test(lines[0]))
                return {keys: null, problem: "The first line must be the nullifier public key: "
                    + "64 hexadecimal characters (it has " + lines[0].length + ")."}
            if (!/^[0-9a-fA-F]+$/.test(lines[1]) || lines[1].length !== 2368)
                return {keys: null, problem: "The second line must be the viewing public key: "
                    + "2368 hexadecimal characters (it has " + lines[1].length
                    + "). It may have been cut off when copied."}
            if (/^0+$/.test(lines[0]) || /^0+$/.test(lines[1]))
                return {keys: null, problem: "These keys are all zeros, which no wallet derives. "
                    + "Ask the recipient for their receive keys again."}
            if (!root.wellFormedViewingPublicKey(lines[1]))
                return {keys: null, problem: "The viewing public key is not a valid key (it may have "
                    + "been altered or mistyped). Ask the recipient to share their receive keys again."}
            return {keys: {npk: lines[0].toLowerCase(), vpk: lines[1].toLowerCase()}, problem: ""}
        }
        readonly property var recipientKeys: recipientKeysCheck.keys
        // Field Core (or the local parse) refused the receive keys: back to
        // the input, where the refusal is shown. Nothing was prepared.
        function returnToKeysIfRefused() {
            if (resumedForeign || !foreignKeysMode || !root.backend || !root.backend.sendRecipientKeysError)
                return
            autoReviewPending = false
            autoReviewTimedOut = false
            preparationRequested = false
            reviewing = false
        }
        Connections {
            target: root.backend
            ignoreUnknownSignals: true
            function onSendRecipientKeysErrorChanged() { sendDialog.returnToKeysIfRefused() }
        }

        // One segment of a compact choice (recipient privacy, destination).
        component ChoiceButton: Button {
            id: choiceButton
            property bool chosen: false
            property string hint: ""
            enabled: !sendDialog.reviewing
            implicitHeight: 24
            leftPadding: 12
            rightPadding: 12
            topPadding: 0
            bottomPadding: 0
            hoverEnabled: true
            Accessible.name: text + (chosen ? ", selected" : "")
            ToolTip.visible: hovered && hint.length > 0
            ToolTip.text: hint
            background: Rectangle {
                radius: 6
                color: choiceButton.chosen ? fieldTheme.accentSoft
                    : choiceButton.hovered ? fieldTheme.hover : "transparent"
                border.width: choiceButton.chosen || choiceButton.activeFocus ? 1 : 0
                border.color: choiceButton.activeFocus ? fieldTheme.focus : fieldTheme.accentBorder
            }
            contentItem: Text {
                text: choiceButton.text
                textFormat: Text.PlainText
                color: !choiceButton.enabled ? fieldTheme.textMuted
                    : choiceButton.chosen ? fieldTheme.accent : fieldTheme.textSecondary
                font.pixelSize: 12
                font.weight: choiceButton.chosen ? Font.DemiBold : Font.Normal
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
        }

        // Send design contract (CK4 follow-up): recipient privacy and
        // destination are chosen independently; the route is never inferred
        // from an input format and never changes silently.
        property string recipientPrivacy: "public"    // public | private
        property string recipientOwner: "other"       // mine | other
        property bool requestsMode: false             // Drafts: wallet-origin saved transactions
        property bool resumedFromDrafts: false
        // A saved foreign-private request retains its key pair in Field Core.
        // Only the list's recipient identity and fingerprint enter the UI.
        property string resumedRecipientId: ""
        property string resumedRecipientFingerprint: ""
        property string resumedForeignRequestId: ""
        readonly property bool resumedForeign: resumedFromDrafts && resumedForeignRequestId.length > 0
        property bool returnToDraftsAfterClose: false
        property bool enteredDraftList: false
        function maybeShowEmptyDrafts() {
            if (!visible || !requestsMode || !enteredDraftList || recoveredPending.length || root.walletProgramDrafts.length ||
                    !root.backend || root.backend.sendRecoveryBusy || root.backend.sendCancelBusy ||
                    root.backend.sendRecoveryError || root.backgroundSyncBusy)
                return
            var source = accountId, kind = accountKind
            close()
            Qt.callLater(function() { root.openDraftsEntry(source, kind) })
        }
        onRecoveredPendingChanged: Qt.callLater(maybeShowEmptyDrafts)
        Connections {
            target: root.backend
            ignoreUnknownSignals: true
            function onSendRecoveryBusyChanged() { Qt.callLater(sendDialog.maybeShowEmptyDrafts) }
            function onSendCancelBusyChanged() { Qt.callLater(sendDialog.maybeShowEmptyDrafts) }
        }
        function setRecipientChoice(privacy, owner) {
            if (reviewing || (recipientPrivacy === privacy && recipientOwner === owner))
                return
            recipientPrivacy = privacy
            recipientOwner = owner
            foreignKeysMode = privacy === "private" && owner === "other"
            // A route change clears conflicting destination input.
            sendRecipient.text = ""
            sendRecipientKeys.text = ""
        }
        // The wallet's own accounts the user may send to for the chosen
        // privacy: same wallet and zone (the inventory), never the source.
        readonly property var eligibleOwnedAccounts: {
            if (!root.backend || !root.backend.accountsJson)
                return []
            try {
                var accounts = JSON.parse(root.backend.accountsJson)
                return accounts.filter(function(a) {
                    return a.accountKind === recipientPrivacy
                        && String(a.accountId).toLowerCase() !== accountId.toLowerCase()
                })
            } catch (error) {
                return []
            }
        }
        // The UI title of the route (design contract table).
        readonly property string routeTitle: {
            var fromPublic = accountKind !== "private"
            var toPrivate = recipientPrivacy === "private"
            var mine = recipientOwner === "mine"
            if (fromPublic && !toPrivate) return mine ? "Move publicly" : "Public send"
            if (fromPublic && toPrivate) return mine ? "Shield" : "Private payment"
            if (!fromPublic && toPrivate) return mine ? "Private transfer" : "Private payment"
            return mine ? "Deshield" : "Deshield to public"
        }
        // A destination that does not match the chosen privacy and ownership
        // is refused, never reclassified.
        readonly property string destinationMismatch: {
            if (adoptedFromRequest !== "")
                return ""
            if (recipientOwner === "other" && recipientPrivacy === "private"
                    && !root.foreignPrivateSendEnabled)
                return "Private payments to another wallet are not available in this build."
            if (recipientOwner === "other" && recipientPrivacy === "public"
                    && accountKind === "private" && !root.foreignDeshieldingEnabled)
                return "Deshielding to another wallet is not available in this build."
            if (!recipientValid || foreignKeysMode)
                return ""
            var owned = ownedPrivateRecipient || ownedPublicRecipient
            if (recipientOwner === "other" && owned)
                return "This is one of your accounts. Choose My account."
            if (recipientOwner === "mine" && !(recipientPrivacy === "private"
                    ? ownedPrivateRecipient : ownedPublicRecipient))
                return "Choose one of your " + recipientPrivacy + " accounts."
            return ""
        }

        // The privacy/destination choice an existing request (resumed or
        // adopted) already fixed; the route title follows it.
        function applyRouteOfKind(kind, destination) {
            var owned = false
            try {
                owned = JSON.parse(root.backend.accountsJson || "[]").some(function(a) {
                    return String(a.accountId).toLowerCase() === String(destination).toLowerCase()
                })
            } catch (error) {}
            recipientPrivacy = /_private_native_transfer$/.test(kind) ? "private" : "public"
            recipientOwner = /_foreign_/.test(kind) ? "other"
                : /_owned_/.test(kind) || kind === "private_to_public_native_transfer" ? "mine"
                : owned ? "mine" : "other"
        }
        function setRecipientKeysMode(keys) {
            setRecipientChoice(keys ? "private" : "public", "other")
        }
        // A refusal for these keys: the local check, or Field Core's own
        // (recipient_keys_invalid), shown at the input, never as a review failure.
        readonly property string recipientKeysError: !foreignKeysMode ? ""
            : recipientKeysCheck.problem.length ? recipientKeysCheck.problem
            : root.backend ? root.backend.sendRecipientKeysError || "" : ""

        // Set when this Send reviews an app's transfer proposal: the
        // proposal's request ID and the app's name. Recipient and amount are
        // then fixed to the proposal's terms.
        property string adoptedFromRequest: ""
        property string adoptedFromApp: ""

        // Correlates this dialog's confirmation with its asynchronous
        // outcome; outcomes for any other attempt are ignored.
        property string executeAttempt: ""
        property int executeCounter: 0

        readonly property var executeOutcome: {
            if (!executeAttempt.length || !root.backend || !root.backend.sendExecuteOutcome)
                return null
            try {
                var outcome = JSON.parse(root.backend.sendExecuteOutcome)
                if(!outcome || outcome.attempt!==executeAttempt || String(outcome.requestId)!==submissionRequestId)return null
                if(outcome.state==="submitted"&&!root.isTxHash(outcome.txHash || "")){
                    outcome.state="indeterminate";outcome.code="execution_indeterminate"
                }
                return outcome
            } catch (error) {
                return null
            }
        }

        readonly property bool executePending:
            executeAttempt.length > 0 && executeOutcome === null

        // Preserve the reviewed attempt until its response and journal entry
        // arrive. Only the visual dialog detaches; errors can return to review.
        property string submissionTerms: ""
        property string submissionRequestId: ""
        property bool submissionHandoffTimedOut: false
        readonly property bool executionSubmittedExact: !!executeOutcome && executeOutcome.state === "submitted"
            && String(executeOutcome.requestId) === submissionRequestId && root.isTxHash(executeOutcome.txHash || "")
            && !executeOutcome.code
        readonly property bool dashboardDetached: executePending || (executionSubmittedExact && !submissionHandoffTimedOut)
        function maybeFinishSubmissionHandoff() {
            if (!opened || !executionSubmittedExact || submissionHandoffTimedOut) return
            if (root.activityEntries.some(function(e){return String(e.requestId)===submissionRequestId
                    && e.txHash===executeOutcome.txHash && ["submitted","included","applied","reverted"].indexOf(e.outcome)>=0})) {
                close()
            }
        }
        onExecutionSubmittedExactChanged: if (executionSubmittedExact) Qt.callLater(maybeFinishSubmissionHandoff)
        Connections {
            target: root
            function onActivityEntriesChanged() { Qt.callLater(sendDialog.maybeFinishSubmissionHandoff) }
        }
        Timer {
            interval: 6000
            running: sendDialog.opened && sendDialog.executionSubmittedExact && !sendDialog.submissionHandoffTimedOut
            onTriggered: sendDialog.submissionHandoffTimedOut=true
        }

        // Submitted, rejected or unknown: the request is finished here and
        // can never be confirmed again from this dialog.
        readonly property bool executeFinished:
            executeOutcome !== null && executeOutcome.state !== "refused"

        // An indeterminate fee preview: possibly broadcast, never retried.
        readonly property string reviewIndeterminateCode: {
            var error = root.backend ? root.backend.sendReviewError || "" : ""
            var prefix = "review: indeterminate: "
            return preparationRequested && error.indexOf(prefix) === 0
                ? error.substring(prefix.length) : ""
        }

        // A dispatched fee preview without a verified answer. Until the core
        // journal shows the request Pending it is an unknown outcome: no
        // review, confirmation, retry or cancellation is offered.
        readonly property var reviewUnresolved: {
            if (!root.backend || !root.backend.sendReviewUnresolvedJson)
                return null
            try {
                var value = JSON.parse(root.backend.sendReviewUnresolvedJson)
                return value && typeof value.state === "string" ? value : null
            } catch (error) {
                return null
            }
        }

        readonly property bool reviewBlocked:
            reviewUnresolved !== null
            && reviewUnresolved.state !== "restored"
            && reviewUnresolved.state !== "ineligible"

        function requestReviewBlocked(requestId) {
            return reviewBlocked && String(reviewUnresolved.requestId) === String(requestId)
        }

        readonly property string reviewUnresolvedText: {
            if (!reviewUnresolved)
                return ""
            var id = reviewUnresolved.requestId
            switch (reviewUnresolved.state) {
            case "checking":
                return "Unknown outcome · The fee preview for request " + id
                    + " returned no verifiable answer. Checking the wallet's records…"
            case "unresolved":
                return "Unknown outcome · The fee preview for request " + id
                    + " returned no verifiable answer, and the wallet's records could not be read."
                    + " It cannot be reviewed, confirmed or cancelled until they confirm it was not sent."
            case "executing":
                return "Unknown outcome · Request " + id + " is still being processed by the wallet."
                    + " It cannot be reviewed, confirmed or cancelled yet."
            case "indeterminate":
                return "Unknown outcome · The wallet recorded request " + id
                    + " as possibly sent. Do not resend. It cannot be retried or cancelled; check Activity."
            case "closed":
                return "Request " + id + " is no longer pending. Check Activity. Do not resend."
            case "ineligible":
                return "The wallet's records show request " + id
                    + " was not sent, but it no longer matches this transfer. Prepare it again."
            case "restored":
                return "The wallet's records show the fee preview for request " + id
                    + " sent nothing. Review the fee again before confirming."
            }
            return ""
        }

        readonly property string reviewRefusalText: {
            var error = root.backend ? root.backend.sendReviewError || "" : ""
            if (!error.length || reviewIndeterminateCode.length)
                return ""
            var prefix = "review: "
            var code = error.indexOf(prefix) === 0 ? error.substring(prefix.length) : ""
            return /^[a-z_]+$/.test(code) ? root.executionCodeText(code, publicUnsignedRoute) : error
        }

        property string accountId: ""
        property string accountKind: ""
        property bool reviewing: false

        property bool preparationRequested: false
        property bool autoReviewPending: false
        property bool autoReviewSawBusy: false
        property string autoReviewPreviousPrepared: ""
        property string autoReviewResumeId: ""
        property string autoReviewStorage: ""
        property string autoReviewAmount: ""

        function armAutomaticReview(resumeId) {
            // Public Send waits for the maximum fee the user approves; the
            // review is then requested explicitly (main's unsigned review).
            if (expectedTransferKind === "public_native_transfer")
                return  // Public Send Check fee is always explicit.
            autoReviewPreviousPrepared = root.backend.sendPreparedJson || ""
            autoReviewResumeId = resumeId
            autoReviewStorage = root.backend.storagePath
            autoReviewAmount = amountBaseUnits
            autoReviewSawBusy = false
            autoReviewTimedOut = false
            autoReviewPending = true
        }

        readonly property bool canReviewFee:
            visible && reviewing && !!root.backend && !root.privacyMode
            && !root.backgroundSyncBusy
            && preparedTransaction !== null && !preparing
            && (!preparedTransaction.destinationInitialKey || root.externalFirstCreditAvailable)
            && tipBaseUnits.length > 0 && !reviewBlocked
            && (!shieldFeeRoute || shieldingBufferValue.length > 0)
            && (!publicUnsignedRoute || (sendMaxFee.text.trim().length
                ? maximumFeeValue.length > 0 : shieldingBufferValue.length > 0))
            && !reviewIndeterminateCode.length && !feeReviewBusy
            && !executePending && !executeFinished && !root.backend.sendExecuteBusy
            && root.walletState === "open"
            && accountId.toLowerCase() === root.liveAccountId.toLowerCase()
            && (!autoReviewTimedOut || (root.backend.storagePath === autoReviewStorage
                && (autoReviewSawBusy || root.backend.sendPreparedJson !== autoReviewPreviousPrepared)
                && (!autoReviewResumeId.length || String(preparedTransaction.requestId) === autoReviewResumeId)
                && root.le16ToDecimal(preparedTransaction.amountLe16Hex) === autoReviewAmount
                && amountBaseUnits === autoReviewAmount))

        function requestFeeReview() {
            if (!canReviewFee)
                return
            var id = Number(preparedTransaction.requestId)
            if (!Number.isSafeInteger(id) || id <= 0)
                return
            autoReviewPending = false
            autoReviewTimedOut = false
            if (executeOutcome && executeOutcome.state === "refused")
                executeAttempt = ""
            if (publicUnsignedRoute)
                root.backend.reviewWalletSendWithMaximum(id, maximumFeeValue.length
                    ? maximumFeeValue : "buffer:" + shieldingBufferValue)
            else if (shieldFeeRoute)
                root.backend.reviewWalletSendWithBuffer(id, Number(shieldingBufferValue))
            else
                root.backend.reviewWalletSendWithTip(id, tipBaseUnits)
        }

        // The verified response must belong to this preparation, not a
        // previously cached request. A resume also pins the exact request ID.
        readonly property bool freshAutomaticReview:
            autoReviewPending && canReviewFee
            && root.backend.storagePath === autoReviewStorage
            && (autoReviewSawBusy || root.backend.sendPreparedJson !== autoReviewPreviousPrepared)
            && (!autoReviewResumeId.length || String(preparedTransaction.requestId) === autoReviewResumeId)
            && root.le16ToDecimal(preparedTransaction.amountLe16Hex) === autoReviewAmount
            && amountBaseUnits === autoReviewAmount

        // Only an explicit Continue or Resume arms this one-shot review.
        Timer {
            interval: 1
            repeat: false
            running: sendDialog.freshAutomaticReview
            onTriggered: {
                if (sendDialog.freshAutomaticReview)
                    sendDialog.requestFeeReview()
            }
        }
        onPreparingChanged: {
            if (autoReviewPending && preparing)
                autoReviewSawBusy = true
        }
        onAutoReviewPendingChanged: {
            if (!autoReviewPending)
                autoReviewDeadline.stop()
            else
                autoReviewDeadline.restart()
        }
        // UI fallback only: never repeats preparation or a fee request.
        Timer {
            id: autoReviewDeadline
            // Matches the backend's own review timeout (+5 s): a private
            // sender's dry run runs the circuit unproven and may take minutes.
            interval: sendDialog.accountKind === "private" ? 905000 : 125000
            repeat: false
            onTriggered: {
                sendDialog.autoReviewPending = false
                sendDialog.autoReviewTimedOut = true
            }
        }
        property bool autoReviewTimedOut: false
        onPreparationErrorChanged: {
            if (preparationError.length)
                autoReviewPending = false
        }
        onReviewBlockedChanged: {
            if (reviewBlocked)
                autoReviewPending = false
        }

        readonly property bool preparing:
            !!(root.backend && root.backend.sendBusy)

        // In Basecamp the backend is a remote replica: a prepare or resume
        // call returns before the backend has run, so the error of an EARLIER
        // attempt is still visible right after the call. That stale error
        // must not count for the new attempt (acceptance ck2: it cancelled
        // the automatic fee review, leaving "Review fee" with no terms). It
        // is ignored until the backend reports any change of its error (it
        // clears it when a preparation starts, and clears then sets it when
        // it refuses one) or starts working.
        property string staleSendError: ""
        function beginPreparationAttempt() {
            staleSendError = root.backend ? root.backend.sendError || "" : ""
            preparationRequested = true
        }
        Connections {
            target: root.backend
            ignoreUnknownSignals: true
            function onSendErrorChanged() { sendDialog.staleSendError = "" }
            function onSendBusyChanged() {
                if (root.backend.sendBusy)
                    sendDialog.staleSendError = ""
            }
        }
        readonly property string preparationError: {
            if (!preparationRequested || !root.backend)
                return ""
            var error = root.backend.sendError || ""
            return staleSendError.length && error === staleSendError ? "" : error
        }

        readonly property var preparedTransaction: {
            if (!preparationRequested || !root.backend
                    || !root.backend.sendPreparedJson
                    || preparing || preparationError.length)
                return null

            try {
                var result = JSON.parse(root.backend.sendPreparedJson)
                return result.status === "pending"
                    && result.signingSource === "software"
                    && result.kind === expectedTransferKind
                    && result.accountId === accountId.toLowerCase()
                    && (!resumedForeign || (result.resumed === true
                        && String(result.requestId) === resumedForeignRequestId
                        && root.foreignPrivateSendEnabled
                        && /^[0-9a-f]{16}$/.test(resumedRecipientFingerprint)
                        && result.recipientKeysFingerprint === resumedRecipientFingerprint
                        && result.recipientReceipt
                        && result.recipientReceipt.receipt === "pending_recipient_receive"
                        && root.le16ToDecimal(result.amountLe16Hex) === amountBaseUnits))
                    && recipientAccountId.length === 64
                    && result.destinationAccountId === recipientAccountId
                    && (result.destinationInitialKey || "") === initialKeyText
                    ? result : null
            } catch (error) {
                return null
            }
        }


        // Dry-run fee review for the prepared request (gate 4). Nothing is
        // signed for submission or broadcast while reviewing.
        readonly property var feeReview: {
            if (!preparedTransaction || !root.backend
                    || !root.backend.sendFeeReviewJson)
                return null
            try {
                var review = JSON.parse(root.backend.sendFeeReviewJson)
                if (review.requestId !== preparedTransaction.requestId)
                    return null
                // Public Send: only the unsigned review at exactly the
                // maximum entered; a signing preview is never accepted.
                if (publicUnsignedRoute) {
                    if (maximumFeeValue.length) {
                        if (review.limitChosenBy !== "network_exact" || review.estimateUnavailable !== false
                                || review.maxCharge !== maximumFeeValue)
                            return null
                    } else if (sendMaxFee.text.trim().length || review.limitChosenBy !== "network_buffer"
                               || review.estimateUnavailable !== false || review.bufferPercent !== shieldingBufferValue)
                        return null
                }
                if (shieldFeeRoute && review.bufferPercent !== shieldingBufferValue)
                    return null
                return review
            } catch (error) {
                return null
            }
        }

        onFeeReviewChanged: {
            if (feeReview !== null && preparedTransaction)
                feeReviewedRequestId = String(preparedTransaction.requestId)
            if (visible && feeReview !== null)
                root.refreshExecutionAvailability()
        }

        readonly property bool feeReviewBusy:
            !!(root.backend && root.backend.sendReviewBusy)

        // Presentation only: a compact progress view replaces the review
        // while preparation or an unsigned quote is in flight. Never hide
        // an unresolved outcome or error behind the spinner.
        readonly property bool feeCalculating: reviewing && !executePending && !executeFinished
            && !reviewBlocked && !reviewIndeterminateCode.length && !preparationError.length
            && (preparing || autoReviewPending || feeReviewBusy)

        // The tip the user chose, in base units ("0" when empty, "" when
        // invalid). Part of the reviewed fee: a different tip needs a new
        // review before confirmation.
        readonly property string tipBaseUnits: "0"

        property bool advancedReviewOpen: false

        readonly property bool shieldFeeRoute: !!preparedTransaction &&
            (preparedTransaction.kind === "public_to_owned_private_native_transfer" ||
             preparedTransaction.kind === "public_to_foreign_private_native_transfer")
        readonly property string shieldingBufferValue: {
            const value = shieldingBuffer.text.trim()
            if (!/^(0|[1-9][0-9]*)$/.test(value) || Number(value) > 4294967295)
                return ""
            return value
        }

        // Public Send (main): reviewed without signing at the user's maximum.
        readonly property bool publicUnsignedRoute:
            !!preparedTransaction && preparedTransaction.kind === "public_native_transfer"
        // Canonical maximum fee in base units, entered in TestToken; "" when invalid.
        readonly property string maximumFeeValue: {
            var value = root.tokensToBaseUnits(sendMaxFee.text)
            if (!/^[1-9][0-9]*$/.test(value))
                return ""
            var maximum = "340282366920938463463374607431768211455"
            if (value.length > maximum.length
                    || (value.length === maximum.length && value > maximum))
                return ""
            return value
        }
        // An invalid tip ("") never matches the reviewed one.
        readonly property bool tipChangedSinceReview:
            !!feeReview && feeReview.tip !== tipBaseUnits

        // The request for which a fee review was received in this dialog.
        // Until then the action is "Review fee", never "Review fee again".
        property string feeReviewedRequestId: ""
        readonly property bool feeEverReviewed: !!preparedTransaction
            && feeReviewedRequestId === String(preparedTransaction.requestId)

        // Exact: amount from the prepared request plus the reviewed maximum fee.

        readonly property bool privateFeeReview:
            !!feeReview && (feeReview.kind === "private")

        readonly property string maximumDebit:
            feeReview && preparedTransaction && preparedTransaction.amountLe16Hex
                ? root.addDecimal(root.le16ToDecimal(preparedTransaction.amountLe16Hex),
                                  feeReview.maxCharge)
                : ""

        // Every value shown before confirmation; empty until a valid review
        // for the prepared request exists.
        readonly property string confirmationSummary: {
            if (!feeReview || !preparedTransaction || !maximumDebit.length)
                return ""
            var foreignPrivate = preparedTransaction.kind === "public_to_foreign_private_native_transfer"
                || preparedTransaction.kind === "private_to_foreign_private_native_transfer"
            return (preparedTransaction.kind === "private_to_public_native_transfer"
                    || preparedTransaction.kind === "private_to_foreign_public_native_transfer"
                    ? "Leaving private state · The recipient address and the amount become"
                      + " public on chain once this is sent.\n"
                    : "")
                + (foreignPrivate
                    ? "Recipient · another user's private account (receive keys "
                      + (preparedTransaction.recipientKeysFingerprint || "?") + ")"
                      + "\nRecipient identified by · nullifier and viewing public keys"
                      + "\nRecipient receipt · their wallet must receive it; Field shows it as pending"
                    : "Recipient · " + root.publicAddress(preparedTransaction.destinationAccountId)
                      + (preparedTransaction.kind === "private_to_foreign_public_native_transfer"
                          ? " (another user's account)" : "")
                      + "\nRecipient identified by · " + (preparedTransaction.destinationInitialKey
                          ? "initial public key (first credit) " + preparedTransaction.destinationInitialKey
                          : "address"))
                + "\nNetwork · " + root.sendNetworkLabel
                + "\nFee payer · " + root.reviewedFeePayerLabel(feeReview.payer, preparedTransaction.accountId,
                    privateFeeReview ? "private" : "public")
                    + (privateFeeReview ? " (private reserve)" : "")
                + "\n" + root.feeBreakdownText(
                    feeReview, root.le16ToDecimal(preparedTransaction.amountLe16Hex),
                    root.liveBalanceRaw)
        }

        // Presentation only: the authoritative review and approval digest are
        // unchanged. Default review shows the amounts the user approves; full
        // addresses, fee components and detailed explanations stay Advanced-only.
        readonly property string compactRecipient: {
            var id = preparedTransaction ? preparedTransaction.destinationAccountId : recipientAccountId
            if (foreignKeysMode)
                return "External private · receive keys "
                    + (preparedTransaction && preparedTransaction.recipientKeysFingerprint
                        || resumedRecipientFingerprint || id.slice(0, 16))
            var owned = root.accounts.find(function(account) {
                return String(account.accountId).toLowerCase() === String(id).toLowerCase()
            })
            if (owned)
                return root.transactionAccountLabel(id, owned.accountKind)
            return "External public · " + root.shortAccount(root.transactionDisplayAddress(id))
        }

        readonly property string compactRouteWarning: {
            if (foreignKeysMode)
                return "Recipient must receive this payment; Field cannot verify receipt."
            if (deshieldingTransfer || foreignDeshieldingTransfer)
                return "Recipient address and amount become public."
            if (initialKeyText.length)
                return "First credit · initial public key provided (see Advanced)."
            return ""
        }

        readonly property var compactReviewLines: {
            if (!feeReview || !preparedTransaction || !maximumDebit.length)
                return []
            var amount = root.le16ToDecimal(preparedTransaction.amountLe16Hex)
            var lines = ["Transaction amount · " + root.formatBaseUnits(amount),
                "To · " + compactRecipient,
                "Network · " + root.compactNetworkLabel,
                "Fee payer · " + root.reviewedFeePayerLabel(feeReview.payer,
                    preparedTransaction.accountId, privateFeeReview ? "private" : "public")]
            if (feeReview.estimateUnavailable === true)
                lines.push("Estimated network fee · Not available")
            else {
                lines.push("Estimated network fee · " + root.formatBaseUnits(feeReview.feeAtHead))
                lines.push("Total estimated debit · " + root.formatBaseUnits(root.addDecimal(amount, feeReview.feeAtHead)))
            }
            if (privateFeeReview) {
                lines.push("Reviewed reserve · " + root.formatBaseUnits(feeReview.maxCharge))
                lines.push("Amount plus reserve · " + root.formatBaseUnits(maximumDebit))
                lines.push("Maximum debit · not enforceable for private fees")
                lines.push("Fee can change. A changed reserve before submission requires a new review.")
            } else {
                lines.push("Maximum debit · " + root.formatBaseUnits(maximumDebit))
                if (root.isDecimalString(feeReview.nextReserveCeiling || "")
                        && root.compareDecimal(feeReview.maxCharge, feeReview.nextReserveCeiling) < 0)
                    lines.push("Maximum may not cover the next-block fee rise.")
                else if (feeReview.nextReserveCeilingUnavailable === true)
                    lines.push("Next-block fee coverage unknown.")
            }
            if (compactRouteWarning.length)
                lines.push(compactRouteWarning)
            return lines
        }

        // Explicit confirmation is offered only for a wallet-owned,
        // software-signed public transfer with a valid review of this exact
        // request, while the core reports both execution gates open.
        readonly property bool canConfirm:
            !!root.backend && !root.backgroundSyncBusy && !root.statusCheckPending
            && root.executionRouteSupported(
                "wallet", accountKind,
                preparedTransaction ? preparedTransaction.signingSource : "")
            && preparedTransaction !== null
            && (!preparedTransaction.destinationInitialKey ||
                root.externalFirstCreditAvailable)
            && ((accountKind === "public"
                    && (preparedTransaction.kind === "public_native_transfer"
                        || (preparedTransaction.kind === "public_to_owned_private_native_transfer"
                            && ownedPrivateRecipient
                            && root.shieldingSubmissionEnabled)))
                || (accountKind === "private"
                    && preparedTransaction.kind === "private_to_owned_private_native_transfer"
                    && ownedPrivateRecipient
                    && root.privateTransferSubmissionEnabled)
                || (accountKind === "private"
                    && preparedTransaction.kind === "private_to_public_native_transfer"
                    && deshieldingTransfer
                    && root.deshieldingSubmissionEnabled)
                || (foreignKeysMode && root.foreignPrivateSendEnabled
                    && !preparedTransaction.destinationInitialKey
                    && preparedTransaction.recipientReceipt
                    && preparedTransaction.recipientReceipt.receipt === "pending_recipient_receive"
                    && preparedTransaction.kind === (accountKind === "private"
                        ? "private_to_foreign_private_native_transfer"
                        : "public_to_foreign_private_native_transfer"))
                || (accountKind === "private"
                    && preparedTransaction.kind === "private_to_foreign_public_native_transfer"
                    && foreignDeshieldingTransfer
                    && root.foreignDeshieldingEnabled))
            && feeReview !== null
            // Private-sender routes' fee is private (in-proof); others are public.
            && feeReview.kind === (accountKind === "private" ? "private" : "public")
            // Confirm only the tip that was reviewed.
            && !tipChangedSinceReview
            && !autoReviewPending
            && !autoReviewTimedOut
            && !reviewIndeterminateCode.length
            && confirmationSummary.length > 0
            && !executePending
            && !executeFinished
            && !reviewBlocked
            && !feeReviewBusy
            && !root.backend.sendExecuteBusy
            && !root.executionUnsafe
            && !root.syncIncomplete
            && root.walletState === "open"
            && accountId.toLowerCase() === root.liveAccountId.toLowerCase()

        function confirmExecution() {
            if (!canConfirm)
                return
            var id = Number(preparedTransaction.requestId)
            if (!Number.isSafeInteger(id) || id <= 0)
                return
            submissionHandoffTimedOut=false
            submissionRequestId=String(id)
            submissionTerms=routeTitle + " · " + root.formatBaseUnits(root.le16ToDecimal(preparedTransaction.amountLe16Hex))
                + " · From " + root.transactionAccountLabel(accountId,accountKind) + " → "
                + (foreignKeysMode ? "Another private wallet" : root.transactionAccountLabel(preparedTransaction.destinationAccountId,recipientPrivacy))
            executeCounter += 1
            executeAttempt = "send-" + Date.now() + "-" + executeCounter
            // The prepared JSON is cleared once the request is attempted; the
            // route stays known for the recipient-side text.
            preparedKindAtExecution = preparedTransaction.kind
            root.backend.executeWalletSend(executeAttempt, id)
        }
        property string preparedKindAtExecution: ""

        readonly property string executeOutcomeText: {
            if (executePending)
                return "Sending… Keep Field Wallet open until the outcome is known."
            if (!executeOutcome)
                return ""
            var o = executeOutcome
            switch (o.state) {
            case "submitted":
                return "Submitted to the sequencer · Request " + o.requestId
                    + ". Not yet confirmed on chain; track it in Activity."
                    + (o.code === "persistence_failed"
                        ? " The wallet could not save this result. Do not resend." : "")
                    + (o.code === "submitted_fee_differs"
                        ? " The fee LEZ declared at submission differs from your review ("
                          + (o.reason || "fee changed") + "). It was sent; do not resend."
                        : "")
            case "rejected":
                return "Rejected · Request " + o.requestId + ". " + root.executionCodeText(o.code)
            case "indeterminate":
                return "Unknown outcome · Request " + o.requestId + ". "
                    + root.unknownOutcomeCodeText(o.code)
                    + " It cannot be retried or cancelled; check its status in Activity."
            }
            return "Not sent. " + root.executionCodeText(o.code, publicUnsignedRoute)
        }

        readonly property var recoveredPending: {
            if (!root.backend ||
                !root.backend.sendPendingTransactionsJson)
                return []

            try {
                var all = JSON.parse(
                    root.backend.sendPendingTransactionsJson)
                if (!Array.isArray(all))
                    return []
                return all.filter(function(request) {
                    return request.accountId === accountId.toLowerCase()
                        && request.status === "pending"
                })
            } catch (error) {
                return []
            }
        }

        // Internal lowercase hex of the typed recipient (hex or Base58).
        readonly property string recipientAccountId: foreignKeysMode
            ? (resumedForeign ? resumedRecipientId : (recipientKeys ? recipientKeys.npk : ""))
            : root.accountIdFromAddress(sendRecipient.text)

        readonly property bool recipientValid:
            recipientAccountId.length === 64

        readonly property bool ownedPrivateRecipient: {
            if (!recipientValid || !root.backend || !root.backend.accountsJson)
                return false
            try {
                var accounts = JSON.parse(root.backend.accountsJson)
                return Array.isArray(accounts) && accounts.some(function(account) {
                    return account.accountId === recipientAccountId
                        && account.accountKind === "private"
                })
            } catch (error) {
                return false
            }
        }

        // Another public account of this wallet (never the sender).
        readonly property bool ownedPublicRecipient: {
            if (!recipientValid || !root.backend || !root.backend.accountsJson
                    || recipientAccountId === accountId.toLowerCase())
                return false
            try {
                var accounts = JSON.parse(root.backend.accountsJson)
                return Array.isArray(accounts) && accounts.some(function(account) {
                    return account.accountId === recipientAccountId
                        && account.accountKind === "public"
                })
            } catch (error) {
                return false
            }
        }

        // Deshielding: a private sender paying one of its own public accounts.
        readonly property bool deshieldingTransfer:
            accountKind === "private" && ownedPublicRecipient && !ownedPrivateRecipient

        // Deshielding to another user's public account (not in this wallet);
        // Field Core requires it to exist on chain already.
        readonly property bool foreignDeshieldingTransfer:
            root.foreignDeshieldingEnabled
            && !foreignKeysMode && accountKind === "private" && recipientValid
            && !ownedPrivateRecipient && !ownedPublicRecipient
            && recipientAccountId !== accountId.toLowerCase()

        readonly property string expectedTransferKind: foreignKeysMode
            ? (accountKind === "private" ? "private_to_foreign_private_native_transfer"
                                         : "public_to_foreign_private_native_transfer")
            : foreignDeshieldingTransfer
            ? "private_to_foreign_public_native_transfer"
            : deshieldingTransfer
            ? "private_to_public_native_transfer"
            : accountKind === "private"
            ? "private_to_owned_private_native_transfer"
            : ownedPrivateRecipient
            ? "public_to_owned_private_native_transfer"
            : "public_native_transfer"


        // Optional first-credit key: empty, or canonical 66 lowercase hex
        // (the backend verifies it derives the recipient).
        readonly property string initialKeyText: sendInitialKey.text.trim()
        readonly property bool initialKeyValid:
            initialKeyText.length === 0 ||
            (root.externalFirstCreditAvailable &&
                !ownedPrivateRecipient && accountKind !== "private"
                && /^[0-9a-f]{66}$/.test(initialKeyText))

        // Recipient guidance (never a gate): asked once per normalized
        // recipient, shown only for that recipient and the open wallet.
        onRecipientAccountIdChanged: {
            if (!foreignKeysMode && recipientAccountId.length === 64 && accountKind === "public"
                    && !ownedPrivateRecipient
                    && root.backend && root.backend.refreshRecipientReadiness)
                root.backend.refreshRecipientReadiness(recipientAccountId)
        }
        readonly property var recipientReadiness: {
            if (!root.backend || !root.backend.recipientReadinessJson
                    || recipientAccountId.length !== 64)
                return null
            try {
                var value = JSON.parse(root.backend.recipientReadinessJson)
                return value.recipient === recipientAccountId
                    && value.storagePath === root.backend.storagePath
                    && ["checking", "ready", "unable_to_verify"].indexOf(value.state) >= 0
                    ? value : null
            } catch (error) {
                return null
            }
        }
        readonly property string recipientGuidance: {
            if (foreignKeysMode)
                return recipientKeys
                    ? "Another user's private account. Their wallet must receive this payment; "
                      + "Field will show it as pending and cannot see when they do."
                    : "Paste the recipient's receive keys: two lines, the nullifier public key "
                      + "and the viewing public key, as `wallet account show-keys` prints them."
            if (foreignDeshieldingTransfer)
                return root.foreignDeshieldingEnabled
                    ? "Another user's public account. It must already exist on chain; "
                      + "the recipient address and the amount become public."
                    : "A private account can send only to another account in this wallet."
            if (ownedPrivateRecipient && accountKind === "private")
                return "Transfer between your own private accounts. Review the fee reserve."
            if (deshieldingTransfer)
                return "Move funds to your own public account. "
                    + "The recipient address and the amount become public. "
                    + "The fee is paid privately from this account."
            if (accountKind === "private")
                return "A private account can send only to another account in this wallet."
            if (ownedPrivateRecipient)
                return "Shield funds into your own private account. Review the fee before confirming."
            var r = recipientReadiness
            if (!r)
                return ""
            if (r.state === "checking")
                return "Checking the recipient…"
            if (r.state === "ready")
                return ""
            if (r.owned === true)
                return "This recipient is an account in this wallet, so LEZ Core attaches its "
                    + "initial-key evidence for a first credit. The fee review and final check "
                    + "still decide whether it can be sent."
            if (!root.externalFirstCreditAvailable)
                return "This external recipient could not be verified on chain. "
                    + "External first credits require a newer supported LEZ Core."
            return "Field could not confirm this recipient on chain. If it has never received "
                + "funds, add its initial public key below to send a first credit. The fee "
                + "review shows whether this transfer would be refused."
        }

        // Base units of the typed token amount ("" when malformed or with
        // more than tokenDecimals fractional digits).
        readonly property string amountBaseUnits: root.tokensToBaseUnits(sendAmount.text)

        readonly property bool amountValid: {
            var value = amountBaseUnits

            if (!/^[0-9]+$/.test(value))
                return false

            value = value.replace(/^0+/, "")

            if (value.length === 0)
                return false

            var maximum = "340282366920938463463374607431768211455"

            if (value.length > maximum.length)
                return false

            if (value.length === maximum.length && value > maximum)
                return false

            return true
        }

        // Do not inherit a previous dialog's scroll offset, or leave the
        // user at the bottom of Compose when entering Review.
        function resetSendScroll() {
            var flick = sendScroll.contentItem
            if (flick)
                flick.contentY = flick.originY
        }
        onOpened: resetSendScroll()
        onExecutePendingChanged: if (executePending && visible) Qt.callLater(resetSendScroll)
        onFeeCalculatingChanged: if (visible) Qt.callLater(resetSendScroll)
        onReviewingChanged: {
            if (reviewing && visible)
                resetSendScroll()
        }

        onClosed: {
            var previousAccount = accountId
            var previousKind = accountKind
            var reopenDrafts = returnToDraftsAfterClose
                && root.liveAccountId === previousAccount && root.walletState === "open"
            returnToDraftsAfterClose = false
            resumedFromDrafts = false
            resumedRecipientId = ""
            resumedRecipientFingerprint = ""
            resumedForeignRequestId = ""
            enteredDraftList = false
            autoReviewPending = false
            autoReviewTimedOut = false
            reviewing = false
            preparationRequested = false
            recipientPrivacy = "public"
            recipientOwner = "other"
            requestsMode = false
            staleSendError = ""
            feeReviewedRequestId = ""
            preparedKindAtExecution = ""
            executeAttempt = ""
            submissionTerms = ""
            submissionRequestId = ""
            submissionHandoffTimedOut = false
            adoptedFromRequest = ""
            adoptedFromApp = ""
            foreignKeysMode = false
            sendRecipientKeys.text = ""
            accountId = ""
            accountKind = ""
            sendRecipient.text = ""
            sendAmount.text = ""
            advancedReviewOpen = false
            shieldingBuffer.text = "10"
            sendTip.text = ""
            sendMaxFee.text = ""
            sendInitialKey.text = ""
            if (reopenDrafts)
                Qt.callLater(function() { root.openDraftsEntry(previousAccount, previousKind) })
        }

        background: Rectangle {
            color: fieldTheme.dialog
            radius: 16
            border.color: root.line
        }

        contentItem: Item {
          // A layout directly as a Popup's contentItem crashes Qt 6.4 on
          // resize; the wrapper item keeps it a plain child.
          implicitWidth: tokenDialogColumn.implicitWidth
          implicitHeight: tokenDialogColumn.implicitHeight
        ColumnLayout {
          id: tokenDialogColumn
          anchors.fill: parent
          spacing: 16

          DialogHeader {
              Layout.fillWidth: true
            id: sendHeader
            objectName: "sendHeader"
            title: sendDialog.executeFinished ? sendDialog.routeTitle + " · result"
                : sendDialog.executePending ? sendDialog.routeTitle + " · sending"
                : sendDialog.feeCalculating ? sendDialog.routeTitle + " · "
                    + (sendDialog.preparing && !sendDialog.autoReviewPending ? "preparing" : "calculating fee")
                : sendDialog.reviewing ? "Review · " + sendDialog.routeTitle
                : sendDialog.requestsMode ? "Drafts" : "Send"
          }

          Text {
              Layout.fillWidth: true
              objectName: "sendSyncWaiting"
              visible: !sendDialog.executePending && !sendDialog.feeCalculating
                  && (root.backgroundSyncBusy || (root.statusCheckPending && !root.submissionEnabled))
              text: root.backgroundSyncBusy
                    ? "Private state is syncing. You can enter transaction details while waiting; fee checks resume when sync finishes."
                    : "Checking network and signing availability…"
              color: root.secondary
              wrapMode: Text.Wrap
          }

          ScrollView {
            id: sendScroll
            objectName: "sendScroll"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: sendContent.implicitHeight
            Layout.minimumHeight: (sendDialog.executePending || sendDialog.feeCalculating)
                ? Math.min(sendContent.implicitHeight, Math.max(0, sendDialog.availableHeight - sendHeader.implicitHeight - 32)) : 0
            clip: true
            contentWidth: availableWidth
            contentHeight: sendContent.implicitHeight
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ScrollBar.vertical.policy: ScrollBar.AsNeeded

            ColumnLayout {
                id: sendContent
                width: sendScroll.availableWidth
                height: implicitHeight
                spacing: 12

                Text {
                    objectName: "sendSubmissionNotice"
                    Layout.fillWidth: true
                    visible: !root.submissionEnabled && !root.backgroundSyncBusy && !root.statusCheckPending
                    text: root.executionCodeText(root.executionBlocker)
                    color: root.secondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                Text {
                    objectName: "sendSourceLabel"
                    Layout.fillWidth: true
                    visible: !sendDialog.requestsMode || sendDialog.recoveredPending.length > 0
                    text: "From · " + root.transactionAccountLabel(sendDialog.accountId, sendDialog.accountKind)
                    textFormat: Text.PlainText
                    color: root.secondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                ColumnLayout {
                    visible: !sendDialog.reviewing
                    Layout.fillWidth: true
                    spacing: 12


                    // Drafts: this account's saved, unsubmitted wallet requests
                    // (never part of compose). Review resumes the same request.
                    ColumnLayout {
                    objectName: "sendSavedRequests"
                    visible: sendDialog.requestsMode
                    Layout.fillWidth: true
                    spacing: 12
                    Text {
                        objectName: "sendNoSavedRequests"
                        Layout.fillWidth: true
                        visible: sendDialog.recoveredPending.length === 0 && !root.walletProgramDrafts.length
                            && !!root.backend && !root.backend.sendRecoveryBusy
                            && !root.backend.sendRecoveryError
                        text: "No drafts for this account.\nDrafts are transactions you've prepared but haven't sent. Review and send them when you're ready."
                        color: root.secondary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: sendDialog.recoveredPending.length > 0 || root.walletProgramDrafts.length > 0
                        text: "Saved transactions"
                        color: root.primary
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: !!root.backend && root.backend.sendRecoveryBusy
                        text: "Checking saved drafts…"
                        color: root.secondary
                        wrapMode: Text.Wrap
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: !!root.backend
                            && !!root.backend.sendRecoveryError
                        text: root.backend
                            ? root.backend.sendRecoveryError : ""
                        color: fieldTheme.error
                        wrapMode: Text.Wrap
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: !!root.backend
                            && !!root.backend.sendCancelResult
                        text: root.backend
                            ? root.backend.sendCancelResult : ""
                        color: root.primary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: !!root.backend
                            && !!root.backend.sendCancelError
                        text: root.backend
                            ? root.backend.sendCancelError : ""
                        color: fieldTheme.error
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    Repeater {
                        model: root.walletProgramDrafts
                        delegate: DialogActionButton {
                            required property var modelData
                            objectName: "walletProgramDraftReview"
                            Layout.fillWidth: true
                            text: "Review token " + (root.walletTokenIsInitialization(modelData)
                                ? "holding creation" : "transaction") + " · #" + modelData.requestId
                                + (root.requestedTokenRaw(modelData) ? "\n" + root.fungibleAmountDisplay(root.requestedTokenRaw(modelData),root.requestedFungibleSymbol(modelData)) : "")
                                + (modelData.tokenRoute === "private_token_receive_link_v1"
                                    ? "\nHolding · " + root.transactionAccountLabel(modelData.tokenPrivateRecipient,"private") : "")
                            onClicked: root.openWalletProgramDraft(modelData.requestId)
                        }
                    }
                    Repeater {
                        objectName: "recoveredPendingRepeater"
                        model: sendDialog.recoveredPending

                        delegate: Rectangle {
                            id: draftCard
                            objectName: "draftCard"
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: draftContent.implicitHeight + 24
                            radius: 12
                            color: fieldTheme.surface
                            border.width: 1
                            border.color: root.line
                            readonly property bool blocked: modelData.outcomeUnknown === true
                                || sendDialog.requestReviewBlocked(modelData.requestId)
                            readonly property bool foreignPrivate: modelData.kind === "public_to_foreign_private_native_transfer"
                                || modelData.kind === "private_to_foreign_private_native_transfer"
                            readonly property bool foreignReviewAvailable: !foreignPrivate
                                || (root.foreignPrivateSendEnabled
                                    && /^[0-9a-f]{16}$/.test(String(modelData.recipientKeysFingerprint || ""))
                                    && /^[0-9a-f]{64}$/.test(String(modelData.destinationAccountId || "")))
                            readonly property string routeLabel: {
                                switch (modelData.kind) {
                                case "public_native_transfer": return "Public send"
                                case "public_to_owned_private_native_transfer": return "Shield"
                                case "private_to_owned_private_native_transfer": return "Private transfer"
                                case "private_to_public_native_transfer": return "Deshield"
                                case "private_to_foreign_public_native_transfer": return "Deshield to public"
                                case "public_to_foreign_private_native_transfer":
                                case "private_to_foreign_private_native_transfer": return "Private payment"
                                }
                                return "Saved transaction"
                            }

                            ColumnLayout {
                                id: draftContent
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 12
                                spacing: 7

                                Text {
                                    objectName: "draftRoute"
                                    Layout.fillWidth: true
                                    text: draftCard.routeLabel + " · Draft " + modelData.requestId
                                    color: root.secondary
                                    font.pixelSize: 11
                                    wrapMode: Text.Wrap
                                    textFormat: Text.PlainText
                                }
                                Text {
                                    objectName: "draftAmount"
                                    Layout.fillWidth: true
                                    text: root.privacyMode ? "Hidden in Privacy Mode"
                                        : root.formatBaseUnits(root.le16ToDecimal(modelData.amountLe16Hex))
                                    color: root.primary
                                    font.pixelSize: 21
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.WrapAnywhere
                                    textFormat: Text.PlainText
                                }
                                Text {
                                    objectName: "draftDestination"
                                    Layout.fillWidth: true
                                    text: (draftCard.foreignPrivate ? "Recipient key · " : "To · ")
                                        + (root.privacyMode ? "Hidden in Privacy Mode"
                                            : draftCard.foreignPrivate && modelData.recipientKeysFingerprint
                                                ? modelData.recipientKeysFingerprint
                                            : root.base58FromAccountHex(modelData.destinationAccountId)
                                                ? root.shortAccount(root.base58FromAccountHex(modelData.destinationAccountId))
                                                : "Address unavailable")
                                    color: root.secondary
                                    font.pixelSize: 12
                                    wrapMode: Text.WrapAnywhere
                                    textFormat: Text.PlainText
                                }
                                Text {
                                    objectName: "draftOrigin"
                                    Layout.fillWidth: true
                                    visible: !!modelData.adoptedSourceRequestId
                                    text: "Adopted from app " +
                                        (root.safeAppIdentity(modelData.adoptedSourceApp) || "(identity unavailable)")
                                        + (modelData.adoptedSourceInstance ? " / " + root.safeAppIdentity(modelData.adoptedSourceInstance) : "")
                                        + " · request " + modelData.adoptedSourceRequestId
                                    color: root.secondary
                                    font.pixelSize: 11
                                    wrapMode: Text.WrapAnywhere
                                    textFormat: Text.PlainText
                                }
                                Text {
                                    objectName: "draftStatus"
                                    Layout.fillWidth: true
                                    visible: draftCard.blocked || modelData.routeMismatch === true
                                        || !draftCard.foreignReviewAvailable || modelData.signingSource !== "software"
                                    text: draftCard.blocked ? "Unknown outcome — check Activity. Do not retry."
                                        : modelData.routeMismatch === true ? "Recipient route changed; review unavailable."
                                        : !draftCard.foreignReviewAvailable ? "Private payment review is unavailable. Refresh the wallet and try again."
                                        : "Review unavailable for this signing source."
                                    color: fieldTheme.warning
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                    textFormat: Text.PlainText
                                }
                                GridLayout {
                                    objectName: "draftActions"
                                    Layout.fillWidth: true
                                    visible: !draftCard.blocked
                                    columns: width < 225 ? 1 : 2
                                    columnSpacing: 8
                                    rowSpacing: 6
                                    DialogActionButton {
                                        objectName: "resumePendingButton"
                                        Layout.fillWidth: true
                                        text: "Review"
                                        visualRole: "secondary"
                                        Accessible.name: "Review draft " + modelData.requestId
                                        // Core reopens the exact persisted request, including
                                        // receive keys for foreign-private drafts.
                                        visible: modelData.signingSource === "software" && modelData.outcomeUnknown !== true
                                            && modelData.routeMismatch !== true
                                            && draftCard.foreignReviewAvailable
                                            && !sendDialog.requestReviewBlocked(modelData.requestId)
                                        enabled: !!root.backend
                                            && !!root.backend.resumePendingWalletSend
                                            && !root.backend.sendBusy
                                            && !root.backend.sendCancelBusy
                                            && !root.backend.sendRecoveryBusy
                                            && !root.backend.sendExecuteBusy
                                            && root.walletState === "open"
                                            && (sendDialog.accountKind === "public"
                                                || sendDialog.accountKind === "private")
                                            && sendDialog.accountId.toLowerCase()
                                                === root.liveAccountId.toLowerCase()

                                        onClicked: {
                                            var id = Number(modelData.requestId)
                                            if (!Number.isSafeInteger(id) || id <= 0)
                                                return
                                            // The core re-reads and verifies the saved
                                            // request; a fresh fee review is required.
                                            sendDialog.resumedFromDrafts = true
                                            sendDialog.foreignKeysMode = draftCard.foreignPrivate
                                            sendDialog.resumedForeignRequestId = draftCard.foreignPrivate ? String(id) : ""
                                            sendDialog.resumedRecipientId = draftCard.foreignPrivate ? String(modelData.destinationAccountId) : ""
                                            sendDialog.resumedRecipientFingerprint = draftCard.foreignPrivate ? String(modelData.recipientKeysFingerprint) : ""
                                            sendRecipientKeys.text = ""
                                            sendRecipient.text = draftCard.foreignPrivate ? "" : root.publicAddress(modelData.destinationAccountId)
                                            sendInitialKey.text = modelData.destinationInitialKey || ""
                                            sendAmount.text = root.baseUnitsToTokenText(
                                                root.le16ToDecimal(modelData.amountLe16Hex))
                                            sendDialog.executeAttempt = ""
                                            sendDialog.applyRouteOfKind(String(modelData.kind),
                                                                        String(modelData.destinationAccountId))
                                            sendDialog.requestsMode = false
                                            sendDialog.beginPreparationAttempt()
                                            sendDialog.reviewing = true
                                            sendDialog.armAutomaticReview(String(id))
                                            root.backend.resumePendingWalletSend(id)
                                            if (sendDialog.preparationError.length)
                                                sendDialog.autoReviewPending = false
                                        }
                                    }

                                    DialogActionButton {
                                        objectName: "cancelPendingButton"
                                        Layout.fillWidth: true
                                        text: "Cancel draft"
                                        visualRole: "dangerSecondary"
                                        Accessible.name: "Cancel draft " + modelData.requestId
                                        visible: modelData.outcomeUnknown !== true && !sendDialog.requestReviewBlocked(modelData.requestId)
                                        enabled: !!root.backend
                                            && !root.backend.sendCancelBusy
                                            && !root.backend.sendRecoveryBusy
                                            && !root.backend.sendBusy
                                            && root.walletState === "open"
                                            && sendDialog.accountId.toLowerCase()
                                                === root.liveAccountId.toLowerCase()

                                        onClicked: {
                                            cancelPendingDialog.request = modelData
                                            cancelPendingDialog.accountId =
                                                sendDialog.accountId
                                            cancelPendingDialog.open()
                                        }
                                    }
                                }
                            }
                        }
                    }

                    }

                    ColumnLayout {
                    objectName: "sendCompose"
                    visible: !sendDialog.requestsMode
                    Layout.fillWidth: true
                    spacing: 12
                    TokenAssetPicker {
                        objectName: "sendTokenAssetPicker"
                        sending: true
                        visible: sendDialog.adoptedFromRequest === "" && (root.liveAccountKind === "public" || root.liveAccountKind === "private")
                            && root.accountControlsEnabled && assetCount > 0
                    }

                    // Recipient: a public address (any account of this wallet,
                    // or another user's public account), or another user's
                    // private account named by its public receive keys.
                    ColumnLayout {
                        objectName: "sendRecipientHeader"
                        Layout.fillWidth: true
                        spacing: 6
                        visible: sendDialog.adoptedFromRequest === ""

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Text {
                                text: "Recipient privacy"
                                color: root.secondary
                                font.pixelSize: 13
                                Layout.fillWidth: true
                            }
                            Rectangle {
                                id: recipientKindSelector
                                objectName: "sendRecipientKindSelector"
                                implicitWidth: privacyRow.implicitWidth + 4
                                implicitHeight: 28
                                radius: 8
                                color: fieldTheme.inset
                                border.color: fieldTheme.border
                                Row {
                                    id: privacyRow
                                    anchors.centerIn: parent
                                    spacing: 2
                                    ChoiceButton {
                                        objectName: "sendRecipientKindPublic"
                                        text: "Public"
                                        chosen: sendDialog.recipientPrivacy === "public"
                                        hint: "A public account: address and amount are public"
                                        onClicked: sendDialog.setRecipientChoice("public", sendDialog.recipientOwner)
                                    }
                                    ChoiceButton {
                                        objectName: "sendRecipientKindPrivate"
                                        text: "Private"
                                        chosen: sendDialog.recipientPrivacy === "private"
                                        hint: "A private account"
                                        onClicked: sendDialog.setRecipientChoice("private", sendDialog.recipientOwner)
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            Text {
                                text: "Destination"
                                color: root.secondary
                                font.pixelSize: 13
                                Layout.fillWidth: true
                            }
                            Rectangle {
                                objectName: "sendRecipientOwnerSelector"
                                implicitWidth: ownerRow.implicitWidth + 4
                                implicitHeight: 28
                                radius: 8
                                color: fieldTheme.inset
                                border.color: fieldTheme.border
                                Row {
                                    id: ownerRow
                                    anchors.centerIn: parent
                                    spacing: 2
                                    ChoiceButton {
                                        objectName: "sendRecipientOwnerMine"
                                        text: "My account"
                                        chosen: sendDialog.recipientOwner === "mine"
                                        hint: "Another account of this wallet"
                                        onClicked: sendDialog.setRecipientChoice(sendDialog.recipientPrivacy, "mine")
                                    }
                                    ChoiceButton {
                                        objectName: "sendRecipientOwnerOther"
                                        text: "Another wallet"
                                        chosen: sendDialog.recipientOwner === "other"
                                        hint: "Someone else's account"
                                        onClicked: sendDialog.setRecipientChoice(sendDialog.recipientPrivacy, "other")
                                    }
                                }
                            }
                        }

                        Text {
                            objectName: "sendRouteSummary"
                            Layout.fillWidth: true
                            textFormat: Text.PlainText
                            text: sendDialog.routeTitle + (
                                sendDialog.recipientPrivacy === "private" && sendDialog.recipientOwner === "other"
                                    ? " · their wallet must receive it before it is credited"
                                : sendDialog.accountKind === "private" && sendDialog.recipientPrivacy === "public"
                                    ? " · the recipient address and the amount become public"
                                : sendDialog.accountKind !== "private" && sendDialog.recipientPrivacy === "private"
                                    ? " · the amount leaves public state"
                                    : "")
                            color: fieldTheme.accent
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                        }
                    }

                    // My account: a picker of this wallet's eligible accounts.
                    ColumnLayout {
                        objectName: "sendOwnedPicker"
                        Layout.fillWidth: true
                        spacing: 6
                        visible: sendDialog.recipientOwner === "mine" && sendDialog.adoptedFromRequest === ""
                        Repeater {
                            objectName: "sendOwnedAccountRepeater"
                            model: sendDialog.eligibleOwnedAccounts
                            delegate: OwnedRecipientButton {
                                required property var modelData
                                objectName: "sendOwnedAccountOption"
                                Layout.fillWidth: true
                                readonly property string recipientAddress: root.base58FromAccountHex(modelData.accountId)
                                enabled: !sendDialog.reviewing && !root.privacyMode && recipientAddress.length > 0
                                    && sendDialog.accountId.toLowerCase() === root.liveAccountId.toLowerCase()
                                    && sendDialog.accountKind === root.liveAccountKind
                                chosen: root.accountIdFromAddress(sendRecipient.text) === String(modelData.accountId).toLowerCase()
                                text: root.transactionAccountLabel(modelData.accountId, modelData.accountKind)
                                onClicked: sendRecipient.text = recipientAddress
                            }
                        }
                        Text {
                            objectName: "sendOwnedRecipientAddress"
                            Layout.fillWidth: true
                            // The chosen account card already identifies the recipient.
                            visible: false
                            text: root.transactionDisplayAddress(sendDialog.recipientAccountId)
                            color: root.primary
                            font.family: "Monospace"
                            font.pixelSize: 12
                            wrapMode: Text.WrapAnywhere
                            textFormat: Text.PlainText
                        }
                        Text {
                            objectName: "sendNoEligibleOwnedAccount"
                            Layout.fillWidth: true
                            visible: sendDialog.eligibleOwnedAccounts.length === 0
                            text: "No other " + sendDialog.recipientPrivacy + " account in this wallet. "
                                + "Create one from the account menu first; Field never creates one for you."
                            color: root.secondary
                            font.pixelSize: 12
                            wrapMode: Text.Wrap
                        }
                    }

                    Text {
                        objectName: "sendDestinationMismatch"
                        Layout.fillWidth: true
                        visible: sendDialog.destinationMismatch.length > 0
                        text: sendDialog.destinationMismatch
                        color: fieldTheme.error
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        visible: sendDialog.foreignKeysMode
                        spacing: 6
                        Text {
                            Layout.fillWidth: true
                            objectName: "sendRecipientKeysHelp"
                            textFormat: Text.PlainText
                            text: "Paste the recipient's public receive keys: the nullifier public key "
                                + "on the first line, the viewing public key on the second. These are "
                                + "public keys only; never paste a secret key or recovery phrase. "
                                + "Their wallet must receive the payment before it is credited."
                            color: root.secondary
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }
                        UpstreamHelp { objectName: "sendPrivateProposalHelp"; topic: "privateReceive" }
                    }

                    ScrollView {
                        id: sendRecipientKeysScroll
                        objectName: "sendRecipientKeysFrame"
                        Layout.fillWidth: true
                        Layout.preferredHeight: 104
                        visible: sendDialog.foreignKeysMode
                        clip: true
                        background: Rectangle {
                            color: fieldTheme.inset
                            radius: 9
                            border.width: sendRecipientKeys.activeFocus ? 2 : 1
                            border.color: sendDialog.recipientKeysError.length ? fieldTheme.errorBorder
                                : sendRecipientKeys.activeFocus ? fieldTheme.accentBorder
                                : fieldTheme.borderStrong
                        }
                        TextArea {
                            id: sendRecipientKeys
                            objectName: "sendRecipientKeysField"
                            readOnly: sendDialog.reviewing || sendDialog.adoptedFromRequest !== ""
                            wrapMode: TextEdit.WrapAnywhere
                            placeholderText: "Nullifier public key (64 hex)\nViewing public key (2368 hex)"
                            color: root.primary
                            placeholderTextColor: fieldTheme.textMuted
                            selectByMouse: true
                            font.family: "Monospace"
                            font.pixelSize: 11
                            padding: 10
                            background: null
                            Accessible.name: "Recipient public receive keys"
                            onTextChanged: if (root.backend && root.backend.clearRecipientKeysError)
                                root.backend.clearRecipientKeysError()
                        }
                    }

                    Text {
                        objectName: "sendRecipientKeysError"
                        Layout.fillWidth: true
                        visible: sendDialog.foreignKeysMode && sendDialog.recipientKeysError.length > 0
                        textFormat: Text.PlainText
                        text: sendDialog.recipientKeysError
                        color: fieldTheme.error
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    Text {
                        objectName: "sendAdoptedFromApp"
                        Layout.fillWidth: true
                        visible: sendDialog.adoptedFromRequest !== ""
                        textFormat: Text.PlainText
                        text: "Requested by " + sendDialog.adoptedFromApp +
                            ". You review and send it; the app cannot."
                        color: root.cyan
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                    }

                    Text {
                        objectName: "sendAppPublisherStatus"
                        Layout.fillWidth: true
                        visible: sendDialog.adoptedFromRequest !== ""
                        text: root.appPublisherStatus + "\n" + root.appPublisherExplanation
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        color: root.secondary
                        font.pixelSize: 11
                    }

                    TextField {
                        id: sendRecipient
                        objectName: "sendRecipientField"
                        Layout.fillWidth: true
                        visible: !sendDialog.foreignKeysMode
                            && (sendDialog.recipientOwner === "other" || sendDialog.adoptedFromRequest !== "")
                        readOnly: sendDialog.adoptedFromRequest !== ""
                        placeholderText: "Recipient address (Base58 or 64-character hex)"
                        selectByMouse: true
                        maximumLength: 64
                        color: root.primary
                        placeholderTextColor: root.secondary
                        background: Rectangle {
                            color: fieldTheme.inset
                            radius: 9
                            border.color: sendRecipient.activeFocus
                                ? fieldTheme.accentBorder : root.line
                        }
                    }

                    // Optional first-credit evidence: the recipient's canonical
                    // initial public key. The backend verifies it derives the
                    // recipient and never falls back to an address-only send.
                    RowLayout {
                        Layout.fillWidth: true
                        visible: (root.externalFirstCreditAvailable &&
                                  !sendDialog.ownedPrivateRecipient &&
                                  sendDialog.accountKind !== "private") ||
                            sendDialog.initialKeyText.length > 0
                        spacing: 6
                        TextField {
                            id: sendInitialKey
                            objectName: "sendInitialKeyField"
                            Layout.fillWidth: true
                            placeholderText: "Recipient initial public key (optional, for a first credit)"
                            selectByMouse: true
                            maximumLength: 66
                            color: root.primary
                            placeholderTextColor: root.secondary
                            background: Rectangle {
                                color: fieldTheme.inset
                                radius: 9
                                border.color: sendInitialKey.activeFocus ? fieldTheme.accentBorder : root.line
                            }
                        }
                        UpstreamHelp { objectName: "sendPublicProposalHelp"; topic: "publicReceive" }
                    }

                    Text {
                        objectName: "sendInitialKeyError"
                        Layout.fillWidth: true
                        visible: !sendDialog.initialKeyValid
                        text: sendDialog.ownedPrivateRecipient
                            ? "Remove the initial public key for this private recipient."
                            : sendDialog.accountKind === "private"
                            ? "Remove the initial public key: a private account sends only to accounts in this wallet."
                            : "Enter the recipient's initial public key as 66 lowercase hexadecimal characters, or leave it empty."
                        color: fieldTheme.error
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                    }

                    TextField {
                        id: sendAmount
                        objectName: "sendAmountField"
                        Layout.fillWidth: true
                        readOnly: sendDialog.adoptedFromRequest !== ""
                        placeholderText: "Amount in " + root.tokenSymbol + " (up to 9 decimals)"
                        selectByMouse: true
                        color: root.primary
                        placeholderTextColor: root.secondary
                        background: Rectangle {
                            color: fieldTheme.inset
                            radius: 9
                            border.color: sendAmount.activeFocus
                                ? fieldTheme.accentBorder : root.line
                        }
                    }

                    Text {
                        objectName: "sendAmountPreview"
                        Layout.fillWidth: true
                        // Exact base units remain available in the Advanced review.
                        visible: false
                        text: "= " + root.groupDigits(sendDialog.amountBaseUnits) + " base units"
                        color: root.secondary
                        font.pixelSize: 11
                    }


                    Text {
                        Layout.fillWidth: true
                        visible: sendRecipient.text.length > 0
                            && !sendDialog.recipientValid
                        text: "Enter a valid public account address (Base58, Public/<Base58>, or 64 hexadecimal characters)."
                        color: fieldTheme.error
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                    }

                    Text {
                        objectName: "sendRecipientGuidance"
                        Layout.fillWidth: true
                        visible: sendDialog.recipientValid && sendDialog.recipientGuidance.length > 0
                        text: sendDialog.recipientGuidance
                        color: root.secondary
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: sendAmount.text.length > 0
                            && !sendDialog.amountValid
                        text: "Enter a positive integer within the 128-bit amount range."
                        color: fieldTheme.error
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                    }

                    DialogActionButton {
                        id: sendPrepareButton
                        Layout.fillWidth: true

                        objectName: "sendPrepareButton"
                        visualRole: "primary"
                        text: "Continue"

                        enabled: !!root.backend && !root.backgroundSyncBusy && !root.statusCheckPending
                            && !sendDialog.preparing
                            && !sendDialog.preparationRequested
                            && !sendDialog.reviewing
                            && !root.backend.sendReviewBusy
                            && !root.backend.sendExecuteBusy
                            && sendDialog.tipBaseUnits.length > 0
                            && !root.backend.walletBusy
                            && !root.backend.walletSwitchBusy
                            && !root.backend.accountBusy
                            && root.walletState === "open"
                            && (sendDialog.foreignKeysMode
                                ? (root.foreignPrivateSendEnabled
                                    && sendDialog.initialKeyText.length === 0)
                                : sendDialog.accountKind === "public"
                                || (sendDialog.accountKind === "private"
                                    && (sendDialog.ownedPrivateRecipient
                                        || sendDialog.deshieldingTransfer
                                        || (sendDialog.foreignDeshieldingTransfer
                                            && root.foreignDeshieldingEnabled))
                                    && sendDialog.initialKeyText.length === 0))
                            && sendDialog.accountId.toLowerCase()
                                === root.liveAccountId.toLowerCase()
                            && sendDialog.recipientValid
                            && !sendDialog.destinationMismatch.length
                            && !sendDialog.recipientKeysError.length
                            && sendDialog.initialKeyValid
                            && sendDialog.amountValid

                        onClicked: {
                            if (!enabled)
                                return
                            sendDialog.beginPreparationAttempt()
                            sendDialog.reviewing = true
                            sendDialog.feeReviewedRequestId = ""
                            sendDialog.armAutomaticReview("")

                            // The canonical account ID (lowercase hex) the
                            // dialog validated and shows, whether the
                            // recipient was typed as Base58, Public/<Base58>
                            // or hex: never the raw text.
                            // An app's proposal is adopted with exactly its terms,
                            // whatever the route (for a foreign private recipient,
                            // its public receive keys as the app proposed them).
                            if (sendDialog.adoptedFromRequest !== "")
                                root.backend.adoptProviderTransfer(
                                    sendDialog.adoptedFromRequest,
                                    sendDialog.accountId,
                                    sendDialog.foreignKeysMode
                                        ? sendDialog.recipientKeys.npk + "\n"
                                            + sendDialog.recipientKeys.vpk + "\n"
                                        : sendDialog.recipientAccountId,
                                    sendDialog.amountBaseUnits)
                            else if (sendDialog.foreignKeysMode)
                                root.backend.prepareForeignPrivateSend(
                                    sendDialog.accountId,
                                    sendDialog.recipientKeys.npk + "\n"
                                        + sendDialog.recipientKeys.vpk + "\n",
                                    sendDialog.amountBaseUnits)
                            else if (sendDialog.initialKeyText.length)
                                root.backend.prepareWalletSendWithInitialKey(
                                    sendDialog.accountId,
                                    sendDialog.recipientAccountId,
                                    sendDialog.initialKeyText,
                                    sendDialog.amountBaseUnits)
                            else
                                root.backend.prepareWalletSend(
                                    sendDialog.accountId,
                                    sendDialog.recipientAccountId,
                                    sendDialog.amountBaseUnits)
                            if (sendDialog.preparationError.length)
                                sendDialog.autoReviewPending = false
                            sendDialog.returnToKeysIfRefused()
                        }
                    }

                    }
                }

                ColumnLayout {
                    visible: sendDialog.reviewing && !sendDialog.executeFinished && !sendDialog.executePending
                        && !sendDialog.feeCalculating
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        objectName: "sendReviewRecipient"
                        visible: !sendDialog.feeReview && !sendDialog.executePending
                        text: "To · " + sendDialog.compactRecipient
                            + (sendDialog.compactRouteWarning.length ? "\n" + sendDialog.compactRouteWarning : "")
                            + (sendDialog.foreignDeshieldingTransfer ? "\nRecipient must exist on chain." : "")
                        color: root.primary
                        font.pixelSize: 11
                        wrapMode: Text.WrapAnywhere
                    }

                    Text {
                        visible: !sendDialog.feeReview && !sendDialog.executePending
                        text: "Amount"
                        color: root.secondary
                        font.pixelSize: 12
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: !sendDialog.feeReview && !sendDialog.executePending
                        text: root.formatBaseUnits(sendDialog.amountBaseUnits)
                        color: root.primary
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        wrapMode: Text.WrapAnywhere
                    }

                    DialogActionButton {
                        Layout.fillWidth: true
                        text: "Edit transaction"
                        visible: !!sendDialog.preparationError.length
                            && !sendDialog.preparedTransaction && !sendDialog.reviewBlocked
                            && !sendDialog.reviewIndeterminateCode.length
                        enabled: !sendDialog.preparing && !sendDialog.executePending
                        onClicked: {
                            sendDialog.autoReviewPending = false
                            sendDialog.autoReviewTimedOut = false
                            sendDialog.preparationRequested = false
                            sendDialog.reviewing = false
                            sendDialog.executeAttempt = ""
                        }
                    }


                    Text {
                        Layout.fillWidth: true
                        visible: sendDialog.preparing || (sendDialog.autoReviewPending
                            && !sendDialog.preparedTransaction)
                        text: "Preparing transaction…"
                        color: root.secondary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: sendDialog.autoReviewTimedOut
                        text: "Automatic review did not complete. Check the prepared request or close and check Activity."
                        color: fieldTheme.warning
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    Text {
                        objectName: "sendPreparationError"
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        visible: sendDialog.preparationError.length > 0
                        text: sendDialog.preparationError
                        color: fieldTheme.error
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: !sendDialog.feeReview
                        text: "Network · " + root.compactNetworkLabel
                        color: root.secondary
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                    }

                    ColumnLayout {
                        id: sendReviewSummary
                        objectName: "sendConfirmSummary"
                        Layout.fillWidth: true
                        spacing: 6
                        visible: text.length > 0 && !sendDialog.executePending
                            && !sendDialog.tipChangedSinceReview && !sendDialog.feeReviewBusy
                            && !sendDialog.reviewBlocked && !sendDialog.reviewIndeterminateCode.length

                        // Presentation only. Retain the exact validated summary;
                        // neither grouping nor formatting participates in approval.
                        readonly property string text: sendDialog.confirmationSummary
                        readonly property var reviewLines: {
                            if (!text.length)
                                return []
                            var lines = text.split("\n")
                            for (var i = 0; i < lines.length; ++i) {
                                if (lines[i].indexOf("Transaction amount · ") === 0) {
                                    var amountLine = lines.splice(i, 1)[0]
                                    lines.splice(lines[0].indexOf("Leaving private state · ") === 0
                                        ? 1 : 0, 0, amountLine)
                                    break
                                }
                            }
                            if (!sendDialog.advancedReviewOpen)
                                return sendDialog.compactReviewLines
                            return lines
                        }

                        Repeater {
                            objectName: "sendReviewRows"
                            model: sendReviewSummary.reviewLines

                            delegate: Item {
                                id: reviewRow
                                required property string modelData
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                // Row height follows wrapped text; widths follow the
                                // assigned row width, never layout preferred sizes.
                                implicitHeight: Math.max(labelText.y + labelText.height,
                                    valueText.y + valueText.height)
                                    + (noteText.text.length ? 2 + noteText.height : 0)
                                readonly property real labelWidth: stacked ? width
                                    : Math.floor(Math.max(0, width - 10) * 0.39)

                                readonly property int separator: modelData.indexOf(" · ")
                                readonly property string rowLabel: separator < 0
                                    ? "" : modelData.slice(0, separator)
                                readonly property string rowValue: separator < 0
                                    ? modelData : modelData.slice(separator + 3)
                                readonly property bool amountRow: rowLabel === "Transaction amount"
                                readonly property bool totalRow: rowLabel === "Total estimated debit"
                                    || rowLabel === "Maximum debit" || rowLabel === "Amount plus reserve"
                                readonly property bool privacyRow: rowLabel === "Leaving private state"
                                readonly property bool warningRow: privacyRow || (!sendDialog.advancedReviewOpen
                                    && (!rowLabel.length || rowLabel === "First credit"
                                        || (sendDialog.privateFeeReview && rowLabel === "Maximum debit")))
                                readonly property bool stacked: amountRow || privacyRow || !rowLabel.length
                                    || rowLabel === "Recipient" || rowLabel === "Recipient identified by"
                                    || rowLabel === "Temporary hold" || rowLabel === "Potential refund"
                                    || (sendDialog.advancedReviewOpen && rowLabel === "Network")
                                // Separate explanatory parentheses from reviewed
                                // fee values without deleting or interpreting them.
                                readonly property int noteOffset: (rowLabel === "Estimated network fee"
                                    || rowLabel === "Tip" || rowLabel === "Enforceable maximum fee"
                                    || rowLabel === "Temporary reserve" || rowLabel === "Amount plus reserve")
                                    ? rowValue.indexOf(" (") : -1

                                Text {
                                    id: labelText
                                    objectName: "sendReviewRowLabel"
                                    width: reviewRow.labelWidth
                                    height: text.length ? implicitHeight : 0
                                    visible: text.length > 0
                                    text: reviewRow.rowLabel
                                    textFormat: Text.PlainText
                                    color: reviewRow.warningRow ? fieldTheme.warning : root.secondary
                                    font.pixelSize: 11
                                    wrapMode: Text.Wrap
                                }

                                Text {
                                    id: valueText
                                    objectName: "sendReviewRowValue"
                                    x: reviewRow.stacked ? 0 : reviewRow.labelWidth + 10
                                    y: reviewRow.stacked && labelText.text.length
                                        ? labelText.height + 2 : 0
                                    width: Math.max(0, reviewRow.width - x)
                                    height: implicitHeight
                                    text: reviewRow.noteOffset < 0 ? reviewRow.rowValue
                                        : reviewRow.rowValue.slice(0, reviewRow.noteOffset)
                                    textFormat: Text.PlainText
                                    color: reviewRow.warningRow ? fieldTheme.warning
                                        : reviewRow.rowLabel.length ? root.primary : root.secondary
                                    font.pixelSize: reviewRow.amountRow ? 20 : reviewRow.totalRow ? 14 : 12
                                    font.weight: reviewRow.amountRow || reviewRow.totalRow
                                        ? Font.DemiBold : Font.Normal
                                    horizontalAlignment: reviewRow.stacked ? Text.AlignLeft : Text.AlignRight
                                    wrapMode: Text.Wrap
                                }

                                Text {
                                    id: noteText
                                    objectName: "sendReviewRowNote"
                                    width: reviewRow.width
                                    y: Math.max(labelText.y + labelText.height,
                                        valueText.y + valueText.height) + 2
                                    height: text.length ? implicitHeight : 0
                                    visible: text.length > 0
                                    text: reviewRow.noteOffset < 0 ? ""
                                        : reviewRow.rowValue.slice(reviewRow.noteOffset + 1)
                                    textFormat: Text.PlainText
                                    color: root.secondary
                                    font.pixelSize: 11
                                    wrapMode: Text.Wrap
                                }
                            }
                        }
                    }

                    DialogActionButton {
                        objectName: "sendAdvancedToggle"
                        Layout.fillWidth: true
                        text: sendDialog.advancedReviewOpen ? "Hide advanced details" : "Advanced details"
                        visible: sendDialog.preparedTransaction !== null && !sendDialog.reviewBlocked
                        onClicked: sendDialog.advancedReviewOpen = !sendDialog.advancedReviewOpen
                    }

                    GasDetails {
                        objectName: "sendGas"
                        helpTopic: sendDialog.accountKind === "private" ? "privateFees" : "simulation"
                        visible: sendDialog.advancedReviewOpen && !!sendDialog.preparedTransaction
                            && !sendDialog.reviewBlocked && !root.privacyMode
                        readonly property var currentReview: visible && !sendDialog.tipChangedSinceReview
                            && !sendDialog.feeReviewBusy ? sendDialog.feeReview : null
                        counters: currentReview && currentReview.estimatedGas || null
                        executionLimit: currentReview && currentReview.gasLimit
                    }

                    Text {
                        objectName: "sendAdvancedIdentity"
                        Layout.fillWidth: true
                        visible: sendDialog.advancedReviewOpen && sendDialog.preparedTransaction !== null
                        text: root.privacyMode ? "Hidden in Privacy Mode"
                            : "Sender address · " + root.transactionDisplayAddress(sendDialog.accountId)
                              + (root.base58FromAccountHex(sendDialog.accountId) ? "\nSender account ID · " + sendDialog.accountId : "")
                              + "\nZone · " + (root.zoneBinding.zoneId || "Not verified")
                              + "\nAmount · " + root.groupDigits(sendDialog.amountBaseUnits) + " base units"
                              + (sendDialog.foreignKeysMode ? "" :
                                (!sendDialog.feeReview ? "\nRecipient address · "
                                    + root.transactionDisplayAddress(sendDialog.recipientAccountId) : "")
                                + "\nRecipient account ID · " + sendDialog.recipientAccountId)
                              + (!sendDialog.feeReview && sendDialog.initialKeyText.length
                                ? "\nRecipient initial public key · " + sendDialog.initialKeyText : "")
                              + (sendDialog.feeReview ? "\nFee payer address · "
                                + root.transactionDisplayAddress(root.reviewedFeePayerId(sendDialog.feeReview.payer)) : "")
                        color: root.secondary
                        font.pixelSize: 11
                        wrapMode: Text.WrapAnywhere
                        textFormat: Text.PlainText
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        visible: sendDialog.advancedReviewOpen && sendDialog.preparedTransaction !== null
                            && !sendDialog.executePending && !sendDialog.reviewBlocked
                        // Public Send is reviewed without signing at the maximum
                        // fee you approve: official LEZ Core 0.8.1 can only
                        // estimate a public fee by signing.
                        TextField {
                            id: sendMaxFee
                            objectName: "sendMaxFeeField"
                            Layout.fillWidth: true
                            visible: sendDialog.publicUnsignedRoute && sendDialog.advancedReviewOpen
                            placeholderText: "Optional exact maximum fee (" + root.tokenSymbol + ")"
                            enabled: !sendDialog.feeReviewBusy && !sendDialog.preparing
                                && !sendDialog.executePending && !sendDialog.executeFinished
                                && !sendDialog.reviewBlocked
                            selectByMouse: true
                            color: root.primary
                            placeholderTextColor: root.secondary
                            background: Rectangle {
                                color: fieldTheme.inset
                                radius: 9
                                border.color: sendMaxFee.activeFocus
                                    ? fieldTheme.accentBorder : root.line
                            }
                        }

                        Text {
                            objectName: "sendMaxFeeNotice"
                            Layout.fillWidth: true
                            visible: sendMaxFee.visible && sendMaxFee.text.trim().length > 0
                            text: "Must cover the verified network reserve."
                                + (sendDialog.maximumFeeValue.length
                                    ? " = " + root.groupDigits(sendDialog.maximumFeeValue) + " base units." : "")
                            color: root.secondary
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }

                        Text {
                            Layout.fillWidth: true
                            visible: sendDialog.publicUnsignedRoute && sendMaxFee.text.trim().length > 0
                            text: "Exact maximum · " + (sendDialog.maximumFeeValue.length
                                ? root.formatBaseUnits(sendDialog.maximumFeeValue)
                                : "Invalid amount — edit in Advanced details")
                            color: root.secondary
                            wrapMode: Text.Wrap
                        }

                        Text {
                            visible: shieldingBuffer.visible
                            text: "Fee buffer (%)"
                            color: root.secondary
                            font.pixelSize: 12
                        }

                        TextField {
                            id: shieldingBuffer
                            objectName: "sendShieldingFeeBuffer"
                            Layout.fillWidth: true
                            visible: sendDialog.advancedReviewOpen && (sendDialog.shieldFeeRoute
                                || (sendDialog.publicUnsignedRoute && !sendMaxFee.text.trim().length))
                            enabled: !sendDialog.feeReviewBusy && !sendDialog.executePending
                                && !sendDialog.executeFinished && !sendDialog.reviewBlocked
                            text: "10"
                            placeholderText: "Fee buffer (%)"
                            selectByMouse: true
                            color: root.primary
                            placeholderTextColor: root.secondary
                            background: Rectangle {
                                color: fieldTheme.inset
                                radius: 9
                                border.color: shieldingBuffer.activeFocus ? fieldTheme.accentBorder : root.line
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            visible: shieldingBuffer.visible
                            text: "Added to the network reserve (0, 10, 25 or custom)."
                            color: root.secondary
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }

                        // Reviewed fees use a zero tip (fee_review.h), so no tip
                        // is offered.
                        TextField {
                            id: sendTip
                            objectName: "sendTipField"
                            visible: false
                            Layout.fillWidth: true
                            placeholderText: "Tip in " + root.tokenSymbol + " (optional, default 0)"
                            enabled: !sendDialog.feeReviewBusy && !sendDialog.preparing
                                && !sendDialog.autoReviewPending && !sendDialog.executePending
                                && !sendDialog.executeFinished && !sendDialog.reviewBlocked
                            selectByMouse: true
                            color: root.primary
                            placeholderTextColor: root.secondary
                            background: Rectangle {
                                color: fieldTheme.inset
                                radius: 9
                                border.color: sendTip.activeFocus
                                    ? fieldTheme.accentBorder : root.line
                            }
                        }

                        Text {
                            objectName: "sendTipGuidance"
                            visible: false
                            Layout.fillWidth: true
                            text: !sendDialog.tipBaseUnits.length
                                ? "Enter a tip of at most 9 decimals and no more than "
                                  + root.formatBaseUnits(root.maxTipBaseUnits) + "."
                                : sendDialog.tipChangedSinceReview
                                    ? "The tip changed since the fee review. Review the fee again to confirm."
                                    : "Optional tip paid to the block producer."
                            color: !sendDialog.tipBaseUnits.length || sendDialog.tipChangedSinceReview
                                ? fieldTheme.warning : root.secondary
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }
                    }

                    DialogActionButton {
                        objectName: "sendReviewFeeButton"
                        Layout.fillWidth: true
                        visible: sendDialog.canReviewFee && !sendDialog.autoReviewPending
                            && (!sendDialog.feeReview || sendDialog.tipChangedSinceReview
                                || sendDialog.autoReviewTimedOut || !!sendDialog.reviewRefusalText.length)
                        text: sendDialog.feeEverReviewed ? "Check fee again" : "Check fee"
                        enabled: visible && sendDialog.canReviewFee
                        visualRole: "primary"
                        onClicked: sendDialog.requestFeeReview()
                    }

                    // No fee terms yet: say so, and that nothing can be confirmed
                    // without them. Never shown beside a refusal or an unknown outcome.
                    Text {
                        objectName: "sendFeeNotReviewed"
                        Layout.fillWidth: true
                        visible: sendDialog.reviewing && sendDialog.preparedTransaction !== null
                            && !sendDialog.feeReview && !sendDialog.feeReviewBusy
                            && !sendDialog.autoReviewPending && !sendDialog.preparing
                            && !sendDialog.executePending && !sendDialog.executeFinished
                            && !sendDialog.reviewRefusalText.length
                            && !sendDialog.reviewIndeterminateCode.length
                            && !sendDialog.reviewBlocked
                        text: sendDialog.autoReviewTimedOut
                            ? "The fee review did not answer in time. No fee terms were received; "
                              + "nothing has been signed or sent. Review the fee before you can confirm."
                            : !sendDialog.canReviewFee && (sendDialog.publicUnsignedRoute || sendDialog.shieldFeeRoute)
                                && (!sendDialog.shieldingBufferValue.length
                                    || (sendMaxFee.text.trim().length && !sendDialog.maximumFeeValue.length))
                                ? "Edit invalid fee settings in Advanced details."
                                : "Nothing signed or sent."
                        color: sendDialog.autoReviewTimedOut ? fieldTheme.warning : root.secondary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    Text {
                        objectName: "sendResumedAppAttribution"
                        Layout.fillWidth: true
                        visible: !!sendDialog.preparedTransaction
                            && !!sendDialog.preparedTransaction.adoptedSourceRequestId
                        textFormat: Text.PlainText
                        text: !visible ? "" : "Adopted from app " +
                            (root.safeAppIdentity(sendDialog.preparedTransaction.adoptedSourceApp) || "(identity unavailable)")
                            + (sendDialog.preparedTransaction.adoptedSourceInstance ? " / " +
                                root.safeAppIdentity(sendDialog.preparedTransaction.adoptedSourceInstance) : "")
                            + " · request " + sendDialog.preparedTransaction.adoptedSourceRequestId
                            + ". You review and send it; the app cannot."
                        color: root.cyan
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                    }

                    Text {
                        objectName: "sendReviewRefusal"
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        visible: sendDialog.preparedTransaction !== null
                            && sendDialog.reviewRefusalText.length > 0
                        text: sendDialog.reviewRefusalText
                        color: fieldTheme.error
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    Text {
                        objectName: "sendReviewUnresolved"
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        visible: sendDialog.preparationRequested
                            && sendDialog.reviewUnresolvedText.length > 0
                        text: sendDialog.reviewUnresolvedText
                        color: sendDialog.reviewBlocked ? fieldTheme.warning : root.secondary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    DialogActionButton {
                        // Reads the wallet's records again; never re-runs the
                        // preview.
                        objectName: "sendReviewReconcileButton"
                        Layout.fillWidth: true
                        visible: sendDialog.preparationRequested
                            && !!sendDialog.reviewUnresolved
                            && (sendDialog.reviewUnresolved.state === "unresolved"
                                || sendDialog.reviewUnresolved.state === "executing")
                        text: "Check status again"
                        enabled: !!root.backend && !!root.backend.reconcileWalletReview
                        onClicked: root.backend.reconcileWalletReview(
                            Number(sendDialog.reviewUnresolved.requestId))
                    }

                    Text {
                        objectName: "sendReviewIndeterminate"
                        textFormat: Text.PlainText
                        Layout.fillWidth: true
                        visible: sendDialog.reviewIndeterminateCode.length > 0
                        text: (sendDialog.reviewIndeterminateCode === "fee_review_unverified"
                            ? "Fee check unverified · The fee check could not be verified. Do not retry; review Activity. "
                            : "Unknown outcome · Fee check could not be verified. "
                                + root.unknownOutcomeCodeText(sendDialog.reviewIndeterminateCode) + " ")
                            + "This request cannot be reviewed, confirmed, retried or cancelled until status is verified; check Activity."
                        color: fieldTheme.warning
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    Text {
                        objectName: "sendFeeBalanceWarning"
                        Layout.fillWidth: true
                        visible: !sendDialog.executePending && !sendDialog.tipChangedSinceReview
                            && sendDialog.maximumDebit.length > 0
                            && root.compareDecimal(root.liveBalanceRaw, sendDialog.maximumDebit) === -1
                        text: "Your balance (" + root.formatBaseUnits(root.liveBalanceRaw)
                            + (sendDialog.privateFeeReview
                               ? ") may not cover the amount plus the reviewed fee reserve."
                               : ") may not cover the amount plus the maximum fee.")
                        color: fieldTheme.warning
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    Text {
                        objectName: "sendConfirmButtonRepeatNotice"
                        Layout.fillWidth: true
                        visible: !sendDialog.executeFinished && !sendDialog.executePending
                            && sendDialog.feeReview !== null && !sendDialog.tipChangedSinceReview
                            && !sendDialog.feeReviewBusy && !sendDialog.autoReviewPending
                            && !sendDialog.autoReviewTimedOut && !sendDialog.reviewBlocked && !sendDialog.reviewIndeterminateCode.length
                            && sendDialog.feeReview.equivalentUnresolved === true
                        text: sendDialog.feeReview && sendDialog.feeReview.equivalentUnresolved === true
                            ? "An identical transfer is unresolved. This is a new payment; both may settle."
                            : "If you repeat an unresolved payment, both may settle."
                        color: sendDialog.feeReview && sendDialog.feeReview.equivalentUnresolved === true
                            ? fieldTheme.warning : root.secondary
                        font.pixelSize: 11
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                    }

                    Text {
                        objectName: "sendConfirmBlocker"
                        Layout.fillWidth: true
                        visible: sendDialog.feeReview !== null && !sendDialog.canConfirm && !root.backgroundSyncBusy && !root.statusCheckPending
                            && !sendDialog.tipChangedSinceReview && !sendDialog.feeReviewBusy
                            && !sendDialog.autoReviewPending && !sendDialog.reviewBlocked
                            && !sendDialog.executePending && !sendDialog.executeFinished
                        text: !root.submissionEnabled
                            ? root.executionCodeText(root.executionBlocker)
                            : root.executionUnsafe
                                ? root.executionCodeText("request_quarantined")
                                : root.syncIncomplete
                                    ? root.executionCodeText("wallet_sync_incomplete")
                                    : "Confirmation is unavailable for this request."
                        color: root.secondary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }
                }

                FieldBusyIndicator {
                    objectName: "sendProgressIndicator"
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 40
                    visible: sendDialog.executePending || sendDialog.feeCalculating
                    running: visible
                }

                Text {
                    objectName: "sendResultAmountRecipient"
                    Layout.fillWidth: true
                    visible: sendDialog.executeFinished || sendDialog.executePending || sendDialog.feeCalculating
                    text: root.formatBaseUnits(sendDialog.amountBaseUnits)
                        + " → " + (sendDialog.foreignKeysMode
                            ? "another user's private account"
                            : sendDialog.recipientOwner === "mine"
                                ? root.transactionAccountLabel(sendDialog.recipientAccountId, sendDialog.recipientPrivacy)
                                : root.shortAccount(root.transactionDisplayAddress(sendDialog.recipientAccountId)))
                    color: root.primary
                    font.pixelSize: 14
                    wrapMode: Text.WrapAnywhere
                }

                Text {
                    objectName: "sendFeeLoadingText"
                    Layout.fillWidth: true
                    visible: sendDialog.feeCalculating
                    text: (root.backgroundSyncBusy ? "Waiting for private state sync…"
                        : sendDialog.preparing && !sendDialog.autoReviewPending ? "Preparing transaction…"
                        : "Calculating fee…") + " Nothing has been signed or sent."
                    color: root.secondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                Text {
                    objectName: "sendRecipientReceiptText"
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    visible: text.length > 0
                    // A foreign private credit waits for the recipient's
                    // wallet; submitted or unknown, it is never shown as
                    // received.
                    // Sender side (submitted / unknown) and recipient side are
                    // separate: a submitted foreign private send is still only
                    // pending for the recipient; a deshield to another user's
                    // existing public account needs nothing from them.
                    readonly property bool sentOrUnknown: !!sendDialog.executeOutcome
                        && (sendDialog.executeOutcome.state === "submitted"
                            || sendDialog.executeOutcome.state === "indeterminate")
                    text: !sentOrUnknown ? ""
                        : sendDialog.foreignKeysMode
                        ? "Recipient receipt: pending. The recipient's wallet still has to receive "
                          + "this payment; Field cannot confirm when it does. "
                          + (sendDialog.executeOutcome.state === "submitted"
                              ? "Submission is not receipt."
                              : "The submission outcome is also unknown: do not resend.")
                        : sendDialog.preparedKindAtExecution === "private_to_foreign_public_native_transfer"
                        ? "Recipient receipt: no action needed from the recipient. Their public "
                          + "account is credited when the transaction is included."
                          + (sendDialog.executeOutcome.state === "indeterminate"
                              ? " The submission outcome is unknown: do not resend." : "")
                        : ""
                    color: root.secondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                Text {
                    objectName: "sendExecuteOutcomeText"
                    textFormat: Text.PlainText
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: sendDialog.executeOutcomeText
                    color: !sendDialog.executeOutcome ? root.secondary
                        : sendDialog.executeOutcome.state === "indeterminate" ? fieldTheme.warning
                        : sendDialog.executeOutcome.state === "submitted" ? root.primary
                        : fieldTheme.error
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

            }
          }

          // Footer: always visible. Secondary on the left, primary right.
          RowLayout {
            id: sendFooter
            objectName: "sendFooter"
            visible: !sendDialog.executePending
            Layout.fillWidth: true
            spacing: 10

            DialogActionButton {
                objectName: "sendCloseButton"
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                text: sendDialog.executeFinished || !sendDialog.preparedTransaction
                    ? (sendDialog.reviewing || sendDialog.requestsMode ? "Close" : "Cancel")
                    : sendDialog.reviewBlocked || sendDialog.reviewIndeterminateCode.length
                        ? "Close · check Activity" : "Save for later"
                visible: !sendDialog.executePending
                enabled: !sendDialog.executePending
                onClicked: {
                    // Save is already a durable Core preparation; request its
                    // verified pending list now, before leaving foreground.
                    // Do not optimistically mark a draft from UI state.
                    if (text === "Save for later" && root.backend &&
                            root.backend.refreshPendingWalletTransactions)
                        root.backend.refreshPendingWalletTransactions()
                    sendDialog.close()
                }
            }

            // Durably resolves exactly this unsubmitted request (Field Core
            // confirms it Rejected). Never shown for an unknown outcome.
            DialogActionButton {
                objectName: "sendCancelRequestButton"
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                visualRole: "danger"
                text: "Cancel request"
                visible: !!sendDialog.preparedTransaction && sendDialog.reviewing && !sendDialog.feeCalculating
                    && !sendDialog.executePending && !sendDialog.executeFinished
                    && !sendDialog.reviewBlocked && !sendDialog.reviewIndeterminateCode.length
                enabled: visible && !!root.backend && !root.backend.sendCancelBusy
                    && !sendDialog.feeReviewBusy
                onClicked: {
                    var p = sendDialog.preparedTransaction
                    if (root.backend.refreshPendingWalletTransactions)
                        root.backend.refreshPendingWalletTransactions()
                    cancelPendingDialog.request = {requestId: String(p.requestId), kind: p.kind,
                        accountId: p.accountId, destinationAccountId: p.destinationAccountId,
                        amountLe16Hex: p.amountLe16Hex}
                    cancelPendingDialog.accountId = sendDialog.accountId
                    cancelPendingDialog.closeSendAfter = true
                    cancelPendingDialog.open()
                }
            }

            DialogActionButton {
                objectName: "sendConfirmButton"
                Accessible.name: "Confirm " + sendDialog.routeTitle.toLowerCase()
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                visualRole: "primary"
                visible: !sendDialog.executeFinished && !sendDialog.executePending
                    && sendDialog.feeReview !== null && !sendDialog.tipChangedSinceReview
                    && !sendDialog.feeReviewBusy && !sendDialog.autoReviewPending
                    && !sendDialog.autoReviewTimedOut && !sendDialog.reviewBlocked && !sendDialog.reviewIndeterminateCode.length
                text: sendDialog.executePending ? "Sending…" : "Confirm"
                enabled: sendDialog.canConfirm
                onClicked: sendDialog.confirmExecution()
            }
          }
        }
        }
    }

    Popup {
        id: zoneBindDialog
        objectName: "zoneBindDialog"
        modal: true
        focus: true
        anchors.centerIn: parent
        width: Math.min(560, root.width - 40)
        padding: 24
        closePolicy: Popup.CloseOnEscape

        // The zone the user is looking at; only this exact ID can be bound.
        readonly property string shownZone: root.zoneBinding.zoneId || ""

        background: Rectangle {
            color: fieldTheme.dialog
            radius: 16
            border.color: root.line
        }

        ColumnLayout {
            width: parent.width
            spacing: 12

            Text {
                text: "Bind wallet to verified zone"
                color: root.primary
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }

            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: root.secondary
                font.pixelSize: 12
                text: "Signatures are tied to a zone. Binding saves this reviewed zone in the "
                    + "wallet's configuration so it can never sign for a different one. "
                    + "Your keys and encrypted storage are not changed. Sending stays disabled."
            }

            // A fixed list of rows whose values are bindings: rebuilding the
            // delegates on every zone update left stale items in this closed
            // popup's layout (a crash on the next window resize).
            Repeater {
                model: ["Network", "Sequencer", "Zone ID", "Genesis hash", "Channel", "Verified"]

                ColumnLayout {
                    required property string modelData
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        text: modelData
                        color: root.secondary
                        font.pixelSize: 10
                    }
                    Text {
                        // Hex values in monospace; prose in the app font.
                        readonly property bool hex: modelData !== "Network"
                            && modelData !== "Verified"
                        Layout.fillWidth: true
                        wrapMode: hex ? Text.WrapAnywhere : Text.WordWrap
                        text: {
                            switch (modelData) {
                            case "Network": return root.zoneBinding.network || ""
                            case "Sequencer": return root.zoneBinding.sequencer || ""
                            case "Zone ID": return zoneBindDialog.shownZone
                            case "Genesis hash": return root.zoneBinding.genesisHash || ""
                            case "Channel": return root.zoneBinding.channelId || ""
                            default: return root.zoneBinding.source || ""
                            }
                        }
                        color: root.primary
                        font.pixelSize: 12
                        font.family: hex ? "Menlo" : Qt.application.font.family
                    }
                }
            }

            Text {
                objectName: "zoneBindResult"
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                visible: text.length > 0
                font.pixelSize: 12
                color: root.backend && root.backend.zoneBindingResult === "zone_bound"
                    ? root.cyan : fieldTheme.error
                text: {
                    var r = root.backend ? root.backend.zoneBindingResult : ""
                    if (!r)
                        return ""
                    if (r === "zone_bound")
                        return "Bound. Close and reopen this wallet to apply the zone."
                    return "Not bound: " + r
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                Item { Layout.fillWidth: true }

                DialogActionButton {
                    text: root.backend && root.backend.zoneBindingResult === "zone_bound"
                        ? "Close" : "Cancel"
                    onClicked: zoneBindDialog.close()
                }

                DialogActionButton {
                    visualRole: "primary"
                    objectName: "zoneBindConfirmButton"
                    text: root.backend && root.backend.zoneBindingBusy ? "Binding…" : "Bind wallet to this zone"
                    visible: !(root.backend && root.backend.zoneBindingResult === "zone_bound")
                    enabled: !!root.backend && !root.backend.zoneBindingBusy
                        && root.zoneBinding.code === "zone_bindable"
                        && zoneBindDialog.shownZone.length === 64
                    onClicked: root.backend.bindWalletZone(zoneBindDialog.shownZone)
                }
            }
        }
    }


    Popup {
        id: privateInboxDialog
        objectName: "privateInboxDialog"
        anchors.centerIn: parent
        modal: !dashboardDetached
        dim: !dashboardDetached
        focus: !dashboardDetached
        opacity: dashboardDetached ? 0 : 1
        enabled: !dashboardDetached
        width: Math.min(checkingList ? 300 : 530, root.width - 40)
        height: checkingList ? Math.min(158, Math.max(100, root.height - 40)) : Math.min(inboxHeader.implicitHeight + inboxContent.implicitHeight
                            + inboxFooter.implicitHeight + 26 + topPadding + bottomPadding,
                         Math.max(100, root.height - 40))
        padding: 24
        closePolicy: busy || checkingList || dashboardDetached ? Popup.NoAutoClose : Popup.CloseOnEscape
        readonly property bool checkingList: selectedPosition.length === 0 && !!root.backend
            && !root.privateInboxCatchup
            && (root.backend.privateInboxBusy || root.backend.privateInboxRefreshPending === true)
        property bool catchupListOnly: false
        property string expectedAccount: ""
        property string expectedStorage: ""
        property string selectedPosition: ""
        property string payerId: ""
        property string bufferPercent: "10"
        readonly property bool validBuffer: /^(0|[1-9][0-9]{0,2}|1000)$/.test(bufferPercent)
        onBufferPercentChanged: {
            if (receiptBufferField && receiptBufferField.text !== bufferPercent)
                receiptBufferField.text = bufferPercent
        }
        property bool submitting: false
        property string submissionTerms: ""
        property bool submissionHandoffTimedOut: false
        readonly property bool claimHandoffExact: !!outcome && root.isTxHash(outcome.txHash || "") &&
            (outcome.state === "included" || (outcome.state === "submitted" && !outcome.code))
        readonly property bool dashboardDetached: submitting && (busy || (!outcome || claimHandoffExact && !submissionHandoffTimedOut))
        function maybeFinishClaimHandoff() {
            if(!opened || !claimHandoffExact || submissionHandoffTimedOut || !matching)return
            // Keep the temporary dashboard card until the exact same durable
            // journal row appears. A hash alone or unrelated receipt is not enough.
            if(root.activityEntries.some(function(e){return e.requestId === "receipt:"+selectedPosition && e.kind==="private_receipt"
                && e.destinationAccountId===expectedAccount && (!payerId || e.feePayerId===payerId)
                && e.txHash===outcome.txHash &&
                (outcome.state==="included" ? e.outcome==="applied" :
                 ["submitted","applied","reverted"].indexOf(e.outcome)>=0)}))close()
        }
        onClaimHandoffExactChanged: if(claimHandoffExact)Qt.callLater(maybeFinishClaimHandoff)
        Connections {
            target: root
            function onActivityEntriesChanged() { Qt.callLater(privateInboxDialog.maybeFinishClaimHandoff) }
        }
        Timer {
            interval: 6000
            running: privateInboxDialog.opened && privateInboxDialog.claimHandoffExact && !privateInboxDialog.submissionHandoffTimedOut
            onTriggered: privateInboxDialog.submissionHandoffTimedOut=true
        }
        readonly property bool matching: root.liveAccountId.toLowerCase() === expectedAccount
            && root.storagePath === expectedStorage && root.liveAccountKind === "private"
            && root.walletState === "open" && !root.privacyMode && root.foreignPrivateTransferReleased
        readonly property bool busy: !!(root.backend && root.backend.privateReceiptBusy)
        readonly property var selected: root.privateInboxMessages.find(function(entry) {
            return entry.position === selectedPosition
        }) || null
        readonly property bool selectedRefund: !!selected && selected.creditKind === "fee_refund"
        readonly property bool selectedToken: !!selected && selected.creditKind === "token"
        readonly property bool receiptReviewUnknown: (!!selected && selected.reviewUnverified === true)
            || (!!review && review.ok === false && review.reviewOutcome !== "not_sent")
        readonly property bool currentReceiptReview: !busy && !receiptReviewUnknown && !!review && review.ok === true
            && review.payerId === payerId && review.bufferPercent === bufferPercent
            && (selectedToken ? review.creditKind === "token" && review.tokenDefinition === selected.tokenDefinition
                && review.tokenProgram === selected.tokenProgram && review.amountBaseUnits === selected.amountBaseUnits
                && /^[0-9a-f]{64}$/.test(review.publicationCommitment || "") && review.publicationCommitment === selected.publicationCommitment : review.creditKind !== "token")
        readonly property var review: {
            try {
                var value = root.backend && root.backend.privateReceiptReviewJson
                    ? JSON.parse(root.backend.privateReceiptReviewJson) : null
                return matching && value && value.accountId === expectedAccount
                    && value.position === selectedPosition ? value : null
            } catch(error) { return null }
        }
        readonly property var outcome: {
            try {
                var value = root.backend && root.backend.privateReceiptOutcomeJson
                    ? JSON.parse(root.backend.privateReceiptOutcomeJson) : null
                return matching && value && value.accountId === expectedAccount
                    && value.position === selectedPosition ? value : null
            } catch(error) { return null }
        }
        readonly property var publicPayers: root.accounts.filter(function(entry) {
            return entry.accountKind === "public" && /^[a-fA-F0-9]{64}$/.test(entry.accountId || "")
        })
        onMatchingChanged: if (!matching && visible && !busy) close()
        onBusyChanged: {
            // Backend clears busy just before publishing the correlated result.
            // Never close/cancel its review in that signal's synchronous stack.
            if (!busy) Qt.callLater(function(){
                if (busy) return
                if (!matching && visible) close()
                else if (!claimHandoffExact) submitting=false
            })
        }
        // Start the scoped read before the opening transition paints an old list.
        onAboutToShow: {
            catchupListOnly = root.privateInboxCatchup
            selectedPosition = ""
            payerId = ""
            bufferPercent = "10"
            receiptGasToggle.checked = false
            submitting = false
            submissionTerms = ""
            submissionHandoffTimedOut = false
            if (root.backend && root.backend.clearPrivateReceiptReview) root.backend.clearPrivateReceiptReview()
            root.refreshPrivateInbox()
        }
        onClosed: {
            catchupListOnly = false
            submitting=false
            submissionTerms=""
            submissionHandoffTimedOut=false
            if (root.backend && root.backend.clearPrivateReceiptReview) root.backend.clearPrivateReceiptReview()
        }
        function chooseEntry(position) {
            if (busy || checkingList || !matching || root.privateInboxCatchup || root.backgroundSyncBusy) return
            root.backend.clearPrivateReceiptReview()
            selectedPosition = position
            payerId = publicPayers.length === 1 ? publicPayers[0].accountId.toLowerCase() : ""
            bufferPercent = "10"
            receiptGasToggle.checked = false
            inboxScroll.contentItem.contentY = 0
        }
        function backToList() {
            if (busy) return
            root.backend.clearPrivateReceiptReview()
            selectedPosition = ""
            payerId = ""
            receiptGasToggle.checked = false
            inboxScroll.contentItem.contentY = 0
            root.refreshPrivateInbox()
        }

        background: Rectangle {
            color: fieldTheme.dialog
            radius: 16
            border.color: root.line
        }
        contentItem: Item {
          ColumnLayout {
            objectName: "privateInboxCheckingView"
            anchors.centerIn: parent
            width: parent.width
            visible: privateInboxDialog.checkingList
            spacing: 12
            FieldBusyIndicator {
                objectName: "privateInboxCheckingSpinner"
                Layout.alignment: Qt.AlignHCenter
                running: privateInboxDialog.checkingList
            }
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: "Checking private payments…"
                color: root.primary
                font.pixelSize: 14
            }
            Text {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: "Looking for incoming payments to this account."
                color: root.secondary
                font.pixelSize: 11
            }
          }
          ColumnLayout {
            objectName: "privateInboxReadyView"
            anchors.fill: parent
            visible: !privateInboxDialog.checkingList
            enabled: visible
            spacing: 13
            RowLayout {
                id: inboxHeader
                Layout.fillWidth: true
                DialogHeader {
                    Layout.fillWidth: true
                    title: privateInboxDialog.selectedPosition.length
                        ? (privateInboxDialog.selectedToken ? "Review token claim" : privateInboxDialog.selectedRefund ? "Review fee refund" : "Review private payment") : "Inbox"
                }
                UpstreamHelp { objectName: "privateInboxProposalHelp"; topic: "inbox" }
            }
            ScrollView {
                id: inboxScroll
                objectName: "privateInboxScroll"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredHeight: inboxContent.implicitHeight
                clip: true
                contentWidth: availableWidth
                contentHeight: inboxContent.implicitHeight
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ScrollBar.vertical.policy: ScrollBar.AsNeeded
                ColumnLayout {
                    id: inboxContent
                    width: inboxScroll.availableWidth
                    height: implicitHeight
                    spacing: 8
            Text {
                Layout.fillWidth: true
                text: root.transactionAccountLabel(privateInboxDialog.expectedAccount, "private")
                color: root.secondary
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
            Text {
                objectName: "privateInboxMessage"
                Layout.fillWidth: true
                visible: !privateInboxDialog.selectedPosition.length
                text: root.privateInboxCatchup ? (root.privateSyncState === "syncing"
                        ? "Catching up private history. Inbox updates when synchronization finishes."
                        : "Private history is incomplete. Sync to check for new payments.")
                    : root.backend && root.backend.privateInboxBusy ? "Checking private payments…"
                    : root.privateInboxSnapshot && (root.privateInboxSnapshot.ok === false || root.privateInboxSnapshot.listingAvailable === false) ? "Inbox could not be checked. Existing receipt records remain available."
                    : root.privateInboxSyncStale ? "Inbox may be out of date. Sync this private account to check for new payments."
                    : !root.privateInboxSnapshot ? "Check for private payments."
                    : root.privateInboxActionable.length ? "Pending private credits" : "No pending private payments."
                color: root.primary
                font.pixelSize: 15
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                visible: !privateInboxDialog.selectedPosition.length
                text: "Claim payments to add them to your balance. Fee refunds may be collected automatically on your next private spend."
                color: root.secondary
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
            ScrollView {
                id: privateInboxList
                objectName: "privateInboxList"
                visible: !privateInboxDialog.selectedPosition.length && root.privateInboxActionable.length > 0
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(inboxRows.implicitHeight, 288)
                clip: true
                contentWidth: availableWidth
                ColumnLayout {
                    id: inboxRows
                    width: privateInboxList.availableWidth
                    spacing: 8
                    Repeater {
                        objectName: "privateInboxEntries"
                        model: root.privateInboxActionable
                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: row.implicitHeight + 18
                            color: fieldTheme.inset
                            border.color: root.line
                            radius: 10
                            Item {
                                id: row
                                anchors.fill: parent
                                anchors.margins: 9
                                implicitHeight: Math.max(labels.implicitHeight, entryAction.implicitHeight)
                                Column {
                                    id: labels
                                    anchors.left: parent.left
                                    anchors.right: entryAction.left
                                    anchors.rightMargin: 12
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 4
                                    Text {
                                        objectName: "privateInboxEntryAmount"
                                        width: parent.width
                                        elide: Text.ElideRight
                                        text: root.receiptAmount(modelData)
                                            + (modelData.creditKind === "fee_refund" ? " · Fee refund" : "")
                                        color: root.primary
                                        font.weight: Font.DemiBold
                                        font.pixelSize: 14
                                    }
                                    Text {
                                        width: parent.width
                                        elide: Text.ElideRight
                                        text: modelData.status === "pending" && modelData.reviewUnverified === true ? "Fee review unverified"
                                            : modelData.status === "included" ? "Applied"
                                            : modelData.status === "submitted" ? "Submitted"
                                             : modelData.status === "indeterminate" ? "Outcome unknown" : modelData.status === "reverted" ? "Reverted"
                                            : modelData.creditKind === "fee_refund" ? "Awaiting collection" : "Awaiting claim"
                                        color: modelData.status === "indeterminate" ? fieldTheme.warning : root.secondary
                                        font.pixelSize: 12
                                    }
                                }
                                DialogActionButton {
                                    id: entryAction
                                    objectName: "privateInboxEntryButton"
                                    width: 90
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: modelData.status === "pending" ? "Review" : "Details"
                                    visualRole: enabled && modelData.status === "pending"
                                        && modelData.reviewUnverified !== true && !root.privateInboxSyncStale ? "primary" : "secondary"
                                    enabled: privateInboxDialog.matching && !privateInboxDialog.busy
                                        && !root.privateInboxCatchup && !root.backgroundSyncBusy
                                        && !(root.backend && root.backend.privateInboxBusy)
                                    onClicked: privateInboxDialog.chooseEntry(modelData.position)
                                }
                            }
                        }
                    }
                }
            }
            Text {
                objectName: "privateReceiptAmountDisplay"
                Layout.fillWidth: true
                visible: privateInboxDialog.selectedPosition.length > 0
                text: root.receiptAmount(privateInboxDialog.selected)
                color: root.primary
                font.pixelSize: 24
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }
            FieldBusyIndicator {
                objectName: "privateReceiptSpinner"
                Layout.alignment: Qt.AlignHCenter
                running: privateInboxDialog.busy
                visible: running
            }
            Text {
                Layout.fillWidth: true
                visible: privateInboxDialog.busy
                text: privateInboxDialog.submitting ? "Claiming payment… Keep Field Wallet open." : "Checking payment…"
                color: root.secondary
                wrapMode: Text.Wrap
            }
            DialogActionButton {
                id: receiptGasToggle
                objectName: "receiptGasToggle"
                Layout.fillWidth: true
                visible: privateInboxDialog.selectedPosition.length > 0 && !privateInboxDialog.busy
                    && !!privateInboxDialog.selected && (privateInboxDialog.selectedToken ||
                        (privateInboxDialog.selected.status === "pending" && !privateInboxDialog.outcome))
                checkable: true
                text: checked ? "Hide advanced details" : "Advanced details"
            }
            Text {
                objectName: "privateReceiptExactTokenAmount"
                Layout.fillWidth: true
                visible: receiptGasToggle.checked && privateInboxDialog.selectedToken
                text: !visible ? "" : (root.receiptTokenRaw(privateInboxDialog.selected) !== ""
                    ? "Exact token amount · " + root.receiptTokenRaw(privateInboxDialog.selected) + " raw units"
                    : "Exact token amount unavailable")
                color: root.secondary
                font.pixelSize: 12
                wrapMode: Text.WrapAnywhere
                textFormat: Text.PlainText
            }
            Text {
                objectName: "tokenReceiptDefinition"
                Layout.fillWidth: true
                visible: receiptGasToggle.checked && privateInboxDialog.selectedToken
                text: visible ? "Token definition · " + privateInboxDialog.selected.tokenDefinition
                    + "\nProgram · " + privateInboxDialog.selected.tokenProgram : ""
                font.pixelSize: 11
                color: root.secondary
                wrapMode: Text.WrapAnywhere
                textFormat: Text.PlainText
            }
            Text {
                objectName: "privateReceiptPrecisionWarning"
                Layout.fillWidth: true
                visible: privateInboxDialog.selectedToken && !root.receiptFungibleSymbol(privateInboxDialog.selected)
                    && !receiptGasToggle.checked
                text: "Display precision is unavailable. Open Advanced details to review the exact token amount before confirming."
                color: fieldTheme.warning
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
            ColumnLayout {
                visible: privateInboxDialog.selectedPosition.length > 0 && !privateInboxDialog.busy
                    && !!privateInboxDialog.selected && privateInboxDialog.selected.status === "pending"
                    && !(privateInboxDialog.review && privateInboxDialog.review.ok)
                    && !privateInboxDialog.outcome
                Layout.fillWidth: true
                spacing: 8
                Text {
                    Layout.fillWidth: true
                    text: privateInboxDialog.publicPayers.length === 1
                        ? "Fee payer · selected account" : "Fee payer · select a public account"
                    color: root.primary
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                }
                Text {
                    Layout.fillWidth: true
                    text: privateInboxDialog.selectedRefund
                        ? "Refunds may be collected on your next private spend. Claiming now incurs a separate network fee; the public fee payer is visible."
                        : privateInboxDialog.selectedToken
                            ? "Claim requires a synchronized holding of this token. The public fee payer is visible; the token balance is private."
                            : "This account pays the network fee and is publicly visible. The payment is received privately."
                    color: root.secondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
                Repeater {
                    objectName: "privateReceiptPayers"
                    model: privateInboxDialog.publicPayers
                    delegate: DialogActionButton {
                        required property var modelData
                        objectName: "privateReceiptPayerButton"
                        Layout.fillWidth: true
                        readonly property bool selectedPayer: privateInboxDialog.payerId === modelData.accountId.toLowerCase()
                        text: (selectedPayer ? "✓  " : "○  ") + root.transactionAccountLabel(modelData.accountId, "public")
                        visualRole: selectedPayer ? "primary" : "secondary"
                        onClicked: {
                            root.backend.clearPrivateReceiptReview()
                            privateInboxDialog.payerId = modelData.accountId.toLowerCase()
                        }
                    }
                }
                Text {
                    objectName: "privateReceiptReviewError"
                    Layout.fillWidth: true
                    visible: privateInboxDialog.receiptReviewUnknown ||
                        (!!privateInboxDialog.review && privateInboxDialog.review.ok === false)
                    text: {
                        var code = privateInboxDialog.review && privateInboxDialog.review.code
                            ? privateInboxDialog.review.code : "receipt_review_unverified"
                        return root.privateReceiptReviewFailureText(code, privateInboxDialog.receiptReviewUnknown)
                            + (receiptGasToggle.checked ? "\n" + code : "")
                    }
                    color: fieldTheme.error
                    wrapMode: Text.Wrap
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: receiptGasToggle.checked
                    Text {
                        text: "Fee buffer (%)"
                        color: root.secondary
                        font.pixelSize: 12
                    }
                    FieldTextField {
                        id: receiptBufferField
                        objectName: "privateReceiptFeeBuffer"
                        Layout.preferredWidth: 100
                        text: privateInboxDialog.bufferPercent
                        onTextEdited: privateInboxDialog.bufferPercent = text.trim()
                        validator: IntValidator { bottom: 0; top: 1000 }
                    }
                    Repeater {
                        model: ["0","10","25"]
                        delegate: DialogActionButton {
                            required property string modelData
                            text: modelData + "%"
                            visualRole: privateInboxDialog.bufferPercent === modelData ? "primary" : "secondary"
                            onClicked: {
                                privateInboxDialog.bufferPercent = modelData
                            }
                        }
                    }
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                visible: privateInboxDialog.currentReceiptReview
                spacing: 8
                Text {
                    Layout.fillWidth: true
                    text: "Network · " + root.compactNetworkLabel + "\nFee payer · "
                        + root.transactionAccountLabel(privateInboxDialog.payerId,"public")
                    color: root.secondary
                    wrapMode: Text.Wrap
                }
                Text {
                    objectName: "privateReceiptEstimate"
                    Layout.fillWidth: true
                    text: privateInboxDialog.review && privateInboxDialog.review.ok
                        ? "Estimated network fee: " + root.formatBaseUnits(privateInboxDialog.review.feeAtHead) : ""
                    color: root.primary
                    wrapMode: Text.Wrap
                }
                Text {
                    objectName: "privateReceiptMaximum"
                    Layout.fillWidth: true
                    text: privateInboxDialog.review && privateInboxDialog.review.ok
                        ? "Maximum debit (public payer): " + root.formatBaseUnits(privateInboxDialog.review.maxFee) : ""
                    color: root.primary
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                }
                Text {
                    Layout.fillWidth: true
                    text: "The public payer pays the fee; received funds stay private."
                    color: root.secondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
                Text {
                    objectName: "tokenReceiptTrustDisclosure"
                    Layout.fillWidth: true
                    visible: privateInboxDialog.selectedToken
                    text: visible && privateInboxDialog.review && privateInboxDialog.review.tokenTrust
                        ? "Source matched by Field. Claim proof binds the reviewed program image; "
                          + (privateInboxDialog.review.tokenTrust.mutable ? "the deployer can upgrade the program. " : "")
                          + "The sender's publication may be public."
                        : ""
                    color: fieldTheme.warning
                    wrapMode: Text.Wrap
                    font.pixelSize: 11
                }
                Text {
                    objectName: "privateReceiptAdvancedTerms"
                    Layout.fillWidth: true
                    visible: receiptGasToggle.checked
                    text: "Recipient address · " + root.transactionDisplayAddress(privateInboxDialog.expectedAccount)
                        + "\nRecipient account ID · " + privateInboxDialog.expectedAccount
                        + "\nFee payer address · " + root.transactionDisplayAddress(privateInboxDialog.payerId)
                        + "\nFee payer account ID · " + privateInboxDialog.payerId
                        + "\nReceipt position · " + privateInboxDialog.selectedPosition
                        + "\nZone · " + (root.zoneBinding.zoneId || "Not verified")
                        + "\nBuffer · " + privateInboxDialog.bufferPercent + "%"
                        + "\nReviewed reserve · " + root.formatBaseUnits(privateInboxDialog.review ? privateInboxDialog.review.reserveAtHead : "")
                        + "\nUnused reserve is refunded."
                        + (privateInboxDialog.selectedToken && privateInboxDialog.review && privateInboxDialog.review.tokenTrust ?
                            "\nImage · " + privateInboxDialog.review.tokenTrust.image : "")
                    textFormat: Text.PlainText
                    color: root.secondary
                    font.pixelSize: 11
                    wrapMode: Text.WrapAnywhere
                }
                GasDetails {
                    objectName: "receiptGas"
                    visible: receiptGasToggle.checked && privateInboxDialog.matching
                    executionLimit: visible && privateInboxDialog.review && privateInboxDialog.review.gasLimit
                    counters: visible && privateInboxDialog.review ? privateInboxDialog.review.estimatedGas || null : null
                }
                Text {
                    Layout.fillWidth: true
                    text: "An unfinalized payment can change if the chain reorganizes. Your fee limit still applies."
                    color: fieldTheme.warning
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }
                DialogActionButton {
                    objectName: "privateReceiptEditFeeButton"
                    Layout.fillWidth: true
                    visible: receiptGasToggle.checked
                    text: "Edit fee buffer"
                    onClicked: root.backend.clearPrivateReceiptReview()
                }
            }
            Text {
                objectName: "privateReceiptOutcome"
                Layout.fillWidth: true
                visible: privateInboxDialog.selectedPosition.length && !privateInboxDialog.busy
                    && (!!privateInboxDialog.outcome || (!!privateInboxDialog.selected && privateInboxDialog.selected.status !== "pending"))
                text: {
                    var state = privateInboxDialog.outcome ? privateInboxDialog.outcome.state
                        : privateInboxDialog.selected ? privateInboxDialog.selected.status : ""
                    if (state === "included") return privateInboxDialog.selectedToken ? "Tokens received · claim verified and balance synced." : "Received · claim verified and balance synced."
                    if (state === "submitted") return "Submitted · waiting for inclusion."
                    if (state === "reverted") return "Reverted · payment not credited."
                    if (state === "pending_review_required" || state === "not_sent") return "Not sent. Return to Inbox and review again."
                    return "Outcome unknown. Check status; do not claim again."
                }
                color: root.primary
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                visible: !!privateInboxDialog.selectedPosition.length && !privateInboxDialog.busy
                    && !!privateInboxDialog.selected && typeof privateInboxDialog.selected.actualFee === "string"
                text: privateInboxDialog.selected && typeof privateInboxDialog.selected.actualFee === "string"
                    ? "Actual fee: " + root.formatBaseUnits(privateInboxDialog.selected.actualFee)
                        + (typeof privateInboxDialog.selected.reportedRefund === "string"
                            ? " · Refund: " + root.formatBaseUnits(privateInboxDialog.selected.reportedRefund) : "")
                    : ""
                color: root.secondary
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                visible: !!privateInboxDialog.selectedPosition.length && !privateInboxDialog.busy
                    && !!privateInboxDialog.selected && !!privateInboxDialog.selected.txHash
                DialogActionButton {
                    text: "Copy hash"
                    enabled: privateInboxDialog.matching
                    onClicked: root.copyToClipboard(privateInboxDialog.selected.txHash)
                }
                DialogActionButton {
                    text: "Copy explorer link"
                    enabled: privateInboxDialog.matching && !!privateInboxDialog.selected
                        && !!root.explorerLink(privateInboxDialog.selected.txHash)
                    onClicked: root.copyToClipboard(root.explorerLink(privateInboxDialog.selected.txHash))
                }
            }
            DialogActionButton {
                objectName: "privateReceiptCheckStatus"
                Layout.fillWidth: true
                text: "Check status"
                visible: !!privateInboxDialog.selectedPosition.length && !privateInboxDialog.busy && (
                    !!privateInboxDialog.outcome && ["submitted","indeterminate"].indexOf(privateInboxDialog.outcome.state) >= 0
                    || !privateInboxDialog.outcome && !!privateInboxDialog.selected
                        && ["submitted","indeterminate"].indexOf(privateInboxDialog.selected.status) >= 0)
                enabled: privateInboxDialog.matching && !(root.backend && root.backend.privateInboxBusy)
                onClicked: root.backend.checkPrivateReceipt(privateInboxDialog.expectedAccount,privateInboxDialog.selectedPosition)
            }
                }
            }
            RowLayout {
                id: inboxFooter
                objectName: "privateInboxFooter"
                Layout.fillWidth: true
                DialogActionButton {
                    objectName: "privateInboxClose"
                    text: privateInboxDialog.selectedPosition.length ? "Back" : "Close"
                    Layout.fillWidth: true
                    enabled: !privateInboxDialog.busy
                    onClicked: {
                        if (privateInboxDialog.selectedPosition.length) privateInboxDialog.backToList()
                        else privateInboxDialog.close()
                    }
                }
                DialogActionButton {
                    objectName: "privateReceiptRefreshReviewStatus"
                    text: "Refresh receipt status"
                    Layout.fillWidth: true
                    visible: privateInboxDialog.selectedPosition.length > 0 && privateInboxDialog.receiptReviewUnknown
                        && !!privateInboxDialog.selected && privateInboxDialog.selected.status === "pending"
                    enabled: privateInboxDialog.matching && !privateInboxDialog.busy && !root.backgroundSyncBusy
                        && !(root.backend && root.backend.privateInboxBusy)
                    onClicked: root.refreshPrivateInbox()
                }
                DialogActionButton {
                    objectName: "privateReceiptCheckFeeButton"
                    Layout.fillWidth: true
                    visualRole: "primary"
                    text: "Check fee"
                    visible: privateInboxDialog.selectedPosition.length > 0 && !privateInboxDialog.busy
                        && !!privateInboxDialog.selected && privateInboxDialog.selected.status === "pending"
                        && !privateInboxDialog.receiptReviewUnknown
                        && !(privateInboxDialog.review && privateInboxDialog.review.ok)
                        && !privateInboxDialog.outcome
                    enabled: root.submissionEnabled && !root.privateInboxCatchup && privateInboxDialog.payerId.length > 0 && privateInboxDialog.validBuffer
                        && root.privateInboxSnapshot && root.privateInboxSnapshot.listingAvailable !== false
                        && privateInboxDialog.matching && !(root.backend && root.backend.privateInboxBusy)
                    onClicked: root.backend.reviewPrivateReceipt(privateInboxDialog.expectedAccount,
                        privateInboxDialog.selectedPosition, privateInboxDialog.payerId, privateInboxDialog.bufferPercent)
                }
                DialogActionButton {
                    objectName: "privateReceiptClaimButton"
                    Layout.fillWidth: true
                    visualRole: "primary"
                    text: privateInboxDialog.selectedToken ? "Confirm token claim" : "Confirm claim"
                    visible: privateInboxDialog.currentReceiptReview
                    enabled: privateInboxDialog.matching && root.submissionEnabled && !privateInboxDialog.busy
                        && !root.privateInboxCatchup && privateInboxDialog.currentReceiptReview
                        && (!privateInboxDialog.selectedToken ||
                            (root.receiptTokenRaw(privateInboxDialog.selected) !== "" &&
                                (!!root.receiptFungibleSymbol(privateInboxDialog.selected) || receiptGasToggle.checked)))
                        && !(root.backend && root.backend.privateInboxBusy)
                    onClicked: {
                        privateInboxDialog.submissionHandoffTimedOut=false
                        privateInboxDialog.submissionTerms=(privateInboxDialog.selectedToken?"Token claim":privateInboxDialog.selectedRefund?"Fee refund claim":"Private payment claim")
                            + " · " + root.receiptAmount(privateInboxDialog.review)
                            + " · To " + root.activityNamedAccount(privateInboxDialog.expectedAccount)
                            + " · Fee payer " + root.activityNamedAccount(privateInboxDialog.payerId)
                        privateInboxDialog.submitting = true
                        root.backend.claimPrivateReceipt(privateInboxDialog.expectedAccount,
                            privateInboxDialog.selectedPosition,privateInboxDialog.review.approvalDigest)
                        if(!privateInboxDialog.busy && !privateInboxDialog.outcome)privateInboxDialog.submitting=false
                    }
                }
                DialogActionButton {
                    objectName: "privateInboxRefresh"
                    text: root.privateInboxCatchup ? "Sync" : "Refresh"
                    visible: !privateInboxDialog.selectedPosition.length
                    Layout.fillWidth: true
                    enabled: privateInboxDialog.matching && !privateInboxDialog.busy
                        && !root.backgroundSyncBusy && !(root.backend && root.backend.privateInboxBusy)
                    onClicked: {
                        if (root.privateInboxCatchup && root.backend && root.backend.syncPrivateBalance)
                            root.backend.syncPrivateBalance()
                        else root.refreshPrivateInbox()
                    }
                }
            }
          }
        }
    }

    function openTokenAsset(definition, send, receive, trackedRecord, recipientChoice) {
        if ((liveAccountKind !== "public" && liveAccountKind !== "private") || !accountControlsEnabled) return
        tokenDialog.accountId = liveAccountId
        tokenDialog.pendingDefinition = definition
        tokenDialog.trackedRecord = trackedRecord || null
        tokenDialog.pendingSend = send
        tokenDialog.pendingReceive = receive === true
        tokenDialog.pendingRecipientChoice = recipientChoice || null
        tokenDialog.open()
    }

    component TokenAssetPicker: ColumnLayout {
        id: picker
        required property bool sending
        readonly property int assetCount: choices.count
        Layout.fillWidth: true
        visible: (root.liveAccountKind === "public" || root.liveAccountKind === "private")
            && root.accountControlsEnabled && choices.count > 0
        Repeater {
            id: choices
            model: {
                if (!root.backend || (root.liveAccountKind !== "public" && root.liveAccountKind !== "private")) return []
                try {
                    return JSON.parse(root.backend.trackedAssetsJson || "[]").filter(function(a) {
                        return a.state !== "other_zone" && a.definitionId &&
                            (!a.accountId || a.accountId === root.liveAccountId) &&
                            (root.liveAccountKind !== "private" || (a.accountId === root.liveAccountId &&
                                a.state === "ready" && a.holdingStatus === "initialized"))
                    })
                } catch(e) { return [] }
            }
            delegate: FieldActionButton {
                required property var modelData
                objectName: picker.sending ? "tokenAssetSendChoice" : "tokenAssetReceiveChoice"
                text: (picker.sending ? "Send " : "Receive ") + (modelData.symbol || modelData.name || "token")
                    + (modelData.symbol && modelData.name ? " · " + modelData.name : " · " + modelData.definitionId.slice(0,10) + "…")
                onClicked: {
                    var sending = picker.sending
                    var asset = modelData
                    var choice = sending ? {privacy: sendDialog.recipientPrivacy, owner: sendDialog.recipientOwner,
                        recipient: sendDialog.foreignKeysMode ? "" : sendDialog.recipientAccountId} : null
                    if (sending) sendDialog.close()
                    else receiveDialog.close()
                    root.openTokenAsset(asset.definitionId, sending, !sending, asset, choice)
                }
            }
        }
    }

    function openDraftsEntry(expectedAccount, expectedKind) {
        if (!pendingListsAvailable || liveAccountId !== expectedAccount ||
                liveAccountKind !== expectedKind)
            return
        if (walletProgramDrafts.length === 1 && !savedWalletRecords.length) {
            openWalletProgramDraft(walletProgramDrafts[0].requestId)
            return
        }
        if (savedWalletRecords.length || walletProgramDrafts.length)
            openWalletDrafts(expectedAccount, expectedKind)
        else {
            emptyDraftsDialog.expectedAccount = expectedAccount
            emptyDraftsDialog.expectedKind = expectedKind
            emptyDraftsDialog.open()
            backend.refreshPendingWalletTransactions()
        }
    }

    function openWalletDrafts(expectedAccount, expectedKind) {
        if (!pendingListsAvailable || liveAccountId !== expectedAccount ||
                liveAccountKind !== expectedKind)
            return
        sendDialog.accountId = expectedAccount
        sendDialog.accountKind = expectedKind
        sendDialog.requestsMode = true
        sendDialog.enteredDraftList = true
        sendDialog.open()
        backend.refreshPendingWalletTransactions()
    }

    Popup {
        id: emptyDraftsDialog
        objectName: "emptyDraftsDialog"
        modal: true
        focus: true
        anchors.centerIn: parent
        width: Math.min(440, root.width - 40)
        padding: 24
        closePolicy: Popup.CloseOnEscape
        property string expectedAccount: ""
        property string expectedKind: ""
        readonly property bool matchingAccount: root.liveAccountId === expectedAccount
            && root.liveAccountKind === expectedKind
        onMatchingAccountChanged: if (!matchingAccount && visible) close()

        background: Rectangle {
            color: fieldTheme.dialog
            radius: 16
            border.color: root.line
        }

        ColumnLayout {
            width: parent.width
            spacing: 14
            DialogHeader {
                Layout.fillWidth: true
                title: "Drafts"
            }
            Text {
                objectName: "emptyDraftsMessage"
                Layout.fillWidth: true
                text: root.backend && root.backend.sendRecoveryError ? "Drafts could not be checked."
                    : root.savedWalletRecords.length ? "Drafts are available."
                    : root.backgroundSyncBusy || (root.backend && (root.backend.sendRecoveryBusy || root.backend.sendCancelBusy))
                        ? "Checking drafts…" : "No drafts for this account."
                color: root.primary
                font.pixelSize: 15
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }
            Text {
                objectName: "emptyDraftsExplanation"
                Layout.fillWidth: true
                text: "Drafts are transactions you've prepared but haven't sent. Review and send them when you're ready."
                color: root.secondary
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                DialogActionButton {
                    objectName: "emptyDraftsClose"
                    Layout.fillWidth: true
                    text: "Close"
                    onClicked: emptyDraftsDialog.close()
                }
                DialogActionButton {
                    objectName: "emptyDraftsReview"
                    Layout.fillWidth: true
                    text: "View drafts"
                    visualRole: "primary"
                    visible: root.savedWalletRecords.length > 0 && emptyDraftsDialog.matchingAccount
                    enabled: visible && root.pendingListsAvailable
                    onClicked: {
                        var id = emptyDraftsDialog.expectedAccount
                        var kind = emptyDraftsDialog.expectedKind
                        emptyDraftsDialog.close()
                        Qt.callLater(function() { root.openWalletDrafts(id, kind) })
                    }
                }
            }
        }
    }

    function openFirstAppApproval() {
        if (!pendingListsAvailable || !appApprovalRecords.length || approvalError.length) return
        openAppApproval(appApprovalRecords[0].requestId)
    }
    function openAppApproval(id) {
        if (!pendingListsAvailable || approvalError.length || !appApprovalRecords.some(function(r){return r.requestId === id})) return
        selectedApprovalRequestId = id
        openCurrentAppRequest(providerApprovalKey)
    }
    function switchToRequestAccount(id,kind) {
        if (!pendingListsAvailable || backgroundSyncBusy || approvalError.length || privacyMode ||
            !otherAppRequestAccounts.some(function(a){return a.accountId===id && a.accountKind===kind})) return
        emptyRequestsDialog.close()
        // Only the account changes. The user must open Requests there and
        // explicitly review; no stale cross-account dialog is carried over.
        selectDashboardAccount(id)
    }
    function openWalletProgramDraft(id) {
        if (!pendingListsAvailable || !walletProgramDrafts.some(function(r) { return r.requestId === id })) return
        selectedApprovalRequestId = id
        if (sendDialog.visible) sendDialog.close()
        Qt.callLater(function() {
            if (activeApproval && activeApproval.requestId === id && walletTokenApproval
                    && walletProgramDrafts.some(function(r) { return r.requestId === id }))
                openCurrentAppRequest(providerApprovalKey)
        })
    }

    function openCurrentAppRequest(expectedKey) {
        if (!pendingListsAvailable || !activeApproval || approvalError.length || !expectedKey ||
                providerApprovalKey !== expectedKey || !requestMatchesAccount(activeApproval,liveAccountId,liveAccountKind))
            return
        if (backend && backend.clearProviderReview)
            backend.clearProviderReview()
        if (walletTokenApproval) {
            walletFeeEntryKey = expectedKey
            walletReviewNoticeContext = {id: String(activeApproval.requestId), storage: storagePath,
                account: liveAccountId, zone: zoneBinding ? zoneBinding.zoneId : ""}
        } else walletReviewNoticeContext = null
        openedProviderApprovalKey = expectedKey
        if (walletTokenApproval) Qt.callLater(beginWalletFeeOnOpen)
    }

    Popup {
        id: missingTokenReviewNotice
        objectName: "missingTokenReviewNotice"
        modal: true
        focus: true
        anchors.centerIn: parent
        width: Math.min(360, root.width - 40)
        padding: 16
        closePolicy: Popup.CloseOnEscape
        background: Rectangle { color: fieldTheme.dialog; radius: 16; border.color: root.line }
        ColumnLayout {
            width: parent.width
            spacing: 12
            DialogHeader { Layout.fillWidth: true; title: "Review needs attention" }
            Text {
                Layout.fillWidth: true
                text: root.walletReviewNoticeText
                color: root.secondary
                font.pixelSize: 13
                wrapMode: Text.WordWrap
            }
            DialogActionButton {
                Layout.alignment: Qt.AlignRight
                Layout.preferredWidth: 120
                Layout.preferredHeight: 40
                text: "Close"
                onClicked: missingTokenReviewNotice.close()
            }
        }
    }

    Popup {
        id: emptyRequestsDialog
        objectName: "emptyRequestsDialog"
        modal: true
        focus: true
        anchors.centerIn: parent
        width: Math.min(440, root.width - 40)
        padding: 24
        closePolicy: Popup.CloseOnEscape

        background: Rectangle {
            color: fieldTheme.dialog
            radius: 16
            border.color: root.line
        }

        ColumnLayout {
            width: parent.width
            spacing: 14
            DialogHeader {
                Layout.fillWidth: true
                title: "Requests"
                subtitle: root.selectedAccountName()
            }
            Text {
                objectName: "emptyRequestsMessage"
                Layout.fillWidth: true
                text: root.approvalError.length ? "App requests could not be checked."
                    : root.appApprovalRecords.length ? (root.appApprovalRecords.length === 1 ? "An app proposal is ready for review." : root.appApprovalRecords.length + " app requests for this account.")
                    : root.approvalBusy || root.backgroundSyncBusy ? "Checking app requests…"
                    : root.otherAppRequestCount ? "No pending requests for this account." : "No pending app requests."
                color: root.primary
                font.pixelSize: 15
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }
            Text {
                objectName: "emptyRequestsExplanation"
                Layout.fillWidth: true
                text: "Connected apps can propose transactions here. Field never signs or sends without your confirmation."
                color: root.secondary
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
            // For multiple requests, list only this account's app proposals.
            // Other accounts get a non-approving switch action below.
            ScrollView {
                id: ownRequestsScroll
                Layout.fillWidth: true
                contentWidth: availableWidth
                Layout.preferredHeight: Math.min(200, requestRows.implicitHeight)
                visible: root.appApprovalRecords.length > 1 && !root.approvalError.length
                clip: true
                ColumnLayout {
                    id: requestRows
                    width: Math.max(0, ownRequestsScroll.availableWidth)
                    Repeater {
                        objectName: "accountAppRequestsRepeater"
                        model: root.appApprovalRecords
                        DialogActionButton {
                            required property var modelData
                            Layout.fillWidth: true
                            objectName: "accountAppRequestReview"
                            text: "Review " + root.safeAppIdentity(modelData.moduleName) + " · #" + modelData.requestId
                            visualRole: "primary"
                            enabled: root.pendingListsAvailable && !root.approvalError.length
                            onClicked: {
                                var id=modelData.requestId
                                emptyRequestsDialog.close()
                                Qt.callLater(function(){root.openAppApproval(id)})
                            }
                        }
                    }
                }
            }
            Text {
                objectName: "otherAccountRequestsHeading"
                Layout.fillWidth: true
                visible: root.otherAppRequestCount > 0 && !root.approvalError.length
                text: "Other accounts · " + root.otherAppRequestCount
                color: root.secondary
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }
            ScrollView {
                id: otherRequestsScroll
                Layout.fillWidth: true
                contentWidth: availableWidth
                Layout.preferredHeight: Math.min(176, otherRequestRows.implicitHeight)
                visible: root.otherAppRequestAccounts.length > 0 && !root.approvalError.length
                clip: true
                ColumnLayout {
                    id: otherRequestRows
                    width: Math.max(0, otherRequestsScroll.availableWidth)
                    Repeater {
                        objectName: "otherAppRequestAccountsRepeater"
                        model: root.otherAppRequestAccounts
                        DialogActionButton {
                            required property var modelData
                            objectName: "switchToRequestAccountButton"
                            Layout.fillWidth: true
                            text: "Switch to " + modelData.name + " · " + modelData.count
                            visualRole: !root.appApprovalRecords.length && root.otherAppRequestAccounts.length === 1 ? "primary" : "secondary"
                            enabled: root.pendingListsAvailable && !root.backgroundSyncBusy && !root.approvalError.length
                            onClicked: root.switchToRequestAccount(modelData.accountId,modelData.accountKind)
                        }
                    }
                }
            }
            Text {
                Layout.fillWidth: true
                visible: root.otherAppRequestAccounts.length > 0 && !root.approvalError.length
                text: "Switch accounts, then open Requests there to review."
                color: root.secondary
                font.pixelSize: 11
                wrapMode: Text.Wrap
            }
            Text {
                Layout.fillWidth: true
                visible: root.unknownAppRequestCount > 0 && !root.approvalError.length
                text: "Some request accounts are unavailable. Refresh the wallet before reviewing them."
                color: root.secondary
                font.pixelSize: 11
                wrapMode: Text.Wrap
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                DialogActionButton {
                    objectName: "emptyRequestsClose"
                    Layout.fillWidth: true
                    text: "Close"
                    onClicked: emptyRequestsDialog.close()
                }
                DialogActionButton {
                    objectName: "emptyRequestsReview"
                    Layout.fillWidth: true
                    text: "Review request"
                    visualRole: "primary"
                    visible: root.appApprovalRecords.length === 1 && !root.privacyMode && !root.approvalError.length
                    enabled: visible && root.pendingListsAvailable
                    onClicked: {
                        emptyRequestsDialog.close()
                        Qt.callLater(function() { root.openFirstAppApproval() })
                    }
                }
            }
        }
    }

    Popup {
        id: receiveDialog
        objectName: "receiveDialog"
        modal: true
        focus: true
        anchors.centerIn: parent
        width: Math.min(520, root.width - 40)
        padding: 24
        closePolicy: Popup.CloseOnEscape
        property bool keyWaitExpired: false
        function requestInitialKey() {
            if (addressKind !== "public" || root.privacyMode || !root.backend
                    || !root.backend.refreshReceiveInitialKey
                    || accountId.toLowerCase() !== root.liveAccountId.toLowerCase()
                    || root.walletState !== "open")
                return
            keyWaitExpired = false
            receiveKeyDeadline.restart()
            root.backend.refreshReceiveInitialKey(accountId)
        }
        Timer {
            id: receiveKeyDeadline
            interval: 35000
            repeat: false
            onTriggered: receiveDialog.keyWaitExpired = true
        }
        onClosed: {
            expanded = false
            receiveKeyDeadline.stop()
            keyWaitExpired = false
        }
        // Fresh lookup each time: the key is never carried over from an
        // earlier opening or another account.
        onOpened: {
            root.refreshExecutionAvailability()
            requestInitialKey()
            requestPrivateKeys()
        }
        // Private accounts: receive keys (public keys only), while the
        // foreign private route is released.
        Connections {
            target: root
            function onForeignPrivateTransferReleasedChanged() {
                if (receiveDialog.opened && root.foreignPrivateTransferReleased)
                    receiveDialog.requestPrivateKeys()
            }
        }
        function requestPrivateKeys() {
            if (addressKind !== "private" || root.privacyMode || !root.backend
                    || !root.foreignPrivateTransferReleased
                    || !root.backend.refreshReceivePrivateKeys
                    || accountId.toLowerCase() !== root.liveAccountId.toLowerCase()
                    || root.walletState !== "open")
                return
            root.backend.refreshReceivePrivateKeys(accountId)
        }
        readonly property string privateKeysText: {
            if (addressKind !== "private" || !root.foreignPrivateTransferReleased
                    || root.privacyMode || root.walletState !== "open"
                    || root.liveAccountKind !== "private"
                    || !root.backend || !root.backend.receivePrivateKeysJson)
                return ""
            try {
                var value = JSON.parse(root.backend.receivePrivateKeysJson)
                var id = accountId.toLowerCase()
                return value.accountId === id && value.state === "ready"
                    && root.liveAccountId.toLowerCase() === id
                    && /^[0-9a-f]{64}\n[0-9a-f]{2368}\n$/.test(value.shareText || "")
                    ? value.shareText : ""
            } catch (error) {
                return ""
            }
        }

        property string accountId: ""
        property string accountKind: ""
        property string addressKind: ""
        property bool expanded: false
        readonly property var publicReadiness: root.readinessFor(accountId, addressKind)
        readonly property bool publicExists: addressKind === "public"
            && publicReadiness !== null && publicReadiness.state === "ready"
        readonly property string networkLabel: root.zoneBinding.code === "zone_already_bound"
            && !root.zoneBinding.pendingReopen && root.zoneBinding.network
            ? root.zoneBinding.network : "Not bound to a verified zone"
        // Shown and copied: canonical Base58 for a public account.
        readonly property string address:
            root.accountAddress(accountId, addressKind)

        // The backend's answer, used only when it names this dialog's account,
        // which is still the selected public account.
        readonly property var initialKeyState: {
            if (addressKind !== "public" || !root.backend
                    || !root.backend.receiveInitialKeyJson)
                return null
            try {
                var value = JSON.parse(root.backend.receiveInitialKeyJson)
                var id = accountId.toLowerCase()
                return value.accountId === id
                    && root.liveAccountId.toLowerCase() === id
                    && root.liveAccountKind === "public"
                    ? value : null
            } catch (error) {
                return null
            }
        }
        onInitialKeyStateChanged: {
            if (initialKeyState && initialKeyState.state !== "loading") {
                receiveKeyDeadline.stop()
                keyWaitExpired = false
            }
        }
        // Canonical upstream text (type byte + commitment, 66 lowercase hex),
        // or "" when not verified for this account.
        readonly property string initialKey:
            initialKeyState && initialKeyState.state === "ready"
                && /^[0-9a-f]{66}$/.test(initialKeyState.initialKey || "")
                ? initialKeyState.initialKey : ""

        background: Rectangle {
            color: fieldTheme.dialog
            radius: 16
            border.color: root.line
        }

        ColumnLayout {
            width: parent.width
            spacing: 16

            DialogHeader {
                Layout.fillWidth: true
                objectName: "receiveHeader"
                title: "Receive"
                subtitle: (receiveDialog.addressKind === "private" ? "Private account" : "Public account")
                    + " · " + receiveDialog.networkLabel
            }

            TokenAssetPicker { objectName: "receiveTokenAssetPicker"; sending: false }

            Text {
                Layout.fillWidth: true
                text: receiveDialog.addressKind === "private" ? "Private account address" : "Receiving address"
                color: root.secondary
                font.pixelSize: 12
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: receiveAddressText.implicitHeight + 24
                radius: 8
                color: fieldTheme.inset
                border.color: root.line

                Text {
                    id: receiveAddressText
                    objectName: "receiveAddressText"
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 12
                    text: root.privacyMode ? "Hidden in Privacy Mode" : receiveDialog.address
                    textFormat: Text.PlainText
                    color: root.primary
                    font.family: "Monospace"
                    font.pixelSize: 14
                    wrapMode: Text.WrapAnywhere
                }
            }

            Text {
                Layout.fillWidth: true
                text: receiveDialog.addressKind === "public"
                    ? "Public addresses and transfers are visible on chain."
                    : "A private address alone is not a foreign-wallet receive code."
                color: root.secondary
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            Text {
                objectName: "receiveAdmissionGuidance"
                Layout.fillWidth: true
                visible: receiveDialog.addressKind === "public"
                text: receiveDialog.publicExists
                    ? "On-chain account verified. Its Base58 address is enough for ordinary transfers; existence does not guarantee acceptance."
                    : receiveDialog.publicReadiness && receiveDialog.publicReadiness.state === "checking"
                        ? "Checking on-chain account status. A first deposit may need the initial public key."
                        : "On-chain account not confirmed. If it has never received funds, its first deposit may need the initial public key."
                color: receiveDialog.publicExists ? root.secondary : fieldTheme.warning
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            DialogActionButton {
                objectName: "receiveAdvancedToggle"
                Layout.fillWidth: true
                visible: receiveDialog.publicExists
                text: receiveDialog.expanded ? "Hide advanced details" : "Advanced details"
                onClicked: receiveDialog.expanded = !receiveDialog.expanded
            }

            // Public accounts only: private accounts have no initial public key.
            ColumnLayout {
                objectName: "receiveInitialKeySection"
                visible: receiveDialog.addressKind === "public"
                    && (!receiveDialog.publicExists || receiveDialog.expanded)
                Layout.fillWidth: true
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Text {
                        text: "Initial public key"
                        color: root.secondary
                        font.pixelSize: 13
                    }
                    UpstreamHelp { objectName: "receivePublicProposalHelp"; topic: "publicReceive" }
                    Item { Layout.fillWidth: true }
                }

                Text {
                    objectName: "receiveInitialKeyExplanation"
                    Layout.fillWidth: true
                    text: "For a first deposit, share this key with a sender that supports initial-key evidence (such as the upstream LEZ wallet). It cannot spend funds."
                    color: root.secondary
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }

                Text {
                    objectName: "receiveInitialKeyText"
                    Layout.fillWidth: true
                    visible: receiveDialog.initialKey.length > 0
                    text: root.privacyMode ? "Hidden in Privacy Mode"
                                           : receiveDialog.initialKey
                    color: root.primary
                    font.family: "Monospace"
                    font.pixelSize: 12
                    wrapMode: Text.WrapAnywhere
                }

                Text {
                    objectName: "receiveInitialKeyStatus"
                    Layout.fillWidth: true
                    visible: receiveDialog.initialKey.length === 0
                    text: receiveDialog.initialKeyState
                            && receiveDialog.initialKeyState.state === "loading"
                            && !receiveDialog.keyWaitExpired
                        ? "Loading the initial public key…"
                        : receiveDialog.keyWaitExpired
                            ? "Initial key lookup timed out. Retry the lookup."
                            : "The initial public key is unavailable. A first deposit may still require it."
                    color: root.secondary
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }

                DialogActionButton {
                    objectName: "receiveInitialKeyRetryButton"
                    text: "Retry key lookup"
                    visible: receiveDialog.initialKey.length === 0
                        && (receiveDialog.keyWaitExpired || !receiveDialog.initialKeyState
                            || receiveDialog.initialKeyState.state !== "loading")
                    enabled: visible && !root.privacyMode
                        && root.liveAccountKind === "public"
                        && receiveDialog.accountId.toLowerCase() === root.liveAccountId.toLowerCase()
                        && root.walletState === "open"
                    onClicked: receiveDialog.requestInitialKey()
                }

                DialogActionButton {
                    id: receiveInitialKeyCopyButton
                    objectName: "receiveInitialKeyCopyButton"
                    text: "Copy initial public key"
                    Layout.preferredWidth: 200
                    enabled: visible && !root.privacyMode
                        && receiveDialog.initialKey.length > 0
                    onClicked: {
                        if (!receiveDialog.initialKey.length)
                            return
                        root.copyToClipboard(receiveDialog.initialKey)
                        text = "Initial key copied"
                    }
                }
            }

            // Private payments are pending until the recipient claims them.
            Text {
                objectName: "receivePrivateInboxNotice"
                Layout.fillWidth: true
                visible: receiveDialog.addressKind === "private"
                textFormat: Text.PlainText
                text: root.foreignPrivateTransferReleased
                    ? "Claim incoming private payments from Inbox before spending them."
                    : "Private payments Inbox is currently unavailable. Pending payments cannot be spent until you claim them."
                color: root.secondary
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            // Private accounts: receive keys for other users' wallets.
            ColumnLayout {
                objectName: "receivePrivateKeysSection"
                visible: receiveDialog.addressKind === "private"
                Layout.fillWidth: true
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Text {
                        text: "Receive keys"
                        color: root.secondary
                        font.pixelSize: 13
                    }
                    UpstreamHelp { objectName: "receivePrivateProposalHelp"; topic: "privateReceive" }
                    Item { Layout.fillWidth: true }
                }

                Text {
                    objectName: "receivePrivateKeysExplanation"
                    Layout.fillWidth: true
                    text: root.foreignPrivateTransferReleased
                        ? "Copy and share both public receive keys together. They cannot spend funds. "
                          + "An account address alone cannot receive a foreign private payment."
                        : "Wait until Inbox is available before sharing your receive keys. "
                          + "Incoming private payments must be claimed before they can be spent."
                    color: root.secondary
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }
            }

            // Footer: Close on the left, copy actions on the right.
            RowLayout {
                objectName: "receiveFooter"
                Layout.fillWidth: true
                spacing: 10

                DialogActionButton {
                    id: receiveCloseButton
                    objectName: "receiveCloseButton"
                    text: "Close"
                    Layout.preferredWidth: 100
                    onClicked: receiveDialog.close()
                }

                Item { Layout.fillWidth: true }

                DialogActionButton {
                    objectName: "receivePrivateKeysCopyButton"
                    visible: receiveDialog.addressKind === "private"
                        && root.foreignPrivateTransferReleased
                    visualRole: "primary"
                    text: "Copy receive keys"
                    Layout.preferredWidth: 160
                    enabled: visible && !root.privacyMode
                        && receiveDialog.privateKeysText.length > 0
                    onClicked: {
                        if (!receiveDialog.privateKeysText.length)
                            return
                        root.copyToClipboard(receiveDialog.privateKeysText)
                        text = "Keys copied"
                    }
                }

                DialogActionButton {
                    id: receiveCopyButton
                    objectName: "receiveCopyButton"
                    visible: receiveDialog.addressKind !== "private" || !root.foreignPrivateTransferReleased
                    visualRole: "primary"
                    text: "Copy address"
                    Layout.preferredWidth: 130
                    enabled: !root.privacyMode
                        && receiveDialog.address.length > 0
                    onClicked: {
                        root.copyToClipboard(receiveDialog.address)
                        text = "Copied"
                    }
                }
            }
        }
    }

    Popup {
        id: accountManager
        objectName: "accountManager"
        palette.window: root.panel
        palette.button: fieldTheme.accentSoft
        palette.buttonText: root.primary
        palette.base: fieldTheme.inset
        palette.text: root.primary
        parent: Overlay.overlay
        width: Math.min(620, parent ? parent.width - 32 : 620)
        height: Math.min(540, parent ? parent.height - 32 : 540)
        anchors.centerIn: parent
        modal: true
        focus: true
        padding: 20
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: Rectangle {
            radius: 18
            color: root.panel
            border.color: root.line
        }
        contentItem: ColumnLayout {
            spacing: 12
            RowLayout {
                Layout.fillWidth: true
                Text {
                    Layout.fillWidth: true
                    text: "Accounts in " + root.currentWalletLabel
                    color: root.primary
                    font.pixelSize: 20
                    elide: Text.ElideRight
                }
                DialogActionButton { text: "Done"; onClicked: accountManager.close() }
            }
            Text {
                Layout.fillWidth: true
                text: root.accountSummary() + ". Names and selection are saved for this wallet."
                color: root.secondary
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                ListView {
                    objectName: "managedAccountList"
                    model: root.accounts
                    spacing: 10
                    delegate: Rectangle {
                        required property var modelData
                        width: ListView.view.width
                        height: 112
                        radius: 12
                        color: fieldTheme.inset
                        border.color: modelData.accountId === root.liveAccountId ? root.cyan : root.line
                        ColumnLayout {
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 4
                            RowLayout {
                                Layout.fillWidth: true
                                TextField {
                                    Layout.fillWidth: true
                                    text: modelData.name || "Account"
                                    maximumLength: 64
                                    color: root.primary
                                    selectByMouse: true
                                    background: Rectangle { color: fieldTheme.inset; radius: 6; border.color: root.line }
                                    onEditingFinished: {
                                        var newName = text.trim()
                                        if (newName.length && newName !== modelData.name)
                                            root.backend.renameAccount(modelData.accountId, newName)
                                    }
                                }
                                Text {
                                    objectName: "managedAccountReadiness"
                                    readonly property var entry:
                                        root.readinessFor(modelData.accountId, modelData.accountKind)
                                    visible: entry !== null
                                    text: root.readinessLabel(entry)
                                    color: entry && entry.state === "ready" ? root.cyan : root.secondary
                                    font.pixelSize: 11
                                }
                                Text {
                                    text: modelData.accountKind === "private" ? "Private" : "Public"
                                    color: modelData.accountKind === "private" ? root.violet : root.cyan
                                    font.pixelSize: 12
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                Text {
                                    Layout.fillWidth: true
                                    text: root.accountAddress(modelData.accountId, modelData.accountKind)
                                    elide: Text.ElideMiddle
                                    color: root.secondary
                                    font.family: "Monospace"
                                    font.pixelSize: 11
                                }
                                DialogActionButton {
                                    text: "Copy"
                                    onClicked: root.copyToClipboard(root.accountAddress(modelData.accountId, modelData.accountKind))
                                }
                                DialogActionButton {
                                    text: modelData.accountId === root.liveAccountId ? "Selected" : "Use"
                                    enabled: modelData.accountId !== root.liveAccountId && root.accountControlsEnabled
                                    onClicked: {
                                        var selectedId = modelData.accountId
                                        accountManager.close()
                                        root.selectDashboardAccount(selectedId)
                                    }
                                }
                            }
                        }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                DialogActionButton {
                    text: "Create private account"
                    enabled: root.accountControlsEnabled && root.accountsLoaded
                    onClicked: {
                        accountManager.close()
                        root.runOperation("Creating private account…", function() { root.backend.createPrivateAccount() })
                    }
                }
                DialogActionButton {
                    text: "Create public account"
                    enabled: root.accountControlsEnabled && root.accountsLoaded
                    onClicked: {
                        accountManager.close()
                        root.runOperation("Creating public account…", function() { root.backend.createPublicAccount() })
                    }
                }
            }
            Text {
                visible: root.liveError.length > 0
                Layout.fillWidth: true
                text: root.liveError
                color: fieldTheme.error
                wrapMode: Text.WordWrap
                font.pixelSize: 12
            }
        }
    }

    Rectangle {
        visible:
            root.walletState === "recovery_pending"
            && root.recoveryPhrase.length === 0

        anchors.fill: parent
        color: root.color
        z: 30

        ColumnLayout {
            width: Math.min(600, parent.width - 48)
            anchors.centerIn: parent
            spacing: 16

            Text {
                Layout.fillWidth: true
                text: "Recovery backup not confirmed"
                color: root.primary
                font.pixelSize: 23
                font.weight: Font.DemiBold
                horizontalAlignment: Text.AlignHCenter
            }

            Text {
                Layout.fillWidth: true
                text:
                    "This wallet was created, but Field was closed before "
                    + "the recovery phrase backup was confirmed."
                color: root.secondary
                font.pixelSize: 14
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }

            Text {
                Layout.fillWidth: true
                text:
                    "For security, Field does not store the recovery phrase "
                    + "and cannot display it again after a restart."
                color: root.cyan
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }

            Text {
                Layout.fillWidth: true
                text:
                    "Continue only if you already wrote down or otherwise "
                    + "saved the recovery phrase shown during creation."
                color: root.secondary
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                radius: 13
                color: fieldTheme.accentSoft
                border.width: 1
                border.color: fieldTheme.accentBorder

                Text {
                    anchors.centerIn: parent
                    text: "I already saved the recovery phrase"
                    color: root.primary
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor

                    onClicked: {
                        if (root.backend)
                            root.backend.confirmWalletBackup(root.backend.storagePath)
                    }
                }
            }
        }
    }

    // Recovery phrase backup: show numbered words, permit deliberate copying,
    // then require the existing three-word confirmation. The source phrase is
    // cleared after confirmation; copying does not acknowledge the backup.
    Rectangle {
        id: recoveryBackup
        objectName: "recoveryBackupOverlay"
        visible: root.recoveryPhrase.length > 0

        anchors.fill: parent
        color: root.color
        z: 30

        readonly property var words:
            root.recoveryPhrase.trim().length
                ? root.recoveryPhrase.trim().split(/\s+/) : []
        property bool verifying: false
        property var checkIndices: []
        property bool mismatch: false
        property bool copied: false

        function pickIndices() {
            var chosen = []
            while (chosen.length < Math.min(3, words.length)) {
                var i = Math.floor(Math.random() * words.length)
                if (chosen.indexOf(i) < 0)
                    chosen.push(i)
            }
            chosen.sort(function(a, b) { return a - b })
            checkIndices = chosen
        }

        function resetCheck() {
            verifying = false
            mismatch = false
            checkIndices = []
            recoveryCheck0.text = ""
            recoveryCheck1.text = ""
            recoveryCheck2.text = ""
        }

        function confirmWords() {
            var fields = [recoveryCheck0, recoveryCheck1, recoveryCheck2]
            for (var k = 0; k < checkIndices.length; ++k) {
                if (fields[k].text.trim().toLowerCase()
                        !== words[checkIndices[k]].toLowerCase()) {
                    mismatch = true
                    return
                }
            }
            resetCheck()
            if (root.backend)
                root.backend.clearRecoveryPhrase()
        }

        onVisibleChanged: {
            resetCheck()
            copied = false
        }

        ColumnLayout {
            width: Math.min(620, parent.width - 48)
            anchors.centerIn: parent
            spacing: 16

            Text {
                Layout.fillWidth: true
                text: recoveryBackup.verifying
                    ? "Confirm your backup" : "Back up your recovery phrase"
                color: root.primary
                font.pixelSize: 23
                font.weight: Font.DemiBold
                horizontalAlignment: Text.AlignHCenter
            }

            Text {
                Layout.fillWidth: true
                text: recoveryBackup.verifying
                    ? "Enter the words at these positions from your secure backup. "
                        + "Field clears the phrase after this and cannot show it again."
                    : "Back up these " + recoveryBackup.words.length + " words in order "
                        + "and keep them somewhere safe and offline. They are the only way "
                        + "to restore this wallet."
                color: root.secondary
                font.pixelSize: 14
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }

            GridLayout {
                objectName: "recoveryWordGrid"
                visible: !recoveryBackup.verifying
                Layout.fillWidth: true
                columns: 3
                rowSpacing: 8
                columnSpacing: 8

                Repeater {
                    model: recoveryBackup.words

                    Rectangle {
                        required property var modelData
                        required property int index
                        Layout.fillWidth: true
                        Layout.preferredHeight: 36
                        radius: 10
                        color: root.panel
                        border.width: 1
                        border.color: fieldTheme.accentBorder

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            anchors.leftMargin: 12
                            text: (index + 1) + ".  " + modelData
                            color: root.primary
                            font.family: "Menlo"
                            font.pixelSize: 14
                        }
                    }
                }
            }

            // Three fixed fields (not created in a Repeater) so they can be
            // cleared reliably and never keep a word after confirmation.
            GridLayout {
                visible: recoveryBackup.verifying
                Layout.fillWidth: true
                columns: 2
                columnSpacing: 12
                rowSpacing: 8

                Text {
                    text: recoveryBackup.checkIndices.length > 0
                        ? "Word " + (recoveryBackup.checkIndices[0] + 1) : ""
                    color: root.secondary
                    font.pixelSize: 13
                }
                FieldTextField {
                    id: recoveryCheck0
                    objectName: "recoveryCheck0"
                    Layout.fillWidth: true
                    inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                    onTextChanged: recoveryBackup.mismatch = false
                }
                Text {
                    text: recoveryBackup.checkIndices.length > 1
                        ? "Word " + (recoveryBackup.checkIndices[1] + 1) : ""
                    color: root.secondary
                    font.pixelSize: 13
                }
                FieldTextField {
                    id: recoveryCheck1
                    objectName: "recoveryCheck1"
                    Layout.fillWidth: true
                    inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                    onTextChanged: recoveryBackup.mismatch = false
                }
                Text {
                    text: recoveryBackup.checkIndices.length > 2
                        ? "Word " + (recoveryBackup.checkIndices[2] + 1) : ""
                    color: root.secondary
                    font.pixelSize: 13
                }
                FieldTextField {
                    id: recoveryCheck2
                    objectName: "recoveryCheck2"
                    Layout.fillWidth: true
                    inputMethodHints: Qt.ImhSensitiveData | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                    onTextChanged: recoveryBackup.mismatch = false
                }
            }

            Text {
                objectName: "recoveryMismatch"
                Layout.fillWidth: true
                visible: recoveryBackup.mismatch
                text: "Those words do not match. Check your backup, or go back to the phrase."
                color: fieldTheme.error
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }

            Text {
                Layout.fillWidth: true
                visible: !recoveryBackup.verifying
                text: recoveryBackup.copied
                    ? "Copied. Clipboard history or other apps may retain the words. Clear it after saving an offline backup. Never share the phrase."
                    : "Do not share or photograph this phrase. Copy only to a trusted offline backup; other apps may read the clipboard. Field support will never ask for it."
                color: root.cyan
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

                DialogActionButton {
                    objectName: "recoveryCopyButton"
                    visible: !recoveryBackup.verifying
                    enabled: recoveryBackup.visible && recoveryBackup.words.length > 0
                    text: recoveryBackup.copied ? "Copy again" : "Copy recovery phrase"
                    onClicked: {
                        if (!recoveryBackup.visible || recoveryBackup.verifying
                                || recoveryBackup.words.length === 0)
                            return
                        root.copyToClipboard(root.recoveryPhrase.trim())
                        recoveryBackup.copied = true
                    }
                }

                DialogActionButton {
                    objectName: "recoveryBackButton"
                    visible: recoveryBackup.verifying
                    text: "Back to the phrase"
                    onClicked: recoveryBackup.resetCheck()
                }

                Item { Layout.fillWidth: true }

                DialogActionButton {
                    visualRole: "primary"
                    objectName: "recoveryWrittenButton"
                    visible: !recoveryBackup.verifying
                    text: "I've backed it up"
                    onClicked: {
                        recoveryBackup.pickIndices()
                        recoveryBackup.verifying = true
                    }
                }

                DialogActionButton {
                    visualRole: "primary"
                    objectName: "recoveryConfirmButton"
                    visible: recoveryBackup.verifying
                    text: "Confirm backup"
                    enabled: recoveryCheck0.text.trim().length > 0
                        && (recoveryBackup.checkIndices.length < 2 || recoveryCheck1.text.trim().length > 0)
                        && (recoveryBackup.checkIndices.length < 3 || recoveryCheck2.text.trim().length > 0)
                    onClicked: recoveryBackup.confirmWords()
                }
            }
        }
    }

    // An open wallet without a verified selected account must not become a
    // blank screen or expose stale account controls after an inventory error.
    Rectangle {
        objectName: "accountRecoveryPanel"
        visible: root.walletState === "open"
            && !root.hasAccount && !root.showKeycardDetails
            && !root.walletHomeVisible && root.recoveryPhrase.length === 0
            && (!root.accountsLoaded || root.accounts.length > 0)
        anchors.fill: parent
        color: root.color
        z: 20

        ColumnLayout {
            width: Math.min(520, parent.width - 48)
            anchors.centerIn: parent
            spacing: 16

            Text {
                Layout.fillWidth: true
                text: "Account unavailable"
                color: root.primary
                font.pixelSize: 23
                horizontalAlignment: Text.AlignHCenter
            }
            Text {
                Layout.fillWidth: true
                text: root.liveError.length > 0 ? root.liveError
                    : "The selected account could not be loaded. Refresh to recover your wallet view."
                color: root.secondary
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }
            FieldActionButton {
                objectName: "retryAccountInventoryButton"
                Layout.alignment: Qt.AlignHCenter
                text: "Refresh wallet"
                enabled: root.accountControlsEnabled
                onClicked: root.refreshWallet()
            }
        }
    }

    Rectangle {
        objectName: "emptyWalletAccountPrompt"
        visible:
            root.walletState === "open"
            && root.accountsLoaded
            && root.accounts.length === 0
            && root.recoveryPhrase.length === 0

        anchors.fill: parent
        color: root.color
        z: 20

        ColumnLayout {
            width: Math.min(520, parent.width - 48)
            anchors.centerIn: parent
            spacing: 16

            Text {
                Layout.fillWidth: true
                text: "Wallet ready"
                color: root.primary
                font.pixelSize: 23
                font.weight: Font.DemiBold
                horizontalAlignment: Text.AlignHCenter
            }

            Text {
                Layout.fillWidth: true
                text:
                    "Create your first account. "
                    + "Public accounts are transparent; "
                    + "private accounts use LEZ privacy."

                color: root.secondary
                font.pixelSize: 14
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 46
                spacing: root.onboardingSectionGap

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 13
                    color: fieldTheme.accentSoft
                    border.width: 1
                    border.color: fieldTheme.accentBorder

                    Text {
                        anchors.centerIn: parent
                        text: "Create public account"
                        color: root.primary
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                    }

                    MouseArea {
                        cursorShape: Qt.PointingHandCursor; anchors.fill: parent

                        onClicked: {
                            if (!root.backend)
                                return

                            root.runOperation(
                                "Creating public account…",
                                function() {
                                    root.backend.createPublicAccount()
                                })
                        }
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    radius: 13
                    color: fieldTheme.notificationSoft
                    border.width: 1
                    border.color: fieldTheme.notification

                    Text {
                        anchors.centerIn: parent
                        text: "Create private account"
                        color: root.primary
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                    }

                    MouseArea {
                        cursorShape: Qt.PointingHandCursor; anchors.fill: parent

                        onClicked: {
                            if (!root.backend)
                                return

                            root.runOperation(
                                "Creating private account…",
                                function() {
                                    root.backend.createPrivateAccount()
                                })
                        }
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                visible: root.liveError.length > 0
                text: root.liveError
                color: fieldTheme.error
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }
        }
    }

    Rectangle {
        id: operationOverlay
        objectName: "operationOverlay"
        visible: !root.restorePresentation && !(root.dashboardEntryHolding && root.dashboardTargetAccount.length)
            && (root.operationPending
                || (root.backend && root.backend.walletBusy)
                || (root.backend && root.backend.accountBusy && !root.privateScanInFlight
                    && !root.assetsRefreshActive))

        anchors.fill: parent
        color: fieldTheme.scrim
        z: 100

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            hoverEnabled: true
            preventStealing: true
        }

        Column {
            anchors.centerIn: parent
            spacing: 18

            Item {
                width: 48
                height: 48
                anchors.horizontalCenter: parent.horizontalCenter

                RotationAnimator on rotation {
                    from: 0
                    to: 360
                    duration: 800
                    loops: Animation.Infinite
                    running: operationOverlay.visible
                }

                Rectangle {
                    anchors.fill: parent
                    radius: width / 2
                    color: "transparent"
                    border.width: 2
                    border.color: fieldTheme.borderStrong
                }

                Rectangle {
                    width: 9
                    height: 9
                    radius: width / 2

                    anchors.top: parent.top
                    anchors.horizontalCenter: parent.horizontalCenter

                    color: root.cyan
                }
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter

                objectName: "operationOverlayLabel"
                text:
                    root.operationLabel.length
                        ? root.operationLabel
                        : root.backend && root.backend.walletBusy
                            ? (root.walletBusyLabel.length
                                ? root.walletBusyLabel
                                : "Wallet operation in progress…")
                            : root.backend && root.backend.accountBusy
                                ? "Loading accounts…"
                                : "Wallet operation in progress…"

                color: root.primary
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }

            Text {
                objectName: "operationOverlayDetail"
                anchors.horizontalCenter: parent.horizontalCenter
                visible: text.length > 0
                text:
                    root.walletBusyDetail.length
                        ? root.walletBusyDetail
                        : root.backend && root.backend.accountBusy
                            && !root.backend.walletBusy
                            ? "Reading accounts and balances from LEZ Core."
                            : ""
                color: root.secondary
                font.pixelSize: 10
            }
        }
    }

    Rectangle {
        visible: root.approvalVisible && !root.pendingProgramSubmission
        anchors.fill: parent
        color: fieldTheme.scrim
        z: 50

        // Clicks on the dim layer never reach the dashboard behind it.
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }

        Rectangle {
            id: providerApprovalDialogBox
            objectName: "providerApprovalDialog"
            readonly property bool narrow: width < 470
            width: Math.min(processing ? 320 : root.walletTokenApproval ? 500 : 480, Math.max(0, parent.width - 24))
            property bool programAdvancedOpen: false
            readonly property bool submitting: root.publicProgramApproval && !!(root.backend && root.backend.approvalSubmitting)
            readonly property bool reviewingProgram: root.publicProgramApproval && !submitting &&
                (root.programSourceVerifying || (root.walletTokenApproval &&
                 root.walletFeeEntryKey === root.providerApprovalKey && !!root.walletFeeEntryKey &&
                 !root.approvalStatusUncertain) || (!!root.walletFeeAutoPendingKey &&
                 root.walletFeeAutoPendingKey === root.providerApprovalKey &&
                 (root.programExecutionAvailable || root.walletRegistryRetryPending || !root.backend || !root.backend.approvalProgramVerificationJson)
                 && !root.approvalBusy && !root.approvalStatusUncertain))
            readonly property bool processing: submitting || reviewingProgram
            Connections {
                target: root
                function onProviderApprovalKeyChanged() { providerApprovalDialogBox.programAdvancedOpen = false }
                function onApprovalVisibleChanged() { if (!root.approvalVisible) providerApprovalDialogBox.programAdvancedOpen = false }
            }
            readonly property int preferredHeight: root.publicProgramApproval ? 0
                : root.providerReviewCandidate ? (root.providerFeeReview ? 570 : 470)
                : root.approvalIsKeycard && root.approvalExecutable ? 490 : 350
            height: Math.min(Math.max(0, parent.height - 24),
                             processing ? (reviewingProgram && root.walletTokenApproval ? 208 : 170) : Math.max(preferredHeight, approvalHeader.implicitHeight
                                 + approvalContent.implicitHeight + approvalFooter.implicitHeight
                                 + approvalReadiness.implicitHeight + 100
                                 + (approvalSyncNotice.visible ? approvalSyncNotice.implicitHeight + 14 : 0)
                                 + (approvalRiskAcknowledgment.visible ? 48 : 0)))
            clip: true
            anchors.centerIn: parent
            radius: 22
            color: fieldTheme.dialog
            border.width: 1
            border.color: fieldTheme.borderStrong

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: providerApprovalDialogBox.processing ? 16 : 22
                spacing: providerApprovalDialogBox.processing ? 8 : 14

                DialogHeader {
                    Layout.fillWidth: true
                    id: approvalHeader
                    objectName: "providerApprovalHeader"
                    centered: providerApprovalDialogBox.processing
                    title: providerApprovalDialogBox.reviewingProgram
                        ? (root.programReviewOperation === "recipient" ? "Checking recipient…" : (root.walletFeeEntryKey || root.programReviewOperation === "fee") ? "Calculating fee…" : "Checking registry…" )
                        : providerApprovalDialogBox.submitting
                        ? (root.walletTokenInitialization ? "Creating holding…" : "Submitting transaction…")
                        : root.walletTokenApproval
                        ? (root.walletTokenInitialization ? "Create token holding" : "Review token transaction")
                        : root.publicProgramApproval ? "Program request" : "Transaction request"
                    subtitle: root.walletTokenApproval ? (root.approvalPresentationSymbol || "Fungible token") + " · " + root.compactNetworkLabel
                        : root.activeApproval
                        ? "Requested by " + root.safeAppIdentity(root.activeApproval.moduleName)
                            + (!root.publicProgramApproval && root.activeApproval.moduleInstance ? " / " + root.safeAppIdentity(root.activeApproval.moduleInstance) : "")
                        : ""
                }

                Text {
                    Layout.fillWidth: true
                    id: approvalSyncNotice
                    visible: root.backgroundSyncBusy && !providerApprovalDialogBox.processing
                    text: "Waiting for private state sync before reviewing this request."
                    color: root.secondary
                    wrapMode: Text.Wrap
                }

                Flickable {
                    id: approvalViewport
                    visible: !providerApprovalDialogBox.processing
                    enabled: !root.backgroundSyncBusy && !providerApprovalDialogBox.processing
                    objectName: "providerApprovalViewport"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: width
                    contentHeight: approvalContent.implicitHeight
                    flickableDirection: Flickable.VerticalFlick
                    boundsBehavior: Flickable.StopAtBounds
                    interactive: contentHeight > height
                    clip: true
                    onVisibleChanged: if (!visible) contentY = 0
                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    ColumnLayout {
                        id: approvalContent
                        // Fixed scrollbar gutter: a width that depended on
                        // overflow would re-wrap the text in a loop.
                        width: Math.max(0, approvalViewport.width - 12)
                        spacing: root.publicProgramApproval ? 7 : 12

                    Text {
                        objectName: "programEffectSummary"
                        Layout.fillWidth: true
                        visible: root.publicProgramApproval
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        color: root.primary
                        font.pixelSize: 12
                        text: visible && root.activeApproval
                            ? root.walletTokenApproval && !providerApprovalDialogBox.programAdvancedOpen
                            ? root.compactWalletTokenReview(root.activeApproval,root.genericProgramFee)
                            : root.walletTokenInitialization && !providerApprovalDialogBox.programAdvancedOpen
                            ? (root.tokenLinkApproval ? "Network fee payer · " : "Fee payer · ") + root.transactionAccountLabel(root.activeApproval.accountId, root.privateSourceTokenApproval ? "private" : "public")
                              + (root.tokenLinkApproval ? " (fee only)\nHolding owner · " + root.transactionAccountLabel(root.activeApproval.tokenPrivateRecipient,"private") : "")
                              + "\nInitialize an empty " + (root.associatedTokenApproval ? "associated " : "") + "holding. No tokens transferred or minted."
                              + "\nDefinition · " + root.shortAccount(root.base58FromAccountHex(root.activeApproval.tokenDefinition))
                              + (root.associatedApprovalTerms ? "\nToken and associated program sources matched by Field." : "")
                            : !root.walletTokenApproval && !root.ownedPrivateTokenApproval && !root.associatedTokenApproval
                                && !root.foreignTokenApproval && !root.programMutableToken && !providerApprovalDialogBox.programAdvancedOpen
                                ? "Signer / fee payer · " + root.transactionAccountLabel(root.activeApproval.accountId,"public")
                                  + "\nProgram · " + root.shortAccount(root.base58FromAccountHex(root.activeApproval.publicProgramId) || "Unavailable")
                                  + " · " + root.compactNetworkLabel
                                  + "\nSource · Field has not verified a rebuild"
                                  + (root.genericProgramFee && root.genericProgramFee.effectScope === "single_public_actor_v1"
                                      ? "\nVerified scope · Signer's program record and network fee only" : "")
                            : root.associatedTokenApproval
                                ? "Fee payer · " + root.transactionAccountLabel(root.activeApproval.accountId,"public")
                                  + "\nNetwork · " + root.compactNetworkLabel
                                  + "\n" + (root.activeApproval.associatedOperation==="initialize" ? "Create a token holding. No tokens transferred or minted."
                                      : "Send · " + root.fungibleAmountDisplay(root.le16ToDecimal(root.activeApproval.tokenAmountLe16),root.approvalPresentationSymbol)
                                        + "\nTo · " + (root.associatedPrivateTokenApproval
                                            ? (root.foreignTokenApproval ? "Another private wallet · " + root.shortAccount(root.transactionDisplayAddress(root.activeApproval.destinationHolding)) : root.transactionAccountLabel(root.activeApproval.destinationHolding,"private"))
                                            : (root.activeApproval.destinationKind==="associated"
                                                ? "Associated holding " + root.shortAccount(root.base58FromAccountHex(root.activeApproval.destinationHolding))
                                                    + "\nRecipient owner · " + root.shortAccount(root.base58FromAccountHex(root.activeApproval.destinationOwner))
                                                : "Public holding " + root.shortAccount(root.base58FromAccountHex(root.activeApproval.destinationHolding)))))
                                  + "\nDefinition · " + root.shortAccount(root.base58FromAccountHex(root.activeApproval.tokenDefinition))
                                  + "\nAllowance · None"
                                  + (root.associatedApprovalTerms ? "\nToken and associated program sources matched by Field." : "\nCheck program evidence and fee.")
                            : "Signer / fee payer · " + root.transactionAccountLabel(root.activeApproval.accountId, root.privateSourceTokenApproval ? "private" : "public")
                            + "\nProgram · " + root.shortAccount(root.base58FromAccountHex(root.activeApproval.publicProgramId) || "Unavailable")
                            + "\nNetwork · " + root.compactNetworkLabel
                            + (root.programMutableToken ? "\nSource · Reviewed image matches rebuilt source" : "\nSource · Field has not verified a rebuild")
                            + (root.approvalRegistry && root.approvalRegistry.loaderImmutable === false && !root.programMutableToken
                                ? "\nBlocked · The code can change before execution."
                                : root.genericProgramFee
                                ? (root.programMutableToken ? "\nCode · Simulation checked the reviewed mutable image" : "\nCode  ·  Simulation checked the immutable program image")
                                  + ((root.privateTokenInitialize || root.tokenLinkApproval)
                                    ? "\nDefinition · " + root.shortAccount(root.base58FromAccountHex(root.genericProgramFee.tokenDefinition)) + "\nInitialize an empty private holding. No tokens transferred or minted.\nAllowance · None" + (root.tokenLinkApproval ? "\nRecipient · " + root.transactionAccountLabel(root.genericProgramFee.recipient,"private") : "")
                                    : root.ownedPrivateTokenApproval
                                    ? "\nDefinition · " + root.shortAccount(root.base58FromAccountHex(root.genericProgramFee.tokenDefinition))
                                      + "\nSend · " + root.fungibleAmountDisplay(root.genericProgramFee.tokenAmountRaw,root.approvalPresentationSymbol)
                                      + "\nRecipient · " + root.transactionAccountLabel(root.genericProgramFee.recipient, root.genericProgramFee.recipientKind === "public" ? "public" : "private")
                                      + "\nAllowance · None"
                                    : root.genericProgramFee.effectScope === "public_token_pair_v1"
                                    ? "\nDefinition  ·  " + root.shortAccount(root.base58FromAccountHex(root.genericProgramFee.tokenDefinition))
                                      + (root.genericProgramFee.tokenAmountRaw
                                         ? "\nSend  ·  " + root.fungibleAmountDisplay(root.genericProgramFee.tokenAmountRaw,root.approvalPresentationSymbol)
                                           + "\nRecipient  ·  " + root.transactionAccountLabel(root.genericProgramFee.tokenActor,"public")
                                         : "\nInitialize an empty holding for this signer")
                                      + "\nAllowance  ·  None"
                                    : "\nScope  ·  Only this signer's record in this program")
                                  + "\nNative spending  ·  Network fees only"
                                : (root.privateTokenInitialize || root.tokenLinkApproval) ? "\nDefinition · " + root.shortAccount(root.base58FromAccountHex(root.activeApproval.tokenDefinition)) + "\nInitialize an empty private holding. Check Registry and fee." + (root.tokenLinkApproval ? "\nRecipient · " + root.transactionAccountLabel(root.activeApproval.tokenPrivateRecipient,"private") : "")
                                : root.ownedPrivateTokenApproval && root.activeApproval.effectPreview &&
                                    /^[0-9a-f]{98}$/.test(root.activeApproval.effectPreview.instructionHex) &&
                                    root.activeApproval.effectPreview.instructionHex.slice(0,66) === "02" + root.activeApproval.tokenPrivateRecipient
                                    ? "\nRequested amount · " + root.fungibleAmountDisplay(root.le16ToDecimal(root.activeApproval.effectPreview.instructionHex.slice(66)),root.approvalPresentationSymbol)
                                      + "\nDefinition · " + root.shortAccount(root.base58FromAccountHex(root.activeApproval.tokenDefinition))
                                      + "\nRecipient · " + root.transactionAccountLabel(root.activeApproval.tokenPrivateRecipient, root.activeApproval.tokenRoute === "private_to_public_token_v1" ? "public" : "private")
                                      + "\nNot yet verified. Check Registry and fee."
                                    : root.walletTokenApproval && root.requestedTokenRaw(root.activeApproval)
                                      ? "\nRequested amount · " + root.fungibleAmountDisplay(root.requestedTokenRaw(root.activeApproval),root.approvalPresentationSymbol)
                                        + "\nRecipient · " + root.transactionAccountLabel(root.activeApproval.effectPreview.instructionHex.slice(2,66),"public")
                                        + "\nNot yet verified. Check Registry and fee."
                                      : "\nProgram effects have not been simulated.") : ""
                    }

                    Text {
                        objectName: "programTokenRawAmountDetails"
                        Layout.fillWidth: true
                        readonly property string rawAmount: root.genericProgramFee && root.validFungibleRaw(root.genericProgramFee.tokenAmountRaw)
                            ? root.genericProgramFee.tokenAmountRaw : root.requestedTokenRaw(root.activeApproval)
                        visible: root.publicProgramApproval && providerApprovalDialogBox.programAdvancedOpen && rawAmount.length > 0
                        text: visible ? "Exact token amount · " + rawAmount + " raw units" : ""
                        color: root.secondary
                        wrapMode: Text.WrapAnywhere
                        font.pixelSize: 11
                    }

                    Text {
                        objectName: "programExactIdentityDetails"
                        Layout.fillWidth: true
                        visible: root.publicProgramApproval && providerApprovalDialogBox.programAdvancedOpen
                            && !!root.activeApproval && (root.walletTokenApproval || (root.genericProgramFee && root.genericProgramFee.effectScope === "public_token_pair_v1"))
                        readonly property var record: root.activeApproval
                        text: !visible ? "" :
                            "Definition · " + root.transactionDisplayAddress(record.tokenDefinition || (root.genericProgramFee && root.genericProgramFee.tokenDefinition))
                            + (root.walletTokenInitialization ? (root.tokenLinkApproval
                                ? "\nHolding owner · " + root.transactionDisplayAddress(record.tokenPrivateRecipient) : "")
                              : "\nRecipient · " + root.transactionDisplayAddress(record.destinationHolding ||
                                  record.tokenPrivateRecipient || (root.genericProgramFee && (root.genericProgramFee.recipient ||
                                  root.genericProgramFee.tokenActor)) || (record.effectPreview &&
                                  String(record.effectPreview.instructionHex || "").slice(2,66))))
                        wrapMode: Text.WrapAnywhere
                        textFormat: Text.PlainText
                        color: root.secondary
                        font.pixelSize: 11
                    }

                    Text {
                        objectName: "privateTokenInitializationBindingNotice"
                        Layout.fillWidth: true
                        visible: root.publicProgramApproval && (root.privateTokenInitialize || root.tokenLinkApproval)
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        color: root.secondary
                        font.pixelSize: 12
                        text: "This private account will permanently hold only this token. To hold a different token privately, create another private account."
                    }

                    Text {
                        objectName: "programRiskWarning"
                        Layout.fillWidth: true
                        visible: root.publicProgramApproval
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        color: fieldTheme.warning
                        font.pixelSize: 12
                        text: root.walletTokenApproval && !providerApprovalDialogBox.programAdvancedOpen
                            ? (root.foreignTokenApproval
                                ? (root.privateSourceTokenApproval ? "Encrypted payment; recipient claims separately. Native fees and credits may change." :
                                    "The recipient address and amount are public; recipient claims separately. " +
                                    (root.associatedTokenApproval ? "Neither program image is bound at settlement." : "Public fee payer visible; code is not bound at settlement."))
                                  + " The request links their initialization and public fee payer. A deployer upgrade or changed holding may strand tokens without automatic refund."
                                : root.tokenLinkApproval ? "Initialization publicly links the private holding and public fee payer. The deployer can upgrade the program."
                                : root.associatedPrivateTokenApproval ? "The recipient address and amount are public; private balance stays private. The proof binds the token image; associated program can be upgraded."
                                : root.associatedTokenApproval ? "Both programs are mutable; the public transaction does not bind exact code at settlement."
                                : root.privateSourceTokenApproval ? "Private fee reserve and up to four eligible native credits may change. The deployer can upgrade code."
                                : root.ownedPrivateTokenApproval ? "The recipient address and amount are public on-chain; private balance stays private. The deployer can upgrade code."
                                : root.programMutableToken ? "The deployer can upgrade this program; the public transaction does not bind exact code at settlement."
                                : "Check the exact recipient and network fee.")
                            : root.associatedTokenApproval
                            ? (root.associatedPrivateTokenApproval
                                ? (root.foreignTokenApproval
                                    ? "The recipient address and amount are public in the payment message; the recipient claims separately. The request links their public initialization and fee payer. Neither program image is bound at settlement; upgrades or a changed holding may strand tokens without automatic refund."
                                    : "The recipient address and amount are public on-chain; the private balance remains private. Your public account pays the fee. The proof binds the token image, but the associated holding program can be upgraded before execution.")
                                : "Both programs are mutable. Deployers may upgrade them before execution; the public transaction does not bind exact code at settlement.")
                            : root.foreignTokenApproval
                            ? (root.privateSourceTokenApproval ? "Encrypted payment message; recipient claims separately. Fee reserve and native claims may change." : "The recipient address and amount are public in the payment message; the recipient claims separately. The public fee payer is visible; direct sends do not bind the program image at settlement.") +
                              " The request links the recipient to a public initialization and fee payer. A changed holding or deployer upgrade may strand the tokens, without automatic refund."
                            : root.tokenLinkApproval ? "Initialization publicly links this private holding to the public fee payer and transaction. The deployer can upgrade the program."
                            : root.privateSourceTokenApproval
                            ? "Your selected private account pays the network fee. Eligible native credits may be received into that same account; fees and claims may change."
                              + (root.programMutableToken ? " The deployer can upgrade this program; Field checks the reviewed image before sending." : "")
                            : root.ownedPrivateTokenApproval
                            ? "The recipient address and amount are public on-chain; the private balance remains private. Your public account pays the native fee and is visible on-chain."
                              + (root.programMutableToken ? " The deployer can upgrade this program; Field checks the reviewed image before sending." : "")
                            : root.programMutableToken ? "Deployer can upgrade program; direct public transaction does not bind exact code at settlement. Token holdings could be changed by upgraded code."
                            : root.genericProgramFee && root.genericProgramFee.effectScope === "public_token_pair_v1"
                            ? "Check the definition and account addresses. The signer pays the native network fee."
                            : root.genericProgramFee && root.genericProgramFee.effectScope === "single_public_actor_v1"
                            ? "Program-specific effects on this record remain unverified."
                            : !providerApprovalDialogBox.programAdvancedOpen
                            ? "Unverified effects: this call could change assets or permissions."
                            : "This call may move assets or grant unlimited spending rights. Amounts, recipients and permissions are not verified; reject if unsure."
                    }

                    Text {
                        objectName: "associatedTokenReviewDetails"
                        Layout.fillWidth: true
                        visible: root.associatedTokenApproval && !!root.associatedApprovalTerms && providerApprovalDialogBox.programAdvancedOpen
                        text: !visible ? "" : "Token definition · " + root.associatedApprovalTerms.tokenDefinition
                            + "\n" + root.tokenHoldingLabel(root.associatedApprovalTerms.sourceKind) + " · " + root.base58FromAccountHex(root.associatedApprovalTerms.sourceHolding)
                            + (root.associatedApprovalTerms.associatedOperation==="initialize" ? "" :
                                "\nRecipient holding · " + root.base58FromAccountHex(root.associatedApprovalTerms.destinationHolding)
                                + (root.associatedApprovalTerms.destinationKind==="associated"
                                    ? "\nRecipient owner · " + root.base58FromAccountHex(root.associatedApprovalTerms.destinationOwner) : ""))
                            + "\nToken program · " + root.associatedApprovalTerms.tokenProgramId
                            + "\nAssociated token program · " + root.associatedApprovalTerms.ataProgramId
                        color: root.secondary
                        font.pixelSize: 11
                        wrapMode: Text.WrapAnywhere
                    }
                    Text {
                        objectName: "foreignTokenReadinessDetails"
                        Layout.fillWidth: true
                        visible: root.foreignTokenApproval && !!root.genericProgramFee && providerApprovalDialogBox.programAdvancedOpen
                        text: visible ? "Receive request hash · " + root.genericProgramFee.tokenReceiveRequestSha256
                            + "\nInitialization transaction · " + root.genericProgramFee.recipientInitializationTx
                            + "\nInitialization public fee payer · " + root.transactionDisplayAddress(root.genericProgramFee.recipientInitializationPayer)
                            + "\nDelivery · " + (root.genericProgramFee.deliveryMode === "sealed" ? "Encrypted" : "Public")
                            + "\nInitialization history does not prove the recipient still has an unchanged holding." : ""
                        color: root.secondary
                        textFormat: Text.PlainText
                        font.pixelSize: 11
                        wrapMode: Text.WrapAnywhere
                    }


                    Text {
                        objectName: "approvalAppPublisherStatus"
                        Layout.fillWidth: true
                        visible: !root.walletTokenApproval
                        text: root.appPublisherStatus
                            + (!root.publicProgramApproval || providerApprovalDialogBox.programAdvancedOpen
                                ? "\n" + root.appPublisherExplanation : "")
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                        color: root.secondary
                        font.pixelSize: 11
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        visible: !root.walletTokenApproval || providerApprovalDialogBox.programAdvancedOpen
                        Layout.preferredHeight: root.publicProgramApproval ? (providerApprovalDialogBox.programAdvancedOpen ? 68 : 32) : 90
                        radius: 15
                        color: fieldTheme.inset
                        border.width: 1
                        border.color: root.line

                        Column {
                            anchors.centerIn: parent
                            spacing: 4

                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                visible: !root.publicProgramApproval || providerApprovalDialogBox.programAdvancedOpen
                                text: root.publicProgramApproval ? "Public program proposal" : "Native transfer"
                                color: root.secondary
                                font.pixelSize: 10
                            }

                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                objectName: "programInstructionSizeLabel"
                                visible: !root.publicProgramApproval || providerApprovalDialogBox.programAdvancedOpen
                                text: root.publicProgramApproval
                                    ? root.programInstructionSizeText
                                    : root.activeApproval
                                    ? root.formatBaseUnits(root.le16ToDecimal(root.activeApproval.amountLe16Hex))
                                    : ""
                                color: root.primary
                                font.family: "Monospace"
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }

                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                objectName: "programSourceVerificationLabel"
                                text: root.walletTokenApproval && !root.programVerificationKey
                                    ? "Program evidence checked during fee review"
                                    : root.publicProgramApproval ? root.programVerificationLabel : "amount"
                                color: root.secondary
                                font.pixelSize: 9
                            }
                        }
                    }

                        DialogActionButton {
                            id: verifyProgramSourceButton
                            objectName: "verifyProgramSourceButton"
                            readonly property bool footerStep: root.publicProgramApproval && !root.walletTokenApproval && !root.programExecutionAvailable
                            parent: footerStep ? approvalFooter : approvalContent
                            Layout.fillWidth: !footerStep || providerApprovalDialogBox.narrow
                            Layout.fillHeight: footerStep
                            Layout.preferredWidth: footerStep ? 150 : -1
                            visible: root.publicProgramApproval && (footerStep || providerApprovalDialogBox.programAdvancedOpen)
                            enabled: visible && root.programVerificationPossible && !root.approvalStatusUncertain
                            visualRole: footerStep ? "primary" : "secondary"
                            text: root.programSourceVerifying ? "Checking registry…" : "Check Registry"
                            onClicked: root.requestProgramVerification()
                        }



                        Text {
                            objectName: "programDecodeStatusText"
                            Layout.fillWidth: true
                            visible: root.publicProgramApproval && (providerApprovalDialogBox.programAdvancedOpen
                                || (!root.walletTokenApproval && !root.programDecoded))
                            textFormat: Text.PlainText
                            wrapMode: Text.WordWrap
                            text: root.publicProgramApproval && root.programInstructionPreview ? (root.programDecoded
                                ? root.idlDecodeStatusText({decodeStatus: "decoded"})
                                : root.idlDecodeStatusText(root.programInstructionPreview.decodeStatus === "decoded"
                                    ? {decodeStatus: "idl_malformed"} : root.programInstructionPreview)) : "Not decoded. Check Registry to review the instruction."
                            color: root.secondary
                            font.pixelSize: 10
                        }

                        ColumnLayout {
                            id: programDecodedFields
                            objectName: "programDecodedFieldsText"
                            Layout.fillWidth: true
                            spacing: 5
                            visible: root.publicProgramApproval && !!root.programDecoded
                                && (!root.walletTokenApproval || providerApprovalDialogBox.programAdvancedOpen)
                            // The complete exact review is also available to accessibility
                            // and the existing journey inspector; no field is hidden.
                            readonly property string text: visible ? root.programDecodedText(root.programDecoded, !providerApprovalDialogBox.programAdvancedOpen) : ""
                            Accessible.name: text
                            Text {
                                objectName: "programDecodedAction"
                                Layout.fillWidth: true
                                visible: !providerApprovalDialogBox.programAdvancedOpen
                                text: root.programDecoded ? "Action · " + root.programDecoded.message : ""
                                textFormat: Text.PlainText
                                horizontalAlignment: Text.AlignLeft
                                wrapMode: Text.Wrap
                                color: root.primary
                                font.family: Qt.application.font.family
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }
                            Repeater {
                                model: programDecodedFields.visible && !providerApprovalDialogBox.programAdvancedOpen && root.programDecoded ? root.programDecoded.fields : []
                                RowLayout {
                                    required property var modelData
                                    required property int index
                                    Layout.fillWidth: true
                                    spacing: 10
                                    Text {
                                        Layout.preferredWidth: 106
                                        Layout.minimumWidth: 66
                                        Layout.maximumWidth: 106
                                        Layout.alignment: Qt.AlignTop
                                        text: modelData.path.replace(/_/g, " ") + (modelData.escaped ? " [escaped]" : "")
                                        textFormat: Text.PlainText
                                        horizontalAlignment: Text.AlignLeft
                                        wrapMode: Text.Wrap
                                        color: root.secondary
                                        font.family: Qt.application.font.family
                                        font.pixelSize: 11
                                    }
                                    Text {
                                        objectName: "programDecodedValue_" + index
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        Layout.alignment: Qt.AlignTop
                                        text: modelData.value
                                        textFormat: Text.PlainText
                                        horizontalAlignment: Text.AlignLeft
                                        wrapMode: Text.Wrap
                                        color: root.primary
                                        font.family: /^[0-9a-fA-F]{24,}$/.test(text) ? "Menlo" : Qt.application.font.family
                                        font.pixelSize: 12
                                        font.letterSpacing: 0
                                        font.wordSpacing: 0
                                    }
                                }
                            }
                            Text {
                                objectName: "programDecodedAdvancedText"
                                Layout.fillWidth: true
                                visible: providerApprovalDialogBox.programAdvancedOpen
                                text: programDecodedFields.text
                                textFormat: Text.PlainText
                                horizontalAlignment: Text.AlignLeft
                                wrapMode: Text.WrapAnywhere
                                color: root.primary
                                font.family: "Menlo"
                                font.pixelSize: 10
                            }
                        }

                        Text {
                            objectName: "programDecodedNote"
                            Layout.fillWidth: true
                            visible: root.publicProgramApproval && !!root.programDecoded
                                && (!root.walletTokenApproval || providerApprovalDialogBox.programAdvancedOpen)
                            textFormat: Text.PlainText
                            wrapMode: Text.WordWrap
                            text: !providerApprovalDialogBox.programAdvancedOpen ? "Declared inputs; program-specific effects are not verified."
                                : (root.programMutableToken ? "Decoded using Field's reference IDL." : "These inputs use labels from the registered IDL.")
                                    + " Decoding does not authorize the call or prove its effects."
                            color: root.secondary
                            font.pixelSize: 9
                        }

                        ColumnLayout {
                            id: genericProgramFeePanel
                            objectName: "genericProgramFeePanel"
                            Layout.fillWidth: true
                            spacing: 7
                            visible: root.programExecutionAvailable && (!root.walletTokenApproval ||
                                providerApprovalDialogBox.programAdvancedOpen || !!root.genericProgramFee)
                            Text {
                                Layout.fillWidth: true
                                visible: providerApprovalDialogBox.programAdvancedOpen && !root.privateSourceTokenApproval
                                text: "Fee buffer"
                                color: root.secondary
                                font.pixelSize: 11
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                visible: providerApprovalDialogBox.programAdvancedOpen && !root.privateSourceTokenApproval
                                Repeater {
                                    model: [0, 10, 25]
                                    DialogActionButton {
                                        required property int modelData
                                        Layout.fillWidth: true
                                        text: modelData + "%"
                                        visualRole: root.programFeeBuffer === modelData ? "primary" : "secondary"
                                        enabled: !root.approvalBusy && !root.programSourceVerifying
                                        onClicked: root.changeProgramFeeBuffer(modelData)
                                    }
                                }
                            }
                            DialogActionButton {
                                objectName: "genericProgramCheckFeeButton"
                                readonly property bool footerStep: root.publicProgramApproval && !root.walletTokenApproval && root.programExecutionAvailable && !root.genericProgramFee
                                parent: footerStep ? approvalFooter : genericProgramFeePanel
                                Layout.fillWidth: !footerStep || providerApprovalDialogBox.narrow
                                Layout.fillHeight: footerStep
                                Layout.preferredWidth: footerStep ? 150 : -1
                                visualRole: footerStep ? "primary" : "secondary"
                                text: root.programSourceVerifying ? "Checking fee…" : "Review fee"
                                visible: footerStep || (providerApprovalDialogBox.programAdvancedOpen && root.programExecutionAvailable && (!root.walletTokenApproval || !!root.genericProgramFee))
                                enabled: !root.programSourceVerifying && !root.approvalBusy
                                onClicked: root.reviewProgramFee()
                            }
                            Text {
                                Layout.fillWidth: true
                                visible: !root.walletTokenApproval && !root.genericProgramFee
                                text: "Nothing is signed or sent."
                                color: root.secondary
                                font.pixelSize: 10
                            }
                            Text {
                                Layout.fillWidth: true
                                visible: !!root.genericProgramFee
                                textFormat: Text.PlainText
                                wrapMode: Text.WordWrap
                                objectName: "genericProgramFeeSummary"
                                text: root.genericProgramFee ? "Estimated network fee · " + root.formatBaseUnits(root.genericProgramFee.feeEstimate)
                                    + (root.privateSourceTokenApproval
                                        ? "\nFee reserve (not a maximum) · " + root.formatBaseUnits(root.genericProgramFee.feeReserve)
                                            + "\nIncoming native credits · " + root.genericProgramFee.nativeClaimCount + " · " +
                                              root.formatBaseUnits(root.genericProgramFee.nativeClaimAmount)
                                            + " (up to 4; may change)"
                                        : "\nMaximum debit · " + root.formatBaseUnits(root.genericProgramFee.maxCharge)) : ""
                                color: root.primary
                            }
                            Text {
                                Layout.fillWidth: true
                                visible: !root.privateSourceTokenApproval && !!root.genericProgramFee && (providerApprovalDialogBox.programAdvancedOpen
                                    || root.compareDecimal(root.genericProgramFee.maxCharge,root.genericProgramFee.nextReserve)<0)
                                wrapMode: Text.WordWrap
                                text: root.genericProgramFee ? (root.compareDecimal(root.genericProgramFee.maxCharge,root.genericProgramFee.nextReserve)>=0
                                    ? "Covers the next block’s maximum fee rise." : "Maximum may not cover the next-block fee rise.") : ""
                                color: root.secondary
                                font.pixelSize: 10
                            }
                            Text {
                                objectName: "programAdvancedFeeTerms"
                                Layout.fillWidth: true
                                visible: providerApprovalDialogBox.programAdvancedOpen && !!root.genericProgramFee
                                text: !visible ? "" : root.privateSourceTokenApproval ? "Unused reserve is returned as a native refund to your private source. The network may reprice this reserve." : "Reviewed reserve · " + root.formatBaseUnits(root.genericProgramFee.minimumReserve)
                                    + "\nMaximum fee · " + root.formatBaseUnits(root.genericProgramFee.maxCharge)
                                    + "\nNext-block reserve ceiling · " + root.formatBaseUnits(root.genericProgramFee.nextReserve)
                                    + "\nUnused reserve is refunded."
                                textFormat: Text.PlainText
                                wrapMode: Text.WordWrap
                                color: root.secondary
                                font.pixelSize: 11
                            }
                        }

                    Text {
                        objectName: "providerApprovalError"
                        visible: root.approvalError.length > 0 || root.approvalStatusUncertain
                            || (root.walletTokenApproval && root.walletFeeAttemptKey === root.providerApprovalKey
                                && !root.programSourceVerifying && !root.approvalBusy && !root.genericProgramFee)
                        Layout.fillWidth: true

                        text: root.approvalError.length ? root.approvalError
                            : root.approvalStatusUncertain ? "Draft status not verified. Check status before taking further action."
                            : root.foreignTokenApproval && !root.programExecutionAvailable
                            ? "Recipient or program verification did not finish. Retry verification. Nothing signed or sent."
                            : "Fee could not be verified. Retry fee review. Nothing signed or sent."
                        color: fieldTheme.error
                        font.pixelSize: 9
                        wrapMode: Text.Wrap
                    }

                        DialogActionButton {
                            objectName: "programAdvancedToggle"
                            Layout.fillWidth: true
                            visible: root.publicProgramApproval
                            text: providerApprovalDialogBox.programAdvancedOpen ? "Hide advanced details" : "Advanced details"
                            onClicked: {
                                providerApprovalDialogBox.programAdvancedOpen = !providerApprovalDialogBox.programAdvancedOpen
                                if (!providerApprovalDialogBox.programAdvancedOpen) approvalViewport.contentY = 0
                            }
                        }

                        GasDetails {
                            objectName: "programGas"
                            helpTopic: root.activeApproval && root.activeApproval.accountKind === "private" ? "privateFees" : "simulation"
                            visible: root.publicProgramApproval && providerApprovalDialogBox.programAdvancedOpen
                                && !root.privacyMode
                            executionLimit: visible && root.genericProgramFee && root.genericProgramFee.gasLimit
                            counters: visible && root.genericProgramFee ? root.genericProgramFee.estimatedGas || null : null
                        }

                        Text {
                            objectName: "programInstructionPreviewText"
                            Layout.fillWidth: true
                            visible: root.publicProgramApproval && providerApprovalDialogBox.programAdvancedOpen
                                && !!root.programRawPreview
                            textFormat: Text.PlainText
                            wrapMode: Text.WrapAnywhere
                            text: root.publicProgramApproval && root.programRawPreview
                                ? "Instruction  " + root.programRawPreview.instructionBytes
                                    + " bytes · " + (root.programDecoded ? "decoded below" : "not decoded") + "\n"
                                    + root.programRawPreview.instructionHex
                                : ""
                            color: root.primary
                            font.family: "Monospace"
                            font.pixelSize: 10
                        }

                                // Registry claim: not an execution or rebuild proof.
                                ColumnLayout {
                                    objectName: "approvalRegistryEvidence"
                                    Layout.fillWidth: true
                                    spacing: 2
                                    visible: !!root.approvalRegistry && providerApprovalDialogBox.programAdvancedOpen
                                    Text {
                                        objectName: "approvalRegistryStatus"
                                        Layout.fillWidth: true
                                        wrapMode: Text.WordWrap
                                        textFormat: Text.PlainText
                                        color: root.approvalRegistry && root.approvalRegistry.status === "stale"
                                            ? fieldTheme.warning : root.secondary
                                        font.pixelSize: 11
                                        text: root.registryStatusText(root.approvalRegistry)
                                            + (root.approvalRegistry && root.approvalRegistry.liveImage
                                                ? "\nLive image · " + root.approvalRegistry.liveImage : "")
                                    }
                                    Text {
                                        objectName: "approvalRegistryProgramName"
                                        Layout.fillWidth: true
                                        visible: !!root.approvalRegistry && !!root.approvalRegistry.claim
                                        wrapMode: Text.WordWrap
                                        textFormat: Text.PlainText
                                        color: root.secondary
                                        text: root.approvalRegistry && root.approvalRegistry.claim
                                            ? root.safeAppIdentity(root.approvalRegistry.claim.name || "").slice(0,32)
                                                + " · " + root.safeAppIdentity(root.approvalRegistry.claim.version || "").slice(0,32)
                                            : ""
                                    }
                                    Text {
                                        objectName: "approvalRegistryIdlStatus"
                                        Layout.fillWidth: true
                                        visible: !!root.approvalRegistry && !!root.approvalRegistry.claim && !!root.approvalRegistry.claim.idl
                                        wrapMode: Text.WordWrap
                                        textFormat: Text.PlainText
                                        color: root.secondary
                                        text: root.approvalRegistry && root.approvalRegistry.claim && root.approvalRegistry.claim.idl
                                            ? "Registry IDL · " + String(root.approvalRegistry.claim.idl.size || "?") + " bytes"
                                                + (providerApprovalDialogBox.programAdvancedOpen ? "\nSHA-256 · " + String(root.approvalRegistry.claim.idl.sha256 || "") : "")
                                            : ""
                                    }
                                    Text {
                                        objectName: "approvalRegistryClaimSource"
                                        Layout.fillWidth: true
                                        visible: providerApprovalDialogBox.programAdvancedOpen && text.length > 0
                                        wrapMode: Text.WrapAnywhere
                                        textFormat: Text.PlainText
                                        color: root.secondary
                                        font.pixelSize: 10
                                        text: root.registryClaimLine(root.approvalRegistry, "source")
                                    }
                                    Text {
                                        objectName: "approvalRegistryClaimBuild"
                                        Layout.fillWidth: true
                                        visible: providerApprovalDialogBox.programAdvancedOpen && text.length > 0
                                        wrapMode: Text.WrapAnywhere
                                        textFormat: Text.PlainText
                                        color: root.secondary
                                        font.pixelSize: 10
                                        text: root.registryClaimLine(root.approvalRegistry, "build")
                                    }
                                    Text {
                                        objectName: "approvalRegistryClaimNote"
                                        Layout.fillWidth: true
                                        visible: root.approvalRegistry && (root.approvalRegistry.status === "fresh"
                                            || root.approvalRegistry.status === "stale")
                                        wrapMode: Text.WordWrap
                                        textFormat: Text.PlainText
                                        color: root.secondary
                                        font.pixelSize: 10
                                        text: "Registry claim by author · not a verified rebuild."
                                    }
                                }

                    Text {
                        visible: !root.publicProgramApproval || providerApprovalDialogBox.programAdvancedOpen
                        textFormat: Text.PlainText

                        text: root.activeApproval
                            ? "From     "
                                + root.transactionAccountLabel(root.activeApproval.accountId,
                                    root.activeApproval.accountKind)
                            : ""
                        color: root.primary
                        font.family: "Monospace"
                        font.pixelSize: 10
                    }

                    Text {
                        visible: !root.publicProgramApproval || providerApprovalDialogBox.programAdvancedOpen
                        textFormat: Text.PlainText
                        Layout.fillWidth: true

                        wrapMode: Text.WrapAnywhere
                        text: root.publicProgramApproval
                            ? "Program · " + (providerApprovalDialogBox.programAdvancedOpen
                                ? String(root.activeApproval.publicProgramId)
                                : root.shortAccount(root.base58FromAccountHex(root.activeApproval.publicProgramId) || "Unavailable"))
                                + (providerApprovalDialogBox.programAdvancedOpen
                                    ? "\nApp module · " + root.safeAppIdentity(root.activeApproval.moduleName)
                                    + "\nInstance · " + root.safeAppIdentity(root.activeApproval.moduleInstance || "(default)")
                                    + "\nSender address · " + root.transactionDisplayAddress(root.activeApproval.accountId)
                                    + "\nSender account ID · " + root.activeApproval.accountId
                                    + "\nZone · " + (root.zoneBinding.zoneId || "Not verified") : "")
                            : root.appTransferForeignKeys
                            ? "To       another user's private account (receive keys "
                                + String(root.activeApproval.destinationAccountId).slice(0, 12) + "…)"
                            : root.activeApproval
                            ? "To       "
                                + root.shortAccount(root.accountAddress(
                                    root.activeApproval.destinationAccountId,
                                    /_to_public_|^public_native/.test(
                                        String(root.activeApproval.type))
                                        ? "public" : "private"))
                            : ""
                        color: root.primary
                        font.family: "Monospace"
                        font.pixelSize: 10
                    }

                    Text {
                        visible: !root.publicProgramApproval || providerApprovalDialogBox.programAdvancedOpen
                        text: root.activeApproval
                            ? "Type     "
                                + String(root.activeApproval.type)
                                    .replace(/_/g, " ")
                            : ""
                        color: root.cyan
                        font.pixelSize: 10
                    }

                    Text {
                        visible: root.approvalIsKeycard
                        text: "Hardware signer · Keycard"
                        color: root.violet
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                    }

                    FieldTextField {
                        id: approvalPin
                        objectName: "approvalPin"

                        // A PIN is asked for only when the request can execute.
                        visible: root.approvalIsKeycard && root.approvalExecutable
                        Layout.fillWidth: true
                        Layout.preferredHeight: 40

                        placeholderText: "Keycard PIN"
                        echoMode: TextInput.Password
                        enabled: !root.approvalBusy
                        selectByMouse: true

                        onAccepted: {
                            if (!root.activeApproval
                                    || !root.backend
                                    || root.approvalBusy
                                    || !root.approvalExecutable
                                    || text.length === 0)
                                return

                            var enteredPin = text
                            text = ""

                            root.backend.executeKeycardTransaction(
                                root.activeApproval.requestId,
                                enteredPin)

                            enteredPin = ""
                        }
                    }


                    DialogActionButton {
                        objectName: "approvalReviewInSendButton"
                        Layout.fillWidth: true
                        visible: root.appTransferAdoptable
                        enabled: root.appTransferAccountSelected && !root.approvalBusy
                            && String(root.activeApproval.accountKind) === String(root.liveAccountKind)
                        text: "Review in Send"
                        onClicked: root.reviewAppTransferInSend()
                    }

                    Text {
                        objectName: "approvalReviewInSendHint"
                        Layout.fillWidth: true
                        visible: root.appTransferCandidate &&
                            (!root.appTransferAdoptable || !root.appTransferAccountSelected)
                        text: !root.appTransferAdoptable
                            ? "This request cannot be sent: it was made for another network zone or signer, or the app no longer has permission for these accounts."
                            : "Switch to the requested account to review and send this request."
                        color: root.secondary
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                    }

                    ColumnLayout {
                        objectName: "providerFeeReviewPanel"
                        Layout.fillWidth: true
                        visible: root.providerReviewCandidate
                        spacing: 5

                        Text {
                            Layout.fillWidth: true
                            text: "Network fee review"
                            color: root.primary
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }

                        RowLayout {
                            Layout.fillWidth: true

                            Text {
                                text: "Tip (raw)"
                                color: root.secondary
                                font.pixelSize: 11
                            }

                            TextField {
                                id: providerApprovalTip
                                objectName: "providerApprovalTip"
                                onTextEdited: {
                                    if (root.backend && root.backend.clearProviderReview)
                                        root.backend.clearProviderReview()
                                }
                                Layout.fillWidth: true
                                text: "0"
                                placeholderText: "Tip (raw units)"
                                color: root.primary
                                placeholderTextColor: root.secondary
                                background: Rectangle {
                                    color: fieldTheme.inset
                                    radius: 7
                                    border.color: root.line
                                }
                                enabled: !root.approvalBusy
                                validator: RegularExpressionValidator {
                                    regularExpression: /^(0|[1-9][0-9]{0,19})$/
                                }
                            }

                            DialogActionButton {
                                objectName: "approvalReviewFeeButton"
                                palette.button: fieldTheme.muted
                                palette.buttonText: root.primary
                                text: root.approvalBusy
                                    ? "Reviewing…"
                                    : "Review fee"
                                enabled: !root.approvalBusy
                                    && providerApprovalTip.acceptableInput
                                    && !!root.backend
                                    && !!root.backend.reviewProviderTransfer
                                    && !!root.activeApproval
                                onClicked: {
                                    var id = root.activeApproval.requestId

                                    if (!root.validProviderApprovalId(id))
                                        return

                                    root.backend.reviewProviderTransfer(
                                        id, providerApprovalTip.text)
                                }
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3

                            visible: !!root.providerFeeReview
                                && root.providerFeeReview.tip === providerApprovalTip.text

                            Text {
                                objectName: "providerFeeEstimate"
                                Layout.fillWidth: true
                                text: root.providerFeeReview
                                    ? "Estimated fee · " +
                                        root.formatBaseUnits(root.providerFeeReview.feeAtHead)
                                    : ""
                                color: root.primary
                                font.pixelSize: 12
                                wrapMode: Text.WrapAnywhere
                            }

                            Text {
                                objectName: "providerFeeMaximum"
                                Layout.fillWidth: true
                                text: root.providerFeeReview
                                    ? "Enforceable maximum fee · " +
                                        root.formatBaseUnits(root.providerFeeReview.maxCharge)
                                    : ""
                                color: root.primary
                                font.pixelSize: 12
                                wrapMode: Text.WrapAnywhere
                            }

                            Text {
                                objectName: "providerFeeMaximumDebit"
                                Layout.fillWidth: true
                                text: root.providerFeeReview && root.activeApproval
                                    ? "Maximum debit · " +
                                        root.formatBaseUnits(root.addDecimal(
                                            root.le16ToDecimal(root.activeApproval.amountLe16Hex),
                                            root.providerFeeReview.maxCharge))
                                    : ""
                                color: root.primary
                                font.pixelSize: 12
                                wrapMode: Text.WrapAnywhere
                            }

                            Text {
                                objectName: "providerFeePayer"
                                Layout.fillWidth: true
                                text: root.providerFeeReview
                                    ? "Fee payer · " +
                                        root.providerFeeReview.payer
                                    : ""
                                color: root.secondary
                                font.pixelSize: 10
                                wrapMode: Text.WrapAnywhere
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: "Simulation only. Reviewing fees does not authorize sending."
                            color: root.secondary
                            font.pixelSize: 10
                            wrapMode: Text.Wrap
                        }
                    }



                    }
                }

                DialogActionButton {
                    id: approvalRiskAcknowledgment
                    objectName: "programMutableRiskAcknowledgment"
                    Layout.fillWidth: true
                    Layout.preferredHeight: 34
                    enabled: !root.backgroundSyncBusy && !root.approvalBusy && !root.programSourceVerifying
                    visible: !providerApprovalDialogBox.processing && root.programRiskRequired && !!root.genericProgramFee
                    readonly property bool riskAccepted: !!root.genericProgramFee &&
                        root.programRiskAcknowledgedDigest === root.genericProgramFee.approvalDigest
                    visualRole: riskAccepted ? "secondary" : "primary"
                    text: (riskAccepted ? "✓ " : "□ ") + (root.associatedPrivateTokenApproval && root.foreignTokenApproval ? "I accept linkage, delivery and upgrade risks" : root.associatedTokenApproval ? "I accept both programs’ upgrade risk" : root.foreignTokenApproval ? "I accept the linkage and delivery risks" : root.tokenLinkApproval ? "I accept the initialization link and upgrade risk" : "I accept the deployer's upgrade risk")
                    onClicked: root.programRiskAcknowledgedDigest = root.genericProgramFee && root.programRiskAcknowledgedDigest !== root.genericProgramFee.approvalDigest ? root.genericProgramFee.approvalDigest : ""
                }

                FieldBusyIndicator {
                    objectName: "programSubmissionProgress"
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 40
                    visible: providerApprovalDialogBox.submitting
                    running: visible
                }

                FieldBusyIndicator {
                    objectName: "programFeeCalculationProgress"
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 40
                    visible: providerApprovalDialogBox.reviewingProgram
                    running: visible
                }

                DialogActionButton {
                    objectName: "walletTokenQuoteLater"
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: Math.max(130, implicitWidth)
                    visible: providerApprovalDialogBox.reviewingProgram && root.walletTokenApproval
                    text: "Keep draft"
                    visualRole: "secondary"
                    onClicked: root.openedProviderApprovalKey = ""
                }

                // Footer: fixed during review. Later and Reject on the left,
                // the one primary action on the right.
                RowLayout {
                    id: approvalFooter
                    visible: !providerApprovalDialogBox.processing
                    enabled: !root.backgroundSyncBusy && !providerApprovalDialogBox.processing
                    objectName: "providerApprovalFooter"
                    Layout.fillWidth: true
                    Layout.fillHeight: false
                    Layout.preferredHeight: 44
                    Layout.maximumHeight: 44
                    spacing: 9

                    DialogActionButton {
                        objectName: "approvalLaterButton"
                        Layout.preferredWidth: root.walletTokenApproval ? Math.max(112, implicitWidth) : 100
                        Layout.minimumWidth: root.walletTokenApproval ? Math.max(64, Math.min(100, implicitWidth)) : 64
                        Layout.fillWidth: providerApprovalDialogBox.narrow
                        Layout.fillHeight: true
                        text: root.walletTokenApproval ? (root.approvalStatusUncertain ? "Close" : "Keep draft") : "Later"
                        enabled: !root.approvalBusy
                        onClicked: root.openedProviderApprovalKey = ""
                    }

                    DialogActionButton {
                        id: approvalRejectAction
                        objectName: "approvalRejectButton"
                        Layout.preferredWidth: root.walletTokenApproval ? 126 : 100
                        Layout.minimumWidth: 64
                        Layout.fillWidth: providerApprovalDialogBox.narrow
                        Layout.fillHeight: true
                        visualRole: "danger"
                        text: root.walletTokenApproval ? "Cancel draft" : "Reject"
                        enabled: !root.approvalBusy && !root.approvalStatusUncertain
                        onClicked: {
                            approvalPin.text = ""
                            if (root.activeApproval && root.backend)
                                root.backend.rejectTransaction(root.activeApproval.requestId)
                        }
                        // Kept for older tests that click the area directly.
                        MouseArea {
                            objectName: "approvalRejectMouse"
                            anchors.fill: parent
                            enabled: approvalRejectAction.enabled
                            cursorShape: Qt.PointingHandCursor
                            onClicked: approvalRejectAction.clicked()
                        }
                    }

                    Item { Layout.fillWidth: true; visible: !providerApprovalDialogBox.narrow }

                        Rectangle {
                            Layout.minimumWidth: 0
                            Layout.preferredWidth: 150
                            Layout.fillHeight: true
                            radius: 13
                            color: fieldTheme.accentSoft
                            border.width: 1
                            border.color: fieldTheme.accentBorder
                            objectName: "approvalExecuteButton"
                            visible: !root.publicProgramApproval && !root.programExecutionAvailable && !root.walletTokenApproval

                            // The core advertises execution availability; a current
                            // review and explicit click are independently required.
                            opacity: root.approvalBusy || !root.approvalExecutable ? 0.4 : 1.0

                            Text {
                                anchors.centerIn: parent
                                width: parent.width - 8
                                horizontalAlignment: Text.AlignHCenter
                                wrapMode: Text.WordWrap
                                text: root.approvalBusy
                                    ? "Working…"
                                    : !root.approvalExecutable
                                    ? "Sending disabled"
                                    : root.approvalIsKeycard
                                        ? "Sign & approve"
                                        : "Confirm and send"
                                color: root.primary
                                font.pixelSize: 11
                                font.weight: Font.DemiBold
                            }

                            MouseArea {
                                objectName: "approvalExecuteMouse"
                                anchors.fill: parent
                                enabled: !root.approvalBusy && root.approvalExecutable
                                cursorShape: Qt.PointingHandCursor

                                onClicked: {
                                    if (!root.activeApproval
                                            || !root.backend
                                            || !root.approvalExecutable)
                                        return

                                    if (root.approvalIsKeycard) {
                                        if (approvalPin.text.length === 0)
                                            return

                                        var enteredPin =
                                            approvalPin.text

                                        approvalPin.text = ""

                                        root.backend
                                            .executeKeycardTransaction(
                                                root.activeApproval.requestId,
                                                enteredPin)

                                        enteredPin = ""
                                    } else {
                                        approvalPin.text = ""

                                        root.backend
                                            .executeTransaction(
                                                root.activeApproval.requestId,
                                                root.providerFeeReview.confirmationToken)
                                    }
                                }
                            }
                        }
                        DialogActionButton {
                            objectName: "walletReviewFeeButton"
                            Layout.preferredWidth: 150
                            Layout.fillHeight: true
                            visible: root.walletTokenApproval && !root.genericProgramFee
                            visualRole: "primary"
                            text: root.approvalBusy ? "Checking status…" : root.programSourceVerifying ? "Calculating…" : root.approvalStatusUncertain ? "Check status" : root.foreignTokenApproval && !root.programExecutionAvailable ? "Retry verification" : "Retry fee review"
                            enabled: !root.programSourceVerifying && !root.approvalBusy
                                && (root.approvalStatusUncertain || root.programExecutionAvailable || root.programVerificationPossible)
                            onClicked: {
                                if(root.approvalStatusUncertain) root.backend.refreshApprovals()
                                else root.checkWalletProgramFee()
                            }
                        }
                        DialogActionButton {
                            objectName: "genericProgramConfirmButton"
                            Layout.preferredWidth: 150
                            Layout.fillHeight: true
                            visible: root.programExecutionAvailable && !!root.genericProgramFee
                            visualRole: enabled ? "primary" : "secondary"
                            text: root.walletTokenInitialization ? "Confirm creation" : "Confirm and send"
                            enabled: !!root.genericProgramFee && !root.approvalBusy && !root.programSourceVerifying && !root.approvalStatusUncertain &&
                                (!root.programRiskRequired || root.programRiskAcknowledgedDigest === root.genericProgramFee.approvalDigest)
                            onClicked: {
                                if(root.genericProgramFee && root.activeApproval) {
                                    root.walletReviewNoticeContext=null
                                    root.programPendingRequestId=String(root.activeApproval.requestId)
                                    root.programPendingTerms=root.programPendingDescription(root.activeApproval,root.genericProgramFee)
                                    if(root.ownedPrivateTokenApproval)
                                        root.backend.executeOwnedPrivateToken(String(root.activeApproval.requestId),root.programApprovalRiskPrefix+root.genericProgramFee.approvalDigest)
                                    else root.backend.executeApprovalProgram(String(root.activeApproval.requestId),root.programApprovalRiskPrefix+root.genericProgramFee.approvalDigest)
                                }
                            }
                        }
                }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap

                        id: approvalReadiness
                        objectName: "programApprovalReadiness"
                        visible: !root.walletTokenApproval || providerApprovalDialogBox.processing || !root.genericProgramFee || root.approvalError.length > 0
                        text: providerApprovalDialogBox.submitting
                            ? "Keep Field Wallet open."
                            : providerApprovalDialogBox.reviewingProgram
                            ? (root.walletTokenApproval ? (root.programReviewOperation === "recipient" ? "Checking recipient and program evidence. Saved in Drafts. Nothing signed or sent." : "Saved in Drafts. Nothing signed or sent.") : "Nothing signed or sent.")
                            : root.approvalError.length > 0
                            ? "Read the result above before proceeding."
                            : root.walletTokenApproval && !root.genericProgramFee
                            ? (root.programSourceVerifying ? "Calculating fee. Nothing signed or sent."
                                : root.programVerificationKey && !root.programExecutionAvailable ? root.programReadinessText() : "Nothing signed or sent.")
                            : root.publicProgramApproval
                            ? root.programReadinessText()
                            : !root.submissionEnabled
                            ? "Sending is unavailable in this session. You can reject the request."
                            : !root.executionRouteSupported("provider", "public", "software")
                            ? "App transaction execution is unavailable in this session."
                            : !root.approvalExecutable
                            ? "A current fee review is required before confirming."
                            : root.approvalIsKeycard
                            ? "PIN is requested only for this hardware signature."
                            : "Confirm and send executes this reviewed LEZ transaction."
                        color: fieldTheme.textMuted
                        font.pixelSize: 8
                        horizontalAlignment: Text.AlignHCenter
                    }
            }
        }
    }

    // Always visible on every screen: this build is for testnet only.
    Rectangle {
        id: experimentalBadge
        objectName: "experimentalBadge"
        z: 10001
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.leftMargin: 14
        anchors.bottomMargin: 14
        width: Math.min(420, Math.max(0, parent.width - 28))
        height: experimentalText.implicitHeight + 12
        radius: 13
        color: fieldTheme.warningSoft
        border.width: 1
        border.color: fieldTheme.warningBorder

        Text {
            id: experimentalText
            anchors.centerIn: parent
            text: "EXPERIMENTAL · TESTNET ONLY · No real funds\nOnly install trusted modules. Never open another copy of this wallet while Field is running."
            width: Math.max(0, parent.width - 20)
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            color: fieldTheme.warning
            font.pixelSize: 10
            font.weight: Font.DemiBold
        }
    }

    // Global Field privacy screen.
    //
    // This obscures sensitive UI. It does not close
    // the underlying LEZ wallet or destroy the current UI state.
    Item {
        id: globalPrivacyLayer

        anchors.fill: parent
        z: 10000

        // Privacy screen.
        Rectangle {
            anchors.fill: parent
            visible: root.privacyMode
            color: root.color

            Image {
                anchors.fill: parent

                source:
                    "assets/branding/field-hero.png"

                fillMode: Image.PreserveAspectCrop
                smooth: true
                mipmap: true
            }

            // Consume all pointer interaction with the UI underneath.
            MouseArea {
                anchors.fill: parent
                hoverEnabled: true
            }
        }

        // Always-available privacy toggle.
        Rectangle {
            id: privacyButton

            objectName: "privacyButton"

            readonly property string actionLabel:
                root.privacyMode
                    ? "Show wallet contents"
                    : "Hide wallet contents"

            Accessible.role: Accessible.Button
            Accessible.name: actionLabel
            Accessible.description:
                "Visual privacy only. Does not lock the wallet."
            Accessible.onPressAction: root.togglePrivacyMode()

            ToolTip.visible: privacyMouse.containsMouse
            ToolTip.delay: 500
            ToolTip.text:
                actionLabel + " — wallet session remains unchanged"

            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 14
            anchors.bottomMargin: 14

            width: 34
            height: 34
            radius: 10

            color:
                privacyMouse.containsMouse
                    ? fieldTheme.muted
                    : "transparent"

            border.width:
                privacyMouse.containsMouse
                    ? 1
                    : 0

            border.color: fieldTheme.borderStrong

            Canvas {
                id: privacyIcon

                anchors.centerIn: parent

                width: 18
                height: 20

                onPaint: {
                    var ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)

                    ctx.strokeStyle = fieldTheme.textSecondary
                    ctx.lineWidth = 1.5
                    ctx.lineCap = "round"
                    ctx.lineJoin = "round"

                    // Eye outline.
                    ctx.beginPath()
                    ctx.moveTo(1, 10)
                    ctx.bezierCurveTo(5, 3, 13, 3, 17, 10)
                    ctx.bezierCurveTo(13, 17, 5, 17, 1, 10)
                    ctx.closePath()
                    ctx.stroke()

                    // Iris.
                    ctx.beginPath()
                    ctx.arc(9, 10, 2.7, 0, Math.PI * 2)
                    ctx.stroke()

                    // Eye-off when the privacy screen is active.
                    if (root.privacyMode) {
                        ctx.beginPath()
                        ctx.moveTo(2, 3)
                        ctx.lineTo(16, 17)
                        ctx.stroke()
                    }
                }

                Connections {
                    target: root

                    function onPrivacyModeChanged() {
                        privacyIcon.requestPaint()
                    }
                }
            }

            MouseArea {
                id: privacyMouse

                anchors.fill: parent
                hoverEnabled: true

                cursorShape:
                    Qt.PointingHandCursor

                onClicked:
                    root.togglePrivacyMode()
            }
        }
    }


    // Connected Apps: explicit review only. Never auto-approve.
    Rectangle {
        id: connectedAppsPanel
        objectName: "connectedAppsPanel"
        anchors.fill: parent
        z: 49
        color: fieldTheme.scrim

        property bool opened: false
        property string reviewedSnapshot: ""
        property string reviewAction: ""
        onReviewActionChanged: if (connectionScroll.contentItem)
            connectionScroll.contentItem.contentY = 0
        property string requestId: ""
        property string moduleName: ""
        property string moduleInstance: ""
        property string selectedAccount: ""
        property string selectedKind: ""
        property bool advancedOpen: false

        readonly property string snapshotText:
            backend ? backend.connectionSnapshotJson : "{}"
        readonly property var snapshot: parse(snapshotText, {})
        readonly property var requests: snapshot.requests || []
        readonly property var apps: snapshot.apps || []
        readonly property bool busy: backend ? backend.connectionBusy : true
        readonly property bool inventoryReady: snapshot.ok === true

        readonly property var accounts:
            backend ? parse(backend.accountsJson, []) : []

        // This snapshot is validated and cleared on context changes by the
        // backend. Grants in apps are not actionable connection requests.
        readonly property int pendingRequestCount:
            !root.privacyMode && root.walletState === "open" && inventoryReady && Array.isArray(requests)
            ? requests.length : 0
        readonly property string pendingRequestLabel:
            pendingRequestCount + (pendingRequestCount === 1 ? " connection request" : " connection requests")

        readonly property var reviewedRequest: findRequest()
        readonly property var reviewedApp: findApp()

        visible: opened && !root.privacyMode &&
                 root.walletState === "open" && !root.approvalVisible
        enabled: visible
        focus: visible

        function parse(value, fallback) {
            try {
                return JSON.parse(value)
            } catch (error) {
                return fallback
            }
        }

        function safe(value) { return root.safeAppIdentity(value) }

        function grantAccountLabel(grant) {
            var kind = grant.accountKind === "private" ? "Private" :
                grant.accountKind === "public" ? "Public" : safe(grant.accountKind)
            var inventory = root.accounts
            for (var i = 0; i < inventory.length; ++i) {
                var account = inventory[i]
                if (account.accountId === grant.accountId &&
                        account.accountKind === grant.accountKind && account.name)
                    return safe(account.name)
            }
            return kind + " account"
        }

        function capabilityLabel(capability) {
            switch (capability) {
            case "account.identity.read":
                return "Read this account's address"
            case "account.balance.read":
                return "Read this account's balance"
            case "transaction.propose":
                return "Propose transfers for you to review and send"
            case "account.private.access":
                return "See one of your PRIVATE accounts (its address, and its balance or transfer proposals only if listed). Approved separately; disconnect revokes it."
            case "program.public.propose":
            case "public_program.propose":
                return "Propose public program calls for you to review and approve"
            default:
                return "Unsupported capability"
            }
        }

        function appliedText(outcome) {
            if (outcome.cleanupPending)
                return "Access revoked. The transaction journal could not be written, so older"
                    + " pending proposals from this app may not have been cleared. They cannot"
                    + " execute without a new grant, and Field clears them before transaction"
                    + " access can be granted again."
            const count = outcome.rejectedProposals
            if (typeof count === "number" && count > 0)
                return "Action confirmed by wallet. " + count + " older pending proposal"
                    + (count === 1 ? " from this app was" : "s from this app were")
                    + " rejected and can no longer be executed."
            return "Action confirmed by wallet."
        }

        function errorText(code) {
            switch (code) {
            case "transaction_rejection_not_saved":
            case "transaction_state_unavailable":
                return "Nothing changed. Transaction access cannot be granted while the"
                    + " transaction journal cannot be written, because this app's older"
                    + " proposals must be rejected first. Try again once wallet storage is"
                    + " writable."
            case "permission_revocation_not_saved":
                return "The revocation could not be saved. All connected-app access is blocked"
                    + " until Field restarts; repeat the action after restarting."
            case "permission_update_not_saved":
                return "The permission change could not be saved. All connected-app access is"
                    + " blocked until Field restarts."
            default:
                return safe(code)
            }
        }

        function outcomeLabel(outcome) {
            const target = safe(outcome.target)
            switch (outcome.action) {
            case "approve":
                return "approval of request " + target
            case "reject":
                return "rejection of request " + target
            case "disconnect":
                return "disconnect of " + target
            default:
                return "the last action"
            }
        }

        function clearReview() {
            reviewedSnapshot = ""
            reviewAction = ""
            requestId = ""
            moduleName = ""
            moduleInstance = ""
            selectedAccount = ""
            selectedKind = ""
            advancedOpen = false
        }

        function openPanel() {
            if (!backend || root.privacyMode || root.walletState !== "open")
                return
            clearReview()
            opened = true
            backend.refreshConnections()
            forceActiveFocus()
        }

        function closePanel() {
            clearReview()
            opened = false
        }

        function reviewRequest(request) {
            if (busy || !inventoryReady)
                return
            clearReview()
            reviewedSnapshot = snapshotText
            requestId = request.requestId
            reviewAction = "request"
        }

        function reviewDisconnect(app) {
            if (busy || !inventoryReady)
                return
            clearReview()
            reviewedSnapshot = snapshotText
            moduleName = app.moduleName
            moduleInstance = app.moduleInstance
            reviewAction = "disconnect"
        }

        function findRequest() {
            const reviewed = parse(reviewedSnapshot, {})
            const items = reviewed.requests || []
            for (let i = 0; i < items.length; ++i) {
                if (items[i].requestId === requestId)
                    return items[i]
            }
            return null
        }

        function findApp() {
            const reviewed = parse(reviewedSnapshot, {})
            const items = reviewed.apps || []
            for (let i = 0; i < items.length; ++i) {
                if (items[i].moduleName === moduleName &&
                    items[i].moduleInstance === moduleInstance)
                    return items[i]
            }
            return null
        }

        // A public connection is granted for one public account; a
        // private-access request (CK4) only for one private account, chosen
        // here explicitly and separately.
        function privateAccessRequested() {
            return !!reviewedRequest &&
                reviewedRequest.capabilities.indexOf("account.private.access") >= 0
        }
        function requiredAccountKind() {
            return privateAccessRequested() ? "private" : "public"
        }
        function programPermissionRequested() {
            return !!reviewedRequest && (reviewedRequest.capabilities.indexOf("public_program.propose") >= 0 ||
                reviewedRequest.capabilities.indexOf("program.public.propose") >= 0 ||
                reviewedRequest.capabilities.indexOf("transaction.propose") >= 0)
        }

        function accountAvailable() {
            if (selectedKind !== requiredAccountKind())
                return false
            if (!selectedAccount || !backend || !backend.accountsLoaded)
                return false

            for (let i = 0; i < accounts.length; ++i) {
                if (accounts[i].accountId === selectedAccount &&
                    accounts[i].accountKind === selectedKind)
                    return true
            }
            return false
        }

        readonly property bool reviewCurrent:
            visible && !busy && inventoryReady &&
            reviewedSnapshot !== "" && reviewedSnapshot === snapshotText

        onSnapshotTextChanged: {
            if (reviewedSnapshot !== "" && reviewedSnapshot !== snapshotText)
                clearReview()
        }

        onVisibleChanged: {
            if (!visible)
                clearReview()
        }

        Keys.onEscapePressed: closePanel()

        Connections {
            target: root

            function onPrivacyModeChanged() {
                if (root.privacyMode)
                    connectedAppsPanel.closePanel()
            }

            function onStoragePathChanged() {
                connectedAppsPanel.closePanel()
            }

            function onWalletStateChanged() {
                connectedAppsPanel.closePanel()
            }
        }

        Connections {
            target: backend

            function onWalletSwitchBusyChanged() {
                if (backend.walletSwitchBusy)
                    connectedAppsPanel.closePanel()
            }

            function onZoneBindingBusyChanged() {
                if (backend.zoneBindingBusy)
                    connectedAppsPanel.closePanel()
            }

            function onZoneBindingJsonChanged() {
                connectedAppsPanel.closePanel()
            }
        }

        // Prevent interaction with wallet controls behind the overlay.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onClicked: {}
            onWheel: function(wheel) { wheel.accepted = true }
        }

        component ConnectionText: Text {
            Layout.fillWidth: true
            color: root.primary
            font.pixelSize: 13
            textFormat: Text.PlainText
            wrapMode: Text.WrapAnywhere
        }

        Rectangle {
            id: connectionDialog
            objectName: "connectionDialog"
            anchors.centerIn: parent
            width: Math.min(560, parent.width - 32)
            height: Math.min(720, parent.height - 32,
                Math.max(220, connectionContent.implicitHeight + connectionHeader.implicitHeight
                    + (connectionFooter.visible ? connectionFooter.implicitHeight + 14 : 0) + 54))
            radius: 12
            color: fieldTheme.dialog
            border.color: root.line

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 20
                spacing: 14

                RowLayout {
                    id: connectionHeader
                    objectName: "connectionHeader"
                    Layout.fillWidth: true

                    ConnectionText {
                        text: connectedAppsPanel.reviewAction === "request"
                              ? "Review connection request"
                              : connectedAppsPanel.reviewAction === "disconnect"
                                ? "Confirm disconnect" : "Connected apps"
                        font.pixelSize: 20
                        font.bold: true
                    }

                    FieldActionButton {
                        text: "Done"
                        onClicked: connectedAppsPanel.closePanel()
                    }
                }

                ScrollView {
                    id: connectionScroll
                    objectName: "connectionScroll"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 0
                    clip: true
                    rightPadding: 10
                    contentWidth: availableWidth
                    contentHeight: connectionContent.implicitHeight
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ScrollBar.vertical: ScrollBar {
                        objectName: "connectionScrollBar"
                        policy: connectionScroll.contentHeight > connectionScroll.availableHeight
                            ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                        width: 8
                        background: Rectangle { radius: 4; color: fieldTheme.inset }
                        contentItem: Rectangle {
                            implicitWidth: 5
                            radius: 3
                            color: root.line
                        }
                    }

                    ColumnLayout {
                        id: connectionContent
                        objectName: "connectionContent"
                        width: connectionScroll.availableWidth
                        height: implicitHeight
                        spacing: 10
                        ConnectionText {
                            objectName: "connectionWalletScope"
                            text: "Wallet · " + connectedAppsPanel.safe(root.currentWalletLabel)
                            color: root.secondary
                        }

                        DialogActionButton {
                            objectName: "connectionAdvancedToggle"
                            Layout.fillWidth: true
                            text: connectedAppsPanel.advancedOpen ? "Hide advanced details" : "Advanced details"
                            onClicked: connectedAppsPanel.advancedOpen = !connectedAppsPanel.advancedOpen
                        }

                        ConnectionText {
                            id: connectionErrorText
                            objectName: "connectionErrorText"
                            visible: backend && backend.connectionError !== ""
                            text: visible ? connectedAppsPanel.errorText(backend.connectionError) : ""
                            color: fieldTheme.error
                        }

                        ConnectionText {
                            id: connectionOutcomeText
                            objectName: "connectionOutcomeText"
                            readonly property var outcome:
                                backend ? connectedAppsPanel.parse(backend.connectionResult, {}) : ({})
                            visible: outcome.state === "applied" || outcome.state === "unknown"
                            text: outcome.state === "applied"
                                  ? connectedAppsPanel.appliedText(outcome)
                                  : "Outcome unknown: " + connectedAppsPanel.outcomeLabel(outcome)
                                    + " may or may not have been applied. It will not be retried."
                                    + " Check the list before deciding what to do next."
                            color: root.secondary
                        }


                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: connectedAppsPanel.reviewAction === ""
                            spacing: 10

                            RowLayout {
                                Layout.fillWidth: true

                                ConnectionText {
                                    text: "Pending requests"
                                    font.bold: true
                                }

                                FieldActionButton {
                                    objectName: "refreshConnectionsButton"
                                    text: "Refresh"
                                    enabled: !connectedAppsPanel.busy
                                    onClicked: backend.refreshConnections()
                                }
                            }

                            ConnectionText {
                                visible: !connectedAppsPanel.inventoryReady
                                text: connectedAppsPanel.busy
                                      ? "Loading connections..."
                                      : "Connection inventory unavailable."
                                color: root.secondary
                            }

                            ConnectionText {
                                visible: connectedAppsPanel.inventoryReady &&
                                         connectedAppsPanel.requests.length === 0
                                text: "No pending requests"
                                color: root.secondary
                            }

                            Repeater {
                                model: connectedAppsPanel.requests

                                delegate: RowLayout {
                                    id: pendingConnectionRow
                                    objectName: "pendingConnectionRequestRow"
                                    required property var modelData
                                    Layout.fillWidth: true
                                    spacing: 12

                                    ColumnLayout {
                                        objectName: "pendingConnectionRequestIdentity"
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        spacing: 5

                                        ConnectionText {
                                            text: connectedAppsPanel.safe(pendingConnectionRow.modelData.moduleName)
                                            font.bold: true
                                            color: root.cyan
                                        }

                                        ConnectionText {
                                            visible: connectedAppsPanel.advancedOpen || pendingConnectionRow.modelData.moduleInstance !== ""
                                            text: "Instance: " + (pendingConnectionRow.modelData.moduleInstance === ""
                                                ? "(default)" : connectedAppsPanel.safe(pendingConnectionRow.modelData.moduleInstance))
                                            color: root.secondary
                                        }

                                        ConnectionText {
                                            text: root.appPublisherStatus
                                            color: root.secondary
                                        }
                                    }

                                    DialogActionButton {
                                        text: "Review request"
                                        objectName: "reviewConnectionRequestButton"
                                        visualRole: "primary"
                                        Layout.alignment: Qt.AlignRight | Qt.AlignVCenter
                                        Accessible.name: "Review connection request from " + connectedAppsPanel.safe(pendingConnectionRow.modelData.moduleName)
                                        enabled: !connectedAppsPanel.busy
                                        onClicked: connectedAppsPanel.reviewRequest(pendingConnectionRow.modelData)
                                    }
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 1
                                color: root.line
                            }

                            ConnectionText {
                                text: "Connected applications"
                                font.bold: true
                            }

                            ConnectionText {
                                visible: connectedAppsPanel.inventoryReady &&
                                         connectedAppsPanel.apps.length === 0
                                text: "No connected apps"
                                color: root.secondary
                            }

                            Repeater {
                                model: connectedAppsPanel.apps

                                delegate: ColumnLayout {
                                    id: applicationRow
                                    required property var modelData
                                    Layout.fillWidth: true
                                    spacing: 5

                                    ConnectionText {
                                        text: connectedAppsPanel.safe(applicationRow.modelData.moduleName)
                                        font.bold: true
                                        color: root.cyan
                                    }

                                    ConnectionText {
                                        visible: connectedAppsPanel.advancedOpen || applicationRow.modelData.moduleInstance !== ""
                                        text: "Instance: " + (applicationRow.modelData.moduleInstance === ""
                                            ? "(default)" : connectedAppsPanel.safe(applicationRow.modelData.moduleInstance))
                                        color: root.secondary
                                    }

                                    ConnectionText {
                                        text: root.appPublisherStatus
                                        color: root.secondary
                                    }

                                    Repeater {
                                        model: applicationRow.modelData.grants

                                        delegate: ColumnLayout {
                                            id: grantRow
                                            required property var modelData
                                            Layout.fillWidth: true

                                            ConnectionText {
                                                objectName: "connectionGrantAccount"
                                                text: connectedAppsPanel.grantAccountLabel(grantRow.modelData)
                                                font.bold: true
                                            }
                                            ConnectionText {
                                                objectName: "connectionGrantAddress"
                                                text: connectedAppsPanel.advancedOpen
                                                    ? root.transactionDisplayAddress(grantRow.modelData.accountId)
                                                    : root.base58FromAccountHex(grantRow.modelData.accountId)
                                                        ? root.shortAccount(root.base58FromAccountHex(grantRow.modelData.accountId))
                                                        : "Address unavailable"
                                                color: root.secondary
                                            }

                                            Repeater {
                                                model: grantRow.modelData.capabilities

                                                delegate: ConnectionText {
                                                    objectName: "connectionGrantPermission"
                                                    required property var modelData
                                                    text: connectedAppsPanel.capabilityLabel(modelData)
                                                    color: root.secondary
                                                }
                                            }
                                        }
                                    }

                                    DialogActionButton {
                                        objectName: "reviewDisconnectButton"
                                        text: "Disconnect application"
                                        visualRole: "dangerSecondary"
                                        implicitHeight: 32
                                        enabled: !connectedAppsPanel.busy
                                        onClicked: connectedAppsPanel.reviewDisconnect(applicationRow.modelData)
                                    }
                                }
                            }
                        }

                        // Immutable requested capabilities and explicit account choice.
                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: connectedAppsPanel.reviewAction === "request" &&
                                     connectedAppsPanel.reviewedRequest !== null
                            spacing: 10

                            ConnectionText {
                                text: connectedAppsPanel.reviewedRequest
                                      ? connectedAppsPanel.safe(connectedAppsPanel.reviewedRequest.moduleName)
                                      : ""
                                color: root.cyan
                            }

                            ConnectionText {
                                visible: connectedAppsPanel.advancedOpen || (!!connectedAppsPanel.reviewedRequest && connectedAppsPanel.reviewedRequest.moduleInstance !== "")
                                text: connectedAppsPanel.reviewedRequest
                                      ? "Instance: " + (connectedAppsPanel.reviewedRequest.moduleInstance === ""
                                          ? "(default)" : connectedAppsPanel.safe(connectedAppsPanel.reviewedRequest.moduleInstance))
                                      : ""
                            }

                            ConnectionText {
                                objectName: "connectionAppPublisherStatus"
                                text: root.appPublisherStatus
                                    + (connectedAppsPanel.advancedOpen ? "\n" + root.appPublisherExplanation : "")
                                color: root.secondary
                            }

                            ConnectionText {
                                text: "Requested permissions"
                                font.bold: true
                            }

                            Repeater {
                                objectName: "connectionRequestedPermissions"
                                model: connectedAppsPanel.reviewedRequest
                                       ? connectedAppsPanel.reviewedRequest.capabilities : []

                                delegate: ConnectionText {
                                    required property var modelData
                                    text: connectedAppsPanel.capabilityLabel(modelData)
                                }
                            }

                            ConnectionText {
                                text: "Approve these permissions or reject."
                                color: root.secondary
                            }

                            ConnectionText {
                                text: "Choose an account"
                                font.bold: true
                            }

                            Repeater {
                                objectName: "connectionEligibleAccounts"
                                model: connectedAppsPanel.accounts.filter(function(a) {
                                    return a.accountKind === connectedAppsPanel.requiredAccountKind()
                                })

                                delegate: OwnedRecipientButton {
                                    required property var modelData
                                    objectName: "chooseConnectionAccountButton"
                                    Layout.fillWidth: true
                                    chosen: connectedAppsPanel.selectedAccount === modelData.accountId
                                        && connectedAppsPanel.selectedKind === modelData.accountKind
                                    enabled: connectedAppsPanel.reviewCurrent
                                        && modelData.accountKind === connectedAppsPanel.requiredAccountKind()
                                    text: root.transactionAccountLabel(modelData.accountId, modelData.accountKind)
                                    onClicked: {
                                        connectedAppsPanel.selectedAccount = modelData.accountId
                                        connectedAppsPanel.selectedKind = modelData.accountKind
                                    }
                                }
                            }
                            ConnectionText {
                                objectName: "connectionAccountEligibilityNote"
                                text: connectedAppsPanel.requiredAccountKind() === "private"
                                    ? "Only private accounts are eligible for this separate consent."
                                    : "Only public accounts are eligible for this request."
                                color: root.secondary
                                font.pixelSize: 11
                            }
                            ConnectionText {
                                objectName: "connectionChoiceAddress"
                                visible: connectedAppsPanel.advancedOpen && connectedAppsPanel.selectedAccount.length > 0
                                text: root.transactionDisplayAddress(connectedAppsPanel.selectedAccount)
                                color: root.secondary
                            }

                            ConnectionText {
                                objectName: "privateAccessDisclosure"
                                Layout.fillWidth: true
                                visible: connectedAppsPanel.privateAccessRequested()
                                text: "Private account access is separate consent. Only the listed permissions are granted; every transfer still requires your approval in Send."
                                color: fieldTheme.warning
                            }
                        }

                        // Explicit confirmation bound to the reviewed inventory.
                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: connectedAppsPanel.reviewAction === "disconnect" &&
                                     connectedAppsPanel.reviewedApp !== null

                            ConnectionText {
                                text: "Module: " + connectedAppsPanel.safe(connectedAppsPanel.moduleName)
                                color: root.cyan
                            }

                            ConnectionText {
                                text: "Instance: " + (connectedAppsPanel.moduleInstance === ""
                                    ? "(default)" : connectedAppsPanel.safe(connectedAppsPanel.moduleInstance))
                            }

                            ConnectionText {
                                text: "Disconnecting revokes this application's permissions for every granted account in the current wallet and zone."
                            }
                        }
                    }
                }
                ColumnLayout {
                    id: connectionFooter
                    objectName: "connectionFooter"
                    Layout.fillWidth: true
                    Layout.fillHeight: false
                    visible: connectedAppsPanel.reviewAction !== ""
                    spacing: 0
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: root.line }
                    RowLayout {
                        objectName: "connectionRequestFooter"
                        visible: connectedAppsPanel.reviewAction === "request" && connectedAppsPanel.reviewedRequest !== null
                        Layout.fillWidth: true

                        FieldActionButton {
                            objectName: "connectionBackButton"
                            text: "Back"
                            onClicked: connectedAppsPanel.clearReview()
                        }

                        Item { Layout.fillWidth: true }

                        FieldActionButton {
                            objectName: "rejectConnectionButton"
                            text: "Reject"
                            enabled: connectedAppsPanel.reviewCurrent
                            onClicked: {
                                backend.rejectConnection(
                                    connectedAppsPanel.reviewedSnapshot,
                                    connectedAppsPanel.requestId)
                                connectedAppsPanel.clearReview()
                            }
                        }

                        DialogActionButton {
                            objectName: "approveConnectionButton"
                            text: "Approve"
                            visualRole: enabled ? "primary" : "secondary"
                            enabled: connectedAppsPanel.reviewCurrent &&
                                     connectedAppsPanel.accountAvailable()
                            onClicked: {
                                backend.approveConnection(
                                    connectedAppsPanel.reviewedSnapshot,
                                    connectedAppsPanel.requestId,
                                    connectedAppsPanel.selectedAccount,
                                    connectedAppsPanel.selectedKind)
                                connectedAppsPanel.clearReview()
                            }
                        }
                    }
                    RowLayout {
                        objectName: "connectionDisconnectFooter"
                        visible: connectedAppsPanel.reviewAction === "disconnect" && connectedAppsPanel.reviewedApp !== null
                        Layout.fillWidth: true

                        FieldActionButton {
                            objectName: "cancelDisconnectButton"
                            text: "Cancel"
                            onClicked: connectedAppsPanel.clearReview()
                        }

                        Item { Layout.fillWidth: true }

                        DialogActionButton {
                            objectName: "confirmDisconnectButton"
                            text: "Confirm disconnect"
                            visualRole: "dangerSecondary"
                            implicitHeight: 32
                            enabled: connectedAppsPanel.reviewCurrent
                            onClicked: {
                                backend.disconnectApp(
                                    connectedAppsPanel.reviewedSnapshot,
                                    connectedAppsPanel.moduleName,
                                    connectedAppsPanel.moduleInstance)
                                connectedAppsPanel.clearReview()
                            }
                        }
                    }
                }
            }
        }
    }


}
