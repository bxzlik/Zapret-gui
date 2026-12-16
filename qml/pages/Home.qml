import QtQuick
import ZapretGui

Item {
    id: home
    required property string path
    signal browse()
    readonly property bool picked: path.length > 0
    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: home.height < 410 ? -10 : -22
        width: parent.width
        SignalArt {
            width: parent.width
            height: Math.max(162, Math.min(210, home.height - 210))
        }
        Text {
            objectName: "greeting"
            anchors.horizontalCenter: parent.horizontalCenter
            text: home.picked ? Strings.picked : Strings.setup
            font.pixelSize: 26
            font.bold: true
            color: Ui.text
        }
        Item { height: 9; width: 1 }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: home.picked ? Strings.pending : Strings.guidance
            font.pixelSize: 15
            color: Ui.muted
        }
        Item { height: 25; width: 1 }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 10
            Action {
                objectName: "browse"
                primary: true
                text: home.picked ? Strings.change : Strings.choose
                glyph: "folder"
                onClicked: home.browse()
            }
            Action {
                objectName: "releases"
                text: Strings.releases
                glyph: "arrow-right-up"
                onClicked: Qt.openUrlExternally("https://github.com/Flowseal/zapret-discord-youtube/releases/latest")
            }
        }
        Item { width: 1; height: 16; visible: home.picked }
        Field {
            visible: home.picked
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(430, parent.width - 32)
            readOnly: true
            horizontalAlignment: TextInput.AlignHCenter
            Accessible.name: Strings.folder
            text: home.path
        }
    }
}
