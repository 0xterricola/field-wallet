import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// Native Routes probe (disposable acceptance only). Connects to Field
// Wallet, asks separately for private-account access, and proposes one
// transfer per press on any native route. Field owns review, fee consent and
// the single approval (Requests -> Review in Send). The probe never signs,
// never sees a fee and never resends.
Rectangle {
    id: root
    implicitWidth: 600
    implicitHeight: 720
    color: "#060B15"

    readonly property color text: "#E6F3FA"
    readonly property color secondary: "#B7CDDE"
    readonly property color accent: "#52D2F1"
    readonly property color field: "#101D2E"
    readonly property color line: "#243C56"
    readonly property color warning: "#F2CB85"

    readonly property var backend: typeof logos !== "undefined" && logos
        ? logos.module("native_routes_probe_ui") : null
    readonly property var probe: {
        try {
            return backend && backend.stateJson ? JSON.parse(backend.stateJson) : null
        } catch (e) {
            return null
        }
    }
    readonly property bool busy: !!backend && backend.busy
    readonly property var routes: [
        {key: "public_to_public", label: "Public → public"},
        {key: "public_to_private", label: "Public → my private (shield)"},
        {key: "public_to_foreign_private", label: "Public → another wallet's private (keys)"},
        {key: "private_to_private", label: "My private → my private"},
        {key: "private_to_public", label: "My private → public (deshield)"},
        {key: "private_to_foreign_private", label: "My private → another wallet's private (keys)"}
    ]
    readonly property bool keyRoute: routeBox.currentIndex === 2 || routeBox.currentIndex === 5

    component Input: TextField {
        Layout.fillWidth: true
        color: root.text
        placeholderTextColor: "#879CB6"
        selectByMouse: true
        background: Rectangle { color: root.field; radius: 8; border.color: root.line }
    }
    component Action: Button {
        id: action
        enabled: !!root.backend && !root.busy
        contentItem: Text {
            text: action.text
            color: action.enabled ? "#060B15" : "#52677D"
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            font.pixelSize: 13
        }
        background: Rectangle {
            radius: 8
            color: !action.enabled ? "#172C43" : action.down ? "#2AA6C9" : root.accent
        }
    }

    ScrollView {
        anchors.fill: parent
        anchors.margins: 20
        contentWidth: availableWidth

        ColumnLayout {
            width: parent.width
            spacing: 10

            Text {
                text: "Native Routes probe"
                color: root.text
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }
            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                color: root.warning
                font.pixelSize: 12
                text: "Acceptance probe for disposable sandboxes only. Every proposal is reviewed and "
                    + "approved in Field Wallet; nothing is sent from here."
            }

            Text { text: "1 · Connect"; color: root.secondary; font.pixelSize: 13 }
            Input { id: zoneField; objectName: "probeZone"; placeholderText: "Wallet's verified zone ID (64 hex)" }
            RowLayout {
                Action { objectName: "probeConnect"; text: "Connect"; onClicked: root.backend.connectApp(zoneField.text.trim()) }
                Action { objectName: "probePrivate"; text: "Request private access"; onClicked: root.backend.requestPrivateAccess() }
                Action { objectName: "probeRefresh"; text: "Refresh"; onClicked: root.backend.refresh() }
            }

            Text { text: "2 · Propose"; color: root.secondary; font.pixelSize: 13 }
            ComboBox {
                id: routeBox
                objectName: "probeRoute"
                Layout.fillWidth: true
                model: root.routes.map(function(r) { return r.label })
            }
            Input { id: senderField; objectName: "probeSender"; placeholderText: "Sender account (approved for this app)" }
            Input {
                id: recipientField
                objectName: "probeRecipient"
                visible: !root.keyRoute
                placeholderText: "Recipient account"
            }
            Input { id: npkField; visible: root.keyRoute; placeholderText: "Recipient nullifier public key" }
            Input { id: vpkField; visible: root.keyRoute; placeholderText: "Recipient viewing public key" }
            Input { id: amountField; objectName: "probeAmount"; placeholderText: "Amount (base units)" }
            RowLayout {
                Action {
                    objectName: "probePropose"
                    text: "Propose"
                    enabled: !!root.backend && !root.busy && !(root.probe && root.probe.locked)
                    onClicked: root.backend.propose(root.routes[routeBox.currentIndex].key,
                        senderField.text.trim(), root.keyRoute ? "" : recipientField.text.trim(),
                        root.keyRoute ? npkField.text.trim() : "", root.keyRoute ? vpkField.text.trim() : "",
                        amountField.text.trim())
                }
                Action { objectName: "probeStatus"; text: "Check status"; onClicked: root.backend.refreshStatus() }
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: root.line }
            TextEdit {
                objectName: "probeState"
                Layout.fillWidth: true
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.WrapAnywhere
                color: root.text
                font.pixelSize: 12
                font.family: "monospace"
                text: {
                    var p = root.probe
                    if (!p)
                        return "Probe module unavailable."
                    return "stage: " + p.stage
                        + "\npublic accounts: " + (p.publicAccounts || []).join(", ")
                        + "\nprivate accounts: " + (p.privateAccounts || []).join(", ")
                        + "\nlast request: " + (p.lastRequestId || "—") + "  status: " + (p.lastStatus || "—")
                        + (p.recipientNote ? "\n" + p.recipientNote : "")
                        + (p.locked ? "\nUnclear reply: do not resend; check Field's Requests." : "")
                        + (p.error ? "\nerror: " + p.error : "")
                }
            }
        }
    }
}
