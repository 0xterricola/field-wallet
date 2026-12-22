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
        property bool walletBusy: false
        property bool walletSwitchBusy: false
        property bool keycardAvailable: false
        property bool keycardBusy: false
        property string keycardAccountId: ""
        property string keycardError: ""
        property bool sendBusy: false
        property string sendError: ""
        property string sendPreparedJson: ""
        property bool sendCancelBusy: false
        property string sendCancelError: ""
        property string sendCancelResult: ""
        property bool sendRecoveryBusy: false
        property string sendRecoveryError: ""
        property string sendPendingTransactionsJson: "[]"
        property string approvalTransactionsJson: "[]"
        property bool approvalBusy: false
        property string approvalError: ""
        property string approvalResult: ""
        property string connectionRequestsJson: "[]"
        property bool connectionBusy: false
        property string connectionError: ""
        property string testimonialSourceJson: ""
        property bool testimonialSourceBusy: false
        property int connectionApprovals: 0
        property int connectionRejections: 0
        property string approvedConnectionAccount: ""
        property int sourceVerifications: 0
        function refreshConnections() {}
        property string connectedAppsJson: ""
        property int connectedAppsRefreshes: 0
        property var lastDisconnect: []
        function refreshConnectedApps() { connectedAppsRefreshes++ }
        function disconnectApp(name, instance) { lastDisconnect = [name, instance] }
        function approveConnection(id, account) {
            connectionApprovals++
            approvedConnectionAccount = account
        }
        function rejectConnection(id) { connectionRejections++ }
        function verifyTestimonialSource(id) {
            sourceVerifications++
            testimonialSourceJson = JSON.stringify({ok: true,
                requestId: id, artifactStatus: "artifact_match_immutable",
                executionAuthorized: false})
        }
        property string accountId: "aaaaaaaaaaaaaaaa"
        property string accountKind: "public"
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
        property bool walletExecutionAvailable: false
        property bool walletShieldingAvailable: false
        property bool walletPrivateTransferAvailable: false
        property bool walletDeshieldingAvailable: false
        property string remoteActivityJson: ""
        property string remoteActivityError: ""
        property string remoteActivitySyncStatus: ""
        property bool remoteActivityBusy: false
        property int remoteActivitySyncs: 0
        function refreshRemoteActivity() {}
        function syncRemoteActivity(first) { remoteActivitySyncs++ }
        function rescanRemoteActivity(first) { remoteActivitySyncs++ }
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
        property string receiveDetailsJson: ""
        property int receiveRequests: 0
        property int receiveClears: 0
        property string lastReceiveAccount: ""
        function refreshReceiveDetails(id) { receiveRequests++; lastReceiveAccount = id }
        function clearReceiveDetails() { receiveClears++; receiveDetailsJson = "" }
        property var prepareCalls: []
        function prepareWalletSend(a, r, amount) { prepareCalls = prepareCalls.concat([[a, r, "", amount]]) }
        property string tokenDiscoveryJson: ""
        property string trackedAssetsJson: "[]"
        property string trackedAssetsError: ""
        property int tokenRefreshes: 0
        property var tokenCalls: []
        function discoverToken(account, definition) { tokenCalls = tokenCalls.concat([["discover", account, definition]]) }
        function clearTokenDiscovery() { tokenDiscoveryJson = "" }
        function trackDiscoveredToken() { tokenCalls = tokenCalls.concat([["track"]]) }
        function removeTrackedAsset(a, z, p, d) { tokenCalls = tokenCalls.concat([["remove", a, z, p, d]]) }
        function refreshTrackedAssets() { tokenRefreshes++ }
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
        property int signingReviews: 0
        property int maximumReviews: 0
        property string lastReviewMaximum: ""
        function reviewWalletSend(id) { reviews++; signingReviews++ }
        function reviewWalletSendWithMaximum(id, maxFee) {
            reviews++; maximumReviews++; lastReviewMaximum = maxFee
        }
        function resumePendingWalletSend(id) { resumedRequest = String(id) }
        function finishExecute(attempt, state, code) {
            sendExecuteBusy = false
            sendFeeReviewJson = ""
            if (state !== "refused")
                sendPreparedJson = ""
            sendExecuteOutcome = JSON.stringify({attempt: attempt, requestId: "42",
                state: state, code: code || "", reason: "", txHash: ""})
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
        function executeTransaction(id) { executes++ }
        function executeKeycardTransaction(id, pin) { executes++ }
        function rejectTransaction(id) {}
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
        property int assetRefreshes: 0
        function refreshAssets() { assetRefreshes++; walletRefreshes++ }
        property int privateSyncs: 0
        function syncPrivateBalance() { privateSyncs++ }
        function refreshKeycard() {}
        function refreshApprovals() {}
        property int pendingRefreshes: 0
        function refreshPendingWalletTransactions() { pendingRefreshes++ }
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
    TestCase {
        name: "AccountControls"
        when: windowShown

        function initTestCase() {
            tryCompare(view, "startupComplete", true, 10000)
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

        function enterExistingWalletOptions() {
            var primary = findChild(view, "recommendedWalletAction")
            var secondary = findChild(view, "landingSecondaryAction")
            var button = primary.text === "Choose wallet"
                ? primary : secondary
            clickOnboardingAction(button)
            tryCompare(view, "existingWalletOptionsVisible", true)
        }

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
            var prepares = fakeBackend.prepareCalls.length
            mouseClick(action, action.width / 2, action.height / 2)
            if (action.objectName === "sendConfirmButton")
                tryCompare(fakeBackend, "walletExecutes", executes + 1)
            else if (action.objectName === "sendReviewFeeButton")
                tryCompare(fakeBackend, "reviews", reviews + 1)
            else if (action.objectName === "sendPrepareButton")
                tryVerify(function() { return fakeBackend.prepareCalls.length === prepares + 1 })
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
            compare(findChild(view, "composeTestimonialButton"), null)
            var requests = findChild(view, "pendingProviderApprovalButton")
            compare(requests.text, "Requests")
            verify(requests.visible && !requests.enabled)
            // Bridge is not part of Field Wallet: no control, no placeholder.
            compare(findChild(view, "bridgeButton"), null)
            try {
                for (var i = 0; i < 2; ++i) {
                    fixture.width = i === 0 ? 1200 : 720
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
                            && Math.abs(requests.mapToItem(view, requests.width, 0).x
                                - actions.mapToItem(view, actions.width, 0).x) < 2
                            && requests.mapToItem(view, 0, 0).x > r.x + receive.width
                            && Math.abs(s.x - actions.mapToItem(view, 0, 0).x) < 2
                            && send.width > 0
                    })
                    if (i === 0) {
                        verify(actions.mapToItem(view, actions.width, 0).x <
                               activity.mapToItem(view, 0, 0).x)
                    }
                }
            } finally {
                fixture.width = oldWidth
            }
        }

        function test_requestsActionIsGrayWhenEmptyAndTealWithAPendingDot() {
            fakeBackend.approvalTransactionsJson = "[]"
            view.openedProviderApprovalKey = ""
            var requests = findChild(view, "pendingProviderApprovalButton")
            var send = findChild(view, "sendButton")
            tryVerify(function() { return requests.visible && !requests.enabled })
            verify(!requests.pending)
            verify(!requests.primaryAction)
            compare(requests.Accessible.name, "Requests: none pending")
            verify(Math.abs(requests.height - send.height) < 1 && Math.abs(requests.width - send.width) < 1)
            fakeBackend.approvalTransactionsJson = JSON.stringify([{
                requestId: "5", accountId: "11".repeat(32), destinationAccountId: "22".repeat(32),
                amountLe16Hex: "e8030000000000000000000000000000", type: "public_native_transfer",
                accountKind: "public", moduleName: "app_a", moduleInstance: ""}])
            tryVerify(function() { return requests.enabled && requests.pending && requests.primaryAction })
            compare(requests.Accessible.name, "Requests: pending app request")
            compare(requests.background.color, send.background.color)
            fakeBackend.approvalTransactionsJson = "[]"
            tryVerify(function() { return !requests.enabled && !requests.pending })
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
            view.connectedAppsOpen = false
            tryCompare(menu, "opened", false)
            mouseClick(selector)
            tryCompare(menu, "opened", true)
            mouseClick(findChild(menu, "manageWalletsMenuItem"))
            tryCompare(view, "walletHomeVisible", true)
            tryCompare(menu, "opened", false)
            view.walletHomeVisible = false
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
                // Unknown outcomes stay prominent above the list.
                var banner = findChild(view, "activityUnknownOutcomeBanner")
                verify(banner.visible)
                compare(findChild(view, "activityUnknownOutcomeText").text,
                        "1 request has an unknown outcome. It may have been sent: do not send it again.")
                tryVerify(function() { return banner.mapToItem(view, 0, 0).y < list.mapToItem(view, 0, 0).y })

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
            // Requests empty: gray, disabled, readable.
            tryVerify(function() { return !requests.enabled })
            verify(send.background.color !== requests.background.color)
            compare(requests.background.color, Qt.color("#080F1B"))
            // Requests pending: active like Send, violet dot.
            fakeBackend.approvalTransactionsJson = JSON.stringify([{
                requestId: "6", accountId: "11".repeat(32), destinationAccountId: "22".repeat(32),
                amountLe16Hex: "e8030000000000000000000000000000", type: "public_native_transfer",
                accountKind: "public", moduleName: "app_a", moduleInstance: ""}])
            tryVerify(function() { return requests.enabled })
            compare(requests.background.color, Qt.color("#52D2F1"))
            var dot = findChild(requests, "pendingRequestDot")
            verify(dot.visible)
            compare(dot.color, Qt.color("#9A80F0"))
            fakeBackend.approvalTransactionsJson = "[]"
            tryVerify(function() { return !requests.enabled })
            // Dialogs are navy, inputs dark, never default white.
            var send2 = findChild(view, "sendDialog")
            compare(send2.background.color, Qt.color("#0A1525"))
            // Status colors.
            compare(findChild(view, "activityUnknownOutcomeText").parent.border.color, Qt.color("#F2CB85"))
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

        // Candidate ef37cfb: repeating an unresolved payment is disclosed as a
        // new payment and does not block confirmation (the core still refuses
        // active or quarantined conflicts and never resends the earlier one).
        function test_intentionalRepeatWarningDoesNotDisableConfirmation() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            try {
                var notice = findChild(view, "sendConfirmButtonRepeatNotice")
                tryVerify(function() { return notice.visible })
                verify(notice.text.indexOf("new payment") < 0)
                var fee = JSON.parse(fakeBackend.sendFeeReviewJson)
                fee.equivalentUnresolved = true
                fakeBackend.sendFeeReviewJson = JSON.stringify(fee)
                tryVerify(function() { return notice.visible && notice.text.indexOf("both may settle") >= 0 })
                verify(notice.text.indexOf("new payment") >= 0)
                var confirm = findChild(view, "sendConfirmButton")
                tryVerify(function() { return confirm.enabled })
                compare(fakeBackend.walletExecutes, 0)
                mouseClick(confirm)
                compare(fakeBackend.walletExecutes, 1)
            } finally {
                send.close()
            }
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
        // Base units as the user types them in the current amount style.
        function amountText(baseUnits) {
            if (view.nativeAmountStyle !== "tokens")
                return baseUnits
            var digits = baseUnits
            while (digits.length <= 9)
                digits = "0" + digits
            var whole = digits.substring(0, digits.length - 9)
            var fraction = digits.substring(digits.length - 9).replace(/0+$/, "")
            return whole + (fraction.length ? "." + fraction : "")
        }

        function init() {
            view.nativeAmountStyle = "tokens"
            view.openedProviderApprovalKey = ""
            view.existingWalletOptionsVisible = false
            fakeBackend.walletState = "open"
            fakeBackend.savedWalletsJson = "[]"
            fakeBackend.configPath = "/test/config.json"
            fakeBackend.storagePath = "/test/storage.json"
            fakeBackend.accountKind = "public"
            fakeBackend.prepareCalls = []
            view.privacyMode = false
            fakeBackend.accountBusy = false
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
            fakeBackend.walletDiscoveryState = "ready"
            fakeBackend.sharedWalletState = "absent"
            fakeBackend.preferredWalletKey = ""
            view.createKind = ""
            view.advancedCreateOptions = false
            view.showCreateAnother = false
            view.importMode = ""
            view.walletHomeVisible = false
            view.walletHomeNotice = ""
            view.keycardActionsEnabled = false
            fakeBackend.pendingOpens = []
            fakeBackend.openAttempts = 0
            fakeBackend.walletExecutionAvailable = false
            fakeBackend.walletShieldingAvailable = false
            fakeBackend.walletPrivateTransferAvailable = false
            fakeBackend.walletDeshieldingAvailable = false
            fakeBackend.privateSyncs = 0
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
            fakeBackend.signingReviews = 0
            fakeBackend.maximumReviews = 0
            fakeBackend.lastReviewMaximum = ""
            fakeBackend.resumedRequest = ""
            fakeBackend.sendReviewUnresolvedJson = ""
            fakeBackend.reconciles = 0
            fakeBackend.reconciledRequest = ""
            fakeBackend.executes = 0
            fakeBackend.tokenDiscoveryJson = ""
            fakeBackend.trackedAssetsJson = "[]"
            fakeBackend.trackedAssetsError = ""
            fakeBackend.tokenCalls = []
        }
        function cleanup() {
            findChild(view, "tokenDiscoveryDialog").close()
            findChild(view, "accountMenu").close()
            findChild(view, "walletMenu").close()
            findChild(view, "accountManager").close()
            findChild(view, "zoneBindDialog").close()
            findChild(view, "pendingBackupDialog").close()
            findChild(view, "restoreRecoveryDialog").close()
            findChild(view, "unlockWalletDialog").close()
            var send = findChild(view, "sendDialog")
            fakeBackend.sendExecuteBusy = false
            fakeBackend.sendExecuteOutcome = ""
            send.executeAttempt = ""
            send.close()
        }
        function pendingEntry(id, account, outcome) {
            return {requestId: String(id), accountId: account, destinationAccountId: "22".repeat(32),
                    amountLe16Hex: "01" + "00".repeat(15), outcome: outcome, txHash: "",
                    pollable: false, feeReviewed: false}
        }
        function test_privacyToggleIsAnEyeAndNeverLocksTheWallet() {
            var button = findChild(view, "privacyButton")
            var icon = findChild(view, "privacyIcon")
            compare(icon.glyph, "eye")
            compare(button.Accessible.name, "Hide wallet contents")
            compare(button.Accessible.description, "Visual privacy only. Does not lock the wallet.")
            var opens = fakeBackend.opens
            mouseClick(button)
            tryCompare(view, "privacyMode", true)
            compare(icon.glyph, "eye-off")
            compare(button.Accessible.name, "Show wallet contents")
            // The wallet session is unchanged: still open, nothing reopened.
            compare(view.walletState, "open")
            compare(fakeBackend.walletState, "open")
            compare(fakeBackend.opens, opens)
            mouseClick(button)
            tryCompare(view, "privacyMode", false)
            compare(icon.glyph, "eye")
        }
        function test_privacyToggleWorksFromTheKeyboardAndHoldsFocus() {
            var button = findChild(view, "privacyButton")
            var receive = findChild(view, "receiveButton")
            receive.forceActiveFocus(Qt.MouseFocusReason)
            verify(!button.activeFocus)
            verify(button.border.width < 2)     // no focus ring without focus
            mouseMove(button, button.width / 2, button.height / 2)
            tryVerify(function() { return button.border.width === 1 })   // hover outline
            button.forceActiveFocus(Qt.TabFocusReason)
            verify(button.activeFocus)
            compare(button.border.width, 2)
            verify(Qt.colorEqual(button.border.color, view.cyan))
            keyClick(Qt.Key_Space)
            tryCompare(view, "privacyMode", true)
            // Hidden controls cannot be reached with Tab.
            keyClick(Qt.Key_Tab)
            verify(button.activeFocus)
            keyClick(Qt.Key_Backtab)
            verify(button.activeFocus)
            keyClick(Qt.Key_Return)
            tryCompare(view, "privacyMode", false)
            // Turning privacy on from anywhere moves focus to the toggle.
            receive.forceActiveFocus(Qt.TabFocusReason)
            view.privacyMode = true
            verify(button.activeFocus)
            view.privacyMode = false
            receive.forceActiveFocus(Qt.MouseFocusReason)
            verify(button.border.width < 2)
        }
        function connectedAppsView(apps) {
            return JSON.stringify({walletScope: "/test/storage.json", zoneId: "cc".repeat(32), apps: apps})
        }
        function connectedAppRepeaterItem(index) {
            return findChild(view, "connectedAppsRepeater").itemAt(index)
        }
        function childNamed(item, name) {
            var stack = [item]
            while (stack.length) {
                var node = stack.pop()
                if (node.objectName === name) return node
                for (var i = 0; i < node.children.length; ++i) stack.push(node.children[i])
            }
            return null
        }
        function test_connectedAppsShowGrantsAndConfirmBeforeDisconnecting() {
            var panel = findChild(view, "connectedAppsPanel")
            fakeBackend.connectedAppsRefreshes = 0
            fakeBackend.lastDisconnect = []
            fakeBackend.connectedAppsJson = connectedAppsView([
                {moduleName: "testimonial_demo", moduleInstance: "", grants: [
                    {accountId: "aa".repeat(32), accountKind: "public",
                     capabilities: ["account.identity.read", "public_program.propose"]}]},
                {moduleName: "other_app", moduleInstance: "2", grants: [
                    {accountId: "bb".repeat(32), accountKind: "public", capabilities: ["account.balance.read"]}]}])
            var item = findChild(view, "connectedAppsButton")
            verify(item.enabled)
            item.triggered()
            tryCompare(panel, "visible", true)
            compare(fakeBackend.connectedAppsRefreshes, 1)
            tryVerify(function() { return findChild(view, "connectedAppsRepeater").count === 2 })
            var first = connectedAppRepeaterItem(0)
            compare(childNamed(first, "connectedAppName").text, "testimonial_demo")
            compare(childNamed(connectedAppRepeaterItem(1), "connectedAppName").text, "other_app (2)")
            var grant = childNamed(first, "connectedAppGrant")
            verify(grant.text.indexOf("See the account address") > 0)
            verify(grant.text.indexOf("Propose Testimonial posts for review") > 0)

            // The first click only asks; nothing is disconnected yet.
            var button = childNamed(first, "connectedAppDisconnectButton")
            // Cards are positioned on the next frame.
            tryVerify(function() { return connectedAppRepeaterItem(1).y >= first.height })
            mouseClick(button)
            compare(fakeBackend.lastDisconnect.length, 0)
            verify(childNamed(first, "connectedAppConfirmText").visible)
            compare(button.text, "Disconnect now")
            // Keeping it connected cancels the confirmation.
            mouseClick(childNamed(first, "connectedAppCancelButton"))
            verify(!childNamed(first, "connectedAppConfirmText").visible)
            compare(fakeBackend.lastDisconnect.length, 0)
            // Confirming disconnects exactly that app.
            mouseClick(button)
            mouseClick(button)
            compare(fakeBackend.lastDisconnect[0], "testimonial_demo")
            compare(fakeBackend.lastDisconnect[1], "")
            findChild(view, "connectedAppsCloseButton").clicked()
            tryCompare(panel, "visible", false)
            fakeBackend.connectedAppsJson = ""
        }
        function test_connectedAppsEmptyErrorAndPrivacyStates() {
            var panel = findChild(view, "connectedAppsPanel")
            fakeBackend.connectedAppsJson = connectedAppsView([])
            view.openConnectedApps()
            tryCompare(panel, "visible", true)
            verify(findChild(view, "connectedAppsEmpty").visible)
            // A refused disconnect is explained in plain words.
            fakeBackend.connectionError = "permission_revocation_not_saved"
            var error = findChild(view, "connectedAppsError")
            tryVerify(function() { return error.visible })
            verify(error.text.indexOf("disconnect the app again after restarting") > 0)
            fakeBackend.connectionError = "wallet_context_changed"
            verify(error.text.indexOf("review the list again") > 0)
            fakeBackend.connectionError = ""
            // Unreadable data shows no apps at all.
            fakeBackend.connectedAppsJson = "{oops"
            compare(findChild(view, "connectedAppsRepeater").count, 0)
            verify(!findChild(view, "connectedAppsEmpty").visible)
            // Privacy mode hides and closes the panel.
            view.privacyMode = true
            verify(!panel.visible)
            view.privacyMode = false
            verify(!view.connectedAppsOpen)
            fakeBackend.connectedAppsJson = ""
        }

        function test_publicAddressVectorsAndSendBoundary() {
            var zero = "00".repeat(32)
            var hex = "00" + "ff".repeat(31)
            compare(view.base58FromAccountHex(zero), "1".repeat(32))
            compare(view.accountIdFromAddress("1".repeat(32)), zero)
            var encoded = view.base58FromAccountHex(hex)
            compare(view.accountIdFromAddress("Public/" + encoded), hex)
            compare(view.accountIdFromAddress(hex.toUpperCase()), hex)
            compare(view.accountIdFromAddress("1" + encoded), "")
            compare(view.accountIdFromAddress("Private/" + encoded), "")
            compare(view.accountIdFromAddress("0" + encoded), "")
            var send = findChild(view, "sendDialog")
            var recipient = findChild(view, "sendRecipientField")
            var oldAccounts = fakeBackend.accountsJson
            try {
                recipient.text = "Public/" + encoded
                compare(send.recipientAccountId, hex)
                verify(send.recipientValid)
                fakeBackend.accountsJson = JSON.stringify([{accountId: hex, accountKind: "private"}])
                verify(!send.recipientValid)
                recipient.text = hex
                verify(send.recipientValid)
                verify(send.ownedPrivateRecipient)
            } finally {
                recipient.text = ""
                fakeBackend.accountsJson = oldAccounts
            }
        }

        function tokenRow(state, extra) {
            var row = {accountId: "aa".repeat(32), zoneId: "cc".repeat(32),
                       programId: "77".repeat(32), definitionId: "11".repeat(32),
                       name: "Field Test Token", state: state}
            for (var key in extra)
                row[key] = extra[key]
            return row
        }
        function rowTexts(row) {
            var out = []
            var stack = [row]
            while (stack.length) {
                var item = stack.pop()
                if (item.text !== undefined && item.visible && typeof item.text === "string")
                    out.push(item.text)
                for (var i = 0; i < item.children.length; ++i)
                    stack.push(item.children[i])
            }
            return out.join(" | ")
        }
        function test_assetsShowVerifiedTokenBalancesAndReasons() {
            var list = findChild(view, "trackedAssetsList")
            fakeBackend.trackedAssetsJson = JSON.stringify([
                tokenRow("ready", {holdingStatus: "initialized", balanceRaw: "0"}),
                tokenRow("ready", {holdingStatus: "initialized", balanceRaw: "1234567", definitionId: "12".repeat(32)}),
                tokenRow("ready", {holdingStatus: "not_initialized", definitionId: "13".repeat(32)}),
                tokenRow("unverified_program", {holdingStatus: "initialized", definitionId: "14".repeat(32)}),
                tokenRow("unavailable", {definitionId: "15".repeat(32)}),
                tokenRow("checking", {definitionId: "16".repeat(32)}),
                tokenRow("other_zone", {definitionId: "17".repeat(32)})])
            // Another zone's token is not listed.
            tryCompare(list, "count", 6)
            var expected = ["0 raw units", "1234567 raw units", "Holding not initialized",
                            "Unverified program", "Balance unavailable", "Awaiting verification"]
            for (var i = 0; i < expected.length; ++i) {
                list.positionViewAtIndex(i, ListView.Contain)
                var row = list.itemAtIndex(i)
                tryVerify(function() { return row !== null })
                verify(rowTexts(row).indexOf(expected[i]) >= 0, rowTexts(row))
            }
            // A number appears only for a verified program and an initialized holding.
            verify(rowTexts(list.itemAtIndex(3)).indexOf("raw units") < 0)
            fakeBackend.trackedAssetsJson = "not json"
            tryCompare(list, "count", 0)
            fakeBackend.trackedAssetsJson = JSON.stringify([tokenRow("ready", {holdingStatus: "initialized", balanceRaw: "9"})])
            fakeBackend.accountKind = "private"
            tryCompare(list, "count", 0)
            verify(!findChild(view, "inspectTokenButton").visible)
            fakeBackend.accountKind = "public"
            tryCompare(list, "count", 1)
            var before = fakeBackend.tokenRefreshes
            fakeBackend.accountId = "bbbbbbbbbbbbbbbb"
            tryVerify(function() { return fakeBackend.tokenRefreshes > before })
            fakeBackend.accountId = "aaaaaaaaaaaaaaaa"
            fakeBackend.trackedAssetsJson = "[]"
        }
        function test_addTokenChecksThenTracksWithoutAnySendControl() {
            var dialog = findChild(view, "tokenDiscoveryDialog")
            var field = findChild(view, "tokenDefinitionField")
            var check = findChild(view, "checkTokenButton")
            var track = findChild(view, "trackDiscoveredTokenButton")
            var result = findChild(view, "tokenDiscoveryResultText")
            var add = findChild(view, "inspectTokenButton")
            verify(add.visible)
            mouseClick(add)
            tryCompare(dialog, "opened", true)
            compare(dialog.accountId, "aaaaaaaaaaaaaaaa")
            dialog.close()
            tryCompare(dialog, "opened", false)
            dialog.accountId = "aa".repeat(32)
            dialog.open()
            tryCompare(dialog, "opened", true)
            verify(!check.enabled)
            field.text = "11".repeat(32).toUpperCase()
            verify(check.enabled)
            verify(!track.enabled)
            check.clicked()
            compare(fakeBackend.tokenCalls[0][0], "discover")
            compare(fakeBackend.tokenCalls[0][2], "11".repeat(32))
            fakeBackend.tokenDiscoveryJson = JSON.stringify({state: "unable_to_verify", code: "token_definition_invalid"})
            verify(result.text.indexOf("token_definition_invalid") >= 0)
            verify(!track.enabled)
            var ready = tokenRow("ready", {holdingStatus: "initialized", balanceRaw: "0",
                                           programVerified: true, totalSupplyRaw: "1000"})
            fakeBackend.tokenDiscoveryJson = JSON.stringify(ready)
            verify(result.text.indexOf("Balance: 0 raw units") >= 0)
            verify(result.text.indexOf("Token sends are not available") >= 0)
            verify(track.enabled)
            // A result for another definition is never tracked.
            field.text = "12".repeat(32)
            verify(!track.enabled)
            field.text = "11".repeat(32)
            ready.programVerified = false
            fakeBackend.tokenDiscoveryJson = JSON.stringify(ready)
            verify(result.text.indexOf("Balance:") < 0)
            verify(result.text.indexOf("will not be shown") >= 0)
            track.clicked()
            compare(fakeBackend.tokenCalls[1][0], "track")
            tryCompare(dialog, "opened", false)
            compare(fakeBackend.tokenDiscoveryJson, "")
        }

        function test_receiveDistinguishesPublicAndPrivateAndRespectsPrivacy() {
            var dialog = findChild(view, "receiveDialog")
            var label = findChild(view, "receiveAccountLabel")
            var guidance = findChild(view, "receiveGuidance")
            var copy = findChild(view, "receiveCopyButton")
            dialog.accountId = "aa".repeat(32)
            dialog.accountKind = "public"
            dialog.open()
            tryCompare(dialog, "opened", true)
            try {
                compare(label.text, "Public account address")
                compare(dialog.displayedAddress, "CVDFLCAjXhVWiPXH9nTCTpCgVzmDVoiPzNJYuccr1dqB")
                compare(copy.text, "Copy account address")
                verify(guidance.text.indexOf("ordinary public transfers") >= 0)
                verify(copy.enabled)
                dialog.accountKind = "private"
                compare(label.text, "Private account identifier")
                verify(guidance.text.indexOf("Do not use it for Public Send") >= 0)
                view.privacyMode = true
                verify(!copy.enabled)
            } finally {
                view.privacyMode = false
                dialog.close()
            }
            tryCompare(dialog, "opened", false)
            compare(copy.text, "Copy identifier")
        }

        readonly property string receiveKeyedId:
            "05632aee65b44d0049d2bdef740a5528d4174a379147586752b5a3943a7bf809"
        function receiveReply(state, extra) {
            var r = {accountId: receiveKeyedId, state: state, zoneId: "cc".repeat(32), exists: true}
            for (var k in extra) r[k] = extra[k]
            return JSON.stringify(r)
        }
        function openReceive() {
            var dialog = findChild(view, "receiveDialog")
            fakeBackend.receiveRequests = 0
            fakeBackend.receiveClears = 0
            dialog.accountKind = "public"
            dialog.accountId = receiveKeyedId
            dialog.open()
            tryCompare(dialog, "opened", true)
            return dialog
        }
        function test_receiveShowsVerifiedDetailsAndKeepsAddressPrimary() {
            var dialog = openReceive()
            var status = findChild(view, "receiveAccountStatus")
            var copy = findChild(view, "receiveCopyButton")
            var key = findChild(view, "receiveCopyInitialKeyButton")
            var section = findChild(view, "receiveInitialKeySection")
            try {
                compare(fakeBackend.receiveRequests, 1)
                compare(fakeBackend.lastReceiveAccount, receiveKeyedId)
                compare(copy.text, "Copy account address")
                verify(!section.visible)
                fakeBackend.receiveDetailsJson = receiveReply("loading", {})
                verify(status.text.indexOf("Checking") === 0)

                fakeBackend.receiveDetailsJson = receiveReply("known_zero",
                    {balance: "0", initialKey: "00" + "07".repeat(32)})
                verify(status.text.indexOf("exists on the verified network") > 0)
                verify(section.visible)
                compare(key.text, "Copy verified initial public key")
                mouseClick(key)
                compare(key.text, "Copied initial public key")
                // The address stays the primary action and is unchanged.
                compare(dialog.displayedAddress, view.base58FromAccountHex(receiveKeyedId))
                verify(copy.enabled)

                fakeBackend.receiveDetailsJson = receiveReply("funded",
                    {balance: "1200", initialKey: "00" + "07".repeat(32)})
                compare(status.text, "Balance · " + view.formatBaseUnits("1200"))

                // Unknown: never "missing", no balance; the key needs a zone.
                fakeBackend.receiveDetailsJson = receiveReply("unknown",
                    {code: "existence_ambiguous", exists: false})
                verify(status.text.indexOf("unknown") > 0)
                verify(status.text.indexOf("does not say this account is missing") > 0)
                verify(findChild(view, "receiveRefreshButton").visible)
                verify(!section.visible)
                fakeBackend.receiveDetailsJson = JSON.stringify({accountId: receiveKeyedId,
                    state: "unknown", code: "zone_unverified", initialKey: "00" + "07".repeat(32)})
                verify(status.text.indexOf("network is verified") > 0)
                verify(!section.visible)
                fakeBackend.receiveDetailsJson = JSON.stringify({accountId: receiveKeyedId,
                    state: "unavailable", code: "receive_details_malformed"})
                compare(status.text, "Account details unavailable right now.")
            } finally {
                dialog.close()
            }
            tryCompare(dialog, "opened", false)
            verify(fakeBackend.receiveClears >= 1)
            compare(fakeBackend.receiveDetailsJson, "")
        }
        function test_receiveNeverShowsDetailsForAnotherAccountOrInPrivacyMode() {
            var dialog = openReceive()
            var status = findChild(view, "receiveAccountStatus")
            var section = findChild(view, "receiveInitialKeySection")
            try {
                // A reply naming another account is not shown.
                fakeBackend.receiveDetailsJson = JSON.stringify({accountId: "aa".repeat(32),
                    state: "funded", balance: "5", zoneId: "cc".repeat(32),
                    initialKey: "00" + "07".repeat(32)})
                compare(dialog.details, null)
                verify(!section.visible)

                fakeBackend.receiveDetailsJson = receiveReply("funded",
                    {balance: "5", initialKey: "00" + "07".repeat(32)})
                verify(section.visible)

                // Privacy Mode clears and hides; turning it off asks again.
                var clears = fakeBackend.receiveClears
                view.privacyMode = true
                verify(fakeBackend.receiveClears > clears)
                compare(fakeBackend.receiveDetailsJson, "")
                fakeBackend.receiveDetailsJson = receiveReply("funded",
                    {balance: "5", initialKey: "00" + "07".repeat(32)})   // late reply
                compare(dialog.details, null)
                verify(!section.visible)
                compare(status.text, "Account details hidden in Privacy Mode")
                var requests = fakeBackend.receiveRequests
                view.privacyMode = false
                compare(fakeBackend.receiveRequests, requests + 1)

                // Another account: cleared, and asked for the new one.
                clears = fakeBackend.receiveClears
                dialog.accountId = "aa".repeat(32)
                verify(fakeBackend.receiveClears > clears)
                compare(fakeBackend.lastReceiveAccount, "aa".repeat(32))
                compare(dialog.details, null)

                // Private accounts: no details request, no key.
                requests = fakeBackend.receiveRequests
                dialog.accountKind = "private"
                compare(fakeBackend.receiveRequests, requests)
                compare(dialog.details, null)
                verify(!findChild(view, "receiveAccountStatus").visible)
            } finally {
                view.privacyMode = false
                dialog.close()
            }
            tryCompare(dialog, "opened", false)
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
        // Candidate: a private balance is synchronized from Refresh assets
        // (the backend's refreshAssets synchronizes a private account first).
        function test_privateAccountOffersExplicitBalanceSync() {
            fakeBackend.accountsJson = '[{"accountId":"bbbbbbbbbbbbbbbb","accountKind":"private"}]'
            fakeBackend.accountId = "bbbbbbbbbbbbbbbb"
            fakeBackend.accountKind = "private"
            try {
                var refresh = findChild(findChild(view, "assetsPanel"), "refreshTrackedAssetsButton")
                tryVerify(function() { return refresh.visible && refresh.enabled })
                var before = fakeBackend.assetRefreshes
                revealInWallet(refresh)
                mouseClick(refresh)
                compare(fakeBackend.assetRefreshes, before + 1)
            } finally {
                fakeBackend.accountKind = "public"
                fakeBackend.accountId = "aaaaaaaaaaaaaaaa"
                fakeBackend.accountsJson = '[{"accountId":"aaaaaaaaaaaaaaaa","accountKind":"public"}]'
            }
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

            // Cleared synchronously, before the translucent overlay draws.
            compare(phrase.text, "")
            compare(password.text, "")
            compare(confirmField.text, "")
            compare(name.text, "restoretest")

            var label = findChild(view, "operationOverlayLabel")
            compare(label.text, "Restoring wallet: scanning the chain from the start. This can take several minutes. Keep Field open.")
            tryCompare(fakeBackend, "restores", 1)
            verify(fakeBackend.restoreForwarded)

            // The async restore keeps walletBusy set after dispatch; the
            // label must not fall back to "Creating wallet…".
            tryCompare(view, "operationPending", false)
            compare(label.text, "Restoring wallet: scanning the chain from the start. This can take several minutes. Keep Field open.")

            fakeBackend.walletBusy = false
            compare(view.walletBusyLabel, "")

            view.importMode = ""
            name.text = ""
            fakeBackend.walletState = "open"
        }

        function activityEntry(id, outcome, hash, pollable) {
            return {requestId: String(id), outcome: outcome,
                    accountId: "11".repeat(32), destinationAccountId: "22".repeat(32),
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
            // Newest first.
            compare(texts[0], "Not sent")
            compare(texts[1], "Unknown outcome · do not resend")
            compare(texts[2], "Rejected")
            compare(texts[3], "Reported included by sequencer · outcome not verified")
            compare(texts[4], "Submitted · waiting to appear on chain")
            compare(texts[5], "Prepared · not submitted")
            for (var i = 0; i < texts.length; ++i)
                verify(!/succe|confirm|complete/i.test(texts[i]), texts[i])
            compare(view.le16ToDecimal("e8030000000000000000000000000000"), "1000")
            compare(view.le16ToDecimal("ffffffffffffffffffffffffffffffff"),
                    "340282366920938463463374607431768211455")
            compare(view.le16ToDecimal("zz"), "?")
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
            var area = findChild(check, "activityCheckStatusMouse")
            var inList = check.mapToItem(list, 0, 0)
            console.log("check x", inList.x, "w", check.width, "list w", list.width, "list h", list.height, "list y", list.mapToItem(view, 0, 0).y,
                        "area enabled", area.enabled, "area w", area.width)
            verify(area.enabled)
            verify(inList.x >= 0 && inList.x + check.width <= list.width)
            mouseClick(check)
            tryCompare(fakeBackend, "polledRequest", "7")
            compare(check.text, "Checking…")
            fakeBackend.polledRequest = ""
            mouseClick(check)
            wait(50)
            compare(fakeBackend.polledRequest, "")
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
                         "golf", "hotel", "india", "juliet", "kilo", "lima"]
            fakeBackend.recoveryClears = 0
            fakeBackend.recoveryPhrase = words.join(" ")
            var overlay = findChild(view, "recoveryBackupOverlay")
            tryVerify(function() { return overlay.visible })
            verify(findChild(view, "recoveryWordGrid").visible)

            mouseClick(findChild(view, "recoveryWrittenButton"))
            tryVerify(function() { return overlay.verifying })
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
        }
        function test_amountsAreExactAndGrouped() {
            // Main's exact base-unit style (still selectable).
            view.nativeAmountStyle = "base_units"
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
            tryCompare(findChild(view, "balanceText"), "text", "5,000,000")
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
            compare(view.walletKindLabel({shared: true}), "  \u00b7  shared with other LEZ apps")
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
            compare(sharedRow.text, "Everyday  \u00b7  shared with other LEZ apps")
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
        function test_testimonialConnectionAndReviewRemainReadOnly() {
            var account = "aa".repeat(32)
            fakeBackend.accountsJson = JSON.stringify([
                {accountId: account, accountKind: "public"},
                {accountId: "bb".repeat(32), accountKind: "private"}])
            fakeBackend.connectionRequestsJson = JSON.stringify([{
                requestId: "a".repeat(32), moduleName: "testimonial_demo",
                moduleInstance: "", capabilities: ["account_identity_read", "public_program_propose"]}])
            tryVerify(function() { return findChild(view, "testimonialConnectionDialog").visible })
            verify(!findChild(view, "connectionApproveButton").enabled)
            mouseClick(findChild(view, "connectionAccountMouse"))
            compare(view.selectedConnectionAccount, account)
            mouseClick(findChild(view, "connectionApproveButton"))
            compare(fakeBackend.connectionApprovals, 1)
            compare(fakeBackend.approvedConnectionAccount, account)
            fakeBackend.connectionRequestsJson = "[]"

            fakeBackend.approvalTransactionsJson = JSON.stringify([{
                requestId: 9, type: "testimonial_review", moduleName: "testimonial_demo",
                moduleInstance: "", accountId: account, accountKind: "public",
                text: "Exact post", username: "test", publicationAvailable: false}])
            tryVerify(function() { return view.approvalIsTestimonial })
            compare(findChild(view, "testimonialPostText").text, "Exact post")
            tryVerify(function() { return fakeBackend.sourceVerifications > 0 })
            tryVerify(function() {
                return findChild(view, "testimonialSourceLabel").text.indexOf("artifact_match_immutable") >= 0
            })
            verify(!findChild(view, "approvalExecuteMouse").enabled)
            compare(fakeBackend.executes, 0)
            fakeBackend.approvalTransactionsJson = "[]"
            fakeBackend.accountsJson = '[{"accountId":"aaaaaaaaaaaaaaaa","accountKind":"public"}]'
        }
        function test_executionCapabilityMirrorsTheCorePolicy() {
            // Only wallet-originated, software-signed sends are ever
            // executable, and nothing is while submission is disabled.
            verify(view.executionPolicyAllows("wallet", "public", "software"))
            verify(!view.executionPolicyAllows("provider", "public", "software"))
            verify(!view.executionPolicyAllows("wallet", "public", "keycard"))
            verify(!view.executionPolicyAllows("wallet", "public", "unknown"))
            // A private software sender is allowed; its route is checked on
            // the prepared request (owned recipients only).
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
        // The only Public Send review: the user's maximum, checked without
        // signing; Core reports that no network estimate is available.
        function publicReview(maxCharge, height, requestId) {
            return JSON.stringify({requestId: requestId || "42", kind: "public",
                maxCharge: maxCharge, tip: "0", payer: "P", estimateUnavailable: true,
                limitChosenBy: "user", height: height || "5"})
        }
        function openReviewedSend(kind) {
            fakeBackend.zoneBindingJson = JSON.stringify({code: "zone_already_bound",
                pendingReopen: false, zoneId: "ab".repeat(32), channelId: "cd".repeat(32),
                genesisHash: "ef".repeat(32), network: "devnet", sequencer: "s", source: "pin"})
            var send = findChild(view, "sendDialog")
            send.accountId = "aaaaaaaaaaaaaaaa"
            send.accountKind = kind || "public"
            send.open()
            findChild(view, "sendRecipientField").text = sendRecipientId
            findChild(view, "sendAmountField").text = amountText("256")
            send.reviewing = true
            send.preparationRequested = true
            fakeBackend.sendPreparedJson = JSON.stringify({requestId: "42", kind: "public_native_transfer",
                accountId: "aaaaaaaaaaaaaaaa", destinationAccountId: sendRecipientId,
                amountLe16Hex: "00010000000000000000000000000000",
                signingSource: "software", status: "pending"})
            findChild(view, "sendMaxFeeField").text = amountText("1200")
            fakeBackend.sendFeeReviewJson = publicReview("1200")
            // From a private account a public request is never the prepared
            // route, so there is no review to wait for.
            if (send.accountKind === "public")
                tryVerify(function() { return send.feeReview !== null })
            return send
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
                compare(send.expectedTransferKind,
                        "public_to_owned_private_native_transfer")

                // A public request must not match a private recipient.
                verify(send.preparedTransaction === null)

                var prepared = JSON.parse(fakeBackend.sendPreparedJson)
                prepared.kind = "public_to_owned_private_native_transfer"
                fakeBackend.sendPreparedJson = JSON.stringify(prepared)

                verify(send.preparedTransaction !== null)
                verify(send.feeReview !== null)
                verify(send.confirmationSummary.indexOf(
                    "Route · Shield to your own private account") === 0)
                verify(findChild(view, "sendReviewRecipient").text
                    .indexOf("Owned private account · ") === 0)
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

        function test_networkActivityIsShownApartFromLocalRequests() {
            var coverage = findChild(view, "remoteActivityCoverage")
            var sync = findChild(view, "remoteActivitySyncButton")
            var rescan = findChild(view, "remoteActivityRescanButton")
            fakeBackend.remoteActivityJson = ""
            verify(coverage.text.indexOf("Network history unavailable") === 0)

            // Official Core: listing works, discovery does not; no sync control.
            fakeBackend.remoteActivityJson = JSON.stringify({ok: true,
                source: "persisted_sequencer_observations", finality: "unproven",
                blockZoneBinding: "unbound", completeHistory: false, zoneId: "ab".repeat(32),
                discoverySdkAvailable: false, coverage: null, transactions: []})
            compare(coverage.text, "No blocks scanned yet.")
            verify(!sync.visible)
            verify(!rescan.visible)

            // With saved coverage it is labelled partial and unproven.
            fakeBackend.remoteActivityJson = JSON.stringify({ok: true,
                source: "persisted_sequencer_observations", finality: "unproven",
                blockZoneBinding: "unbound", completeHistory: false, zoneId: "ab".repeat(32),
                discoverySdkAvailable: true,
                coverage: {firstBlock: "1", lastBlock: "32", inventoryMatches: true},
                transactions: []})
            verify(coverage.text.indexOf("Scanned blocks 1–32") === 0)
            verify(coverage.text.indexOf("Partial history · Finality unproven") > 0)
            fakeBackend.remoteActivityJson = ""
        }

        function test_privateSenderRoutesConfirmOnlyWithTheirCapabilityAndAReserve() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var originalAccounts = fakeBackend.accountsJson
            var send = openReviewedSend("private")
            try {
                // From a private account, a recipient outside the wallet is
                // not a route at all.
                compare(send.expectedTransferKind, "")
                verify(!send.recipientValid)
                verify(findChild(view, "sendPrivateSourceNotice").text
                    .indexOf("only to another of this wallet's own accounts") > 0)

                var accounts = JSON.parse(originalAccounts)
                accounts.push({accountId: sendRecipientId, accountKind: "private"})
                fakeBackend.accountsJson = JSON.stringify(accounts)
                compare(send.expectedTransferKind, "private_to_owned_private_native_transfer")
                verify(send.recipientValid)

                var prepared = JSON.parse(fakeBackend.sendPreparedJson)
                prepared.kind = "private_to_owned_private_native_transfer"
                fakeBackend.sendPreparedJson = JSON.stringify(prepared)
                // A private reserve, which the core marks as not a maximum.
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "private",
                    maxCharge: "5000", tip: "0", feeAtHead: "4000", payer: "P", height: "9",
                    chargeIsMaximum: false})
                tryVerify(function() { return send.feeReview !== null })
                verify(send.confirmationSummary.indexOf(
                    "Route · Private transfer to your own private account") === 0)
                verify(send.confirmationSummary.indexOf("The reserve is not a maximum") > 0)
                verify(send.confirmationSummary.indexOf("Maximum fee") < 0)

                var executions = fakeBackend.walletExecutes
                verify(!send.canConfirm)            // no route capability yet
                fakeBackend.walletShieldingAvailable = true
                verify(!send.canConfirm)            // another route's capability
                fakeBackend.walletPrivateTransferAvailable = true
                verify(send.canConfirm)

                // A review that presents the reserve as a maximum never confirms.
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "private",
                    maxCharge: "5000", tip: "0", feeAtHead: "4000", payer: "P", height: "9",
                    chargeIsMaximum: true})
                verify(!send.canConfirm)
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "private",
                    maxCharge: "5000", tip: "0", feeAtHead: "4000", payer: "P", height: "9",
                    chargeIsMaximum: false})
                tryVerify(function() { return send.canConfirm })
                send.confirmExecution()
                compare(fakeBackend.walletExecutes, executions + 1)

                // To an owned public account it is deshielding, with its own capability.
                accounts = JSON.parse(originalAccounts)
                accounts.push({accountId: sendRecipientId, accountKind: "public"})
                fakeBackend.accountsJson = JSON.stringify(accounts)
                compare(send.expectedTransferKind, "private_to_public_native_transfer")
                verify(!send.canConfirm)            // prepared route no longer matches
            } finally {
                fakeBackend.walletShieldingAvailable = false
                fakeBackend.walletPrivateTransferAvailable = false
                fakeBackend.walletDeshieldingAvailable = false
                fakeBackend.accountsJson = originalAccounts
                send.close()
            }
        }

        function test_shieldingNeedsExecutionAvailabilityToo() {
            // The shielding capability alone never opens confirmation.
            fakeBackend.walletExecutionAvailable = false
            fakeBackend.walletShieldingAvailable = true
            var send = openReviewedSend()
            var originalAccounts = fakeBackend.accountsJson
            try {
                var accounts = JSON.parse(originalAccounts)
                accounts.push({accountId: sendRecipientId, accountKind: "private"})
                fakeBackend.accountsJson = JSON.stringify(accounts)
                var prepared = JSON.parse(fakeBackend.sendPreparedJson)
                prepared.kind = "public_to_owned_private_native_transfer"
                fakeBackend.sendPreparedJson = JSON.stringify(prepared)
                verify(send.preparedTransaction !== null)
                verify(!root_shielding())
                verify(!send.canConfirm)
                verify(findChild(view, "sendShieldingNotice").text.indexOf("Fee preview only") > 0)
            } finally {
                fakeBackend.walletShieldingAvailable = false
                fakeBackend.accountsJson = originalAccounts
                send.close()
            }
        }
        function root_shielding() { return view.shieldingSubmissionEnabled }

        function test_confirmationShowsEveryAmountBeforeConfirming() {
            // Main's exact base-unit style (still selectable).
            view.nativeAmountStyle = "base_units"
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            var summary = findChild(view, "sendConfirmSummary")
            verify(summary.visible)
            verify(summary.text.indexOf("Recipient · " + sendRecipientId) >= 0)
            verify(summary.text.indexOf("Amount · 256 base units") >= 0)
            verify(summary.text.indexOf("Network · devnet") >= 0)
            verify(summary.text.indexOf("Network fee estimate unavailable") >= 0)
            verify(summary.text.indexOf("Estimated fee") < 0)
            verify(summary.text.indexOf("Maximum fee you approve · 1,200 base units") >= 0)
            compare(send.feeRows[0].value, "Not available")   // Public Send: no estimate without signing
            verify(summary.text.indexOf("Total maximum debit · 1,456 base units") >= 0)
            verify(!findChild(view, "sendSubmissionNotice").visible)

            var confirm = findChild(view, "sendConfirmButton")
            compare(confirm.text, "Confirm and send")
            verify(confirm.enabled)
            mouseClick(confirm)
            compare(fakeBackend.walletExecutes, 1)
            compare(fakeBackend.lastExecuteRequest, "42")
            compare(fakeBackend.lastExecuteAttempt, send.executeAttempt)
            // Never the provider approval endpoint.
            compare(fakeBackend.executes, 0)

            // No duplicate submission while waiting, by click or by call.
            verify(send.executePending)
            verify(!confirm.enabled)
            compare(confirm.text, "Sending…")
            send.confirmExecution()
            mouseClick(confirm)
            compare(fakeBackend.walletExecutes, 1)
            verify(!findChild(view, "sendCloseButton").enabled)
            verify(!findChild(view, "sendReviewFeeButton").enabled)
            compare(send.closePolicy, 0)  // Popup.NoAutoClose
        }
        function test_confirmationStaysDisabledWhileCoreGatesAreClosed() {
            var send = openReviewedSend()
            verify(findChild(view, "sendConfirmSummary").visible)
            var confirm = findChild(view, "sendConfirmButton")
            compare(confirm.text, "Submission not enabled")
            verify(!confirm.enabled)
            send.confirmExecution()
            compare(fakeBackend.walletExecutes, 0)
            var notice = findChild(view, "sendSubmissionNotice")
            verify(notice.visible)
            verify(notice.text.indexOf("submission_disabled") >= 0)
            verify(findChild(view, "sendConfirmBlocker").text.indexOf("turned off") >= 0)

            fakeBackend.walletExecutionBlocker = "fee_policy_unapproved"
            tryVerify(function() {
                return findChild(view, "sendConfirmBlocker").text.indexOf("no fee review for this route") >= 0 })
            verify(!confirm.enabled)

            // Testnet-only build outside its environment: explained, disabled.
            fakeBackend.walletExecutionBlocker = "testnet_wallet_outside_disposable_root"
            tryVerify(function() {
                return findChild(view, "sendConfirmBlocker").text.indexOf("disposable test environment") >= 0 })
            verify(!confirm.enabled)
            fakeBackend.walletExecutionBlocker = "testnet_isolation_unverified"
            tryVerify(function() {
                return findChild(view, "sendConfirmBlocker").text.indexOf("verified this session's isolation") >= 0 })
            verify(!confirm.enabled)
            fakeBackend.walletExecutionBlocker = "testnet_isolation_revoked"
            tryVerify(function() {
                return findChild(view, "sendConfirmBlocker").text.indexOf("no longer confirms") >= 0 })
            verify(!confirm.enabled)
            fakeBackend.walletExecutionBlocker = "testnet_submission_not_requested"
            tryVerify(function() {
                return findChild(view, "sendSubmissionNotice").text.indexOf("explicitly enables it") >= 0 })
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
                    .text.indexOf("no longer confirms") >= 0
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
            fakeBackend.sendFeeReviewJson = publicReview("1200", "5", "41")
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
        function test_outcomesAreCorrelatedAndInclusionIsNotSuccess() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            mouseClick(findChild(view, "sendConfirmButton"))
            var attempt = send.executeAttempt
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
        function test_publicRecipientGuidanceChecksFormatOnly() {
            var send = findChild(view, "sendDialog")
            send.accountId = "aaaaaaaaaaaaaaaa"
            send.accountKind = "public"
            send.open()
            var field = findChild(view, "sendRecipientField")
            var hint = findChild(view, "sendPublicRecipientGuidance")
            field.text = "bad address"
            tryCompare(hint, "visible", false)
            field.text = sendRecipientId
            tryCompare(hint, "visible", true)
            verify(hint.text.indexOf("format checked only") >= 0)
            var accounts = JSON.parse(fakeBackend.accountsJson)
            accounts.push({accountId: sendRecipientId, accountKind: "private"})
            fakeBackend.accountsJson = JSON.stringify(accounts)
            tryCompare(hint, "visible", false)
        }
        // Rows as rendered: label, value and note of each Repeater delegate.
        function renderedFeeRows() {
            var repeater = findChild(view, "sendReviewRows")
            var rows = []
            for (var i = 0; i < repeater.count; ++i) {
                var item = repeater.itemAt(i)
                var row = {key: item.objectName.replace("sendReviewRow_", "")}
                var stack = [item]
                while (stack.length) {
                    var node = stack.pop()
                    if (node.objectName === "sendReviewRowLabel") row.label = node.text
                    if (node.objectName === "sendReviewRowValue") row.value = node.text
                    if (node.objectName === "sendReviewRowNote") row.note = node.text
                    for (var c = 0; c < node.children.length; ++c) stack.push(node.children[c])
                }
                rows.push(row)
            }
            return rows
        }
        function rowKeys(rows) { return rows.map(function(r) { return r.key }).join(",") }
        function rowByKey(rows, key) {
            for (var i = 0; i < rows.length; ++i) if (rows[i].key === key) return rows[i]
            return null
        }
        function preparePrivateRoute(send, recipientKind, kind, review) {
            var accounts = JSON.parse(fakeBackend.accountsJson)
            accounts.push({accountId: sendRecipientId, accountKind: recipientKind})
            fakeBackend.accountsJson = JSON.stringify(accounts)
            var prepared = JSON.parse(fakeBackend.sendPreparedJson)
            prepared.kind = kind
            fakeBackend.sendPreparedJson = JSON.stringify(prepared)
            fakeBackend.sendFeeReviewJson = JSON.stringify(review)
            tryVerify(function() { return send.feeReview !== null })
        }
        function test_publicSendFeeRowsShowAnEnforcedLimit() {
            // Main's exact base-unit style (still selectable).
            view.nativeAmountStyle = "base_units"
            var send = openReviewedSend()
            tryVerify(function() { return findChild(view, "sendReviewRows").count === 4 })
            var rows = renderedFeeRows()
            compare(rowKeys(rows), "estimate,limit,payer,debit")
            compare(rowByKey(rows, "estimate").value, "Not available")
            verify(rowByKey(rows, "estimate").note.indexOf("only estimate this fee by signing") > 0)
            compare(rowByKey(rows, "limit").label, "Fee limit (enforced)")
            compare(rowByKey(rows, "limit").value, "1,200 base units")
            verify(rowByKey(rows, "limit").note.indexOf("can never exceed this") > 0)
            compare(rowByKey(rows, "payer").label, "Fee payer")
            compare(rowByKey(rows, "payer").value, "P")
            compare(rowByKey(rows, "debit").label, "Maximum total debit")
            compare(rowByKey(rows, "debit").value, "1,456 base units")
            for (var i = 0; i < rows.length; ++i)
                verify(rows[i].label.indexOf("reserve") < 0)
            verify(findChild(view, "sendFeeReviewDetails").visible)
            // The payer is named as this account when it is.
            fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "public",
                maxCharge: "1200", tip: "0", payer: "aaaaaaaaaaaaaaaa", estimateUnavailable: true,
                limitChosenBy: "user", height: "5"})
            tryVerify(function() { return send.feeRows.length > 2 && send.feeRows[2].value === "aaaaaaaaaaaaaaaa · this account" })
            // Display only: nothing was reviewed, signed or executed by the rows.
            compare(fakeBackend.signingReviews, 0)
            compare(fakeBackend.walletExecutes, 0)
            compare(fakeBackend.executes, 0)
            send.close()
        }
        function test_privateRoutesShowAFeeReserveNotALimit() {
            // Main's exact base-unit style (still selectable).
            view.nativeAmountStyle = "base_units"
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            fakeBackend.walletPrivateTransferAvailable = true
            fakeBackend.walletDeshieldingAvailable = true
            var originalAccounts = fakeBackend.accountsJson
            var send = openReviewedSend("private")
            try {
                var review = {requestId: "42", kind: "private", maxCharge: "5000", tip: "0",
                    feeAtHead: "4000", payer: "aaaaaaaaaaaaaaaa", height: "9", chargeIsMaximum: false}
                preparePrivateRoute(send, "private", "private_to_owned_private_native_transfer", review)
                tryVerify(function() { return findChild(view, "sendReviewRows").count === 4 })
                var rows = renderedFeeRows()
                compare(rowKeys(rows), "estimate,reserve,payer,debit")
                compare(rowByKey(rows, "estimate").value, "4,000 base units")
                compare(rowByKey(rows, "reserve").label, "Fee reserve (not a limit)")
                compare(rowByKey(rows, "reserve").value, "5,000 base units")
                verify(rowByKey(rows, "reserve").note.indexOf(
                    "The fee is recalculated at submission and could be higher.") === 0)
                compare(rowByKey(rows, "debit").label, "Amount plus reserve (not a maximum)")
                compare(rowByKey(rows, "debit").value, "5,256 base units")
                for (var i = 0; i < rows.length; ++i) {
                    verify(rows[i].label.indexOf("enforced") < 0)
                    verify(rows[i].label.indexOf("Maximum") < 0)
                }
                // Unchanged gate: the reserve review still confirms as before.
                verify(send.canConfirm)

                // A private review that claims to be a maximum is still shown
                // as a reserve, and still never confirms.
                review.chargeIsMaximum = true
                fakeBackend.sendFeeReviewJson = JSON.stringify(review)
                tryVerify(function() { return !send.canConfirm })
                compare(send.feeRows[1].label, "Fee reserve (not a limit)")

                // Deshielding to an owned public account: the same reserve rows.
                review.chargeIsMaximum = false
                fakeBackend.accountsJson = originalAccounts
                preparePrivateRoute(send, "public", "private_to_public_native_transfer", review)
                tryVerify(function() { return send.feeRows.length === 4 })
                compare(rowKeys(send.feeRows), "estimate,reserve,payer,debit")
                compare(send.feeRows[1].label, "Fee reserve (not a limit)")
                verify(send.feeRows[1].note.indexOf("could be higher") > 0)
            } finally {
                fakeBackend.walletPrivateTransferAvailable = false
                fakeBackend.walletDeshieldingAvailable = false
                fakeBackend.accountsJson = originalAccounts
                send.close()
            }
        }
        function test_feeRowsNeverShowMissingValuesAsZero() {
            // Main's exact base-unit style (still selectable).
            view.nativeAmountStyle = "base_units"
            fakeBackend.walletShieldingAvailable = true
            var originalAccounts = fakeBackend.accountsJson
            var send = openReviewedSend()
            try {
                // A shielding review (public payer) with no estimate, limit or payer.
                preparePrivateRoute(send, "private", "public_to_owned_private_native_transfer",
                    {requestId: "42", kind: "public", tip: "0", height: "5"})
                tryVerify(function() { return send.feeRows.length === 4 })
                compare(rowKeys(send.feeRows), "estimate,limit,payer,debit")
                for (var i = 0; i < send.feeRows.length; ++i) {
                    compare(send.feeRows[i].value, "Not available")
                    verify(send.feeRows[i].value.indexOf("0") < 0)
                }
                // With values, shielding shows its estimate and limit.
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "public",
                    tip: "0", feeAtHead: "700", maxCharge: "900", payer: "P", height: "5"})
                tryVerify(function() { return send.feeRows.length > 0 && send.feeRows[0].value === "700 base units" })
                compare(send.feeRows[1].value, "900 base units")
                compare(send.feeRows[3].value, "1,156 base units")
                // A real zero is shown as zero; only absence is "Not available".
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "public",
                    tip: "0", feeAtHead: "0", maxCharge: "900", payer: "P", height: "5"})
                tryVerify(function() { return send.feeRows.length > 0 && send.feeRows[0].value === "0 base units" })
                // Malformed values are not numbers either.
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "public",
                    tip: "0", feeAtHead: "-5", maxCharge: "1e3", payer: "", height: "5"})
                tryVerify(function() { return send.feeRows.length > 0 && send.feeRows[0].value === "Not available" })
                compare(send.feeRows[1].value, "Not available")
                compare(send.feeRows[2].value, "Not available")
                compare(send.feeRows[3].value, "Not available")
                // A review of unknown kind shows no limit at all.
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "other",
                    maxCharge: "900", payer: "P"})
                tryVerify(function() { return send.feeRows.length === 1 })
                compare(send.feeRows[0].key, "terms")
                compare(send.feeRows[0].value, "Not available")
                verify(!send.feeIsLimit && !send.feeIsReserve)
                // A private review with missing values: still a reserve, never zero.
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "private",
                    chargeIsMaximum: false})
                tryVerify(function() { return send.feeIsReserve })
                compare(send.feeRows[1].label, "Fee reserve (not a limit)")
                compare(send.feeRows[0].value, "Not available")
                compare(send.feeRows[1].value, "Not available")
                compare(send.feeRows[3].value, "Not available")
            } finally {
                fakeBackend.walletShieldingAvailable = false
                fakeBackend.accountsJson = originalAccounts
                send.close()
            }
        }
        function test_unknownOutcomeKeepsItsWarningAndDropsTheFeeRows() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            tryVerify(function() { return send.feeRows.length === 4 })
            mouseClick(findChild(view, "sendConfirmButton"))
            fakeBackend.finishExecute(send.executeAttempt, "indeterminate", "fee_review_changed")
            var outcome = findChild(view, "sendExecuteOutcomeText")
            tryVerify(function() { return outcome.text.indexOf("Unknown outcome") === 0 })
            verify(outcome.text.indexOf("Do not resend. Check Activity.") > 0)
            // No fee row survives to suggest what was charged.
            compare(send.feeRows.length, 0)
            // Even if the review were still present, an unknown outcome hides it.
            fakeBackend.sendPreparedJson = JSON.stringify({requestId: "42", kind: "public_native_transfer",
                accountId: "aaaaaaaaaaaaaaaa", destinationAccountId: sendRecipientId,
                amountLe16Hex: "00010000000000000000000000000000",
                signingSource: "software", status: "pending"})
            fakeBackend.sendFeeReviewJson = publicReview("1200")
            verify(send.feeReview !== null)
            verify(send.executeFinished)
            compare(send.feeRows.length, 0)
            verify(outcome.text.indexOf("Do not resend. Check Activity.") > 0)
            fakeBackend.sendPreparedJson = ""
            fakeBackend.sendFeeReviewJson = ""
            verify(!findChild(view, "sendFeeReviewDetails").visible)
            compare(findChild(view, "sendReviewRows").count, 0)
            // An unknown fee preview keeps its own warning too.
            send.close()
            var again = openReviewedSend()
            fakeBackend.sendFeeReviewJson = ""
            fakeBackend.sendPreparedJson = ""
            fakeBackend.sendReviewError = "review: indeterminate: fee_review_unverified"
            var notice = findChild(view, "sendReviewIndeterminate")
            tryVerify(function() { return notice.visible })
            verify(notice.text.indexOf("Unknown outcome") === 0)
            verify(notice.text.indexOf("check Activity") > 0)
            compare(again.feeRows.length, 0)
            fakeBackend.sendReviewError = ""
            again.close()
        }
        function test_indeterminateOutcomeOffersNoRetryOrCancel() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            mouseClick(findChild(view, "sendConfirmButton"))
            fakeBackend.finishExecute(send.executeAttempt, "indeterminate", "fee_review_changed")
            var outcome = findChild(view, "sendExecuteOutcomeText")
            tryVerify(function() { return outcome.text.indexOf("Unknown outcome") === 0 })
            verify(outcome.text.indexOf("Do not resend") >= 0)
            verify(outcome.text.indexOf("cannot be retried or cancelled") >= 0)
            verify(outcome.text.indexOf("Check Activity") >= 0)
            verify(outcome.text.indexOf("Nothing was sent") < 0)
            verify(!findChild(view, "sendConfirmButton").visible)
            verify(!send.canConfirm)
            // The prepared request is gone, so no review or cancel control.
            verify(!findChild(view, "sendReviewFeeButton").visible)
            // Only pending requests are listed for review; this one is not.
            compare(send.recoveredPending.length, 0)
        }
        function test_shieldingShowsNetworkFeeAndAsksAgainWhenItRises() {
            // Main's exact base-unit style (still selectable).
            view.nativeAmountStyle = "base_units"
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            fakeBackend.walletShieldingAvailable = true
            var send = openReviewedSend()
            var originalAccounts = fakeBackend.accountsJson
            try {
                var accounts = JSON.parse(originalAccounts)
                accounts.push({accountId: sendRecipientId, accountKind: "private"})
                fakeBackend.accountsJson = JSON.stringify(accounts)
                var prepared = JSON.parse(fakeBackend.sendPreparedJson)
                prepared.kind = "public_to_owned_private_native_transfer"
                fakeBackend.sendPreparedJson = JSON.stringify(prepared)
                // A network fee far above any public-transfer limit is shown
                // and left to the user; no wallet ceiling blocks it.
                fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "public",
                    maxCharge: "8390525", tip: "0", feeAtHead: "5163400", payer: "P", height: "5"})
                tryVerify(function() { return send.canConfirm })
                verify(send.confirmationSummary.indexOf(
                    "Maximum fee · " + view.formatBaseUnits("8390525")) > 0)
                verify(send.confirmationSummary.indexOf(
                    "Estimated fee · " + view.formatBaseUnits("5163400")) > 0)

                mouseClick(findChild(view, "sendConfirmButton"))
                compare(fakeBackend.walletExecutes, 1)
                fakeBackend.finishExecute(send.executeAttempt, "refused",
                    "fee_review_cap_below_reserve")
                var outcome = findChild(view, "sendExecuteOutcomeText")
                tryVerify(function() { return outcome.text.indexOf("Not sent.") === 0 })
                verify(outcome.text.indexOf("above the maximum fee you approved") >= 0)
                verify(outcome.text.indexOf("Review the fee again") >= 0)
                verify(outcome.text.indexOf("balance") < 0)
                // Fresh approval is required: nothing can be confirmed until
                // a new review arrives.
                verify(!findChild(view, "sendConfirmButton").enabled)
                mouseClick(findChild(view, "sendReviewFeeButton"))
                compare(fakeBackend.reviews, 1)
            } finally {
                fakeBackend.walletShieldingAvailable = false
                fakeBackend.accountsJson = originalAccounts
                send.close()
            }
        }
        function test_publicSendAboveTheOldCapIsShownAndLeftToTheUser() {
            // Main's exact base-unit style (still selectable).
            view.nativeAmountStyle = "base_units"
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            try {
                // Above the removed 20000 limit: the user's maximum is
                // reviewed and the user decides.
                findChild(view, "sendMaxFeeField").text = amountText("20001")
                verify(!send.canConfirm)  // the 1200 review no longer applies
                mouseClick(findChild(view, "sendReviewFeeButton"))
                compare(fakeBackend.lastReviewMaximum, "20001")
                compare(fakeBackend.signingReviews, 0)
                fakeBackend.sendFeeReviewJson = publicReview("20001")
                tryVerify(function() { return send.canConfirm })
                verify(send.confirmationSummary.indexOf(
                    "Maximum fee you approve · " + view.formatBaseUnits("20001")) > 0)
                verify(send.confirmationSummary.indexOf("Network fee estimate unavailable") > 0)
                mouseClick(findChild(view, "sendConfirmButton"))
                compare(fakeBackend.walletExecutes, 1)
                // The network fee rose past the approval: nothing sent, and a
                // fresh review is required before confirming again.
                fakeBackend.finishExecute(send.executeAttempt, "refused",
                    "fee_review_cap_below_reserve")
                var outcome = findChild(view, "sendExecuteOutcomeText")
                tryVerify(function() { return outcome.text.indexOf("Not sent.") === 0 })
                verify(outcome.text.indexOf("above the maximum fee you approved") >= 0)
                verify(!findChild(view, "sendConfirmButton").enabled)
                mouseClick(findChild(view, "sendReviewFeeButton"))
                compare(fakeBackend.reviews, 2)
                compare(fakeBackend.signingReviews, 0)
            } finally {
                send.close()
            }
        }
        function test_regressedFeeDataAsksForFreshReview() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            try {
                mouseClick(findChild(view, "sendConfirmButton"))
                compare(fakeBackend.walletExecutes, 1)
                fakeBackend.finishExecute(send.executeAttempt, "refused", "fee_state_regressed")
                var outcome = findChild(view, "sendExecuteOutcomeText")
                tryVerify(function() { return outcome.text.indexOf("Not sent.") === 0 })
                verify(outcome.text.indexOf("older than your review") >= 0)
                verify(outcome.text.indexOf("Review the fee again") >= 0)
                verify(!findChild(view, "sendConfirmButton").enabled)
            } finally {
                send.close()
            }
        }
        function test_refusedAndRejectedOutcomesAreExplained() {
            // Main's exact base-unit style (still selectable).
            view.nativeAmountStyle = "base_units"
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            mouseClick(findChild(view, "sendConfirmButton"))
            fakeBackend.finishExecute(send.executeAttempt, "refused", "fee_exceeds_review")
            var outcome = findChild(view, "sendExecuteOutcomeText")
            tryVerify(function() { return outcome.text.indexOf("Not sent.") === 0 })
            verify(outcome.text.indexOf("The fee changed since your review") >= 0)
            // Refused: still pending, but a new review is needed first.
            var confirm = findChild(view, "sendConfirmButton")
            verify(confirm.visible)
            verify(!confirm.enabled)
            mouseClick(findChild(view, "sendReviewFeeButton"))
            compare(fakeBackend.reviews, 1)
            compare(send.executeAttempt, "")
            fakeBackend.sendFeeReviewJson = publicReview("1200", "6")
            tryVerify(function() { return confirm.enabled })

            mouseClick(confirm)
            fakeBackend.finishExecute(send.executeAttempt, "rejected", "execution_failed")
            tryVerify(function() { return outcome.text.indexOf("Rejected") === 0 })
            verify(outcome.text.indexOf("not executed") >= 0)
            verify(!findChild(view, "sendConfirmButton").visible)
        }
        function test_publicSendIsReviewedWithTheUsersMaximumWithoutSigning() {
            // Main's exact base-unit style (still selectable).
            view.nativeAmountStyle = "base_units"
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            fakeBackend.sendFeeReviewJson = ""
            var field = findChild(view, "sendMaxFeeField")
            var review = findChild(view, "sendReviewFeeButton")
            verify(field.visible)
            verify(findChild(view, "sendMaxFeeNotice").text.indexOf(
                "Network fee estimate unavailable") === 0)
            for (var bad of ["", "0", "01", "-1", "1.5", "9".repeat(40)]) {
                field.text = bad
                verify(!review.enabled)
            }
            field.text = "1200"
            verify(review.enabled)
            mouseClick(review)
            // Only the unsigned review; the signing preview is never used.
            compare(fakeBackend.maximumReviews, 1)
            compare(fakeBackend.lastReviewMaximum, "1200")
            compare(fakeBackend.signingReviews, 0)
            fakeBackend.sendReviewBusy = true
            verify(findChild(view, "sendReviewFeeButton").text.indexOf("Reviewing") === 0)
            fakeBackend.sendReviewBusy = false
            compare(fakeBackend.walletExecutes, 0)
        }
        function test_publicSendIgnoresSigningPreviewsAndEditedMaximums() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            verify(send.canConfirm)
            // A signed dry-run preview is not a Public Send review.
            fakeBackend.sendFeeReviewJson = JSON.stringify({requestId: "42", kind: "public",
                maxCharge: "1200", tip: "0", feeAtHead: "900", payer: "P", height: "5"})
            tryVerify(function() { return send.feeReview === null })
            verify(!send.canConfirm)
            compare(findChild(view, "sendConfirmSummary").text, "")
            fakeBackend.sendFeeReviewJson = publicReview("1200")
            tryVerify(function() { return send.canConfirm })
            // Approval binds the exact maximum: editing it voids the review.
            findChild(view, "sendMaxFeeField").text = amountText("1201")
            verify(send.feeReview === null)
            verify(!send.canConfirm)
            send.confirmExecution()
            compare(fakeBackend.walletExecutes, 0)
            findChild(view, "sendMaxFeeField").text = amountText("1200")
            tryVerify(function() { return send.canConfirm })
        }
        function test_publicSendMaximumRefusalsAreExplained() {
            var send = openReviewedSend()
            fakeBackend.sendFeeReviewJson = ""
            var refusal = findChild(view, "sendReviewRefusal")
            fakeBackend.sendReviewError = "review: fee_maximum_invalid"
            tryVerify(function() { return refusal.text.indexOf("maximum fee you approve") >= 0 })
            fakeBackend.sendReviewError = "review: insufficient_balance_for_fee"
            tryVerify(function() { return refusal.text.indexOf("plus the maximum fee") >= 0 })
            fakeBackend.sendReviewError = "review: fee_state_unavailable"
            tryVerify(function() { return refusal.text.indexOf("Nothing was signed or sent") >= 0 })
            fakeBackend.sendReviewError = ""
        }
        function test_staleOutcomeIsNotShownAfterReopening() {
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            mouseClick(findChild(view, "sendConfirmButton"))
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
            fakeBackend.sendReviewError = "review: fee_review_public_actor_not_admitted"
            tryVerify(function() { return refusal.text.indexOf("has not been admitted on chain") >= 0 })
            verify(refusal.text.indexOf("Nothing was sent.") > 0)
            verify(refusal.text.indexOf("first credit") < 0)    // not offered on Core 0.8.1
            verify(!send.canConfirm)
            fakeBackend.sendReviewError = "review: fee_payer_mismatch"
            tryVerify(function() { return refusal.text.indexOf("zero-tip") >= 0 })
        }
        function test_indeterminateFeePreviewOffersNoRetry() {
            var send = openReviewedSend()
            fakeBackend.sendFeeReviewJson = ""
            fakeBackend.sendPreparedJson = ""
            fakeBackend.sendReviewError = "review: indeterminate: fee_review_unverified"
            var notice = findChild(view, "sendReviewIndeterminate")
            tryVerify(function() { return notice.visible })
            verify(notice.text.indexOf("cannot be reviewed, confirmed, retried or cancelled") >= 0)
            verify(!findChild(view, "sendReviewRefusal").visible)
            verify(!findChild(view, "sendReviewFeeButton").visible)
            verify(!send.canConfirm)
        }
        function test_recoveredPendingRequestResumesWithAFreshReview() {
            fakeBackend.sendPendingTransactionsJson = JSON.stringify([{requestId: "42",
                accountId: "aaaaaaaaaaaaaaaa", destinationAccountId: sendRecipientId,
                amountLe16Hex: "00010000000000000000000000000000",
                signingSource: "software", status: "pending"}])
            var send = findChild(view, "sendDialog")
            send.accountId = "aaaaaaaaaaaaaaaa"
            send.accountKind = "public"
            send.open()
            // Repeater delegates are reached through the repeater.
            var repeater = findChild(view, "recoveredPendingRepeater")
            tryVerify(function() { return repeater.count === 1 })
            var resume = findChild(repeater.itemAt(0), "resumePendingButton")
            verify(resume !== null)
            verify(resume.visible)
            verify(resume.enabled)
            mouseClick(resume)
            compare(fakeBackend.resumedRequest, "42")
            verify(send.reviewing)
            compare(findChild(view, "sendRecipientField").text, sendRecipientId)
            compare(findChild(view, "sendAmountField").text, "256")
            // Nothing can be confirmed until the resumed request is reviewed.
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
            fakeBackend.sendPreparedJson = JSON.stringify({requestId: "42", kind: "public_native_transfer",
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
            // Main's exact base-unit style (still selectable).
            view.nativeAmountStyle = "base_units"
            fakeBackend.walletExecutionAvailable = true
            fakeBackend.walletExecutionBlocker = ""
            var send = openReviewedSend()
            fakeBackend.sendFeeReviewJson = ""
            fakeBackend.sendPreparedJson = ""
            unresolved("checking")
            tryVerify(function() { return send.reviewBlocked })

            // Pending in the journal: the backend restores the prepared
            // request; confirmation still needs a fresh review.
            fakeBackend.sendPreparedJson = JSON.stringify({requestId: "42", kind: "public_native_transfer",
                accountId: "aaaaaaaaaaaaaaaa", destinationAccountId: sendRecipientId,
                amountLe16Hex: "00010000000000000000000000000000",
                signingSource: "software", status: "pending"})
            unresolved("restored")
            var review = findChild(view, "sendReviewFeeButton")
            tryVerify(function() { return review.visible })
            verify(review.enabled)
            verify(findChild(view, "sendReviewUnresolved").text.indexOf("sent nothing") >= 0)
            verify(!send.canConfirm)
            mouseClick(review)
            compare(fakeBackend.reviews, 1)
            fakeBackend.sendReviewUnresolvedJson = ""
            fakeBackend.sendFeeReviewJson = publicReview("1200", "6")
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
        function test_equivalentTransferRefusalIsExplained() {
            var send = findChild(view, "sendDialog")
            send.accountId = "aaaaaaaaaaaaaaaa"
            send.accountKind = "public"
            send.open()
            findChild(view, "sendRecipientField").text = sendRecipientId
            findChild(view, "sendAmountField").text = amountText("256")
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
            mouseClick(findChild(view, "sendConfirmButton"))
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
            mouseClick(toggle)
            tryVerify(function() { return sequencer.visible })
            sequencer.text = "http://127.0.0.1:1"
            // Collapsing discards the hidden value.
            mouseClick(toggle)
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
            compare(findChild(view, "operationOverlayLabel").text, "Creating the shared LEZ wallet…")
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
        // The wallet selector shows labels only. Synthetic wallets carry
        // cached account fields here (as an older backend sent them), and
        // none may be shown or copied, locked or not.
        function verifyNoCachedAddress(item, forbidden) {
            if (item.text !== undefined && typeof item.text === "string") {
                for (var f = 0; f < forbidden.length; ++f)
                    verify(item.text.indexOf(forbidden[f]) === -1,
                           "cached address in selector: " + item.text)
                verify(item.text.indexOf(" account · ") === -1)
                verify(item.text.indexOf("Copy") === -1, "copy control in selector")
            }
            var children = item.children || []
            for (var i = 0; i < children.length; ++i)
                verifyNoCachedAddress(children[i], forbidden)
        }
        function selectorWallets() {
            return JSON.stringify([
                {walletId: "trip", id: "trip", name: "trip", shared: false,
                 accountId: "a1".repeat(32), accountKind: "private",
                 configPath: "/w/wallets/trip/config.json", storagePath: "/w/wallets/trip/storage.json"},
                {walletId: "default", id: "default", name: "LEZ Wallet", shared: true,
                 accountId: "b2".repeat(32), accountKind: "public",
                 configPath: "/w/config.json", storagePath: "/w/storage.json"}])
        }
        function checkSelector(forbidden) {
            // Candidate onboarding: saved wallets are listed under "Choose wallet".
            view.existingWalletOptionsVisible = true
            var sharedInfo = null, namedInfo = null
            tryVerify(function() {
                sharedInfo = findChild(view, "walletInfo_default")
                namedInfo = findChild(view, "walletInfo_trip")
                return sharedInfo !== null && namedInfo !== null
                    && laidOut(sharedInfo) && laidOut(namedInfo)
            })
            // Safe labels stay.
            verify(findChild(view, "walletName_default").text.indexOf("LEZ Wallet") === 0)
            verify(findChild(view, "walletName_trip").text.indexOf("trip") === 0)
            verifyNoCachedAddress(sharedInfo, forbidden)
            verifyNoCachedAddress(namedInfo, forbidden)
        }
        function test_walletSelectorNeverShowsCachedAccountAddresses() {
            var forbidden = ["a1a1a1a1", "b2b2b2b2",
                             view.base58FromAccountHex("a1".repeat(32)).slice(0, 8),
                             view.base58FromAccountHex("b2".repeat(32)).slice(0, 8),
                             view.base58FromAccountHex("b2".repeat(32)).slice(-6)]
            var dialog = findChild(view, "unlockWalletDialog")
            try {
                // Locked at start (also what a restart shows).
                fakeBackend.walletState = "configured"
                fakeBackend.savedWalletsJson = selectorWallets()
                checkSelector(forbidden)

                // Selecting a wallet unlocks that wallet, not another.
                var open = null
                tryVerify(function() {
                    open = findChild(view, "walletOpen_trip")
                    return open !== null && laidOut(open)
                })
                mouseClick(open)
                tryCompare(dialog, "opened", true)
                compare(dialog.storagePath, "/w/wallets/trip/storage.json")
                compare(dialog.configPath, "/w/wallets/trip/config.json")
                verifyNoCachedAddress(dialog.contentItem, forbidden)

                // Failed unlock: still locked, still no cached address.
                fakeBackend.openAttempts = 0
                findChild(view, "unlockPassword").text = "wrong"
                mouseClick(findChild(view, "unlockWalletButton"))
                compare(fakeBackend.openAttempts, 1)
                fakeBackend.finishOpen(false, "wallet_open_failed")
                tryVerify(function() { return findChild(view, "unlockError").text.length > 0 })
                verifyNoCachedAddress(dialog.contentItem, forbidden)
                dialog.close()
                tryCompare(dialog, "opened", false)
                checkSelector(forbidden)

                // Another wallet open (the previously selected one for the
                // other card): neither card shows an address.
                fakeBackend.walletState = "open"
                fakeBackend.configPath = "/w/config.json"
                fakeBackend.storagePath = "/w/storage.json"
                view.walletHomeVisible = true
                checkSelector(forbidden)
            } finally {
                if (dialog.opened)
                    dialog.close()
                view.walletHomeVisible = false
                view.existingWalletOptionsVisible = false
                fakeBackend.savedWalletsJson = "[]"
                fakeBackend.configPath = "/test/config.json"
                fakeBackend.storagePath = "/test/storage.json"
                fakeBackend.walletError = ""
                fakeBackend.walletState = "open"
            }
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
        function test_unlockBackReturnsToWalletSetupWithNothingKept() {
            view.createKind = "named"
            view.showCreateAnother = true
            view.importMode = "phrase"
            view.walletHomeNotice = "stale"
            var dialog = openUnlock()
            var back = findChild(view, "unlockCancelButton")
            compare(back.text, "Back to wallet setup")
            mouseClick(back)
            tryCompare(dialog, "opened", false)
            verify(view.walletHomeVisible)
            compare(view.createKind, "")
            verify(!view.showCreateAnother)
            compare(view.importMode, "")
            compare(view.walletHomeNotice, "")
            compare(fakeBackend.openAttempts, 0)
        }
        // Candidate onboarding keeps main's discovery rule (PR #7): nothing is
        // created from an unverified inventory, and a shared wallet only where
        // none exists, not even an incomplete one.
        function test_creationWaitsForVerifiedDiscovery() {
            var createsBefore = fakeBackend.namedCreates
            fakeBackend.walletState = "uninitialized"
            fakeBackend.savedWalletsJson = "[]"
            fakeBackend.walletDiscoveryState = "error"
            fakeBackend.sharedWalletState = "error"
            verify(!view.discoveryReady)
            verify(!view.walletMutationAllowed)
            verify(!view.sharedCreationAllowed)
            var recommendation = findChild(view, "onboardingRecommendation")
            tryVerify(function() { return laidOut(recommendation) })
            verify(rowTexts(recommendation).indexOf("Wallet discovery failed") >= 0)
            verify(!findChild(view, "recommendedWalletAction").visible)
            verify(!findChild(view, "landingSecondaryAction").visible)
            verify(!view.showCreateChoice)
            verify(!findChild(view, "createChoice").visible)
            compare(fakeBackend.namedCreates, createsBefore)
            // An incomplete shared wallet is never created over: named only.
            fakeBackend.walletDiscoveryState = "ready"
            fakeBackend.sharedWalletState = "incomplete"
            verify(view.discoveryReady)
            verify(!view.sharedCreationAllowed)
            view.createKind = "choose"
            tryVerify(function() { return findChild(view, "createChoice").visible })
            verify(!findChild(view, "chooseSharedWallet").visible)
            view.resetCreateFlow()
            fakeBackend.sharedWalletState = "absent"
            fakeBackend.walletState = "open"
        }
        function test_namedOnlyConfiguredProfileOffersSharedCreation() {
            function laidOut(item) { return item.visible && item.width > 0 && item.height > 0 }
            fakeBackend.walletState = "configured"
            fakeBackend.savedWalletsJson = JSON.stringify([
                {walletId: "trip", id: "trip", name: "trip", shared: false,
                 configPath: "/w/wallets/trip/config.json", storagePath: "/w/wallets/trip/storage.json"}])
            view.walletHomeVisible = true
            view.existingWalletOptionsVisible = true
            verify(view.sharedCreationAllowed)
            var create = findChild(view, "homeCreateWalletButton")
            tryVerify(function() { return laidOut(create) })
            clickOnboardingAction(create)
            compare(view.createKind, "choose")
            tryVerify(function() { return laidOut(findChild(view, "chooseSharedWallet")) })
            clickOnboardingAction(findChild(view, "chooseSharedWallet"))
            compare(view.createKind, "shared")
            view.resetCreateFlow()
            // With a shared wallet available, creation is a named wallet.
            fakeBackend.sharedWalletState = "available"
            fakeBackend.savedWalletsJson = JSON.stringify([
                {walletId: "default", id: "default", name: "LEZ Wallet", shared: true,
                 configPath: "/w/config.json", storagePath: "/w/storage.json"}])
            verify(!view.sharedCreationAllowed)
            tryVerify(function() { return laidOut(create) })
            clickOnboardingAction(create)
            compare(view.createKind, "named")
            view.resetCreateFlow()
            fakeBackend.sharedWalletState = "absent"
            fakeBackend.savedWalletsJson = "[]"
            view.existingWalletOptionsVisible = false
            view.walletHomeVisible = false
            fakeBackend.walletState = "open"
        }
        // Candidate: the wallet last opened here is recommended by name
        // ("Welcome back"), with no account data, and only from a verified
        // discovery.
        function test_lastOpenedWalletIsMarkedWithoutAccountData() {
            fakeBackend.walletState = "configured"
            var wallets = JSON.parse(selectorWallets())
            wallets[0].walletKey = "c3".repeat(32)
            wallets[1].walletKey = "d4".repeat(32)
            wallets[0].recoveryPending = false
            wallets[1].recoveryPending = false
            fakeBackend.savedWalletsJson = JSON.stringify(wallets)
            fakeBackend.preferredWalletKey = "c3".repeat(32)
            view.walletHomeVisible = true
            var name = findChild(view, "recommendedWalletName")
            tryVerify(function() { return laidOut(name) && name.text === "trip" })
            compare(view.recommendedWallet.walletKey, "c3".repeat(32))
            verifyNoCachedAddress(findChild(view, "onboardingRecommendation"),
                ["a1".repeat(32), "b2".repeat(32), "a1a1a1a1", "b2b2b2b2"])
            // Not while discovery is unverified.
            fakeBackend.walletDiscoveryState = "error"
            tryVerify(function() { return !name.visible })
            compare(view.recommendedWallet, null)
            fakeBackend.walletDiscoveryState = "ready"
            fakeBackend.preferredWalletKey = ""
            fakeBackend.savedWalletsJson = "[]"
            fakeBackend.walletState = "open"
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
        function test_previewTransferAndNoPlaceholderTabs() {
            verify(!view.submissionEnabled)
            compare(findChild(view, "sendButtonLabel").text, "Preview transfer")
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
