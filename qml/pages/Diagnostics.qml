import QtQuick
import ZapretGui

Column {
    id: root
    required property var platform
    required property string release
    readonly property var labels: [Strings.system, "Qt", "Zapret GUI", "Zapret"]
    readonly property var values: [platform.systemName, platform.qtVersion, Qt.application.version, release]
    spacing: 16
    Text {
        topPadding: 8
        text: Strings.environment
        font.pixelSize: 14
        font.weight: Font.Medium
        color: Ui.muted
    }
    Column {
        id: rows
        width: parent.width
        Repeater {
            model: root.labels
            Item {
                required property int index
                required property string modelData
                height: 54
                width: rows.width
                Text { anchors.verticalCenter: parent.verticalCenter; text: modelData; color: Ui.text; font.pixelSize: 16 }
                Text {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: root.values[parent.index]
                    color: Ui.muted
                    font.pixelSize: 15
                }
            }
        }
    }
    Action {
        objectName: "copyDetails"
        text: feedback.running ? Strings.copied : Strings.copy
        glyph: feedback.running ? "check" : "copy"
        onClicked: {
            root.platform.copyText(root.labels.map((label, i) => label + " — " + root.values[i]).join("\n"))
            feedback.restart()
        }
        Timer { id: feedback; interval: 1700 }
    }
}
