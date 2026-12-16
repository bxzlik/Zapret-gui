import QtQuick
import QtQuick.Controls.Basic as Basic

Flickable {
    id: scroll
    required property Item section
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    contentWidth: width
    contentHeight: section.implicitHeight
    Basic.ScrollBar.vertical: Basic.ScrollBar { policy: Basic.ScrollBar.AsNeeded }
    Connections {
        target: scroll.Window.window
        function onActiveFocusItemChanged() {
            const item = scroll.Window.window.activeFocusItem
            if (!item || !item.visualFocus) return
            let p = item
            while (p && p !== scroll.section) p = p.parent
            if (!p) return
            const y = item.mapToItem(scroll.section, 0, 0).y
            if (y < scroll.contentY) scroll.contentY = Math.max(0, y - 10)
            else if (y + item.height > scroll.contentY + scroll.height)
                scroll.contentY = y + item.height - scroll.height + 10
        }
    }
}
