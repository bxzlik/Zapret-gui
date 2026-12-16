import QtQuick
import QtQuick.Controls.Basic
import ZapretGui

TextField {
    id: field
    implicitHeight: 42
    leftPadding: 14
    rightPadding: 14
    font.pixelSize: 14
    color: Ui.text
    placeholderTextColor: Ui.muted
    selectionColor: Ui.accent
    selectedTextColor: Ui.accentText
    selectByMouse: true
    background: Rectangle {
        visible: !field.readOnly
        color: field.activeFocus ? Ui.hover : Ui.control
        radius: 12
    }
}
