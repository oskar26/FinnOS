import QtQuick
import FinnUI 1.0

// FinnShare configuration for FinnOS. FinnShare is a separate GPL package;
// this page only drives its CLI and systemd --user unit through an MIT bridge.
Column {
    id: root

    width: parent ? parent.width : 540
    spacing: 12

    property string draftAlias: ""
    property string draftDownloadDir: ""
    property var preferOrder: ["quickshare", "localsend", "airdrop"]
    property bool draftLocalSend: true
    property bool draftQuickShare: true
    property bool draftAirDrop: false
    property string draftAccept: "ask"
    property bool draftNotifications: true
    property bool draftHistory: true
    property bool dirty: false
    property bool pendingSave: false
    property bool syncing: false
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

    function syncFromController() {
        syncing = true
        draftAlias = SettingsCtrl.finnShareAlias
        draftDownloadDir = SettingsCtrl.finnShareDownloadDir
        aliasField.text = draftAlias
        downloadField.text = draftDownloadDir
        preferOrder = SettingsCtrl.finnSharePrefer.length > 0
            ? SettingsCtrl.finnSharePrefer.slice()
            : ["quickshare", "airdrop", "localsend"]
        draftLocalSend = SettingsCtrl.finnShareLocalSendEnabled
        draftQuickShare = SettingsCtrl.finnShareQuickShareEnabled
        draftAirDrop = SettingsCtrl.finnShareAirDropEnabled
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
        SettingsCtrl.applyFinnShareSettings(draftAlias, draftDownloadDir, preferOrder,
                                           draftLocalSend, draftQuickShare, draftAirDrop,
                                           draftAccept, draftNotifications, draftHistory)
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
        title: qsTranslate("FinnOS", "Status")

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
            title: qsTranslate("FinnOS", "FinnShare app")
            subtitle: SettingsCtrl.finnShareVersion.length > 0
                ? qsTranslate("FinnOS", "Version %1").arg(SettingsCtrl.finnShareVersion)
                : qsTranslate("FinnOS", "Nearby sharing, browser pairing and transfer status")
            showDivider: false

            FinnButton {
                text: qsTranslate("FinnOS", "Open")
                implicitHeight: 26
                enabled: !SettingsCtrl.finnShareBusy
                onClicked: SettingsCtrl.openFinnShare()
            }
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled
        title: qsTranslate("FinnOS", "Device and folders")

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
            showDivider: false
            SettingsTextField {
                id: downloadField
                placeholder: "~/Downloads/finnshare"
                onTextChanged: {
                    root.draftDownloadDir = text
                    root.touch()
                }
            }
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled
        title: qsTranslate("FinnOS", "Protocols")

        SettingsRow {
            title: qsTranslate("FinnOS", "Quick Share")
            subtitle: qsTranslate("FinnOS", "Android and Samsung phones on the local network")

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
            subtitle: qsTranslate("FinnOS", "Apple devices through Owly on supported Wi-Fi hardware")
            showDivider: false

            FinnToggle {
                checked: root.draftAirDrop
                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTranslate("FinnOS", "AirDrop")
                Accessible.checked: root.draftAirDrop
                onToggled: (v) => {
                    root.draftAirDrop = v
                    root.touch()
                }
            }
        }
    }

    SettingsSection {
        visible: SettingsCtrl.finnShareInstalled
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
                    enabled: !SettingsCtrl.finnShareBusy && root.preferOrder.length > 1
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
                    enabled: !SettingsCtrl.finnShareBusy
                    onClicked: root.moveProtocol(1, -1)
                }
                FinnButton {
                    text: qsTranslate("FinnOS", "Down")
                    implicitHeight: 26
                    enabled: !SettingsCtrl.finnShareBusy && root.preferOrder.length > 2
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
                    enabled: !SettingsCtrl.finnShareBusy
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
        title: qsTranslate("FinnOS", "Privacy")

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
            showDivider: false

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
