import QtQuick
import FinnUI 1.0
import FinnTerminal 1.0

// Terminal — Full-space KDE Konsole-style tabbed terminal (NO sidebar).
// Translucent themed glass window over real-time compositor backdrop blur,
// with multi-tab persistent PTY sessions and integrated top tab strip.
FinnApplicationWindow {
    id: win
    width: FinnLaunchWidth > 0 ? FinnLaunchWidth : 880
    height: FinnLaunchHeight > 0 ? FinnLaunchHeight : 540
    appTitle: qsTranslate("FinnOS", "Terminal")
    pageTitle: ""
    navItems: []
    showSidebarSearch: false
    fullBleedContent: true
    windowContentColor: FinnTheme.withAlpha(FinnTheme.bone, FinnTheme.dark ? 0.78 : 0.94)

    property int nextTabId: 2
    property int activeTabIndex: 0
    property int termFontSize: 13
    property bool splitView: false
    property int splitPartner: -1   // Tab in der rechten Hälfte
    property real splitRatio: 0.5   // Teilungsgrenze (0.25..0.75, ziehbar)
    // Banner im Pane räumen und in der aktuellen Breite frisch rendern.
    function refreshBanner(idx) {
        const item = termRepeater.itemAt(idx)
        if (item) item.sendText("\u000cfetch --once\r")
    }
    property int splitLeft: -1      // Tab in der linken Hälfte

    // Browser-artiges Split: zwei echte Tabs nebeneinander; bei nur einem
    // Tab wird beim Splitten sofort ein neuer geöffnet. Klicks wechseln nur
    // den Fokus, die Panes bleiben auf ihren Seiten.
    function toggleSplit() {
        if (win.splitView) {
            const keep = win.splitLeft >= 0 ? win.splitLeft : win.activeTabIndex
            win.setBroadcastInput(false)
            win.splitView = false
            win.splitPartner = -1
            win.splitLeft = -1
            win.refreshBanner(keep)
            return
        }
        const original = win.activeTabIndex
        if (tabsModel.count < 2) win.addTab()
        let partner = (original + 1) % tabsModel.count
        if (partner === original) partner = -1
        win.splitPartner = partner
        win.splitLeft = original
        win.activeTabIndex = original
        win.splitRatio = 0.5
        win.splitView = partner >= 0
        // Der PTY-Resize der Panes liefert erst nach dem Layout die echte
        // Breite — der Fetch muss die ENDGUELTIGE Groesse sehen, damit
        // Layout und Logo-Bild in der Pane-Passung landen.
        splitOpenTimer.restart()
        if (win.broadcastInput) win.setBroadcastInput(true)
    }
    property bool confirmCloseOpen: false
    property bool forceClose: false

    onClosing: function(close) {
        if (!forceClose && (tabsModel.count > 1 || splitView)) {
            close.accepted = false
            confirmCloseOpen = true
            confirmCloseOverlay.forceActiveFocus()
        }
    }

    // URL under the last right-click, for the context menu's Open URL entry.
    property string termContextUrl: ""
    property int editingTabIndex: -1
    property bool appearanceOpen: false
    property bool terminalSettingsOpen: false
    property bool pasteGuardEnabled: true
    property bool broadcastInput: false
    property int settingsTick: 0
    function setBroadcastInput(on) {
        broadcastInput = on
        const l = splitLeft >= 0 ? termRepeater.itemAt(splitLeft) : null
        const r = splitPartner >= 0 ? termRepeater.itemAt(splitPartner) : null
        if (l && r) {
            l.broadcastPeer = on ? r : null
            r.broadcastPeer = on ? l : null
        }
    }
    property bool schemeListOpen: false
    property bool pasteConfirmOpen: false
    function activeTermItem() { return termRepeater.itemAt(win.activeTabIndex) }
    // Panels liegen ÜBER dem Terminal: ihr "Blur" ist der Fond des
    // Terminals selbst (Scheme-Hintergrund, stark deckend), nicht das
    // Wallpaper — das Fenster steht ja ohnehin schon auf dem Desktop.
    // Textfarben aus dem AKTIVEN Terminal-Schema (die Overlays liegen auf
    // dem Terminal — FinnTheme.ink folgt dem System und kann dort dunkel
    // auf dunkel sein).
    readonly property color termInk: {
        const it = activeTermItem()
        if (!it) return FinnTheme.ink
        const cols = it.schemeColors(it.colorScheme)
        return cols.length === 8 ? cols[7] : FinnTheme.ink
    }
    readonly property color termDim: Qt.alpha(win.termInk, 0.6)
    readonly property color termHair: Qt.alpha(win.termInk, 0.22)
    // R8-2: fester dunkler Ink auf weißem Frost — unabhängig vom Scheme
    readonly property color frostInk: "#10131A"
    readonly property color frostDim: Qt.alpha(frostInk, 0.62)
    readonly property color frostHair: Qt.alpha(frostInk, 0.24)

    // R8-2: Weißes Frosted-Blur statt scheme-getöntem Tint — alle Frost-Flächen
    // (Tab-Leiste, Panels) sind hell; der Lesbarkeits-Kontrast kommt über den
    // festen frostInk (dunkel) statt über den Scheme-Ink des Terminal-Inhalts.
    function termFrost(alpha) {
        return FinnTheme.withAlpha("#FFFFFF", alpha)
    }

    function schemeNamesDynamic() {
        const item = activeTermItem()
        return item ? item.schemeNames() : []
    }
    property int pasteLines: pasteConfirmOpen ? (activeTermItem() ? activeTermItem().pasteLines : 0) : 0
    readonly property var appearanceFonts: appearanceOpen && activeTermItem()
                                           ? activeTermItem().monospaceFonts().slice(0, 4) : []

    function openTermContextMenu(termItem, localX, localY) {
        win.termContextUrl = termItem.urlAtPoint(localX, localY)
        const items = [
            { id: "copy", label: qsTranslate("FinnOS", "Copy"), shortcut: "Ctrl+Shift+C", enabled: termItem.hasSelection },
            { id: "paste", label: qsTranslate("FinnOS", "Paste"), shortcut: "Ctrl+Shift+V" },
            { id: "select_all", label: qsTranslate("FinnOS", "Select All") },
            { id: "copy_all", label: qsTranslate("FinnOS", "Copy All Output") },
            { id: "search", label: qsTranslate("FinnOS", "Search"), shortcut: "Ctrl+Shift+F" },
            { id: "appearance", label: qsTranslate("FinnOS", "Appearance") },
            { id: "settings", label: qsTranslate("FinnOS", "Settings") },
            { separator: true },
            { id: "open_url", label: qsTranslate("FinnOS", "Open URL"), icon: "arrow-right", enabled: win.termContextUrl.length > 0 },
            { separator: true },
            { id: "new_tab", label: qsTranslate("FinnOS", "New Tab"), icon: "plus", shortcut: "Ctrl+Shift+T" },
            { id: "split", label: win.splitView ? qsTranslate("FinnOS", "Split-Screen schließen") : qsTranslate("FinnOS", "Split-Screen öffnen") },
            { separator: true },
            { id: "clear", label: qsTranslate("FinnOS", "Clear Terminal") }
        ]
        win.showContextMenuFor(termItem, localX, localY, items, function(act) {
            if (act === "copy") termItem.copySelection()
            else if (act === "paste") termItem.pasteClipboard()
            else if (act === "select_all") termItem.selectAll()
            else if (act === "copy_all") termItem.copyAll()
            else if (act === "search") win.openSearch()
            else if (act === "appearance") win.appearanceOpen = true
            else if (act === "settings") win.terminalSettingsOpen = true
            else if (act === "open_url") termItem.openUrl(win.termContextUrl)
            else if (act === "new_tab") win.addTab()
            else if (act === "split") win.toggleSplit()
            else if (act === "clear") termItem.clearScreen()
        })
    }

    // The overflow (three-dot) menu next to the window controls: the home of
    // whole-buffer actions that do not belong to a selection.
    function openOverflowMenu(anchorItem) {
        console.log("FINNDBG openOverflowMenu anchor =", anchorItem)
        const item = termRepeater.itemAt(win.activeTabIndex)
        win.showContextMenuFor(anchorItem, -anchorItem.width + 4, anchorItem.height + 4, [
            { id: "copy_all", label: qsTranslate("FinnOS", "Copy All Output"), icon: "copy" },
            { id: "select_all", label: qsTranslate("FinnOS", "Select All") },
            { id: "paste", label: qsTranslate("FinnOS", "Paste"), shortcut: "Ctrl+Shift+V" },
            { separator: true },
            { id: "search", label: qsTranslate("FinnOS", "Search"), shortcut: "Ctrl+Shift+F" },
            { id: "appearance", label: qsTranslate("FinnOS", "Appearance") },
            { id: "settings", label: qsTranslate("FinnOS", "Settings") },
            { separator: true },
            { id: "new_tab", label: qsTranslate("FinnOS", "New Tab"), icon: "plus", shortcut: "Ctrl+Shift+T" },
            { id: "split", label: win.splitView ? qsTranslate("FinnOS", "Split-Screen schließen") : qsTranslate("FinnOS", "Split-Screen öffnen") },
            { separator: true },
            { id: "clear", label: qsTranslate("FinnOS", "Clear Terminal") }
        ], function(act) {
            if (!item) return
            if (act === "copy_all") item.copyAll()
            else if (act === "appearance") win.appearanceOpen = true
            else if (act === "settings") win.terminalSettingsOpen = true
            else if (act === "select_all") item.selectAll()
            else if (act === "paste") item.pasteClipboard()
            else if (act === "search") win.openSearch()
            else if (act === "new_tab") win.addTab()
            else if (act === "split") win.toggleSplit()
            else if (act === "clear") item.clearScreen()
        })
    }

    function openSearch() {
        searchOverlay.openFor(termRepeater.itemAt(win.activeTabIndex))
    }

    Shortcut {
        sequence: "Ctrl+Shift+B"
        onActivated: win.setBroadcastInput(!win.broadcastInput)
    }

    // Split an/aus — das Caret muss nie zur Shell durchrutschen.
    Shortcut {
        sequence: "Ctrl+L"
        onActivated: win.toggleSplit()
    }

    Shortcut {
        sequence: "Ctrl+Shift+T"
        onActivated: win.addTab()
    }
    Shortcut {
        sequence: "Ctrl+Shift+W"
        onActivated: win.closeTab(win.activeTabIndex)
    }
    // Tab switching never reaches the shell: the view ignores
    // Ctrl+PageUp/PageDown on purpose so these shortcuts win.
    Shortcut {
        sequence: "Ctrl+PageUp"
        onActivated: win.switchTab(-1)
    }
    Shortcut {
        sequence: "Ctrl+PageDown"
        onActivated: win.switchTab(1)
    }
    Shortcut {
        sequence: "Ctrl+Shift+F"
        onActivated: win.openSearch()
    }

    function switchTab(delta) {
        if (tabsModel.count <= 1) return
        const next = (win.activeTabIndex + delta + tabsModel.count) % tabsModel.count
        win.activeTabIndex = next
    }

    ListModel {
        id: tabsModel
        ListElement { tabId: 1; label: qsTranslate("FinnOS", "Shell 1") }
    }

    function addTab() {
        const id = nextTabId++
        tabsModel.append({ tabId: id, label: "Shell " + id })
        activeTabIndex = tabsModel.count - 1
    }

    // Tab-Reordering: Indexverschiebung inkl. Korrektur des aktiven Tabs.
    function moveTab(from, to) {
        if (from === to || to < 0 || to >= tabsModel.count) return
        tabsModel.move(from, to, 1)
        if (win.activeTabIndex === from) win.activeTabIndex = to
        else if (from < win.activeTabIndex && to >= win.activeTabIndex) win.activeTabIndex -= 1
        else if (from > win.activeTabIndex && to <= win.activeTabIndex) win.activeTabIndex += 1
    }

    function closeOtherTabs(keep) {
        if (keep < 0 || keep >= tabsModel.count) return
        const keepId = tabsModel.get(keep).tabId
        for (let i = tabsModel.count - 1; i >= 0; --i) {
            if (tabsModel.get(i).tabId !== keepId) tabsModel.remove(i)
        }
        for (let i = 0; i < tabsModel.count; ++i) {
            if (tabsModel.get(i).tabId === keepId) { win.activeTabIndex = i; break }
        }
    }

    // Rechtsklick auf einen Tab: Umbenennen, in zwei Bereiche teilen,
    // schließen — alles direkt am Tab.
    function openTabMenu(anchorItem, idx) {
        win.showContextMenuFor(anchorItem, 0, anchorItem.height + 4, [
            { id: "rename", label: qsTranslate("FinnOS", "Umbenennen") },
            { id: "split", label: win.splitView ? qsTranslate("FinnOS", "Split-Screen schließen") : qsTranslate("FinnOS", "Split-Screen öffnen") },
            { separator: true },
            { id: "close", label: qsTranslate("FinnOS", "Tab schließen"), enabled: tabsModel.count > 1 },
            { id: "close_others", label: qsTranslate("FinnOS", "Andere Tabs schließen"), enabled: tabsModel.count > 1 }
        ], function(act) {
            if (act === "rename") {
                win.activeTabIndex = idx
                win.editingTabIndex = idx
            } else if (act === "split") {
                win.activeTabIndex = idx
                win.toggleSplit()
            } else if (act === "close") {
                win.closeTab(idx)
            } else if (act === "close_others") {
                win.closeOtherTabs(idx)
            }
        })
    }

    function closeTab(idx) {
        if (tabsModel.count <= 1) {
            win.close()
            return
        }
        tabsModel.remove(idx)
        if (activeTabIndex >= tabsModel.count) {
            activeTabIndex = tabsModel.count - 1
        }
        if (splitPartner >= tabsModel.count || splitLeft >= tabsModel.count
            || splitPartner === splitLeft) {
            splitPartner = -1
            splitLeft = -1
            splitView = false
            // Eine Seite ist weg: das verbleibende Pane ist jetzt voll breit
            // und bekommt sein Banner in der neuen Breite.
            refreshBanner(activeTabIndex)
        }
    }

    // The declarative focus binding alone does not steal active focus back
    // from whatever had it before (e.g. a closed dialog or the previous
    // pane), leaving a switched-in tab deaf to the keyboard. Pull focus
    // explicitly once the visibility binding has settled.
    onActiveTabIndexChanged: focusTimer.restart()

    Timer {
        id: focusTimer
        interval: 0
        onTriggered: {
            const item = termRepeater.itemAt(win.activeTabIndex)
            if (item) item.forceActiveFocus()
        }
    }

    Column {
        anchors.fill: parent
        spacing: 0

        // Integrated KDE Konsole-style Top Tab Bar (sits cleanly left of floating WindowOptions pill)
        Item {
            id: tabBar
            width: parent.width
            height: 40

            // Tab-Leiste: derselbe Frosted-Blur wie die Canvas darunter.
            FinnSquircle {
                anchors.fill: parent
                radius: 0
                topLeftRadius: 12
                topRightRadius: 12
                backdropBlur: true
                color: win.termFrost(0.55)
                borderColor: "transparent"
                borderWidth: 0
            }

            Row {
                anchors.left: parent.left
                anchors.leftMargin: 10
                anchors.right: tabActions.left
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4
                clip: true

                Repeater {
                    model: tabsModel
                    delegate: Item {
                        id: tabDel
                        width: Math.min(168, Math.max(96, tabLabel.implicitWidth + 46))
                        height: 28
                        readonly property bool isSel: index === win.activeTabIndex

                        // Ziehen & Umsortieren: der gezogene Tab folgt 1:1 der
                        // Maus, alle anderen gleiten sanft an ihre neue Stelle.
                        property bool dragActive: false
                        property bool dragMoved: false
                        property real dragX: 0

                        Behavior on x {
                            enabled: !tabDel.dragActive
                            NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
                        }
                        transform: Translate {
                            x: tabDel.dragX
                            Behavior on x {
                                enabled: !tabDel.dragActive
                                NumberAnimation { duration: 130; easing.type: Easing.OutCubic }
                            }
                        }

                        FinnSquircle {
                            anchors.fill: parent
                            radius: 8
                            color: isSel ? FinnTheme.withAlpha(win.frostInk, 0.14) : (tabMa.containsMouse ? FinnTheme.withAlpha(win.frostInk, 0.08) : "transparent")
                            borderColor: isSel ? win.frostHair : "transparent"
                            borderWidth: isSel ? 0.6 : 0
                        }

                        MouseArea {
                            id: tabMa
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: tabDel.dragActive ? Qt.ClosedHandCursor : Qt.PointingHandCursor
                            acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
                            property real pressSceneX: 0
                            onPressed: function(mouse) {
                                if (mouse.button !== Qt.LeftButton) return
                                tabDel.dragActive = true
                                tabDel.dragMoved = false
                                pressSceneX = mapToItem(tabBar, mouse.x, 0).x
                            }
                            onPositionChanged: function(mouse) {
                                if (!tabDel.dragActive || !(mouse.buttons & Qt.LeftButton)) return
                                const sceneX = mapToItem(tabBar, mouse.x, 0).x
                                tabDel.dragX = sceneX - pressSceneX
                                if (tabDel.dragX > tabDel.width * 0.55 && index < tabsModel.count - 1) {
                                    win.moveTab(index, index + 1)
                                    pressSceneX += tabDel.width + 4  // Row-Abstand
                                    tabDel.dragMoved = true
                                    tabDel.dragX = sceneX - pressSceneX
                                } else if (tabDel.dragX < -tabDel.width * 0.55 && index > 0) {
                                    win.moveTab(index, index - 1)
                                    pressSceneX -= tabDel.width + 4
                                    tabDel.dragMoved = true
                                    tabDel.dragX = sceneX - pressSceneX
                                }
                            }
                            onReleased: {
                                tabDel.dragActive = false
                                tabDel.dragX = 0
                            }
                            onClicked: function(mouse) {
                                if (mouse.button === Qt.MiddleButton) {
                                    win.closeTab(index)  // middle-click closes, like a browser
                                } else if (mouse.button === Qt.RightButton) {
                                    win.openTabMenu(tabMa.parent, index)
                                } else if (!tabDel.dragMoved) {
                                    win.activeTabIndex = index
                                }
                                tabDel.dragMoved = false
                            }
                            onDoubleClicked: function(mouse) {
                                if (mouse.button === Qt.LeftButton) {
                                    win.editingTabIndex = index
                                    renameField.forceActiveFocus()
                                }
                            }
                        }

                        Row {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 6
                            spacing: 6

                            Rectangle {
                                width: 6
                                height: 6
                                radius: 3
                                color: isSel ? FinnTheme.accent : win.frostHair
                                anchors.verticalCenter: parent.verticalCenter
                            }

                            Text {
                                id: tabLabel
                                text: model.label
                                color: isSel ? win.frostInk : win.frostDim
                                font.family: FinnTheme.fontFamily
                                font.pixelSize: 12
                                font.weight: isSel ? Font.Medium : Font.Normal
                                elide: Text.ElideRight
                                width: Math.max(40, parent.width - 30)
                                anchors.verticalCenter: parent.verticalCenter
                                visible: win.editingTabIndex !== index
                            }

                            // Double-click a tab to rename it; Enter or a focus
                            // loss commits, Esc cancels.
                            TextInput {
                                id: renameField
                                text: model.label
                                color: win.frostInk
                                font.family: FinnTheme.fontFamily
                                font.pixelSize: 12
                                font.weight: Font.Medium
                                width: Math.max(40, parent.width - 30)
                                anchors.verticalCenter: parent.verticalCenter
                                visible: win.editingTabIndex === index
                                focus: visible

                                onAccepted: commit()
                                onEditingFinished: if (visible) commit()
                                Keys.onEscapePressed: function(event) {
                                    event.accepted = true
                                    text = model.label
                                    win.editingTabIndex = -1
                                    termRepeater.itemAt(win.activeTabIndex)?.forceActiveFocus()
                                }

                                function commit() {
                                    const name = text.trim()
                                    tabsModel.setProperty(index, "renamed", name.length > 0 && name !== model.label)
                                    tabsModel.setProperty(index, "label", name.length > 0 ? name : model.label)
                                    win.editingTabIndex = -1
                                    termRepeater.itemAt(win.activeTabIndex)?.forceActiveFocus()
                                }
                            }

                            Item {
                                width: 18
                                height: 18
                                anchors.verticalCenter: parent.verticalCenter
                                visible: tabsModel.count > 1

                                Rectangle {
                                    anchors.fill: parent
                                    radius: 4
                                    color: closeMa.containsPress ? FinnTheme.withAlpha(win.frostInk, 0.16)
                                         : (closeMa.containsMouse ? FinnTheme.withAlpha(win.frostInk, 0.10) : "transparent")
                                }

                                FinnIcon {
                                    anchors.centerIn: parent
                                    name: "x"
                                    size: 11
                                    tint: closeMa.containsMouse ? win.frostInk : win.frostDim
                                }

                                MouseArea {
                                    id: closeMa
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: win.closeTab(index)
                                }
                            }
                        }
                    }
                }

                // New Tab (+) button
                Item {
                    width: 28
                    height: 28
                    anchors.verticalCenter: parent.verticalCenter

                    FinnSquircle {
                        anchors.fill: parent
                        radius: FinnTheme.radiusSm
                        color: addMa.containsPress ? FinnTheme.withAlpha(win.frostInk, 0.20)
                             : (addMa.containsMouse ? FinnTheme.withAlpha(win.frostInk, 0.12) : "transparent")
                        borderWidth: 0
                    }

                    FinnIcon {
                        anchors.centerIn: parent
                        name: "plus"
                        size: 14
                        tint: addMa.containsMouse ? win.frostInk : win.frostDim
                    }

                    MouseArea {
                        id: addMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: win.addTab()
                    }
                }
            }

            // Compact split, font & clear controls right next to the floating WindowOptions pill
            Row {
                id: tabActions
                anchors.right: parent.right
                anchors.rightMargin: 104
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4

                Rectangle {
                    width: 28
                    height: 24
                    radius: FinnTheme.radiusSm
                    color: splitMa.containsPress ? FinnTheme.withAlpha(win.frostInk, 0.16)
                         : (splitMa.containsMouse ? FinnTheme.withAlpha(win.frostInk, 0.08) : "transparent")
                    anchors.verticalCenter: parent.verticalCenter

                    // Split-Symbol: zwei Panes nebeneinander
                    Item {
                        anchors.centerIn: parent
                        width: 14; height: 12
                        Rectangle {
                            x: 0; y: 0
                            width: 6; height: 12
                            radius: 1.5
                            color: win.splitView ? FinnTheme.on : "#94A3B8"
                        }
                        Rectangle {
                            x: 8; y: 0
                            width: 6; height: 12
                            radius: 1.5
                            color: win.splitView ? FinnTheme.withAlpha(FinnTheme.on, 0.45) : "#5A6472"
                        }
                    }

                    MouseArea {
                        id: splitMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: win.toggleSplit()
                    }
                }

                Rectangle {
                    width: 26
                    height: 24
                    radius: FinnTheme.radiusSm
                    color: decMa.containsPress ? FinnTheme.withAlpha(win.frostInk, 0.16)
                         : (decMa.containsMouse ? FinnTheme.withAlpha(win.frostInk, 0.08) : "transparent")
                    anchors.verticalCenter: parent.verticalCenter
                    Text {
                        anchors.centerIn: parent
                        text: "A-"
                        color: decMa.containsMouse ? win.frostInk : win.frostDim
                        font.family: FinnTheme.fontFamily
                        font.pixelSize: 11
                    }
                    MouseArea {
                        id: decMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: win.termFontSize = Math.max(9, win.termFontSize - 1)
                    }
                }

                Rectangle {
                    width: 26
                    height: 24
                    radius: FinnTheme.radiusSm
                    color: incMa.containsPress ? FinnTheme.withAlpha(win.frostInk, 0.16)
                         : (incMa.containsMouse ? FinnTheme.withAlpha(win.frostInk, 0.08) : "transparent")
                    anchors.verticalCenter: parent.verticalCenter
                    Text {
                        anchors.centerIn: parent
                        text: "A+"
                        color: incMa.containsMouse ? win.frostInk : win.frostDim
                        font.family: FinnTheme.fontFamily
                        font.pixelSize: 11
                    }
                    MouseArea {
                        id: incMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: win.termFontSize = Math.min(24, win.termFontSize + 1)
                    }
                }

                Rectangle {
                    width: clearLbl.implicitWidth + 12
                    height: 24
                    radius: FinnTheme.radiusSm
                    color: clearMa.containsPress ? FinnTheme.withAlpha(win.frostInk, 0.16)
                         : (clearMa.containsMouse ? FinnTheme.withAlpha(win.frostInk, 0.08) : "transparent")
                    anchors.verticalCenter: parent.verticalCenter
                    Text {
                        id: clearLbl
                        anchors.centerIn: parent
                        text: qsTranslate("FinnOS", "Clear")
                        color: clearMa.containsMouse ? win.frostInk : win.frostDim
                        font.family: FinnTheme.fontFamily
                        font.pixelSize: 11
                    }
                    MouseArea {
                        id: clearMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            const item = termRepeater.itemAt(win.activeTabIndex)
                            if (item) item.clearScreen()
                        }
                    }
                }

                // The overflow menu (three dots): whole-buffer actions such as
                // Copy All Output live here rather than in the selection menu.
                Item {
                    width: 26
                    height: 24
                    anchors.verticalCenter: parent.verticalCenter

                    FinnSquircle {
                        anchors.fill: parent
                        radius: FinnTheme.radiusSm
                        color: dotsMa.containsPress ? FinnTheme.withAlpha(win.frostInk, 0.16)
                             : (dotsMa.containsMouse ? FinnTheme.withAlpha(win.frostInk, 0.08) : "transparent")
                        borderWidth: 0
                    }

                    Row {
                        anchors.centerIn: parent
                        spacing: 2.5

                        Repeater {
                            model: 3
                            Rectangle {
                                width: 3
                                height: 3
                                radius: 1.5
                                color: dotsMa.containsMouse ? win.frostInk : win.frostDim
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }
                    }

                    MouseArea {
                        id: dotsMa
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            console.log("FINNDBG dots clicked, parent =", parent, parent.width, parent.mapToItem(null, 0, 0))
                            win.openOverflowMenu(parent)
                        }
                    }
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: win.frostHair
            }
        }

        // Full-space Terminal Viewport: die Repeater-Delegates sind die echten
        // Tabs; im Split liegen zwei beliebige Tabs nebeneinander (wie im
        // Browser) und ein Klick in eine Hälfte macht ihren Tab aktiv.
        Item {
            width: parent.width
            height: parent.height - tabBar.height

            Repeater {
                id: termRepeater
                model: tabsModel
                delegate: FinnTerminalView {
                    // Randlos: die Canvas füllt den Fensterbereich komplett,
                    // damit ihre 12-px-Rundung exakt auf der Fensterrundung
                    // liegt (keine Grau-Läppchen in den Ecken).
                    x: {
                        if (!win.splitView) return 0
                        return index === win.splitPartner
                            ? win.splitRatio * parent.width + 1
                            : 0
                    }
                    y: 0
                    width: {
                        if (!win.splitView) return parent.width
                        return index === win.splitPartner
                            ? parent.width - win.splitRatio * parent.width - 1
                            : win.splitRatio * parent.width - 1
                    }
                    height: parent.height
                    visible: win.splitView
                        ? (index === win.splitLeft || index === win.splitPartner)
                        : index === win.activeTabIndex
                    focus: index === win.activeTabIndex
                    foreground: FinnTheme.ink
                    accent: FinnTheme.accent
                    fontSize: win.termFontSize
                    // Themenwechsel: das Banner (und sein Bild-Logo) folgt
                    // sofort, indem der Fetch frisch rendert.
                    onColorSchemeChanged: {
                        if (index === win.activeTabIndex) win.refreshBanner(index)
                    }
                    Component.onCompleted: startShell(TerminalDirectory)
                    onContextMenuRequested: function(mx, my) {
                        win.openTermContextMenu(this, mx, my)
                    }
                    property int pasteLines: 0
                    onPasteMultilineRequested: function(lines) {
                        // R8-7: Guard aus bedeutet "ohne Nachfrage einfügen" —
                        // vorher wurde die Paste verworfen ("nichts geht rein").
                        if (!win.pasteGuardEnabled) { confirmPaste(); return }
                        pasteLines = lines
                        win.pasteConfirmOpen = true
                    }
                    onActiveFocusChanged: {
                        // Klick in eine Split-Hälfte macht ihren Tab aktiv,
                        // die Panes bleiben auf ihren Seiten.
                        if (activeFocus && win.splitView
                            && index !== win.activeTabIndex
                            && (index === win.splitLeft || index === win.splitPartner)) {
                            win.activeTabIndex = index
                        }
                    }
                    onTitleChanged: {
                        // Program titles only rename tabs the user has not
                        // renamed themselves.
                        const tab = tabsModel.get(index)
                        if (title.length > 0 && tab && !tab.renamed) {
                            tabsModel.setProperty(index, "label", title)
                        }
                    }
                }
            }

            // Ziehbare Trennlinie: Panes breite/schmal schieben (25-75 %).
            Item {
                x: win.splitRatio * parent.width - 3
                visible: win.splitView && win.splitPartner >= 0
                width: 7
                height: parent.height

                Rectangle {
                    anchors.centerIn: parent
                    width: 1
                    height: parent.height
                    color: divMa.containsMouse || divMa.pressed ? "#805CAEFF" : "#26FFFFFF"
                }

                MouseArea {
                    id: divMa
                    anchors.fill: parent
                    anchors.margins: -7  // groessere Trefferflaeche: der
                                         // SizeHor-Cursor bleibt beim Ziehen
                    hoverEnabled: true
                    cursorShape: Qt.SizeHorCursor
                    onPositionChanged: function(mouse) {
                        if (!pressed) return
                        const px = mapToItem(parent.parent, mouse.x, 0).x
                        win.splitRatio = Math.min(0.75, Math.max(0.3, px / parent.parent.width))
                        dragLiveTimer.restart()
                    }
                    onReleased: {
                        dragLiveTimer.stop()
                        dragSettleTimer.restart()
                    }
                }

                // Waehrend des Ziehens: Banner in beiden Panes im Takt frisch
                // rendern, damit Layout und Logo mit der Breite mitgehen.
                Timer {
                    id: dragLiveTimer
                    interval: 380
                    repeat: true
                    running: divMa.pressed
                    onTriggered: {
                        win.refreshBanner(win.splitLeft)
                        if (win.splitPartner >= 0) win.refreshBanner(win.splitPartner)
                    }
                }
            }

            // Nach dem Ziehen: erst die finalen Pane-Breiten durchreichen
            // lassen (PTY-Resize), dann Banner frisch rendern.
            Timer {
                id: dragSettleTimer
                interval: 260
                onTriggered: {
                    win.refreshBanner(win.splitLeft)
                    win.refreshBanner(win.splitPartner)
                }
            }

            Timer {
                id: splitOpenTimer
                interval: 320
                onTriggered: {
                    win.refreshBanner(win.splitLeft)
                    if (win.splitPartner >= 0) win.refreshBanner(win.splitPartner)
                }
            }
        }

    }

    // Scrollback-Suche (Ctrl+Shift+F): Glass-Toolbar mit Icon-Feld,
    // Treffer-Chip, Groß/Klein-Umschalter, Navigation und Schließen.
    Item {
        id: searchOverlay
        anchors.top: parent.top
        anchors.topMargin: 44
        anchors.right: parent.right
        anchors.rightMargin: 10
        width: 396
        height: 46
        z: 60
        visible: false
        opacity: visible ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: FinnTheme.motionHoverIn } }

        property var targetItem: null

        function openFor(item) {
            targetItem = item
            visible = true
            if (targetItem) targetItem.beginSearch()
            searchField.focusInput()
        }

        function close() {
            visible = false
            if (targetItem) {
                targetItem.endSearch()
                targetItem.forceActiveFocus()
            }
        }

        FinnGlassPanel {
            anchors.fill: parent
            radius: FinnTheme.radiusMd
            // Kein Wallpaper-Glas: Frost in der Farbe des Terminals
            fillColor: win.termFrost(0.88)
            shadow: true
            shadowAlpha: 55
            specularRim: true
        }

        Rectangle {
            anchors.left: parent.left
            anchors.leftMargin: 1
            anchors.topMargin: 10
            anchors.bottomMargin: 10
            width: 3
            radius: 1.5
            color: "#5CAEFF"
        }

        FinnSearchField {
            id: searchField
            // Eigenes Icon im Feld — kein zweites Suchicon davor.
            anchors.left: parent.left
            anchors.leftMargin: 12
            anchors.right: caseChip.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            placeholderText: qsTranslate("FinnOS", "Suchen")
            glassStyle: false
            showClear: true
            textColor: win.termInk
            placeholderColor: win.termDim
            onTextEdited: function(txt) {
                if (searchOverlay.targetItem) searchOverlay.targetItem.setSearchQuery(txt)
            }
            onAccepted: if (searchOverlay.targetItem) searchOverlay.targetItem.searchNext()

            Keys.onReturnPressed: function(event) {
                if (!searchOverlay.targetItem) return
                event.accepted = true
                if (event.modifiers & Qt.ShiftModifier) searchOverlay.targetItem.searchPrev()
                else searchOverlay.targetItem.searchNext()
            }
            Keys.onEscapePressed: function(event) {
                event.accepted = true
                searchOverlay.close()
            }
        }

        // Groß/Klein-Umschalter
        Rectangle {
            id: caseChip
            anchors.right: countChip.visible ? countChip.left : navRow.left
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            width: 26; height: 22; radius: 6
            color: caseOn ? FinnTheme.withAlpha("#5CAEFF", 0.22) : "transparent"
            border.width: caseOn ? 1 : 0
            border.color: "#5CAEFF"
            property bool caseOn: searchOverlay.targetItem ? searchOverlay.targetItem.searchCaseSensitive : false
            Text {
                anchors.centerIn: parent
                text: "Aa"
                color: parent.caseOn ? "#5CAEFF" : win.termDim
                font.pixelSize: 11
                font.weight: Font.Medium
            }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    if (searchOverlay.targetItem)
                        searchOverlay.targetItem.searchCaseSensitive = !searchOverlay.targetItem.searchCaseSensitive
                }
            }
        }

        Rectangle {
            id: countChip
            anchors.right: navRow.left
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            width: countText.text.length === 0 ? 0 : Math.max(48, countText.text.length * 7.6 + 12)
            height: 22
            radius: 11
            visible: countText.text.length > 0
            color: {
                const t = searchOverlay.targetItem
                return (t && t.searchCount > 0) ? "#123A5E" : "#5E1F30"
            }
            Behavior on width { NumberAnimation { duration: 90 } }

            Text {
                id: countText
                anchors.centerIn: parent
                property string countStr: {
                    const t = searchOverlay.targetItem
                    if (!t || searchField.text.length === 0) return ""
                    return t.searchCount > 0
                        ? (t.searchIndex) + "/" + t.searchCount
                        : qsTranslate("FinnOS", "keine Treffer")
                }
                text: countStr
                color: {
                    const t = searchOverlay.targetItem
                    return (t && t.searchCount > 0) ? "#9ED2FF" : "#FFB3C2"
                }
                font.family: FinnTheme.fontFamily
                font.pixelSize: 11
                font.weight: Font.Medium
            }
        }

        Row {
            id: navRow
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            FinnIconButton {
                iconName: "chevron-left"
                buttonSize: 26
                iconSize: 13
                onClicked: if (searchOverlay.targetItem) searchOverlay.targetItem.searchPrev()
            }
            FinnIconButton {
                iconName: "chevron-right"
                buttonSize: 26
                iconSize: 13
                onClicked: if (searchOverlay.targetItem) searchOverlay.targetItem.searchNext()
            }
            FinnIconButton {
                iconName: "x"
                buttonSize: 26
                iconSize: 13
                onClicked: searchOverlay.close()
            }
        }
    }

    // Appearance panel: terminal colour scheme and monospace font. Both are
    // properties of the view and persist in finn-terminal.conf.
    Item {
        id: appearanceOverlay
        anchors.fill: parent
        z: 68
        visible: win.appearanceOpen

        Keys.onEscapePressed: function(event) {
            if (win.appearanceOpen) { event.accepted = true; win.appearanceOpen = false }
        }

        MouseArea {
            anchors.fill: parent
            onClicked: win.appearanceOpen = false
        }

        FinnSquircle {
            anchors.top: parent.top
            anchors.topMargin: 44
            anchors.right: parent.right
            anchors.rightMargin: 12
            width: Math.min(300, parent.width - 24)
            height: appearanceCol.implicitHeight + 32
            radius: FinnTheme.radiusLg
            color: win.termFrost(0.94)
            borderColor: win.termHair
            borderWidth: 0.7
            shadow: true
            shadowAlpha: 44

            MouseArea { anchors.fill: parent; onClicked: function(m) { m.accepted = true } }

            Column {
                id: appearanceCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 16
                spacing: 12

                Text {
                    text: qsTranslate("FinnOS", "Appearance")
                    color: win.termInk
                    font.family: FinnTheme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.Medium
                }

                Text {
                    text: qsTranslate("FinnOS", "Colour Scheme")
                    color: win.termDim
                    font.family: FinnTheme.fontFamily
                    font.pixelSize: 11
                }

                // Aktive Palette: die 8 Terminalfarben des aktuellen Schemas
                // sind immer sichtbar, noch bevor irgendein Dropdown offen ist.
                Row {
                    spacing: 5

                    Repeater {
                        model: 8
                        delegate: Rectangle {
                            width: 16; height: 16; radius: 4
                            border.width: 1
                            border.color: FinnTheme.withAlpha("#FFFFFF", 0.18)
                            color: {
                                const item = termRepeater.itemAt(win.activeTabIndex)
                                if (!item) return "#3A4450"
                                const cols = item.schemeColors(item.colorScheme)
                                return cols.length === 8 ? cols[index] : "#3A4450"
                            }
                        }
                    }

                    Text {
                        leftPadding: 4
                        text: {
                            const item = termRepeater.itemAt(win.activeTabIndex)
                            return item ? item.schemeNames()[item.colorScheme] : ""
                        }
                        color: win.termDim
                        font.family: FinnTheme.fontFamily
                        font.pixelSize: 11
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }

                Row {
                    spacing: 8

                    // Theme-Zeile: aktueller Name + 8-Farb-Mini-Palette,
                    // Klick klappt die Liste aller Schemata auf.
                    Rectangle {
                        width: 218
                        height: 34
                        radius: FinnTheme.radiusSm
                        color: win.schemeListOpen ? FinnTheme.withAlpha("#5CAEFF", 0.14) : FinnTheme.withAlpha("#FFFFFF", 0.05)
                        border.width: 1
                        border.color: win.schemeListOpen ? "#5CAEFF" : win.termHair

                        Row {
                            anchors.left: parent.left
                            anchors.leftMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 3

                            Repeater {
                                model: 8
                                delegate: Rectangle {
                                    width: 10; height: 10; radius: 3
                                    color: {
                                        const item = termRepeater.itemAt(win.activeTabIndex)
                                        if (!item) return "#3A4450"
                                        const cols = item.schemeColors(item.colorScheme)
                                        return cols.length === 8 ? cols[index] : "#3A4450"
                                    }
                                }
                            }

                            Text {
                                leftPadding: 6
                                text: {
                                    const item = termRepeater.itemAt(win.activeTabIndex)
                                    return item ? item.schemeNames()[item.colorScheme] : ""
                                }
                                color: win.termInk
                                font.family: FinnTheme.fontFamily
                                font.pixelSize: 12
                            }
                        }

                        Text {
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            text: win.schemeListOpen ? "\u25B4" : "\u25BE"
                            color: win.termDim
                            font.pixelSize: 11
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: win.schemeListOpen = !win.schemeListOpen
                        }
                    }
                }

                // Klappliste: alle Schemata mit Palette + Name
                Column {
                    width: 218
                    spacing: 2
                    visible: win.schemeListOpen

                    Repeater {
                        // Reaktiv an die Klappliste koppeln: eine Funktion als
                        // Modell würde nur einmal evaluiert und blieb leer.
                        model: win.schemeListOpen ? win.schemeNamesDynamic() : []

                        delegate: Rectangle {
                            required property string modelData
                            required property int index
                            readonly property int schemeIdx: index
                            width: 218
                            height: 28
                            radius: 6
                            color: schemeRowMa.containsMouse
                                ? FinnTheme.withAlpha("#FFFFFF", 0.08)
                                : (schemeRowSel ? FinnTheme.withAlpha("#5CAEFF", 0.16) : "transparent")
                            readonly property bool schemeRowSel: {
                                const item = termRepeater.itemAt(win.activeTabIndex)
                                return item ? item.colorScheme === index : false
                            }

                            Row {
                                anchors.left: parent.left
                                anchors.leftMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 3

                                Repeater {
                                    model: 8
                                    delegate: Rectangle {
                                        width: 8; height: 8; radius: 2
                                        readonly property int paletteIdx: index
                                        color: {
                                            const item = termRepeater.itemAt(win.activeTabIndex)
                                            if (!item) return "#3A4450"
                                            const cols = item.schemeColors(schemeIdx)
                                            return cols.length === 8 ? cols[paletteIdx] : "#3A4450"
                                        }
                                    }
                                }

                                Text {
                                    leftPadding: 5
                                    text: modelData
                                    color: schemeRowSel ? "#5CAEFF" : win.termInk
                                    font.family: FinnTheme.fontFamily
                                    font.pixelSize: 12
                                }
                            }

                            MouseArea {
                                id: schemeRowMa
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    const item = termRepeater.itemAt(win.activeTabIndex)
                                    if (item) item.colorScheme = index
                                    win.schemeListOpen = false
                                }
                            }
                        }
                    }
                }

                Text {
                    width: parent.width
                    text: qsTranslate("FinnOS", "Font size: use A- / A+ in the tab bar or Ctrl+scroll in the terminal.")
                    color: win.termDim
                    font.family: FinnTheme.fontFamily
                    font.pixelSize: 10
                    wrapMode: Text.WordWrap
                    lineHeight: 1.35
                }
            }
        }
    }



    // Terminal-Einstellungen: dediziertes Fenster mit echten SDK-Kontrollen
    // (FinnGlassPanel mit Backdrop-Blur, FinnSettingRow mit Icons, Toggles).
    Item {
        id: terminalSettingsOverlay
        anchors.fill: parent
        z: 74
        visible: win.terminalSettingsOpen
        focus: win.terminalSettingsOpen

        Keys.onEscapePressed: function(event) {
            if (win.terminalSettingsOpen) {
                event.accepted = true
                win.terminalSettingsOpen = false
            }
        }

        MouseArea {
            anchors.fill: parent
            onClicked: win.terminalSettingsOpen = false
        }

        // Refresh-Tick: Datei-basierte Werte (Fetch-Regen) im Panel frisch
        // halten, damit externe Änderungen sichtbar werden.
        Timer {
            interval: 800
            running: win.terminalSettingsOpen
            repeat: true
            onTriggered: win.settingsTick++
        }

        FinnGlassPanel {
            anchors.centerIn: parent
            width: 470
            height: Math.min(parent.height - 40, settingsCol.implicitHeight + 44)
            radius: FinnTheme.radiusLg
            // Kein Wallpaper-Glas: Frost in der Farbe des Terminals
            fillColor: win.termFrost(0.9)
            shadow: true
            shadowAlpha: 80
            specularRim: true

            FinnIconButton {
                anchors.top: parent.top
                anchors.topMargin: 10
                anchors.right: parent.right
                anchors.rightMargin: 10
                iconName: "x"
                onClicked: win.terminalSettingsOpen = false
            }

            Flickable {
                id: settingsFlick
                anchors.fill: parent
                anchors.margins: 16
                contentHeight: settingsCol.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                // R8-6: Wheel-Events explizit an den Flickable binden — in
                // Wayland-Clients erreichen sie sonst nicht sicher das Panel
                // (das Terminal-View darunter frisst sie als Scrollback).
                WheelHandler {
                    orientation: Qt.Vertical
                    onWheel: function(event) {
                        if (event.angleDelta.y === 0) return
                        settingsFlick.contentY -= event.angleDelta.y / 120 * 48
                        event.accepted = true
                    }
                }

                Column {
                    id: settingsCol
                    width: parent.width
                    spacing: 6

                    Row {
                        spacing: 8
                        FinnIcon {
                            name: "sliders"
                            size: 17
                            tint: "#5CAEFF"
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            text: qsTranslate("FinnOS", "Terminal-Einstellungen")
                            color: win.termInk
                            font.family: FinnTheme.fontFamily
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    Item { width: 1; height: 4 }

                    // ---------- Darstellung ----------
                    Row {
                        spacing: 7
                        FinnIcon { name: "swatch-book"; size: 13; tint: win.termDim; anchors.verticalCenter: parent.verticalCenter }
                        Text {
                            text: qsTranslate("FinnOS", "Darstellung")
                            color: win.termDim
                            font.family: FinnTheme.fontFamily
                            font.pixelSize: 11
                            font.letterSpacing: 0.6
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

 FinnSettingRow {
     titleColor: win.termInk
     subtitleColor: win.termDim
     iconTint: win.termDim
                        width: parent.width
                        title: qsTranslate("FinnOS", "Theme")
                        iconName: "swatch-book"
                        Text {
                            text: {
                                const it = termRepeater.itemAt(win.activeTabIndex)
                                return it ? it.schemeNames()[it.colorScheme] : ""
                            }
                            color: "#5CAEFF"
                            font.family: FinnTheme.fontFamily
                            font.pixelSize: 12
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    FinnSettingRow {
                        titleColor: win.termInk
                        subtitleColor: win.termDim
                        iconTint: win.termDim
                        width: parent.width
                        title: qsTranslate("FinnOS", "Schriftgröße")
                        iconName: "zoom-in"
                        Row {
                            spacing: 6
                            anchors.verticalCenter: parent.verticalCenter
                            FinnIconButton { iconName: "minimise"; onClicked: { const it = termRepeater.itemAt(win.activeTabIndex); if (it) it.fontSize = Math.max(10, it.fontSize - 1) } }
                            Text {
                                text: {
                                    const it = termRepeater.itemAt(win.activeTabIndex)
                                    return it ? (it.fontSize + " px") : "–"
                                }
                                color: win.termInk
                                font.family: FinnTheme.fontFamily
                                font.pixelSize: 12
                                width: 42
                                horizontalAlignment: Text.AlignHCenter
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            FinnIconButton { iconName: "zoom-in"; onClicked: { const it = termRepeater.itemAt(win.activeTabIndex); if (it) it.fontSize = Math.min(28, it.fontSize + 1) } }
                        }
                    }

                    FinnSettingRow {
                        titleColor: win.termInk
                        subtitleColor: win.termDim
                        iconTint: win.termDim
                        width: parent.width
                        title: qsTranslate("FinnOS", "Cursor blinken")
                        iconName: "mouse"
                        FinnToggle {
                            checked: { const it = termRepeater.itemAt(win.activeTabIndex); return it ? it.cursorBlink : false }
                            onToggled: function(c) { const it = termRepeater.itemAt(win.activeTabIndex); if (it) it.cursorBlink = c }
                        }
                    }

                    Item { width: 1; height: 4 }

                    // ---------- Verhalten ----------
                    Row {
                        spacing: 7
                        FinnIcon { name: "sliders"; size: 13; tint: win.termDim; anchors.verticalCenter: parent.verticalCenter }
                        Text {
                            text: qsTranslate("FinnOS", "Verhalten")
                            color: win.termDim
                            font.family: FinnTheme.fontFamily
                            font.pixelSize: 11
                            font.letterSpacing: 0.6
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    FinnSettingRow {
                        titleColor: win.termInk
                        subtitleColor: win.termDim
                        iconTint: win.termDim
                        width: parent.width
                        title: qsTranslate("FinnOS", "Copy bei Auswahl")
                        iconName: "copy"
                        FinnToggle {
                            checked: { const it = termRepeater.itemAt(win.activeTabIndex); return it ? it.copyOnSelect : false }
                            onToggled: function(c) { const it = termRepeater.itemAt(win.activeTabIndex); if (it) it.copyOnSelect = c }
                        }
                    }

                    FinnSettingRow {
                        titleColor: win.termInk
                        subtitleColor: win.termDim
                        iconTint: win.termDim
                        width: parent.width
                        title: qsTranslate("FinnOS", "Warnung bei mehrzeiligem Einfügen")
                        iconName: "shield"
                        FinnToggle {
                            checked: win.pasteGuardEnabled
                            onToggled: function(c) { win.pasteGuardEnabled = c }
                        }
                    }

                    FinnSettingRow {
                        titleColor: win.termInk
                        subtitleColor: win.termDim
                        iconTint: win.termDim
                        width: parent.width
                        title: qsTranslate("FinnOS", "Scrollback-Zeilen")
                        iconName: "list"
                        Row {
                            spacing: 6
                            anchors.verticalCenter: parent.verticalCenter
                            FinnIconButton { iconName: "minimise"; onClicked: { if (sbLabel.idx > 0) { sbLabel.idx -= 1; sbLabel.apply() } } }
                            Text {
                                id: sbLabel
                                property var steps: [1000, 5000, 10000, 50000]
                                property int idx: {
                                    const it = termRepeater.itemAt(win.activeTabIndex)
                                    if (!it) return 1
                                    const cur = it.scrollbackLimit
                                    for (let i = 0; i < steps.length; ++i) if (steps[i] === cur) return i
                                    return 1
                                }
                                text: steps[idx].toLocaleString()
                                color: win.termInk
                                font.family: FinnTheme.fontFamily
                                font.pixelSize: 12
                                width: 56
                                horizontalAlignment: Text.AlignHCenter
                                anchors.verticalCenter: parent.verticalCenter
                                function apply() { const it = termRepeater.itemAt(win.activeTabIndex); if (it) it.scrollbackLimit = steps[idx] }
                            }
                            FinnIconButton { iconName: "zoom-in"; onClicked: { if (sbLabel.idx < 3) { sbLabel.idx += 1; sbLabel.apply() } } }
                        }
                    }

                    Item { width: 1; height: 4 }

                    // ---------- Fetch-Banner ----------
                    Row {
                        spacing: 7
                        FinnIcon { name: "terminal-square"; size: 13; tint: win.termDim; anchors.verticalCenter: parent.verticalCenter }
                        Text {
                            text: qsTranslate("FinnOS", "Fetch-Banner")
                            color: win.termDim
                            font.family: FinnTheme.fontFamily
                            font.pixelSize: 11
                            font.letterSpacing: 0.6
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    FinnSettingRow {
                        titleColor: win.termInk
                        subtitleColor: win.termDim
                        iconTint: win.termDim
                        width: parent.width
                        title: qsTranslate("FinnOS", "Banner automatisch beim Öffnen")
                        iconName: "play"
                        FinnToggle {
                            checked: { const it = termRepeater.itemAt(win.activeTabIndex); return it ? it.fetchBanner() : true }
                            onToggled: function(c) { const it = termRepeater.itemAt(win.activeTabIndex); if (it) it.setFetchBanner(c) }
                        }
                    }

                    FinnSettingRow {
                        id: fetchRainRow
                        titleColor: win.termInk
                        subtitleColor: win.termDim
                        iconTint: win.termDim
                        width: parent.width
                        title: qsTranslate("FinnOS", "Fetch-Regen")
                        iconName: "code-01"
                        // R8-1: Der Code-Regen wirkt ausschließlich im Hacker-Theme —
                        // den Selektor nur dort zeigen, sonst stellt man im Standard
                        // etwas ein, das nie passiert.
                        readonly property bool hackerTheme: {
                            win.settingsTick
                            const it = termRepeater.itemAt(win.activeTabIndex)
                            if (!it) return false
                            // R8: colorScheme kann beim ersten Frame noch -1 sein —
                            // ungeprägter Index crasht (Segfault, stiller Tod).
                            const names = it.schemeNames()
                            const idx = it.colorScheme
                            if (!(idx >= 0 && idx < names.length)) return false
                            const n = names[idx]
                            return n.toLowerCase().indexOf("hacker") >= 0
                        }
                        visible: hackerTheme
                        subtitle: qsTranslate("FinnOS", "Nur im Hacker-Theme sichtbar")
                        Row {
                            spacing: 5
                            anchors.verticalCenter: parent.verticalCenter
                            Repeater {
                                model: [qsTranslate("FinnOS", "aus"), qsTranslate("FinnOS", "dezent"), qsTranslate("FinnOS", "stark")]
                                delegate: Rectangle {
                                    required property int index
                                    required property string modelData
                                    width: 52; height: 24; radius: 6
                                    color: rainSel ? "#2E6FB8" : FinnTheme.withAlpha("#FFFFFF", 0.05)
                                    border.width: rainSel ? 1 : 0
                                    border.color: "#5CAEFF"
                                    readonly property bool rainSel: {
                                        win.settingsTick
                                        const item = termRepeater.itemAt(win.activeTabIndex)
                                        return item ? item.fetchRain() === index : false
                                    }
                                    Text {
                                        anchors.centerIn: parent
                                        text: parent.modelData
                                        color: parent.rainSel ? "#F4FAFF" : win.termDim
                                        font.family: FinnTheme.fontFamily
                                        font.pixelSize: 11
                                        font.weight: parent.rainSel ? Font.DemiBold : Font.Normal
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: { const it = termRepeater.itemAt(win.activeTabIndex); if (it) it.setFetchRain(index) }
                                    }
                                }
                            }
                        }
                    }

                    Item { width: 1; height: 4 }

                    // ---------- Sync (Reddit-Feature: Broadcast-Input) ----------
                    Row {
                        spacing: 7
                        FinnIcon { name: "layers"; size: 13; tint: win.termDim; anchors.verticalCenter: parent.verticalCenter }
                        Text {
                            text: qsTranslate("FinnOS", "Split-Sync")
                            color: win.termDim
                            font.family: FinnTheme.fontFamily
                            font.pixelSize: 11
                            font.letterSpacing: 0.6
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    FinnSettingRow {
                        titleColor: win.termInk
                        subtitleColor: win.termDim
                        iconTint: win.termDim
                        width: parent.width
                        title: qsTranslate("FinnOS", "Eingabe in beide Panes (Broadcast)")
                        subtitle: qsTranslate("FinnOS", "Getipptes landet gleichzeitig links und rechts")
                        iconName: "layers"
                        FinnToggle {
                            checked: win.broadcastInput
                            onToggled: function(c) { win.setBroadcastInput(c) }
                        }
                    }

                    Text {
                        width: parent.width
                        text: "Ctrl+Shift+C/V · Ctrl+Shift+F Suche · Ctrl+Shift+B Broadcast · Ctrl+Scroll Schriftgröße"
                        color: win.termDim
                        font.family: FinnTheme.fontFamily
                        font.pixelSize: 10
                        wrapMode: Text.WordWrap
                    }
                }
            }
        }
    }

    // Multi-line paste confirmation: a clipboard with newlines can smuggle
    // commands into shells without bracketed paste, so we ask first.
    Item {
        id: pasteConfirmOverlay
        anchors.fill: parent
        z: 72
        visible: win.pasteConfirmOpen
        focus: win.pasteConfirmOpen

        Keys.onEscapePressed: function(event) {
            if (win.pasteConfirmOpen) {
                event.accepted = true
                win.pasteConfirmOpen = false
                const item = termRepeater.itemAt(win.activeTabIndex)
                if (item) item.cancelPaste()
            }
        }

        Rectangle { anchors.fill: parent; color: "#88000000" }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: {
                win.pasteConfirmOpen = false
                const item = termRepeater.itemAt(win.activeTabIndex)
                if (item) item.cancelPaste()
            }
        }

        FinnSquircle {
            anchors.centerIn: parent
            width: Math.min(380, parent.width - 40)
            height: pasteCol.implicitHeight + 40
            radius: FinnTheme.radiusLg
            color: win.termFrost(0.94)
            borderColor: FinnTheme.hair
            borderWidth: 0.7
            shadow: true
            shadowAlpha: 44

            MouseArea { anchors.fill: parent; onClicked: function(m) { m.accepted = true } }

            Column {
                id: pasteCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 20
                spacing: 12

                Text {
                    text: qsTranslate("FinnOS", "Paste multiple lines?")
                    color: FinnTheme.ink
                    font.family: FinnTheme.fontFamily
                    font.pixelSize: 15
                    font.weight: Font.Medium
                }

                Text {
                    width: parent.width
                    text: qsTranslate("FinnOS", "The clipboard contains %1 lines. Each line runs as its own command — make sure this is what you want.").arg(win.pasteLines)
                    color: FinnTheme.dim
                    font.family: FinnTheme.fontFamily
                    font.pixelSize: 13
                    lineHeight: 1.4
                    wrapMode: Text.WordWrap
                }

                Item { width: 1; height: 4 }

                Row {
                    anchors.right: parent.right
                    spacing: 8

                    FinnButton {
                        text: qsTranslate("FinnOS", "Cancel")
                        variant: "secondary"
                        onClicked: {
                            win.pasteConfirmOpen = false
                            const item = termRepeater.itemAt(win.activeTabIndex)
                            if (item) item.cancelPaste()
                        }
                    }

                    FinnButton {
                        text: qsTranslate("FinnOS", "Paste")
                        onClicked: {
                            win.pasteConfirmOpen = false
                            const item = termRepeater.itemAt(win.activeTabIndex)
                            if (item) item.confirmPaste()
                        }
                    }
                }
            }
        }
    }

    // Multi-tab close confirmation overlay (in-window modal matching FinnOS design)
    Item {
        id: confirmCloseOverlay
        anchors.fill: parent
        z: 70
        visible: win.confirmCloseOpen
        focus: win.confirmCloseOpen

        Keys.onEscapePressed: function(event) {
            if (win.confirmCloseOpen) {
                event.accepted = true
                win.confirmCloseOpen = false
            }
        }
        Keys.onReturnPressed: function(event) {
            if (win.confirmCloseOpen) {
                event.accepted = true
                win.forceClose = true
                win.confirmCloseOpen = false
                win.close()
            }
        }

        Rectangle {
            anchors.fill: parent
            color: "#88000000"
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: win.confirmCloseOpen = false
        }

        FinnSquircle {
            anchors.centerIn: parent
            width: Math.min(390, parent.width - 40)
            height: confirmCol.implicitHeight + 40
            radius: FinnTheme.radiusLg
            color: win.termFrost(0.94)
            borderColor: FinnTheme.hair
            borderWidth: 0.7
            shadow: true
            shadowAlpha: 44

            MouseArea {
                anchors.fill: parent
                onClicked: function(mouse) { mouse.accepted = true }
            }

            Column {
                id: confirmCol
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 20
                spacing: 12

                Row {
                    spacing: 10
                    width: parent.width

                    FinnIcon {
                        name: "terminal"
                        size: 20
                        tint: FinnTheme.warning
                        anchors.verticalCenter: parent.verticalCenter
                    }

                    Text {
                        text: qsTranslate("FinnOS", "Close Terminal?")
                        color: FinnTheme.ink
                        font.family: FinnTheme.fontFamily
                        font.pixelSize: 15
                        font.weight: Font.Medium
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }

                Text {
                    width: parent.width
                    text: {
                        const n = tabsModel.count + (win.splitView ? 1 : 0)
                        return qsTranslate("FinnOS", "There are %1 active terminal sessions open. Closing this window will end all of them.").arg(n)
                    }
                    color: FinnTheme.dim
                    font.family: FinnTheme.fontFamily
                    font.pixelSize: 13
                    lineHeight: 1.4
                    wrapMode: Text.WordWrap
                }

                Item { width: 1; height: 4 }

                Row {
                    anchors.right: parent.right
                    spacing: 8

                    FinnButton {
                        text: qsTranslate("FinnOS", "Cancel")
                        variant: "secondary"
                        onClicked: win.confirmCloseOpen = false
                    }

                    FinnButton {
                        text: qsTranslate("FinnOS", "Close All")
                        variant: "danger"
                        onClicked: {
                            win.forceClose = true
                            win.confirmCloseOpen = false
                            win.close()
                        }
                    }
                }
            }
        }
    }
}
