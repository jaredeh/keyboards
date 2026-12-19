import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

// Put a picture or animation on the AL80's screen.
ColumnLayout {
    id: pane
    spacing: 14
    property string file: ""
    property int target: 0
    property bool crop: true
    property bool confirming: false
    property string problem: ""
    readonly property var targets: [
        { key: "home", title: qsTr("Home page animation"), w: 96, h: 64, note: qsTr("The strip on the home page, very likely where the eyes are. 96 × 64, up to 42 frames.") },
        { key: "gif", title: qsTr("GIF page"), w: 96, h: 160, note: qsTr("Full screen animation. 96 × 160, up to 160 frames.") },
        { key: "picture", title: qsTr("Picture"), w: 96, h: 160, note: qsTr("One still picture, full screen.") },
        { key: "boot", title: qsTr("Startup animation"), w: 96, h: 160, note: qsTr("Plays when the keyboard starts. 96 × 160, up to 64 frames.") }]
    readonly property var chosen: targets[target]

    function choose(url) { file = url; confirming = false; problem = "" }

    Connections {
        target: filePicker
        function onPicked(url) { pane.choose(url) }
        function onFailed(message) { pane.problem = message }
    }

    component Action: Chip { opacity: enabled ? 1 : 0.4 }

    RowLayout {
        spacing: 6
        Repeater {
            model: pane.targets
            Action {
                required property var modelData
                required property int index
                text: modelData.title
                on: pane.target === index
                enabled: !backend.sending
                onClicked: { pane.target = index; pane.confirming = false }
            }
        }
    }
    Text { font.family: theme.font; text: pane.chosen.note; color: theme.dim; textFormat: Text.PlainText }

    RowLayout {
        spacing: 20
        Rectangle {
            Layout.preferredWidth: pane.chosen.w * 3
            Layout.preferredHeight: pane.chosen.h * 3
            color: "black"
            border.color: theme.border
            clip: true
            AnimatedImage {
                anchors.fill: parent
                anchors.margins: 1
                source: pane.file
                playing: pane.chosen.key !== "picture"
                fillMode: pane.crop ? Image.PreserveAspectCrop : Image.PreserveAspectFit
            }
            Text {
                font.family: theme.font
                anchors.centerIn: parent
                width: parent.width - 16
                visible: pane.file === ""
                text: qsTr("Drop a picture or GIF here")
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
                color: theme.faint
            }
        }
        ColumnLayout {
            spacing: 8
            Layout.alignment: Qt.AlignTop
            Action { text: qsTr("Choose file…"); enabled: !backend.sending; onClicked: filePicker.pickImage() }
            CheckBox { text: qsTr("Crop to fill"); checked: pane.crop; focusPolicy: Qt.NoFocus; onToggled: pane.crop = checked }
            Action {
                text: qsTr("Send to keyboard")
                visible: !pane.confirming
                enabled: pane.file !== "" && !backend.sending
                onClicked: pane.confirming = true
            }
            Text {
                font.family: theme.font
                visible: pane.confirming
                Layout.maximumWidth: 420
                wrapMode: Text.WordWrap
                color: theme.warning
                text: pane.chosen.key === "picture"
                    ? qsTr("This adds a picture to the keyboard's memory and may push out an old one, which viakey cannot get back.")
                    : qsTr("This replaces what is stored on the keyboard. viakey cannot read the current animation, so it may be gone for good.")
            }
            RowLayout {
                visible: pane.confirming
                Action {
                    text: qsTr("Replace it")
                    on: true
                    onClicked: { pane.confirming = false; backend.sendImage(pane.file, pane.chosen.key, pane.crop) }
                }
                Action { text: qsTr("Cancel"); onClicked: pane.confirming = false }
            }
            ProgressBar { visible: backend.sending; value: backend.progress; Layout.preferredWidth: 320 }
            Text {
                font.family: theme.font
                Layout.maximumWidth: 420
                wrapMode: Text.WordWrap
                textFormat: Text.PlainText
                color: theme.foreground
                text: backend.sending ? qsTr("Sending… %1%. Keep the keyboard plugged in.").arg(Math.round(backend.progress * 100))
                                      : pane.problem || backend.screenStatus
            }
        }
    }

    RowLayout {
        spacing: 6
        Text { font.family: theme.font; text: qsTr("Show on keyboard:"); color: theme.dim }
        Action { text: qsTr("Home"); enabled: !backend.sending; onClicked: backend.showPage("home") }
        Action { text: qsTr("Picture"); enabled: !backend.sending; onClicked: backend.showPage("picture") }
        Action { text: qsTr("GIF"); enabled: !backend.sending; onClicked: backend.showPage("gif") }
        Item { implicitWidth: 16 }
        Action { text: qsTr("Set clock"); enabled: !backend.sending; onClicked: backend.syncClock() }
    }
    Item { Layout.fillHeight: true }
}
