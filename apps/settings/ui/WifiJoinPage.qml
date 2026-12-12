import QtQuick
import FinnUI 1.0

// Join a network the scan list cannot show: a hidden SSID, or a
// WPA-Enterprise network that needs a user name and a CA certificate.
// The password goes to the helper through stdin; the page never builds a
// command line from it.
Column {
    id: root

    width: parent ? parent.width : 540
    spacing: 12

    property string security: "wpa"
    property string eapMethod: "peap"
    readonly property bool open: security === "open"
    readonly property bool eap: security === "wpa-eap"
    readonly property bool tls: eap && eapMethod === "tls"

    function reset() {
        ssidInput.text = ""
        passwordInput.text = ""
        userInput.text = ""
        caInput.text = ""
        certInput.text = ""
        keyInput.text = ""
        hiddenToggle.checked = false
        wpa3Toggle.checked = false
        adminInput.text = ""
        security = "wpa"
        eapMethod = "peap"
    }

    onVisibleChanged: {
        if (visible) {
            reset()
            SettingsCtrl.clearWifiJoinMessage()
        } else {
            passwordInput.text = ""
            adminInput.text = ""
        }
    }

    SettingsSection {
        title: qsTranslate("FinnOS", "Network")

        SettingsRow {
            title: qsTranslate("FinnOS", "Network name")
            SettingsTextField {
                id: ssidInput
                placeholder: qsTranslate("FinnOS", "Name")
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Security")

            Row {
                spacing: 6

                FinnButton {
                    text: qsTranslate("FinnOS", "Open network")
                    checked: root.open
                    implicitHeight: 26
                    onClicked: root.security = "open"
                }
                FinnButton {
                    text: qsTranslate("FinnOS", "Password")
                    checked: root.security === "wpa"
                    implicitHeight: 26
                    onClicked: root.security = "wpa"
                }
                FinnButton {
                    text: qsTranslate("FinnOS", "Enterprise")
                    checked: root.eap
                    implicitHeight: 26
                    onClicked: root.security = "wpa-eap"
                }
            }
        }

        SettingsRow {
            title: qsTranslate("FinnOS", "Hidden network")
            subtitle: qsTranslate("FinnOS", "The network does not broadcast its name.")
            showDivider: false

            FinnToggle {
                id: hiddenToggle
                anchors.verticalCenter: parent.verticalCenter
                Accessible.role: Accessible.CheckBox
                Accessible.name: qsTranslate("FinnOS", "Hidden network")
                Accessible.checked: checked
            }
        }
    }

    SettingsSection {
        title: qsTranslate("FinnOS", "Login")
        visible: !root.open

        SettingsRow {
            visible: root.eap
            title: qsTranslate("FinnOS", "Method")
            showDivider: true

            Row {
                spacing: 6
                FinnButton {
                    text: "PEAP"
                    checked: root.eapMethod === "peap"
                    implicitHeight: 26
                    onClicked: root.eapMethod = "peap"
                }
                FinnButton {
                    text: "TLS"
                    checked: root.eapMethod === "tls"
                    implicitHeight: 26
                    onClicked: root.eapMethod = "tls"
                }
            }
        }

        SettingsRow {
            visible: root.eap
            title: qsTranslate("FinnOS", "WPA3 only")
            subtitle: qsTranslate("FinnOS", "Requires protected management frames.")
            FinnToggle {
                id: wpa3Toggle
            }
        }

        SettingsRow {
            visible: !root.tls
            title: qsTranslate("FinnOS", "Password")
            SettingsTextField {
                id: passwordInput
                echoMode: TextInput.Password
                placeholder: qsTranslate("FinnOS", "Wi-Fi password")
            }
        }

        SettingsRow {
            visible: root.eap
            title: qsTranslate("FinnOS", "User name")
            SettingsTextField {
                id: userInput
                placeholder: qsTranslate("FinnOS", "User name")
            }
        }

        SettingsRow {
            visible: root.tls
            title: qsTranslate("FinnOS", "Client certificate")
            subtitle: qsTranslate("FinnOS", "PEM file")
            SettingsTextField {
                id: certInput
                placeholder: "/home/user/client.pem"
            }
        }

        SettingsRow {
            visible: root.tls
            title: qsTranslate("FinnOS", "Private key")
            subtitle: qsTranslate("FinnOS", "Unencrypted PEM file")
            SettingsTextField {
                id: keyInput
                placeholder: "/home/user/client.key"
            }
        }

        SettingsRow {
            visible: root.eap
            title: qsTranslate("FinnOS", "CA certificate")
            subtitle: qsTranslate("FinnOS", "Empty: system store")
            showDivider: false

            SettingsTextField {
                id: caInput
                placeholder: "/etc/ssl/certs/…"
            }
        }
    }

    SettingsSection {
        title: qsTranslate("FinnOS", "Authentication")
        visible: SettingsCtrl.sudoPasswordRequired

        SettingsRow {
            title: qsTranslate("FinnOS", "Administrator password")
            showDivider: false
            SettingsTextField {
                id: adminInput
                echoMode: TextInput.Password
                placeholder: qsTranslate("FinnOS", "Administrator password")
            }
        }
    }

    Text {
        width: parent.width
        visible: SettingsCtrl.wifiJoinMessage.length > 0
        text: SettingsCtrl.wifiJoinMessage
        wrapMode: Text.Wrap
        color: FinnTheme.dim
        font.family: FinnTheme.fontFamily
        font.pixelSize: 12
        lineHeight: 16
        lineHeightMode: Text.FixedHeight
    }

    Item {
        width: parent.width
        height: 30

        FinnButton {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            text: SettingsCtrl.wifiJoinBusy
                  ? qsTranslate("FinnOS", "Joining…")
                  : qsTranslate("FinnOS", "Connect")
            variant: "primary"
            implicitHeight: 26
            enabled: ssidInput.text.length > 0
                     && !SettingsCtrl.wifiJoinBusy
                     && (root.open || root.tls || passwordInput.text.length > 0)
                     && (!root.eap || userInput.text.length > 0)
                     && (!root.tls || (certInput.text.length > 0 && keyInput.text.length > 0))
                     && (!SettingsCtrl.sudoPasswordRequired || adminInput.text.length > 0)
            onClicked: SettingsCtrl.joinWifi(ssidInput.text, passwordInput.text,
                                             root.security, userInput.text,
                                             caInput.text, hiddenToggle.checked,
                                             adminInput.text, root.eapMethod,
                                             certInput.text, keyInput.text,
                                             wpa3Toggle.checked)
        }
    }
}
