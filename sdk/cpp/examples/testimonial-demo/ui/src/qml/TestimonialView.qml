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
        case "idle": return "Connect Field Wallet to choose an account and submit your testimonial for review."
        case "awaiting_connection": return "Approve the connection in Field Wallet, then check again."
        case "connected": return "Connected. Choose an account and write your testimonial."
        case "awaiting_approval": return "Proposed (request " + appState.requestId + "). "
            + "Open Requests in Field Wallet to review the instruction and fee."
        case "publishing": return "Field Wallet is sending it."
        case "submitted": return "Submitted by Field Wallet, not yet included."
        case "included": return "Included in a block. The public record has not been verified yet."
        case "published": return "Published. Your exact testimonial record was verified on-chain."
        case "rejected": return "Rejected in Field Wallet. Nothing was published. You can propose again."
        case "unknown": return "Outcome unknown. This app will not propose it again; check Field Wallet."
        }
        return ""
    }

    // Whether Field holds the program's registered IDL for this request, so it
    // can decode the exact bytes in its review. Informational only.
    readonly property string idlStatusText: {
        if (!appState || stage !== "awaiting_approval" || typeof appState.idlStatus !== "string")
            return ""
        switch (appState.idlStatus) {
        case "attached": return "Registered IDL attached for review."
        case "none": return ""
        case "registry_not_fresh": return "IDL not verified yet. Retry the IDL check for this same request."
        case "program_idl_mismatch": return "IDL does not match the registry. Field shows only raw bytes."
        }
        return "IDL not verified yet. Retry the IDL check for this same request."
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
        case "provider_not_ready":
        case "wallet_not_open": return "Open and unlock Field Wallet to continue. Your draft stays here while you switch apps."
        case "operation_in_progress": return "Field Wallet is finishing an operation. This request is still held; refresh its status without proposing again."
        }
        return "Field Wallet or the app refused: " + appState.error
    }

    Flickable {
        anchors.fill: parent
        anchors.margins: 20
        contentHeight: column.implicitHeight
        clip: true

        ColumnLayout {
            id: column
            width: parent.width
            spacing: 12

            Text {
                text: "Testimonial"
                color: root.primary
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                color: root.secondary
                font.pixelSize: 11
                text: "Sends your testimonial to Field Wallet for review. A proposal does not publish your text. "
                    + "Only a confirmed, verified record is shown as published."
            }

            Text {
                objectName: "stageText"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
                color: root.stage === "published" ? fieldTheme.success
                    : root.stage === "unknown" ? fieldTheme.warning : root.primary
                font.pixelSize: 13
                text: root.stageText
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
                // Amber when waiting on the user (lost reply, wallet closed),
                // pink for refusals.
                color: root.appState && ["proposal_outcome_unknown", "provider_not_ready",
                        "wallet_not_open"].indexOf(root.appState.error) >= 0
                    ? fieldTheme.warning : fieldTheme.error
                font.pixelSize: 12
                text: root.errorText
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                ActionButton {
                    objectName: "connectButton"
                    primaryAction: true
                    text: "Connect"
                    visible: root.stage === "idle"
                    enabled: !!root.backend && !root.busy
                    onClicked: root.backend.connectApp()
                }
                ActionButton {
                    objectName: "checkConnectionButton"
                    text: "Check connection"
                    visible: root.stage === "awaiting_connection"
                    enabled: !!root.backend && !root.busy
                    onClicked: root.backend.refreshConnection()
                }
                ActionButton {
                    objectName: "refreshAccountsButton"
                    text: "Refresh accounts"
                    visible: root.canChooseAccount
                    enabled: !!root.backend && !root.busy
                    onClicked: root.backend.loadAccounts()
                }
                ActionButton {
                    objectName: "refreshStatusButton"
                    text: root.stage === "unknown" && root.appState && root.appState.requestId === ""
                        ? "Check original proposal" : root.stage === "awaiting_approval" && root.appState && root.appState.idlStatus !== "attached"
                        ? "Retry IDL check" : "Refresh status"
                    visible: root.appState && (root.stage === "unknown" || root.appState.requestId !== "") &&
                        root.stage !== "idle" && root.stage !== "awaiting_connection"
                    enabled: !!root.backend && !root.busy
                    onClicked: root.backend.refreshStatus()
                }
                ActionButton {
                    objectName: "refreshStateButton"
                    text: "Refresh"
                    visible: root.proposalLocked
                    enabled: !!root.backend && !root.busy
                    onClicked: root.backend.refreshState()
                }
            }

            Text {
                text: "Account"
                color: root.secondary
                font.pixelSize: 11
                visible: root.canChooseAccount || root.selectedAccount !== ""
            }
            Text {
                objectName: "noAccountsText"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                visible: root.canChooseAccount && root.accounts.length === 0
                color: root.secondary
                font.pixelSize: 11
                text: "No public account is authorized for this app. Grant one in Field Wallet, then refresh."
            }
            Repeater {
                objectName: "accountList"
                model: root.accounts
                delegate: RadioButton {
                    objectName: "account_" + modelData
                    required property string modelData
                    id: accountChoice
                    text: "Public account · " + root.shortId(root.base58FromAccountHex(modelData) || modelData)
                    hoverEnabled: true
                    indicator: Rectangle {
                        width: 19; height: 19; radius: 10
                        x: 2; y: (accountChoice.height - height) / 2
                        color: accountChoice.hovered && accountChoice.enabled ? fieldTheme.hover : fieldTheme.inset
                        border.width: accountChoice.activeFocus ? 2 : 1
                        border.color: accountChoice.activeFocus ? fieldTheme.focus
                            : accountChoice.checked ? fieldTheme.accent : root.line
                        Rectangle {
                            anchors.centerIn: parent
                            width: 9; height: 9; radius: 5
                            color: fieldTheme.accent
                            visible: accountChoice.checked
                        }
                    }
                    contentItem: Text {
                        text: accountChoice.text
                        color: accountChoice.enabled ? root.primary : fieldTheme.textMuted
                        leftPadding: 31
                        verticalAlignment: Text.AlignVCenter
                    }
                    checked: modelData === root.selectedAccount
                    enabled: root.canChooseAccount && !root.busy
                    onClicked: if (modelData !== root.selectedAccount)
                        root.backend.selectAccount(modelData)
                }
            }

            Text { text: "Testimonial"; color: root.secondary; font.pixelSize: 11 }
            TextArea {
                id: textInput
                objectName: "textInput"
                hoverEnabled: true
                Layout.fillWidth: true
                Layout.preferredHeight: 110
                wrapMode: TextEdit.Wrap
                textFormat: TextEdit.PlainText
                placeholderText: "What did you build or try?"
                enabled: (root.stage === "idle" || root.stage === "awaiting_connection" || root.canChooseAccount) && !root.busy
                color: root.primary
                placeholderTextColor: root.secondary
                selectionColor: fieldTheme.selection
                selectedTextColor: fieldTheme.text
                background: Rectangle {
                    color: parent.enabled ? fieldTheme.inset : fieldTheme.muted
                    radius: 7
                    border.width: parent.activeFocus ? 2 : 1
                    border.color: parent.activeFocus ? fieldTheme.focus
                        : parent.hovered && parent.enabled ? fieldTheme.borderInteractive : root.line
                }
            }
            Text {
                objectName: "textBytes"
                color: root.utf8Bytes(textInput.text) > 512 ? fieldTheme.error : root.secondary
                font.pixelSize: 10
                text: root.utf8Bytes(textInput.text) + " / 512 bytes"
            }

            Text { text: "Username (optional)"; color: root.secondary; font.pixelSize: 11 }
            TextField {
                id: usernameInput
                objectName: "usernameInput"
                hoverEnabled: true
                Layout.fillWidth: true
                placeholderText: "Leave empty to publish without a username"
                enabled: (root.stage === "idle" || root.stage === "awaiting_connection" || root.canChooseAccount) && !root.busy
                color: root.primary
                placeholderTextColor: root.secondary
                selectionColor: fieldTheme.selection
                selectedTextColor: fieldTheme.text
                background: Rectangle {
                    color: parent.enabled ? fieldTheme.inset : fieldTheme.muted
                    radius: 7
                    border.width: parent.activeFocus ? 2 : 1
                    border.color: parent.activeFocus ? fieldTheme.focus
                        : parent.hovered && parent.enabled ? fieldTheme.borderInteractive : root.line
                }
            }

            ActionButton {
                primaryAction: true
                objectName: "proposeButton"
                Layout.fillWidth: true
                text: "Propose to Field Wallet"
                visible: root.canChooseAccount
                enabled: !!root.backend && !root.busy && !root.proposalLocked &&
                    root.proposeBlocker === ""
                onClicked: root.backend.propose(textInput.text, usernameInput.text)
            }
            Text {
                objectName: "proposeBlockerText"
                Layout.fillWidth: true
                visible: root.canChooseAccount && text.length > 0
                wrapMode: Text.Wrap
                color: root.secondary
                font.pixelSize: 11
                text: root.proposeBlocker
            }
        }
    }
}
