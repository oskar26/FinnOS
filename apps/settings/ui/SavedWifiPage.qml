import QtQuick
import FinnUI 1.0

// Wi-Fi → Saved networks → one profile: the state at a glance, automatic
// connect with the same switch every other setting uses, and Forget. The
// window header carries the profile name and Back, so the page starts with
// the first section.
Column {
    id: root

    width: parent ? parent.width : 540
    spacing: 12

    signal closed()

    property string networkName: ""
    property string adminPassword: ""

    // The profile comes from the background probe, so the page follows a
    // rename or a fresh state without a second query.
    readonly property var entry: {
        const list = SettingsCtrl.wifiSavedNetworks
        for (let i = 0; i < list.length; ++i) {
            if (list[i].name === root.networkName) return list[i]
        }
        return null
    }
    readonly property bool active: entry !== null && entry.active
    readonly property bool autoConnect: entry !== null && entry.autoconnect

    onVisibleChanged: {
        if (!visible) {
            adminInput.text = ""
            root.adminPassword = ""
        }
    }

    SettingsSection {
        title: qsTranslate("FinnOS", "Profile")

        SettingsRow {
            title: qsTranslate("FinnOS", "Network")
            subtitle: root.networkName
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Status")
            showDivider: false

            Text {
                text: root.active
                      ? qsTranslate("FinnOS", "Connected")
                      : (root.autoConnect
                         ? qsTranslate("FinnOS", "Connects automatically")
                         : qsTranslate("FinnOS", "Manual"))
                color: FinnTheme.dim
                font.family: FinnTheme.fontFamily
                font.pixelSize: 12
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }

    SettingsSection {
        title: qsTranslate("FinnOS", "Options")

        SettingsRow {
            title: qsTranslate("FinnOS", "Connect automatically")
            subtitle: qsTranslate("FinnOS", "Join this network when it is in range.")
            showDivider: SettingsCtrl.sudoPasswordRequired

            // controlled: the knob follows the stored profile, so a failed
            // nmcli call snaps back instead of showing a state that is not
            // in NetworkManager.
            FinnToggle {
                anchors.verticalCenter: parent.verticalCenter
                controlled: true
                checked: root.autoConnect
                enabled: !SettingsCtrl.wifiSavedBusy
                onToggled: (v) => SettingsCtrl.setWifiAutoconnect(root.networkName, v,
                                                                  root.adminPassword)
                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTranslate("FinnOS", "Connect automatically")
                Accessible.checked: checked
            }
        }

        SettingsRow {
            visible: SettingsCtrl.sudoPasswordRequired
            title: qsTranslate("FinnOS", "Administrator password")
            showDivider: false

            SettingsTextField {
                id: adminInput
                echoMode: TextInput.Password
                placeholder: qsTranslate("FinnOS", "Administrator password")
                onTextChanged: root.adminPassword = text
            }
        }
    }

    SettingsSection {
        title: qsTranslate("FinnOS", "Actions")

        SettingsRow {
            title: qsTranslate("FinnOS", "Forget this network")
            subtitle: qsTranslate("FinnOS", "NetworkManager deletes the saved profile.")
            showDivider: false

            FinnButton {
                text: qsTranslate("FinnOS", "Forget")
                implicitHeight: 26
                enabled: !SettingsCtrl.wifiSavedBusy
                         && (!SettingsCtrl.sudoPasswordRequired
                             || root.adminPassword.length > 0)
                anchors.verticalCenter: parent.verticalCenter
                onClicked: {
                    SettingsCtrl.forgetWifi(root.networkName, root.adminPassword)
                    root.closed()
                }
            }
        }
    }

    Text {
        width: parent.width
        visible: SettingsCtrl.wifiSavedMessage.length > 0
        text: SettingsCtrl.wifiSavedMessage
        wrapMode: Text.Wrap
        color: FinnTheme.dim
        font.family: FinnTheme.fontFamily
        font.pixelSize: 12
        lineHeight: 16
        lineHeightMode: Text.FixedHeight
    }
}
