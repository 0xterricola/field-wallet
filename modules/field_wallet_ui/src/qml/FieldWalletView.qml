import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQml.Models

Rectangle {
    id: root
    focus: true
    implicitWidth: 900
    implicitHeight: 620
    color: "#0b0d10"


    readonly property var backend: logos ? logos.module("field_wallet_ui") : null
    property bool advancedMode: false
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
        if (!setupState && walletState !== "configured")
            resetCreateFlow()
    }

    // Creation and restore need the password twice, matching.
    function passwordsMatch(password, confirmation) {
        return password.length > 0 && password === confirmation
    }

    function returnToWalletSetup() {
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

    readonly property var activeApproval:
        approvalTransactions.length > 0
            ? approvalTransactions[0]
            : null

    readonly property bool approvalVisible:
        activeApproval !== null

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
            color: !control.enabled ? "#171c22"
                : control.visualRole === "primary"
                    ? (control.down ? "#32b8bb"
                        : control.hovered ? "#83f0ed" : "#5ce7e7")
                    : control.down ? "#293c44"
                        : control.hovered ? "#203039" : "#151b22"

            border.width: control.activeFocus ? 2 : 1
            border.color: !control.enabled ? "#303943"
                : control.activeFocus ? "#b4fffb"
                    : control.visualRole === "primary" ? "#5ce7e7"
                        : control.hovered ? "#5ce7e7" : "#526b73"
        }

        contentItem: Text {
            text: control.text
            textFormat: Text.PlainText
            color: !control.enabled ? "#78838d"
                : control.visualRole === "primary"
                    ? "#0b1719" : "#5ce7e7"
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
    // default style. Roles: "primary", "secondary", "danger".
    component DialogActionButton: Button {
        id: action

        property string visualRole: "secondary"

        hoverEnabled: true
        implicitHeight: 38

        background: Rectangle {
            radius: 10
            color: !action.enabled ? "#1b2128"
                : action.visualRole === "primary"
                    ? (action.down ? "#1f5249" : action.hovered ? "#1b4a42" : "#164039")
                    : action.visualRole === "danger"
                        ? (action.down ? "#7a4144" : action.hovered ? "#6e3b3e" : "#633638")
                        : (action.down ? "#25343D" : action.hovered ? "#1D2730" : "#151B22")
            border.width: action.activeFocus ? 2 : 1
            border.color: !action.enabled ? "#252c35"
                : action.activeFocus ? "#45e5d0"
                    : action.visualRole === "primary" ? "#329A88" : "#252c35"
        }

        contentItem: Text {
            text: action.text
            textFormat: Text.PlainText
            color: !action.enabled ? "#78838d"
                : action.visualRole === "secondary" ? "#45e5d0" : "#f4f7fa"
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
            accountMenu.close()
            addAccountMenu.close()
            accountManager.close()
        }
    }

    onStoragePathChanged: {
        accountMenu.close()
        addAccountMenu.close()
        accountManager.close()
    }

    function refreshWallet() {
        if (backend)
            backend.refreshWallet()
    }

    function refreshApprovals() {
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
            return "#e0a458"
        if (outcome === "rejected" || outcome === "failed")
            return "#e07a7a"
        if (outcome === "included")
            return root.cyan
        return root.primary
    }

    function activityDetail(entry) {
        var detail = "#" + entry.requestId + " · "
        if (entry.kind === "token_initialize_holding")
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

    function executionCodeText(code) {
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
            text = "An identical transfer from this wallet (same sender, recipient and amount) was already submitted or has an unknown outcome. Sending it again could pay twice. Check that transfer's status in Activity; once the wallet confirms its outcome you can send again. If its outcome cannot be confirmed, this transfer stays blocked."; break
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
            text = "The maximum fee LEZ proposed is below the network's current fee reserve, so the transfer would not be accepted. Nothing was sent. Review the fee again."; break
        case "balance_unavailable":
            text = "Your balance could not be read, so nothing was sent."; break
        case "amount_overflow":
            text = "The amount plus the maximum fee is too large. Nothing was sent."; break
        case "fee_preview_route_unsupported":
            text = "Fee previews are only available for public transfers from a public account."; break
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
    // enabled. Provider (dApp) approvals and Keycard signing never are; the
    // route itself is checked per request (canConfirm) and again in the core.
    function executionPolicyAllows(origin, kind, signingSource) {
        return origin === "wallet"
            && (kind === "public" || kind === "private")
            && signingSource === "software"
    }

    function executionRouteSupported(origin, kind, signingSource) {
        return submissionEnabled
            && executionPolicyAllows(origin, kind, signingSource)
    }

    // The approval dialog shows provider requests, which the policy never
    // executes, so it offers Reject only.
    readonly property bool approvalExecutable:
        !!activeApproval
        && executionRouteSupported(
            "provider",
            activeApproval.kind,
            approvalIsKeycard ? "keycard" : "software")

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

    readonly property color panel: "#12161b"
    readonly property color line: "#252c35"
    readonly property color primary: "#f4f7fa"
    readonly property color secondary: "#8c98a7"
    readonly property color cyan: "#45e5d0"
    readonly property color violet: "#9c7cff"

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
        color: "#9A080B0F"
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

        anchors.fill: parent
        clip: true

        contentWidth: availableWidth
        contentHeight: openWalletContent.implicitHeight + 48

        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ScrollBar.vertical.policy: ScrollBar.AsNeeded

        Item {
            width: walletScroll.availableWidth
            implicitHeight: openWalletContent.implicitHeight + 48

            ColumnLayout {
                id: openWalletContent

                x: 24
                y: 24
                width: parent.width - 48
                spacing: 16

        RowLayout {
            Layout.fillWidth: true

            Rectangle {
                Layout.preferredWidth: 174
                Layout.preferredHeight: 42
                radius: 21
                color: "#BF10151C"

                border.width: 1
                border.color: "#405CE7E7"

                Text {
                    anchors.centerIn: parent
                    text: "Field Wallet"
                    color: root.primary
                    font.pixelSize: 21
                    font.weight: Font.DemiBold
                }
            }

            Item { Layout.fillWidth: true }

            Rectangle {
                id: walletSelector
                objectName: "activeWalletSelector"

                Layout.preferredWidth: 210
                Layout.preferredHeight: 40

                radius: 20
                color: root.panel

                border.width: 1
                border.color: root.line

                Text {
                    anchors.centerIn: parent
                    width: parent.width - 20
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideMiddle

                    text: "Wallet · " + root.currentWalletLabel + "  ▾"
                    color: root.primary

                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor

                    onClicked: {
                        root.returnToWalletSetup()
                    }
                }
            }



            Rectangle {
                id: lezBadge
                Layout.preferredWidth: 72
                Layout.preferredHeight: 34
                radius: 17
                color: "#A812171C"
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

            Rectangle {
                Layout.preferredWidth: 190
                Layout.preferredHeight: 40
                radius: 20
                color: root.panel
                border.width: 1
                border.color: root.line

                Rectangle {
                    id: modeHighlight
                    x: root.advancedMode
                        ? parent.width / 2
                        : 0
                    width: parent.width / 2
                    height: parent.height
                    radius: 20
                    color: "#202830"
                    border.width: 1
                    border.color: "#34424D"

                    Behavior on x {
                        NumberAnimation {
                            duration: 140
                        }
                    }
                }

                Text {
                    width: parent.width / 2
                    height: parent.height
                    text: "Simple"
                    color: root.advancedMode ? root.secondary : root.primary
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    font.pixelSize: 13
                }

                Text {
                    x: parent.width / 2
                    width: parent.width / 2
                    height: parent.height
                    text: "Advanced"
                    color: root.advancedMode ? root.primary : root.secondary
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    font.pixelSize: 13
                }

                MouseArea {
                    cursorShape: Qt.PointingHandCursor
                    x: 0
                    width: parent.width / 2
                    height: parent.height
                    onClicked: root.advancedMode = false
                }

                MouseArea {
                    cursorShape: Qt.PointingHandCursor
                    x: parent.width / 2
                    width: parent.width / 2
                    height: parent.height
                    onClicked: root.advancedMode = true
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            // Grows with its content (readiness note) instead of overflowing.
            Layout.preferredHeight: Math.max(168, accountCardRow.implicitHeight + 44)
            radius: 22
            color: "#D912161B"
            border.width: 1
            border.color: root.line

            RowLayout {
                id: accountCardRow
                anchors.fill: parent
                anchors.margins: 22

                ColumnLayout {
                    RowLayout {
                        spacing: 10

                        Button {
                            id: accountSelector
                            visible: !root.showKeycardDetails
                            objectName: "accountSelector"
                            text: "Accounts (" + root.accounts.length + ")  ▾"
                            enabled: root.accountControlsEnabled
                            onClicked: accountMenu.open()
                            contentItem: Text {
                                text: parent.text
                                color: root.primary
                                font.pixelSize: 19
                                font.weight: Font.DemiBold
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                color: accountSelector.hovered ? "#273039" : "transparent"
                                radius: 8
                            }

                            Menu {
                                id: accountMenu
                                popupType: Popup.Item
                                objectName: "accountMenu"
                                y: accountSelector.height
                                width: 310
                                palette.window: root.panel
                                palette.text: root.primary
                                palette.windowText: root.primary
                                palette.buttonText: root.primary
                                palette.highlight: "#285C54"
                                palette.highlightedText: root.primary

                                Instantiator {
                                    model: root.accounts
                                    delegate: MenuItem {
                                        id: accountMenuEntry
                                        hoverEnabled: true
                                        background: Rectangle {
                                            radius: 6
                                            color: accountMenuEntry.highlighted || accountMenuEntry.hovered || accountMenuEntry.down
                                                ? "#203B39" : "transparent"
                                        }
                                        required property var modelData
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

                                MenuSeparator {}
                                MenuItem {
                                    id: manageAccountsEntry
                                    hoverEnabled: true
                                    background: Rectangle {
                                        radius: 6
                                        color: manageAccountsEntry.highlighted || manageAccountsEntry.hovered || manageAccountsEntry.down
                                            ? "#203B39" : "transparent"
                                    }
                                    text: "Manage accounts…"
                                    onTriggered: accountManager.open()
                                }
                                MenuItem {
                                    id: refreshAccountsEntry
                                    hoverEnabled: true
                                    background: Rectangle {
                                        radius: 6
                                        color: refreshAccountsEntry.highlighted || refreshAccountsEntry.hovered || refreshAccountsEntry.down
                                            ? "#203B39" : "transparent"
                                    }
                                    text: "Refresh accounts"
                                    onTriggered: root.runOperation("Refreshing accounts…", root.refreshWallet)
                                }
                            }
                        }

                        Button {
                            id: addAccountButton
                            visible: !root.showKeycardDetails
                            objectName: "addAccountButton"
                            text: "+ Add account"
                            enabled: root.accountControlsEnabled && root.accountsLoaded
                            opacity: enabled ? 1 : 0.45
                            onClicked: addAccountMenu.open()
                            contentItem: Text {
                                text: parent.text
                                color: root.cyan
                                font.pixelSize: 12
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                            background: Rectangle {
                                radius: 10
                                color: addAccountButton.hovered ? "#23453F" : "#18332F"
                                border.width: 1
                                border.color: "#285C54"
                            }

                            Menu {
                                id: addAccountMenu
                                popupType: Popup.Item
                                objectName: "addAccountMenu"
                                y: addAccountButton.height
                                width: 220
                                palette.window: root.panel
                                palette.text: root.primary
                                palette.windowText: root.primary
                                palette.buttonText: root.primary
                                palette.highlight: "#285C54"
                                palette.highlightedText: root.primary

                                MenuItem {
                                    objectName: "createPrivateAccountAction"
                                    text: "Create private account"
                                    onTriggered: root.runOperation("Creating private account…", function() {
                                        root.backend.createPrivateAccount()
                                    })
                                }
                                MenuItem {
                                    objectName: "createPublicAccountAction"
                                    text: "Create public account"
                                    onTriggered: root.runOperation("Creating public account…", function() {
                                        root.backend.createPublicAccount()
                                    })
                                }
                            }
                        }
                    }
                    Text {
                        objectName: "activeWalletLabel"
                        visible: !root.showKeycardDetails
                        text: "Active wallet · " + root.currentWalletLabel
                            + (root.activeWalletShared()
                                ? " · shared LEZ wallet"
                                : " · separate Field storage")
                        color: root.secondary
                        font.pixelSize: 12
                    }
                    Text {
                        objectName: "activeAccountLabel"
                        text: root.showKeycardDetails
                            ? "Keycard · Hardware-backed account"
                            : "Active account · " + root.selectedAccountName() + " · " + root.accountSummary()
                        color: root.primary
                        font.pixelSize: 12
                    }
                    Text {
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
                        visible: entry !== null
                        text: "On-chain · " + root.readinessLabel(entry)
                        color: entry && entry.state === "ready" ? root.cyan : root.secondary
                        font.pixelSize: 12
                    }
                    Text {
                        objectName: "accountReadinessNote"
                        readonly property var entry: root.showKeycardDetails ? null
                            : root.readinessFor(root.liveAccountId, root.liveAccountKind)
                        visible: !!entry && entry.state === "unable_to_verify"
                        Layout.fillWidth: true
                        Layout.maximumWidth: 420
                        text: "Field could not confirm this account on chain. LEZ Core reports "
                            + "a missing account the same way as an error, so a new account "
                            + "that has not received funds yet also shows this."
                        color: root.secondary
                        font.pixelSize: 11
                        wrapMode: Text.WordWrap
                    }
                    Rectangle {
                        Layout.preferredWidth:
                            accountKindText.implicitWidth + 18
                        Layout.preferredHeight: 25
                        radius: 12
                        color: "#18332F"
                        border.width: 1
                        border.color: "#285C54"

                        Text {
                            id: accountKindText
                            anchors.centerIn: parent
                            text: root.showKeycardDetails
                                ? "Hardware · Keycard"
                                : root.accountKindLabel()
                            color: root.cyan
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }
                    }
                }

                Item { Layout.fillWidth: true }

                ColumnLayout {
                    Text {
                        objectName: "balanceText"
                        Layout.alignment: Qt.AlignRight
                        text: root.formatTokenPlain(root.displayedBalanceRaw)
                        color: root.primary
                        font.pixelSize: 36
                        font.weight: Font.DemiBold
                    }
                    Text {
                        Layout.alignment: Qt.AlignRight
                        text: "LEZ balance · " + root.tokenSymbol
                        color: root.secondary
                        font.pixelSize: 12
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 52
            Layout.minimumHeight: 52
            Layout.maximumHeight: 52
            spacing: 12

            Rectangle {
                Layout.preferredWidth: 180
                Layout.fillHeight: true
                radius: 15
                objectName: "sendButton"
                color: "#164039"
                border.width: 1
                border.color: "#329A88"
                // Visibly disabled while the chain sync is not proven.
                opacity: root.syncIncomplete ? 0.4 : 1
                Text { objectName: "sendButtonLabel"; anchors.centerIn: parent; text: root.submissionEnabled ? "↗  Send" : "↗  Preview transfer"; color: root.primary; font.pixelSize: 14; font.weight: Font.DemiBold }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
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
            }

            Rectangle {
                Layout.preferredWidth: 150
                Layout.fillHeight: true
                radius: 15
                color: "#C9171C22"
                border.width: 1
                border.color: root.line
                Text { anchors.centerIn: parent; text: "↓  Receive"; color: root.primary; font.pixelSize: 14; font.weight: Font.DemiBold }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (!root.liveAccountId.length)
                            return

                        receiveDialog.accountId = root.liveAccountId
                        receiveDialog.addressKind = root.liveAccountKind
                        receiveDialog.accountKind = root.accountKindLabel()
                        receiveDialog.open()
                    }
                }
            }

            Item { Layout.fillWidth: true }

            Text {
                text: root.liveError.length
                    ? root.liveError
                    : "●  Field core connected"
                color: root.liveError.length
                    ? root.secondary
                    : root.cyan
                opacity: 0.8
                font.pixelSize: 11
            }
        }

        Button {
            id: inspectTokenAction
            objectName: "inspectTokenButton"
            text: "Inspect token"
            Layout.preferredHeight: 36

            background: Rectangle {
                color: "#151B22"
                radius: 10
                border.color: root.line
            }

            contentItem: Text {
                text: inspectTokenAction.text
                color: root.cyan
                font.pixelSize: 13
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            visible: root.liveAccountKind === "public"
                && root.accountControlsEnabled
            enabled: visible

            onClicked: {
                tokenDialog.accountId = root.liveAccountId
                tokenDialog.open()
            }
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
            color: "#2A1416"
            border.width: 1
            border.color: "#e07a7a"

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
            color: "#1F1A17"
            border.width: 1
            border.color: "#8a6a3a"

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
            color: "#1A1F17"
            border.width: 1
            border.color: root.zoneBinding.code === "wallet_zone_conflict" ? "#e07a7a" : "#5a5230"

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

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 220
            Layout.minimumHeight: 200
            Layout.maximumHeight: 240
            spacing: 14

            Rectangle {
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: 18
                color: root.panel
                border.width: 1
                border.color: root.line

                Column {
                    anchors.fill: parent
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

                        Item { Layout.fillWidth: true }

                        Button {
                            objectName: "refreshTrackedAssetsButton"
                            text: "Refresh"
                            id: refreshAssetsAction
                            hoverEnabled: true

                            background: Rectangle {
                                implicitWidth: 76
                                implicitHeight: 32
                                radius: 10
                                color: refreshAssetsAction.down
                                    ? "#25343D"
                                    : refreshAssetsAction.hovered
                                        ? "#1D2730"
                                        : "#151B22"
                                border.width: 1
                                border.color: refreshAssetsAction.activeFocus
                                    ? root.cyan : root.line
                            }

                            contentItem: Text {
                                text: refreshAssetsAction.text
                                color: refreshAssetsAction.enabled
                                    ? root.cyan : root.secondary
                                font.pixelSize: 13
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                                opacity: refreshAssetsAction.enabled ? 1.0 : 0.5
                            }
                            enabled: root.accountControlsEnabled
                            onClicked: root.backend.refreshAssets()
                        }
                    }
                    Rectangle { width: parent.width; height: 1; color: root.line }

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
                                color: "#17322F"
                                border.width: 1
                                border.color: "#2C625A"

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
                        height: Math.max(0, parent.height - y)
                        clip: true
                        spacing: 4

                        model: {
                            if (!root.backend ||
                                root.liveAccountKind !== "public")
                                return []

                            try {
                                var items = JSON.parse(
                                    root.backend.trackedAssetsJson || "[]")
                                return Array.isArray(items) ? items : []
                            } catch (error) {
                                return []
                            }
                        }

                        delegate: RowLayout {
                            required property var modelData
                            width: ListView.view.width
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
                                        ? "#25343D"
                                        : hideAssetAction.hovered
                                            ? "#1D2730"
                                            : "#151B22"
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
                Layout.fillWidth: true
                Layout.fillHeight: true
                radius: 18
                color: root.panel
                border.width: 1
                border.color: root.line

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 16
                    spacing: 12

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
                            id: activityRefreshButton
                            objectName: "activityRefreshButton"
                            text: "Refresh"
                            color: activityRefreshMouse.enabled ? root.cyan : root.secondary
                            font.pixelSize: 11

                            MouseArea {
                                id: activityRefreshMouse
                                anchors.fill: parent
                                anchors.margins: -6
                                enabled: root.walletState === "open" && !!root.backend
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.refreshActivity()
                            }
                        }
                    }
                    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: root.line }

                    Text {
                        objectName: "activityError"
                        visible: text.length > 0
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        text: root.backend && root.backend.walletTransactionsError
                            ? root.backend.walletTransactionsError : ""
                        color: "#e0a458"
                        font.pixelSize: 11
                    }

                    Text {
                        objectName: "activityEmpty"
                        visible: root.activityEntries.length === 0
                            && !(root.backend && root.backend.walletTransactionsError)
                        text: "No wallet transactions yet."
                        color: root.secondary
                        font.pixelSize: 11
                    }

                    ListView {
                        id: activityList
                        objectName: "activityList"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 8
                        Layout.minimumHeight: 48
                        model: root.activityEntries
                        boundsBehavior: Flickable.StopAtBounds

                        delegate: RowLayout {
                            required property var modelData
                            width: activityList.width
                            spacing: 8

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                Layout.preferredWidth: 0
                                spacing: 2

                                Text {
                                    objectName: "activityStatus"
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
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
                                    elide: Text.ElideRight
                                    text: root.activityDetail(modelData)
                                    color: root.secondary
                                    font.pixelSize: 10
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
                }
            }
        }

        Item {
            id: openContentSpacer
            Layout.fillHeight: true
        }

        Rectangle {
            visible: root.advancedMode
            Layout.fillWidth: true
            Layout.preferredHeight: 62
            radius: 14
            color: "#11131a"
            border.width: 1
            border.color: "#40365e"

            RowLayout {
                anchors.fill: parent
                anchors.margins: 14
                Text { text: "Advanced"; color: root.violet; font.pixelSize: 12 }
                Text { text: "core: field_wallet"; color: root.primary; font.family: "Monospace"; font.pixelSize: 11 }
                Item { Layout.fillWidth: true }
                Text { text: "account: " + root.shortAccount(root.accountAddress(root.liveAccountId, root.liveAccountKind)); color: root.secondary; font.family: "Monospace"; font.pixelSize: 11 }
            }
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
            color: "#b30b0d10"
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

                    color: "#bac6cf"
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
                        color: "#bac6cf"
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
                        color: "#bac6cf"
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
                        color: "#bac6cf"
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
                            color: "#252B32"
                            border.width: 1
                            border.color: "#39434D"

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
                                                    color: "#171C22"
                                                    border.width: 1
                                                    border.color:
                                                        renameField.activeFocus
                                                            ? root.cyan
                                                            : "#52616D"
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
                                                    ? "#303B44"
                                                    : "#29323A"

                                                border.width: 1
                                                border.color:
                                                    renameMouse.containsMouse
                                                        ? "#52616D"
                                                        : "#3C4852"

                                                Behavior on opacity {
                                                    NumberAnimation {
                                                        duration: 100
                                                    }
                                                }

                                                Text {
                                                    anchors.centerIn: parent
                                                    text: "Edit name  ✎"
                                                    color: "#bac6cf"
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
                                            ? "#2b2418"
                                            : "#16302b"
                                    border.width: 1
                                    border.color:
                                        walletCard.requiresRestart
                                            ? "#8a6a32"
                                            : "#2d786b"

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
                                    color: "#bac6cf"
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
                                    color: "#bac6cf"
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
                        color: "#bac6cf"
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }

                    Text {
                        objectName: "label_sharedWalletPassword"
                        Layout.fillWidth: true
                        visible: passwordField.visible
                        text: "Wallet password"
                        color: "#bac6cf"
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
                        color: "#bac6cf"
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
                                    ? "#7e4949"
                                    : root.line
                        }
                    }

                    Text {
                        objectName: "sharedWalletPasswordConfirmMismatch"
                        visible: sharedPasswordConfirmField.text.length > 0
                            && sharedPasswordConfirmField.text !== passwordField.text
                        Layout.fillWidth: true
                        text: "The passwords do not match."
                        color: "#e07a7a"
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
                        color: "#bac6cf"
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
                    color: "#d9b36c"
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
                    color: "#d9b36c"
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
                        color: "#bac6cf"
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }

                    Text {
                        objectName: "label_newWalletName"
                        Layout.fillWidth: true
                        visible: newWalletNameField.visible
                        text: "Wallet name"
                        color: "#bac6cf"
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
                                    : "#7e4949"
                        }
                    }

                    Text {
                        objectName: "label_newWalletPassword"
                        Layout.fillWidth: true
                        visible: newWalletPasswordField.visible
                        text: "Wallet password"
                        color: "#bac6cf"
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
                        color: "#bac6cf"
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
                                    ? "#7e4949"
                                    : root.line
                        }
                    }

                    Text {
                        objectName: "newWalletPasswordConfirmMismatch"
                        visible: newWalletPasswordConfirmField.text.length > 0
                            && newWalletPasswordConfirmField.text !== newWalletPasswordField.text
                        Layout.fillWidth: true
                        text: "The passwords do not match."
                        color: "#e07a7a"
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
                        color: "#bac6cf"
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
                    color: "#30231D"
                    border.width: 1
                    border.color: "#ED6E2D"

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 14
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 5

                            Text {
                                text: "KEYCARD 4.0"
                                color: "#FF995C"
                                font.pixelSize: 15
                                font.weight: Font.DemiBold
                            }

                            Text {
                                text: "Hardware account · "
                                    + root.shortAccount(
                                        root.backend
                                            ? root.publicAddress(root.backend.keycardAccountId)
                                            : "")
                                color: "#bac6cf"
                                font.family: "Monospace"
                                font.pixelSize: 12
                            }
                        }

                        Rectangle {
                            Layout.preferredWidth: 100
                            Layout.preferredHeight: 36
                            radius: 10
                            color: "#ED6E2D"

                            Text {
                                anchors.centerIn: parent
                                text: "Open"
                                color: "#fff8f4"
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
                    color: "#ED6E2D"
                    border.width: 0

                    Row {
                        anchors.centerIn: parent
                        spacing: 8

                        Text {
                            text: "Connect Keycard Card"
                            color: "#fff8f4"
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }

                        Text {
                            text: "USB reader"
                            color: "#fff8f4"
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
                        color: "#bac6cf"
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
                                ? "#ED6E2D"
                                : "#171c22"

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
                                    ? "#fff8f4"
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

                        color: "#d9b36c"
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

                        color: "#bac6cf"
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
                            color: "#bac6cf"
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
                        color: "#bac6cf"
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
                    }
                    Text {
                        objectName: "label_seedWalletName"
                        Layout.fillWidth: true
                        visible: seedWalletNameField.visible
                        text: "Wallet name"
                        color: "#bac6cf"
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
                        color: "#bac6cf"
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
                        color: "#bac6cf"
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
                        color: "#bac6cf"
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
                                    ? "#7e4949"
                                    : root.line
                        }
                    }

                    Text {
                        objectName: "seedPasswordConfirmMismatch"
                        visible: seedPasswordConfirmField.text.length > 0
                            && seedPasswordConfirmField.text !== seedPasswordField.text
                        Layout.fillWidth: true
                        text: "The passwords do not match."
                        color: "#e07a7a"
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
                        color: "#bac6cf"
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

                        color: "#bac6cf"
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
                        color: "#0f1317"
                        border.width: 1
                        border.color: root.line

                        Column {
                            anchors.fill: parent
                            anchors.margins: 12
                            spacing: 5

                            Text {
                                width: parent.width
                                text: root.walletFolderDisplay()
                                color: "#bac6cf"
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
                                            ? "#45d39a"
                                            : "#ef6b73"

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
                                            ? "#45d39a"
                                            : "#ef6b73"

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
                    color: "#e58b8b"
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
            color: "#151B22"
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
            color: "#151B22"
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
            color: "#151B22"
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
                color: "#e07a7a"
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
                color: "#bac6cf"
                font.pixelSize: 12
                font.weight: Font.Medium
            }

            TextField {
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

        closePolicy: Popup.CloseOnEscape

        onClosed: {
            request = null
            accountId = ""
        }

        background: Rectangle {
            color: "#151B22"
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
                palette.buttonText: "#e5f7f1"

                background: Rectangle {
                    color: "#252b32"
                    radius: 8
                    border.color: root.line
                }


                onClicked: cancelPendingDialog.close()
            }

            Button {
                Layout.fillWidth: true
                text: "Confirm cancellation"
                palette.buttonText: "#e5f7f1"

                background: Rectangle {
                    color: "#633638"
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
                    cancelPendingDialog.close()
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
            tokenForm.implicitHeight + topPadding + bottomPadding,
            Math.max(0, root.height - 40))
        padding: 24
        closePolicy: root.backend && root.backend.sendExecuteBusy
            ? Popup.NoAutoClose : Popup.CloseOnEscape

        background: Rectangle {
            color: "#151B22"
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
            && root.liveAccountKind === "public"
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

        contentItem: Flickable {
            id: tokenScroll
            objectName: "tokenDialogScroll"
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
                    text: "Add token"
                    color: root.primary
                    font.pixelSize: 22
                    font.weight: Font.DemiBold
                }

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
                    selectionColor: "#285C54"
                    selectedTextColor: root.primary

                    background: Rectangle {
                        color: "#10151B"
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
                            ? "#164039" : "#252B31"
                        border.color: discoverTokenAction.enabled
                            ? "#329A88" : root.line
                    }

                    contentItem: Text {
                        text: discoverTokenAction.text
                        color: discoverTokenAction.enabled
                            ? root.primary : root.secondary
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

                ColumnLayout {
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
                        color: "#10151B"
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
                        selectionColor: "#285C54"
                        selectedTextColor: root.primary

                        background: Rectangle {
                            color: "#10151B"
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
                        selectionColor: "#285C54"
                        selectedTextColor: root.primary

                        background: Rectangle {
                            color: "#10151B"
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
                                ? "#164039" : "#252B31"
                            border.color: tokenPreflightAction.enabled
                                ? "#329A88" : root.line
                        }

                        contentItem: Text {
                            text: tokenPreflightAction.text
                            color: tokenPreflightAction.enabled
                                ? root.primary : root.secondary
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
                            color: "#171c22"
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
                        onClicked: root.backend.reviewTokenTransferWithTip(
                            tokenDialog.transferTipBaseUnits)
                    }

                    Text {
                        objectName: "tokenTransferReviewError"
                        Layout.fillWidth: true
                        visible: tokenTransferTip.visible
                            && !!root.backend.sendReviewError
                        text: visible ? root.backend.sendReviewError : ""
                        color: "#ff8b8b"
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

                    DialogActionButton {
                        objectName: "confirmTokenTransferButton"
                        Layout.fillWidth: true
                        visualRole: "primary"
                        visible: tokenDialog.transferFeeReview !== null
                        enabled: visible && tokenDialog.contextValid
                            && tokenDialog.transferPreflight.executionSupported === true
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
                            ? "#164039" : "#252B31"
                        border.color: initializeTokenAction.enabled
                            ? "#329A88" : root.line
                    }

                    contentItem: Text {
                        text: initializeTokenAction.text
                        color: initializeTokenAction.enabled
                            ? root.primary : root.secondary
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
                        color: "#171c22"
                        radius: 9
                        border.color: tokenTip.activeFocus ? "#329A88" : root.line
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
                        ? root.secondary : "#e0a458"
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
                    color: "#ff8b8b"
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
                            && tokenDialog.result.executionSupported !== true
                        text: "Preview only. Nothing was signed for submission or sent. "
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

                Button {
                    objectName: "trackDiscoveredTokenButton"
                    Layout.fillWidth: true
                    text: "Track in Assets"
                    id: trackAssetAction
                    hoverEnabled: true

                    background: Rectangle {
                        implicitWidth: 76
                        implicitHeight: 32
                        radius: 10
                        color: trackAssetAction.down
                            ? "#25343D"
                            : trackAssetAction.hovered
                                ? "#1D2730"
                                : "#151B22"
                        border.width: 1
                        border.color: trackAssetAction.activeFocus
                            ? root.cyan : root.line
                    }

                    contentItem: Text {
                        text: trackAssetAction.text
                        color: trackAssetAction.enabled
                            ? root.cyan : root.secondary
                        font.pixelSize: 13
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        opacity: trackAssetAction.enabled ? 1.0 : 0.5
                    }

                    visible: tokenDialog.result !== null
                        && tokenDialog.result.state === "ready"

                    enabled: visible
                        && tokenDialog.contextValid
                        && !root.backend.sendExecuteBusy

                    onClicked: root.backend.trackDiscoveredToken()
                }

                Button {
                    id: closeTokenAction
                    enabled: !root.backend.sendExecuteBusy
                    Layout.alignment: Qt.AlignRight
                    text: "Close"

                    background: Rectangle {
                        radius: 10
                        color: "#252B31"
                        border.color: root.line
                    }

                    contentItem: Text {
                        text: closeTokenAction.text
                        color: root.primary
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }

                    onClicked: tokenDialog.close()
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
        padding: 24
        // Never dismissed while a confirmation is waiting for its outcome.
        closePolicy: executePending ? Popup.NoAutoClose : Popup.CloseOnEscape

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
            return /^[a-z_]+$/.test(code) ? root.executionCodeText(code) : error
        }

        property string accountId: ""
        property string accountKind: ""
        property bool reviewing: false

        property bool preparationRequested: false

        readonly property bool preparing:
            !!(root.backend && root.backend.sendBusy)

        readonly property string preparationError:
            preparationRequested && root.backend
                ? root.backend.sendError || ""
                : ""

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
                return review.requestId === preparedTransaction.requestId
                    ? review : null
            } catch (error) {
                return null
            }
        }

        onFeeReviewChanged: {
            if (visible && feeReview !== null)
                root.refreshExecutionAvailability()
        }

        readonly property bool feeReviewBusy:
            !!(root.backend && root.backend.sendReviewBusy)

        // The tip the user chose, in base units ("0" when empty, "" when
        // invalid). Part of the reviewed fee: a different tip needs a new
        // review before confirmation.
        readonly property string tipBaseUnits: root.tipTextToBaseUnits(sendTip.text)
        // An invalid tip ("") never matches the reviewed one.
        readonly property bool tipChangedSinceReview:
            !!feeReview && feeReview.tip !== tipBaseUnits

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
            return (preparedTransaction.kind === "private_to_public_native_transfer"
                    ? "Leaving private state · The recipient address and the amount become"
                      + " public on chain once this is sent.\n"
                    : "")
                + "Recipient · " + root.publicAddress(preparedTransaction.destinationAccountId)
                + "\nRecipient identified by · " + (preparedTransaction.destinationInitialKey
                    ? "initial public key (first credit) " + preparedTransaction.destinationInitialKey
                    : "address")
                + "\nNetwork · " + root.sendNetworkLabel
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
                    && root.deshieldingSubmissionEnabled))
            && feeReview !== null
            // Private-sender routes' fee is private (in-proof); others are public.
            && feeReview.kind === (accountKind === "private" ? "private" : "public")
            // Confirm only the tip that was reviewed.
            && !tipChangedSinceReview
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
            root.backend.executeWalletSend(executeAttempt, id)
        }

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
            return "Not sent. " + root.executionCodeText(o.code)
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
        readonly property string recipientAccountId:
            root.accountIdFromAddress(sendRecipient.text)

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

        readonly property string expectedTransferKind: deshieldingTransfer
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
            (!ownedPrivateRecipient && accountKind !== "private"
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

        onClosed: {
            reviewing = false
            preparationRequested = false
            executeAttempt = ""
            accountId = ""
            accountKind = ""
            sendRecipient.text = ""
            sendAmount.text = ""
            sendTip.text = ""
            sendInitialKey.text = ""
        }

        background: Rectangle {
            color: "#151B22"
            radius: 16
            border.color: root.line
        }

        ColumnLayout {
            width: parent.width
            spacing: 16

            Text {
                text: sendDialog.reviewing ? "Review transaction" : "Send"
                color: root.primary
                font.pixelSize: 22
                font.weight: Font.DemiBold
            }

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


                Text {
                    Layout.fillWidth: true
                    text: "Existing pending wallet transactions"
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
                    color: "#ff8b8b"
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
                    color: "#ff8b8b"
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

                        Button {
                            objectName: "resumePendingButton"
                            text: modelData.kind === "public_to_owned_private_native_transfer"
                                ? "Review shielding"
                                : modelData.kind === "private_to_owned_private_native_transfer"
                                ? "Review private transfer"
                                : modelData.kind === "private_to_public_native_transfer"
                                ? "Review move to public" : "Review and confirm"
                            visible: modelData.signingSource === "software"
                                && modelData.routeMismatch !== true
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
                                sendDialog.preparationRequested = true
                                sendDialog.reviewing = true
                                root.backend.resumePendingWalletSend(id)
                            }
                        }

                        Button {
                            objectName: "cancelPendingButton"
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

                TextField {
                    id: sendRecipient
                    objectName: "sendRecipientField"
                    Layout.fillWidth: true
                    placeholderText: "Recipient address (Base58 or 64-character hex)"
                    selectByMouse: true
                    maximumLength: 64
                    color: root.primary
                    placeholderTextColor: root.secondary
                    background: Rectangle {
                        color: "#171c22"
                        radius: 9
                        border.color: sendRecipient.activeFocus
                            ? "#329A88" : root.line
                    }
                }

                // Optional first-credit evidence: the recipient's canonical
                // initial public key. The backend verifies it derives the
                // recipient and never falls back to an address-only send.
                TextField {
                    id: sendInitialKey
                    objectName: "sendInitialKeyField"
                    Layout.fillWidth: true
                    visible: (!sendDialog.ownedPrivateRecipient &&
                              sendDialog.accountKind !== "private") ||
                        sendDialog.initialKeyText.length > 0
                    placeholderText: "Recipient initial public key (optional, for a first credit)"
                    selectByMouse: true
                    maximumLength: 66
                    color: root.primary
                    placeholderTextColor: root.secondary
                    background: Rectangle {
                        color: "#171c22"
                        radius: 9
                        border.color: sendInitialKey.activeFocus ? "#329A88" : root.line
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
                    color: "#ff8b8b"
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }

                TextField {
                    id: sendAmount
                    objectName: "sendAmountField"
                    Layout.fillWidth: true
                    placeholderText: "Amount in " + root.tokenSymbol + " (up to 9 decimals)"
                    selectByMouse: true
                    color: root.primary
                    placeholderTextColor: root.secondary
                    background: Rectangle {
                        color: "#171c22"
                        radius: 9
                        border.color: sendAmount.activeFocus
                            ? "#329A88" : root.line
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

                TextField {
                    id: sendTip
                    objectName: "sendTipField"
                    Layout.fillWidth: true
                    placeholderText: "Tip in " + root.tokenSymbol + " (optional, default 0)"
                    selectByMouse: true
                    color: root.primary
                    placeholderTextColor: root.secondary
                    background: Rectangle {
                        color: "#171c22"
                        radius: 9
                        border.color: sendTip.activeFocus
                            ? "#329A88" : root.line
                    }
                }

                Text {
                    objectName: "sendTipGuidance"
                    Layout.fillWidth: true
                    text: !sendDialog.tipBaseUnits.length
                        ? "Enter a tip of at most 9 decimals and no more than "
                          + root.formatBaseUnits(root.maxTipBaseUnits) + "."
                        : sendDialog.tipChangedSinceReview
                            ? "The tip changed since the fee review. Review the fee again to confirm."
                            : "An optional tip paid to the block producer on top of network fees."
                              + " It is part of the reviewed fee."
                    color: !sendDialog.tipBaseUnits.length || sendDialog.tipChangedSinceReview
                        ? "#e0a458" : root.secondary
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }

                Text {
                    Layout.fillWidth: true
                    visible: sendRecipient.text.length > 0
                        && !sendDialog.recipientValid
                    text: "Enter a valid public account address (Base58, Public/<Base58>, or 64 hexadecimal characters)."
                    color: "#ff8b8b"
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
                    color: "#ff8b8b"
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }

                Button {
                    Layout.fillWidth: true
                    text: "Review transaction"
                    enabled: sendDialog.recipientValid
                        && sendDialog.initialKeyValid
                        && sendDialog.amountValid
                        && sendDialog.accountId.length > 0

                    onClicked: sendDialog.reviewing = true
                }
            }

            ColumnLayout {
                visible: sendDialog.reviewing
                Layout.fillWidth: true
                spacing: 12

                Text {
                    text: "Recipient"
                    color: root.secondary
                    font.pixelSize: 12
                }

                Text {
                    Layout.fillWidth: true
                    objectName: "sendReviewRecipient"
                    text: (sendDialog.ownedPrivateRecipient
                        ? "Owned private account · "
                        : sendDialog.deshieldingTransfer
                        ? "Owned public account (address and amount become public) · " : "")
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
                    text: "Amount"
                    color: root.secondary
                    font.pixelSize: 12
                }

                Text {
                    Layout.fillWidth: true
                    text: root.formatBaseUnits(sendDialog.amountBaseUnits)
                    color: root.primary
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    wrapMode: Text.WrapAnywhere
                }

                Button {
                    Layout.fillWidth: true
                    text: "Back to editing"
                palette.button: "#252b32"
                palette.buttonText: "#e5f7f1"
                    enabled: !sendDialog.preparing && !sendDialog.executePending
                    onClicked: {
                        sendDialog.preparationRequested = false
                        sendDialog.reviewing = false
                        sendDialog.executeAttempt = ""
                    }
                }

                Button {
                    id: sendPrepareButton
                    Layout.fillWidth: true

                    objectName: "sendPrepareButton"
                    text: sendDialog.preparing
                        ? "Preparing transaction…"
                        : "Prepare transaction"

                    enabled: !!root.backend
                        && !sendDialog.preparing
                        && !sendDialog.preparationRequested
                        && !root.backend.walletBusy
                        && !root.backend.walletSwitchBusy
                        && !root.backend.accountBusy
                        && root.walletState === "open"
                        && (sendDialog.accountKind === "public"
                            || (sendDialog.accountKind === "private"
                                && (sendDialog.ownedPrivateRecipient
                                    || sendDialog.deshieldingTransfer)
                                && sendDialog.initialKeyText.length === 0))
                        && sendDialog.accountId.toLowerCase()
                            === root.liveAccountId.toLowerCase()
                        && sendDialog.recipientValid
                        && sendDialog.initialKeyValid
                        && sendDialog.amountValid

                    onClicked: {
                        sendDialog.preparationRequested = true

                        if (sendDialog.initialKeyText.length)
                            root.backend.prepareWalletSendWithInitialKey(
                                sendDialog.accountId,
                                sendRecipient.text.trim(),
                                sendDialog.initialKeyText,
                                sendDialog.amountBaseUnits)
                        else
                            root.backend.prepareWalletSend(
                                sendDialog.accountId,
                                sendRecipient.text.trim(),
                                sendDialog.amountBaseUnits)
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: sendDialog.preparing
                    text: "Preparing and checking the wallet-owned request…"
                    color: root.secondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                Text {
                    objectName: "sendPreparationError"
                    Layout.fillWidth: true
                    visible: sendDialog.preparationError.length > 0
                    text: sendDialog.preparationError
                    color: "#ff8b8b"
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                Text {
                    Layout.fillWidth: true
                    visible: sendDialog.preparedTransaction !== null
                    text: sendDialog.preparedTransaction
                        ? "Prepared and verified · Request "
                            + sendDialog.preparedTransaction.requestId
                            + " · Pending · Software signing"
                        : ""
                    color: root.primary
                    font.pixelSize: 12
                    wrapMode: Text.WrapAnywhere
                }

                Button {
                    objectName: "sendReviewFeeButton"
                    Layout.fillWidth: true
                    visible: sendDialog.preparedTransaction !== null
                        && !sendDialog.reviewBlocked
                    text: sendDialog.feeReviewBusy
                        ? "Reviewing fee…"
                        : sendDialog.feeReview ? "Review fee again" : "Review fee"
                palette.button: "#252b32"
                palette.buttonText: "#e5f7f1"
                    enabled: !!root.backend
                        && sendDialog.preparedTransaction !== null
                        && sendDialog.tipBaseUnits.length > 0
                        && !sendDialog.feeReviewBusy
                        && !sendDialog.executePending
                        && !(root.backend.sendExecuteBusy)
                    onClicked: {
                        // A new review replaces any earlier refusal.
                        if (sendDialog.executeOutcome
                                && sendDialog.executeOutcome.state === "refused")
                            sendDialog.executeAttempt = ""
                        root.backend.reviewWalletSendWithTip(
                            Number(sendDialog.preparedTransaction.requestId),
                            sendDialog.tipBaseUnits)
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: sendDialog.feeReviewBusy
                    text: "Simulating this exact transaction. Nothing is signed for submission or sent."
                    color: root.secondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                Text {
                    objectName: "sendReviewRefusal"
                    Layout.fillWidth: true
                    visible: sendDialog.preparedTransaction !== null
                        && sendDialog.reviewRefusalText.length > 0
                    text: sendDialog.reviewRefusalText
                    color: "#ff8b8b"
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                Text {
                    objectName: "sendReviewUnresolved"
                    Layout.fillWidth: true
                    visible: sendDialog.preparationRequested
                        && sendDialog.reviewUnresolvedText.length > 0
                    text: sendDialog.reviewUnresolvedText
                    color: sendDialog.reviewBlocked ? "#e0a458" : root.secondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                Button {
                    // Reads the wallet's records again; never re-runs the
                    // preview.
                    objectName: "sendReviewReconcileButton"
                    Layout.fillWidth: true
                    visible: sendDialog.preparationRequested
                        && !!sendDialog.reviewUnresolved
                        && (sendDialog.reviewUnresolved.state === "unresolved"
                            || sendDialog.reviewUnresolved.state === "executing")
                    text: "Check status again"
                palette.button: "#252b32"
                palette.buttonText: "#e5f7f1"
                    enabled: !!root.backend && !!root.backend.reconcileWalletReview
                    onClicked: root.backend.reconcileWalletReview(
                        Number(sendDialog.reviewUnresolved.requestId))
                }

                Text {
                    objectName: "sendReviewIndeterminate"
                    Layout.fillWidth: true
                    visible: sendDialog.reviewIndeterminateCode.length > 0
                    text: "Unknown outcome · The fee simulation could not be verified as not sent. "
                        + root.unknownOutcomeCodeText(sendDialog.reviewIndeterminateCode)
                        + " This request cannot be reviewed, confirmed, retried or cancelled; check Activity."
                    color: "#e0a458"
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                ColumnLayout {
                    objectName: "sendFeeReviewDetails"
                    visible: sendDialog.feeReview !== null
                    Layout.fillWidth: true
                    spacing: 4

                    Text {
                        objectName: "sendFeeMaximum"
                        Layout.fillWidth: true
                        text: sendDialog.feeReview
                            ? (sendDialog.privateFeeReview
                                ? "Temporary fee reserve (not a maximum) · "
                                : "Enforceable maximum fee · ")
                              + root.formatBaseUnits(sendDialog.feeReview.maxCharge)
                            : ""
                        color: root.primary
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        wrapMode: Text.WrapAnywhere
                    }

                    Text {
                        objectName: "sendFeeTotal"
                        Layout.fillWidth: true
                        visible: text.length > 0
                        text: sendDialog.maximumDebit.length
                            ? (sendDialog.privateFeeReview ? "Amount plus reserve (not a maximum) · "
                                                           : "Maximum debit · ")
                              + root.formatBaseUnits(sendDialog.maximumDebit)
                            : ""
                        color: root.primary
                        font.pixelSize: 13
                        wrapMode: Text.WrapAnywhere
                    }

                    Text {
                        objectName: "sendFeeBalanceWarning"
                        Layout.fillWidth: true
                        visible: sendDialog.maximumDebit.length > 0
                            && root.compareDecimal(root.liveBalanceRaw, sendDialog.maximumDebit) === -1
                        text: "Your balance (" + root.formatBaseUnits(root.liveBalanceRaw)
                            + (sendDialog.privateFeeReview
                               ? ") may not cover the amount plus the reviewed fee reserve."
                               : ") may not cover the amount plus the maximum fee.")
                        color: "#e0a458"
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }

                    Text {
                        objectName: "sendFeePayer"
                        Layout.fillWidth: true
                        text: sendDialog.feeReview
                            ? "Fee paid by " + root.shortAccount(sendDialog.feeReview.payer)
                                + (sendDialog.feeReview.kind === "private"
                                    ? " · privately, from the reserve; any unused part is refunded"
                                    : " · the fee charged cannot exceed the enforceable maximum")
                            : ""
                        color: root.secondary
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                    }
                }

                Text {
                    objectName: "sendConfirmSummary"
                    Layout.fillWidth: true
                    visible: text.length > 0
                    text: sendDialog.confirmationSummary
                    color: root.primary
                    font.pixelSize: 12
                    wrapMode: Text.WrapAnywhere
                }

                Button {
                    objectName: "sendConfirmButton"
                    Layout.fillWidth: true
                    visible: !sendDialog.executeFinished
                    text: !root.submissionEnabled
                        ? "Submission not enabled"
                        : sendDialog.executePending
                            ? "Sending…"
                            : "Confirm and send"
                palette.button: sendDialog.canConfirm ? "#1f5f54" : "#252b32"
                palette.buttonText: "#e5f7f1"
                    enabled: sendDialog.canConfirm
                    onClicked: sendDialog.confirmExecution()
                }

                Text {
                    objectName: "sendConfirmBlocker"
                    Layout.fillWidth: true
                    visible: sendDialog.feeReview !== null && !sendDialog.canConfirm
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

            Text {
                objectName: "sendExecuteOutcomeText"
                Layout.fillWidth: true
                visible: text.length > 0
                text: sendDialog.executeOutcomeText
                color: !sendDialog.executeOutcome ? root.secondary
                    : sendDialog.executeOutcome.state === "indeterminate" ? "#e0a458"
                    : sendDialog.executeOutcome.state === "submitted" ? root.primary
                    : "#ff8b8b"
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            Button {
                objectName: "sendCloseButton"
                Layout.fillWidth: true
                text: sendDialog.executeFinished || !sendDialog.preparedTransaction
                    ? "Close" : "Close · request stays pending"
                enabled: !sendDialog.executePending
            palette.button: "#252b32"
            palette.buttonText: "#e5f7f1"
                onClicked: sendDialog.close()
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
            color: "#151B22"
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

            Repeater {
                model: [
                    {label: "Network", value: root.zoneBinding.network || ""},
                    {label: "Sequencer", value: root.zoneBinding.sequencer || ""},
                    {label: "Zone ID", value: zoneBindDialog.shownZone},
                    {label: "Genesis hash", value: root.zoneBinding.genesisHash || ""},
                    {label: "Channel", value: root.zoneBinding.channelId || ""},
                    {label: "Verified", value: root.zoneBinding.source || ""}
                ]

                ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 2

                    Text {
                        text: modelData.label
                        color: root.secondary
                        font.pixelSize: 10
                    }
                    Text {
                        // Hex values in monospace; prose in the app font.
                        readonly property bool hex: modelData.label !== "Network"
                            && modelData.label !== "Verified"
                        Layout.fillWidth: true
                        wrapMode: hex ? Text.WrapAnywhere : Text.WordWrap
                        text: modelData.value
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
                    ? root.cyan : "#e07a7a"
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

                Button {
                    text: root.backend && root.backend.zoneBindingResult === "zone_bound"
                        ? "Close" : "Cancel"
                    onClicked: zoneBindDialog.close()
                }

                Button {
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
        onClosed: expanded = false
        // Fresh lookup each time: the key is never carried over from an
        // earlier opening or another account.
        onOpened: {
            if (addressKind === "public" && root.backend
                    && root.backend.refreshReceiveInitialKey)
                root.backend.refreshReceiveInitialKey(accountId)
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
        // Canonical upstream text (type byte + commitment, 66 lowercase hex),
        // or "" when not verified for this account.
        readonly property string initialKey:
            initialKeyState && initialKeyState.state === "ready"
                && /^[0-9a-f]{66}$/.test(initialKeyState.initialKey || "")
                ? initialKeyState.initialKey : ""

        background: Rectangle {
            color: "#151B22"
            radius: 16
            border.color: root.line
        }

        ColumnLayout {
            width: parent.width
            spacing: 16

            Text {
                text: "Receive"
                color: root.primary
                font.pixelSize: 22
                font.weight: Font.DemiBold
            }

            Text {
                text: receiveDialog.accountKind + " identifier"
                color: root.secondary
                font.pixelSize: 13
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 46
                    radius: 8
                    color: "#10151B"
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
                                color: "#252B31"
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

                    Button {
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
                        color: "#10151B"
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

                    Button {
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
                    text: "The address identifies this account. A new account that has "
                        + "never received funds also needs this key for its first "
                        + "deposit: the sender's wallet or a bridge deposit names the key, "
                        + "and the network derives this address from it. It is public "
                        + "and cannot spend funds. Funding from another wallet requires a "
                        + "sender that supports initial-key evidence, as the upstream LEZ "
                        + "wallet does."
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
                        ? "Loading the initial public key…"
                        : "The initial public key is unavailable for this account. "
                          + "Share only the address."
                    color: root.secondary
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: 12

                Button {
                    id: receiveInitialKeyCopyButton
                    objectName: "receiveInitialKeyCopyButton"
                    visible: receiveDialog.addressKind === "public"
                    text: "Copy key"
                    implicitWidth: 110
                    implicitHeight: 38

                    enabled: !root.privacyMode
                        && receiveDialog.initialKey.length > 0

                    background: Rectangle {
                        radius: 10
                        color: receiveInitialKeyCopyButton.enabled
                            ? "#164039" : "#252B31"
                        border.color: receiveInitialKeyCopyButton.enabled
                            ? "#329A88" : root.line
                    }

                    contentItem: Text {
                        text: receiveInitialKeyCopyButton.text
                        color: receiveInitialKeyCopyButton.enabled
                            ? root.primary : root.secondary
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }

                    onClicked: {
                        if (!receiveDialog.initialKey.length)
                            return
                        root.copyToClipboard(receiveDialog.initialKey)
                        text = "Key copied"
                    }
                }

                Button {
                    id: receiveCopyButton
                    objectName: "receiveCopyButton"
                    text: "Copy address"
                    implicitWidth: 120
                    implicitHeight: 38

                    enabled: !root.privacyMode
                        && receiveDialog.address.length > 0

                    background: Rectangle {
                        radius: 10
                        color: receiveCopyButton.enabled
                            ? "#164039" : "#252B31"
                        border.color: receiveCopyButton.enabled
                            ? "#329A88" : root.line
                    }

                    contentItem: Text {
                        text: receiveCopyButton.text
                        color: receiveCopyButton.enabled
                            ? root.primary : root.secondary
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }

                    onClicked: {
                        root.copyToClipboard(receiveDialog.address)
                        text = "Copied"
                    }
                }

                Button {
                    id: receiveCloseButton
                    text: "Close"
                    implicitWidth: 110
                    implicitHeight: 38

                    background: Rectangle {
                        radius: 10
                        color: "#252B31"
                        border.color: root.line
                    }

                    contentItem: Text {
                        text: receiveCloseButton.text
                        color: root.primary
                        font.pixelSize: 13
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }

                    onClicked: receiveDialog.close()
                }
            }
        }
    }

    Popup {
        id: accountManager
        objectName: "accountManager"
        palette.window: root.panel
        palette.button: "#18332F"
        palette.buttonText: root.primary
        palette.base: "#10151B"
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
                Button { text: "Done"; onClicked: accountManager.close() }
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
                        color: "#171C22"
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
                                    background: Rectangle { color: "#10151B"; radius: 6; border.color: root.line }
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
                                Button {
                                    text: "Copy"
                                    onClicked: root.copyToClipboard(root.accountAddress(modelData.accountId, modelData.accountKind))
                                }
                                Button {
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
                Button {
                    text: "Create private account"
                    enabled: root.accountControlsEnabled && root.accountsLoaded
                    onClicked: {
                        accountManager.close()
                        root.runOperation("Creating private account…", function() { root.backend.createPrivateAccount() })
                    }
                }
                Button {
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
                color: "#e58b8b"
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
                color: "#16302b"
                border.width: 1
                border.color: "#2d786b"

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
                        border.color: "#31524f"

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
                TextField {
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
                TextField {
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
                TextField {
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
                color: "#e07a7a"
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

                Button {
                    objectName: "recoveryBackButton"
                    visible: recoveryBackup.verifying
                    text: "Back to the phrase"
                    onClicked: recoveryBackup.resetCheck()
                }

                Item { Layout.fillWidth: true }

                Button {
                    objectName: "recoveryWrittenButton"
                    visible: !recoveryBackup.verifying
                    text: "I've written it down"
                    onClicked: {
                        recoveryBackup.pickIndices()
                        recoveryBackup.verifying = true
                    }
                }

                Button {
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
                    color: "#16302b"
                    border.width: 1
                    border.color: "#2d786b"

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
                    color: "#17152a"
                    border.width: 1
                    border.color: "#40365e"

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
                color: "#e58b8b"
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
        color: "#cc0b0d10"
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
                    border.color: "#34414b"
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
        color: "#b0000000"
        z: 50

        Rectangle {
            width: 440
            height: root.approvalIsKeycard && root.approvalExecutable ? 490 : 430
            anchors.centerIn: parent
            radius: 22
            color: "#11161b"
            border.width: 1
            border.color: "#304039"

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 22
                spacing: 12

                Text {
                    text: "Transaction request"
                    color: root.primary
                    font.pixelSize: 19
                    font.weight: Font.DemiBold
                }

                Text {
                    text: root.activeApproval
                        ? (root.activeApproval.moduleName
                            + " / "
                            + root.activeApproval.moduleInstance)
                        : ""
                    color: root.cyan
                    font.pixelSize: 10
                }

                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 90
                    radius: 15
                    color: "#171c22"
                    border.width: 1
                    border.color: root.line

                    Column {
                        anchors.centerIn: parent
                        spacing: 4

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: "Native transfer"
                            color: root.secondary
                            font.pixelSize: 10
                        }

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: root.activeApproval
                                ? root.formatBaseUnits(root.le16ToDecimal(root.activeApproval.amountLe16Hex))
                                : ""
                            color: root.primary
                            font.family: "Monospace"
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: "amount"
                            color: root.secondary
                            font.pixelSize: 9
                        }
                    }
                }

                Text {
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
                    text: root.activeApproval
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

                TextField {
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

                Text {
                    visible: root.approvalError.length > 0
                    Layout.fillWidth: true

                    text: root.approvalError
                    color: "#ff8b8b"
                    font.pixelSize: 9
                    wrapMode: Text.Wrap
                }

                Item {
                    Layout.fillHeight: true
                }

                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 44
                    spacing: 9

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: 13
                        color: "#171c22"
                        border.width: 1
                        border.color: root.line
                        opacity: root.approvalBusy ? 0.5 : 1.0

                        Text {
                            anchors.centerIn: parent
                            text: "Reject"
                            color: root.primary
                            font.pixelSize: 11
                        }

                        MouseArea {
                            anchors.fill: parent
                            enabled: !root.approvalBusy
                            cursorShape: Qt.PointingHandCursor

                            onClicked: {
                                approvalPin.text = ""

                                if (root.activeApproval
                                        && root.backend)
                                    root.backend.rejectTransaction(
                                        root.activeApproval.requestId)
                            }
                        }
                    }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: 13
                        color: "#16302b"
                        border.width: 1
                        border.color: "#2d786b"
                        objectName: "approvalExecuteButton"
                        // Submission is disabled in this preview: approving
                        // would only ever fail, so the control is inert.
                        opacity: root.approvalBusy || !root.approvalExecutable ? 0.4 : 1.0

                        Text {
                            anchors.centerIn: parent
                            text: !root.approvalExecutable
                                ? "Sending disabled"
                                : root.approvalBusy
                                ? "Working…"
                                : root.approvalIsKeycard
                                    ? "Sign & approve"
                                    : "Approve"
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
                                            root.activeApproval.requestId)
                                }
                            }
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: !root.submissionEnabled
                        ? "Sending is disabled in this testnet preview. You can reject the request."
                        : !root.approvalExecutable
                        ? "Field does not execute requests from apps. You can reject the request."
                        : root.approvalIsKeycard
                        ? "PIN is requested only for this hardware signature."
                        : "Approve executes this pending LEZ transaction."
                    color: "#6f7b88"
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
        color: "#E61A1608"
        border.width: 1
        border.color: "#a8863a"

        Text {
            id: experimentalText
            anchors.centerIn: parent
            text: "EXPERIMENTAL · TESTNET ONLY · No real funds\nTrust modules with LEZ Core access and operator capabilities. They can access wallet keys and bypass Field approvals."
            width: Math.max(0, parent.width - 20)
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            color: "#e6c46a"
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

            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 14
            anchors.bottomMargin: 14

            width: 34
            height: 34
            radius: 10

            color:
                privacyMouse.containsMouse
                    ? "#401B2229"
                    : "transparent"

            border.width:
                privacyMouse.containsMouse
                    ? 1
                    : 0

            border.color: "#48545E"

            Canvas {
                id: privacyIcon

                anchors.centerIn: parent

                width: 18
                height: 20

                onPaint: {
                    var ctx = getContext("2d")

                    ctx.clearRect(
                        0,
                        0,
                        width,
                        height)

                    ctx.strokeStyle = "#B8C3CB"
                    ctx.lineWidth = 1.5
                    ctx.lineCap = "round"
                    ctx.lineJoin = "round"

                    // Padlock body.
                    ctx.beginPath()
                    ctx.rect(
                        3.5,
                        9,
                        11,
                        8.5)
                    ctx.stroke()

                    // Small keyhole.
                    ctx.beginPath()
                    ctx.arc(
                        9,
                        12.5,
                        1,
                        0,
                        Math.PI * 2)
                    ctx.stroke()

                    ctx.beginPath()
                    ctx.moveTo(
                        9,
                        13.5)
                    ctx.lineTo(
                        9,
                        15.5)
                    ctx.stroke()

                    // Shackle.
                    ctx.beginPath()

                    if (root.privacyMode) {
                        // Closed lock.
                        ctx.moveTo(
                            5.5,
                            9)

                        ctx.lineTo(
                            5.5,
                            6)

                        ctx.bezierCurveTo(
                            5.5,
                            2.5,
                            12.5,
                            2.5,
                            12.5,
                            6)

                        ctx.lineTo(
                            12.5,
                            9)
                    } else {
                        // Open lock.
                        ctx.moveTo(
                            5.5,
                            9)

                        ctx.lineTo(
                            5.5,
                            6)

                        ctx.bezierCurveTo(
                            5.5,
                            2.5,
                            12.5,
                            2.5,
                            12.5,
                            6)

                        ctx.lineTo(
                            12.5,
                            7)
                    }

                    ctx.stroke()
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

}
