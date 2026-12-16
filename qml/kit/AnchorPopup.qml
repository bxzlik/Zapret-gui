import QtQuick
import QtQuick.Controls.Basic as Basic
import ZapretGui

Basic.Popup {
    id: popup
    // Use the unscaled button slot so the press animation never moves the menu.
    required property Item anchor
    parent: anchor
    x: 0
    y: anchor.height + 5
    transformOrigin: Basic.Popup.TopLeft
    focus: true
    closePolicy: Basic.Popup.CloseOnEscape | Basic.Popup.CloseOnPressOutsideParent
    background: Rectangle { radius: Ui.radius; color: Ui.raised }

    function toggle() {
        if (visible) close()
        else open()
    }

    enter: Transition {
        NumberAnimation {
            property: "opacity"; from: 0; to: 1; duration: 180
            easing.type: Easing.Bezier; easing.bezierCurve: Ui.easeSheet
        }
        NumberAnimation {
            property: "scale"; from: 0.92; to: 1; duration: 180
            easing.type: Easing.Bezier; easing.bezierCurve: Ui.easeSheet
        }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; to: 0; duration: 120; easing.type: Easing.OutQuad }
        NumberAnimation { property: "scale"; to: 0.96; duration: 120; easing.type: Easing.OutQuad }
    }
}
