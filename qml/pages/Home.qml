import QtQuick
import ZapretGui

Item {
    id: home
    required property var connection
    signal browse()
    readonly property bool connected: connection.strategies.length > 0
    readonly property bool busy: connection.stage !== ""
    readonly property bool hasPath: connection.folder !== ""
    readonly property bool warning: connected && /[^\x20-\x7e]|[!%&^()]/.test(connection.folder)
    readonly property string feedback: connection.message
        ? Strings.messages[connection.message] + (connection.detail ? " — " + connection.detail : "")
        : warning ? Strings.pathHint : ""

    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -10
        width: parent.width
        SignalArt {
            visible: !home.connected && !home.hasPath && !home.feedback
            width: parent.width
            height: Math.max(156, Math.min(210, home.height - 220))
        }
        Text {
            objectName: "greeting"
            anchors.horizontalCenter: parent.horizontalCenter
            text: home.busy ? Strings.messages[connection.stage]
                : home.connected ? "Flowseal  ·  " + (connection.version || Strings.unknown)
                : Strings.setup
            font.pixelSize: home.busy ? 21 : 26
            font.bold: true
            color: Ui.text
        }
        Item { height: 9; width: 1 }
        Text {
            visible: !home.busy
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: home.connected ? Strings.strategies + "  ·  " + connection.strategies.length : Strings.guidance
            font.pixelSize: 15
            color: Ui.muted
        }
        Row {
            visible: connection.stage === "download"
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 12
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 240
                height: 5
                radius: 3
                color: Ui.control
                Rectangle {
                    width: parent.width * connection.progress / 100
                    height: parent.height
                    radius: parent.radius
                    color: Ui.accent
                }
            }
            Text { text: connection.progress + "%"; color: Ui.muted }
        }
        Field {
            visible: home.hasPath && !home.busy
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width
            readOnly: true
            horizontalAlignment: TextInput.AlignHCenter
            Accessible.name: Strings.folder
            text: connection.folder
        }
        Item {
            id: strategySlot
            visible: home.connected && !home.busy
            width: Math.min(340, parent.width)
            height: 42
            anchors.horizontalCenter: parent.horizontalCenter
            Action {
                objectName: "strategy"
                width: parent.width
                maxLabelWidth: width - 58
                text: connection.strategy || Strings.selectBat
                primary: true
                Accessible.name: Strings.strategies + " " + text
                onClicked: choices.toggle()
                Keys.onDownPressed: choices.open()
                Text {
                    anchors { right: parent.right; rightMargin: 15; verticalCenter: parent.verticalCenter }
                    text: "⌄"
                    color: Ui.accentText
                }
            }
            ChoiceMenu {
                id: choices
                objectName: "strategies"
                anchor: strategySlot
                width: strategySlot.width
                margins: 10
                maxRows: Math.max(3, Math.min(7, Math.floor((home.height / 2 - 43) / 38)))
                options: connection.strategies
                current: options.indexOf(connection.strategy)
                onChosen: index => connection.choose(options[index])
            }
        }
        Text {
            objectName: "feedback"
            width: parent.width
            topPadding: 8
            visible: !home.busy && text.length > 0
            text: home.feedback
            textFormat: Text.PlainText
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: Ui.secondaryText
            font.pixelSize: 14
        }
        Item { height: 21; width: 1 }
        Row {
            visible: !home.busy
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 10
            Action {
                objectName: "browse"
                primary: !home.connected
                text: Strings.choose
                glyph: "folder"
                onClicked: home.browse()
            }
            Action {
                objectName: "download"
                text: Strings.download
                onClicked: connection.download()
            }
            Action {
                objectName: "refresh"
                visible: home.hasPath
                text: Strings.refresh
                onClicked: connection.refresh()
            }
        }
        Action {
            anchors.horizontalCenter: parent.horizontalCenter
            objectName: "cancel"
            visible: home.busy
            text: Strings.cancel
            onClicked: connection.cancel()
        }
        Item { width: 1; height: 10; visible: releases.visible }
        Action {
            id: releases
            objectName: "releases"
            anchors.horizontalCenter: parent.horizontalCenter
            visible: !home.busy && !home.connected
            text: Strings.releases
            glyph: "arrow-right-up"
            onClicked: Qt.openUrlExternally("https://github.com/Flowseal/zapret-discord-youtube/releases/latest")
        }
    }
}
