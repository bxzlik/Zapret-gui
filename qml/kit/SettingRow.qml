import QtQuick
import ZapretGui

Item {
    id: row
    required property string title
    property int verticalPadding: 7
    default property alias control: slot.data

    width: parent.width
    implicitHeight: Math.max(label.implicitHeight, slot.height) + 2 * verticalPadding
    Text {
        id: label
        anchors {
            left: parent.left
            leftMargin: 3
            right: slot.left
            rightMargin: 13
            verticalCenter: parent.verticalCenter
        }
        text: row.title
        wrapMode: Text.WordWrap
        color: Ui.text
        font.pixelSize: 17
        font.weight: Font.Medium
    }
    Item {
        id: slot
        anchors.right: parent.right
        anchors.rightMargin: 3
        anchors.verticalCenter: parent.verticalCenter
        implicitWidth: childrenRect.width
        implicitHeight: childrenRect.height
    }
}
