import QtQuick
import QtTest
import "../../src/qml" as Demo

Item {
    id: fixture
    width: 600
    height: 700
    property QtObject logos: QtObject {
        function module(name) { return name === "testimonial_ui" ? fakeBackend : null }
    }

    QtObject {
        id: fakeBackend
        property string stateJson: ""
        property bool busy: false
        property bool proposalLocked: false
        property var calls: []
        property var proposed: null
        property string selected: ""
        function connectApp() { calls = calls.concat(["connect"]) }
        function refreshConnection() { calls = calls.concat(["refresh_connection"]) }
        function loadAccounts() { calls = calls.concat(["load_accounts"]) }
        function selectAccount(id) { calls = calls.concat(["select"]); selected = id }
        function propose(text, username) { calls = calls.concat(["propose"]); proposed = [text, username] }
        function refreshStatus() { calls = calls.concat(["refresh_status"]) }
        function refreshState() { calls = calls.concat(["state"]) }
    }

    Demo.TestimonialView { id: view; anchors.fill: parent }

    TestCase {
        name: "Testimonial"
        when: windowShown

        readonly property string a: "aa".repeat(32)
        readonly property string b: "bb".repeat(32)

        function state(stage, extra) {
            var s = {ok: true, stage: stage, accounts: [], selectedAccount: "", requestId: ""}
            for (var k in extra) s[k] = extra[k]
            fakeBackend.stateJson = JSON.stringify(s)
        }
        function init() {
            fixture.width = 600
            fixture.height = 700
            fakeBackend.calls = []
            fakeBackend.proposed = null
            fakeBackend.selected = ""
            fakeBackend.busy = false
            fakeBackend.proposalLocked = false
            findChild(view, "textInput").text = ""
            findChild(view, "usernameInput").text = ""
            state("idle", {})
        }
        function visibleAndEnabled(name) {
            var item = findChild(view, name)
            return item.visible && item.enabled
        }

        function test_compactCardAndVisibleActions() {
            var card = findChild(view, "testimonialCard")
            var viewport = findChild(view, "testimonialViewport")
            verify(card.width <= 620)
            compare(card.x, (viewport.width - card.width) / 2)
            tryVerify(function(){return !viewport.interactive})
            verify(card.height < 310)
            fixture.width = 1200
            tryCompare(card, "width", 620)
            compare(card.x, (viewport.width - card.width) / 2)
            verify(visibleAndEnabled("connectButton"))
            compare(findChild(view, "connectButton").text, "Connect Field Wallet")
            verify(!findChild(view, "composeForm").visible)
            state("connected", {accounts: [a], selectedAccount: a})
            verify(findChild(view, "composeForm").visible)
            tryVerify(function(){return !viewport.interactive})
            fixture.height = 280
            tryVerify(function(){return viewport.interactive})
            fixture.height = 700
            tryVerify(function(){return !viewport.interactive})
            state("published", {accounts: [a], selectedAccount: a, requestId: "21", recordVerified: true,
                publishedRecord:{text:"Verified text",username:null,recovered:false}})
            verify(!findChild(view, "composeForm").visible)
            verify(findChild(view, "statusAccount").visible)
            verify(visibleAndEnabled("refreshStatusButton"))
            tryVerify(function(){return card.height < 460})
            compare(fakeBackend.calls, [])
        }

        function test_publicationGuidanceIsOptionalAndResponsive() {
            state("connected", {accounts: [a], selectedAccount: a})
            var text = findChild(view, "textInput")
            var user = findChild(view, "usernameInput")
            var guide = findChild(view, "publicationGuidance")
            var button = findChild(view, "proposeButton")
            var viewport = findChild(view, "testimonialViewport")
            compare(text.text, "")
            compare(user.text, "")
            verify(text.placeholderText.indexOf("What worked? What could improve?") >= 0)
            verify(text.placeholderText.indexOf("Did you share any feedback?") >= 0)
            verify(guide.visible && guide.text.indexOf("One public, permanent testimonial per account") === 0)
            verify(guide.text.indexOf("before publishing") > 0)
            verify(!button.enabled)
            verify(fakeBackend.calls.length === 0)
            fixture.width = 360
            tryVerify(function(){return guide.width <= 288 && guide.height > 20})
            text.text = "The transaction review was confusing."
            verify(button.enabled)
            compare(user.text, "")
            verify(fakeBackend.calls.length === 0)
            fixture.width = 600
            tryVerify(function(){return !viewport.interactive})
            state("awaiting_approval", {accounts:[a], selectedAccount:a, requestId:"21"})
            verify(!guide.visible)
            verify(!button.visible)
        }

        function test_manyAccountsUseBoundedPicker() {
            var ids = []
            for (var i = 1; i <= 8; ++i) ids.push(String(i).repeat(64))
            state("connected", {accounts: ids, selectedAccount: ids[0]})
            var picker = findChild(view, "testimonialAccountViewport")
            tryVerify(function(){return picker.interactive && picker.height <= 148})
            var last = findChild(view, "account_" + ids[7])
            verify(last)
            last.forceActiveFocus()
            tryVerify(function(){return picker.contentY > 0})
            verify(findChild(view, "proposeButton").visible)
            verify(last.background.color !== Qt.color("#ffffff"))
        }

        function test_publishedRecordAndExplicitReconnect() {
            state("connected", {accounts:[a],selectedAccount:a})
            findChild(view,"textInput").text="Draft not published"
            verify(!findChild(view,"publishedRecordCard").visible)
            state("included",{accounts:[a],selectedAccount:a,requestId:"21"})
            verify(!findChild(view,"publishedRecordCard").visible)
            state("published",{accounts:[a],selectedAccount:a,requestId:"21",recordVerified:true,
                publishedRecord:{text:"<b>Verified text from chain</b>",username:"terricola",recovered:true}})
            compare(findChild(view,"stageHeading").text,"Thanks for your testimonial!")
            compare(findChild(view,"stageText").text,"This account already has a verified on-chain testimonial.")
            verify(findChild(view,"publishedRecordCard").visible)
            var content=findChild(view,"publishedText")
            compare(content.text,"<b>Verified text from chain</b>")
            compare(content.textFormat,Text.PlainText)
            compare(findChild(view,"publishedUsername").text,"Username · terricola")
            verify(!findChild(view,"composeForm").visible)
            verify(visibleAndEnabled("recheckGrantButton"))
            findChild(view,"recheckGrantButton").clicked()
            compare(fakeBackend.calls,["load_accounts"])
            state("published",{accounts:[a],selectedAccount:a,requestId:"21",recordVerified:true,connectionCheckRequired:true,
                publishedRecord:{text:"Verified text",username:null,recovered:true}})
            verify(!findChild(view,"publishedUsername").visible)
            verify(!findChild(view,"connectButton").visible && !findChild(view,"proposeButton").visible)
            verify(visibleAndEnabled("recheckGrantButton"))
            state("idle",{accounts:[],connectionCheckRequired:false})
            verify(!findChild(view,"publishedRecordCard").visible)
            verify(visibleAndEnabled("connectButton"))
            compare(fakeBackend.calls,["load_accounts"]) // no automatic connection
            findChild(view,"connectButton").clicked()
            compare(fakeBackend.calls,["load_accounts","connect"])
            // A malformed or unverified record can never appear as publication.
            state("published",{accounts:[a],selectedAccount:a,requestId:"21",recordVerified:false,
                publishedRecord:{text:"Fake text",username:null,recovered:true}})
            verify(!findChild(view,"publishedRecordCard").visible)
            compare(findChild(view,"stageHeading").text,"Record unavailable")
            state("rejected",{accounts:[a],selectedAccount:a,requestId:"21",connectionCheckRequired:true})
            verify(!findChild(view,"composeForm").visible && !findChild(view,"proposeButton").visible)
            verify(visibleAndEnabled("recheckGrantButton"))
        }

        function test_connectThenWaitForApprovalInField() {
            compare(findChild(view, "stageText").text, "Connect Field Wallet to review and publish one public testimonial per account.")
            verify(!findChild(view, "textInput").enabled)
            verify(!findChild(view, "textInput").visible)
            findChild(view, "textInput").text = "Draft before connect"
            verify(visibleAndEnabled("connectButton"))
            verify(!findChild(view, "proposeButton").visible)
            findChild(view, "connectButton").clicked()
            compare(fakeBackend.calls, ["connect"])
            state("awaiting_connection", {})
            verify(findChild(view, "stageText").text.indexOf("Approve the connection in Field Wallet") === 0)
            verify(!findChild(view, "connectButton").visible)
            compare(findChild(view, "textInput").text, "Draft before connect")
            verify(!findChild(view, "textInput").enabled)
            verify(!findChild(view, "textInput").visible)
            findChild(view, "checkConnectionButton").clicked()
            compare(fakeBackend.calls, ["connect", "refresh_connection"])
            // Busy: one call at a time.
            fakeBackend.busy = true
            verify(!findChild(view, "checkConnectionButton").enabled)
        }

        function test_accountSelectionShowsOnlyAuthorizedAccounts() {
            state("connected", {})
            verify(findChild(view, "noAccountsText").visible)
            state("connected", {accounts: [a, b]})
            verify(!findChild(view, "noAccountsText").visible)
            var first = findChild(view, "account_" + a)
            var second = findChild(view, "account_" + b)
            verify(first && second)
            compare(view.base58FromAccountHex("00".repeat(32)), "1".repeat(32))
            verify(first.text.indexOf("Public account · ") === 0)
            verify(first.text.indexOf("aaaaaaaa") === -1)
            verify(!first.checked && !second.checked)
            compare(findChild(view, "proposeBlockerText").text, "Choose an account first.")
            second.clicked()
            compare(fakeBackend.selected, b)
            state("connected", {accounts: [a, b], selectedAccount: b})
            verify(findChild(view, "account_" + b).checked)
            findChild(view, "refreshAccountsButton").clicked()
            verify(fakeBackend.calls.indexOf("load_accounts") >= 0)
            // While a proposal is open the account is locked.
            state("awaiting_approval", {accounts: [a, b], selectedAccount: b, requestId: "21"})
            verify(!findChild(view, "account_" + a).enabled)
            verify(!findChild(view, "account_" + a).visible)
            verify(findChild(view, "statusAccount").visible)
        }

        function test_proposeSendsTextAndUsernameOnly() {
            state("connected", {accounts: [a], selectedAccount: a})
            var text = findChild(view, "textInput")
            var user = findChild(view, "usernameInput")
            var button = findChild(view, "proposeButton")
            verify(!button.enabled)
            compare(button.text, "Review in Field Wallet")
            compare(findChild(view, "proposeBlockerText").text, "Write the testimonial text.")
            text.text = "   "
            verify(!button.enabled)
            text.text = "<b>Field works</b>"
            verify(button.enabled)
            user.text = "u".repeat(65)
            verify(!button.enabled)
            compare(findChild(view, "proposeBlockerText").text, "The username is longer than 64 bytes.")
            user.text = "terricola"
            text.text = "é".repeat(257)          // 514 bytes
            verify(!button.enabled)
            compare(findChild(view, "textBytes").text, "514 / 512 bytes")
            text.text = "<b>Field works</b>"
            verify(button.enabled)
            button.clicked()
            compare(fakeBackend.proposed, ["<b>Field works</b>", "terricola"])
            // Empty username is allowed.
            user.text = ""
            button.clicked()
            compare(fakeBackend.proposed, ["<b>Field works</b>", ""])
        }

        function test_reviewHappensInFieldAndStatusFollows() {
            state("awaiting_approval", {accounts: [a], selectedAccount: a, requestId: "21"})
            var stage = findChild(view, "stageText")
            verify(stage.text.indexOf("Nothing has been sent") > 0)
            var idl = findChild(view, "idlStatusText")
            verify(idl.visible)
            compare(findChild(view, "refreshStatusButton").text, "Verify review details")
            state("awaiting_approval", {accounts: [a], selectedAccount: a, requestId: "21", idlStatus: "attached"})
            verify(stage.text.indexOf("Field Wallet → Requests") >= 0)
            compare(idl.visible, false)
            compare(findChild(view, "refreshStatusButton").text, "Refresh status")
            verify(!findChild(view, "refreshStatusButton").primaryAction)
            state("awaiting_approval", {accounts: [a], selectedAccount: a, requestId: "21", idlStatus: "program_idl_mismatch"})
            verify(idl.text.indexOf("Do not approve") > 0)
            state("awaiting_approval", {accounts: [a], selectedAccount: a, requestId: "21", idlStatus: "registry_not_fresh"})
            verify(idl.text.indexOf("does not create another request") > 0)
            state("awaiting_approval", {accounts: [a], selectedAccount: a, requestId: "21", idlStatus: "transport_failure"})
            compare(findChild(view, "refreshStatusButton").text, "Verify review details")
            verify(findChild(view, "refreshStatusButton").primaryAction)
            verify(!findChild(view, "proposeButton").visible)       // no second proposal
            verify(!findChild(view, "textInput").enabled)
            verify(!findChild(view, "textInput").visible)
            verify(!findChild(view, "usernameInput").visible)
            findChild(view, "refreshStatusButton").clicked()
            compare(fakeBackend.calls, ["refresh_status"])
            state("publishing", {accounts: [a], selectedAccount: a, requestId: "21"})
            verify(stage.text.indexOf("sending") > 0)
            state("submitted", {accounts: [a], selectedAccount: a, requestId: "21"})
            verify(stage.text.indexOf("not yet included") > 0)
            state("included", {accounts: [a], selectedAccount: a, requestId: "21"})
            compare(stage.text, "Included in a block. The public record has not been verified yet.")
            state("published", {accounts: [a], selectedAccount: a, requestId: "21", recordVerified: true,
                publishedRecord:{text:"Verified text",username:null,recovered:false}})
            compare(stage.text, "Your testimonial was verified on-chain.")
            verify(!findChild(view, "proposeButton").visible)
        }

        function test_rejectionAllowsANewProposal() {
            state("connected", {accounts: [a], selectedAccount: a})
            findChild(view, "textInput").text = "Draft retained"
            findChild(view, "usernameInput").text = "name"
            state("awaiting_approval", {accounts: [a], selectedAccount: a, requestId: "21"})
            verify(!findChild(view, "textInput").visible)
            state("rejected", {accounts: [a], selectedAccount: a, requestId: "21"})
            verify(findChild(view, "stageText").text.indexOf("Rejected in Field Wallet") === 0)
            compare(findChild(view, "textInput").text, "Draft retained")
            compare(findChild(view, "usernameInput").text, "name")
            verify(visibleAndEnabled("proposeButton"))
            compare(fakeBackend.calls, [])
        }

        function test_unknownOutcomesLockProposals() {
            state("unknown", {accounts: [a], selectedAccount: a, requestId: "21"})
            verify(findChild(view, "stageText").text.indexOf("will not propose it again") > 0)
            verify(!findChild(view, "proposeButton").visible)
            // A lost proposal reply: locked until a read-only refresh.
            state("unknown", {ok: false, error: "proposal_outcome_unknown", accounts: [a], selectedAccount: a})
            verify(!fakeBackend.proposalLocked) // SDK-level Unknown is sufficient
            verify(visibleAndEnabled("refreshStatusButton"))
            fakeBackend.proposalLocked = true // UI-level transport loss as well
            verify(findChild(view, "errorText").text.indexOf("reply was lost") > 0)
            verify(visibleAndEnabled("refreshStatusButton"))
            compare(findChild(view, "refreshStatusButton").text, "Check original proposal")
            findChild(view, "refreshStatusButton").clicked()
            compare(fakeBackend.calls, ["refresh_status"])
            verify(!findChild(view, "proposeButton").visible)
            verify(visibleAndEnabled("refreshStateButton"))
            // Even if the stage reads "connected", the lock keeps Propose off.
            state("connected", {accounts: [a], selectedAccount: a})
            findChild(view, "textInput").text = "x"
            verify(!findChild(view, "proposeButton").enabled)
            verify(!findChild(view, "proposeButton").visible)
            verify(!findChild(view, "textInput").visible)
            verify(visibleAndEnabled("refreshStateButton"))
            fakeBackend.proposalLocked = false
            verify(findChild(view, "proposeButton").enabled)
        }

        function test_refusalsAreNamedAndPlainText() {
            state("connected", {ok: false, error: "program_proposal_pending", accounts: [a], selectedAccount: a})
            compare(findChild(view, "errorText").text, "A proposal from this app is already waiting in Field Wallet.")
            state("connected", {ok: false, error: "program_zone_mismatch", accounts: [a], selectedAccount: a})
            compare(findChild(view, "errorText").text, "Field Wallet is not on the LEZ testnet zone.")
            state("connected", {ok: false, error: "testimonial_text_invalid", accounts: [a], selectedAccount: a})
            compare(findChild(view, "errorText").text, "The text has characters the program refuses.")
            state("connected", {ok: false, error: "<b>odd</b>", accounts: [a], selectedAccount: a})
            compare(findChild(view, "errorText").textFormat, Text.PlainText)
            verify(findChild(view, "errorText").text.indexOf("<b>odd</b>") > 0)
            fakeBackend.stateJson = "not json"
            compare(view.stage, "idle")
            verify(!findChild(view, "errorText").visible)
        }

        function test_busyStatusKeepsRequestAndOffersReadOnlyRefresh() {
            state("awaiting_approval", {ok: false, error: "operation_in_progress",
                accounts: [a], selectedAccount: a, requestId: "21"})
            verify(findChild(view, "stageText").text.indexOf("request 21") >= 0)
            verify(findChild(view, "errorText").text.indexOf("without proposing again") >= 0)
            verify(!visibleAndEnabled("proposeButton"))
            verify(visibleAndEnabled("refreshStatusButton"))
            findChild(view, "refreshStatusButton").clicked()
            compare(fakeBackend.calls, ["refresh_status"])
            state("submitted", {accounts: [a], selectedAccount: a, requestId: "21"})
            verify(findChild(view, "stageText").text.indexOf("not yet included") >= 0)
            verify(!visibleAndEnabled("proposeButton"))
            state("included", {accounts: [a], selectedAccount: a, requestId: "21"})
            verify(findChild(view, "stageText").text.indexOf("has not been verified yet") >= 0)
        }

        function test_noFeeOrSigningControlsInTheApp() {
            state("connected", {accounts: [a], selectedAccount: a})
            for (var name of ["capInput", "maxFeeInput", "approveButton", "publishButton", "feeText"])
                verify(findChild(view, name) === null)
        }
            function test_fieldThemeColorsAndStates() {
            // Ships its own tokens from the Basecamp "Field" palette.
            compare(view.color, Qt.color("#060B15"))
            state("idle", {})
            var connect = findChild(view, "connectButton")
            compare(connect.background.color, Qt.color("#52D2F1"))      // cyan primary
            compare(connect.contentItem.color, Qt.color("#060B15"))     // dark text
            fakeBackend.busy = true
            verify(!connect.enabled)
            compare(connect.background.color, Qt.color("#172C43"))      // muted, not white
            compare(connect.contentItem.color, Qt.color("#879CB6"))
            fakeBackend.busy = false
            state("published", {accounts: [a], selectedAccount: a, requestId: "21", recordVerified: true,
                publishedRecord:{text:"Verified text",username:null,recovered:false}})
            compare(findChild(view, "stageText").color, Qt.color("#4FE3C8"))   // mint
            state("connected", {ok: false, error: "permission_denied", accounts: [a], selectedAccount: a})
            compare(findChild(view, "errorText").color, Qt.color("#F281A0"))   // pink error
            state("connected", {ok: false, error: "wallet_not_open", accounts: [a], selectedAccount: a})
            compare(findChild(view, "errorText").color, Qt.color("#F2CB85"))   // amber warning
            var input = findChild(view, "usernameInput")
            verify(input.background.color !== Qt.color("#ffffff"))
            compare(input.background.color, Qt.color("#080F1B"))
        }
    }
}
