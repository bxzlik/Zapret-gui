import QtQuick
import ZapretGui

Row {
    id: root
    required property var options
    required property int current
    signal chosen(int index)
    spacing: 5

    Repeater {
        model: root.options
        Action {
            id: option
            required property int index
            required property string modelData
            objectName: root.objectName + index
            text: modelData
            implicitWidth: Math.ceil(contentItem.implicitWidth) + 32
            implicitHeight: 42
            font.pixelSize: 16
            primary: index === root.current
            Accessible.role: Accessible.RadioButton
            Accessible.checked: primary
            background: Rectangle {
                radius: height / 2
                color: option.primary ? Ui.accent
                     : option.hovered || option.visualFocus ? Ui.optionHover : Ui.optionFill
                Behavior on color { ColorAnimation { duration: 150 } }
            }
            onClicked: if (!primary) root.chosen(index)
        }
    }
}
