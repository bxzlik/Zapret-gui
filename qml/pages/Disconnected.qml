import QtQuick
import ZapretGui

Item {
    id: root
    required property int page
    signal goHome()
    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -20
        width: Math.min(400, parent.width - 24)
        spacing: 14
        Glyph {
            anchors.horizontalCenter: parent.horizontalCenter
            symbol: Ui.pageIcons[root.page]
            size: 46
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.page === 1 ? Strings.listsTitle : Strings.controlsTitle
            font.pixelSize: 22
            font.bold: true
            color: Ui.text
        }
        Text {
            width: parent.width
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            text: root.page === 1 ? Strings.listsHint : Strings.controlsHint
            font.pixelSize: 15
            lineHeight: 1.25
            color: Ui.muted
        }
        Item { width: 1; height: 2 }
        Action {
            anchors.horizontalCenter: parent.horizontalCenter
            objectName: "backHome"
            text: Strings.goHome
            glyph: "home"
            onClicked: root.goHome()
        }
    }
}
