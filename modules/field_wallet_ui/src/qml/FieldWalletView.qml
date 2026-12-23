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
        readonly property color border: "#243C56"
        readonly property color borderStrong: "#304965"
        readonly property color borderInteractive: "#426887"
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
        readonly property color accentBorder: "#6652D2F1"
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
    // "shared" (the profile's LEZ wallet) or "named" (separate Field storage).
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
        if (raw === "wallet_open_failed")
            return "That password did not open this wallet. Check it and try again. "
                + "Leave it empty only for an older unencrypted wallet."
        if (raw === "wallet_in_use")
            return "This wallet is in use by another Field Wallet process. Close it, then try again."
        if (raw === "wallet_open_elsewhere")
            return "Another application has a wallet open in LEZ Core. Restart Field Wallet "
                + "(in Basecamp, restart Basecamp), then try again."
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

    readonly property var activeApproval:
        approvalTransactions.length > 0
            && !!approvalTransactions[0]
            && validProviderApprovalId(approvalTransactions[0].requestId)
            ? approvalTransactions[0]
            : null


    property string programVerificationKey: ""

    function clearProgramVerification() {
        programVerificationKey = ""
        if (backend && backend.clearTestimonialReview)
            backend.clearTestimonialReview()

        if (backend && backend.clearApprovalProgramVerification)
            backend.clearApprovalProgramVerification()
    }

    function requestProgramVerification() {
        if (!approvalVisible || !publicProgramApproval ||
                !backend || !backend.verifyApprovalProgramSource ||
                !zoneBinding || !zoneBinding.zoneId ||
                zoneBinding.pendingReopen)
            return

        clearProgramVerification()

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
            return "Verifying bytecode · Not executable"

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

            switch (result.artifactStatus) {
            case "artifact_match_immutable":
                return "Immutable bytecode match · Not executable"
            case "artifact_match_mutable":
                return "Mutable bytecode match · Not executable"
            case "not_registered":
                return "No trusted reference · Not executable"
            case "artifact_mismatch":
                return "Bytecode mismatch · Not executable"
            case "no_pinned_artifact":
                return "No pinned bytecode · Not executable"
            default:
                return "Unable to verify · Not executable"
            }
        } catch (error) {
            return "Unable to verify · Not executable"
        }
    }

    readonly property bool programVerificationPossible:
        approvalVisible && publicProgramApproval && !!backend &&
        !!backend.verifyApprovalProgramSource && !backend.approvalBusy &&
        !backend.approvalProgramVerificationBusy && !!zoneBinding &&
        !!zoneBinding.zoneId && !zoneBinding.pendingReopen
    readonly property bool programSourceVerifying:
        approvalVisible && !!backend && backend.approvalProgramVerificationBusy
    // A finished verification of this request that did not give a verified
    // Testimonial preview.
    readonly property bool programSourceFailed:
        testimonialProgramRequest && !programSourceVerifying &&
        programVerificationKey === providerApprovalKey && providerApprovalKey.length > 0 &&
        !!backend && !!backend.approvalProgramVerificationJson && !testimonialEffectPreview

    // Opening a Testimonial request starts its read-only source check once;
    // a failure offers Retry and is never retried automatically.
    property string autoVerifiedApprovalKey: ""
    function autoVerifyTestimonialSource() {
        if (!testimonialProgramRequest || !programVerificationPossible ||
                autoVerifiedApprovalKey === providerApprovalKey)
            return
        autoVerifiedApprovalKey = providerApprovalKey
        requestProgramVerification()
    }
    onProgramVerificationPossibleChanged: Qt.callLater(autoVerifyTestimonialSource)
    onTestimonialProgramRequestChanged: Qt.callLater(autoVerifyTestimonialSource)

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
            if (result.ok !== true || result.requestId !== String(activeApproval.requestId) ||
                    result.programId !== activeApproval.publicProgramId ||
                    result.zoneId !== zoneBinding.zoneId ||
                    !preview || preview.kind !== "raw_instruction" ||
                    typeof preview.instructionHex !== "string" ||
                    !/^([0-9a-f]{2})+$/.test(preview.instructionHex) ||
                    preview.instructionBytes !== preview.instructionHex.length / 2)
                return null
            return preview
        } catch (error) {
            return null
        }
    }

    // A decoded post comes only from the Testimonial reference adapter, on the
    // Testimonial program, with an immutable bytecode match. Other programs
    // show raw bytes only, whatever the core returns.
    readonly property var testimonialEffectPreview: {
        if (!testimonialProgramRequest ||
                programVerificationLabel !== "Immutable bytecode match · Not executable")
            return null

        var raw = programInstructionPreview
        if (!raw || raw.adapter !== "testimonial_v1_reference" || raw.decodeStatus !== "decoded")
            return null
        try {
            var preview = raw.decoded
            if (!preview || preview.kind !== "testimonial_publication" ||
                    typeof preview.text !== "string" ||
                    preview.text.length === 0 || preview.text.length > 622 ||
                    (preview.username !== null &&
                     (typeof preview.username !== "string" ||
                      preview.username.length > 622)))
                return null
            return preview
        } catch (error) {
            return null
        }
    }


    // Program registry evidence for the request under review, kept apart from the
    // bytecode match: a registry entry is its author's claim about source and
    // build, never a verified rebuild. Bound to the same request, program and
    // zone as programVerificationLabel.
    readonly property var approvalRegistry: {
        if (!approvalVisible || !testimonialProgramRequest || !backend ||
                !backend.approvalProgramVerificationJson || !zoneBinding ||
                programVerificationKey !== providerApprovalKey)
            return null
        try {
            var result = JSON.parse(backend.approvalProgramVerificationJson)
            if (result.ok !== true || result.requestId !== String(activeApproval.requestId) ||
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
    // Recorded source rebuild for the request under review: evidence shipped with
    // the app that a no-cache rebuild from source produced the pinned bytes. Not a
    // rebuild on this device, not a registry claim, and not the live check.
    readonly property var approvalRecordedRebuild: {
        if (!approvalVisible || !testimonialProgramRequest || !backend ||
                !backend.approvalProgramVerificationJson || !zoneBinding ||
                programVerificationKey !== providerApprovalKey)
            return null
        try {
            var result = JSON.parse(backend.approvalProgramVerificationJson)
            if (result.ok !== true || result.requestId !== String(activeApproval.requestId) ||
                    result.programId !== activeApproval.publicProgramId ||
                    result.zoneId !== zoneBinding.zoneId)
                return null
            var r = result.sourceRebuild
            if (!r || r.status !== "recorded_match" || r.localRebuild !== false ||
                    typeof r.userElfSha256 !== "string" || !/^[0-9a-f]{64}$/.test(r.userElfSha256) ||
                    typeof r.completed !== "string" || !/^\d{4}-\d{2}-\d{2}/.test(r.completed))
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
        var clip = function(v, n) { return typeof v === "string" ? (v.length > n ? v.slice(0, n) + "…" : v) : "" }
        if (part === "source")
            return "Claimed source · " + (c.sourceRepo ? clip(c.sourceRepo, 64) : "archive only")
                + (c.sourceCommit ? " @ " + clip(c.sourceCommit, 12) : "")
                + (c.sourceRoot ? " · " + clip(c.sourceRoot, 48) : "")
        var b = c.build || {}
        return "Claimed build · " + clip(b.binary, 48) + " · " + clip(b.builderImageTag, 48)
            + " · builder " + clip(b.builderImageDigest, 12) + " · lock " + clip(b.lockSha256, 12)
            + (b.features && b.features.length ? " · features " + b.features.length : "")
    }

    // Wallet-owned Testimonial composer (testnet). Field composes the request
    // from what is typed here; Review asks the core for a capped review and a
    // single-use ticket; Publish is the one explicit approval that signs and
    // sends. Any edit, or a change of account, wallet or zone, drops the
    // review. A returned hash is Submitted, never Published.
    Popup {
        id: testimonialComposerPopup
        objectName: "testimonialComposerPopup"
        anchors.centerIn: Overlay.overlay
        width: Math.min(root.width - 32, 560)
        height: Math.min(root.height - 32, testimonialComposeFlick.contentHeight + 40)
        padding: 20
        modal: true
        closePolicy: busy ? Popup.NoAutoClose : Popup.CloseOnEscape
        onOpened: {
            if (root.backend && root.backend.clearTestimonialReview)
                root.backend.clearTestimonialReview()
            // A fee limit belongs to one explicit review, never a later open.
            testimonialComposeText.text = ""
            testimonialComposeUsername.text = ""
            testimonialCap.text = ""
            testimonialComposeText.forceActiveFocus()
        }

        readonly property bool busy: !!root.backend && root.backend.testimonialBusy === true
        readonly property bool checkBusy: !!root.backend && root.backend.testimonialCheckBusy === true
        readonly property string submissionIdShort: "f0b52a48…dfd8c0fc"

        readonly property var result: {
            try {
                return root.backend && root.backend.testimonialReviewJson
                    ? JSON.parse(root.backend.testimonialReviewJson) : null
            } catch (e) { return null }
        }
        readonly property var publication: {
            try {
                return root.backend && root.backend.testimonialPublicationJson
                    ? JSON.parse(root.backend.testimonialPublicationJson) : null
            } catch (e) { return null }
        }

        // UTF-8 byte length, as the program bounds the fields in bytes.
        function utf8Bytes(text) {
            var n = 0
            for (var i = 0; i < text.length; ++i) {
                var c = text.charCodeAt(i)
                if (c < 0x80) n += 1
                else if (c < 0x800) n += 2
                else if (c >= 0xd800 && c <= 0xdbff) { n += 4; ++i }
                else n += 3
            }
            return n
        }
        // Characters Testimonial v1 refuses: controls (line breaks too) and
        // bidirectional overrides.
        function hasForbiddenCharacters(text) {
            return /[\u0000-\u001f\u007f-\u009f\u202a-\u202e\u2066-\u2069]/.test(text)
        }
        function isBlank(text) {
            return !/[^\s\u0085\u00a0\u1680\u2000-\u200a\u2028\u2029\u202f\u205f\u3000]/.test(text)
        }

        // Maximum fee: TestToken text -> canonical base units (u128), exact
        // string arithmetic on Field's 9-decimal scale. "" when not a cap.
        readonly property string maxU128: "340282366920938463463374607431768211455"
        function capBaseUnits(text) {
            var base = root.tokensToBaseUnits(text)
            if (!base.length || base === "0" || root.compareDecimal(base, maxU128) === 1)
                return ""
            return base
        }
        readonly property string capText: testimonialCap.text.trim()
        // Official Core's poll reports inclusion only; it does not return the
        // receipt, so Field cannot show the charged fee itself.
        readonly property string chargedFeeLine: "Charged fee: not reported by LEZ Core. "
            + "The read-only verifier prints it from the sequencer's receipt."
        readonly property string capBase: capBaseUnits(capText)
        readonly property int textBytes: utf8Bytes(testimonialComposeText.text)
        readonly property int usernameBytes: utf8Bytes(testimonialComposeUsername.text)

        readonly property string payerId: root.liveAccountId
        readonly property bool payerKeycard: !!root.backend && !!root.backend.keycardAccountId
            && root.backend.keycardAccountId === root.liveAccountId

        // Why Review cannot run, in words; "" when it can.
        readonly property string reviewBlocker: {
            if (busy) return ""
            if (root.walletState !== "open") return "Open your wallet to write a testimonial."
            if (!payerId.length) return "Select the account that pays the fee."
            if (root.liveAccountKind !== "public" || payerKeycard)
                return "Select a public software account: it pays the fee and is shown as the author."
            if (!root.zoneBinding.zoneId || root.zoneBinding.pendingReopen)
                return "Your wallet is not bound to the LEZ testnet zone yet."
            if (root.syncIncomplete) return "Wait until this wallet has finished syncing."
            if (!testimonialComposeText.text.length) return "Write your testimonial."
            if (isBlank(testimonialComposeText.text)) return "Your testimonial needs visible text."
            if (hasForbiddenCharacters(testimonialComposeText.text))
                return "Remove line breaks and control characters from your testimonial."
            if (textBytes > 512) return "Your testimonial is " + textBytes + " bytes; the limit is 512."
            if (testimonialComposeUsername.text.length && isBlank(testimonialComposeUsername.text))
                return "Clear the username or give it visible text."
            if (hasForbiddenCharacters(testimonialComposeUsername.text))
                return "Remove control characters from the username."
            if (usernameBytes > 64) return "The username is " + usernameBytes + " bytes; the limit is 64."
            if (!capText.length) return "Choose a fee limit in TestToken."
            if (!/^[0-9]*\.?[0-9]*$/.test(capText) || capText === ".")
                return "Enter the fee limit as a number, like 0.0001."
            var fraction = capText.indexOf(".") >= 0 ? capText.split(".")[1] : ""
            if (fraction.length > root.tokenDecimals)
                return "Use at most " + root.tokenDecimals + " decimals for the fee limit."
            if (!capBase.length)
                return root.tokensToBaseUnits(capText) === "0"
                    ? "The fee limit must be more than zero."
                    : "That fee limit is too large."
            return ""
        }

        // The current review, only while it matches exactly what is on screen.
        readonly property bool reviewed: !!result && result.ok === true && !!result.fee &&
            !!result.effect && result.status === undefined &&
            result.fee.maxCharge === capBase &&
            result.fee.payer === payerId &&
            result.effect.text === testimonialComposeText.text &&
            (result.effect.username === null || result.effect.username === undefined
                ? "" : result.effect.username) === testimonialComposeUsername.text

        readonly property string publishBlocker: {
            if (busy) return ""
            if (reviewed) return ""
            if (reviewBlocker.length) return reviewBlocker
            return "Review the publication first. Publish stays off until a review "
                + "matches the text, username, account and fee shown here."
        }

        function codeText(code) {
            switch (code) {
            case "fee_max_invalid": return "Choose a fee limit above zero."
            case "insufficient_balance_for_fee_cap":
                return "This account's balance is below the fee limit. Lower the limit or fund the account."
            case "balance_unavailable": return "Field could not read this account's balance. Try again."
            case "testimonial_text_empty": return "Write your testimonial."
            case "testimonial_text_too_long": return "Your testimonial is longer than 512 bytes."
            case "testimonial_text_invalid":
                return "Your testimonial has characters Testimonial does not accept (line breaks or control characters)."
            case "testimonial_username_too_long": return "The username is longer than 64 bytes."
            case "testimonial_username_invalid": return "The username has characters Testimonial does not accept."
            case "software_public_account_required":
                return "Select a public software account in this wallet to pay the fee."
            case "testimonial_requires_testnet_zone":
                return "This wallet is not bound to the LEZ testnet zone Testimonial runs on."
            case "testimonial_wallet_context_unverified":
                return "Field could not verify this wallet's zone binding."
            case "testimonial_context_changed":
                return "The account, wallet or zone changed. Review again."
            case "testimonial_request_expired":
                return "This draft expired (drafts are valid for one hour). Review again to start a new one."
            case "testimonial_request_not_yet_valid": return "Your computer's clock is ahead of the draft. Check the time."
            case "testimonial_already_published_by_account":
                return "This account has already published a testimonial. Testimonial accepts one per account."
            case "testimonial_already_submitted":
                return "A testimonial from this account was already submitted from this wallet."
            case "testimonial_outcome_unknown_do_not_resend":
                return "A publication from this account has an unknown outcome. Field will not send another one for it."
            case "program_source_unverified":
                return "Field could not verify the Testimonial program's code on chain, so it will not publish."
            case "payer_state_unavailable": return "Field could not read this account's on-chain state. Try again."
            case "wallet_busy": return "Another wallet operation is running. Try again when it finishes."
            case "wallet_not_ready": return "The wallet is not ready. Wait for it to finish loading or syncing."
            case "testimonial_review_required": return "Review the publication before publishing."
            case "testimonial_review_mismatch":
                return "The review did not match what you entered, so it was discarded. Review again."
            case "testimonial_draft_not_replaced":
                return "Field could not close the previous draft. Try again."
            case "testimonial_journal_barrier_failed":
                return "Field could not record the publication safely before sending. Nothing was sent."
            case "approval_not_authorized": return "Only Field's own window can publish."
            case "operation_in_progress": return "Another wallet operation is running. Try again shortly."
            }
            return "Field could not continue (" + code + ")."
        }

        function draftEdited() {
            if (!busy && root.backend && root.backend.clearTestimonialReview)
                root.backend.clearTestimonialReview()
        }
        function review() {
            if (reviewBlocker.length || busy || !root.backend)
                return
            root.backend.reviewWalletTestimonial(
                testimonialComposeText.text, testimonialComposeUsername.text, capBase)
        }
        function publish() {
            if (!reviewed || busy || !root.backend)
                return
            root.backend.publishTestimonial(String(result.requestId), capBase)
        }

        // Account changes drop the review in the backend; this also clears
        // the on-screen result of a previous account.
        Connections {
            target: root
            function onLiveAccountIdChanged() { testimonialComposerPopup.draftEdited() }
        }

        background: Rectangle {
            radius: 15
            color: fieldTheme.dialog
            border.width: 1
            border.color: root.line
        }

        component ComposerLabel: Text {
            color: root.secondary
            font.pixelSize: 12
            font.weight: Font.Medium
        }
        component ComposerField: Rectangle {
            property Item field
            radius: 9
            color: fieldTheme.inset
            border.width: 1
            border.color: field && field.activeFocus ? root.cyan
                : field && field.hovered ? fieldTheme.borderInteractive : root.line
            opacity: field && !field.enabled ? 0.55 : 1
        }
        component ComposerButton: Button {
            id: composerButton
            property bool primaryAction: false
            hoverEnabled: true
            implicitHeight: 40
            leftPadding: 18
            rightPadding: 18
            background: Rectangle {
                radius: 12
                border.width: 1
                color: !composerButton.enabled ? fieldTheme.inset
                    : composerButton.primaryAction
                        ? (composerButton.down ? fieldTheme.accentPressed : composerButton.hovered ? fieldTheme.accentHover : fieldTheme.accent)
                        : (composerButton.down ? fieldTheme.inset : composerButton.hovered ? fieldTheme.accentSoft : fieldTheme.inset)
                border.color: !composerButton.enabled ? root.line
                    : composerButton.activeFocus ? root.cyan
                    : composerButton.primaryAction ? fieldTheme.accentBorder : root.line
            }
            contentItem: Text {
                text: composerButton.text
                color: composerButton.enabled ? fieldTheme.textOnAccent : fieldTheme.textMuted
                opacity: composerButton.enabled ? 1 : 0.6
                font.pixelSize: 14
                font.weight: Font.DemiBold
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
        }

        contentItem: Flickable {
            id: testimonialComposeFlick
            clip: true
            contentWidth: width
            contentHeight: testimonialComposeContent.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        ColumnLayout {
            id: testimonialComposeContent
            width: testimonialComposeFlick.width
            spacing: 10

            RowLayout {
                Layout.fillWidth: true
                Text { text: "✎"; color: root.cyan; font.pixelSize: 20 }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Text {
                        text: "Write a testimonial"
                        color: root.primary
                        font.pixelSize: 19
                        font.weight: Font.DemiBold
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "Published publicly on the LEZ testnet from the account below. "
                            + "Nothing is signed until you press Publish."
                        color: root.secondary
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: payerColumn.implicitHeight + 16
                radius: 9
                color: fieldTheme.inset
                border.width: 1
                border.color: root.line
                ColumnLayout {
                    id: payerColumn
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 2
                    ComposerLabel { text: "Author and fee payer" }
                    Text {
                        objectName: "testimonialPayerText"
                        Layout.fillWidth: true
                        text: testimonialComposerPopup.payerId.length
                            ? root.selectedAccountName() + " · "
                                + root.shortAccount(root.publicAddress(testimonialComposerPopup.payerId))
                                + (root.liveAccountKind === "public" && !testimonialComposerPopup.payerKeycard
                                    ? " · Public · software" : " · not eligible")
                            : "No account selected"
                        textFormat: Text.PlainText
                        color: root.primary
                        font.pixelSize: 13
                        elide: Text.ElideRight
                    }
                }
            }

            ComposerLabel { text: "Your testimonial" }
            ComposerField {
                Layout.fillWidth: true
                Layout.preferredHeight: 104
                field: testimonialComposeText
                ScrollView {
                    anchors.fill: parent
                    TextArea {
                        id: testimonialComposeText
                        objectName: "testimonialTextInput"
                        enabled: !testimonialComposerPopup.busy
                        hoverEnabled: true
                        wrapMode: TextEdit.Wrap
                        placeholderText: "What would you like to say about Field Wallet?"
                        color: root.primary
                        placeholderTextColor: root.secondary
                        selectByMouse: true
                        background: null
                        // Testimonial v1 accepts one line: Enter does not add a break.
                        Keys.onReturnPressed: function(event) { event.accepted = true }
                        Keys.onEnterPressed: function(event) { event.accepted = true }
                        onTextChanged: testimonialComposerPopup.draftEdited()
                    }
                }
            }
            Text {
                Layout.alignment: Qt.AlignRight
                text: testimonialComposerPopup.textBytes + " / 512 bytes"
                color: testimonialComposerPopup.textBytes > 512 ? fieldTheme.error : root.secondary
                font.pixelSize: 11
            }

            ComposerLabel { text: "Username (optional)" }
            ComposerField {
                Layout.fillWidth: true
                Layout.preferredHeight: 40
                field: testimonialComposeUsername
                TextField {
                    id: testimonialComposeUsername
                    objectName: "testimonialUsernameInput"
                    anchors.fill: parent
                    enabled: !testimonialComposerPopup.busy
                    hoverEnabled: true
                    placeholderText: "Shown with your testimonial"
                    color: root.primary
                    placeholderTextColor: root.secondary
                    selectByMouse: true
                    background: null
                    onTextChanged: testimonialComposerPopup.draftEdited()
                }
            }

            // Official LEZ Core 0.8.1 quotes a call only by signing it (its
            // dry run), and Field signs nothing before approval: no estimate.
            Text {
                objectName: "testimonialFeeEstimate"
                Layout.fillWidth: true
                text: "Network fee · Fee estimate unavailable"
                textFormat: Text.PlainText
                color: root.primary
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }
            Text {
                objectName: "testimonialFeeEstimateWhy"
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                color: root.secondary
                font.pixelSize: 11
                text: "LEZ Core can only price this call by signing it, and Field signs nothing "
                    + "before you approve. Choose the most you are willing to pay instead."
            }
            ComposerLabel { objectName: "testimonialCapLabel"; text: "Fee limit you choose (" + root.tokenSymbol + ")" }
            ComposerField {
                Layout.fillWidth: true
                Layout.preferredHeight: 40
                field: testimonialCap
                TextField {
                    id: testimonialCap
                    objectName: "testimonialCapInput"
                    anchors.fill: parent
                    enabled: !testimonialComposerPopup.busy
                    hoverEnabled: true
                    inputMethodHints: Qt.ImhFormattedNumbersOnly
                    placeholderText: "The most you are willing to pay"
                    color: root.primary
                    placeholderTextColor: root.secondary
                    selectByMouse: true
                    background: null
                    onTextChanged: testimonialComposerPopup.draftEdited()
                }
            }
            Text {
                objectName: "testimonialCapHelp"
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                color: root.secondary
                font.pixelSize: 11
                text: (testimonialComposerPopup.capBase.length
                        ? "= " + root.groupDigits(testimonialComposerPopup.capBase) + " base units. " : "")
                    + "This is your limit, not an estimate. The network charges only what the "
                    + "publication uses, never more than this. If it needs more, nothing is sent "
                    + "and Field asks you to review again."
            }

            // Review card: exactly what Publish would send.
            Rectangle {
                objectName: "testimonialReviewCard"
                visible: testimonialComposerPopup.reviewed
                Layout.fillWidth: true
                implicitHeight: reviewColumn.implicitHeight + 20
                radius: 12
                color: fieldTheme.accentSoft
                border.width: 1
                border.color: fieldTheme.selection
                ColumnLayout {
                    id: reviewColumn
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 5
                    readonly property var r: testimonialComposerPopup.result
                    Text {
                        text: "Review · nothing is signed yet"
                        color: root.cyan
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    ComposerLabel { text: "Text" }
                    Text {
                        objectName: "testimonialReviewText"
                        Layout.fillWidth: true
                        text: reviewColumn.r && reviewColumn.r.effect ? reviewColumn.r.effect.text : ""
                        textFormat: Text.PlainText
                        wrapMode: Text.WrapAnywhere
                        color: root.primary
                        font.pixelSize: 13
                    }
                    Text {
                        objectName: "testimonialReviewUsername"
                        Layout.fillWidth: true
                        text: "Username · " + (reviewColumn.r && reviewColumn.r.effect && reviewColumn.r.effect.username
                            ? reviewColumn.r.effect.username : "none")
                        textFormat: Text.PlainText
                        wrapMode: Text.WrapAnywhere
                        color: root.primary
                        font.pixelSize: 12
                    }
                    Text {
                        objectName: "testimonialReviewPayer"
                        Layout.fillWidth: true
                        text: "Payer and author · " + (reviewColumn.r && reviewColumn.r.fee
                            ? root.publicAddress(reviewColumn.r.fee.payer) : "")
                        textFormat: Text.PlainText
                        wrapMode: Text.WrapAnywhere
                        color: root.primary
                        font.pixelSize: 12
                    }
                    Text {
                        objectName: "testimonialReviewCap"
                        Layout.fillWidth: true
                        text: "Fee · estimate unavailable · your limit "
                            + (reviewColumn.r && reviewColumn.r.fee
                            ? root.formatBaseUnits(reviewColumn.r.fee.maxCharge)
                              + " (" + root.groupDigits(reviewColumn.r.fee.maxCharge) + " base units)" : "")
                            + " · charged only what it uses, up to this limit · tip none"
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        color: root.primary
                        font.pixelSize: 12
                    }
                    Text {
                        objectName: "testimonialReviewSource"
                        Layout.fillWidth: true
                        text: "Program · Testimonial v1 · pinned bytecode matches (immutable)"
                            + " · submission identifier " + testimonialComposerPopup.submissionIdShort
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        color: root.secondary
                        font.pixelSize: 11
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "Network · LEZ testnet zone "
                            + (reviewColumn.r ? String(reviewColumn.r.zoneId).substring(0, 10) + "…" : "")
                            + (reviewColumn.r && reviewColumn.r.effect
                                ? " · valid until " + new Date(Number(reviewColumn.r.effect.expiresMs)).toLocaleTimeString()
                                : "")
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        color: root.secondary
                        font.pixelSize: 11
                    }
                    Text {
                        Layout.fillWidth: true
                        text: "Publish signs and sends this once. Testimonial accepts one per account."
                        wrapMode: Text.WordWrap
                        color: root.secondary
                        font.pixelSize: 11
                    }
                }
            }

            // Status: why an action is unavailable, or what happened.
            Text {
                objectName: "testimonialStatusText"
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                font.pixelSize: 12
                readonly property var r: testimonialComposerPopup.result
                readonly property var p: testimonialComposerPopup.publication
                color: r && (r.status === "indeterminate") ? fieldTheme.warning
                    : r && r.ok === false ? fieldTheme.error
                    : r && (r.status === "submitted") ? root.cyan : root.secondary
                text: {
                    if (testimonialComposerPopup.busy)
                        return r && r.status === "publishing"
                            ? "Publishing… keep Field open." : "Reviewing…"
                    if (r && r.status === "submitted") {
                        var line = "Submitted, not yet confirmed. Transaction " + r.txHash + "."
                        if (p && p.requestId === String(r.requestId)) {
                            if (p.status === "checking") return line + " Checking receipt…"
                            if (p.status === "included" && p.effect) {
                                // Official LEZ Core reports only that this hash is in a block;
                                // it shows neither the transaction nor whether it applied.
                                if (p.effect.status === "text_in_state")
                                    return "The sequencer reports transaction " + r.txHash + " in a block, and "
                                        + "the payer's Testimonial state holds your text"
                                        + (p.effect.containsUsername ? " and username" : "") + ". "
                                        + "This does not show the transaction's contents or that it applied: "
                                        + "confirm it with the read-only verification before calling it published. "
                                        + testimonialComposerPopup.chargedFeeLine
                                if (p.effect.status === "state_without_text")
                                    return "Included (sequencer report). The payer's Testimonial state changed, "
                                        + "but your text was not found in it. Transaction " + r.txHash + "."
                                return "Included (sequencer report). The Testimonial effect is not visible yet ("
                                    + p.effect.status + "). Transaction " + r.txHash + "."
                            }
                            if (p.status === "included")
                                return "Included (sequencer report). " + (p.code ? codeText(p.code) : "")
                            if (p.status === "check_unavailable")
                                return line + " The receipt could not be checked right now."
                            return line + " Not included yet."
                        }
                        return line
                    }
                    if (r && r.status === "indeterminate")
                        return "Outcome unknown. This testimonial may or may not have been sent. "
                            + "Field will not send it again"
                            + (r.unverifiedTxHash ? " (possible transaction " + r.unverifiedTxHash + ")" : "")
                            + "."
                    if (r && r.status === "not_sent" && r.reason === "fee_screen_refused")
                        return "Not sent: the network needs more than you approved, or the payer cannot "
                            + "fund it, so nothing was admitted or charged. Raise your fee limit or fund "
                            + "the payer, then review again and approve the new limit."
                    if (r && r.status === "not_sent" && r.reason === "would_revert")
                        return "Not sent: the wallet's simulation showed it would revert, so it was not "
                            + "signed or sent. Nothing was published."
                    if (r && r.status === "not_sent")
                        return "Not sent: LEZ refused it before signing (" + (r.reason || "lez_error")
                            + "). Nothing was published. You can review again."
                    if (r && r.ok === false)
                        return testimonialComposerPopup.codeText(r.code)
                    if (testimonialComposerPopup.reviewed)
                        return "Review matches what you entered. Press Publish to sign and send it once."
                    return testimonialComposerPopup.publishBlocker
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 10
                ComposerButton {
                    objectName: "testimonialReviewButton"
                    Layout.fillWidth: true
                    text: testimonialComposerPopup.reviewed ? "Reviewed" : "Review publication"
                    enabled: !testimonialComposerPopup.busy &&
                        testimonialComposerPopup.reviewBlocker.length === 0 &&
                        !testimonialComposerPopup.reviewed
                    onClicked: testimonialComposerPopup.review()
                }
                ComposerButton {
                    objectName: "testimonialPublishButton"
                    Layout.fillWidth: true
                    primaryAction: true
                    text: "Publish testimonial"
                    enabled: testimonialComposerPopup.reviewed && !testimonialComposerPopup.busy
                    onClicked: testimonialComposerPopup.publish()
                }
            }

            RowLayout {
                Layout.fillWidth: true
                ComposerButton {
                    objectName: "testimonialCheckReceiptButton"
                    visible: !!testimonialComposerPopup.result &&
                        testimonialComposerPopup.result.status === "submitted"
                    text: testimonialComposerPopup.checkBusy ? "Checking…" : "Check receipt"
                    enabled: !testimonialComposerPopup.checkBusy
                    onClicked: root.backend.checkTestimonialPublication(
                        String(testimonialComposerPopup.result.requestId))
                }
                Item { Layout.fillWidth: true }
                ComposerButton {
                    objectName: "testimonialCloseButton"
                    text: "Close"
                    enabled: !testimonialComposerPopup.busy
                    onClicked: testimonialComposerPopup.close()
                }
            }
        }
        }
    }

    property string openedProviderApprovalKey: ""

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
            activeApproval.publicProgramAccountCount,
            activeApproval.publicProgramInstructionBytes,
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
            appTestimonialCap.text = ""
            clearProgramVerification()
            autoVerifiedApprovalKey = ""

            if (backend && backend.clearProviderReview)
                backend.clearProviderReview()
            if (backend && backend.clearTestimonialReview && testimonialProgramRequest)
                backend.clearTestimonialReview()
        } else {
            Qt.callLater(autoVerifyTestimonialSource)
        }
    }

    Connections {
        target: root

        function onProviderApprovalKeyChanged() {
            appTestimonialCap.text = ""
            root.clearProgramVerification()
            // A changed request, account or zone never inherits a review.
            if (root.backend && root.backend.clearTestimonialReview && root.testimonialProgramRequest)
                root.backend.clearTestimonialReview()
        }

        function onStoragePathChanged() {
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

    component TestimonialAction: Button {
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

    component DashboardAction: TestimonialAction {
        id: action
        property string glyph: ""
        property string labelName: ""
        property bool inbox: false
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
                Text {
                    visible: !action.inbox
                    text: action.glyph
                    color: action.fg
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    anchors.verticalCenter: parent.verticalCenter
                }
                Item {
                    visible: action.inbox
                    width: 14
                    height: 14
                    anchors.verticalCenter: parent.verticalCenter
                    Rectangle {
                        width: 13; height: 9; radius: 2
                        anchors.centerIn: parent
                        color: "transparent"
                        border.color: action.fg
                    }
                    Rectangle {
                        width: 5; height: 1
                        x: 4.5; y: 7
                        color: action.fg
                    }
                }
                Text {
                    objectName: action.labelName
                    text: action.text
                    width: Math.max(0, Math.min(implicitWidth, action.availableWidth - 20))
                    color: action.fg
                    font.pixelSize: 14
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
    component DialogActionButton: Button {
        id: action

        property string visualRole: "secondary"

        hoverEnabled: true
        implicitHeight: 38
        leftPadding: 14
        rightPadding: 14
        Accessible.name: text

        background: Rectangle {
            radius: 10
            color: !action.enabled ? fieldTheme.muted
                : action.visualRole === "primary"
                    ? (action.down ? fieldTheme.accentPressed : action.hovered ? fieldTheme.accentHover : fieldTheme.accent)
                    : action.visualRole === "danger"
                        ? (action.down ? fieldTheme.pressed : action.hovered ? fieldTheme.hover : fieldTheme.errorSoft)
                        : (action.down ? fieldTheme.pressed : action.hovered ? fieldTheme.hover : fieldTheme.surfaceRaised)
            border.width: action.activeFocus ? 2 : 1
            border.color: !action.enabled ? fieldTheme.border
                : action.activeFocus ? fieldTheme.focus
                    : action.visualRole === "primary" ? fieldTheme.accent
                    : action.visualRole === "danger" ? fieldTheme.errorBorder
                    : action.hovered ? fieldTheme.borderInteractive : fieldTheme.borderStrong
        }

        HoverHandler {
            enabled: action.enabled
            cursorShape: Qt.PointingHandCursor
        }

        contentItem: Text {
            text: action.text
            textFormat: Text.PlainText
            color: !action.enabled ? fieldTheme.textMuted
                : action.visualRole === "primary" ? fieldTheme.textOnAccent
                : action.visualRole === "danger" ? fieldTheme.error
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
        walletState === "open" && backend && !operationPending
        && !backend.walletBusy && !backend.accountBusy

    // A restored wallet whose chain sync is not proven: balances may be stale
    // and the module refuses transaction preparation.
    readonly property bool syncIncomplete:
        walletState === "open" && !!backend && backend.syncIncomplete === true

    readonly property string liveAccountId:
        (backend && backend.accountId) ? backend.accountId : ""

    // Saved, unsubmitted wallet requests of the selected account.
    readonly property int savedWalletRequestCount: {
        if (!backend || !backend.sendPendingTransactionsJson)
            return 0
        try {
            var id = liveAccountId.toLowerCase()
            return JSON.parse(backend.sendPendingTransactionsJson).filter(function(r) {
                return String(r.accountId).toLowerCase() === id && r.status === "pending"
            }).length
        } catch (error) {
            return 0
        }
    }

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

    // The shared default LEZ wallet may also be used by other LEZ apps (the
    // official LEZ Wallet keeps its wallet there); named wallets are Field's.
    function walletKindLabel(wallet) {
        return wallet && wallet.shared === true ? "  ·  shared with other LEZ apps" : ""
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
            walletMenu.close()
            accountMenu.close()
            accountManager.close()
        }
    }

    onStoragePathChanged: {
        activityAllAccounts = false
        walletMenu.close()
        accountMenu.close()
        accountManager.close()
    }

    function refreshWallet() {
        if (backend)
            backend.refreshWallet()
    }

    function refreshApprovals() {
        if (backend && root.walletState === "open" && !root.privacyMode)
            backend.refreshConnections()

        if (backend && !backend.approvalBusy)
            backend.refreshApprovals()
    }

    function refreshExecutionAvailability() {
        if (backend && walletState === "open"
                && !backend.sendExecuteBusy
                && backend.refreshExecutionAvailability)
            backend.refreshExecutionAvailability()
    }

    function runOperation(label, action, detail) {
        if (operationPending)
            return

        root.forceActiveFocus()

        operationLabel = label
        walletBusyLabel = label
        walletBusyDetail = detail || ""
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
        }
    }

    Connections {
        target: root.backend
        ignoreUnknownSignals: true
        function onWalletBusyChanged() {
            if (root.backend && !root.backend.walletBusy && !root.operationPending) {
                root.walletBusyLabel = ""
                root.walletBusyDetail = ""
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
    readonly property var visibleActivityEntries: {
        if (activityAllAccounts || !liveAccountId)
            return activityEntries
        var id = liveAccountId.toLowerCase()
        return activityEntries.filter(function(e) {
            return String(e.accountId || "").toLowerCase() === id
                || String(e.destinationAccountId || "").toLowerCase() === id
        })
    }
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
    readonly property string privateSyncText: {
        var last = backend ? Number(backend.privateLastSyncedMs || 0) : 0
        switch (privateSyncState) {
        case "syncing":
            return "Syncing private state…" + (last > 0 ? " · last synced " + ageText(last) : "")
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
    function activityLabel(outcome) {
        switch (outcome) {
        case "pending": return "Prepared · not submitted"
        case "executing": return "Sending…"
        case "submitted": return "Submitted · waiting to appear on chain"
        // Inclusion comes from the sequencer's report, not from the wallet's
        // own verification of the chain, and says nothing about success.
        case "included": return "Reported included by sequencer · outcome not verified"
        case "failed": return "Not sent"
        // Activity lists only wallet requests, which become Rejected only by
        // an explicit cancellation in this wallet (cancelWalletPending).
        case "rejected": return "Canceled · never sent"
        case "indeterminate": return "Unknown outcome · do not resend"
        }
        return "Unknown state"
    }

    function activityColor(outcome) {
        if (outcome === "indeterminate")
            return fieldTheme.warning
        if (outcome === "rejected" || outcome === "failed")
            return fieldTheme.error
        if (outcome === "included")
            return root.cyan
        return root.primary
    }

    function activityDetail(entry) {
        var detail = "#" + entry.requestId + " · "
        if (entry.kind === "public_program_proposal")
            detail += "Testimonial publication"
        else if (entry.kind === "token_initialize_holding")
            detail += "Initialize token holding · definition "
                + entry.tokenDefinitionId.substring(0, 10) + "…"
        else if (entry.kind === "token_transfer")
            detail += "Send token · " + root.le16ToDecimal(entry.amountLe16Hex)
                + " raw units · definition "
                + entry.tokenDefinitionId.substring(0, 10) + "…"
                + " → " + root.shortAccount(root.publicAddress(entry.destinationAccountId))
        else
            detail += root.formatBaseUnits(root.le16ToDecimal(entry.amountLe16Hex))
                + " → " + root.shortAccount(root.publicAddress(entry.destinationAccountId))
        if (entry.txHash.length)
            detail += " · tx " + entry.txHash.substring(0, 10) + "…"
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
        lines.push("Tip · " + formatBaseUnits(review.tip)
            + (stripLeadingZeros(review.tip || "0") === "0" ? " (none)" : " (paid to the block producer)"))
        if (isPrivate) {
            var refund = subtractDecimal(review.maxCharge, review.feeAtHead)
            lines.push("Temporary reserve · " + formatBaseUnits(review.maxCharge)
                + " (not a maximum fee: LEZ prices the reserve again when it submits,"
                + " so the fee charged can differ from this review)")
            if (refund.length)
                lines.push("Potential refund · about " + formatBaseUnits(refund)
                    + ", returned privately to your account")
            lines.push("Total estimated debit · " + formatBaseUnits(addDecimal(amount, review.feeAtHead)))
            lines.push("Amount plus reserve · " + formatBaseUnits(addDecimal(amount, review.maxCharge))
                + " (what your private balance must cover)")
            lines.push("Maximum debit · not enforceable for private fees")
        } else {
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
            ? "A final simulation runs before sending, but it does not guarantee the fee"
              + " charged. Any difference from this review is reported after submission."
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
                      observation.receipt.chargedFee + " raw units"

            if (transfer.feePayerOwned === true)
                fee += " (wallet payer)"
            else if (transfer.feePayerOwned === false)
                fee += " (external payer)"

            return label + " · " + transfer.rawAmount + " raw units\n" +
                   "Execution: " + observation.receipt.outcome +
                   " · Credit delivery unverified\n" + fee
        }

        return "Transfer details unavailable"
    }

    function refreshActivity() {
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
    readonly property string releaseRouteOffText:
        "Off in this release: this route has not been verified live on signed LEZ Core 0.8.1."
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
            text = "Sending is turned off in this build of Field Wallet. Nothing can be submitted."; break
        case "testnet_submission_not_requested":
            text = "This testnet build sends only when the operator explicitly enables it for this run with the reviewed testnet zone."; break
        case "testnet_disposable_root_required":
        case "testnet_wallet_outside_disposable_root":
            text = "This testnet build sends only from a wallet inside the configured disposable test environment."; break
        case "testnet_wallet_not_open":
            text = "Open a wallet to send."; break
        case "testnet_session_unbound":
        case "testnet_isolation_unverified":
            text = "This testnet build sends only after the activation monitor has verified this session's isolation. Wait for its checkpoint, or start a new activation session."; break
        case "testnet_isolation_revoked":
        case "testnet_isolation_stale":
        case "testnet_isolation_monitor_lost":
            text = "Sending stopped: the activation monitor no longer confirms this session's isolation. Quit Basecamp and start a new activation session."; break
        case "testnet_zone_unverified":
        case "testnet_pin_unavailable":
            text = "This testnet build sends only from a wallet bound to the reviewed LEZ testnet zone."; break
        case "fee_route_unsupported":
            text = "This wallet cannot review fees for this kind of transaction, so it cannot be sent. Nothing was sent."; break
        case "execution_status_unavailable":
            text = "Field Wallet could not confirm that sending is allowed, so it stays off."; break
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

    readonly property bool testimonialProgramRequest:
        publicProgramApproval && activeApproval.publicProgramId ===
            "7977543bb29c3b2fe7c6b89b4968c88b82a4e741af72cc874af47cc09ec45779"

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
        sendDialog.adoptedFromApp = String(a.moduleName) +
            (a.moduleInstance ? " / " + String(a.moduleInstance) : "")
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
            // Public recipients as their address; the wallet's own private
            // recipients as their account ID.
            sendRecipient.text = /_to_public_|^public_native/.test(String(a.type))
                ? publicAddress(destination) : destination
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
        function onAccountIdChanged() { Qt.callLater(root.refreshActivity) }
        function onWalletStateChanged() { Qt.callLater(root.refreshActivity) }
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
        running: root.walletState === "open" && !!root.backend

        onTriggered: {
            root.refreshApprovals()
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
        visible: root.walletState === "open" || root.showKeycardDetails
        anchors.fill: parent
        source: Qt.resolvedUrl(
            "assets/branding/field-hero.png")
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        cache: true
        smooth: true
        mipmap: true
        opacity: 0.18
    }

    Rectangle {
        visible: root.walletState === "open" || root.showKeycardDetails
        anchors.fill: parent
        color: fieldTheme.scrim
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
                    ? fieldTheme.hover : "transparent"
            border.width: entry.enabled && entry.activeFocus ? 1 : 0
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
        spacing: 4
        Text {
            objectName: "dialogHeaderTitle"
            Layout.fillWidth: true
            text: header.title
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
            textFormat: Text.PlainText
            color: root.secondary
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }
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

    component DashboardRefreshButton: Button {
        id: refreshAction
        property string actionLabel: "Refresh"
        property bool refreshing: false
        property string busyLabel: "Operation in progress"
        text: "↻"
        Accessible.name: actionLabel
        Accessible.description: refreshing ? busyLabel : actionLabel
        hoverEnabled: true
        Layout.preferredWidth: 34
        Layout.preferredHeight: 34
        padding: 5
        ToolTip.visible: hovered
        ToolTip.delay: 500
        ToolTip.text: refreshing ? busyLabel : actionLabel
        background: Rectangle {
            radius: 10
            color: refreshAction.down ? fieldTheme.pressed
                : refreshAction.hovered ? fieldTheme.hover : fieldTheme.dialog
            border.width: 1
            border.color: refreshAction.activeFocus ? root.cyan : root.line
        }
        contentItem: Item {
            Canvas {
                id: refreshGlyph
                anchors.centerIn: parent
                width: 18
                height: 18
                visible: !refreshAction.refreshing
                onPaint: {
                    var ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    ctx.strokeStyle = refreshAction.enabled ? root.cyan : root.secondary
                    ctx.lineWidth = 1.5
                    ctx.lineCap = "round"
                    ctx.lineJoin = "round"
                    ctx.beginPath()
                    ctx.arc(9, 9, 6, -Math.PI / 4, 3 * Math.PI / 2, false)
                    ctx.stroke()
                    ctx.beginPath()
                    ctx.moveTo(6.5, 0.5)
                    ctx.lineTo(9, 3)
                    ctx.lineTo(6.5, 5.5)
                    ctx.stroke()
                }
                // Repaint when the button's enabled state changes. (A
                // Connections handler named onEnabledChanged would collide
                // with Connections' own "enabled" property on Qt 6.4.)
                property bool active: refreshAction.enabled
                onActiveChanged: requestPaint()
            }
            BusyIndicator {
                anchors.centerIn: parent
                width: 22
                height: 22
                padding: 0
                running: refreshAction.refreshing
                visible: running
            }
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
        anchors.bottomMargin: 12
        clip: true

        // Supply the viewport explicitly. The control observes the
        // Flickable's content size rather than deriving it from a child
        // whose height in turn depends on ScrollView.contentHeight.
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ScrollBar.vertical.policy: ScrollBar.AsNeeded

        Flickable {
            id: walletFlick
            contentWidth: width
            contentHeight: Math.max(height, openWalletContent.implicitHeight + 48)
            boundsBehavior: Flickable.StopAtBounds
            flickableDirection: Flickable.VerticalFlick

            ColumnLayout {
                id: openWalletContent
                objectName: "openWalletContent"

                x: 24
                y: 24
                width: Math.max(0, walletFlick.width - 48)
                height: Math.max(0, walletFlick.contentHeight - 48)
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
                Layout.preferredWidth: 210
                Layout.preferredHeight: 40
                hoverEnabled: true
                text: "Wallet · " + root.currentWalletLabel + connectedAppsPanel.pendingSuffix + "  ▾"
                Accessible.name: text + (connectedAppsPanel.pendingSuffix.length
                    ? " · Pending app connections" + connectedAppsPanel.pendingSuffix : "")
                enabled: !root.privacyMode && !root.walletHomeVisible
                onClicked: walletMenu.open()
                background: Rectangle {
                    radius: 20
                    color: walletSelector.hovered ? fieldTheme.hover : root.panel
                    border.width: 1
                    border.color: walletSelector.activeFocus ? root.cyan : root.line
                }
                contentItem: Text {
                    text: walletSelector.text
                    color: root.primary
                    font.pixelSize: 12
                    font.weight: Font.Medium
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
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
                        text: "Connected apps" + connectedAppsPanel.pendingSuffix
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
                Layout.preferredWidth: 72
                Layout.preferredHeight: 34
                radius: 17
                color: fieldTheme.surfaceTranslucent
                border.width: 1
                border.color: root.line

                Row {
                    anchors.centerIn: parent
                    spacing: 7

                    Text {
                        text: "●"
                        color: root.cyan
                        font.pixelSize: 9
                    }

                    Text {
                        text: "LEZ"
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
                                        root.runOperation("Selecting account…", function() {
                                            root.backend.selectAccount(selectedId)
                                        })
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

        Item {
            id: actionGrid
            Layout.fillWidth: true
            Layout.preferredHeight: 52

            RowLayout {
                id: primaryActions
                objectName: "primaryActions"
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                width: walletPanels.columns === 2
                    ? Math.max(0, (actionGrid.width - walletPanels.columnSpacing) / 2)
                    : actionGrid.width
                spacing: 12

                DashboardAction {
                    objectName: "sendButton"
                    labelName: "sendButtonLabel"
                    glyph: "↗"
                    text: root.submissionEnabled ? "Send" : "Preview transfer"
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
                    glyph: "↓"
                    text: "Receive"
                    enabled: root.liveAccountId.length > 0
                    onClicked: {
                        receiveDialog.accountId = root.liveAccountId
                        receiveDialog.addressKind = root.liveAccountKind
                        receiveDialog.accountKind = root.accountKindLabel()
                        receiveDialog.open()
                    }
                }

                DashboardAction {
                    objectName: "pendingProviderApprovalButton"
                    inbox: true
                    pending: enabled
                    visible: root.walletState === "open" && !root.privacyMode
                    // App requests first; otherwise this account's saved,
                    // unsubmitted wallet requests (never part of Send compose).
                    enabled: (!!root.activeApproval && !root.approvalVisible)
                        || root.savedWalletRequestCount > 0
                    // Teal with a dot only while a request waits; gray otherwise.
                    primaryAction: enabled
                    text: "Requests"
                    Accessible.name: !enabled ? "Requests: none pending"
                        : (!!root.activeApproval && !root.approvalVisible) ? "Requests: pending app request"
                        : "Requests: saved request"
                    onClicked: {
                        if (!!root.activeApproval && !root.approvalVisible) {
                            if (root.backend && root.backend.clearProviderReview)
                                root.backend.clearProviderReview()
                            root.openedProviderApprovalKey = root.providerApprovalKey
                            return
                        }
                        sendDialog.accountId = root.liveAccountId
                        sendDialog.accountKind = root.liveAccountKind
                        sendDialog.requestsMode = true
                        sendDialog.open()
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
                                tokenDialog.open()
                            }
                        }
                        Item { Layout.fillWidth: true }
                        DashboardRefreshButton {
                            objectName: "refreshTrackedAssetsButton"
                            actionLabel: "Refresh assets"
                            busyLabel: "Account operation in progress"
                            refreshing: !!root.backend && root.backend.accountBusy
                            enabled: root.accountControlsEnabled
                            onClicked: root.backend.refreshAssets()
                        }
                    }
                    Rectangle { width: parent.width; height: 1; color: root.line }

                    Text {
                        objectName: "privateSyncFreshness"
                        width: parent.width
                        visible: root.liveAccountKind === "private" && !root.privacyMode
                            && root.privateSyncText.length > 0
                        wrapMode: Text.WordWrap
                        textFormat: Text.PlainText
                        text: root.privateSyncText
                        color: root.privateBalanceCurrent || root.privateSyncState === "syncing"
                            ? root.secondary : fieldTheme.warning
                        font.pixelSize: 11
                    }

                    Repeater {
                        model: [
                            {
                                symbol: "LEZ",
                                name: root.tokenSymbol,
                                amount: root.formatTokenPlain(root.displayedBalanceRaw)
                            }
                        ]

                        RowLayout {
                            required property var modelData
                            width: parent.width
                            height: 48

                            Rectangle {
                                Layout.preferredWidth: 34
                                Layout.preferredHeight: 34
                                radius: 17
                                color: fieldTheme.accentSoft
                                border.width: 1
                                border.color: fieldTheme.accentBorder

                                Text {
                                    anchors.centerIn: parent
                                    text: modelData.symbol
                                    color: root.cyan
                                    font.pixelSize: 9
                                    font.weight: Font.Bold
                                }
                            }
                            Text {
                                text: modelData.name
                                color: root.primary
                                font.pixelSize: 13
                                font.weight: Font.Medium
                            }
                            Item { Layout.fillWidth: true }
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

                    ListView {
                        objectName: "trackedAssetsList"
                        width: parent.width
                        // At most five tracked tokens before it scrolls.
                        // Rows are 48 high with 4 spacing.
                        height: Math.min(count, 5) * 52
                        clip: true
                        spacing: 4
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {
                            policy: ScrollBar.AsNeeded
                        }

                        model: {
                            if (!root.backend ||
                                root.liveAccountKind !== "public")
                                return []

                            try {
                                var items = JSON.parse(
                                    root.backend.trackedAssetsJson || "[]")
                                return Array.isArray(items)
                                    ? items.filter(function(item) { return item.state !== "other_zone" })
                                    : []
                            } catch (error) {
                                return []
                            }
                        }

                        delegate: RowLayout {
                            required property var modelData
                            width: Math.max(0, ListView.view.width - 12)
                            height: 48

                            ColumnLayout {
                                Layout.fillWidth: true

                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.name
                                        || modelData.definitionId
                                    textFormat: Text.PlainText
                                    elide: Text.ElideMiddle
                                    color: root.primary
                                    font.pixelSize: 13
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: {
                                        if (modelData.state === "ready") {
                                            if (modelData.holdingStatus === "initialized")
                                                return modelData.balanceRaw + " raw units"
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
                                    elide: Text.ElideRight
                                    color: root.secondary
                                    font.pixelSize: 11
                                }
                            }

                            Button {
                                text: "Hide"
                                id: hideAssetAction
                                hoverEnabled: true

                                background: Rectangle {
                                    implicitWidth: 76
                                    implicitHeight: 32
                                    radius: 10
                                    color: hideAssetAction.down
                                        ? fieldTheme.pressed
                                        : hideAssetAction.hovered
                                            ? fieldTheme.hover
                                            : fieldTheme.dialog
                                    border.width: 1
                                    border.color: hideAssetAction.activeFocus
                                        ? root.cyan : root.line
                                }

                                contentItem: Text {
                                    text: hideAssetAction.text
                                    color: hideAssetAction.enabled
                                        ? root.secondary : root.secondary
                                    font.pixelSize: 13
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    opacity: hideAssetAction.enabled ? 1.0 : 0.5
                                }
                                enabled: root.accountControlsEnabled
                                onClicked: root.backend.removeTrackedAsset(
                                    modelData.accountId,
                                    modelData.zoneId,
                                    modelData.programId,
                                    modelData.definitionId)
                            }
                        }
                    }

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

                readonly property int unknownOutcomeCount: {
                    var n = 0
                    for (var i = 0; i < root.activityEntries.length; ++i)
                        if (root.activityEntries[i].outcome === "indeterminate")
                            ++n
                    return n
                }
                property bool scanDetailsOpen: false

                ColumnLayout {
                    id: activityColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 16
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true

                        Text {
                            text: "Activity"
                            color: root.primary
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            objectName: "activityScopeToggle"
                            visible: root.walletState === "open" && !!root.liveAccountId
                            text: root.activityAllAccounts ? "Show this account" : "Show all accounts"
                            color: root.cyan
                            font.pixelSize: 11
                            Accessible.role: Accessible.Button
                            Accessible.name: root.activityAllAccounts
                                ? "Showing all accounts. Show this account only"
                                : "Showing this account. Show all accounts"
                            MouseArea {
                                objectName: "activityScopeToggleMouse"
                                anchors.fill: parent
                                anchors.margins: -6
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.activityAllAccounts = !root.activityAllAccounts
                            }
                        }
                        DashboardRefreshButton {
                            objectName: "activityRefreshButton"
                            actionLabel: "Refresh activity"
                            busyLabel: "Network activity operation in progress"
                            refreshing: root.remoteActivityBusy
                            enabled: root.walletState === "open" && !!root.backend
                            onClicked: root.refreshActivity()
                        }
                    }
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: root.line }

                    // Warnings stay at the top, never inside details.
                    Rectangle {
                        objectName: "activityUnknownOutcomeBanner"
                        Layout.fillWidth: true
                        visible: activityPanel.unknownOutcomeCount > 0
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
                            text: (activityPanel.unknownOutcomeCount === 1
                                    ? "1 request has an unknown outcome"
                                    : activityPanel.unknownOutcomeCount + " requests have an unknown outcome")
                                + " in this wallet. It may have been sent: do not send it again."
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

                    Text {
                        objectName: "recentWalletRequestsTitle"
                        text: "Recent wallet requests"
                        color: root.primary
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }

                    Text {
                        objectName: "activityEmpty"
                        visible: root.visibleActivityEntries.length === 0
                            && !(root.backend && root.backend.walletTransactionsError)
                        text: root.activityEntries.length === 0 || root.activityAllAccounts
                            ? "No wallet transactions yet."
                            : "No requests for this account. Use Show all accounts to see the whole wallet."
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
                        // Bounded: about four requests, then it scrolls.
                        // A floor while rows exist lets the view create them
                        // before contentHeight is known.
                        Layout.preferredHeight: count > 0 ? Math.min(232, Math.max(64, contentHeight)) : 0
                        model: root.visibleActivityEntries
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {
                            policy: ScrollBar.AsNeeded
                        }

                        delegate: RowLayout {
                            required property var modelData
                            width: Math.max(0, activityList.width - 12)
                            spacing: 8

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                Layout.preferredWidth: 0
                                spacing: 2

                                Text {
                                    objectName: "activityStatus"
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                    textFormat: Text.PlainText
                                    text: root.activityLabel(modelData.outcome)
                                        + (modelData.outcome === "pending" && modelData.feeReviewed
                                            ? " · fee reviewed" : "")
                                        + (modelData.feeDiscrepancy
                                            ? " · fee differs from review" : "")
                                    color: root.activityColor(modelData.outcome)
                                    font.pixelSize: 12
                                    font.weight: Font.Medium
                                }
                                Text {
                                    objectName: "activityDetail"
                                    Layout.fillWidth: true
                                    wrapMode: Text.Wrap
                                    textFormat: Text.PlainText
                                    text: root.activityDetail(modelData)
                                    color: root.secondary
                                    font.pixelSize: 10
                                }
                                // Reported hash: copy it, or the official
                                // explorer link (verified official zone only).
                                // Inclusion is not proof of applied execution.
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

                            Text {
                                objectName: "activityCheckStatus"
                                visible: modelData.pollable
                                text: root.backend && root.backend.walletPollBusy
                                    ? "Checking…" : "Check status"
                                color: checkStatusMouse.enabled ? root.cyan : root.secondary
                                font.pixelSize: 11

                                MouseArea {
                                    id: checkStatusMouse
                                    objectName: "activityCheckStatusMouse"
                                    anchors.fill: parent
                                    anchors.margins: -6
                                    enabled: !!root.backend && !root.backend.walletPollBusy
                                        && root.walletState === "open"
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: root.backend.pollWalletTransaction(
                                        Number(modelData.requestId))
                                }
                            }
                        }
                    }

                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: root.line }

                    // Network scan: separate from this wallet's own requests.
                    RowLayout {
                        Layout.fillWidth: true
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
                        visible: text.length > 0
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
                        visible: activityPanel.scanDetailsOpen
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
                                    root.remoteActivity.discoverySdkAvailable &&
                                    !root.remoteActivityBusy &&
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
                                    !root.remoteActivityBusy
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
        visible:
            root.recoveryPhrase.length === 0
            && (root.walletHomeVisible
                || root.walletState !== "open")
            && root.walletState !== "recovery_pending"
            && !root.showKeycardDetails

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
                                    ? "Open existing wallet files"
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
                        text: "Shared LEZ wallet"
                        color: root.primary
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    Text {
                        visible: root.sharedWallets.length > 0
                        Layout.fillWidth: true
                        text: "The standard LEZ wallet of this profile. Other LEZ apps, such as the "
                            + "official LEZ Wallet, can open it too."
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
                        text: "Shared LEZ wallet"
                        Accessible.name: text
                        Accessible.description: "Recommended. One wallet per profile, shared across compatible Logos applications."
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
                        Accessible.description: "Keep multiple named wallets in separate folders. Other apps need their file locations."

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
                        text: "Create the shared LEZ wallet"
                        color: root.primary
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }

                    Text {
                        Layout.fillWidth: true
                        text: "Other LEZ apps in this profile, such as the official LEZ Wallet, "
                            + "can open this wallet with the same password. Choose a strong one."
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
                                "Creating the shared LEZ wallet…",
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
                        text: "Open wallet files"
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
                            + "that already exist, choose Open wallet files instead."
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
                            // Copy, then clear the secret fields before the
                            // overlay draws: the overlay is translucent and a
                            // restore can run for a long time.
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
                                "Restoring " + walletName + " from its recovery phrase.")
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

                    Connections {
                        target: root.backend

                        function onWalletFolderSelectionChanged() {
                            if (root.backend
                                    && root.backend.walletFolderSelection.length > 0) {
                                root.walletFolderUrl =
                                    root.backend.walletFolderSelection
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true

                        text:
                            "Open a wallet that already exists on disk, such as one made by "
                            + "the official LEZ Wallet. Choose the folder containing config.json "
                            + "and storage.json; Field checks only this folder, not subfolders. "
                            + "The wallet is opened where it is, not copied, and no recovery "
                            + "phrase is needed."

                        color: fieldTheme.textSecondary
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }

                    OnboardingButton {
                        visualRole: "secondary"
                        Layout.fillWidth: true
                        Layout.preferredHeight: root.onboardingControlHeight
                        text: "Choose wallet folder…"
                        onClicked: {
                            if (root.backend)
                                root.backend.chooseWalletFolder()
                        }
                    }

                    Rectangle {
                        visible: root.walletFolderUrl.length > 0
                        Layout.fillWidth: true
                        Layout.preferredHeight: 82

                        radius: 12
                        color: fieldTheme.inset
                        border.width: 1
                        border.color: root.line

                        Column {
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 5

                            Text {
                                width: parent.width
                                text: root.walletFolderDisplay()
                                color: fieldTheme.textSecondary
                                font.pixelSize: 12
                                elide: Text.ElideMiddle
                            }

                            Row {
                                spacing: 7

                                Text {
                                    text:
                                        root.backend
                                        && root.backend.walletFolderHasConfig
                                            ? "✓"
                                            : "✕"

                                    color:
                                        root.backend
                                        && root.backend.walletFolderHasConfig
                                            ? fieldTheme.success
                                            : fieldTheme.error

                                    font.pixelSize: 14
                                    font.weight: Font.Bold
                                }

                                Text {
                                    text: "config.json"
                                    color: root.primary
                                    font.pixelSize: 13
                                    font.family: "Monospace"
                                }
                            }

                            Row {
                                spacing: 7

                                Text {
                                    text:
                                        root.backend
                                        && root.backend.walletFolderHasStorage
                                            ? "✓"
                                            : "✕"

                                    color:
                                        root.backend
                                        && root.backend.walletFolderHasStorage
                                            ? fieldTheme.success
                                            : fieldTheme.error

                                    font.pixelSize: 14
                                    font.weight: Font.Bold
                                }

                                Text {
                                    text: "storage.json"
                                    color: root.primary
                                    font.pixelSize: 13
                                    font.family: "Monospace"
                                }
                            }
                        }
                    }

                    OnboardingButton {
                        visualRole: "primary"
                        Layout.fillWidth: true
                        Layout.preferredHeight: root.onboardingControlHeight
                        readonly property bool canOpen:
                            root.walletFolderUrl.length > 0
                            && root.backend
                            && root.backend.walletFolderHasConfig
                            && root.backend.walletFolderHasStorage
                        text: "Open wallet"
                        enabled: canOpen
                        onClicked: {
                            if (!root.backend)
                                return

                            root.promptWalletUnlock(
                                root.walletFileUrl("config.json"),
                                root.walletFileUrl("storage.json"),
                                "selected wallet")
                        }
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
                        + root.formatBaseUnits(root.le16ToDecimal(
                            cancelPendingDialog.request.amountLe16Hex))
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

            Button {
                Layout.fillWidth: true
                text: "Keep pending request"
                palette.buttonText: fieldTheme.text

                background: Rectangle {
                    color: fieldTheme.muted
                    radius: 8
                    border.color: root.line
                }


                onClicked: cancelPendingDialog.close()
            }

            Button {
                Layout.fillWidth: true
                text: "Confirm cancellation"
                palette.buttonText: fieldTheme.text

                background: Rectangle {
                    color: fieldTheme.errorSoft
                    radius: 8
                    border.color: root.line
                }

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
                    if (closeSend)
                        sendDialog.close()
                }
            }
        }
    }

    Popup {
        id: tokenDialog
        objectName: "tokenDiscoveryDialog"
        modal: true
        focus: true
        anchors.centerIn: parent
        width: Math.min(520, root.width - 40)
        height: Math.min(
            tokenHeader.implicitHeight + tokenForm.implicitHeight
                + tokenFooter.implicitHeight + 32 + topPadding + bottomPadding,
            Math.max(0, root.height - 40))
        padding: 24
        closePolicy: root.backend && root.backend.sendExecuteBusy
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

        property bool preflightExpanded: false

        readonly property bool canCheckTokenTransfer:
            contextValid
            && result !== null
            && result.state === "ready"
            && result.programVerified === true
            && result.holdingStatus === "initialized"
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
                preflightExpanded = false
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
            preflightExpanded = false
            tokenScroll.contentY = 0
            tokenTransferRecipient.text = ""
            tokenTransferAmount.text = ""
            tokenTransferTip.text = ""
            tokenDefinitionInput.text = ""
            tokenDefinitionInput.forceActiveFocus()
        }

        onClosed: {
            if (root.backend)
                root.backend.clearTokenDiscovery()
            tokenDefinitionInput.text = ""
        }

        contentItem: Item {
          // A layout directly as a Popup's contentItem crashes Qt 6.4 on
          // resize; the wrapper item keeps it a plain child.
          implicitWidth: sendDialogColumn.implicitWidth
          implicitHeight: sendDialogColumn.implicitHeight
        ColumnLayout {
          id: sendDialogColumn
          anchors.fill: parent
          spacing: 16

          DialogHeader {
              Layout.fillWidth: true
            id: tokenHeader
            objectName: "tokenHeader"
            title: "Add token"
            subtitle: "Inspect a token by its definition address, then track or use it."
          }

          Flickable {
            id: tokenScroll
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
                spacing: 14

                Text {
                    Layout.fillWidth: true
                    text: "Token definition address"
                    color: root.secondary
                    font.pixelSize: 13
                }

                TextField {
                    id: tokenDefinitionInput
                    objectName: "tokenDefinitionInput"
                    Layout.fillWidth: true
                    placeholderText: "Base58 address"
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
                        if (tokenDialog.opened && root.backend)
                            root.backend.clearTokenDiscovery()
                    }
                }

                Button {
                    id: discoverTokenAction
                    objectName: "discoverTokenButton"

                    background: Rectangle {
                        radius: 10
                        color: discoverTokenAction.enabled
                            ? fieldTheme.accent : fieldTheme.muted
                        border.color: discoverTokenAction.enabled
                            ? fieldTheme.accentBorder : root.line
                    }

                    contentItem: Text {
                        text: discoverTokenAction.text
                        color: discoverTokenAction.enabled
                            ? fieldTheme.textOnAccent : fieldTheme.textMuted
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }

                    text: tokenDialog.result
                        && tokenDialog.result.state === "checking"
                        ? "Checking..." : "Inspect"

                    enabled: tokenDialog.contextValid
                        && tokenDefinitionInput.text.trim().length > 0
                        && !tokenDialog.executionAttempt
                        && (!tokenDialog.result
                            || !tokenDialog.result.initializationState)
                        && (!tokenDialog.result
                            || tokenDialog.result.state !== "checking")

                    onClicked: root.backend.discoverToken(
                        tokenDialog.accountId,
                        tokenDefinitionInput.text.trim())
                }

                Text {
                    objectName: "tokenHoldingSourceText"
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: tokenDialog.result && tokenDialog.result.state === "ready"
                        ? (tokenDialog.result.holdingSource === "private_state_synced"
                            ? "Private holding, read from this wallet's private state after a verified sync. Not visible to apps."
                            : tokenDialog.result.holdingSource === "public_state"
                            ? "Public holding, read from the public state." : "")
                        : tokenDialog.result && tokenDialog.result.code === "private_sync_stale"
                        ? "This wallet's private state is not synchronized. Sync, then inspect again."
                        : ""
                    color: root.secondary
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }

                Text {
                    objectName: "tokenDetailsTitle"
                    Layout.fillWidth: true
                    visible: tokenDialog.result !== null
                    text: "Token details"
                    color: root.secondary
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }

                ColumnLayout {
                    objectName: "tokenDetailsCard"
                    Layout.fillWidth: true
                    visible: tokenDialog.result !== null
                        && tokenDialog.result.state === "ready"
                    spacing: 8

                    Text {
                        objectName: "discoveredTokenName"
                        Layout.fillWidth: true
                        text: tokenDialog.result
                            ? String(tokenDialog.result.name || "").replace(
                                /[\u0000-\u001f\u007f-\u009f\u061c\u200e\u200f\u2028-\u202e\u2066-\u2069]/g,
                                "\ufffd") : ""
                        maximumLineCount: 3
                        elide: Text.ElideRight
                        textFormat: Text.PlainText
                        wrapMode: Text.WrapAnywhere
                        color: root.primary
                        font.pixelSize: 20
                    }

                    Text {
                        Layout.fillWidth: true
                        text: "Total supply (raw units): "
                            + (tokenDialog.result
                               ? tokenDialog.result.totalSupplyRaw || "" : "")
                        textFormat: Text.PlainText
                        wrapMode: Text.WrapAnywhere
                        color: root.secondary
                    }

                    Text {
                        objectName: "tokenHoldingStatus"
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        color: root.primary

                        text: {
                            var r = tokenDialog.result
                            if (!r)
                                return ""
                            switch (r.holdingStatus) {
                            case "initialized":
                                return "Balance (raw units): " + r.balanceRaw
                            case "not_initialized":
                                return "Token holding not initialized"
                            case "conflicting_token":
                                return "Account already holds another token"
                            default:
                                return "Unable to verify token holding"
                            }
                        }
                    }

                    Text {
                        text: !tokenDialog.result
                            || tokenDialog.result.mintable === null
                            ? "Mint authority not verified"
                            : tokenDialog.result.mintable
                                ? "Mint authority present"
                                : "No mint authority"
                        color: root.secondary
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: tokenDialog.result !== null
                        && tokenDialog.result.state === "unable_to_verify"
                    textFormat: Text.PlainText
                    text: tokenDialog.result
                        ? "Unable to verify token: "
                            + (tokenDialog.result.code || "unknown")
                        : ""
                    wrapMode: Text.WordWrap
                    color: root.secondary
                }

                Text {
                    Layout.fillWidth: true
                    objectName: "tokenProgramTrustStatus"
                    visible: tokenDialog.result !== null
                        && tokenDialog.result.state === "ready"
                    text: tokenDialog.result
                        && tokenDialog.result.programVerified === true
                        ? "Program matches trusted deployment registry"
                        : "Unverified program · Inspection only"
                    textFormat: Text.PlainText
                    wrapMode: Text.WordWrap
                    color: root.secondary
                    font.pixelSize: 12
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 1
                    visible: tokenActionsTitle.visible
                    color: root.line
                }

                Text {
                    id: tokenActionsTitle
                    objectName: "tokenActionsTitle"
                    Layout.fillWidth: true
                    visible: tokenDialog.result !== null
                        && tokenDialog.result.state === "ready"
                    text: "Actions"
                    color: root.secondary
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }

                Button {
                    id: tokenPreflightToggle
                    objectName: "tokenPreflightToggle"
                    Layout.fillWidth: true
                    visible: tokenDialog.canCheckTokenTransfer
                    enabled: !root.backend.sendExecuteBusy
                        && !tokenDialog.transferExecutionAttempt

                    text: tokenDialog.preflightExpanded
                        ? "Hide transfer check" : "Check token transfer"

                    onClicked: {
                        tokenDialog.preflightExpanded =
                            !tokenDialog.preflightExpanded

                        root.backend.clearTokenTransferPreflight()
                    }

                    background: Rectangle {
                        radius: 10
                        color: fieldTheme.inset
                        border.color: root.line
                    }

                    contentItem: Text {
                        text: tokenPreflightToggle.text
                        color: root.primary
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    visible: tokenDialog.canCheckTokenTransfer
                        && tokenDialog.preflightExpanded
                    spacing: 8

                    Text {
                        Layout.fillWidth: true
                        text: "Token transfer · enter raw units"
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

                    TextField {
                        id: tokenTransferRecipient
                        objectName: "tokenTransferRecipient"
                        Layout.fillWidth: true
                        placeholderText: "Recipient account address"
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
                            if (tokenDialog.opened && root.backend)
                                root.backend.clearTokenTransferPreflight()
                        }
                    }

                    TextField {
                        id: tokenTransferAmount
                        objectName: "tokenTransferAmount"
                        Layout.fillWidth: true
                        placeholderText: "Amount (raw integer units)"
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

                    Button {
                        id: tokenPreflightAction
                        objectName: "tokenPreflightButton"
                        Layout.fillWidth: true

                        text: tokenDialog.transferPreflight
                            && tokenDialog.transferPreflight.state === "checking"
                            ? "Checking..." : "Check transfer"

                        enabled: tokenDialog.canCheckTokenTransfer
                            && tokenDialog.preflightExpanded
                            && !tokenTransferRecipient.readOnly
                            && !tokenTransferAmount.readOnly
                            && tokenTransferRecipient.text.trim().length > 0
                            && /^[0-9]{1,39}$/.test(tokenTransferAmount.text)
                            && (!tokenDialog.transferPreflight
                                || tokenDialog.transferPreflight.state !== "checking")

                        onClicked: root.backend.preflightTokenTransfer(
                            tokenTransferRecipient.text.trim(),
                            tokenTransferAmount.text)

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
                        Layout.fillWidth: true
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        color: root.secondary

                        text: {
                            var r = tokenDialog.transferPreflight

                            if (!r)
                                return "Token precision metadata is unavailable. Enter exact raw units; the network fee is paid separately in native "
                                    + root.tokenSymbol + "."

                            switch (r.state) {
                            case "checking":
                                return "Checking account and token state..."
                            case "verified":
                                return "Holdings and token definition verified. Prepare a request to review the native network fee."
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

                    DialogActionButton {
                        objectName: "prepareTokenTransferButton"
                        Layout.fillWidth: true
                        visible: tokenDialog.transferPreflight !== null
                            && tokenDialog.transferPreflight.state === "verified"
                        enabled: visible && tokenDialog.contextValid
                            && root.tokenTransferReleased
                            && !root.backend.sendBusy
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
                        visible: !root.tokenTransferReleased && tokenDialog.transferPreflight !== null
                            && tokenDialog.transferPreflight.state === "verified"
                        text: "Token transfer is o" + root.releaseRouteOffText.substring(1)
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
                            + root.le16ToDecimal(tokenDialog.transferPreflight.amountLe16Hex)
                            + " raw token units"
                            + "\nToken definition · "
                            + root.publicAddress(tokenDialog.transferPreflight.definitionId)
                            + "\nToken program · "
                            + root.publicAddress(tokenDialog.transferPreflight.programId)
                            + "\nRecipient · "
                            + root.publicAddress(tokenDialog.transferPreflight.destinationAccountId)
                            + "\nNetwork · " + root.sendNetworkLabel
                            + "\nNative fee payer · " + tokenDialog.transferFeeReview.payer
                            + "\n" + root.feeBreakdownText(
                                tokenDialog.transferFeeReview, "0", root.liveBalanceRaw)
                        color: root.primary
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
                                    text: root.le16ToDecimal(modelData.amountLe16Hex)
                                        + " raw units → "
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
                                        tokenTransferAmount.text =
                                            root.le16ToDecimal(modelData.amountLe16Hex)
                                        root.backend.preflightTokenTransfer(
                                            tokenTransferRecipient.text,
                                            tokenTransferAmount.text)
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

                Button {
                    id: initializeTokenAction
                    objectName: "initializeTokenButton"
                    Layout.fillWidth: true

                    visible: tokenDialog.result !== null
                        && tokenDialog.result.state === "ready"
                        && tokenDialog.result.holdingStatus === "not_initialized"

                    enabled: tokenDialog.contextValid
                        && visible
                        && root.tokenInitializationReleased
                        && tokenDialog.result.programVerified === true
                        && tokenDialog.result.previewSupported === true
                        && !tokenDialog.result.initializationState

                    text: tokenDialog.matchingPendingInitialization
                        ? "Resume initialization" : "Initialize holding"

                    onClicked: {
                        var pending = tokenDialog.matchingPendingInitialization

                        if (pending)
                            root.backend.resumePendingTokenInitialization(
                                Number(pending.requestId))
                        else
                            root.backend.prepareTokenInitialization()
                    }

                    background: Rectangle {
                        radius: 10
                        color: initializeTokenAction.enabled
                            ? fieldTheme.accent : fieldTheme.muted
                        border.color: initializeTokenAction.enabled
                            ? fieldTheme.accentBorder : root.line
                    }

                    contentItem: Text {
                        text: initializeTokenAction.text
                        color: initializeTokenAction.enabled
                            ? fieldTheme.textOnAccent : fieldTheme.textMuted
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: initializeTokenAction.visible
                        && !initializeTokenAction.enabled
                        && !tokenDialog.result.initializationState
                    text: tokenDialog.result
                        && tokenDialog.result.programVerified === true
                        ? "Holding initialization awaits fee-preview support."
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
                            + "\n" + root.feeBreakdownText(parent.fee, "0", root.liveBalanceRaw)
                        color: root.primary
                        textFormat: Text.PlainText
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }

                    Text {
                        objectName: "tokenInitializationPreviewNotice"
                        visible: tokenDialog.result !== null
                            && (tokenDialog.result.executionSupported !== true
                                || !root.tokenInitializationReleased)
                        text: !root.tokenInitializationReleased
                            ? "Token holding initialization is o" + root.releaseRouteOffText.substring(1)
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

          // Footer: Close left, Track in Assets right; always visible.
          RowLayout {
            id: tokenFooter
            objectName: "tokenFooter"
            Layout.fillWidth: true
            spacing: 10

            DialogActionButton {
                id: closeTokenAction
                objectName: "closeTokenButton"
                Layout.preferredWidth: 100
                enabled: !root.backend.sendExecuteBusy
                text: "Close"
                onClicked: tokenDialog.close()
            }

            Item { Layout.fillWidth: true }

            DialogActionButton {
                id: trackAssetAction
                objectName: "trackDiscoveredTokenButton"
                visualRole: "primary"
                text: "Track in Assets"
                visible: tokenDialog.result !== null
                    && tokenDialog.result.state === "ready"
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

        modal: true
        focus: true
        anchors.centerIn: parent
        width: Math.min(520, root.width - 40)
        height: Math.min(sendHeader.implicitHeight + sendContent.implicitHeight
                             + sendFooter.implicitHeight + 32 + topPadding + bottomPadding,
                         Math.max(100, root.height - 40))
        padding: 24
        // Never dismissed while a confirmation is waiting for its outcome.
        closePolicy: executePending ? Popup.NoAutoClose : Popup.CloseOnEscape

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
            if (!foreignKeysMode || !root.backend || !root.backend.sendRecipientKeysError)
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
        property bool requestsMode: false             // Requests: saved wallet requests only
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
                return outcome && outcome.attempt === executeAttempt ? outcome : null
            } catch (error) {
                return null
            }
        }

        readonly property bool executePending:
            executeAttempt.length > 0 && executeOutcome === null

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
            if (expectedTransferKind === "public_native_transfer" && !maximumFeeValue.length)
                return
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
            && preparedTransaction !== null && !preparing
            && (!preparedTransaction.destinationInitialKey || root.externalFirstCreditAvailable)
            && tipBaseUnits.length > 0 && !reviewBlocked
            && (!publicUnsignedRoute || maximumFeeValue.length > 0)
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
                root.backend.reviewWalletSendWithMaximum(id, maximumFeeValue)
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
                if (publicUnsignedRoute
                        && (review.limitChosenBy !== "user" || review.estimateUnavailable !== true
                            || review.maxCharge !== maximumFeeValue))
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

        // The tip the user chose, in base units ("0" when empty, "" when
        // invalid). Part of the reviewed fee: a different tip needs a new
        // review before confirmation.
        readonly property string tipBaseUnits: "0"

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
                + "\nFee payer · " + root.shortAccount(feeReview.payer)
                    + (privateFeeReview ? " (private reserve)" : "")
                + "\n" + root.feeBreakdownText(
                    feeReview, root.le16ToDecimal(preparedTransaction.amountLe16Hex),
                    root.liveBalanceRaw)
        }

        // Explicit confirmation is offered only for a wallet-owned,
        // software-signed public transfer with a valid review of this exact
        // request, while the core reports both execution gates open.
        readonly property bool canConfirm:
            !!root.backend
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
            ? (recipientKeys ? recipientKeys.npk : "")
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
            if (recipientAccountId.length === 64 && accountKind === "public"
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
                return (root.deshieldingSubmissionEnabled
                    ? "Move funds to your own public account. "
                    : "Move funds to your own public account. Submission is not enabled yet. ")
                    + "The recipient address and the amount become public. "
                    + "The fee is paid privately from this account."
            if (accountKind === "private")
                return "A private account can send only to another account in this wallet."
            if (ownedPrivateRecipient)
                return root.shieldingSubmissionEnabled
                    ? "Shield funds into your own private account. Review the fee before confirming."
                    : "Shield funds into your own private account. Fee preview only; shielding submission is not enabled yet."
            var r = recipientReadiness
            if (!r)
                return ""
            if (r.state === "checking")
                return "Checking the recipient…"
            if (r.state === "ready")
                return "This recipient exists on chain: an ordinary address-based transfer. "
                    + "The fee review and final check still decide whether it can be sent."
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
        onReviewingChanged: {
            if (reviewing && visible)
                resetSendScroll()
        }

        onClosed: {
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
            adoptedFromRequest = ""
            adoptedFromApp = ""
            foreignKeysMode = false
            sendRecipientKeys.text = ""
            accountId = ""
            accountKind = ""
            sendRecipient.text = ""
            sendAmount.text = ""
            sendTip.text = ""
            sendMaxFee.text = ""
            sendInitialKey.text = ""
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
                : sendDialog.reviewing ? "Review · " + sendDialog.routeTitle
                : sendDialog.requestsMode ? "Requests" : "Send"
          }

          ScrollView {
            id: sendScroll
            objectName: "sendScroll"
            Layout.fillWidth: true
            Layout.fillHeight: true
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
                    visible: !root.submissionEnabled
                    text: "Transaction preview only — submission is not enabled. "
                        + root.executionCodeText(root.executionBlocker)
                    color: root.secondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                Text {
                    text: "From · " + sendDialog.accountKind
                    color: root.secondary
                    font.pixelSize: 12
                }

                Text {
                    Layout.fillWidth: true
                    text: root.accountAddress(sendDialog.accountId, sendDialog.accountKind)
                    color: root.primary
                    font.pixelSize: 11
                    wrapMode: Text.WrapAnywhere
                }

                ColumnLayout {
                    visible: !sendDialog.reviewing
                    Layout.fillWidth: true
                    spacing: 12


                    // Requests: this account's saved, unsubmitted wallet requests
                    // (never part of compose). Review resumes the same request.
                    ColumnLayout {
                    objectName: "sendSavedRequests"
                    visible: sendDialog.requestsMode
                    Layout.fillWidth: true
                    spacing: 12
                    Text {
                        objectName: "sendNoSavedRequests"
                        Layout.fillWidth: true
                        visible: sendDialog.recoveredPending.length === 0
                        text: "No saved requests for this account."
                        color: root.secondary
                        font.pixelSize: 12
                    }
                    Text {
                        Layout.fillWidth: true
                        visible: sendDialog.recoveredPending.length > 0
                        text: "Pending transactions"
                        color: root.primary
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: !!root.backend && root.backend.sendRecoveryBusy
                        text: "Checking saved pending requests…"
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
                        objectName: "recoveredPendingRepeater"
                        model: sendDialog.recoveredPending

                        delegate: ColumnLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 6

                            Text {
                                Layout.fillWidth: true
                                color: root.secondary
                                font.pixelSize: 11
                                wrapMode: Text.WrapAnywhere
                                text: "Request " + modelData.requestId
                                    + " · Pending · " + modelData.signingSource
                                    + "\nTo: " + root.publicAddress(modelData.destinationAccountId)
                                    + "\nAmount: "
                                    + root.formatBaseUnits(root.le16ToDecimal(modelData.amountLe16Hex))
                            }

                            DialogActionButton {
                                objectName: "resumePendingButton"
                                Layout.fillWidth: true
                                text: modelData.kind === "public_to_owned_private_native_transfer"
                                    ? "Review shielding"
                                    : modelData.kind === "private_to_owned_private_native_transfer"
                                    ? "Review private transfer"
                                    : modelData.kind === "private_to_public_native_transfer"
                                    ? "Review move to public"
                                    : modelData.kind === "private_to_foreign_public_native_transfer"
                                    ? "Review send to another user" : "Review and confirm"
                                // A send by receive keys is not resumed here (the
                                // keys are not re-entered from the list); it can be
                                // cancelled, and prepared again with the keys.
                                visible: modelData.signingSource === "software"
                                    && modelData.routeMismatch !== true
                                    && modelData.kind !== "public_to_foreign_private_native_transfer"
                                    && modelData.kind !== "private_to_foreign_private_native_transfer"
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
                                    sendRecipient.text = root.publicAddress(modelData.destinationAccountId)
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
                                text: "Cancel pending request"
                                visible: !sendDialog.requestReviewBlocked(modelData.requestId)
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

                    ColumnLayout {
                    objectName: "sendCompose"
                    visible: !sendDialog.requestsMode
                    Layout.fillWidth: true
                    spacing: 12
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
                        spacing: 4
                        visible: sendDialog.recipientOwner === "mine" && sendDialog.adoptedFromRequest === ""
                        Repeater {
                            objectName: "sendOwnedAccountRepeater"
                            model: sendDialog.eligibleOwnedAccounts
                            delegate: ChoiceButton {
                                required property var modelData
                                objectName: "sendOwnedAccountOption"
                                Layout.fillWidth: true
                                implicitHeight: 30
                                chosen: sendRecipient.text.toLowerCase() === String(modelData.accountId).toLowerCase()
                                text: (modelData.name ? modelData.name + " · " : "")
                                    + root.shortAccount(root.accountAddress(modelData.accountId, modelData.accountKind))
                                onClicked: sendRecipient.text = String(modelData.accountId).toLowerCase()
                            }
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

                    Text {
                        objectName: "sendRecipientKeysHelp"
                        Layout.fillWidth: true
                        visible: sendDialog.foreignKeysMode
                        textFormat: Text.PlainText
                        text: "Paste the recipient's public receive keys: the nullifier public key "
                            + "on the first line, the viewing public key on the second. These are "
                            + "public keys only; never paste a secret key or recovery phrase. "
                            + "Their wallet must receive the payment before it is credited."
                        color: root.secondary
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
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
                    TextField {
                        id: sendInitialKey
                        objectName: "sendInitialKeyField"
                        Layout.fillWidth: true
                        visible: (root.externalFirstCreditAvailable &&
                                  !sendDialog.ownedPrivateRecipient &&
                                  sendDialog.accountKind !== "private") ||
                            sendDialog.initialKeyText.length > 0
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
                        visible: sendDialog.amountValid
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

                        enabled: !!root.backend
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
                    Layout.fillWidth: true
                    spacing: 8

                    Text {
                        visible: !sendDialog.feeReview && !sendDialog.executePending
                        text: "Recipient"
                        color: root.secondary
                        font.pixelSize: 12
                    }

                    Text {
                        Layout.fillWidth: true
                        objectName: "sendReviewRecipient"
                        visible: !sendDialog.feeReview && !sendDialog.executePending
                        text: sendDialog.foreignKeysMode
                            ? "Another user's private account · receive keys "
                              + (sendDialog.preparedTransaction
                                  && sendDialog.preparedTransaction.recipientKeysFingerprint
                                  ? sendDialog.preparedTransaction.recipientKeysFingerprint
                                  : sendDialog.recipientAccountId.slice(0, 16))
                              + "\nThe recipient's wallet must receive this payment. "
                              + "Field cannot see when it does."
                            : (sendDialog.ownedPrivateRecipient
                            ? "Owned private account · "
                            : sendDialog.deshieldingTransfer
                            ? "Owned public account (address and amount become public) · "
                            : sendDialog.foreignDeshieldingTransfer
                            ? "Another user's public account (must exist on chain; address and amount become public) · "
                            : "")
                            + root.publicAddress(sendDialog.recipientAccountId)
                            + (sendDialog.initialKeyText.length
                                ? "\nFirst credit · identified by initial public key "
                                  + sendDialog.initialKeyText
                                : "")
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

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        visible: sendDialog.preparedTransaction !== null
                            && !sendDialog.executePending && !sendDialog.reviewBlocked
                        // Public Send is reviewed without signing at the maximum
                        // fee you approve: official LEZ Core 0.8.1 can only
                        // estimate a public fee by signing.
                        TextField {
                            id: sendMaxFee
                            objectName: "sendMaxFeeField"
                            Layout.fillWidth: true
                            visible: sendDialog.publicUnsignedRoute
                            placeholderText: "Maximum fee you approve (" + root.tokenSymbol + ")"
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
                            visible: sendMaxFee.visible
                            text: "Network fee estimate unavailable. LEZ can only estimate this fee by signing the transaction, so nothing is signed until you confirm. "
                                + "The fee charged can never exceed the maximum you approve; if the network needs more, nothing is sent."
                                + (sendDialog.maximumFeeValue.length
                                    ? " = " + root.groupDigits(sendDialog.maximumFeeValue) + " base units." : "")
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
                        text: sendDialog.feeEverReviewed ? "Review fee again" : "Review fee"
                        enabled: visible && sendDialog.canReviewFee
                        visualRole: "primary"
                        onClicked: sendDialog.requestFeeReview()
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: sendDialog.feeReviewBusy || (sendDialog.autoReviewPending
                            && !!sendDialog.preparedTransaction)
                        text: "Calculating fees… No submission requested."
                        color: root.secondary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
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
                            : "No fee terms yet. Nothing has been signed or sent. "
                              + "Review the fee to see the terms before you can confirm."
                        color: fieldTheme.warning
                        font.pixelSize: 12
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
                        text: "Unknown outcome · The fee simulation could not be verified as not sent. "
                            + root.unknownOutcomeCodeText(sendDialog.reviewIndeterminateCode)
                            + " This request cannot be reviewed, confirmed, retried or cancelled; check Activity."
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
                                readonly property bool stacked: amountRow || privacyRow || !rowLabel.length
                                    || rowLabel === "Recipient" || rowLabel === "Recipient identified by"
                                    || rowLabel === "Temporary hold" || rowLabel === "Potential refund"
                                    || rowLabel === "Network"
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
                                    color: reviewRow.privacyRow ? fieldTheme.warning : root.secondary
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
                                    color: reviewRow.privacyRow ? fieldTheme.warning
                                        : reviewRow.rowLabel.length ? root.primary : root.secondary
                                    font.pixelSize: reviewRow.amountRow ? 24 : reviewRow.totalRow ? 14 : 12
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

                    Text {
                        objectName: "sendConfirmButtonRepeatNotice"
                        Layout.fillWidth: true
                        visible: !sendDialog.executeFinished && !sendDialog.executePending
                            && sendDialog.feeReview !== null && !sendDialog.tipChangedSinceReview
                            && !sendDialog.feeReviewBusy && !sendDialog.autoReviewPending
                            && !sendDialog.autoReviewTimedOut && !sendDialog.reviewBlocked && !sendDialog.reviewIndeterminateCode.length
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
                        visible: sendDialog.feeReview !== null && !sendDialog.canConfirm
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

                BusyIndicator {
                    objectName: "sendProgressIndicator"
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 40
                    Layout.preferredHeight: 40
                    visible: sendDialog.executePending
                    running: visible
                }

                Text {
                    Layout.fillWidth: true
                    visible: sendDialog.executeFinished || sendDialog.executePending
                    text: root.formatBaseUnits(sendDialog.amountBaseUnits)
                        + " → " + (sendDialog.foreignKeysMode
                            ? "another user's private account"
                            : root.publicAddress(sendDialog.recipientAccountId))
                    color: root.primary
                    font.pixelSize: 14
                    wrapMode: Text.WrapAnywhere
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
                onClicked: sendDialog.close()
            }

            // Durably resolves exactly this unsubmitted request (Field Core
            // confirms it Rejected). Never shown for an unknown outcome.
            DialogActionButton {
                objectName: "sendCancelRequestButton"
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                visualRole: "danger"
                text: "Cancel request"
                visible: !!sendDialog.preparedTransaction && sendDialog.reviewing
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
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                visualRole: "primary"
                visible: !sendDialog.executeFinished && !sendDialog.executePending
                    && sendDialog.feeReview !== null && !sendDialog.tipChangedSinceReview
                    && !sendDialog.feeReviewBusy && !sendDialog.autoReviewPending
                    && !sendDialog.autoReviewTimedOut && !sendDialog.reviewBlocked && !sendDialog.reviewIndeterminateCode.length
                text: !root.submissionEnabled
                    ? "Submission not enabled"
                    : sendDialog.executePending
                        ? "Sending…"
                        : "Confirm " + sendDialog.routeTitle.toLowerCase()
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
            requestInitialKey()
            requestPrivateKeys()
        }
        // Private accounts: receive keys (public keys only), while the
        // foreign private route is released.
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
                subtitle: receiveDialog.accountKind + " identifier"
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 46
                    radius: 8
                    color: fieldTheme.inset
                    border.color: root.line

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 8
                        spacing: 10

                        Text {
                            Layout.fillWidth: true
                            text: root.privacyMode
                                ? "Hidden in Privacy Mode"
                                : receiveDialog.address.length > 30
                                    ? receiveDialog.address.slice(0, 18)
                                      + "…"
                                      + receiveDialog.address.slice(-12)
                                    : receiveDialog.address
                            color: root.primary
                            font.family: "Monospace"
                            font.pixelSize: 13
                            elide: Text.ElideMiddle
                            maximumLineCount: 1
                        }

                        Button {
                            id: receiveExpandButton
                            text: receiveDialog.expanded
                                ? "Collapse"
                                : "Expand ↗"
                            enabled: !root.privacyMode
                            implicitWidth: 95
                            implicitHeight: 32

                            background: Rectangle {
                                radius: 8
                                color: fieldTheme.muted
                                border.color: root.line
                            }

                            contentItem: Text {
                                text: receiveExpandButton.text
                                color: receiveExpandButton.enabled
                                    ? root.primary : root.secondary
                                font.pixelSize: 12
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }

                            onClicked: {
                                receiveDialog.expanded =
                                    !receiveDialog.expanded
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    visible: receiveDialog.expanded
                        && !root.privacyMode
                    spacing: 6

                    DialogActionButton {
                        id: receiveScrollLeft
                        text: "◀"
                        implicitWidth: 36
                        implicitHeight: 42
                        enabled: receiveAddressScroll.contentX > 0
                        onClicked: {
                            receiveAddressScroll.contentX = Math.max(
                                0, receiveAddressScroll.contentX - 120)
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 42
                        radius: 8
                        color: fieldTheme.inset
                        border.color: root.cyan
                        clip: true

                        Flickable {
                            id: receiveAddressScroll
                            anchors.fill: parent
                            anchors.margins: 10
                            clip: true

                            contentWidth: receiveAddressText.implicitWidth
                            contentHeight: height
                            boundsBehavior: Flickable.StopAtBounds

                            Text {
                                id: receiveAddressText
                                objectName: "receiveAddressText"
                                text: receiveDialog.address
                                color: root.primary
                                font.family: "Monospace"
                                font.pixelSize: 13
                                anchors.verticalCenter: parent.verticalCenter
                                wrapMode: Text.NoWrap
                            }
                        }
                    }

                    DialogActionButton {
                        id: receiveScrollRight
                        text: "▶"
                        implicitWidth: 36
                        implicitHeight: 42
                        enabled: receiveAddressScroll.contentX
                            < Math.max(
                                0,
                                receiveAddressScroll.contentWidth
                                    - receiveAddressScroll.width)

                        onClicked: {
                            receiveAddressScroll.contentX = Math.min(
                                Math.max(
                                    0,
                                    receiveAddressScroll.contentWidth
                                        - receiveAddressScroll.width),
                                receiveAddressScroll.contentX + 120)
                        }
                    }
                }

                Text {
                    visible: receiveDialog.expanded
                        && !root.privacyMode
                    text: "Full identifier · scroll horizontally to inspect"
                    color: root.secondary
                    font.pixelSize: 11
                }
            }

            Text {
                Layout.fillWidth: true
                text: "Verify the receiving format before transferring funds."
                color: root.secondary
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }

            // Public accounts only: private accounts have no initial public key.
            ColumnLayout {
                objectName: "receiveInitialKeySection"
                visible: receiveDialog.addressKind === "public"
                Layout.fillWidth: true
                spacing: 8

                Text {
                    text: "Initial public key"
                    color: root.secondary
                    font.pixelSize: 13
                }

                // Admission guidance from verified readiness (account- and
                // wallet-correlated by readinessFor). Ready is verified
                // existence only; nothing is ever read as absence.
                Text {
                    objectName: "receiveAdmissionGuidance"
                    readonly property var entry:
                        root.readinessFor(receiveDialog.accountId, receiveDialog.addressKind)
                    Layout.fillWidth: true
                    visible: entry !== null
                    text: !entry ? ""
                        : entry.state === "ready"
                            ? "This account exists on chain, so its Base58 address is enough for "
                              + "ordinary transfers. Existence does not guarantee that every "
                              + "transfer will be accepted."
                        : entry.state === "checking"
                            ? "Checking whether this account exists on chain…"
                            : "Field could not confirm this account on chain. If it has never "
                              + "received funds, its first deposit may need the initial public key."
                    color: root.primary
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }

                Text {
                    objectName: "receiveInitialKeyExplanation"
                    Layout.fillWidth: true
                    text: "Share this public key for a first deposit. It cannot spend funds. "
                        + "Use a sender that supports initial-key evidence, such as the upstream LEZ wallet."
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
                    enabled: !root.privacyMode
                        && receiveDialog.initialKey.length > 0
                    onClicked: {
                        if (!receiveDialog.initialKey.length)
                            return
                        root.copyToClipboard(receiveDialog.initialKey)
                        text = "Initial key copied"
                    }
                }
            }

            // Private-payment inbox (recipient side): prepared for the LEZ
            // Core pending-receive contract (PR #101), unavailable on official
            // Core 0.8.1 (private_inbox.h). Payments other wallets send to this
            // account stay pending and are not spendable until then.
            Text {
                objectName: "receivePrivateInboxNotice"
                Layout.fillWidth: true
                visible: receiveDialog.addressKind === "private"
                textFormat: Text.PlainText
                text: "Private payments inbox · not available yet. Receiving private payments "
                    + "from other wallets needs a LEZ Core release with pending-receive support "
                    + "(not in official Core 0.8.1). Payments sent to this account stay pending, "
                    + "are not part of its balance and are not spendable until then."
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

                Text {
                    text: "Receive keys"
                    color: root.secondary
                    font.pixelSize: 13
                }

                Text {
                    objectName: "receivePrivateKeysExplanation"
                    Layout.fillWidth: true
                    text: root.foreignPrivateTransferReleased
                        ? "Another user's wallet sends to this private account with its receive keys. "
                          + "They are public keys and cannot spend funds."
                        : "Receiving from another user's private account is not available in this "
                          + "release: Field cannot yet receive the pending private credit such a "
                          + "transfer creates. Move funds between your own accounts instead."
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
                    text: "Copy keys"
                    Layout.preferredWidth: 110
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
                                        root.runOperation("Selecting account…", function() {
                                            root.backend.selectAccount(selectedId)
                                        })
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

    // Recovery phrase backup: show the words numbered (not selectable, so
    // they are not casually copied to the clipboard), then ask for three of
    // them at random positions before the phrase is cleared for good.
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

        onVisibleChanged: resetCheck()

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
                    ? "Enter the words at these positions from your written copy. "
                        + "Field clears the phrase after this and cannot show it again."
                    : "Write these " + recoveryBackup.words.length + " words down in order "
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
                text: "Those words do not match. Check your written copy, or go back to the phrase."
                color: fieldTheme.error
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }

            Text {
                Layout.fillWidth: true
                visible: !recoveryBackup.verifying
                text: "Do not share this phrase or photograph it. Field support will never ask for it."
                color: root.cyan
                font.pixelSize: 13
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 12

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
                    text: "I've written it down"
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
        visible: root.operationPending
            || (root.backend && root.backend.walletBusy)
                        || (root.backend && root.backend.accountBusy)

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
                    running: root.operationPending
                        || (root.backend && root.backend.walletBusy)
                        || (root.backend && root.backend.accountBusy)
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
        visible: root.approvalVisible
        anchors.fill: parent
        color: fieldTheme.scrim
        z: 50

        // Clicks on the dim layer never reach the dashboard behind it.
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }

        Rectangle {
            id: providerApprovalDialogBox
            objectName: "providerApprovalDialog"
            readonly property bool narrow: width < 470
            width: Math.min(480, Math.max(0, parent.width - 24))
            readonly property int preferredHeight: root.testimonialProgramRequest ? 600
                : root.publicProgramApproval ? 430
                : root.providerReviewCandidate ? (root.providerFeeReview ? 570 : 470)
                : root.approvalIsKeycard && root.approvalExecutable ? 490 : 350
            height: Math.min(Math.max(0, parent.height - 24),
                             Math.max(preferredHeight, approvalHeader.implicitHeight
                                 + approvalContent.implicitHeight + approvalFooter.implicitHeight + 80))
            clip: true
            anchors.centerIn: parent
            radius: 22
            color: fieldTheme.dialog
            border.width: 1
            border.color: fieldTheme.borderStrong

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 22
                spacing: 14

                DialogHeader {
                    Layout.fillWidth: true
                    id: approvalHeader
                    objectName: "providerApprovalHeader"
                    title: root.testimonialProgramRequest ? "Publish a testimonial" : "Transaction request"
                    subtitle: root.activeApproval
                        ? "Requested by " + root.activeApproval.moduleName
                            + (root.activeApproval.moduleInstance ? " / " + root.activeApproval.moduleInstance : "")
                        : ""
                }

                Flickable {
                    id: approvalViewport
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
                        spacing: 12

                    Rectangle {
                        Layout.fillWidth: true
                        visible: !root.testimonialProgramRequest
                        Layout.preferredHeight: 90
                        radius: 15
                        color: fieldTheme.inset
                        border.width: 1
                        border.color: root.line

                        Column {
                            anchors.centerIn: parent
                            spacing: 4

                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: root.testimonialProgramRequest ? "Publish on LEZ testnet"
                                    : root.publicProgramApproval ? "Public program proposal" : "Native transfer"
                                color: root.secondary
                                font.pixelSize: 10
                            }

                            Text {
                                anchors.horizontalCenter: parent.horizontalCenter
                                text: root.publicProgramApproval
                                    ? root.testimonialProgramRequest
                                      ? root.shortAccount(root.accountAddress(root.activeApproval.accountId, root.activeApproval.accountKind))
                                      : root.activeApproval.publicProgramAccountCount + " accounts · "
                                        + root.activeApproval.publicProgramInstructionBytes + " instruction bytes"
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
                                text: root.testimonialEffectPreview ? "Pinned bytecode matches · Immutable"
                                    : root.testimonialProgramRequest && root.programVerificationLabel === "Source not verified · Not executable"
                                      ? "Verify the program source to continue"
                                      : root.publicProgramApproval ? root.programVerificationLabel : "amount"
                                color: root.secondary
                                font.pixelSize: 9
                            }
                        }
                    }

                        Text {
                            objectName: "programInstructionPreviewText"
                            Layout.fillWidth: true
                            visible: root.publicProgramApproval && !root.testimonialProgramRequest &&
                                !!root.programInstructionPreview
                            textFormat: Text.PlainText
                            wrapMode: Text.WrapAnywhere
                            text: visible
                                ? "Instruction  " + root.programInstructionPreview.instructionBytes
                                    + " bytes · not decoded\n"
                                    + (root.programInstructionPreview.instructionHex.length > 256
                                        ? root.programInstructionPreview.instructionHex.slice(0, 256) + "…"
                                        : root.programInstructionPreview.instructionHex)
                                : ""
                            color: root.primary
                            font.family: "Monospace"
                            font.pixelSize: 10
                        }

                        DialogActionButton {
                            id: verifyProgramSourceButton
                            objectName: "verifyProgramSourceButton"
                            Layout.fillWidth: true
                            visible: root.publicProgramApproval && !root.testimonialProgramRequest
                            enabled: visible && root.programVerificationPossible
                            text: root.programSourceVerifying ? "Verifying..." : "Verify Source"
                            onClicked: root.requestProgramVerification()
                        }

                        // ---- Testimonial request: post, payer, source, fee ----
                        ColumnLayout {
                            objectName: "testimonialApprovalSections"
                            Layout.fillWidth: true
                            visible: root.testimonialProgramRequest
                            spacing: 14

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                Text {
                                    text: "Post"
                                    color: root.secondary
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                }
                                Rectangle {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: postColumn.implicitHeight + 20
                                    radius: 12
                                    color: fieldTheme.inset
                                    border.width: 1
                                    border.color: root.line
                                    ColumnLayout {
                                        id: postColumn
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.top: parent.top
                                        anchors.margins: 10
                                        spacing: 6
                                        TextEdit {
                                            Layout.fillWidth: true
                                            objectName: "testimonialEffectText"
                                            visible: !!root.testimonialEffectPreview
                                            readOnly: true
                                            selectByMouse: true
                                            text: root.testimonialEffectPreview ? root.testimonialEffectPreview.text : ""
                                            textFormat: TextEdit.PlainText
                                            wrapMode: TextEdit.Wrap
                                            color: root.primary
                                            selectionColor: fieldTheme.selection
                                            font.pixelSize: 14
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            objectName: "testimonialEffectUsername"
                                            visible: !!root.testimonialEffectPreview &&
                                                root.testimonialEffectPreview.username !== null
                                            text: visible ? "Username · " + root.testimonialEffectPreview.username : ""
                                            textFormat: Text.PlainText
                                            wrapMode: Text.Wrap
                                            color: root.secondary
                                            font.pixelSize: 12
                                        }
                                        Text {
                                            Layout.fillWidth: true
                                            objectName: "testimonialPostPending"
                                            visible: !root.testimonialEffectPreview
                                            text: "The post appears here once Field has verified the program source."
                                            wrapMode: Text.WordWrap
                                            color: root.secondary
                                            font.pixelSize: 12
                                        }
                                    }
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                Text {
                                    text: "Payer and author"
                                    color: root.secondary
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                }
                                TextEdit {
                                    Layout.fillWidth: true
                                    objectName: "approvalPayerAddress"
                                    readOnly: true
                                    selectByMouse: true
                                    text: root.activeApproval
                                        ? root.accountAddress(root.activeApproval.accountId, root.activeApproval.accountKind)
                                        : ""
                                    wrapMode: TextEdit.WrapAnywhere
                                    color: root.primary
                                    selectionColor: fieldTheme.selection
                                    font.family: "Monospace"
                                    font.pixelSize: 12
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                Text {
                                    text: "Program source"
                                    color: root.secondary
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    BusyIndicator {
                                        objectName: "programSourceVerifying"
                                        Layout.preferredWidth: 18
                                        Layout.preferredHeight: 18
                                        visible: root.programSourceVerifying
                                        running: visible
                                    }
                                    Text {
                                        objectName: "testimonialSourceStatus"
                                        Layout.fillWidth: true
                                        wrapMode: Text.WordWrap
                                        textFormat: Text.PlainText
                                        color: root.testimonialEffectPreview ? root.cyan
                                            : root.programSourceFailed ? fieldTheme.warning : root.secondary
                                        font.pixelSize: 12
                                        text: root.testimonialEffectPreview
                                            ? "Pinned bytecode matches · Testimonial v1, immutable"
                                            : root.programSourceVerifying ? "Verifying the program source…"
                                            : root.programSourceFailed
                                                ? "Could not verify the source (" + root.programVerificationLabel.replace(" · Not executable", "") + "). Nothing can be published."
                                            : "Waiting to verify the program source."
                                    }
                                    DialogActionButton {
                                        objectName: "retryProgramSourceButton"
                                        text: "Retry"
                                        visible: !root.programSourceVerifying && !root.testimonialEffectPreview
                                            && (root.programSourceFailed || root.programVerificationKey !== root.providerApprovalKey)
                                        enabled: visible && root.programVerificationPossible
                                        onClicked: root.requestProgramVerification()
                                    }
                                }
                                // Recorded source rebuild: separate from the live bytecode
                                // match above and from the registry claim below.
                                Text {
                                    objectName: "approvalRecordedRebuild"
                                    Layout.fillWidth: true
                                    visible: !!root.approvalRecordedRebuild
                                    wrapMode: Text.WordWrap
                                    textFormat: Text.PlainText
                                    color: root.secondary
                                    font.pixelSize: 11
                                    text: root.approvalRecordedRebuild
                                        ? "Recorded source rebuild · a no-cache rebuild from source on "
                                          + root.approvalRecordedRebuild.completed.slice(0, 10)
                                          + " produced these bytes (" + root.approvalRecordedRebuild.userElfSha256.slice(0, 12)
                                          + "…). Recorded evidence, not rebuilt on this device."
                                        : ""
                                }
                                // Registry claim: separate from the bytecode match above.
                                ColumnLayout {
                                    objectName: "approvalRegistryEvidence"
                                    Layout.fillWidth: true
                                    spacing: 2
                                    visible: !!root.approvalRegistry
                                    Text {
                                        objectName: "approvalRegistryStatus"
                                        Layout.fillWidth: true
                                        wrapMode: Text.WordWrap
                                        textFormat: Text.PlainText
                                        color: root.approvalRegistry && root.approvalRegistry.status === "stale"
                                            ? fieldTheme.warning : root.secondary
                                        font.pixelSize: 11
                                        text: root.registryStatusText(root.approvalRegistry)
                                    }
                                    Text {
                                        objectName: "approvalRegistryClaimSource"
                                        Layout.fillWidth: true
                                        visible: text.length > 0
                                        elide: Text.ElideRight
                                        textFormat: Text.PlainText
                                        color: root.secondary
                                        font.pixelSize: 10
                                        text: root.registryClaimLine(root.approvalRegistry, "source")
                                    }
                                    Text {
                                        objectName: "approvalRegistryClaimBuild"
                                        Layout.fillWidth: true
                                        visible: text.length > 0
                                        elide: Text.ElideRight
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
                                        text: "Registered by the program's author. Not a verified rebuild."
                                    }
                                }
                            }

                            // Fee terms. Official LEZ Core 0.8.1 quotes a call only
                            // by signing it; Field signs nothing before approval.
                            ColumnLayout {
                                id: appTestimonialPublication
                                objectName: "appTestimonialPublication"
                                Layout.fillWidth: true
                                spacing: 6
                                enabled: !!root.testimonialEffectPreview

                                readonly property string feeBase: testimonialComposerPopup.capBaseUnits(appTestimonialCap.text)
                                readonly property string reviewKey: root.providerApprovalKey + "|" + feeBase
                                property string autoReviewedKey: ""
                                property var review: {
                                    try {
                                        return root.backend && root.backend.testimonialReviewJson
                                            ? JSON.parse(root.backend.testimonialReviewJson) : null
                                    } catch (error) { return null }
                                }
                                // Valid only for this exact request, payer, post and fee.
                                readonly property bool reviewed: !!review && review.ok === true &&
                                    review.origin === "app" && !!review.fee && !!review.effect &&
                                    !!root.activeApproval && !!root.zoneBinding &&
                                    review.requestId === String(root.activeApproval.requestId) &&
                                    review.zoneId === root.zoneBinding.zoneId &&
                                    review.fee.payer === root.activeApproval.accountId &&
                                    feeBase.length > 0 &&
                                    review.fee.maxCharge === feeBase &&
                                    !!root.testimonialEffectPreview &&
                                    review.effect.text === root.testimonialEffectPreview.text &&
                                    review.effect.username === root.testimonialEffectPreview.username
                                readonly property bool canReview: root.approvalVisible &&
                                    root.testimonialProgramRequest && !!root.testimonialEffectPreview &&
                                    feeBase.length > 0 && !!root.backend && !!root.backend.reviewAppTestimonial &&
                                    !root.approvalBusy && !root.backend.testimonialBusy &&
                                    !!root.activeApproval && !!root.zoneBinding &&
                                    !root.zoneBinding.pendingReopen && !reviewed
                                function review_() {
                                    if (!canReview)
                                        return
                                    autoReviewedKey = reviewKey
                                    root.backend.reviewAppTestimonial(
                                        String(root.activeApproval.requestId),
                                        String(root.activeApproval.publicProgramId),
                                        String(root.zoneBinding.zoneId),
                                        String(root.activeApproval.accountId),
                                        root.testimonialEffectPreview.text,
                                        root.testimonialEffectPreview.username === null
                                            ? "" : root.testimonialEffectPreview.username,
                                        feeBase)
                                }
                                // Prepares the exact review once per request and fee
                                // limit, a moment after typing stops. Review reads
                                // and checks; it never signs or sends.
                                onReviewKeyChanged: autoReviewTimer.restart()
                                onCanReviewChanged: if (canReview) autoReviewTimer.restart()
                                Timer {
                                    id: autoReviewTimer
                                    objectName: "appTestimonialAutoReviewTimer"
                                    interval: 450
                                    onTriggered: {
                                        if (appTestimonialPublication.canReview &&
                                                appTestimonialPublication.autoReviewedKey !== appTestimonialPublication.reviewKey)
                                            appTestimonialPublication.review_()
                                    }
                                }

                                Text {
                                    text: "Network fee"
                                    color: root.secondary
                                    font.pixelSize: 11
                                    font.weight: Font.DemiBold
                                }
                                Text {
                                    objectName: "appTestimonialFeeEstimate"
                                    Layout.fillWidth: true
                                    text: "Fee estimate unavailable"
                                    color: root.primary
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                }
                                Text {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    color: root.secondary
                                    font.pixelSize: 11
                                    text: "LEZ Core can only price this call by signing it, and Field signs nothing "
                                        + "before you approve. Choose the most you are willing to pay."
                                }
                                FieldTextField {
                                    id: appTestimonialCap
                                    objectName: "appTestimonialCapInput"
                                    Layout.fillWidth: true
                                    placeholderText: "Fee limit you choose (" + root.tokenSymbol + ")"
                                    Accessible.name: "Fee limit you choose, in " + root.tokenSymbol
                                    inputMethodHints: Qt.ImhFormattedNumbersOnly
                                    enabled: !!root.backend && !root.backend.testimonialBusy && !root.approvalBusy
                                    onTextEdited: {
                                        if (root.backend && root.backend.clearTestimonialReview)
                                            root.backend.clearTestimonialReview()
                                    }
                                }
                                Text {
                                    objectName: "appTestimonialFeeTerms"
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    color: root.secondary
                                    font.pixelSize: 11
                                    text: appTestimonialPublication.feeBase.length
                                        ? "Your limit " + root.formatBaseUnits(appTestimonialPublication.feeBase)
                                            + " · charged only what it uses, up to this limit · tip none"
                                        : "No default: Field never picks a limit for you."
                                }
                                Text {
                                    objectName: "appTestimonialStatusText"
                                    Layout.fillWidth: true
                                    color: {
                                        var r = appTestimonialPublication.review
                                        return r && (r.status === "indeterminate") ? fieldTheme.warning
                                            : r && r.ok === false ? fieldTheme.error
                                            : appTestimonialPublication.reviewed ? root.cyan : root.secondary
                                    }
                                    wrapMode: Text.WordWrap
                                    textFormat: Text.PlainText
                                    font.pixelSize: 12
                                    text: {
                                        var r = appTestimonialPublication.review
                                        if (r && r.status === "submitted")
                                            return "Submitted, not yet confirmed. Transaction " + r.txHash + "."
                                        if (r && r.status === "indeterminate")
                                            return "Outcome unknown. Field will not send it again."
                                        if (r && r.status === "not_sent" && r.reason === "fee_screen_refused")
                                            return "Not sent: the network needs more than you approved, or the payer "
                                                + "cannot fund it. Nothing was charged. Raise the limit to review again."
                                        if (r && r.status === "not_sent")
                                            return "Not sent (" + (r.reason || "lez_error") + "). Nothing was published."
                                        if (!root.testimonialEffectPreview)
                                            return "Fee terms are reviewed after the source is verified."
                                        if (appTestimonialPublication.reviewed)
                                            return "Reviewed for this post, payer and limit. Approve and publish "
                                                + "signs and sends it once."
                                        if (r && r.ok === false && r.code === "official_core_actor_authorization_unavailable")
                                            return "Publishing is not available on official LEZ Core 0.8.1: it does not pass "
                                                + "the payer's authorization to the program. The post and its source are shown for review only."
                                        if (r && r.ok === false && r.code)
                                            return "Review failed: " + r.code + ". Change the limit or try again."
                                        if (root.backend && root.backend.testimonialBusy)
                                            return "Preparing the review…"
                                        return appTestimonialCap.text.length && !appTestimonialPublication.feeBase.length
                                            ? "Enter a positive fee limit in " + root.tokenSymbol + ", up to 9 decimals."
                                            : "Enter a fee limit to prepare the review."
                                    }
                                }
                                DialogActionButton {
                                    objectName: "appTestimonialReviewButton"
                                    text: "Try review again"
                                    visible: {
                                        var r = appTestimonialPublication.review
                                        return !!r && r.ok === false && !!r.code && r.status === undefined
                                            && r.code !== "official_core_actor_authorization_unavailable"
                                    }
                                    enabled: visible && appTestimonialPublication.canReview
                                    onClicked: appTestimonialPublication.review_()
                                }
                            }
                        }

                    Text {
                        visible: !root.testimonialProgramRequest
                        text: root.activeApproval
                            ? "From     "
                                + root.shortAccount(root.accountAddress(
                                    root.activeApproval.accountId,
                                    root.activeApproval.accountKind))
                                + "  (" + root.activeApproval.accountKind + ")"
                            : ""
                        color: root.primary
                        font.family: "Monospace"
                        font.pixelSize: 10
                    }

                    Text {
                        Layout.fillWidth: true
                        visible: !root.testimonialProgramRequest
                        wrapMode: Text.WrapAnywhere
                        text: root.publicProgramApproval
                            ? "Program  " + String(root.activeApproval.publicProgramId)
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
                        visible: !root.testimonialProgramRequest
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

                    Text {
                        objectName: "providerApprovalError"
                        visible: root.approvalError.length > 0
                        Layout.fillWidth: true

                        text: root.approvalError
                        color: fieldTheme.error
                        font.pixelSize: 9
                        wrapMode: Text.Wrap
                    }

                    }
                }

                // Footer: fixed, always visible. Later and Reject on the left,
                // the one primary action on the right.
                RowLayout {
                    id: approvalFooter
                    objectName: "providerApprovalFooter"
                    Layout.fillWidth: true
                    Layout.fillHeight: false
                    Layout.preferredHeight: 44
                    Layout.maximumHeight: 44
                    spacing: 9

                    DialogActionButton {
                        objectName: "approvalLaterButton"
                        Layout.preferredWidth: 100
                        Layout.minimumWidth: 64
                        Layout.fillWidth: providerApprovalDialogBox.narrow
                        Layout.fillHeight: true
                        text: "Later"
                        enabled: !root.approvalBusy
                        onClicked: root.openedProviderApprovalKey = ""
                    }

                    DialogActionButton {
                        id: approvalRejectAction
                        objectName: "approvalRejectButton"
                        Layout.preferredWidth: 100
                        Layout.minimumWidth: 64
                        Layout.fillWidth: providerApprovalDialogBox.narrow
                        Layout.fillHeight: true
                        visualRole: "danger"
                        text: "Reject"
                        enabled: !root.approvalBusy && !(root.backend && root.backend.testimonialBusy)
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

                    DialogActionButton {
                        objectName: "appTestimonialPublishButton"
                        visible: root.testimonialProgramRequest
                        Layout.preferredWidth: 180
                        Layout.minimumWidth: 120
                        Layout.fillHeight: true
                        visualRole: "primary"
                        text: root.backend && root.backend.testimonialBusy && appTestimonialPublication.reviewed
                            ? "Publishing…" : "Approve and publish"
                        Accessible.description: enabled ? "Signs and sends this reviewed post once"
                            : "Available after the source is verified and the review is current"
                        enabled: appTestimonialPublication.reviewed && root.approvalVisible &&
                            !!root.backend && !!root.backend.publishTestimonial &&
                            !root.backend.testimonialBusy && !root.approvalBusy
                        onClicked: root.backend.publishTestimonial(
                            String(root.activeApproval.requestId), appTestimonialPublication.feeBase)
                    }

                        Rectangle {
                            Layout.minimumWidth: 0
                            Layout.preferredWidth: 150
                            Layout.fillHeight: true
                            radius: 13
                            color: fieldTheme.accentSoft
                            border.width: 1
                            border.color: fieldTheme.accentBorder
                            objectName: "approvalExecuteButton"
                            visible: !root.testimonialProgramRequest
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
                }

                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        visible: !root.testimonialProgramRequest
                        text: root.publicProgramApproval
                            ? "Program effect preview is unavailable. You may reject this proposal; it cannot be sent."
                            : !root.submissionEnabled
                            ? "Sending is disabled in this testnet preview. You can reject the request."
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
            text: "EXPERIMENTAL · TESTNET ONLY · No real funds\nTrust modules with LEZ Core access and operator capabilities. They can access wallet keys and bypass Field approvals."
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
        property string requestId: ""
        property string moduleName: ""
        property string moduleInstance: ""
        property string selectedAccount: ""
        property string selectedKind: ""

        readonly property string snapshotText:
            backend ? backend.connectionSnapshotJson : "{}"
        readonly property var snapshot: parse(snapshotText, {})
        readonly property var requests: snapshot.requests || []
        readonly property var apps: snapshot.apps || []
        readonly property bool busy: backend ? backend.connectionBusy : true
        readonly property bool inventoryReady: snapshot.ok === true

        readonly property var accounts:
            backend ? parse(backend.accountsJson, []) : []

        readonly property string pendingSuffix:
            !root.privacyMode && requests.length > 0
            ? " (" + requests.length + ")" : ""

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

        // Render control characters and directional formatting
        // explicitly. Identity values sent to Core remain unchanged.
        function safe(value) {
            return String(value === undefined || value === null ? "" : value)
                .replace(/[\\\u0000-\u001f\u007f-\u009f\u00ad\u061c\u200b-\u200f\u2028-\u202e\u2060-\u206f\ufeff]/g,
                    function(character) {
                        return "\\u" +
                            ("0000" + character.charCodeAt(0).toString(16)).slice(-4)
                    })
        }

        function grantAccountLabel(grant) {
            var kind = grant.accountKind === "private" ? "Private" :
                grant.accountKind === "public" ? "Public" : safe(grant.accountKind)
            var inventory = root.accounts
            for (var i = 0; i < inventory.length; ++i) {
                var account = inventory[i]
                if (account.accountId === grant.accountId &&
                        account.accountKind === grant.accountKind && account.name)
                    return safe(account.name) + " · " + kind + " account"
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
                return "Propose public program calls (execution unavailable)"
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
            anchors.centerIn: parent
            width: Math.min(560, parent.width - 32)
            height: Math.min(720, parent.height - 32)
            radius: 12
            color: fieldTheme.dialog
            border.color: root.line

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 20
                spacing: 14

                RowLayout {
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

                ConnectionText {
                    objectName: "connectionWalletScope"
                    text: "Wallet · " + connectedAppsPanel.safe(root.currentWalletLabel)
                    color: root.secondary
                }

                ConnectionText {
                    objectName: "connectionErrorText"
                    visible: backend && backend.connectionError !== ""
                    text: visible ? connectedAppsPanel.errorText(backend.connectionError) : ""
                    color: fieldTheme.error
                }

                ConnectionText {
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

                ScrollView {
                    id: connectionScroll
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: availableWidth

                    ColumnLayout {
                        width: connectionScroll.availableWidth
                        spacing: 12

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

                                delegate: ColumnLayout {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    spacing: 5

                                    ConnectionText {
                                        text: "Module: " + connectedAppsPanel.safe(modelData.moduleName)
                                        color: root.cyan
                                    }

                                    ConnectionText {
                                        text: "Instance: " + (modelData.moduleInstance === ""
                                            ? "(default)" : connectedAppsPanel.safe(modelData.moduleInstance))
                                        color: root.secondary
                                    }

                                    FieldActionButton {
                                        text: "Review request"
                                        objectName: "reviewConnectionRequestButton"
                                        enabled: !connectedAppsPanel.busy
                                        onClicked: connectedAppsPanel.reviewRequest(modelData)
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
                                        text: "Module: " + connectedAppsPanel.safe(applicationRow.modelData.moduleName)
                                        color: root.cyan
                                    }

                                    ConnectionText {
                                        text: "Instance: " + (applicationRow.modelData.moduleInstance === ""
                                            ? "(default)" : connectedAppsPanel.safe(applicationRow.modelData.moduleInstance))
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
                                                text: connectedAppsPanel.safe(root.accountAddress(
                                                    grantRow.modelData.accountId, grantRow.modelData.accountKind))
                                                color: root.secondary
                                            }

                                            Repeater {
                                                model: grantRow.modelData.capabilities

                                                delegate: ConnectionText {
                                                    required property var modelData
                                                    text: connectedAppsPanel.capabilityLabel(modelData)
                                                    color: root.secondary
                                                }
                                            }
                                        }
                                    }

                                    FieldActionButton {
                                        id: disconnectAction
                                        objectName: "reviewDisconnectButton"
                                        text: "Disconnect application"
                                        enabled: !connectedAppsPanel.busy
                                        background: Rectangle {
                                            radius: 10
                                            color: disconnectAction.hovered ? fieldTheme.errorSoft : fieldTheme.errorSoft
                                            border.width: 1
                                            border.color: disconnectAction.activeFocus ? fieldTheme.error : fieldTheme.errorBorder
                                        }
                                        contentItem: Text {
                                            text: disconnectAction.text
                                            color: fieldTheme.error
                                            opacity: disconnectAction.enabled ? 1 : 0.5
                                            font.pixelSize: 13
                                            horizontalAlignment: Text.AlignHCenter
                                            verticalAlignment: Text.AlignVCenter
                                        }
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
                                      ? "Module: " + connectedAppsPanel.safe(connectedAppsPanel.reviewedRequest.moduleName)
                                      : ""
                                color: root.cyan
                            }

                            ConnectionText {
                                text: connectedAppsPanel.reviewedRequest
                                      ? "Instance: " + (connectedAppsPanel.reviewedRequest.moduleInstance === ""
                                          ? "(default)" : connectedAppsPanel.safe(connectedAppsPanel.reviewedRequest.moduleInstance))
                                      : ""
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
                                text: "Approve all requested permissions or reject this request."
                                color: root.secondary
                            }

                            ConnectionText {
                                text: "Choose an account"
                                font.bold: true
                            }

                            Repeater {
                                model: connectedAppsPanel.accounts

                                delegate: ColumnLayout {
                                    id: accountChoice
                                    required property var modelData
                                    Layout.fillWidth: true
                                    spacing: 4

                                    ConnectionText {
                                        text: connectedAppsPanel.safe(
                                            accountChoice.modelData.displayName ||
                                            accountChoice.modelData.name ||
                                            accountChoice.modelData.accountKind + " account")
                                        font.bold: true
                                    }

                                    ConnectionText {
                                        objectName: "connectionChoiceAddress"
                                        text: connectedAppsPanel.safe(accountChoice.modelData.accountKind) +
                                              " · " + connectedAppsPanel.safe(root.accountAddress(
                                                  accountChoice.modelData.accountId, accountChoice.modelData.accountKind))
                                        color: root.secondary
                                    }

                                    FieldActionButton {
                                        objectName: "chooseConnectionAccountButton"
                                        text: connectedAppsPanel.selectedAccount === accountChoice.modelData.accountId
                                              ? "Selected" : "Select"
                                        enabled: connectedAppsPanel.reviewCurrent &&
                                            accountChoice.modelData.accountKind ===
                                                connectedAppsPanel.requiredAccountKind()
                                        onClicked: {
                                            connectedAppsPanel.selectedAccount = accountChoice.modelData.accountId
                                            connectedAppsPanel.selectedKind = accountChoice.modelData.accountKind
                                        }
                                    }
                                }
                            }

                            ConnectionText {
                                objectName: "privateAccessDisclosure"
                                Layout.fillWidth: true
                                visible: connectedAppsPanel.privateAccessRequested()
                                text: "This app asks for access to one of your private accounts. If you"
                                    + " approve, it can see that account's address, and its balance or"
                                    + " propose transfers from or to it only if listed above. Every"
                                    + " transfer still needs your review and approval in Send."
                                color: fieldTheme.warning
                            }

                            RowLayout {
                                Layout.fillWidth: true

                                FieldActionButton {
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

                                FieldActionButton {
                                    objectName: "approveConnectionButton"
                                    text: "Approve"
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

                            RowLayout {
                                Layout.fillWidth: true

                                FieldActionButton {
                                    objectName: "cancelDisconnectButton"
                                    text: "Cancel"
                                    onClicked: connectedAppsPanel.clearReview()
                                }

                                Item { Layout.fillWidth: true }

                                FieldActionButton {
                                    objectName: "confirmDisconnectButton"
                                    text: "Confirm disconnect"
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
    }


}
