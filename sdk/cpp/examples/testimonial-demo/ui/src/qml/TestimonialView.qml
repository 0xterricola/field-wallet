import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Testimonial, for the registered Testimonial V2 program on the LEZ testnet.
// The app connects to Field Wallet, picks one of the public accounts Field
// authorized, and proposes a text and optional username as the exact V2
// instruction, with the program's registered IDL attached so Field can decode
// it. Field Wallet owns everything after that: the registry check, the review
// and any approval. Field checks compatibility and requires approval before submission.
// This view never shows or sets a fee, never signs and never resends.
Rectangle {
    id: root
    implicitWidth: 560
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

    readonly property color primary: fieldTheme.text
    readonly property color secondary: fieldTheme.textTertiary
    readonly property color line: fieldTheme.border

    readonly property var backend: typeof logos !== "undefined" && logos
        ? logos.module("testimonial_ui") : null

    readonly property var appState: {
        try {
            return backend && backend.stateJson ? JSON.parse(backend.stateJson) : null
        } catch (error) { return null }
    }
    readonly property string stage: appState && appState.stage ? appState.stage : "idle"
    readonly property var accounts: appState && appState.accounts ? appState.accounts : []
    readonly property string selectedAccount: appState ? appState.selectedAccount || "" : ""
    readonly property bool busy: !!backend && backend.busy
    readonly property bool canChooseAccount: stage === "connected" || stage === "rejected"
    readonly property bool proposalLocked: !!backend && backend.proposalLocked
    readonly property bool connectionCheckRequired: !!appState && appState.connectionCheckRequired === true
    readonly property var publishedRecord: {
        try {
            if(stage !== "published" || !appState || appState.recordVerified !== true)
                return null
            var r = appState.publishedRecord
            if(!r || typeof r.text !== "string" || !r.text.trim().length ||
                utf8Bytes(r.text)>512 || typeof r.recovered !== "boolean" ||
                (r.username !== null && (typeof r.username !== "string" ||
                    !r.username.trim().length || utf8Bytes(r.username)>64)))
                return null
            return r
        } catch(error) { return null }
    }
    readonly property bool showCompose: canChooseAccount && !proposalLocked && !connectionCheckRequired
    readonly property bool reviewDetailsReady: stage === "awaiting_approval" && !!appState && appState.idlStatus === "attached"
    readonly property string stageHeading: {
        if (proposalLocked && (stage === "idle" || canChooseAccount))
            return "Check proposal status"
        if (connectionCheckRequired && stage !== "published")
            return "Check wallet connection"
        switch (stage) {
        case "idle": return "Connect your wallet"
        case "awaiting_connection": return "Connection requested"
        case "connected": return "Write a testimonial"
        case "awaiting_approval": return reviewDetailsReady ? "Ready for wallet review" : "Verify review details"
        case "publishing": return "Publishing"
        case "submitted": return "Submitted"
        case "included": return "Included"
        case "published": return publishedRecord ? "Thanks for your testimonial!" : "Record unavailable"
        case "rejected": return "Not published"
        case "unknown": return "Outcome unknown"
        default: return "Check status"
        }
    }

    function utf8Bytes(text) { return unescape(encodeURIComponent(text)).length }
    function shortId(id) { return id.length > 16 ? id.slice(0, 8) + "…" + id.slice(-8) : id }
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


    component ActionButton: Button {
        id: control
        property bool primaryAction: false
        hoverEnabled: true
        padding: 12
        background: Rectangle {
            implicitHeight: 40
            radius: 12
            color: !control.enabled ? fieldTheme.muted : control.primaryAction
                ? (control.pressed ? fieldTheme.accentPressed : control.hovered ? fieldTheme.accentHover : fieldTheme.accent)
                : (control.pressed ? fieldTheme.pressed : control.hovered ? fieldTheme.hover : fieldTheme.surfaceRaised)
            border.width: control.activeFocus ? 2 : 1
            border.color: control.activeFocus ? fieldTheme.focus
                : !control.enabled ? fieldTheme.border
                : control.primaryAction ? fieldTheme.accent
                : control.hovered ? fieldTheme.borderInteractive : fieldTheme.borderStrong
        }
        contentItem: Text {
            text: control.text
            color: !control.enabled ? fieldTheme.textMuted
                : control.primaryAction ? fieldTheme.textOnAccent : fieldTheme.text
            font.pixelSize: 13
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    readonly property string proposeBlocker: {
        if (!canChooseAccount)
            return ""
        if (selectedAccount === "")
            return "Choose an account first."
        if (textInput.text.trim().length === 0)
            return "Write the testimonial text."
        if (utf8Bytes(textInput.text) > 512)
            return "The text is longer than 512 bytes."
        if (utf8Bytes(usernameInput.text) > 64)
            return "The username is longer than 64 bytes."
        return ""
    }

    readonly property string stageText: {
        switch (stage) {
        case "idle": return "Connect Field Wallet to review and publish one public testimonial per account."
        case "awaiting_connection": return "Approve the connection in Field Wallet, then check again."
        case "connected": return "Connected. Choose an account and write your testimonial."
        case "awaiting_approval": return reviewDetailsReady
            ? "Open Field Wallet → Requests to review your testimonial and network fee."
            : "Your testimonial is saved as request " + appState.requestId + ". Nothing has been sent."
        case "publishing": return "Field Wallet is sending it."
        case "submitted": return "Submitted by Field Wallet, not yet included."
        case "included": return "Included in a block. The public record has not been verified yet."
        case "published": return !publishedRecord ? "Publication record could not be verified."
            : publishedRecord.recovered ? "This account already has a verified on-chain testimonial."
            : "Your testimonial was verified on-chain."
        case "rejected": return "Rejected in Field Wallet. Nothing was published. You can propose again."
        case "unknown": return "Outcome unknown. This app will not propose it again; check Field Wallet."
        }
        return ""
    }

    // Whether Field holds the program's registered IDL for this request, so it
    // can decode the exact bytes in its review. Informational only.
    readonly property string idlStatusText: {
        if (!appState || stage !== "awaiting_approval" || reviewDetailsReady)
            return ""
        if (appState.idlStatus === "program_idl_mismatch" || appState.idlStatus === "idl_reference_changed")
            return "The review details do not match the program registry. Do not approve an unverified review. Check the same request again."
        return "Field Wallet needs to verify the review details before you approve. Checking again does not create another request."
    }

    readonly property string errorText: {
        if (!appState || appState.ok !== false || !appState.error)
            return ""
        switch (appState.error) {
        case "proposal_recovery_unverified": return "The original proposal is not verified yet. Check Field Wallet; do not propose again."
        case "proposal_outcome_unknown":
            return "The proposal's reply was lost. Refresh to see what the app holds before doing anything else."
        case "permission_denied": return "Field Wallet has not granted this account to the app."
        case "account_not_authorized": return "That account is not authorized for this app."
        case "program_proposal_pending":
        case "proposal_in_progress": return "A proposal from this app is already waiting in Field Wallet."
        case "outcome_unknown_do_not_resend":
            return "Field Wallet holds a proposal of unknown outcome. This app will not send it again."
        case "program_zone_mismatch": return "Field Wallet is not on the LEZ testnet zone."
        case "testimonial_text_empty": return "Write the testimonial text."
        case "testimonial_text_too_long": return "The text is longer than 512 bytes."
        case "testimonial_text_invalid": return "The text has characters the program refuses."
        case "testimonial_username_too_long": return "The username is longer than 64 bytes."
        case "testimonial_username_invalid": return "The username has characters the program refuses."
        case "connection_not_approved": return "The connection was not approved."
        case "connection_request_unresolved": return "A request may still be held by Field Wallet. Resolve it there before reconnecting."
        case "connection_check_required": return "Check the wallet connection before continuing."
        case "provider_not_ready":
        case "wallet_not_open": return "Open and unlock Field Wallet to continue. Your draft stays here while you switch apps."
        case "operation_in_progress": return "Field Wallet is finishing an operation. This request is still held; refresh its status without proposing again."
        }
        return "Field Wallet or the app refused: " + appState.error
    }

    // No full-width form: the card fits the viewport in ordinary sizes.
    // Only unusually short/narrow windows scroll, so controls stay reachable.
    Flickable {
        id: viewport
        objectName: "testimonialViewport"
        anchors.fill: parent
        contentWidth: width
        contentHeight: Math.max(height, card.height + 32)
        interactive: contentHeight > height
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Rectangle {
            id: card
            objectName: "testimonialCard"
            width: Math.min(620, Math.max(0, viewport.width - 32))
            height: column.implicitHeight + 40
            x: (viewport.width - width) / 2
            y: (viewport.contentHeight - height) / 2
            radius: 18
            color: fieldTheme.dialog
            border.color: fieldTheme.borderInteractive
            border.width: 1

            ColumnLayout {
                id: column
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 20
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    Text {
                        text: "Testimonial"
                        color: root.primary
                        font.pixelSize: 23
                        font.weight: Font.DemiBold
                    }
                    Item { Layout.fillWidth: true }
                    Rectangle {
                        radius: 6
                        color: fieldTheme.accentSoft
                        border.color: fieldTheme.accentBorder
                        implicitWidth: networkLabel.implicitWidth + 16
                        implicitHeight: networkLabel.implicitHeight + 10
                        Text {
                            id: networkLabel
                            anchors.centerIn: parent
                            text: "LEZ testnet"
                            color: fieldTheme.accent
                            font.pixelSize: 11
                        }
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 1
                    color: root.line
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    Text {
                        objectName: "stageHeading"
                        Layout.fillWidth: true
                        text: root.stageHeading
                        wrapMode: Text.Wrap
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        color: root.stage === "published" && root.publishedRecord ? fieldTheme.success
                            : root.stage === "unknown" || root.proposalLocked ? fieldTheme.warning : root.primary
                    }
                    Text {
                        objectName: "stageText"
                        Layout.fillWidth: true
                        visible: root.stage !== "connected" || root.proposalLocked || root.connectionCheckRequired
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        color: root.stage === "published" && root.publishedRecord ? fieldTheme.success
                            : root.stage === "unknown" || root.proposalLocked ? fieldTheme.warning : root.secondary
                        font.pixelSize: 13
                        text: root.proposalLocked && (root.stage === "idle" || root.canChooseAccount)
                            ? "The prior proposal is not confirmed. Refresh its status before continuing."
                            : root.connectionCheckRequired && root.stage !== "published"
                                ? "Field Wallet has not confirmed a safe connection change. Check the connection again."
                                : root.stageText
                    }
                    Text {
                        objectName: "idlStatusText"
                        Layout.fillWidth: true
                        visible: text.length > 0
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        color: root.secondary
                        font.pixelSize: 11
                        text: root.idlStatusText
                    }
                    Text {
                        objectName: "errorText"
                        Layout.fillWidth: true
                        visible: text.length > 0
                        wrapMode: Text.Wrap
                        textFormat: Text.PlainText
                        color: root.appState && ["proposal_outcome_unknown", "provider_not_ready",
                                "wallet_not_open"].indexOf(root.appState.error) >= 0
                            ? fieldTheme.warning : fieldTheme.error
                        font.pixelSize: 12
                        text: root.errorText
                    }
                }

                // Distinct status states expose only the exact existing
                // read-only recovery actions; never show a resubmit action.
                ActionButton {
                    objectName: "connectButton"
                    Layout.fillWidth: true
                    primaryAction: true
                    text: "Connect Field Wallet"
                    visible: root.stage === "idle" && !root.proposalLocked
                    enabled: !!root.backend && !root.busy && !root.proposalLocked
                    onClicked: root.backend.connectApp()
                }
                ActionButton {
                    objectName: "checkConnectionButton"
                    Layout.fillWidth: true
                    primaryAction: true
                    text: "Check connection"
                    visible: root.stage === "awaiting_connection"
                    enabled: !!root.backend && !root.busy
                    onClicked: root.backend.refreshConnection()
                }

                ColumnLayout {
                    objectName: "composeForm"
                    Layout.fillWidth: true
                    visible: root.showCompose
                    spacing: 8
                    RowLayout {
                        Layout.fillWidth: true
                        Text {
                            text: "Account you used"
                            color: root.secondary
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                        Item { Layout.fillWidth: true }
                        ActionButton {
                            objectName: "refreshAccountsButton"
                            padding: 7
                            text: "Refresh accounts"
                            enabled: !!root.backend && !root.busy
                            onClicked: root.backend.loadAccounts()
                        }
                    }
                    Text {
                        objectName: "noAccountsText"
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        visible: root.accounts.length === 0
                        color: root.secondary
                        font.pixelSize: 12
                        text: "Grant a public account in Field Wallet, then refresh."
                    }
                    Flickable {
                        id: accountViewport
                        objectName: "testimonialAccountViewport"
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(148, accountRows.implicitHeight)
                        visible: root.accounts.length > 0
                        contentWidth: width
                        contentHeight: accountRows.implicitHeight
                        interactive: contentHeight > height
                        boundsBehavior: Flickable.StopAtBounds
                        clip: true
                        ScrollBar.vertical: ScrollBar {
                            policy: accountViewport.interactive ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
                            contentItem: Rectangle {
                                implicitWidth: 5
                                radius: 3
                                color: parent.pressed ? fieldTheme.accent : fieldTheme.borderInteractive
                            }
                        }
                        ColumnLayout {
                            id: accountRows
                            width: accountViewport.width - (accountViewport.interactive ? 9 : 0)
                            spacing: 6
                            Repeater {
                                objectName: "accountList"
                                model: root.accounts
                                delegate: RadioButton {
                                    objectName: "account_" + modelData
                                    required property string modelData
                                    id: accountChoice
                                    Layout.fillWidth: true
                                    text: "Public account · " + root.shortId(root.base58FromAccountHex(modelData) || modelData)
                                    hoverEnabled: true
                                    padding: 10
                                    implicitHeight: 42
                                    background: Rectangle {
                                        radius: 8
                                        color: accountChoice.checked ? fieldTheme.accentSoft
                                            : accountChoice.hovered && accountChoice.enabled ? fieldTheme.hover : fieldTheme.inset
                                        border.width: accountChoice.activeFocus ? 2 : 1
                                        border.color: accountChoice.activeFocus ? fieldTheme.focus
                                            : accountChoice.checked ? fieldTheme.accentBorder : fieldTheme.borderStrong
                                    }
                                    indicator: Rectangle {
                                        width: 18; height: 18; radius: 9
                                        x: accountChoice.leftPadding; y: (accountChoice.height - height) / 2
                                        color: fieldTheme.inset
                                        border.color: accountChoice.checked ? fieldTheme.accent : fieldTheme.borderInteractive
                                        Rectangle {
                                            anchors.centerIn: parent
                                            width: 8; height: 8; radius: 4
                                            color: fieldTheme.accent
                                            visible: accountChoice.checked
                                        }
                                    }
                                    contentItem: Text {
                                        text: accountChoice.text
                                        color: accountChoice.enabled ? root.primary : fieldTheme.textMuted
                                        leftPadding: 30
                                        verticalAlignment: Text.AlignVCenter
                                        font.pixelSize: 13
                                        elide: Text.ElideMiddle
                                    }
                                    checked: modelData === root.selectedAccount
                                    enabled: root.showCompose && !root.busy
                                    onActiveFocusChanged: if (activeFocus) {
                                        if (y < accountViewport.contentY)
                                            accountViewport.contentY = y
                                        else if (y + height > accountViewport.contentY + accountViewport.height)
                                            accountViewport.contentY = y + height - accountViewport.height
                                    }
                                    onClicked: if (modelData !== root.selectedAccount)
                                        root.backend.selectAccount(modelData)
                                }
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Text { text: "Your testimonial"; color: root.secondary; font.pixelSize: 12; font.weight: Font.DemiBold }
                        Item { Layout.fillWidth: true }
                        Text {
                            objectName: "textBytes"
                            color: root.utf8Bytes(textInput.text) > 512 ? fieldTheme.error : root.secondary
                            font.pixelSize: 10
                            text: root.utf8Bytes(textInput.text) + " / 512 bytes"
                        }
                    }
                    TextArea {
                        id: textInput
                        objectName: "textInput"
                        hoverEnabled: true
                        Layout.fillWidth: true
                        Layout.preferredHeight: 112
                        wrapMode: TextEdit.Wrap
                        textFormat: TextEdit.PlainText
                        placeholderText: "I used Field Wallet to…\nWhat worked? What could improve?\nDid you share any feedback?"
                        enabled: root.showCompose && !root.busy
                        color: root.primary
                        placeholderTextColor: root.secondary
                        selectionColor: fieldTheme.selection
                        selectedTextColor: fieldTheme.text
                        padding: 12
                        background: Rectangle {
                            color: parent.enabled ? fieldTheme.inset : fieldTheme.muted
                            radius: 8
                            border.width: parent.activeFocus ? 2 : 1
                            border.color: parent.activeFocus ? fieldTheme.focus
                                : parent.hovered && parent.enabled ? fieldTheme.borderInteractive : root.line
                        }
                    }
                    Text { text: "Username (optional, public)"; color: root.secondary; font.pixelSize: 12; font.weight: Font.DemiBold }
                    TextField {
                        id: usernameInput
                        objectName: "usernameInput"
                        hoverEnabled: true
                        Layout.fillWidth: true
                        placeholderText: "Leave blank to omit your username"
                        enabled: root.showCompose && !root.busy
                        color: root.primary
                        placeholderTextColor: root.secondary
                        selectionColor: fieldTheme.selection
                        selectedTextColor: fieldTheme.text
                        padding: 12
                        background: Rectangle {
                            color: parent.enabled ? fieldTheme.inset : fieldTheme.muted
                            radius: 8
                            border.width: parent.activeFocus ? 2 : 1
                            border.color: parent.activeFocus ? fieldTheme.focus
                                : parent.hovered && parent.enabled ? fieldTheme.borderInteractive : root.line
                        }
                    }
                    Text {
                        objectName: "proposeBlockerText"
                        Layout.fillWidth: true
                        visible: root.showCompose && text.length > 0 && text !== "Write the testimonial text."
                        wrapMode: Text.Wrap
                        color: root.secondary
                        font.pixelSize: 11
                        text: root.proposeBlocker
                    }
                    Text {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        color: root.secondary
                        font.pixelSize: 11
                        objectName: "publicationGuidance"
                        text: "One public, permanent testimonial per account. Review it and the network fee in Field Wallet before publishing."
                    }
                    ActionButton {
                        primaryAction: true
                        objectName: "proposeButton"
                        Layout.fillWidth: true
                        text: "Review in Field Wallet"
                        enabled: !!root.backend && root.showCompose && !root.busy && !root.proposalLocked &&
                            root.proposeBlocker === ""
                        onClicked: root.backend.propose(textInput.text, usernameInput.text)
                    }
                }

                Rectangle {
                    objectName: "publishedRecordCard"
                    Layout.fillWidth: true
                    visible: !!root.publishedRecord
                    implicitHeight: verifiedContent.implicitHeight + 24
                    radius: 9
                    color: fieldTheme.inset
                    border.color: fieldTheme.accentBorder
                    ColumnLayout {
                        id: verifiedContent
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 12
                        spacing: 7
                        Text {
                            objectName: "publishedText"
                            Layout.fillWidth: true
                            text: root.publishedRecord ? root.publishedRecord.text : ""
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            font.pixelSize: 14
                            color: root.primary
                        }
                        Text {
                            objectName: "publishedUsername"
                            Layout.fillWidth: true
                            visible: !!root.publishedRecord && root.publishedRecord.username !== null
                            text: visible ? "Username · " + root.publishedRecord.username : ""
                            textFormat: Text.PlainText
                            wrapMode: Text.Wrap
                            font.pixelSize: 12
                            color: root.secondary
                        }
                    }
                }

                // Keep the selected account visible as a compact, noneditable
                // identity on pending or terminal states. The hidden form
                // remains instantiated so rejection never discards its draft.
                RowLayout {
                    Layout.fillWidth: true
                    visible: !root.showCompose && root.selectedAccount !== "" && root.stage !== "idle"
                    Text {
                        text: "Account"
                        color: root.secondary
                        font.pixelSize: 12
                    }
                    Text {
                        objectName: "statusAccount"
                        Layout.fillWidth: true
                        horizontalAlignment: Text.AlignRight
                        text: "Public · " + root.shortId(root.base58FromAccountHex(root.selectedAccount) || root.selectedAccount)
                        color: root.primary
                        font.pixelSize: 12
                        elide: Text.ElideMiddle
                    }
                }
                ActionButton {
                    objectName: "refreshStatusButton"
                    Layout.fillWidth: true
                    primaryAction: !root.reviewDetailsReady
                    text: root.stage === "unknown" && root.appState && root.appState.requestId === ""
                        ? "Check original proposal" : root.stage === "awaiting_approval" && !root.reviewDetailsReady
                        ? (root.busy ? "Verifying review details…" : "Verify review details") : "Refresh status"
                    visible: root.appState && (root.stage === "unknown" || root.appState.requestId !== "") &&
                        root.stage !== "idle" && root.stage !== "awaiting_connection" && !root.showCompose && !root.connectionCheckRequired
                    enabled: !!root.backend && !root.busy
                    onClicked: root.backend.refreshStatus()
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: !root.proposalLocked && (root.stage === "published" || root.connectionCheckRequired)
                    spacing: 6
                    Text {
                        Layout.fillWidth: true
                        visible: root.stage === "published"
                        text: "To change accounts, revoke access in Field Wallet, then check the connection."
                        font.pixelSize: 11
                        color: root.secondary
                        wrapMode: Text.Wrap
                    }
                    ActionButton {
                        objectName: "recheckGrantButton"
                        Layout.fillWidth: true
                        text: "Check connection"
                        enabled: !!root.backend && !root.busy && !root.proposalLocked
                        onClicked: root.backend.loadAccounts()
                    }
                }
                ActionButton {
                    objectName: "refreshStateButton"
                    Layout.fillWidth: true
                    text: "Refresh"
                    visible: root.proposalLocked
                    enabled: !!root.backend && !root.busy
                    onClicked: root.backend.refreshState()
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: root.busy
                    spacing: 8
                    Item { Layout.fillWidth: true }
                    BusyIndicator {
                        objectName: "testimonialBusy"
                        running: root.busy
                        implicitWidth: 30
                        implicitHeight: 30
                        contentItem: Item {
                            implicitWidth: 26; implicitHeight: 26
                            Rectangle {
                                anchors.centerIn: parent
                                width: 21; height: 21; radius: 11
                                color: "transparent"
                                border.width: 2; border.color: fieldTheme.accentBorder
                                Rectangle {
                                    width: 5; height: 5; radius: 3
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    anchors.top: parent.top
                                    color: fieldTheme.accent
                                }
                                RotationAnimator on rotation {
                                    from: 0; to: 360; duration: 850
                                    loops: Animation.Infinite; running: root.busy
                                }
                            }
                        }
                    }
                    Text { text: "Working…"; color: root.secondary; font.pixelSize: 12 }
                    Item { Layout.fillWidth: true }
                }
            }
        }
    }
}
