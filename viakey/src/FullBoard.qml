import QtQuick

// A full-size ANSI keyboard with a media row, keyed by USB HID usage.
Item {
    id: board
    property int selected: 0
    readonly property real spanX: 22.5
    readonly property real spanY: 7.75
    readonly property real unit: Math.max(1, Math.min(width / spanX, height / spanY, 56))
    signal picked(int usage)
    // Read once here, not once per key.
    readonly property var typed: backend.typed
    readonly property var typedSeen: backend.typedSeen
    readonly property var typableList: backend.typable

    // Each row: [usage, label, width], or a number for a gap.
    function layout() {
        const rows = [
            [0, [15, [0xA8, "Mute"], [0xAA, "Vol −"], [0xA9, "Vol +"], 0.25, [0xAC, "Prev"], [0xAE, "Play"], [0xAB, "Next"]]],
            [1.25, [[0x29, "Esc"], 1, [0x3A, "F1"], [0x3B, "F2"], [0x3C, "F3"], [0x3D, "F4"], 0.5, [0x3E, "F5"], [0x3F, "F6"], [0x40, "F7"], [0x41, "F8"], 0.5,
                    [0x42, "F9"], [0x43, "F10"], [0x44, "F11"], [0x45, "F12"], 0.25, [0x46, "PrtSc"], [0x47, "ScrLk"], [0x48, "Pause"]]],
            [2.5, [[0x35, "`"], [0x1E, "1"], [0x1F, "2"], [0x20, "3"], [0x21, "4"], [0x22, "5"], [0x23, "6"], [0x24, "7"], [0x25, "8"], [0x26, "9"], [0x27, "0"],
                   [0x2D, "-"], [0x2E, "="], [0x2A, "Bksp", 2], 0.25, [0x49, "Ins"], [0x4A, "Home"], [0x4B, "PgUp"], 0.25,
                   [0x53, "Num"], [0x54, "/"], [0x55, "*"], [0x56, "−"]]],
            [3.5, [[0x2B, "Tab", 1.5], [0x14, "Q"], [0x1A, "W"], [0x08, "E"], [0x15, "R"], [0x17, "T"], [0x1C, "Y"], [0x18, "U"], [0x0C, "I"], [0x12, "O"], [0x13, "P"],
                   [0x2F, "["], [0x30, "]"], [0x31, "\\", 1.5], 0.25, [0x4C, "Del"], [0x4D, "End"], [0x4E, "PgDn"], 0.25,
                   [0x5F, "7"], [0x60, "8"], [0x61, "9"], [0x57, "+"]]],
            [4.5, [[0x39, "Caps", 1.75], [0x04, "A"], [0x16, "S"], [0x07, "D"], [0x09, "F"], [0x0A, "G"], [0x0B, "H"], [0x0D, "J"], [0x0E, "K"], [0x0F, "L"],
                   [0x33, ";"], [0x34, "'"], [0x28, "Enter", 2.25], 3.5, [0x5C, "4"], [0x5D, "5"], [0x5E, "6"]]],
            [5.5, [[0xE1, "Shift", 2.25], [0x1D, "Z"], [0x1B, "X"], [0x06, "C"], [0x19, "V"], [0x05, "B"], [0x11, "N"], [0x10, "M"], [0x36, ","], [0x37, "."], [0x38, "/"],
                   [0xE5, "Shift", 2.75], 1.25, [0x52, "↑"], 1.25, [0x59, "1"], [0x5A, "2"], [0x5B, "3"], [0x58, "⏎"]]],
            [6.5, [[0xE0, "Ctrl", 1.25], [0xE3, "Super", 1.25], [0xE2, "Alt", 1.25], [0x2C, "Space", 6.25], [0xE6, "RAlt", 1.25], [0xE7, "RSuper", 1.25],
                   [0x65, "Menu", 1.25], [0xE4, "RCtrl", 1.25], 0.25, [0x50, "←"], [0x51, "↓"], [0x4F, "→"], 0.25, [0x62, "0", 2], [0x63, "."]]]
        ]
        const keys = []
        for (const [y, row] of rows) {
            let x = 0
            for (const item of row) {
                if (typeof item === "number") { x += item; continue }
                const w = item[2] || 1
                keys.push({ usage: item[0], label: item[1], x: x, y: y, w: w })
                x += w
            }
        }
        return keys
    }

    Item {
        anchors.centerIn: parent
        width: board.spanX * board.unit
        height: board.spanY * board.unit
        Repeater {
            model: board.layout()
            Rectangle {
                id: cap
                required property var modelData
                readonly property bool down: board.typed.indexOf(modelData.usage) >= 0
                readonly property bool hit: board.typedSeen.indexOf(modelData.usage) >= 0
                // Dimmed: nothing in this keymap sends it.
                readonly property bool typable: !backend.connected || board.typableList.indexOf(modelData.usage) >= 0
                x: modelData.x * board.unit + 1
                y: modelData.y * board.unit + 1
                width: modelData.w * board.unit - 2
                height: board.unit - 2
                radius: Math.min(4, theme.radius)
                color: down ? theme.accent : hit ? Qt.tint(theme.surface, Qt.alpha(theme.accent, 0.35)) : theme.surface
                border.color: board.selected === modelData.usage ? theme.accent : theme.border
                border.width: board.selected === modelData.usage ? 2 : 1
                Text {
                    font.family: theme.font
                    anchors.fill: parent
                    anchors.margins: 2
                    text: cap.modelData.label
                    textFormat: Text.PlainText
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    fontSizeMode: Text.Fit
                    minimumPixelSize: 6
                    font.pixelSize: 12
                    color: cap.down ? theme.accentForeground : cap.typable ? theme.foreground : theme.faint
                }
                MouseArea { anchors.fill: parent; onClicked: board.picked(cap.modelData.usage) }
            }
        }
    }
}
