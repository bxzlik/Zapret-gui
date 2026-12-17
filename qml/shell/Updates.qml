import QtQuick
import QtQuick.Controls.Basic as Basic
import ZapretGui

Basic.Popup {
    id: root
    objectName: "updates"
    required property var host
    property bool flow: false
    readonly property var channel: flow ? host.flowUpdates : host.guiUpdates
    readonly property bool downloading: ["downloading", "baseline"].includes(channel.stage)
    readonly property bool busy: !!channel.stage
    readonly property string source: flow ? "Flowseal/zapret-discord-youtube" : "bxzlik/Zapret-gui"
    readonly property string status: {
        const key = channel.stage || channel.message
        if (!channel.version) return root.flow && !host.connected ? Strings.disconnected : Strings.unknown
        if (!key || key === "available") return ""
        const text = Strings.updateText[key] || Strings.serviceText[key] || Strings.messages[key] || Strings.serviceText.failed
        const recovery = flow && !busy && host.service.message === key ? host.service.recovery : ""
        return text + (downloading ? "  " + channel.progress + "%" : recovery ? " " + Strings.serviceText[recovery] : "")
    }
    parent: host.contentItem
    anchors.centerIn: parent
    width: Math.min(host.width - 44, 616)
    height: Math.min(host.height - 36, 532)
    padding: 22
    modal: true
    focus: true
    closePolicy: host.updating ? Basic.Popup.NoAutoClose : Basic.Popup.CloseOnEscape
    background: Rectangle { radius: Ui.radius; color: Ui.raised }
    Basic.Overlay.modal: Rectangle { color: "#70000000" }
    onOpened: closeButton.forceActiveFocus(Qt.TabFocusReason)
    onFlowChanged: details.contentY = 0

    component Paragraph: Text {
        width: parent.width
        textFormat: Text.PlainText
        color: Ui.muted
        font.pixelSize: 14
        wrapMode: Text.Wrap
        lineHeight: 1.15
        visible: text.length > 0
    }

    contentItem: Item {
        Item {
            id: header
            width: parent.width
            height: 36
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: Strings.updates
                color: Ui.text
                font.pixelSize: 21
                font.bold: true
            }
            Action {
                id: closeButton
                objectName: "closeUpdates"
                anchors.right: parent.right
                height: 36
                glyph: "dismiss"
                Accessible.name: Strings.close
                enabled: !root.host.updating
                onClicked: root.close()
            }
        }
        Segmented {
            id: tabs
            objectName: "updateComponent"
            anchors { top: header.bottom; topMargin: 12 }
            options: ["Zapret GUI" + (root.host.guiUpdates.latest ? "  •" : ""),
                      "Flowseal" + (root.host.flowUpdates.latest ? "  •" : "")]
            enabled: !root.host.updating
            current: Number(root.flow)
            onChosen: index => root.flow = !!index
        }
        SettingsScroll {
            id: details
            anchors { left: parent.left; right: parent.right; top: tabs.bottom; topMargin: 16
                      bottom: feedback.top; bottomMargin: 10 }
            section: body
            Column {
                id: body
                width: details.width - 12
                spacing: 12
                Paragraph {
                    text: (root.flow ? "Flowseal" : "Zapret GUI") + "  " + root.channel.version
                          + (root.channel.latest ? "   →   " + root.channel.latest : "")
                          + (root.flow || root.channel.kind === "dev" ? "" : "   ·   " + root.channel.kind.toUpperCase())
                    color: Ui.text
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                }
                Paragraph { text: Strings.autoUpdates }
                Segmented {
                    objectName: "updateInterval"
                    options: Strings.intervals
                    current: root.channel.interval
                    enabled: !root.busy
                    onChosen: index => root.channel.interval = index
                }
                Paragraph {
                    text: root.channel.kind === "dev" ? Strings.updateText.dev
                          : !root.channel.version ? "" : root.flow ? Strings.updateFlow : Strings.updateGui
                }
                Paragraph { text: root.channel.notes; color: Ui.secondaryText }
                Action {
                    text: Strings.history
                    onClicked: Qt.openUrlExternally("https://github.com/" + root.source + "/releases")
                }
            }
        }
        Column {
            id: feedback
            width: parent.width
            anchors { bottom: actions.top; bottomMargin: 12 }
            spacing: 8
            Paragraph { text: root.status; color: Ui.secondaryText }
            Rectangle {
                height: 4
                width: parent.width
                radius: 2
                visible: root.downloading
                color: Ui.control
                Rectangle {
                    width: parent.width * root.channel.progress / 100
                    height: parent.height
                    radius: 2
                    color: Ui.accent
                }
            }
        }
        Flow {
            id: actions
            width: parent.width
            anchors.bottom: parent.bottom
            spacing: Ui.gap
            Action {
                objectName: "checkUpdate"
                text: Strings.checkNow
                visible: !root.busy
                enabled: !!root.channel.version
                onClicked: root.channel.check()
            }
            Action {
                objectName: "installUpdate"
                primary: true
                visible: !root.busy && !!root.channel.latest && root.channel.kind !== "dev"
                text: Strings.install.arg(root.channel.latest)
                onClicked: root.channel.install(false)
            }
            Action {
                objectName: "rollbackUpdate"
                visible: !root.busy && !!root.channel.previous
                text: Strings.rollback.arg(root.channel.previous)
                onClicked: root.channel.install(true)
            }
            Action {
                objectName: "cancelUpdate"
                text: Strings.cancel
                visible: root.busy && root.channel.stage !== "switching"
                onClicked: root.channel.cancel()
            }
        }
    }
}
