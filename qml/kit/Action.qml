import QtQuick
import QtQuick.Controls.Basic
import ZapretGui

AbstractButton {
    id: self
    property string glyph
    property int glyphSize: 19
    property int maxLabelWidth: 10000
    property bool primary: false
    property bool selected: false
    property color ink: primary ? Ui.accentText : selected ? Ui.accent
                       : hovered || visualFocus ? Ui.text : text ? Ui.secondaryText : Ui.muted
    Behavior on ink { ColorAnimation { duration: 120 } }
    hoverEnabled: true
    font.pixelSize: 14
    implicitWidth: Math.max(40, contentItem.implicitWidth + (text ? 34 : 0))
    implicitHeight: 42
    Accessible.name: text
    Keys.onReturnPressed: click()
    opacity: enabled ? 1 : 0.4
    property real pressScale: 0.94
    scale: down ? pressScale : 1
    Behavior on scale { NumberAnimation { duration: 120; easing.type: Easing.OutQuad } }
    background: Rectangle {
        visible: self.primary || self.text.length > 0
        radius: 12
        color: self.primary ? Ui.accent : Ui.overlay(self.hovered ? 0.09 : 0.05)
        opacity: self.primary && self.hovered ? 0.84 : 1
        Behavior on color { ColorAnimation { duration: 150 } }
        Behavior on opacity { NumberAnimation { duration: 100 } }
    }
    Rectangle {
        visible: self.visualFocus
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 3
        width: 10
        height: 2
        radius: 1
        color: self.ink
    }
    contentItem: Item {
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 9
            Glyph {
                anchors.verticalCenter: parent.verticalCenter
                visible: self.glyph !== ""
                symbol: self.glyph
                size: self.glyphSize
                color: self.ink
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                visible: text !== ""
                textFormat: Text.PlainText
                width: Math.min(implicitWidth, self.maxLabelWidth)
                elide: Text.ElideMiddle
                text: self.text
                color: self.ink
                font.pixelSize: self.font.pixelSize
                font.weight: Font.Medium
            }
        }
    }
    HoverHandler { cursorShape: Qt.PointingHandCursor }
}
