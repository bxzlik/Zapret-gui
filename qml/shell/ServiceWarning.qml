import QtQuick
import QtQuick.Window
import QtQuick.Controls.Basic as Basic
import ZapretGui

Basic.Popup {
    id: warning
    objectName: "serviceWarning"
    required property var host
    property string operation
    property string folder
    property string strategy
    property bool automatic
    property bool accepted: false

    parent: host.contentItem
    anchors.centerIn: parent
    width: Math.min(524, host.width - 44)
    padding: 24
    modal: true
    focus: true
    closePolicy: Basic.Popup.CloseOnEscape
    background: Rectangle { radius: Ui.radius; color: Ui.raised }
    Basic.Overlay.modal: Rectangle { color: "#70000000" }
    onOpened: cancelButton.forceActiveFocus(Qt.TabFocusReason)
    onClosed: host.service.resolveWarning(accepted)

    Connections {
        target: warning.host.service
        function onWarningRequested(action, folder, strategy, automatic) {
            warning.operation = action === "restart" && strategy !== warning.host.service.strategy ? "change" : action
            warning.folder = folder
            warning.strategy = strategy
            warning.automatic = automatic
            warning.accepted = false
            if (!warning.host.visible || warning.host.visibility === Window.Minimized || !warning.host.active)
                warning.host.restoreWindow()
            warning.open()
        }
    }

    component Paragraph: Text {
        width: parent.width
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
        color: Ui.secondaryText
        font.pixelSize: 14
        lineHeight: 1.15
    }

    contentItem: Column {
        spacing: 15
        Paragraph {
            text: Strings.folderWarning
            color: Ui.text
            font.pixelSize: 19
            font.bold: true
        }
        Paragraph { text: Strings.folderRisk }
        Paragraph { visible: warning.operation === "change"; text: Strings.recoveryHint }
        Rectangle {
            width: parent.width
            height: details.implicitHeight + 24
            radius: 12
            color: Ui.control
            Column {
                id: details
                anchors.centerIn: parent
                width: parent.width - 28
                spacing: 5
                Paragraph {
                    text: warning.strategy
                    color: Ui.text
                    font.weight: Font.Medium
                    maximumLineCount: 2
                    elide: Text.ElideMiddle
                }
                Paragraph {
                    text: warning.folder
                    maximumLineCount: 3
                    elide: Text.ElideMiddle
                }
            }
        }
        Paragraph { visible: warning.automatic; text: Strings.bootRisk }
        Row {
            anchors.right: parent.right
            spacing: Ui.gap
            Action {
                id: cancelButton
                objectName: "cancelServiceWarning"
                text: Strings.cancel
                primary: true
                onClicked: warning.close()
            }
            Action {
                objectName: "acceptServiceWarning"
                text: Strings.serviceProceed[warning.operation] || ""
                onClicked: {
                    warning.accepted = true
                    warning.close()
                }
            }
        }
    }
}
