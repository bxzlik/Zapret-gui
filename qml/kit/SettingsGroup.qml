import QtQuick
import ZapretGui

Column {
    id: group
    required property string title
    property bool compact: false
    default property alias rows: body.data

    width: parent.width
    spacing: 8
    Text {
        x: 3
        text: group.title
        color: Ui.muted
        font.pixelSize: 14
        font.weight: Font.DemiBold
    }
    Rectangle {
        width: group.width
        height: body.implicitHeight + 2 * body.y
        radius: 18
        color: Ui.settingsSurface
        Column {
            id: body
            x: 18
            y: group.compact ? 11 : 18
            width: parent.width - 2 * x
            spacing: group.compact ? 8 : 16
        }
    }
}
