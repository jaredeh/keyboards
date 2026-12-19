import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1200
    height: 900
    minimumWidth: 800
    minimumHeight: 600
    visible: true
    title: "viakey"
    color: theme.background

    font.family: theme.font
    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.background: theme.background
    Material.foreground: theme.foreground
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    property bool screenOpen: false
    readonly property bool mapping: !backend.testing && !screenOpen
    property int selected: -1
    property int part: 0
    property int category: 0
    property int wanted: 0 // usage picked on the full-size board
    property var special: null // or a function picked from the list
    property int resets: 0
    // Reading backend.keys re-evaluates this when the keymap changes.
    readonly property var recipes: backend.testing && wanted && backend.keys.length ? backend.recipes(wanted) : []
    readonly property var route: special ? special.keys : recipes.length ? recipes[0].keys : []
    readonly property bool editing: mapping && !anyField.activeFocus
    readonly property var key: selected >= 0 && selected < backend.keys.length ? backend.keys[selected] : null

    function select(index, which) { selected = index; part = which; anyField.focus = false }
    function step(by) {
        if (backend.keys.length)
            select((selected + by + backend.keys.length) % backend.keys.length, 0)
    }

    Connections { target: backend; function onConnectionChanged() { if (!backend.hasScreen) win.screenOpen = false; win.selected = -1; win.category = 0; win.wanted = 0; win.special = null } }

    Shortcut { sequence: "?"; enabled: win.editing; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    onClosing: close => close.accepted = !backend.sending

    Shortcut { sequence: "Q"; enabled: !backend.testing && !backend.sending && !anyField.activeFocus; context: Qt.ApplicationShortcut; onActivated: Qt.quit() }
    Shortcut { sequence: "T"; enabled: win.editing; context: Qt.ApplicationShortcut; onActivated: backend.testing = true }
    Shortcut { sequences: [StandardKey.Undo]; enabled: win.editing; context: Qt.ApplicationShortcut; onActivated: backend.undo() }
    Shortcut { sequences: ["Ctrl+Shift+Z"]; enabled: win.editing; context: Qt.ApplicationShortcut; onActivated: backend.redo() }
    Shortcut { sequence: "Right"; enabled: win.editing; context: Qt.ApplicationShortcut; onActivated: win.step(1) }
    Shortcut { sequence: "Left"; enabled: win.editing; context: Qt.ApplicationShortcut; onActivated: win.step(-1) }
    Shortcut { sequence: "Esc"; enabled: !backend.testing; context: Qt.ApplicationShortcut; onActivated: { win.helpVisible = false; win.selected = -1; anyField.focus = false } }
    Repeater {
        model: 10
        Item {
            required property int index
            Shortcut { sequence: String(index); enabled: win.editing; context: Qt.ApplicationShortcut; onActivated: backend.layer = index }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12

        RowLayout {
            spacing: 6
            Chip { text: qsTr("Keymap"); on: win.mapping; onClicked: { win.screenOpen = false; backend.testing = false } }
            Chip { text: qsTr("Test"); on: backend.testing; enabled: !backend.sending; onClicked: { win.screenOpen = false; backend.testing = true } }
            Chip { text: qsTr("Screen"); on: win.screenOpen; visible: backend.hasScreen; onClicked: { backend.testing = false; win.screenOpen = true } }
            Item { implicitWidth: 16 }
            Repeater {
                model: win.mapping ? backend.layerCount : 0
                Chip {
                    required property int index
                    text: backend.layerNames[index] || String(index)
                    on: backend.layer === index
                    onClicked: backend.layer = index
                }
            }
            Item { Layout.fillWidth: true }
            Text { font.family: theme.font; text: backend.name; color: theme.dim; textFormat: Text.PlainText }
            Chip { text: "?"; onClicked: win.helpVisible = !win.helpVisible }
        }

        Text {
            font.family: theme.font
            Layout.fillWidth: true
            visible: text !== ""
            text: backend.status
            textFormat: Text.PlainText
            wrapMode: Text.WordWrap
            color: theme.warning
            font.pixelSize: 15
        }

        ScreenPane {
            id: screenPane
            visible: win.screenOpen
            Layout.fillWidth: true
            Layout.fillHeight: true
        }

        Item {
            id: board
            visible: !win.screenOpen
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: 6
            readonly property real spanX: backend.keys.reduce((m, k) => Math.max(m, k.x + k.w), 1)
            readonly property real spanY: backend.keys.reduce((m, k) => Math.max(m, k.y + k.h), 1)
            readonly property real unit: Math.min(width / spanX, height / spanY, 72)

            Item {
                anchors.centerIn: parent
                width: board.spanX * board.unit
                height: board.spanY * board.unit
                Repeater {
                    model: backend.keys
                    Rectangle {
                        id: cap
                        required property var modelData
                        required property int index
                        readonly property bool down: backend.testing && backend.pressed[index] === true
                        readonly property bool hit: backend.testing && backend.seen[index] === true
                        readonly property bool chosen: !backend.testing && win.selected === index && win.part === 0
                        readonly property bool onRoute: backend.testing && win.route.indexOf(index) >= 0
                        x: modelData.x * board.unit + 2
                        y: modelData.y * board.unit + 2
                        width: modelData.w * board.unit - 4
                        height: modelData.h * board.unit - 4
                        transform: Rotation {
                            angle: cap.modelData.r
                            origin.x: cap.modelData.rx * board.unit - cap.x
                            origin.y: cap.modelData.ry * board.unit - cap.y
                        }
                        radius: modelData.encoder >= 0 ? width / 2 : theme.radius
                        color: down || chosen ? theme.accent : hit ? Qt.tint(theme.surface, Qt.alpha(theme.accent, 0.35)) : theme.surface
                        border.color: onRoute ? theme.accent : theme.border
                        border.width: onRoute ? 3 : 1
                        Text {
                            font.family: theme.font
                            anchors.fill: parent
                            anchors.margins: 3
                            text: cap.modelData.label
                            textFormat: Text.PlainText
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            fontSizeMode: Text.Fit
                            minimumPixelSize: 7
                            font.pixelSize: 13
                            color: cap.down || cap.chosen ? theme.accentForeground : theme.foreground
                        }
                        opacity: modelData.ghost ? 0.45 : 1
                        MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: if (!backend.testing) win.select(cap.index, 0) }
                        ToolTip.visible: over.containsMouse && modelData.desc !== undefined
                        ToolTip.delay: 400
                        ToolTip.text: modelData.desc || ""
                    }
                }
            }
        }

        Text {
            font.family: theme.font
            visible: backend.testing
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            textFormat: Text.PlainText
            color: theme.foreground
            font.pixelSize: 15
            text: !backend.connected ? ""
                : win.special ? win.special.title + ":  " + win.special.how
                : !win.wanted ? qsTr("Click a key below to see how to type it.")
                : win.recipes.length ? win.recipes.slice(0, 3).map(r => r.text).join("\n")
                : qsTr("Nothing in this keymap sends that key.")
        }

        FullBoard {
            visible: backend.testing
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: 7
            selected: win.wanted
            onPicked: usage => { win.special = null; win.wanted = usage }
        }

        Text {
            font.family: theme.font
            visible: backend.testing && backend.connected
            text: qsTr("Special functions")
            color: theme.dim
        }
        ScrollView {
            id: extras
            visible: backend.testing && backend.connected
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: 6
            clip: true
            ScrollBar.vertical.policy: ScrollBar.AlwaysOn
            Flow {
                width: extras.availableWidth - 14
                spacing: 4
                Repeater {
                    model: backend.specials
                    Rectangle {
                        id: card
                        required property var modelData
                        readonly property bool bound: modelData.keys.length > 0
                        // Lit when the computer receives it, or, for what stays inside
                        // the keyboard, when its switches are all held.
                        readonly property bool down: modelData.usage && backend.typed.indexOf(modelData.usage) >= 0
                            ? true
                            : backend.matrixTest && bound && !modelData.turn && !modelData.usage
                              && modelData.keys.every(i => backend.pressed[i] === true)
                        property bool hit: false
                        property int reset: win.resets
                        onDownChanged: if (down) hit = true
                        onResetChanged: hit = false
                        width: Math.floor((extras.availableWidth - 14) / Math.max(1, Math.floor(extras.availableWidth / 280))) - 4
                        height: words.implicitHeight + 12
                        radius: Math.min(4, theme.radius)
                        color: down ? theme.accent : hit ? Qt.tint(theme.surface, Qt.alpha(theme.accent, 0.35)) : theme.surface
                        border.color: win.special && win.special.code === modelData.code ? theme.accent : "transparent"
                        Column {
                            id: words
                            x: 8
                            y: 6
                            width: parent.width - 16
                            Text {
                                font.family: theme.font
                                width: parent.width
                                text: card.modelData.title
                                textFormat: Text.PlainText
                                wrapMode: Text.WordWrap
                                font.pixelSize: 13
                                color: card.down ? theme.accentForeground : card.bound ? theme.foreground : theme.faint
                            }
                            Text {
                                font.family: theme.font
                                width: parent.width
                                text: card.modelData.how
                                textFormat: Text.PlainText
                                wrapMode: Text.WordWrap
                                font.pixelSize: 11
                                color: card.down ? theme.accentForeground : card.bound ? theme.dim : theme.faint
                            }
                        }
                        MouseArea { anchors.fill: parent; onClicked: { win.wanted = 0; win.special = card.modelData } }
                    }
                }
            }
        }

        // Knob turns are keys too.
        Flow {
            Layout.fillWidth: true
            spacing: 6
            visible: win.mapping
            Repeater {
                model: backend.keys
                Row {
                    required property var modelData
                    required property int index
                    visible: modelData.encoder >= 0
                    spacing: 6
                    Chip { text: "↺  " + (modelData.ccw || ""); on: win.selected === index && win.part === 1; onClicked: win.select(index, 1) }
                    Chip { text: "↻  " + (modelData.cw || ""); on: win.selected === index && win.part === 2; onClicked: win.select(index, 2) }
                }
            }
        }

        ColumnLayout {
            visible: win.mapping && backend.connected
            spacing: 8

            RowLayout {
                Text {
                    font.family: theme.font
                    color: theme.dim
                    textFormat: Text.PlainText
                    text: !win.key ? qsTr("Click a key to change it")
                        : win.part === 1 ? qsTr("Turn left: %1").arg(win.key.ccwName || "")
                        : win.part === 2 ? qsTr("Turn right: %1").arg(win.key.cwName || "")
                        : qsTr("Key: %1").arg(win.key.name)
                }
                Item { Layout.fillWidth: true }
                TextField {
                    id: anyField
                    Layout.preferredWidth: 260
                    enabled: win.key !== null
                    placeholderText: qsTr("Any: LCTL(KC_C), LT(1,KC_SPC)")
                    property bool bad: false
                    Material.accent: bad ? theme.warning : theme.accent
                    onTextEdited: bad = false
                    onAccepted: {
                        bad = !backend.assignText(win.selected, win.part, text)
                        if (!bad) { clear(); focus = false }
                    }
                }
                Chip { text: qsTr("Undo"); enabled: backend.canUndo; opacity: enabled ? 1 : 0.4; onClicked: backend.undo() }
                Chip { text: qsTr("Redo"); enabled: backend.canRedo; opacity: enabled ? 1 : 0.4; onClicked: backend.redo() }
            }

            Flow {
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: backend.palette
                    Chip {
                        required property var modelData
                        required property int index
                        text: modelData.title
                        on: win.category === index
                        onClicked: win.category = index
                    }
                }
            }

            ScrollView {
                id: picker
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(190, win.height * 0.18)
                clip: true
                Flow {
                    width: picker.availableWidth
                    spacing: 4
                    Repeater {
                        model: backend.palette.length > win.category ? backend.palette[win.category].keys : []
                        Chip {
                            required property var modelData
                            text: modelData.label.replace("\n", " ")
                            tip: modelData.name
                            opacity: win.key ? 1 : 0.5
                            onClicked: if (win.key) backend.assign(win.selected, win.part, modelData.code)
                        }
                    }
                }
            }
        }

        RowLayout {
            visible: backend.testing
            Text {
                font.family: theme.font
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                color: theme.dim
                text: (!backend.connected ? qsTr("Press any key.")
                    : backend.matrixTest ? qsTr("Top: your switches. Bottom: what the computer receives.")
                    : qsTr("This firmware does not report its switches, so the top board is guessed from what keys type. Fn may not show."))
                    + " " + (inhibitor.active ? qsTr("Desktop shortcuts are paused; click Keymap to get them back.")
                                              : qsTr("Desktop shortcuts are still active, so some keys may not reach this window."))
            }
            Text { font.family: theme.font; text: backend.lastEvent; textFormat: Text.PlainText; color: theme.foreground }
            Chip { text: qsTr("Reset"); onClicked: { win.resets++; backend.resetTest() } }
        }
    }

    DropArea {
        anchors.fill: parent
        onDropped: drop => {
            if (!drop.hasUrls)
                return
            const url = drop.urls[0].toString()
            if (win.screenOpen)
                screenPane.choose(url)
            else
                backend.importDefinition(url)
        }
    }

    Rectangle {
        anchors.centerIn: parent
        visible: win.helpVisible
        width: help.implicitWidth + 48
        height: help.implicitHeight + 48
        radius: theme.radius
        color: theme.surface
        border.color: theme.accent
        MouseArea { anchors.fill: parent; onClicked: win.helpVisible = false }
        Text {
            font.family: theme.font
            id: help
            anchors.centerIn: parent
            color: theme.foreground
            lineHeight: 1.4
            text: qsTr("T  test keys (click Keymap to return)\n0–9  switch layer (Base is 0)\n← →  move between keys\nCtrl+Z / Ctrl+Shift+Z  undo, redo\nEsc  deselect\nQ  quit\n\nChanges are written to the keyboard at once.")
        }
    }
}
