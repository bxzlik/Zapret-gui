import QtQuick
import ZapretGui

Rectangle {
    id: rail
    required property int current
    signal navigate(int index)
    implicitWidth: Ui.railWidth
    color: Ui.panel
    radius: Ui.radius
    Repeater {
        model: Ui.pageIcons
        Action {
            required property int index
            required property string modelData
            objectName: "nav" + index
            width: 46
            height: width
            x: (rail.width - width) / 2
            y: index === 4 ? rail.height - height - 11 : 11 + index * 56
            glyph: selected ? modelData + "-bold" : modelData
            glyphSize: 26
            selected: rail.current === index
            Accessible.name: Strings.pages[index]
            Accessible.role: Accessible.PageTab
            Accessible.selected: selected
            onClicked: rail.navigate(index)
        }
    }
}
