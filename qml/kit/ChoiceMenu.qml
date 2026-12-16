import QtQuick
import ZapretGui

AnchorPopup {
    id: root
    required property var options
    required property var icons
    required property int current
    signal chosen(int index)
    padding: 6
    width: 168
    onAboutToShow: items.itemAt(current).forceActiveFocus(Qt.OtherFocusReason)
    contentItem: Column {
        Repeater {
            id: items
            model: root.options
            Action {
                id: row
                required property int index
                required property string modelData
                width: parent.width
                height: 38
                pressScale: 0.98
                selected: index === root.current
                background: null
                ink: selected ? Ui.accent : hovered || visualFocus ? Ui.text : Ui.overlay(0.78)
                Accessible.name: modelData
                Accessible.checked: selected
                contentItem: Item {
                    Glyph { anchors.left: parent.left; anchors.leftMargin: 10; anchors.verticalCenter: parent.verticalCenter; symbol: root.icons[index]; size: 18; color: row.ink }
                    Text { anchors.left: parent.left; anchors.leftMargin: 40; anchors.verticalCenter: parent.verticalCenter; color: row.ink; text: modelData }
                    Glyph { anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter; symbol: "check"; size: 17; visible: row.selected; color: Ui.accent }
                }
                Keys.onUpPressed: items.itemAt((index + items.count - 1) % items.count).forceActiveFocus(Qt.TabFocusReason)
                Keys.onDownPressed: items.itemAt((index + 1) % items.count).forceActiveFocus(Qt.TabFocusReason)
                onClicked: { root.close(); root.chosen(index) }
            }
        }
    }
}
