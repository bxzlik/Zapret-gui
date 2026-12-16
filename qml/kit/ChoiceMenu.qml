import QtQuick
import QtQuick.Controls.Basic as Basic
import ZapretGui

AnchorPopup {
    id: root
    required property var options
    property var icons: []
    required property int current
    property int maxRows: 6
    property bool keyboardNavigation: false
    signal chosen(int index)
    padding: 6
    width: 168
    height: Math.min(maxRows, options.length) * 38 + 2 * padding
    onAboutToShow: {
        keyboardNavigation = false
        items.currentIndex = Math.max(0, current)
        items.positionViewAtIndex(items.currentIndex, ListView.Contain)
        items.forceActiveFocus(Qt.OtherFocusReason)
    }
    function select(index) {
        if (index < 0 || index >= options.length) return
        close()
        chosen(index)
    }
    contentItem: ListView {
        id: items
        clip: true
        model: root.options
        keyNavigationWraps: true
        boundsBehavior: Flickable.StopAtBounds
        highlightMoveDuration: 0
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Up || event.key === Qt.Key_Down)
                root.keyboardNavigation = true
        }
        Keys.onReturnPressed: root.select(currentIndex)
        Keys.onSpacePressed: root.select(currentIndex)
        Basic.ScrollBar.vertical: Basic.ScrollBar { policy: Basic.ScrollBar.AsNeeded }
        delegate: Action {
            id: row
            required property int index
            required property string modelData
            width: items.width
            height: 38
            focusPolicy: Qt.NoFocus
            pressScale: 0.98
            selected: index === root.current
            background: null
            ink: selected ? Ui.accent : hovered || ListView.isCurrentItem ? Ui.text : Ui.overlay(0.78)
            Accessible.name: modelData
            Accessible.checked: selected
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 2
                height: 12
                radius: 1
                color: Ui.accent
                visible: root.keyboardNavigation && row.ListView.isCurrentItem
            }
            contentItem: Item {
                Glyph {
                    anchors.left: parent.left
                    anchors.leftMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    visible: root.icons.length > 0
                    symbol: root.icons[row.index] || ""
                    size: 18
                    color: row.ink
                }
                Text {
                    anchors { left: parent.left; right: parent.right; leftMargin: root.icons.length ? 40 : 10
                              rightMargin: 38; verticalCenter: parent.verticalCenter }
                    color: row.ink
                    text: row.modelData
                    textFormat: Text.PlainText
                    elide: Text.ElideMiddle
                }
                Glyph {
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    symbol: "check"
                    size: 17
                    visible: row.selected
                    color: Ui.accent
                }
            }
            onClicked: root.select(index)
        }
    }
}
