import QtQuick
import QtQuick.Controls

// A flat button that follows the theme.
Rectangle {
    property alias text: label.text
    property bool on: false
    property string tip: ""
    signal clicked()
    implicitWidth: Math.max(38, label.implicitWidth + 20)
    implicitHeight: 34
    radius: theme.radius
    color: on ? theme.accent : mouse.containsMouse ? theme.hover : theme.surface
    Text { font.family: theme.font; id: label; anchors.centerIn: parent; color: parent.on ? theme.accentForeground : theme.foreground; font.pixelSize: 13; textFormat: Text.PlainText }
    MouseArea { id: mouse; anchors.fill: parent; hoverEnabled: true; onClicked: parent.clicked() }
    ToolTip.visible: tip !== "" && mouse.containsMouse
    ToolTip.delay: 500
    ToolTip.text: tip
}
