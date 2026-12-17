import QtQuick
import ZapretGui

Item {
    id: home
    required property var connection
    required property var process
    required property var service
    signal browse()
    readonly property bool connected: connection.strategies.length > 0
    readonly property bool busy: connection.stage !== "" && !process.locked
    readonly property bool showPower: (connected || service.installed) && !busy
    readonly property bool canChoose: !process.locked && !service.busy && connected
                                      && !(service.running && connection.launchBlocked)
    readonly property string selected: service.running ? service.strategy : connection.strategy
    readonly property bool hasPath: connection.folder !== ""
    readonly property bool warning: connected && /[^\x20-\x7e]|[!%&^()]/.test(connection.folder)
    readonly property string feedback: {
        if (service.message) return Strings.serviceFeedback(service)
        if (connection.launchBlocked) return Strings.serviceText[connection.driverStatus]
        if (connection.message)
            return Strings.messages[connection.message] + (connection.detail ? " — " + connection.detail : "")
        if (["denied", "failed", "deleting"].includes(service.state)) return Strings.serviceText[service.state]
        if (connected && !connection.compatible) return Strings.serviceText.unsupported
        if (connection.strategy && !connection.strategyCompatible) return Strings.serviceText.format
        if (connection.driverStatus && !service.busy) return Strings.serviceText[connection.driverStatus]
        if (service.running && !connection.strategy) return Strings.messages.changed
        if (service.restartPending) return Strings.listMessages.restart
        return Strings.runHints[service.status] || (warning && !process.locked ? Strings.pathHint : "")
    }

    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: home.connected ? -4 : -10
        width: parent.width
        SignalArt {
            visible: !home.showPower && !home.hasPath && !home.feedback
            width: parent.width
            height: Math.max(156, Math.min(210, home.height - 220))
        }
        Item {
            visible: home.showPower
            width: parent.width
            height: Math.max(108, Math.min(196, home.height - (home.feedback ? 270 : 220)))
            SignalArt {
                anchors.centerIn: parent
                scale: Math.min(1, parent.height / 160)
                width: parent.width / scale
                height: parent.height / scale
                glyph: ""
                Action {
                    id: power
                    objectName: "power"
                    anchors.centerIn: parent
                    width: 112
                    height: width
                    glyph: "power"
                    glyphSize: 50
                    primary: service.running
                    enabled: service.canToggle
                    Accessible.name: service.running ? Strings.stop : Strings.start
                    background: Rectangle {
                        radius: width / 2
                        color: power.primary ? Ui.accent : power.hovered ? Ui.hover : Ui.control
                        Behavior on color { ColorAnimation { duration: 150 } }
                    }
                    // A fast stop may finish before Windows delivers the second click.
                    Timer { id: powerGuard; interval: Qt.styleHints.mouseDoubleClickInterval }
                    onClicked: {
                        if (powerGuard.running) return
                        powerGuard.start()
                        service.toggle()
                    }
                }
            }
        }
        Text {
            objectName: "greeting"
            anchors.horizontalCenter: parent.horizontalCenter
            text: home.busy ? Strings.messages[connection.stage]
                : home.showPower ? Strings.states[service.status]
                : Strings.setup
            font.pixelSize: home.busy || home.showPower ? 22 : 26
            font.bold: true
            color: Ui.text
        }
        Item { height: 9; width: 1 }
        Text {
            visible: !home.busy
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: !home.showPower ? Strings.guidance
                : service.installed ? (service.fromBatch ? Strings.batchService : Strings.serviceTitle)
                    + "  ·  " + (service.automatic ? Strings.autoOn : Strings.autoOff)
                : connection.strategy && service.status === "Off" ? (service.automatic ? Strings.installAuto : Strings.installManual)
                : Strings.strategies + "  ·  " + connection.strategies.length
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
        Item { width: 1; height: 14; visible: home.showPower }
        Item {
            id: strategySlot
            visible: home.showPower
            width: Math.min(340, parent.width)
            height: 42
            anchors.horizontalCenter: parent.horizontalCenter
            Action {
                objectName: "strategy"
                enabled: home.canChoose
                width: parent.width
                maxLabelWidth: width - 58
                text: home.selected || Strings.selectBat
                primary: !home.selected
                ink: primary ? Ui.accentText : Ui.text
                opacity: 1
                Accessible.name: Strings.strategies + " " + text
                onClicked: choices.toggle()
                Keys.onDownPressed: choices.open()
                Text {
                    anchors { right: parent.right; rightMargin: 15; verticalCenter: parent.verticalCenter }
                    text: "⌄"
                    visible: home.canChoose
                    color: parent.ink
                }
            }
            ChoiceMenu {
                id: choices
                objectName: "strategies"
                anchor: strategySlot
                width: strategySlot.width
                margins: 10
                maxRows: Math.max(4, Math.min(7, Math.floor((home.height - 155) / 38)))
                y: -height - 5
                transformOrigin: Item.Bottom
                options: connection.strategies
                current: options.indexOf(home.selected)
                onChosen: index => service.choose(options[index])
            }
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
        Text {
            objectName: "feedback"
            width: parent.width
            visible: !home.busy && text.length > 0
            text: home.feedback
            textFormat: Text.PlainText
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            color: Ui.secondaryText
            font.pixelSize: 14
        }
        Item { height: home.connected ? 10 : 21; width: 1 }
        Row {
            visible: !home.busy && !process.locked
            enabled: !service.busy
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 10
            Action {
                objectName: "browse"
                visible: !service.installed
                primary: !home.connected
                text: Strings.choose
                glyph: "folder"
                onClicked: home.browse()
            }
            Action {
                objectName: "download"
                visible: !service.installed
                text: Strings.download
                onClicked: connection.download()
            }
            Action {
                objectName: "removeStopped"
                visible: service.state === "stopped"
                text: Strings.removeStopped
                onClicked: service.remove()
            }
            Action {
                objectName: "refresh"
                visible: home.hasPath && (!service.running || !service.canRestart || service.message === "changed"
                                         || (connection.driverStatus !== "" && connection.driverStatus !== "driverChecking"))
                text: Strings.refresh
                onClicked: {
                    connection.refresh()
                    process.checkStatus()
                    service.refresh()
                }
            }
            Action {
                objectName: "restart"
                visible: service.running && !home.busy
                enabled: service.canRestart
                text: Strings.restart
                Timer { id: restartGuard; interval: Qt.styleHints.mouseDoubleClickInterval }
                onClicked: {
                    if (restartGuard.running) return
                    restartGuard.start()
                    service.restart()
                }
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
            visible: !home.busy && !home.showPower
            text: Strings.releases
            glyph: "arrow-right-up"
            onClicked: Qt.openUrlExternally("https://github.com/Flowseal/zapret-discord-youtube/releases/latest")
        }
    }
}
