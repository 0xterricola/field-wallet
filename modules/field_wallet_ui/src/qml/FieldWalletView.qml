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

    // Self-contained Field palette; it does not change Basecamp's theme.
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
        // Names used by earlier main code.
        readonly property color raised: surfaceRaised
        readonly property color interactive: borderInteractive
        readonly property color secondary: textSecondary
        readonly property color violet: "#9c7cff"
    }

    // Menus draw their own dark states: host Qt styles must never supply a
    // light hover fill. Keyboard focus adds a cyan ring.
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
        hoverEnabled: true
        leftPadding: entry.checkable ? 32 : 12
        rightPadding: 12
        topPadding: 10
        bottomPadding: 10
        // Long labels (account names) wrap instead of eliding in menus, so
        // the full name is always readable there.
        property bool wrapLabel: false
        Accessible.name: text
        background: Rectangle {
            implicitHeight: 36
            radius: 6
            color: !entry.enabled ? "transparent"
                : entry.down ? fieldTheme.pressed
                : entry.highlighted || entry.hovered || entry.activeFocus
                    ? fieldTheme.hover : "transparent"
            // Menus focus items by keyboard with varying reasons; activeFocus
            // is the reliable cue for the ring.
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

    // Dashboard action: Field's dark fill, hover and press states, and a cyan
    // ring for keyboard focus. Space and Return activate it.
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

    component DashboardActionTile: Button {
        id: tile
        property bool primaryAction: false
        property string labelObjectName: ""
        hoverEnabled: true
        focusPolicy: Qt.StrongFocus
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        Layout.preferredWidth: 1
        Layout.fillHeight: true
        padding: 4
        opacity: enabled ? 1 : 0.4
        Accessible.name: text
        Keys.onReturnPressed: if (enabled) clicked()
        Keys.onEnterPressed: if (enabled) clicked()
        background: Rectangle {
            radius: 15
            color: tile.primaryAction
                ? (tile.down ? "#1E544A" : tile.hovered ? "#1B4A41" : "#164039")
                : (tile.down ? fieldTheme.selection : tile.hovered ? fieldTheme.hover : "#C9171C22")
            border.width: tile.visualFocus ? 2 : 1
            border.color: tile.visualFocus ? root.cyan
                : tile.primaryAction ? fieldTheme.focus : root.line
        }
        contentItem: Text {
            objectName: tile.labelObjectName
            text: tile.text
            textFormat: Text.PlainText
            color: tile.enabled ? root.primary : root.secondary
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            font.pixelSize: 14
            font.weight: Font.DemiBold
        }
    }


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

    // Main's discovery notice, still used outside onboarding.
    readonly property string walletDiscoveryNotice:
        walletDiscoveryState === "error"
            ? "Field could not check this profile's wallets safely, so it will not "
              + "create one now. Restart Field Wallet to check again."
            : !discoveryReady
                ? "Checking this profile's wallets…"
                : sharedWalletState === "incomplete"
                    ? "This profile's shared LEZ wallet is incomplete (an earlier setup "
                      + "did not finish). Field leaves its files as they are and will not "
                      + "create another shared wallet over them."
                    : ""
    function isPreferredWallet(wallet) {
        return discoveryReady && preferredWalletKey.length > 0
            && !!wallet && wallet.walletKey === preferredWalletKey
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
    readonly property bool approvalIsTestimonial:
        !!activeApproval && activeApproval.type === "testimonial_review"
    readonly property var connectionRequests:
        parseSavedWallets(backend && backend.connectionRequestsJson
            ? backend.connectionRequestsJson : "[]")
    readonly property var activeConnection:
        connectionRequests.length > 0 ? connectionRequests[0] : null
    readonly property var testimonialSource: {
        if (!backend || !backend.testimonialSourceJson) return null
        try { return JSON.parse(backend.testimonialSourceJson) }
        catch (e) { return null }
    }
    property string selectedConnectionAccount: ""

    // Connected Apps: the core's view of apps holding grants in the active
    // wallet and verified zone. Disconnecting revokes all of an app's grants
    // there; it never grants anything.
    property bool connectedAppsOpen: false
    property string confirmDisconnectKey: ""
    readonly property var connectedApps: {
        if (!backend || !backend.connectedAppsJson)
            return null
        try {
            var view = JSON.parse(backend.connectedAppsJson)
            return view && Array.isArray(view.apps) ? view : null
        } catch (e) {
            return null
        }
    }

    // Pending app connection requests, shown on the wallet menu (candidate).
    readonly property string connectionPendingSuffix:
        !privacyMode && connectionRequests.length > 0
            ? " (" + connectionRequests.length + ")" : ""

    function openConnectedApps() {
        walletMenu.close()
        confirmDisconnectKey = ""
        connectedAppsOpen = true
        if (backend && backend.refreshConnectedApps)
            backend.refreshConnectedApps()
    }

    function connectedAppKey(app) {
        return app.moduleName + "\u0000" + app.moduleInstance
    }

    function connectedAppLabel(app) {
        return app.moduleInstance.length
            ? app.moduleName + " (" + app.moduleInstance + ")" : app.moduleName
    }

    function capabilityLabel(name) {
        switch (name) {
        case "account.identity.read": return "See the account address"
        case "account.balance.read": return "See the account balance"
        case "transaction.propose": return "Propose transfers for review"
        case "public_program.propose": return "Propose Testimonial posts for review"
        }
        return name
    }
    property string lastConnectionRequestId: ""
    onActiveConnectionChanged: {
        var id = activeConnection ? String(activeConnection.requestId) : ""
        if (id !== lastConnectionRequestId) {
            selectedConnectionAccount = ""
            lastConnectionRequestId = id
        }
    }
    function verifyVisibleTestimonial() {
        if (!approvalIsTestimonial || !backend || backend.testimonialSourceBusy)
            return
        var id = Number(activeApproval.requestId)
        if (!testimonialSource || Number(testimonialSource.requestId) !== id)
            backend.verifyTestimonialSource(id)
    }
    onActiveApprovalChanged: Qt.callLater(root.verifyVisibleTestimonial)
    onApprovalIsTestimonialChanged: Qt.callLater(root.verifyVisibleTestimonial)

    // As in the candidate, an app request opens only from Requests, and the
    // review closes if the request changes in any way while it is open.
    property string openedProviderApprovalKey: ""
    readonly property string providerApprovalKey:
        activeApproval ? JSON.stringify(activeApproval) : ""
    readonly property bool approvalVisible:
        walletState === "open"
        && !privacyMode
        && providerApprovalKey.length > 0
        && openedProviderApprovalKey === providerApprovalKey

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

    // LEZ account addresses are Base58-encoded 32-byte identifiers.
    // Keep the backend and approval identity in lowercase hexadecimal.
    readonly property string base58Alphabet:
        "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz"

    // Canonical Base58 address of a public account identifier.
    function publicAddress(accountId) {
        return base58FromAccountHex(accountId) || (accountId || "")
    }


    // Account identifiers show and copy as canonical Base58 (display only).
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

    // Native amounts. The candidate follows the official LEZ Wallet
    // (logos-execution-zone-wallet-ui src/qml/Units.js): one token is 10^9
    // base units under the placeholder symbol "TestToken". Main showed exact
    // base units labelled "LEZ". Both are kept: nativeAmountStyle selects
    // ("tokens" = candidate, the default; "base_units" = main).
    property string nativeAmountStyle: "tokens"
    readonly property int tokenDecimals: 9
    readonly property string tokenSymbol: nativeAmountStyle === "tokens" ? "TestToken" : "base units"
    function formatTokenPlain(value) {
        if (!isDecimalString(value))
            return "—"
        if (nativeAmountStyle === "base_units")
            return groupDigits(value)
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
    // Fungible tokens (read-only). A balance is shown only for a verified
    // token program and an initialized holding, so "0" is a verified zero;
    // every other state shows a reason and never a number. Tokens tracked in
    // another zone are dropped here.
    readonly property var trackedTokens: {
        if (!root.backend || !root.backend.trackedAssetsJson)
            return []
        try {
            var items = JSON.parse(root.backend.trackedAssetsJson)
            return Array.isArray(items)
                ? items.filter(function(item) { return item.state !== "other_zone" })
                : []
        } catch (error) {
            return []
        }
    }

    function refreshTokens() {
        if (root.backend && root.backend.refreshTrackedAssets &&
            root.liveAccountKind === "public")
            root.backend.refreshTrackedAssets()
    }

    function accountIdFromAddress(text) {
        var value = typeof text === "string" ? text.trim() : ""
        if (value.indexOf("Public/") === 0)
            return accountHexFromBase58(value.substring(7))
        if (value.length === 64)
            return /^[0-9a-fA-F]{64}$/.test(value) ? value.toLowerCase() : ""
        return accountHexFromBase58(value)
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
            connectedAppsOpen = false
            accountMenu.close()
            walletMenu.close()
            accountManager.close()
            // Keyboard focus leaves the hidden controls for the toggle.
            privacyButton.forceActiveFocus(Qt.OtherFocusReason)
        }
    }

    onStoragePathChanged: {
        accountMenu.close()
        walletMenu.close()
        accountManager.close()
    }

    function refreshWallet() {
        if (backend)
            backend.refreshWallet()
    }

    function refreshApprovals() {
        if (backend && !backend.approvalBusy)
            backend.refreshApprovals()
        if (backend && !backend.connectionBusy)
            backend.refreshConnections()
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

    // Saved, not yet submitted wallet requests of the selected account.
    readonly property int pendingRequestCount: {
        var account = liveAccountId.toLowerCase()
        if (!account.length)
            return 0
        var n = 0
        for (var i = 0; i < activityEntries.length; ++i) {
            var entry = activityEntries[i]
            if (entry && entry.outcome === "pending"
                    && String(entry.accountId).toLowerCase() === account)
                n++
        }
        return n
    }

    function openSendDialog() {
        if (!liveAccountId.length)
            return
        sendDialog.accountId = liveAccountId
        sendDialog.accountKind = liveAccountKind
        sendDialog.open()
        if (backend)
            backend.refreshPendingWalletTransactions()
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
        case "rejected": return "Rejected"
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
    // No floating point: LEZ amounts are u128 and exceed 2^53. Upstream
    // defines no decimal scale for the native token, so amounts are shown as
    // grouped integers in base units rather than converted to a guessed unit.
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

    // Amount with its unit, in the selected native amount style.
    function formatBaseUnits(value) {
        return isDecimalString(value) ? formatTokenPlain(value) + " " + tokenSymbol : "—"
    }

    // Amount text typed by the user -> base-unit digits, exact; "" for
    // malformed input. "tokens": up to tokenDecimals fractional digits
    // (refused, never truncated). "base_units": whole base units only.
    function tokensToBaseUnits(text) {
        var t = typeof text === "string" ? text.trim() : ""
        if (nativeAmountStyle === "base_units")
            return /^[0-9]+$/.test(t) ? t : ""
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
                      root.formatBaseUnits(observation.receipt.chargedFee)

            if (transfer.feePayerOwned === true)
                fee += " (wallet payer)"
            else if (transfer.feePayerOwned === false)
                fee += " (external payer)"

            return label + " · " + root.formatBaseUnits(transfer.rawAmount) + "\n" +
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
    // Shielding needs its own explicit capability on top of submission.
    readonly property bool shieldingSubmissionEnabled:
        submissionEnabled &&
        !!(backend && backend.walletShieldingAvailable === true)
    // Owned private -> owned private, and deshielding (owned private -> owned
    // public), each need their own explicit capability on top of submission.
    readonly property bool privateTransferSubmissionEnabled:
        submissionEnabled &&
        !!(backend && backend.walletPrivateTransferAvailable === true)
    readonly property bool deshieldingSubmissionEnabled:
        submissionEnabled &&
        !!(backend && backend.walletDeshieldingAvailable === true)
    readonly property string executionBlocker:
        backend && backend.walletExecutionBlocker
            ? backend.walletExecutionBlocker : "submission_disabled"

    // Plain explanation for a core refusal, fee-preview refusal or
    // execution blocker code. The code is kept for support.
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
        case "fee_policy_unapproved":
            text = "Sending stays off: this build has no fee review for this route."; break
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
        case "fee_review_changed":
        case "fee_exceeds_review":
        case "fee_kind_changed":
        case "fee_tip_changed":
        case "fee_payer_changed":
        case "fee_refund_changed":
        case "fee_gas_limit_changed":
            text = "The fee changed since your review. Nothing was sent. Review the fee again."; break
        case "fee_state_regressed":
            text = "The network's fee data is older than your review, so the fee could not be confirmed as current. Nothing was sent. Review the fee again."; break
        case "fee_review_cap_below_reserve":
            text = "The network fee is now above the maximum fee you approved. Nothing was sent. Review the fee again to see and approve the current fee."; break
        case "insufficient_balance_for_fee":
        case "fee_review_insufficient_funds":
        case "fee_review_payer_cannot_fund":
            text = "Your balance does not cover the amount plus the maximum fee. Nothing was sent."; break
        case "balance_unavailable":
            text = "Your balance could not be read, so nothing was sent."; break
        case "amount_overflow":
            text = "The amount plus the maximum fee is too large. Nothing was sent."; break
        case "fee_preview_route_unsupported":
            text = "Fee previews are only available for public transfers from a public account."; break
        case "fee_kind_unsupported":
        case "fee_tip_unsupported":
        case "fee_payer_mismatch":
            text = "LEZ proposed a fee this wallet does not accept: only a public, zero-tip fee paid by your account. Nothing was sent."; break
        case "fee_state_height_unavailable":
        case "fee_reserve_inconsistent":
        case "fee_invalid":
        case "fee_missing":
        case "fee_review_invalid_fee":
        case "fee_review_missing_fee":
        case "fee_review_invalid_payload":
        case "fee_review_missing_report":
            text = "LEZ returned an incomplete or inconsistent fee. Nothing was sent."; break
        case "public_review_requires_user_maximum":
            text = "Public sends are reviewed with a maximum fee you choose; nothing is simulated or signed before you confirm."; break
        case "fee_maximum_invalid":
            text = root.nativeAmountStyle === "tokens"
                ? "Enter the maximum fee you approve in " + root.tokenSymbol + ", greater than zero, with at most " + root.tokenDecimals + " decimal places."
                : "Enter the maximum fee you approve as a whole number of base units greater than zero."; break
        case "approved_maximum_required":
        case "approved_maximum_mismatch":
            text = "The maximum fee you approved does not match this request's review. Nothing was sent. Review the fee again."; break
        case "fee_state_unavailable":
            text = "The network fee state could not be read. Nothing was signed or sent. Try reviewing again later."; break
        case "fee_review_would_revert":
            text = "The simulation shows this transfer would fail. Nothing was sent."; break
        case "fee_review_public_actor_not_admitted":
            text = "The simulation shows that a public account in this transfer has not been admitted on chain, so it would fail. Nothing was sent."; break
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
            text = "Only public transfers prepared and signed by this wallet can be sent."; break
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
        case "wallet_context_changed":
            text = "The wallet or network changed since this list was shown. Nothing was changed; review the list again."; break
        case "app_not_connected":
            text = "This app is no longer connected."; break
        case "permission_revocation_not_saved":
            text = "The disconnect could not be saved. All app access is blocked until Field Wallet restarts; disconnect the app again after restarting."; break
        case "permission_update_failed":
            text = "App access could not be updated. Nothing was changed."; break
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
    // public-to-public transfers can ever be executed, and only while
    // submission is enabled. Provider (dApp) approvals, Keycard signing and
    // private routes are never offered as executable.
    // Wallet-owned, software-signed sends from a public account, or from a
    // private account to another of this wallet's own accounts (the route is
    // then checked on the prepared request). Provider requests never execute.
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
        function onAccountIdChanged() {
            Qt.callLater(root.refreshActivity)
            Qt.callLater(root.refreshTokens)
        }
        function onAccountsLoadedChanged() { Qt.callLater(root.refreshTokens) }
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
            if (sendDialog.visible)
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

    readonly property color secondary: fieldTheme.secondary

    readonly property color cyan: fieldTheme.accent
    readonly property color violet: fieldTheme.violet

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
                text: "Wallet · " + root.currentWalletLabel + root.connectionPendingSuffix + "  ▾"
                Accessible.name: text + (root.connectionPendingSuffix.length
                    ? " · Pending app connections" + root.connectionPendingSuffix : "")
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
                        text: "Connected apps" + root.connectionPendingSuffix
                        enabled: !root.privacyMode && root.walletState === "open"
                        onTriggered: root.openConnectedApps()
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
                    enabled: !!root.activeApproval && !root.approvalVisible
                    // Teal with a dot only while a request waits; gray otherwise.
                    primaryAction: enabled
                    text: "Requests"
                    Accessible.name: enabled ? "Requests: pending app request" : "Requests: none pending"
                    onClicked: {
                        if (root.backend && root.backend.clearProviderReview)
                            root.backend.clearProviderReview()
                        root.openedProviderApprovalKey = root.providerApprovalKey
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
                            visible: root.liveAccountKind === "public"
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

                        // Tokens tracked in another zone are not listed.
                        model: root.liveAccountKind === "public" ? root.trackedTokens : []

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
                                                || modelData.state === "checking"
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
                                + ". It may have been sent: do not send it again."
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
                        clip: true
                        spacing: 8
                        // Always laid out (zero high when empty), so new rows
                        // never wait for a relayout to get their width.
                        // Bounded: about four requests, then it scrolls.
                        // A floor while rows exist lets the view create them
                        // before contentHeight is known.
                        Layout.preferredHeight: count > 0 ? Math.min(232, Math.max(64, contentHeight)) : 0
                        model: root.activityEntries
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
                                    objectName: "walletOpen_" + (walletCard.modelData.walletId || "")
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
        id: tokenDialog
        objectName: "tokenDiscoveryDialog"
        modal: true
        focus: true
        anchors.centerIn: parent
        width: Math.min(520, root.width - 40)
        padding: 24
        closePolicy: Popup.CloseOnEscape

        property string accountId: ""
        readonly property var result: {
            if (!root.backend || !root.backend.tokenDiscoveryJson)
                return null
            try {
                var value = JSON.parse(root.backend.tokenDiscoveryJson)
                return value && typeof value === "object" ? value : null
            } catch (error) {
                return null
            }
        }
        readonly property string definitionId: root.accountIdFromAddress(tokenDefinitionField.text)

        onOpened: {
            tokenDefinitionField.text = ""
            if (root.backend && root.backend.clearTokenDiscovery)
                root.backend.clearTokenDiscovery()
            tokenDefinitionField.forceActiveFocus()
        }
        onClosed: {
            if (root.backend && root.backend.clearTokenDiscovery)
                root.backend.clearTokenDiscovery()
        }

        function resultText() {
            var r = result
            if (!r)
                return ""
            if (r.state === "checking")
                return "Checking the token on the verified zone..."
            if (r.state === "unable_to_verify")
                return "Could not verify this token (" + (r.code || "unknown") + ")."
            if (r.state !== "ready")
                return ""
            var lines = [(r.name || "Unnamed token") + ", supply " + root.groupDigits(r.totalSupplyRaw) + " raw units"]
            if (!r.programVerified)
                lines.push("The token program is not on this wallet's trusted list; its balance will not be shown.")
            else if (r.holdingStatus === "initialized")
                lines.push("Balance: " + root.groupDigits(r.balanceRaw) + " raw units")
            else if (r.holdingStatus === "not_initialized")
                lines.push("This account has no holding for this token.")
            else
                lines.push("This account's holding could not be verified.")
            lines.push("Token sends are not available in this release.")
            return lines.join("\n")
        }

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
                text: "Add token"
                color: root.primary
                font.pixelSize: 19
                font.weight: Font.DemiBold
            }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: root.secondary
                font.pixelSize: 13
                text: "Enter the token definition address. Field reads it from the verified zone for "
                    + root.shortAccount(tokenDialog.accountId) + "."
            }
            TextField {
                id: tokenDefinitionField
                objectName: "tokenDefinitionField"
                Layout.fillWidth: true
                placeholderText: "Token definition address"
                onAccepted: if (checkTokenButton.enabled) checkTokenButton.clicked()
            }
            Text {
                objectName: "tokenDiscoveryResultText"
                Layout.fillWidth: true
                visible: text.length > 0
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                color: root.primary
                font.pixelSize: 13
                text: tokenDialog.resultText()
            }
            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                Button {
                    text: "Cancel"
                    onClicked: tokenDialog.close()
                }
                Button {
                    id: checkTokenButton
                    objectName: "checkTokenButton"
                    text: "Check"
                    enabled: tokenDialog.definitionId.length === 64 &&
                        !(tokenDialog.result && tokenDialog.result.state === "checking")
                    onClicked: root.backend.discoverToken(
                        tokenDialog.accountId, tokenDialog.definitionId)
                }
                Button {
                    objectName: "trackDiscoveredTokenButton"
                    text: "Track"
                    enabled: !!tokenDialog.result &&
                        tokenDialog.result.state === "ready" &&
                        tokenDialog.result.definitionId === tokenDialog.definitionId
                    onClicked: {
                        root.backend.trackDiscoveredToken()
                        tokenDialog.close()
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
                Button {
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
                Button {
                    text: "Cancel"
                    onClicked: pendingBackupDialog.close()
                }
                Button {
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

            TextField {
                id: unlockPassword
                objectName: "unlockPassword"
                Layout.fillWidth: true
                placeholderText: "Wallet password"
                echoMode: TextInput.Password
                selectByMouse: false
                enabled: !unlockWalletDialog.pending
                onAccepted: unlockWalletDialog.submit()
            }

            Button {
                id: unlockWalletButton
                objectName: "unlockWalletButton"
                Layout.fillWidth: true
                text: unlockWalletDialog.pending ? "Unlocking…" : "Open wallet"
                enabled: !unlockWalletDialog.pending && !root.operationPending
                onClicked: unlockWalletDialog.submit()
            }

            Button {
                objectName: "unlockCancelButton"
                Layout.fillWidth: true
                text: "Back to wallet setup"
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
                        + cancelPendingDialog.request.destinationAccountId
                        + "\n\nAmount (raw LE16):\n"
                        + cancelPendingDialog.request.amountLe16Hex
                    : ""
                color: root.secondary
                font.pixelSize: 12
                wrapMode: Text.WrapAnywhere
            }

            Text {
                Layout.fillWidth: true
                text: "This permanently rejects the pending request. "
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
                    + " It cannot be reviewed, confirmed or cancelled until they show nothing was sent."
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
                    && result.destinationAccountId === sendDialog.recipientAccountId
                    ? result : null
            } catch (error) {
                return null
            }
        }


        // Fee review for the prepared request (gate 4). Public Send: the
        // maximum the user approves, checked without signing or a dry run.
        // Shielding and the private-sender routes: the unsigned dry-run
        // preview. Nothing is broadcast.
        readonly property var feeReview: {
            if (!preparedTransaction || !root.backend
                    || !root.backend.sendFeeReviewJson)
                return null
            try {
                var review = JSON.parse(root.backend.sendFeeReviewJson)
                if (review.requestId !== preparedTransaction.requestId)
                    return null
                // A Public Send review is the user's own maximum, reviewed
                // without signing. Editing the maximum voids it.
                if (preparedTransaction.kind === "public_native_transfer")
                    return review.estimateUnavailable === true
                        && review.limitChosenBy === "user"
                        && review.tip === "0"
                        && review.maxCharge === maximumFeeValue
                        ? review : null
                return review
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

        // Exact: amount from the prepared request plus the reviewed maximum fee.
        readonly property string maximumDebit:
            feeReview && preparedTransaction && preparedTransaction.amountLe16Hex
                ? root.addDecimal(root.le16ToDecimal(preparedTransaction.amountLe16Hex),
                                  feeReview.maxCharge)
                : ""

        // Fee review rows: display only. They read the same review the
        // confirmation gate uses and never change it. A value the review does
        // not carry is shown as not available, never as zero.
        function feeAmountText(value) {
            return root.isDecimalString(value) ? root.formatBaseUnits(value) : "Not available"
        }

        // A reserve is never shown as a limit: the core marks private-sender
        // reviews chargeIsMaximum false.
        readonly property bool feeIsReserve:
            feeReview !== null
            && (feeReview.kind === "private" || feeReview.chargeIsMaximum === false)
        readonly property bool feeIsLimit:
            feeReview !== null && !feeIsReserve && feeReview.kind === "public"

        readonly property var feeRows: {
            // After a final outcome (submitted, rejected or unknown) the
            // reviewed terms are no longer shown, so nothing suggests what was
            // charged.
            if (!feeReview || !preparedTransaction || executeFinished)
                return []
            var amount = root.isDecimalString(root.le16ToDecimal(preparedTransaction.amountLe16Hex || ""))
                ? root.le16ToDecimal(preparedTransaction.amountLe16Hex) : ""
            var debit = root.addDecimal(amount, feeReview.maxCharge)
            var payer = typeof feeReview.payer === "string" && feeReview.payer.length
                ? root.shortAccount(feeReview.payer)
                    + (feeReview.payer.toLowerCase() === accountId.toLowerCase() ? " · this account" : "")
                : "Not available"
            if (feeIsLimit)
                return [
                    {key: "estimate", label: "Estimated network fee",
                     value: feeReview.estimateUnavailable === true
                         ? "Not available" : feeAmountText(feeReview.feeAtHead),
                     note: feeReview.estimateUnavailable === true
                         ? "LEZ can only estimate this fee by signing; nothing is signed until you confirm."
                         : "At the current chain state."},
                    {key: "limit", label: "Fee limit (enforced)",
                     value: feeAmountText(feeReview.maxCharge),
                     note: "The fee charged can never exceed this. If the network needs more, nothing is sent."},
                    {key: "payer", label: "Fee payer", value: payer, note: ""},
                    {key: "debit", label: "Maximum total debit",
                     value: debit.length ? root.formatBaseUnits(debit) : "Not available",
                     note: "Amount plus the fee limit."}
                ]
            if (feeIsReserve)
                return [
                    {key: "estimate", label: "Estimated network fee",
                     value: feeAmountText(feeReview.feeAtHead),
                     note: "At the current chain state; not a quote."},
                    {key: "reserve", label: "Fee reserve (not a limit)",
                     value: feeAmountText(feeReview.maxCharge),
                     note: "The fee is recalculated at submission and could be higher. If it needs a larger "
                         + "reserve, nothing is sent; any unused reserve returns to this account privately."},
                    {key: "payer", label: "Fee payer", value: payer, note: ""},
                    {key: "debit", label: "Amount plus reserve (not a maximum)",
                     value: debit.length ? root.formatBaseUnits(debit) : "Not available",
                     note: ""}
                ]
            return [
                {key: "terms", label: "Fee terms", value: "Not available",
                 note: "This review does not say whether the fee is limited, so no limit is shown."}
            ]
        }

        // Every value shown before confirmation; empty until a valid review
        // for the prepared request exists.
        readonly property string confirmationSummary: {
            if (!feeReview || !preparedTransaction || !maximumDebit.length)
                return ""
            // A private sender pays a fee reserve inside the proof. It is not
            // a maximum: LEZ re-prices it at submission and returns any
            // surplus to the sender privately.
            if (privateSenderRoute)
                return (preparedTransaction.kind === "private_to_owned_private_native_transfer"
                        ? "Route · Private transfer to your own private account"
                        : "Route · Deshield to your own public account")
                    + "\nRecipient · " + preparedTransaction.destinationAccountId
                    + "\nAmount · " + root.formatBaseUnits(
                        root.le16ToDecimal(preparedTransaction.amountLe16Hex))
                    + "\nNetwork · " + root.sendNetworkLabel
                    + "\nEstimated fee · " + root.formatBaseUnits(feeReview.feeAtHead)
                    + "\nReviewed fee reserve · " + root.formatBaseUnits(feeReview.maxCharge)
                    + "\nThe reserve is not a maximum: it is re-priced when sent, and"
                    + " any surplus returns to this account privately. Field sends"
                    + " nothing if the final check needs a larger reserve."
                    + "\nAmount plus reviewed reserve · " + root.formatBaseUnits(maximumDebit)
            return (preparedTransaction.kind === "public_to_owned_private_native_transfer"
                    ? "Route · Shield to your own private account\n" : "")
                + "Recipient · " + preparedTransaction.destinationAccountId
                + "\nAmount · " + root.formatBaseUnits(
                    root.le16ToDecimal(preparedTransaction.amountLe16Hex))
                + "\nNetwork · " + root.sendNetworkLabel
                + (feeReview.estimateUnavailable === true
                    ? "\nNetwork fee estimate unavailable"
                        + "\nMaximum fee you approve · " + root.formatBaseUnits(feeReview.maxCharge)
                    : "\nEstimated fee · " + root.formatBaseUnits(feeReview.feeAtHead)
                        + "\nMaximum fee · " + root.formatBaseUnits(feeReview.maxCharge))
                + "\nTotal maximum debit · " + root.formatBaseUnits(maximumDebit)
        }

        // Explicit confirmation is offered only for a wallet-owned,
        // software-signed public transfer, or shielding into an owned private
        // account while the core reports that capability, with a valid
        // review of this exact request and both execution gates open.
        readonly property bool canConfirm:
            !!root.backend
            && root.executionRouteSupported(
                "wallet", accountKind,
                preparedTransaction ? preparedTransaction.signingSource : "")
            && preparedTransaction !== null
            && preparedTransaction.kind === expectedTransferKind
            && ((accountKind === "public"
                 && (preparedTransaction.kind === "public_native_transfer"
                     || (preparedTransaction.kind === "public_to_owned_private_native_transfer"
                         && root.shieldingSubmissionEnabled))
                 && feeReview !== null
                 && feeReview.kind === "public")
                || (accountKind === "private"
                    && ((preparedTransaction.kind === "private_to_owned_private_native_transfer"
                         && root.privateTransferSubmissionEnabled)
                        || (preparedTransaction.kind === "private_to_public_native_transfer"
                            && root.deshieldingSubmissionEnabled))
                    && feeReview !== null
                    && feeReview.kind === "private"
                    && feeReview.chargeIsMaximum === false))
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
            case "rejected":
                return "Rejected · Request " + o.requestId + ". " + root.executionCodeText(o.code)
            case "indeterminate":
                return "Unknown outcome · Request " + o.requestId + ". "
                    + "Do not resend. Check Activity. This request cannot be retried or cancelled."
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

        readonly property string recipientAccountId:
            root.accountIdFromAddress(sendRecipient.text)
        readonly property bool recipientValid:
            recipientAccountId.length === 64 &&
            (!ownedPrivateRecipient || /^[0-9a-fA-F]{64}$/.test(sendRecipient.text.trim())) &&
            // A private account sends only to this wallet's own accounts.
            (accountKind !== "private" || ownedPrivateRecipient || ownedPublicRecipient)

        // One of this wallet's own public accounts: from a private account,
        // sending to it is deshielding.
        readonly property bool ownedPublicRecipient: {
            if (recipientAccountId.length !== 64 || !root.backend || !root.backend.accountsJson)
                return false
            var recipient = recipientAccountId
            try {
                var accounts = JSON.parse(root.backend.accountsJson)
                return Array.isArray(accounts) && accounts.some(function(account) {
                    return String(account.accountId).toLowerCase() === recipient
                        && account.accountKind === "public"
                })
            } catch (error) {
                return false
            }
        }

        readonly property bool privateSenderRoute:
            !!preparedTransaction
            && (preparedTransaction.kind === "private_to_owned_private_native_transfer"
                || preparedTransaction.kind === "private_to_public_native_transfer")

        // One of this wallet's own private accounts, by the loaded account
        // inventory. Sending to it is shielding; the core re-checks it.
        readonly property bool ownedPrivateRecipient: {
            if (recipientAccountId.length !== 64 || !root.backend || !root.backend.accountsJson)
                return false
            var recipient = recipientAccountId
            try {
                var accounts = JSON.parse(root.backend.accountsJson)
                return Array.isArray(accounts) && accounts.some(function(account) {
                    return String(account.accountId).toLowerCase() === recipient
                        && account.accountKind === "private"
                })
            } catch (error) {
                return false
            }
        }

        // The route the prepared request must have, as the core names it.
        // From a private account only this wallet's own accounts are routes.
        readonly property string expectedTransferKind:
            accountKind === "private"
                ? (ownedPrivateRecipient ? "private_to_owned_private_native_transfer"
                   : ownedPublicRecipient ? "private_to_public_native_transfer" : "")
                : (ownedPrivateRecipient ? "public_to_owned_private_native_transfer"
                   : "public_native_transfer")

        readonly property bool publicSend:
            expectedTransferKind === "public_native_transfer"

        // Canonical maximum fee the user approves, or "" when invalid.
        readonly property string maximumFeeValue: {
            // Entered in the selected native amount style.
            var value = root.tokensToBaseUnits(sendMaxFee.text)
            if (!/^[1-9][0-9]*$/.test(value))
                return ""
            var maximum = "340282366920938463463374607431768211455"
            if (value.length > maximum.length
                    || (value.length === maximum.length && value > maximum))
                return ""
            return value
        }

        // The amount in base units, entered in the selected native amount
        // style ("" when malformed).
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
            sendMaxFee.text = ""
        }

        background: Rectangle {
            color: fieldTheme.dialog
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
                text: sendDialog.accountId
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
                                + "\nTo: " + modelData.destinationAccountId
                                + "\nAmount (raw LE16): "
                                + modelData.amountLe16Hex
                        }

                        Button {
                            objectName: "resumePendingButton"
                            text: modelData.kind === "public_to_owned_private_native_transfer"
                                ? "Review shielding"
                                : modelData.kind === "private_to_owned_private_native_transfer"
                                    ? "Review private transfer"
                                    : modelData.kind === "private_to_public_native_transfer"
                                        ? "Review deshielding" : "Review and confirm"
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
                                sendRecipient.text = modelData.destinationAccountId
                                sendAmount.text = root.baseUnitsToTokenText(root.le16ToDecimal(modelData.amountLe16Hex))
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
                    placeholderText: "Recipient public address or 64-character identifier"
                    selectByMouse: true
                    maximumLength: 64
                    color: root.primary
                    placeholderTextColor: root.secondary
                    background: Rectangle {
                        color: fieldTheme.inset
                        radius: 9
                        border.color: sendRecipient.activeFocus
                            ? fieldTheme.focus : root.line
                    }
                }

                TextField {
                    id: sendAmount
                    objectName: "sendAmountField"
                    Layout.fillWidth: true
                    placeholderText: root.nativeAmountStyle === "tokens"
                        ? "Amount (" + root.tokenSymbol + ")"
                        : "Native amount (integer base units)"
                    selectByMouse: true
                    color: root.primary
                    placeholderTextColor: root.secondary
                    background: Rectangle {
                        color: fieldTheme.inset
                        radius: 9
                        border.color: sendAmount.activeFocus
                            ? fieldTheme.focus : root.line
                    }
                }

                Text {
                    objectName: "sendAmountPreview"
                    Layout.fillWidth: true
                    visible: root.isDecimalString(sendDialog.amountBaseUnits)
                    text: root.nativeAmountStyle === "tokens"
                        ? "= " + root.groupDigits(sendDialog.amountBaseUnits) + " base units"
                        : "= " + root.formatBaseUnits(sendDialog.amountBaseUnits)
                    color: root.secondary
                    font.pixelSize: 11
                }

                Text {
                    objectName: "sendPublicRecipientGuidance"
                    Layout.fillWidth: true
                    visible: sendDialog.recipientValid && !sendDialog.ownedPrivateRecipient
                        && sendDialog.accountKind !== "private"
                    text: "Address format checked only. Confirm it with the recipient before sending."
                    color: root.secondary
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }

                Text {
                    objectName: "sendPrivateSourceNotice"
                    Layout.fillWidth: true
                    visible: sendDialog.accountKind === "private"
                    text: !sendDialog.ownedPrivateRecipient && !sendDialog.ownedPublicRecipient
                        ? "From a private account you can send only to another of this wallet's own accounts."
                        : sendDialog.ownedPrivateRecipient
                            ? (root.privateTransferSubmissionEnabled
                                ? "Private transfer to your own private account. Review the fee reserve before confirming."
                                : "Private transfer to your own private account. Fee preview only; private transfers are not enabled in this build.")
                            : (root.deshieldingSubmissionEnabled
                                ? "Deshield into your own public account. Review the fee reserve before confirming."
                                : "Deshield into your own public account. Fee preview only; deshielding is not enabled in this build.")
                    color: root.violet
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }

                Text {
                    objectName: "sendShieldingNotice"
                    Layout.fillWidth: true
                    visible: sendDialog.accountKind !== "private"
                        && sendDialog.ownedPrivateRecipient && sendDialog.recipientValid
                    text: root.shieldingSubmissionEnabled
                        ? "Shield funds into your own private account. Review the fee before confirming."
                        : "Shield funds into your own private account. Fee preview only; shielding submission is not enabled in this build."
                    color: root.violet
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }

                Text {
                    Layout.fillWidth: true
                    visible: sendRecipient.text.length > 0
                        && !sendDialog.recipientValid
                    text: "Enter a valid public address (Base58 or 64 hex characters). For your own private account, use its 64-character identifier."
                    color: fieldTheme.error
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }

                Text {
                    Layout.fillWidth: true
                    visible: sendAmount.text.length > 0
                        && !sendDialog.amountValid
                    text: root.nativeAmountStyle === "tokens"
                        ? "Enter a positive amount with at most " + root.tokenDecimals + " decimal places."
                        : "Enter a positive integer within the 128-bit amount range."
                    color: fieldTheme.error
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }

                Button {
                    Layout.fillWidth: true
                    text: "Review transaction"
                    enabled: sendDialog.recipientValid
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
                    objectName: "sendReviewRecipient"
                    Layout.fillWidth: true
                    text: (sendDialog.ownedPrivateRecipient
                        ? "Owned private account · "
                        : sendDialog.accountKind === "private" && sendDialog.ownedPublicRecipient
                            ? "Owned public account · " : "")
                        + sendRecipient.text.trim()
                    color: root.primary
                    font.pixelSize: 11
                    wrapMode: Text.WrapAnywhere
                }

                Text {
                    text: "Amount · " + root.tokenSymbol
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
                palette.button: fieldTheme.muted
                palette.buttonText: fieldTheme.text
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
                            || sendDialog.accountKind === "private")
                        && sendDialog.accountId.toLowerCase()
                            === root.liveAccountId.toLowerCase()
                        && sendDialog.recipientValid
                        && sendDialog.amountValid

                    onClicked: {
                        sendDialog.preparationRequested = true

                        root.backend.prepareWalletSend(
                            sendDialog.accountId,
                            sendDialog.recipientAccountId,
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
                    color: fieldTheme.error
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

                TextField {
                    id: sendMaxFee
                    objectName: "sendMaxFeeField"
                    Layout.fillWidth: true
                    visible: sendDialog.preparedTransaction !== null
                        && sendDialog.preparedTransaction.kind === "public_native_transfer"
                        && !sendDialog.reviewBlocked
                    placeholderText: root.nativeAmountStyle === "tokens"
                        ? "Maximum fee you approve (" + root.tokenSymbol + ")"
                        : "Maximum fee you approve (integer base units)"
                    selectByMouse: true
                    enabled: !sendDialog.feeReviewBusy && !sendDialog.executePending
                    color: root.primary
                    placeholderTextColor: root.secondary
                    background: Rectangle {
                        color: fieldTheme.inset
                        radius: 9
                        border.color: sendMaxFee.activeFocus ? fieldTheme.focus : root.line
                    }
                }

                Text {
                    objectName: "sendMaxFeeNotice"
                    Layout.fillWidth: true
                    visible: sendMaxFee.visible
                    text: "Network fee estimate unavailable. LEZ can only estimate this fee by signing the transaction, so nothing is signed until you confirm. "
                        + "The fee charged can never exceed the maximum you approve; if the network needs more, nothing is sent."
                        + (sendDialog.maximumFeeValue.length
                            ? " = " + root.formatBaseUnits(sendDialog.maximumFeeValue) : "")
                    color: root.secondary
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                }

                Button {
                    objectName: "sendReviewFeeButton"
                    Layout.fillWidth: true
                    visible: sendDialog.preparedTransaction !== null
                        && !sendDialog.reviewBlocked
                    text: sendDialog.feeReviewBusy
                        ? "Reviewing fee…"
                        : sendDialog.feeReview ? "Review fee again" : "Review fee"
                palette.button: fieldTheme.muted
                palette.buttonText: fieldTheme.text
                    enabled: !!root.backend
                        && sendDialog.preparedTransaction !== null
                        && (sendDialog.preparedTransaction.kind !== "public_native_transfer"
                            || sendDialog.maximumFeeValue.length > 0)
                        && !sendDialog.feeReviewBusy
                        && !sendDialog.executePending
                        && !(root.backend.sendExecuteBusy)
                    onClicked: {
                        // A new review replaces any earlier refusal.
                        if (sendDialog.executeOutcome
                                && sendDialog.executeOutcome.state === "refused")
                            sendDialog.executeAttempt = ""
                        var id = Number(sendDialog.preparedTransaction.requestId)
                        // Public Send has one review: the user's maximum,
                        // checked without signing. The signing preview is
                        // never offered for it.
                        if (sendDialog.preparedTransaction.kind === "public_native_transfer")
                            root.backend.reviewWalletSendWithMaximum(id, sendDialog.maximumFeeValue)
                        else
                            root.backend.reviewWalletSend(id)
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: sendDialog.feeReviewBusy
                    text: sendDialog.preparedTransaction
                            && sendDialog.preparedTransaction.kind === "public_native_transfer"
                        ? "Checking your balance against the amount plus your maximum fee. Nothing is signed or sent."
                        : "Simulating this exact transaction. Nothing is signed for submission or sent."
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
                    color: fieldTheme.error
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                Text {
                    objectName: "sendReviewUnresolved"
                    Layout.fillWidth: true
                    visible: sendDialog.preparationRequested
                        && sendDialog.reviewUnresolvedText.length > 0
                    text: sendDialog.reviewUnresolvedText
                    color: sendDialog.reviewBlocked ? fieldTheme.warning : root.secondary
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
                palette.button: fieldTheme.muted
                palette.buttonText: fieldTheme.text
                    enabled: !!root.backend && !!root.backend.reconcileWalletReview
                    onClicked: root.backend.reconcileWalletReview(
                        Number(sendDialog.reviewUnresolved.requestId))
                }

                Text {
                    objectName: "sendReviewIndeterminate"
                    Layout.fillWidth: true
                    visible: sendDialog.reviewIndeterminateCode.length > 0
                    text: "Unknown outcome · The fee simulation could not be verified as not sent. "
                        + root.executionCodeText(sendDialog.reviewIndeterminateCode)
                        + " This request cannot be reviewed, confirmed, retried or cancelled; check Activity."
                    color: fieldTheme.warning
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                ColumnLayout {
                    objectName: "sendFeeReviewDetails"
                    visible: sendDialog.feeReview !== null
                    Layout.fillWidth: true
                    spacing: 8

                    Repeater {
                        objectName: "sendReviewRows"
                        model: sendDialog.feeRows

                        delegate: ColumnLayout {
                            required property var modelData
                            objectName: "sendReviewRow_" + modelData.key
                            Layout.fillWidth: true
                            spacing: 1

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12

                                Text {
                                    objectName: "sendReviewRowLabel"
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    text: modelData.label
                                    textFormat: Text.PlainText
                                    color: root.secondary
                                    font.pixelSize: 12
                                    wrapMode: Text.Wrap
                                }
                                Text {
                                    objectName: "sendReviewRowValue"
                                    Layout.maximumWidth: parent.width * 0.55
                                    horizontalAlignment: Text.AlignRight
                                    text: modelData.value
                                    textFormat: Text.PlainText
                                    color: modelData.value === "Not available" ? fieldTheme.warning : root.primary
                                    font.pixelSize: 13
                                    font.weight: modelData.key === "limit" || modelData.key === "reserve"
                                        ? Font.DemiBold : Font.Normal
                                    wrapMode: Text.WrapAnywhere
                                }
                            }
                            Text {
                                objectName: "sendReviewRowNote"
                                Layout.fillWidth: true
                                visible: text.length > 0
                                text: modelData.note
                                textFormat: Text.PlainText
                                color: root.secondary
                                font.pixelSize: 11
                                wrapMode: Text.Wrap
                            }
                        }
                    }

                    Text {
                        objectName: "sendFeeBalanceWarning"
                        Layout.fillWidth: true
                        visible: sendDialog.maximumDebit.length > 0
                            && root.compareDecimal(root.liveBalanceRaw, sendDialog.maximumDebit) === -1
                        text: "Your balance (" + root.formatBaseUnits(root.liveBalanceRaw)
                            + (sendDialog.feeIsReserve
                                ? ") may not cover the amount plus the fee reserve."
                                : ") may not cover the amount plus the fee limit.")
                        color: fieldTheme.warning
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

                // Deliberate repeat (candidate ef37cfb): a payment identical to
                // one submitted or with an unknown outcome is a new payment;
                // the earlier request is never sent again, and both may settle.
                Text {
                    objectName: "sendConfirmButtonRepeatNotice"
                    Layout.fillWidth: true
                    visible: !sendDialog.executeFinished && !sendDialog.executePending
                        && sendDialog.feeReview !== null
                        && !sendDialog.feeReviewBusy && !sendDialog.reviewBlocked
                    text: sendDialog.feeReview && sendDialog.feeReview.equivalentUnresolved === true
                        ? "An identical transfer is unresolved. This is a new payment; both may settle."
                        : "If you repeat an unresolved payment, both may settle."
                    color: sendDialog.feeReview && sendDialog.feeReview.equivalentUnresolved === true
                        ? fieldTheme.warning : root.secondary
                    font.pixelSize: 11
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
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
                palette.button: sendDialog.canConfirm ? fieldTheme.accent : fieldTheme.muted
                palette.buttonText: sendDialog.canConfirm ? fieldTheme.textOnAccent : fieldTheme.text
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
                    : sendDialog.executeOutcome.state === "indeterminate" ? fieldTheme.warning
                    : sendDialog.executeOutcome.state === "submitted" ? root.primary
                    : fieldTheme.error
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }

            Button {
                objectName: "sendCloseButton"
                Layout.fillWidth: true
                text: sendDialog.executeFinished ? "Close" : "Cancel"
                enabled: !sendDialog.executePending
            palette.button: fieldTheme.muted
            palette.buttonText: fieldTheme.text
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
        onOpened: requestDetails()
        onClosed: {
            expanded = false
            copied = false
            clearDetails()
        }
        onAccountIdChanged: {
            copied = false
            clearDetails()
            requestDetails()
        }
        onAccountKindChanged: {
            clearDetails()
            requestDetails()
        }

        property string accountId: ""
        property string accountKind: ""
        property bool expanded: false
        property bool copied: false
        property bool keyCopied: false
        readonly property bool publicAccount: accountKind === "public"
        readonly property string displayedAddress: publicAccount
            ? root.base58FromAccountHex(accountId) : accountId

        // Read-only account details for the shown public account in the
        // verified zone. Never shown in Privacy Mode or for another account:
        // the backend clears them on account, wallet or zone changes and
        // ignores late replies; this re-checks the account as well.
        readonly property var details: {
            if (!root.backend || !publicAccount || root.privacyMode
                    || !root.backend.receiveDetailsJson)
                return null
            var parsed = null
            try {
                parsed = JSON.parse(root.backend.receiveDetailsJson)
            } catch (error) {
                return null
            }
            return parsed && parsed.accountId === accountId.toLowerCase() ? parsed : null
        }
        // The initial key is offered only when the backend verified that it
        // derives this account in a verified zone.
        readonly property string verifiedInitialKey: details
                && typeof details.initialKey === "string"
                && /^[0-9a-f]{66}$/.test(details.initialKey)
                && typeof details.zoneId === "string"
                && /^[0-9a-f]{64}$/.test(details.zoneId)
            ? details.initialKey : ""
        readonly property string statusText: {
            if (!publicAccount)
                return ""
            if (root.privacyMode)
                return "Account details hidden in Privacy Mode"
            if (!details)
                return "Account details not loaded"
            switch (details.state) {
            case "loading":
                return "Checking this account on the verified network…"
            case "funded":
                return "Balance · " + root.formatBaseUnits(details.balance)
            case "known_zero":
                return "Balance · " + root.formatBaseUnits("0")
                    + " · this account exists on the verified network"
            case "unknown":
                return details.code === "zone_unverified"
                    ? "Account details are unavailable until this wallet's network is verified."
                    : "Balance and account status unknown. LEZ cannot tell a new account from one it could not reach, so Field does not say this account is missing."
            default:
                return "Account details unavailable right now."
            }
        }

        function requestDetails() {
            keyCopied = false
            // accountKind, not publicAccount: change handlers can run before
            // dependent bindings are re-evaluated.
            if (opened && accountKind === "public" && !root.privacyMode
                    && accountId.length && root.backend)
                root.backend.refreshReceiveDetails(accountId)
        }
        function clearDetails() {
            keyCopied = false
            if (root.backend)
                root.backend.clearReceiveDetails()
        }

        Connections {
            target: root
            function onPrivacyModeChanged() {
                if (root.privacyMode)
                    receiveDialog.clearDetails()
                else
                    receiveDialog.requestDetails()
            }
        }

        background: Rectangle {
            color: fieldTheme.dialog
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
                objectName: "receiveAccountLabel"
                text: receiveDialog.publicAccount
                    ? "Public account address" : "Private account identifier"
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
                                : receiveDialog.displayedAddress.length > 30
                                    ? receiveDialog.displayedAddress.slice(0, 18)
                                      + "…"
                                      + receiveDialog.displayedAddress.slice(-12)
                                    : receiveDialog.displayedAddress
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
                                text: root.privacyMode ? "" : receiveDialog.displayedAddress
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

            RowLayout {
                Layout.fillWidth: true
                visible: receiveDialog.publicAccount
                spacing: 10

                Text {
                    objectName: "receiveAccountStatus"
                    Layout.fillWidth: true
                    text: receiveDialog.statusText
                    color: root.secondary
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                }

                Button {
                    id: receiveRefreshButton
                    objectName: "receiveRefreshButton"
                    text: "Check again"
                    implicitHeight: 30
                    visible: !root.privacyMode
                        && (!receiveDialog.details
                            || receiveDialog.details.state === "unknown"
                            || receiveDialog.details.state === "unavailable")
                    onClicked: receiveDialog.requestDetails()
                }
            }

            Text {
                Layout.fillWidth: true
                objectName: "receiveGuidance"
                text: receiveDialog.publicAccount
                    ? "Share this address for ordinary public transfers. A new account may need separate first-time funding."
                    : "This private identifier is not a public receiving address. Do not use it for Public Send."
                color: root.secondary
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }

            ColumnLayout {
                objectName: "receiveInitialKeySection"
                Layout.fillWidth: true
                spacing: 6
                visible: receiveDialog.verifiedInitialKey.length > 0
                    && !root.privacyMode

                Text {
                    Layout.fillWidth: true
                    text: "Some senders name a new account by its initial public key. Field checked that this key belongs to this account on the verified network. Share the account address for ordinary transfers."
                    color: root.secondary
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
                }

                Button {
                    id: receiveKeyButton
                    objectName: "receiveCopyInitialKeyButton"
                    Layout.alignment: Qt.AlignRight
                    text: receiveDialog.keyCopied ? "Copied initial public key"
                        : "Copy verified initial public key"
                    implicitHeight: 32
                    enabled: receiveDialog.verifiedInitialKey.length > 0
                        && !root.privacyMode
                    onClicked: {
                        root.copyToClipboard(receiveDialog.verifiedInitialKey)
                        receiveDialog.keyCopied = true
                    }
                }
            }

            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: 12

                Button {
                    id: receiveCopyButton
                    objectName: "receiveCopyButton"
                    text: receiveDialog.copied ? "Copied"
                        : receiveDialog.publicAccount ? "Copy account address" : "Copy identifier"
                    implicitWidth: 168
                    implicitHeight: 38

                    enabled: !root.privacyMode
                        && receiveDialog.displayedAddress.length > 0

                    background: Rectangle {
                        radius: 10
                        color: receiveCopyButton.enabled
                            ? (receiveCopyButton.hovered ? fieldTheme.hover : fieldTheme.raised)
                            : fieldTheme.inset
                        border.color: receiveCopyButton.activeFocus ? root.cyan
                            : receiveCopyButton.enabled ? fieldTheme.interactive : root.line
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
                        root.copyToClipboard(receiveDialog.displayedAddress)
                        receiveDialog.copied = true
                    }
                }

                Button {
                    id: receiveCloseButton
                    text: "Close"
                    implicitWidth: 110
                    implicitHeight: 38

                    background: Rectangle {
                        radius: 10
                        color: receiveCloseButton.hovered ? fieldTheme.hover : fieldTheme.raised
                        border.color: receiveCloseButton.activeFocus ? root.cyan : root.line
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
        palette.base: fieldTheme.dialog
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
                                    background: Rectangle { color: fieldTheme.dialog; radius: 6; border.color: root.line }
                                    onEditingFinished: {
                                        var newName = text.trim()
                                        if (newName.length && newName !== modelData.name)
                                            root.backend.renameAccount(modelData.accountId, newName)
                                    }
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
                                    text: modelData.accountId
                                    elide: Text.ElideMiddle
                                    color: root.secondary
                                    font.family: "Monospace"
                                    font.pixelSize: 11
                                }
                                Button {
                                    text: "Copy"
                                    onClicked: root.copyToClipboard(modelData.accountId)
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
        objectName: "connectedAppsPanel"
        visible: root.connectedAppsOpen && root.walletState === "open" && !root.privacyMode
        anchors.fill: parent
        color: fieldTheme.scrim
        z: 48

        MouseArea { anchors.fill: parent }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(520, parent.width - 32)
            height: Math.min(520, parent.height - 32)
            radius: 20
            color: fieldTheme.dialog
            border.color: fieldTheme.border
            border.width: 1

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 20
                spacing: 10

                Text {
                    text: "Connected apps"
                    color: root.primary
                    font.pixelSize: 19
                    font.weight: Font.DemiBold
                }
                Text {
                    Layout.fillWidth: true
                    text: "Apps connected to this wallet on this network. Disconnecting removes all of an app's access here; it has to ask again to reconnect."
                    color: root.secondary
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }
                Text {
                    objectName: "connectedAppsEmpty"
                    Layout.fillWidth: true
                    visible: !!root.connectedApps && root.connectedApps.apps.length === 0
                    text: "No apps are connected."
                    color: root.secondary
                    font.pixelSize: 12
                }
                Text {
                    objectName: "connectedAppsLoading"
                    Layout.fillWidth: true
                    visible: !root.connectedApps && !!root.backend && root.backend.connectionBusy
                    text: "Loading connected apps…"
                    color: root.secondary
                    font.pixelSize: 12
                }

                Flickable {
                    id: connectedAppsScroll
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: width
                    contentHeight: connectedAppsColumn.implicitHeight

                    Column {
                        id: connectedAppsColumn
                        width: connectedAppsScroll.width
                        spacing: 10

                        Repeater {
                            objectName: "connectedAppsRepeater"
                            model: root.connectedApps ? root.connectedApps.apps : []

                            delegate: Rectangle {
                                id: appCard
                                required property var modelData
                                readonly property string appKey: root.connectedAppKey(modelData)
                                readonly property bool confirming: root.confirmDisconnectKey === appKey
                                objectName: "connectedApp_" + modelData.moduleName
                                width: connectedAppsColumn.width
                                height: appColumn.implicitHeight + 24
                                radius: 12
                                color: fieldTheme.raised
                                border.width: 1
                                border.color: confirming ? fieldTheme.warning : fieldTheme.border

                                ColumnLayout {
                                    id: appColumn
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.margins: 12
                                    spacing: 6

                                    Text {
                                        objectName: "connectedAppName"
                                        Layout.fillWidth: true
                                        text: root.connectedAppLabel(appCard.modelData)
                                        textFormat: Text.PlainText
                                        color: root.primary
                                        font.pixelSize: 14
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                    }

                                    Repeater {
                                        model: appCard.modelData.grants
                                        delegate: Text {
                                            required property var modelData
                                            objectName: "connectedAppGrant"
                                            Layout.fillWidth: true
                                            text: root.shortAccount(modelData.accountId)
                                                + " · " + modelData.capabilities.map(root.capabilityLabel).join(", ")
                                            textFormat: Text.PlainText
                                            color: root.secondary
                                            font.pixelSize: 11
                                            wrapMode: Text.Wrap
                                        }
                                    }

                                    Text {
                                        objectName: "connectedAppConfirmText"
                                        Layout.fillWidth: true
                                        visible: appCard.confirming
                                        text: "Disconnect " + root.connectedAppLabel(appCard.modelData)
                                            + "? It loses access to these accounts in this wallet until you approve a new connection."
                                        color: fieldTheme.warning
                                        font.pixelSize: 12
                                        wrapMode: Text.Wrap
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8
                                        Item { Layout.fillWidth: true }
                                        Button {
                                            objectName: "connectedAppCancelButton"
                                            visible: appCard.confirming
                                            text: "Keep connected"
                                            onClicked: root.confirmDisconnectKey = ""
                                        }
                                        Button {
                                            objectName: "connectedAppDisconnectButton"
                                            text: appCard.confirming ? "Disconnect now" : "Disconnect…"
                                            enabled: !!root.backend && !root.backend.connectionBusy
                                            onClicked: {
                                                if (!appCard.confirming) {
                                                    root.confirmDisconnectKey = appCard.appKey
                                                    return
                                                }
                                                root.confirmDisconnectKey = ""
                                                root.backend.disconnectApp(appCard.modelData.moduleName,
                                                                           appCard.modelData.moduleInstance)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                Text {
                    objectName: "connectedAppsError"
                    Layout.fillWidth: true
                    visible: !!root.backend && root.backend.connectionError.length > 0
                    text: visible ? root.executionCodeText(root.backend.connectionError) : ""
                    color: fieldTheme.error
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                RowLayout {
                    Layout.fillWidth: true
                    Button {
                        objectName: "connectedAppsRefreshButton"
                        text: "Refresh"
                        enabled: !!root.backend && !root.backend.connectionBusy
                        onClicked: root.backend.refreshConnectedApps()
                    }
                    Item { Layout.fillWidth: true }
                    Button {
                        objectName: "connectedAppsCloseButton"
                        text: "Close"
                        onClicked: root.connectedAppsOpen = false
                    }
                }
            }
        }
    }

    Rectangle {
        visible: root.activeConnection !== null && root.walletState === "open"
        anchors.fill: parent
        color: fieldTheme.scrim
        z: 49

        Rectangle {
            objectName: "testimonialConnectionDialog"
            anchors.centerIn: parent
            width: Math.min(480, parent.width - 32)
            height: Math.min(440, parent.height - 32)
            radius: 20
            color: fieldTheme.dialog
            border.color: fieldTheme.border
            border.width: 1

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: 20
                spacing: 12
                Text {
                    text: "Connect Testimonial"
                    color: root.primary
                    font.pixelSize: 19
                    font.weight: Font.DemiBold
                }
                Text {
                    Layout.fillWidth: true
                    text: root.activeConnection
                        ? "Requesting app: " + root.activeConnection.moduleName
                        : ""
                    color: root.cyan
                    wrapMode: Text.Wrap
                }
                Text {
                    Layout.fillWidth: true
                    text: "Choose one public account. The app may read its identity and request a Testimonial review. This does not authorize publication."
                    color: root.secondary
                    wrapMode: Text.Wrap
                }
                Flickable {
                    id: connectionAccountScroll
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: width
                    contentHeight: connectionAccounts.implicitHeight
                    Column {
                        id: connectionAccounts
                        width: connectionAccountScroll.width
                        spacing: 6
                        Repeater {
                            model: root.accounts.filter(function(a) {
                                return a.accountKind === "public" &&
                                    (!root.backend || !root.backend.keycardAccountId ||
                                     a.accountId !== root.backend.keycardAccountId)
                            })
                            delegate: Rectangle {
                                required property var modelData
                                objectName: "connectionAccountOption"
                                width: connectionAccounts.width
                                height: 42
                                radius: 9
                                color: root.selectedConnectionAccount === modelData.accountId
                                    ? fieldTheme.selection : fieldTheme.raised
                                border.width: 1
                                border.color: fieldTheme.border
                                Text {
                                    anchors.centerIn: parent
                                    width: parent.width - 16
                                    elide: Text.ElideMiddle
                                    text: root.shortAccount(parent.modelData.accountId)
                                    color: root.primary
                                    horizontalAlignment: Text.AlignHCenter
                                }
                                MouseArea {
                                    objectName: "connectionAccountMouse"
                                    anchors.fill: parent
                                    onClicked: root.selectedConnectionAccount = parent.modelData.accountId
                                }
                            }
                        }
                    }
                }
                Text {
                    visible: !!root.backend && root.backend.connectionError.length > 0
                    text: visible ? root.backend.connectionError : ""
                    color: fieldTheme.error
                    wrapMode: Text.Wrap
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Button {
                        objectName: "connectionDenyButton"
                        Layout.fillWidth: true
                        text: "Deny"
                        background: Rectangle { radius: 9; color: fieldTheme.raised; border.color: fieldTheme.border }
                        contentItem: Text { text: parent.text; color: root.primary; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        enabled: !!root.backend && !root.backend.connectionBusy
                        onClicked: root.backend.rejectConnection(
                            String(root.activeConnection.requestId))
                    }
                    Button {
                        objectName: "connectionApproveButton"
                        Layout.fillWidth: true
                        text: "Connect selected account"
                        background: Rectangle { radius: 9; color: fieldTheme.selection; border.color: fieldTheme.interactive }
                        contentItem: Text { text: parent.text; color: root.primary; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
                        enabled: !!root.backend && !root.backend.connectionBusy &&
                            root.selectedConnectionAccount.length > 0
                        onClicked: root.backend.approveConnection(
                            String(root.activeConnection.requestId),
                            root.selectedConnectionAccount)
                    }
                }
            }
        }
    }

    Rectangle {
        visible: root.approvalVisible
        anchors.fill: parent
        color: fieldTheme.scrim
        z: 50

        Rectangle {
            width: Math.min(440, parent.width - 32)
            height: root.approvalIsTestimonial ? Math.min(550, parent.height - 32)
                : root.approvalIsKeycard && root.approvalExecutable ? 490 : 430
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
                    text: root.approvalIsTestimonial
                        ? "Testimonial review" : "Transaction request"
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
                    Layout.preferredHeight: root.approvalIsTestimonial ? 130 : 90
                    radius: 15
                    color: fieldTheme.inset
                    border.width: 1
                    border.color: root.line

                    Column {
                        anchors.centerIn: parent
                        spacing: 4
                        visible: !root.approvalIsTestimonial

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: "Native transfer"
                            color: root.secondary
                            font.pixelSize: 10
                        }

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: root.activeApproval ? root.activeApproval.amountLe16Hex : ""
                            color: root.primary
                            font.family: "Monospace"
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }

                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: "raw LE16 amount"
                            color: root.secondary
                            font.pixelSize: 9
                        }
                    }
                    Flickable {
                        id: testimonialPostScroll
                        anchors.fill: parent
                        anchors.margins: 12
                        visible: root.approvalIsTestimonial
                        clip: true
                        contentWidth: width
                        contentHeight: testimonialPostContent.implicitHeight
                        Column {
                            id: testimonialPostContent
                            width: testimonialPostScroll.width
                            spacing: 6
                            Text {
                                text: "Exact post requested by the app"
                                color: root.secondary
                                font.pixelSize: 10
                            }
                            Text {
                                objectName: "testimonialPostText"
                                width: parent.width
                                text: root.activeApproval ? root.activeApproval.text : ""
                                textFormat: Text.PlainText
                                wrapMode: Text.WrapAnywhere
                                color: root.primary
                                font.pixelSize: 13
                            }
                        }
                    }
                }

                Text {
                    visible: root.approvalIsTestimonial
                    Layout.fillWidth: true
                    text: root.activeApproval
                        ? "Username: " + (root.activeApproval.username || "(none)")
                            + " · Account: " + root.shortAccount(root.activeApproval.accountId)
                        : ""
                    color: root.primary
                    wrapMode: Text.Wrap
                }
                Text {
                    visible: root.approvalIsTestimonial
                    Layout.fillWidth: true
                    objectName: "testimonialSourceLabel"
                    text: !root.activeApproval || !root.testimonialSource ||
                        Number(root.testimonialSource.requestId) !== Number(root.activeApproval.requestId)
                        ? "Source verification pending"
                        : "Source: " + root.testimonialSource.artifactStatus
                    color: root.cyan
                    wrapMode: Text.Wrap
                }
                Text {
                    text: root.activeApproval
                        ? "From     "
                            + root.shortAccount(root.activeApproval.accountId)
                            + "  (" + root.activeApproval.accountKind + ")"
                        : ""
                    color: root.primary
                    font.family: "Monospace"
                    font.pixelSize: 10
                }

                Text {
                    visible: !root.approvalIsTestimonial
                    text: root.activeApproval
                        ? "To       "
                            + root.shortAccount(
                                root.activeApproval.destinationAccountId)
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
                    color: fieldTheme.error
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
                        color: fieldTheme.inset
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
                        color: fieldTheme.accentSoft
                        border.width: 1
                        border.color: fieldTheme.accentBorder
                        objectName: "approvalExecuteButton"
                        // Submission is disabled in this preview: approving
                        // would only ever fail, so the control is inert.
                        opacity: root.approvalBusy || !root.approvalExecutable ? 0.4 : 1.0

                        Text {
                            anchors.centerIn: parent
                            text: root.approvalIsTestimonial
                                ? "Publication unavailable"
                                : !root.approvalExecutable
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
                            enabled: !root.approvalIsTestimonial &&
                                !root.approvalBusy && root.approvalExecutable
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
                    text: root.approvalIsTestimonial
                        ? "Review only. Stock Core 0.8.1 cannot preserve the required actor authorization. No signing or publication is available."
                        : !root.submissionEnabled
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

        // Always-available privacy toggle. Visual privacy only: LEZ cannot
        // close an open wallet, so this never claims to lock it.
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

            ToolTip.visible: privacyMouse.containsMouse || activeFocus
            ToolTip.delay: 500
            ToolTip.text:
                actionLabel + " — the wallet stays open"

            activeFocusOnTab: true
            Keys.onSpacePressed: root.togglePrivacyMode()
            Keys.onReturnPressed: root.togglePrivacyMode()
            Keys.onEnterPressed: root.togglePrivacyMode()
            // While the screen is hidden, keyboard focus cannot reach the
            // wallet controls underneath.
            Keys.onTabPressed: function(event) { event.accepted = root.privacyMode }
            Keys.onBacktabPressed: function(event) { event.accepted = root.privacyMode }

            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 14
            anchors.bottomMargin: 14

            width: 34
            height: 34
            radius: 10

            color:
                privacyMouse.containsMouse || activeFocus
                    ? "#401B2229"
                    : "transparent"

            border.width:
                activeFocus
                    ? 2
                    : privacyMouse.containsMouse ? 1 : 0

            border.color: activeFocus ? root.cyan : "#48545E"

            Canvas {
                id: privacyIcon
                objectName: "privacyIcon"

                // "eye" while contents are shown, "eye-off" while hidden.
                readonly property string glyph:
                    root.privacyMode ? "eye-off" : "eye"

                anchors.centerIn: parent

                width: 18
                height: 20

                onPaint: {
                    var ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)

                    ctx.strokeStyle = "#B8C3CB"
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

                    // Slash while the privacy screen is active.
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

}
