import QtQuick
import Qt.labs.platform as Native
import ZapretGui

Native.SystemTrayIcon {
    id: tray
    required property var host
    readonly property var process: host.process
    readonly property var connection: host.connection
    readonly property string status: process.status
    property string previous: ""
    visible: host.nativeTray && available
    icon.source: "qrc:/assets/tray.svg"
    tooltip: "Zapret GUI  ·  " + Strings.states[status]
    onActivated: reason => {
        if (reason === Native.SystemTrayIcon.Trigger || reason === Native.SystemTrayIcon.DoubleClick)
            host.restoreWindow()
    }
    onMessageClicked: host.restoreWindow()
    onStatusChanged: {
        const last = previous
        previous = status
        if (!last || last === "Detecting" || !visible || host.active
                || !Ui.preferences.notifications || !supportsMessages) return
        if (!["Starting", "Stopping", "Restarting", "Detecting"].includes(status))
            showMessage("Zapret GUI", Strings.states[status])
    }

    menu: Native.Menu {
        Native.MenuItem {
            objectName: "trayOpen"
            text: Strings.showGui
            onTriggered: tray.host.restoreWindow()
        }
        Native.MenuSeparator {}
        Native.MenuItem { enabled: false; text: Strings.states[tray.status] }
        Native.MenuItem {
            objectName: "trayToggle"
            text: tray.process.running ? Strings.stop : Strings.start
            enabled: tray.host.trayCanChange && tray.process.canToggle
            onTriggered: if (enabled) tray.process.toggle()
        }
        Native.MenuItem {
            text: Strings.restart
            enabled: tray.host.trayCanChange && tray.process.running
            onTriggered: if (enabled) tray.process.restart()
        }
        Native.Menu {
            id: choices
            title: Strings.strategy
            enabled: tray.host.trayCanChange && !tray.process.locked && tray.connection.strategies.length > 0
            Instantiator {
                model: tray.connection.strategies
                delegate: Native.MenuItem {
                    required property int index
                    required property string modelData
                    objectName: "trayStrategy" + index
                    text: (tray.connection.strategy === modelData ? "✓  " : "") + modelData.replace(/&/g, "&&")
                    onTriggered: if (choices.enabled && tray.connection.strategy !== modelData)
                                     tray.connection.choose(modelData)
                }
                onObjectAdded: (index, item) => choices.insertItem(index, item)
                onObjectRemoved: (index, item) => choices.removeItem(item)
            }
        }
        Native.MenuSeparator {}
        Native.MenuItem {
            objectName: "trayExit"
            text: Strings.exitGui
            enabled: !tray.host.changingSystem
            onTriggered: tray.host.exitGui()
        }
    }
}
