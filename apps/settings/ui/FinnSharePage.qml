import QtQuick
import FinnUI 1.0

// FinnShare configuration for FinnOS. FinnShare is a separate GPL package;
// this page only talks to its local daemon API and systemd --user unit
// through the MIT bridge in src/common/finnshare_integration.*.
//
// Everyday choices live on the page (sharing, device name, who can send,
// where files go). Protocol order, relays, pairing, diagnostics and hardware
// checks sit behind one Advanced disclosure so the page stays a normal
// Settings page for standard users.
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
    property bool advancedOpen: false
    property bool editingName: false
    property int syncedRevision: -1

    readonly property bool controlsEnabled: SettingsCtrl.finnShareApiReachable && !SettingsCtrl.finnShareBusy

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

    function deviceName() {
        return draftAlias.length > 0 ? draftAlias : qsTranslate("FinnOS", "This device")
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
        editingName = false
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
        editingName = false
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

    // ---- Device banner: the one thing to look at first ------------------
    FinnGlassPanel {
        visible: SettingsCtrl.finnShareInstalled
        width: parent.width
        height: 92
        radius: FinnTheme.radiusSm
        fillColor: FinnTheme.tile
        borderColor: FinnTheme.hair
        borderWidth: 1
        specularRim: false

        Row {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            spacing: 14

            FinnSquircle {
                width: 42
                height: 42
                radius: 12
                anchors.verticalCenter: parent.verticalCenter
                color: FinnTheme.withAlpha(FinnTheme.accent, 0.12)
                borderWidth: 0

                FinnIcon {
                    anchors.centerIn: parent
                    name: "finnshare"
                    size: 22
                    tint: FinnTheme.accent
                }
            }

            Column {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(0, parent.width - 42 - shareNowBtn.width - parent.spacing * 2)
                spacing: 4

                Text {
                    width: parent.width
                    text: root.deviceName()
                    textFormat: Text.PlainText
                    color: FinnTheme.ink
                    font.family: FinnTheme.fontFamily
                    font.pixelSize: 16
                    font.weight: Font.Normal
                    elide: Text.ElideRight
                }

                Text {
                    width: parent.width
                    text: root.draftEnabled
                        ? qsTranslate("FinnOS", "Sharing is on · Visible to devices nearby")
                        : qsTranslate("FinnOS", "Sharing is off")
                    textFormat: Text.PlainText
                    color: FinnTheme.dim
                    font.family: FinnTheme.fontFamily
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
            }

            FinnButton {
                id: shareNowBtn
                anchors.verticalCenter: parent.verticalCenter
                text: qsTranslate("FinnOS", "Share files")
                variant: "primary"
                enabled: !SettingsCtrl.finnShareBusy
                onClicked: SettingsCtrl.openFinnShare()
            }
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled
        enabled: root.controlsEnabled
        title: qsTranslate("FinnOS", "Sharing")

        SettingsRow {
            title: qsTranslate("FinnOS", "Nearby sharing")
            subtitle: qsTranslate("FinnOS", "Allow devices close to you to find this device")

            FinnToggle {
                checked: root.draftEnabled
                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTranslate("FinnOS", "Nearby sharing")
                Accessible.checked: root.draftEnabled
                onToggled: (v) => {
                    root.draftEnabled = v
                    root.touch()
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Device name")
            subtitle: root.editingName
                ? qsTranslate("FinnOS", "Shown to other devices around you")
                : qsTranslate("FinnOS", "What other people see when they find you")
            showDivider: false

            Row {
                spacing: 6
                anchors.verticalCenter: parent.verticalCenter

                Text {
                    visible: !root.editingName
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.draftAlias
                    color: FinnTheme.dim
                    font.family: FinnTheme.fontFamily
                    font.pixelSize: 12
                    elide: Text.ElideRight
                    width: Math.min(implicitWidth, 180)
                }

                SettingsTextField {
                    id: aliasField
                    visible: root.editingName
                    width: 170
                    placeholder: qsTranslate("FinnOS", "Name shown to nearby devices")
                    onTextChanged: {
                        root.draftAlias = text
                        root.touch()
                    }
                }

                FinnIconButton {
                    visible: !root.editingName
                    iconName: "edit-01"
                    buttonSize: 26
                    iconSize: 14
                    tooltipText: qsTranslate("FinnOS", "Rename device")
                    onClicked: root.editingName = true
                }

                FinnButton {
                    visible: root.editingName
                    text: qsTranslate("FinnOS", "Done")
                    implicitHeight: 26
                    onClicked: root.editingName = false
                }
            }
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled
        enabled: root.controlsEnabled
        title: qsTranslate("FinnOS", "Who can send files")

        SettingsRow {
            title: qsTranslate("FinnOS", "Phones & tablets")
            subtitle: qsTranslate("FinnOS", "Quick Share · Samsung, Pixel and other Android phones")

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
            title: qsTranslate("FinnOS", "Apple devices")
            subtitle: SettingsCtrl.finnShareAirDropChecked && !SettingsCtrl.finnShareAirDropSupported
                ? qsTranslate("FinnOS", "AirDrop is not supported on this hardware")
                : qsTranslate("FinnOS", "AirDrop · iPhone, iPad and Mac")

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
            title: qsTranslate("FinnOS", "Any device")
            subtitle: qsTranslate("FinnOS", "LocalSend · Linux, Windows and older devices")
            showDivider: false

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
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled
        enabled: root.controlsEnabled
        title: qsTranslate("FinnOS", "When receiving")

        SettingsRow {
            title: qsTranslate("FinnOS", "Incoming files")
            subtitle: qsTranslate("FinnOS", "Ask each time, or save automatically")

            Row {
                spacing: 4
                anchors.verticalCenter: parent.verticalCenter

                FinnButton {
                    text: qsTranslate("FinnOS", "Ask first")
                    checked: root.draftAccept === "ask"
                    implicitHeight: 24
                    onClicked: {
                        root.draftAccept = "ask"
                        root.touch()
                    }
                }

                FinnButton {
                    text: qsTranslate("FinnOS", "Always")
                    checked: root.draftAccept === "all"
                    implicitHeight: 24
                    onClicked: {
                        root.draftAccept = "all"
                        root.touch()
                    }
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Save to")
            subtitle: root.draftDownloadDir.length > 0
                ? root.draftDownloadDir
                : (SettingsCtrl.finnShareDownloadDir.length > 0
                    ? SettingsCtrl.finnShareDownloadDir
                    : "~/Downloads/finnshare")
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
        title: qsTranslate("FinnOS", "AirPlay & advanced")

        SettingsRow {
            title: "AirPlay"
            subtitle: qsTranslate("FinnOS", "Send or receive screen and audio with Apple devices")

            Row {
                spacing: 8
                anchors.verticalCenter: parent.verticalCenter

                FinnBadge {
                    readonly property bool airPlayReady: SettingsCtrl.finnShareAirPlaySenderAvailable
                        || SettingsCtrl.finnShareAirPlayMirrorAvailable
                        || SettingsCtrl.finnShareAirPlayAudioAvailable
                    text: airPlayReady
                        ? qsTranslate("FinnOS", "Ready")
                        : qsTranslate("FinnOS", "Not available")
                    tone: airPlayReady ? "success" : "warning"
                    anchors.verticalCenter: parent.verticalCenter
                }

                FinnButton {
                    text: qsTranslate("FinnOS", "Open AirPlay")
                    implicitHeight: 26
                    enabled: (SettingsCtrl.finnShareAirPlaySenderAvailable
                        || SettingsCtrl.finnShareAirPlayMirrorAvailable
                        || SettingsCtrl.finnShareAirPlayAudioAvailable)
                        && !SettingsCtrl.finnShareBusy
                    onClicked: SettingsCtrl.openFinnShareAirPlay()
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Advanced")
            subtitle: qsTranslate("FinnOS", "Protocol priority, background receiving, relays, paired devices, diagnostics")
            showDivider: false

            FinnIconButton {
                iconName: "chevron-right"
                buttonSize: 26
                iconSize: 14
                rotation: root.advancedOpen ? 90 : 0
                tooltipText: root.advancedOpen
                    ? qsTranslate("FinnOS", "Hide advanced settings")
                    : qsTranslate("FinnOS", "Show advanced settings")
                onClicked: root.advancedOpen = !root.advancedOpen
            }
        }
    }

    // ---- Advanced: every remaining control, folded away by default ------
    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled && root.advancedOpen
        enabled: root.controlsEnabled
        title: qsTranslate("FinnOS", "Background & startup")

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

        SettingsRow {
            title: qsTranslate("FinnOS", "Download folder")
            showDivider: false

            SettingsTextField {
                id: downloadField
                width: 190
                placeholder: "~/Downloads/finnshare"
                onTextChanged: {
                    root.draftDownloadDir = text
                    root.touch()
                }
            }
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled && root.advancedOpen
        enabled: root.controlsEnabled
        title: qsTranslate("FinnOS", "Protocol priority")

        Repeater {
            model: root.preferOrder
            delegate: SettingsRow {
                title: root.protocolName(modelData)
                subtitle: qsTranslate("FinnOS", "Priority %1").arg(index + 1)
                showDivider: index < root.preferOrder.length - 1

                Row {
                    spacing: 4
                    anchors.verticalCenter: parent.verticalCenter

                    FinnButton {
                        text: qsTranslate("FinnOS", "Up")
                        implicitHeight: 24
                        enabled: index > 0
                        onClicked: root.moveProtocol(index, -1)
                    }

                    FinnButton {
                        text: qsTranslate("FinnOS", "Down")
                        implicitHeight: 24
                        enabled: index < root.preferOrder.length - 1
                        onClicked: root.moveProtocol(index, 1)
                    }
                }
            }
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled && root.advancedOpen
        enabled: root.controlsEnabled
        title: qsTranslate("FinnOS", "Internet P2P and paired devices")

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
            title: qsTranslate("FinnOS", "Relay fallback")
            subtitle: qsTranslate("FinnOS", "Never switch silently: ask, disable or allow for paired devices")

            Row {
                spacing: 4
                anchors.verticalCenter: parent.verticalCenter

                FinnButton {
                    text: qsTranslate("FinnOS", "Ask")
                    checked: root.draftRelayFallback === "ask"
                    implicitHeight: 24
                    onClicked: {
                        root.draftRelayFallback = "ask"
                        root.touch()
                    }
                }

                FinnButton {
                    text: qsTranslate("FinnOS", "Never")
                    checked: root.draftRelayFallback === "never"
                    implicitHeight: 24
                    onClicked: {
                        root.draftRelayFallback = "never"
                        root.touch()
                    }
                }

                FinnButton {
                    text: qsTranslate("FinnOS", "Paired")
                    checked: root.draftRelayFallback === "paired"
                    implicitHeight: 24
                    onClicked: {
                        root.draftRelayFallback = "paired"
                        root.touch()
                    }
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Pair with another device")
            subtitle: qsTranslate("FinnOS", "Show a one-time code and QR in the FinnShare dialog")

            FinnButton {
                text: qsTranslate("FinnOS", "Open pairing")
                implicitHeight: 26
                enabled: !SettingsCtrl.finnShareBusy
                onClicked: SettingsCtrl.openFinnShare()
            }
        }

        SettingsRow {
            visible: SettingsCtrl.finnSharePairedDevices.length === 0
            title: qsTranslate("FinnOS", "No paired devices")
            subtitle: qsTranslate("FinnOS", "Pair devices with a one-time code in the web interface or P2P dialog")

            Text {
                text: ""
                visible: false
            }
        }

        Repeater {
            model: SettingsCtrl.finnSharePairedDevices
            delegate: SettingsRow {
                title: modelData.name
                subtitle: (modelData.protocol || "wireweave") + " · "
                    + String(modelData.fingerprint || "").slice(0, 18)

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
        visible: SettingsCtrl.finnShareInstalled && root.advancedOpen
        enabled: root.controlsEnabled
        title: qsTranslate("FinnOS", "Privacy and files")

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

        SettingsRow {
            title: qsTranslate("FinnOS", "Browser download via QR code")
            subtitle: qsTranslate("FinnOS", "Offer files for download in a phone browser with QR code and PIN")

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
        visible: SettingsCtrl.finnShareInstalled && root.advancedOpen
        title: qsTranslate("FinnOS", "AirDrop hardware")

        SettingsRow {
            title: qsTranslate("FinnOS", "Hardware status")
            subtitle: SettingsCtrl.finnShareAirDropChecked
                ? SettingsCtrl.finnShareAirDropSummary
                : qsTranslate("FinnOS", "Not checked yet")
            showDivider: false

            FinnButton {
                text: qsTranslate("FinnOS", "Check")
                implicitHeight: 26
                enabled: !SettingsCtrl.finnShareBusy
                onClicked: SettingsCtrl.checkFinnShareAirDrop()
            }
        }

        Text {
            width: parent.width - 28
            x: 14
            y: 8
            text: qsTranslate("FinnOS", "The check is read-only and does not change Wi-Fi or radio settings.")
            wrapMode: Text.Wrap
            color: FinnTheme.dim
            font.family: FinnTheme.fontFamily
            font.pixelSize: 12
            lineHeight: 16
            lineHeightMode: Text.FixedHeight
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled && root.advancedOpen
        title: "AirPlay sender"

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
        visible: SettingsCtrl.finnShareInstalled && root.advancedOpen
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
        visible: SettingsCtrl.finnShareInstalled && root.advancedOpen
        title: qsTranslate("FinnOS", "Diagnostics and history")

        SettingsRow {
            title: qsTranslate("FinnOS", "Redacted diagnostics report")
            subtitle: qsTranslate("FinnOS", "Backend versions, network interfaces and recent errors without secrets")
            showDivider: false

            Row {
                spacing: 4
                anchors.verticalCenter: parent.verticalCenter

                FinnButton {
                    text: qsTranslate("FinnOS", "Clear history")
                    implicitHeight: 24
                    onClicked: SettingsCtrl.clearFinnShareHistory()
                }

                FinnButton {
                    text: qsTranslate("FinnOS", "Export report")
                    implicitHeight: 24
                    onClicked: SettingsCtrl.exportFinnShareDiagnostics()
                }

                FinnButton {
                    text: root.diagnosticsOpen
                        ? qsTranslate("FinnOS", "Hide")
                        : qsTranslate("FinnOS", "Show")
                    implicitHeight: 24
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

    // ---- Unsaved changes bar --------------------------------------------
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
                implicitHeight: 28
                enabled: root.dirty && !SettingsCtrl.finnShareBusy
                onClicked: root.syncFromController()
            }

            FinnButton {
                text: SettingsCtrl.finnShareBusy
                    ? qsTranslate("FinnOS", "Saving…")
                    : qsTranslate("FinnOS", "Save changes")
                variant: "primary"
                implicitHeight: 28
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
