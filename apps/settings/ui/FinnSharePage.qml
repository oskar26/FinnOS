import QtQuick
import FinnUI 1.0

// FinnShare configuration for FinnOS. FinnShare is a separate GPL package;
// this page only talks to its local daemon API and systemd --user unit
// through the MIT bridge in src/common/finnshare_integration.*.
Column {
    id: root

    width: parent ? parent.width : 540
    spacing: 12

    property string draftAlias: ""
    property string draftDownloadDir: ""
    property var preferOrder: ["quickshare", "airdrop", "localsend"]
    property bool draftEnabled: true
    property bool draftVisibleAtLockScreen: false
    property bool draftBackgroundReceive: true
    property bool draftStartAtLogin: true
    property bool draftLocalSend: true
    property bool draftQuickShare: true
    property bool draftAirDrop: false
    property bool draftBrowserQr: true
    property bool draftInternetP2p: true
    property string draftRelayFallback: "ask"
    property bool draftAutoAcceptPaired: false
    property bool draftOpenDownloadAfterTransfer: false
    property string draftAccept: "ask"
    property bool draftNotifications: true
    property bool draftHistory: true
    property bool dirty: false
    property bool pendingSave: false
    property bool syncing: false
    property bool diagnosticsOpen: false
    property int syncedRevision: -1

    function protocolName(id) {
        if (id === "quickshare") return qsTranslate("FinnOS", "Quick Share")
        if (id === "localsend") return qsTranslate("FinnOS", "LocalSend")
        if (id === "airdrop") return qsTranslate("FinnOS", "AirDrop")
        return id
    }

    function receiverName(profile) {
        if (profile === "mirror") return qsTranslate("FinnOS", "Screen and audio (UxPlay)")
        if (profile === "audio") return qsTranslate("FinnOS", "Audio only (Shairport Sync)")
        return qsTranslate("FinnOS", "No receiver active")
    }

    function protocolsText() {
        if (!SettingsCtrl.finnShareEnabled) return qsTranslate("FinnOS", "Sharing disabled")
        const names = []
        if (SettingsCtrl.finnShareQuickShareEnabled) names.push(protocolName("quickshare"))
        if (SettingsCtrl.finnShareLocalSendEnabled) names.push(protocolName("localsend"))
        if (SettingsCtrl.finnShareAirDropEnabled) names.push(protocolName("airdrop"))
        if (SettingsCtrl.finnShareInternetP2p) names.push(qsTranslate("FinnOS", "Internet P2P"))
        return names.length > 0 ? names.join(", ") : qsTranslate("FinnOS", "None")
    }

    function syncFromController() {
        syncing = true
        draftAlias = SettingsCtrl.finnShareAlias
        draftDownloadDir = SettingsCtrl.finnShareDownloadDir
        aliasField.text = draftAlias
        downloadField.text = draftDownloadDir
        preferOrder = SettingsCtrl.finnSharePrefer.length > 0
            ? SettingsCtrl.finnSharePrefer.slice()
            : ["quickshare", "airdrop", "localsend"]
        draftEnabled = SettingsCtrl.finnShareEnabled
        draftVisibleAtLockScreen = SettingsCtrl.finnShareVisibleAtLockScreen
        draftBackgroundReceive = SettingsCtrl.finnShareBackgroundReceive
        draftStartAtLogin = SettingsCtrl.finnShareStartAtLogin
        draftLocalSend = SettingsCtrl.finnShareLocalSendEnabled
        draftQuickShare = SettingsCtrl.finnShareQuickShareEnabled
        draftAirDrop = SettingsCtrl.finnShareAirDropEnabled
        draftBrowserQr = SettingsCtrl.finnShareBrowserQr
        draftInternetP2p = SettingsCtrl.finnShareInternetP2p
        draftRelayFallback = SettingsCtrl.finnShareRelayFallback
        draftAutoAcceptPaired = SettingsCtrl.finnShareAutoAcceptPaired
        draftOpenDownloadAfterTransfer = SettingsCtrl.finnShareOpenDownloadAfterTransfer
        draftAccept = SettingsCtrl.finnShareAccept === "all" ? "all" : "ask"
        draftNotifications = SettingsCtrl.finnShareNotifications
        draftHistory = SettingsCtrl.finnShareHistory
        dirty = false
        pendingSave = false
        syncedRevision = SettingsCtrl.finnShareRevision
        syncing = false
    }

    function touch() {
        if (!syncing) dirty = true
    }

    function moveProtocol(index, delta) {
        const target = index + delta
        if (target < 0 || target >= preferOrder.length) return
        const copy = preferOrder.slice()
        const moved = copy.splice(index, 1)[0]
        copy.splice(target, 0, moved)
        preferOrder = copy
        touch()
    }

    function save() {
        pendingSave = true
        dirty = false
        SettingsCtrl.applyFinnShareSettings({
            alias: draftAlias,
            downloadDir: draftDownloadDir,
            prefer: preferOrder,
            enabled: draftEnabled,
            visibleAtLockScreen: draftVisibleAtLockScreen,
            backgroundReceive: draftBackgroundReceive,
            startAtLogin: draftStartAtLogin,
            localSendEnabled: draftLocalSend,
            quickShareEnabled: draftQuickShare,
            airDropEnabled: draftAirDrop,
            browserQr: draftBrowserQr,
            internetP2p: draftInternetP2p,
            relayFallback: draftRelayFallback,
            autoAcceptPaired: draftAutoAcceptPaired,
            openDownloadAfterTransfer: draftOpenDownloadAfterTransfer,
            accept: draftAccept,
            notifications: draftNotifications,
            history: draftHistory
        })
    }

    Component.onCompleted: {
        syncFromController()
        SettingsCtrl.refreshFinnShare()
    }

    onVisibleChanged: {
        if (!visible) return
        SettingsCtrl.refreshFinnShare()
        if (!dirty) syncFromController()
    }

    Connections {
        target: SettingsCtrl
        function onFinnShareChanged() {
            if (SettingsCtrl.finnShareBusy) return
            if (SettingsCtrl.finnShareRevision !== root.syncedRevision && !root.dirty)
                root.syncFromController()
        }
        function onFinnShareSaved(ok) {
            root.pendingSave = false
            root.dirty = !ok
        }
    }

    SettingsSection {
        visible: !SettingsCtrl.finnShareInstalled
        SettingsRow {
            title: qsTranslate("FinnOS", "FinnShare is not installed")
            subtitle: qsTranslate("FinnOS", "Install the FinnShare package to configure nearby sharing, AirDrop diagnostics and the AirPlay receiver.")
            showDivider: false
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled
        title: qsTranslate("FinnOS", "Overview")

        SettingsRow {
            title: qsTranslate("FinnOS", "Sharing")
            subtitle: qsTranslate("FinnOS", "Open the native share dialog to pick files and devices")
            showDivider: true

            Row {
                spacing: 6
                FinnButton {
                    text: qsTranslate("FinnOS", "Share now")
                    variant: "primary"
                    implicitHeight: 26
                    enabled: !SettingsCtrl.finnShareBusy
                    onClicked: SettingsCtrl.openFinnShare()
                }
                FinnButton {
                    text: qsTranslate("FinnOS", "Diagnose")
                    implicitHeight: 26
                    enabled: !SettingsCtrl.finnShareBusy
                    onClicked: {
                        root.diagnosticsOpen = true
                        SettingsCtrl.fetchFinnShareDiagnostics()
                    }
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Background service")
            subtitle: !SettingsCtrl.finnShareUnitInstalled
                ? qsTranslate("FinnOS", "Service unit is not installed")
                : (SettingsCtrl.finnShareServiceActive
                    ? qsTranslate("FinnOS", "Running")
                    : qsTranslate("FinnOS", "Stopped"))

            FinnButton {
                text: SettingsCtrl.finnShareServiceActive
                    ? qsTranslate("FinnOS", "Stop")
                    : qsTranslate("FinnOS", "Start")
                implicitHeight: 26
                enabled: SettingsCtrl.finnShareUnitInstalled && !SettingsCtrl.finnShareBusy
                onClicked: SettingsCtrl.setFinnShareServiceRunning(!SettingsCtrl.finnShareServiceActive)
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Local service")
            subtitle: SettingsCtrl.finnShareApiReachable
                ? qsTranslate("FinnOS", "Connected")
                : qsTranslate("FinnOS", "Not reachable")

            FinnButton {
                text: qsTranslate("FinnOS", "Refresh")
                implicitHeight: 26
                enabled: !SettingsCtrl.finnShareBusy
                onClicked: SettingsCtrl.refreshFinnShare()
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Active protocols")
            subtitle: root.protocolsText()
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Paired devices")
            subtitle: SettingsCtrl.finnSharePairedDevices.length > 0
                ? qsTranslate("FinnOS", "%1 paired device(s)").arg(SettingsCtrl.finnSharePairedDevices.length)
                : qsTranslate("FinnOS", "No paired devices")
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Download folder")
            subtitle: SettingsCtrl.finnShareDownloadDir
            showDivider: false

            FinnButton {
                text: qsTranslate("FinnOS", "Open")
                implicitHeight: 26
                enabled: SettingsCtrl.finnShareApiReachable && !SettingsCtrl.finnShareBusy
                onClicked: SettingsCtrl.openFinnShareDownloads()
            }
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled
        enabled: SettingsCtrl.finnShareApiReachable && !SettingsCtrl.finnShareBusy
        title: qsTranslate("FinnOS", "General")

        SettingsRow {
            title: qsTranslate("FinnOS", "Enable FinnShare")
            subtitle: qsTranslate("FinnOS", "Main switch for local visibility; the service stays reachable for settings")

            FinnToggle {
                checked: root.draftEnabled
                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTranslate("FinnOS", "Enable FinnShare")
                Accessible.checked: root.draftEnabled
                onToggled: (v) => {
                    root.draftEnabled = v
                    root.touch()
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Device name")
            SettingsTextField {
                id: aliasField
                placeholder: qsTranslate("FinnOS", "Name shown to nearby devices")
                onTextChanged: {
                    root.draftAlias = text
                    root.touch()
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Download folder")
            SettingsTextField {
                id: downloadField
                placeholder: "~/Downloads/finnshare"
                onTextChanged: {
                    root.draftDownloadDir = text
                    root.touch()
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Receive in the background")
            subtitle: qsTranslate("FinnOS", "Accept offers while the share window is closed")

            FinnToggle {
                checked: root.draftBackgroundReceive
                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTranslate("FinnOS", "Receive in the background")
                Accessible.checked: root.draftBackgroundReceive
                onToggled: (v) => {
                    root.draftBackgroundReceive = v
                    root.touch()
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Start at login")
            subtitle: qsTranslate("FinnOS", "Enable the background service for this user")

            FinnToggle {
                checked: root.draftStartAtLogin
                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTranslate("FinnOS", "Start at login")
                Accessible.checked: root.draftStartAtLogin
                onToggled: (v) => {
                    root.draftStartAtLogin = v
                    root.touch()
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Visible at lock screen")
            subtitle: qsTranslate("FinnOS", "Off by default: offers are not accepted while the screen is locked")
            showDivider: false

            FinnToggle {
                checked: root.draftVisibleAtLockScreen
                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTranslate("FinnOS", "Visible at lock screen")
                Accessible.checked: root.draftVisibleAtLockScreen
                onToggled: (v) => {
                    root.draftVisibleAtLockScreen = v
                    root.touch()
                }
            }
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled
        enabled: SettingsCtrl.finnShareApiReachable && !SettingsCtrl.finnShareBusy
        title: qsTranslate("FinnOS", "Protocols")

        SettingsRow {
            title: qsTranslate("FinnOS", "Quick Share")
            subtitle: qsTranslate("FinnOS", "Android and Samsung phones; LAN transfer, Bluetooth can wake devices")

            FinnToggle {
                checked: root.draftQuickShare
                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTranslate("FinnOS", "Quick Share")
                Accessible.checked: root.draftQuickShare
                onToggled: (v) => {
                    root.draftQuickShare = v
                    root.touch()
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "LocalSend")
            subtitle: qsTranslate("FinnOS", "LAN fallback for phones, Macs and PCs")

            FinnToggle {
                checked: root.draftLocalSend
                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTranslate("FinnOS", "LocalSend")
                Accessible.checked: root.draftLocalSend
                onToggled: (v) => {
                    root.draftLocalSend = v
                    root.touch()
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "AirDrop")
            subtitle: SettingsCtrl.finnShareAirDropChecked && !SettingsCtrl.finnShareAirDropSupported
                ? qsTranslate("FinnOS", "AirDrop is not supported on this hardware")
                : qsTranslate("FinnOS", "Apple devices through Owly; needs supported Wi-Fi/AWDL hardware")

            FinnToggle {
                checked: root.draftAirDrop
                enabled: root.draftAirDrop || SettingsCtrl.finnShareAirDropSupported
                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTranslate("FinnOS", "AirDrop")
                Accessible.checked: root.draftAirDrop
                onToggled: (v) => {
                    root.draftAirDrop = v
                    root.touch()
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Internet P2P")
            subtitle: SettingsCtrl.finnShareInternetAvailable
                ? qsTranslate("FinnOS", "Wireweave transport available")
                : (SettingsCtrl.finnShareInternetReason.length > 0
                    ? SettingsCtrl.finnShareInternetReason
                    : qsTranslate("FinnOS", "Wireweave transport is not available"))

            FinnToggle {
                checked: root.draftInternetP2p
                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTranslate("FinnOS", "Internet P2P")
                Accessible.checked: root.draftInternetP2p
                onToggled: (v) => {
                    root.draftInternetP2p = v
                    root.touch()
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Browser download via QR code")
            subtitle: qsTranslate("FinnOS", "Offer files for download in a phone browser with QR code and PIN")
            showDivider: false

            FinnToggle {
                checked: root.draftBrowserQr
                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTranslate("FinnOS", "Browser download via QR code")
                Accessible.checked: root.draftBrowserQr
                onToggled: (v) => {
                    root.draftBrowserQr = v
                    root.touch()
                }
            }
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled
        enabled: SettingsCtrl.finnShareApiReachable && !SettingsCtrl.finnShareBusy
        title: qsTranslate("FinnOS", "Protocol priority")

        SettingsRow {
            title: root.protocolName(root.preferOrder[0])
            subtitle: qsTranslate("FinnOS", "Priority %1").arg(1)

            Row {
                spacing: 4
                FinnButton {
                    text: qsTranslate("FinnOS", "Up")
                    implicitHeight: 26
                    enabled: false
                }
                FinnButton {
                    text: qsTranslate("FinnOS", "Down")
                    implicitHeight: 26
                    enabled: root.preferOrder.length > 1
                    onClicked: root.moveProtocol(0, 1)
                }
            }
        }

        SettingsRow {
            title: root.protocolName(root.preferOrder[1])
            subtitle: qsTranslate("FinnOS", "Priority %1").arg(2)

            Row {
                spacing: 4
                FinnButton {
                    text: qsTranslate("FinnOS", "Up")
                    implicitHeight: 26
                    onClicked: root.moveProtocol(1, -1)
                }
                FinnButton {
                    text: qsTranslate("FinnOS", "Down")
                    implicitHeight: 26
                    enabled: root.preferOrder.length > 2
                    onClicked: root.moveProtocol(1, 1)
                }
            }
        }

        SettingsRow {
            title: root.protocolName(root.preferOrder[2])
            subtitle: qsTranslate("FinnOS", "Priority %1").arg(3)
            showDivider: false

            Row {
                spacing: 4
                FinnButton {
                    text: qsTranslate("FinnOS", "Up")
                    implicitHeight: 26
                    onClicked: root.moveProtocol(2, -1)
                }
                FinnButton {
                    text: qsTranslate("FinnOS", "Down")
                    implicitHeight: 26
                    enabled: false
                }
            }
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled
        enabled: SettingsCtrl.finnShareApiReachable && !SettingsCtrl.finnShareBusy
        title: qsTranslate("FinnOS", "Internet P2P and paired devices")

        SettingsRow {
            title: qsTranslate("FinnOS", "Pair with another device")
            subtitle: qsTranslate("FinnOS", "Show a 6-digit code and QR in the FinnShare dialog, or enter the other device's code")

            FinnButton {
                text: qsTranslate("FinnOS", "Open pairing")
                implicitHeight: 26
                enabled: !SettingsCtrl.finnShareBusy
                onClicked: SettingsCtrl.openFinnShare()
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Relay fallback")
            subtitle: qsTranslate("FinnOS", "Never switch silently: ask, disable or allow for paired devices")

            Row {
                spacing: 6
                FinnButton {
                    text: qsTranslate("FinnOS", "Ask")
                    checked: root.draftRelayFallback === "ask"
                    implicitHeight: 26
                    onClicked: {
                        root.draftRelayFallback = "ask"
                        root.touch()
                    }
                }
                FinnButton {
                    text: qsTranslate("FinnOS", "Never")
                    checked: root.draftRelayFallback === "never"
                    implicitHeight: 26
                    onClicked: {
                        root.draftRelayFallback = "never"
                        root.touch()
                    }
                }
                FinnButton {
                    text: qsTranslate("FinnOS", "Paired")
                    checked: root.draftRelayFallback === "paired"
                    implicitHeight: 26
                    onClicked: {
                        root.draftRelayFallback = "paired"
                        root.touch()
                    }
                }
            }
        }

        SettingsRow {
            visible: SettingsCtrl.finnSharePairedDevices.length === 0
            title: qsTranslate("FinnOS", "No paired devices")
            subtitle: qsTranslate("FinnOS", "Pair devices with a one-time code in the web interface or P2P dialog")
            showDivider: false
        }

        Repeater {
            model: SettingsCtrl.finnSharePairedDevices
            delegate: SettingsRow {
                title: modelData.name
                subtitle: (modelData.protocol || "wireweave") + " · "
                    + String(modelData.fingerprint || "").slice(0, 18)
                showDivider: index < SettingsCtrl.finnSharePairedDevices.length - 1

                FinnButton {
                    text: qsTranslate("FinnOS", "Remove")
                    implicitHeight: 26
                    onClicked: SettingsCtrl.revokeFinnSharePaired(modelData.id)
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Relay privacy")
            subtitle: qsTranslate("FinnOS", "Public relays can see connection times and data volume, not file contents")
            showDivider: false
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled
        title: qsTranslate("FinnOS", "AirDrop hardware")

        SettingsRow {
            title: qsTranslate("FinnOS", "Hardware status")
            subtitle: SettingsCtrl.finnShareAirDropChecked
                ? SettingsCtrl.finnShareAirDropSummary
                : qsTranslate("FinnOS", "Not checked yet")

            FinnButton {
                text: qsTranslate("FinnOS", "Check")
                implicitHeight: 26
                enabled: !SettingsCtrl.finnShareBusy
                onClicked: SettingsCtrl.checkFinnShareAirDrop()
            }
        }

        Item {
            width: parent.width
            height: airDropNote.implicitHeight + 20
            Text {
                id: airDropNote
                x: 14
                y: 10
                width: parent.width - 28
                text: qsTranslate("FinnOS", "The check is read-only and does not change Wi-Fi or radio settings.")
                wrapMode: Text.Wrap
                color: FinnTheme.dim
                font.family: FinnTheme.fontFamily
                font.pixelSize: 12
                lineHeight: 16
                lineHeightMode: Text.FixedHeight
            }
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled
        title: qsTranslate("FinnOS", "AirPlay sender")

        SettingsRow {
            title: qsTranslate("FinnOS", "Send screen or audio to AirPlay devices")
            subtitle: SettingsCtrl.finnShareAirPlaySenderAvailable
                ? qsTranslate("FinnOS", "Screen mirroring (DoubleTake) and audio (RAOP)")
                : qsTranslate("FinnOS", "No AirPlay sender engine installed")
            showDivider: false

            FinnButton {
                text: qsTranslate("FinnOS", "Open AirPlay")
                implicitHeight: 26
                enabled: SettingsCtrl.finnShareAirPlaySenderAvailable && !SettingsCtrl.finnShareBusy
                onClicked: SettingsCtrl.openFinnShareAirPlay()
            }
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled
        title: qsTranslate("FinnOS", "AirPlay receiver")

        SettingsRow {
            title: qsTranslate("FinnOS", "Receive screen and audio")
            subtitle: SettingsCtrl.finnShareAirPlayMirrorAvailable
                ? qsTranslate("FinnOS", "UxPlay (beta)")
                : qsTranslate("FinnOS", "UxPlay is not installed")

            FinnButton {
                text: qsTranslate("FinnOS", "Start")
                implicitHeight: 26
                enabled: SettingsCtrl.finnShareAirPlayMirrorAvailable
                    && SettingsCtrl.finnShareAirPlayActive.length === 0
                    && !SettingsCtrl.finnShareBusy
                onClicked: SettingsCtrl.startFinnShareReceiver("mirror")
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Receive audio only")
            subtitle: SettingsCtrl.finnShareAirPlayAudioAvailable
                ? qsTranslate("FinnOS", "Shairport Sync (beta)")
                : qsTranslate("FinnOS", "Shairport Sync is not installed")

            FinnButton {
                text: qsTranslate("FinnOS", "Start")
                implicitHeight: 26
                enabled: SettingsCtrl.finnShareAirPlayAudioAvailable
                    && SettingsCtrl.finnShareAirPlayActive.length === 0
                    && !SettingsCtrl.finnShareBusy
                onClicked: SettingsCtrl.startFinnShareReceiver("audio")
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Active receiver")
            subtitle: root.receiverName(SettingsCtrl.finnShareAirPlayActive)
            showDivider: false

            FinnButton {
                text: qsTranslate("FinnOS", "Stop")
                implicitHeight: 26
                enabled: SettingsCtrl.finnShareAirPlayActive.length > 0
                    && !SettingsCtrl.finnShareBusy
                onClicked: SettingsCtrl.stopFinnShareReceiver()
            }
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled
        enabled: SettingsCtrl.finnShareApiReachable && !SettingsCtrl.finnShareBusy
        title: qsTranslate("FinnOS", "Privacy and files")

        SettingsRow {
            title: qsTranslate("FinnOS", "Incoming files")
            subtitle: qsTranslate("FinnOS", "Ask before saving each offer, or accept automatically")

            Row {
                spacing: 6
                FinnButton {
                    text: qsTranslate("FinnOS", "Ask")
                    checked: root.draftAccept === "ask"
                    implicitHeight: 26
                    onClicked: {
                        root.draftAccept = "ask"
                        root.touch()
                    }
                }
                FinnButton {
                    text: qsTranslate("FinnOS", "Accept all")
                    checked: root.draftAccept === "all"
                    implicitHeight: 26
                    onClicked: {
                        root.draftAccept = "all"
                        root.touch()
                    }
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Accept from paired devices")
            subtitle: qsTranslate("FinnOS", "Only for cryptographically paired devices; off by default")

            FinnToggle {
                checked: root.draftAutoAcceptPaired
                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTranslate("FinnOS", "Accept from paired devices")
                Accessible.checked: root.draftAutoAcceptPaired
                onToggled: (v) => {
                    root.draftAutoAcceptPaired = v
                    root.touch()
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Desktop notifications")
            subtitle: qsTranslate("FinnOS", "Show offers, progress and received files")

            FinnToggle {
                checked: root.draftNotifications
                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTranslate("FinnOS", "Desktop notifications")
                Accessible.checked: root.draftNotifications
                onToggled: (v) => {
                    root.draftNotifications = v
                    root.touch()
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Keep transfer history")
            subtitle: qsTranslate("FinnOS", "Remember completed and cancelled transfers")

            FinnToggle {
                checked: root.draftHistory
                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTranslate("FinnOS", "Keep transfer history")
                Accessible.checked: root.draftHistory
                onToggled: (v) => {
                    root.draftHistory = v
                    root.touch()
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Open download folder after transfer")
            subtitle: qsTranslate("FinnOS", "Off by default; opens the folder after a received file")
            showDivider: false

            FinnToggle {
                checked: root.draftOpenDownloadAfterTransfer
                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTranslate("FinnOS", "Open download folder after transfer")
                Accessible.checked: root.draftOpenDownloadAfterTransfer
                onToggled: (v) => {
                    root.draftOpenDownloadAfterTransfer = v
                    root.touch()
                }
            }
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled
        title: qsTranslate("FinnOS", "Web and browser")

        SettingsRow {
            title: qsTranslate("FinnOS", "Web interface")
            subtitle: qsTranslate("FinnOS", "Browser mode, PWA and pairing QR code")

            FinnButton {
                text: qsTranslate("FinnOS", "Open")
                implicitHeight: 26
                enabled: !SettingsCtrl.finnShareBusy
                onClicked: SettingsCtrl.openFinnShareWeb()
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Browser bridge")
            subtitle: !SettingsCtrl.finnShareBridgeReachable
                ? qsTranslate("FinnOS", "Background service is not reachable")
                : (SettingsCtrl.finnSharePairingPending > 0
                    ? qsTranslate("FinnOS", "A browser is waiting for approval")
                    : (SettingsCtrl.finnShareBrowserSessions > 0
                        ? qsTranslate("FinnOS", "%1 active browser session(s)").arg(
                            SettingsCtrl.finnShareBrowserSessions)
                        : qsTranslate("FinnOS", "No paired browsers")))
            showDivider: false
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled
        enabled: SettingsCtrl.finnShareApiReachable && !SettingsCtrl.finnShareBusy
        title: qsTranslate("FinnOS", "Diagnostics and history")

        SettingsRow {
            title: qsTranslate("FinnOS", "Redacted diagnostics report")
            subtitle: qsTranslate("FinnOS", "Backend versions, network interfaces and recent errors without secrets")
            showDivider: false

            Row {
                spacing: 6
                FinnButton {
                    text: qsTranslate("FinnOS", "Clear history")
                    implicitHeight: 26
                    onClicked: SettingsCtrl.clearFinnShareHistory()
                }
                FinnButton {
                    text: qsTranslate("FinnOS", "Export report")
                    implicitHeight: 26
                    onClicked: SettingsCtrl.exportFinnShareDiagnostics()
                }
                FinnButton {
                    text: root.diagnosticsOpen
                        ? qsTranslate("FinnOS", "Hide")
                        : qsTranslate("FinnOS", "Show")
                    implicitHeight: 26
                    onClicked: {
                        root.diagnosticsOpen = !root.diagnosticsOpen
                        if (root.diagnosticsOpen) SettingsCtrl.fetchFinnShareDiagnostics()
                    }
                }
            }
        }

        Text {
            visible: root.diagnosticsOpen
            width: parent.width - 28
            x: 14
            y: 8
            text: SettingsCtrl.finnShareDiagnostics.length > 0
                ? SettingsCtrl.finnShareDiagnostics
                : qsTranslate("FinnOS", "Loading diagnostics…")
            wrapMode: Text.Wrap
            color: FinnTheme.dim
            font.family: FinnTheme.fontFamily
            font.pixelSize: 12
            lineHeight: 16
            lineHeightMode: Text.FixedHeight
        }
    }

    Item {
        visible: SettingsCtrl.finnShareInstalled
        width: parent.width
        height: 44

        Row {
            anchors.right: parent.right
            anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8

            FinnButton {
                text: qsTranslate("FinnOS", "Discard")
                implicitHeight: 26
                enabled: root.dirty && !SettingsCtrl.finnShareBusy
                onClicked: root.syncFromController()
            }

            FinnButton {
                text: SettingsCtrl.finnShareBusy
                    ? qsTranslate("FinnOS", "Saving…")
                    : qsTranslate("FinnOS", "Save changes")
                variant: "primary"
                implicitHeight: 26
                enabled: root.dirty && !SettingsCtrl.finnShareBusy
                    && SettingsCtrl.finnShareApiReachable
                onClicked: root.save()
            }
        }
    }

    Text {
        visible: SettingsCtrl.finnShareInstalled && SettingsCtrl.finnShareMessage.length > 0
        width: parent.width
        text: SettingsCtrl.finnShareMessage
        wrapMode: Text.Wrap
        color: FinnTheme.dim
        font.family: FinnTheme.fontFamily
        font.pixelSize: 12
        lineHeight: 16
        lineHeightMode: Text.FixedHeight
    }
}
