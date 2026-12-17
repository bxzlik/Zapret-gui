import QtQuick
import Qt.labs.platform as Native
import ZapretGui

Native.SystemTrayIcon {
    id: tray
    required property var host
    readonly property var service: host.service
    readonly property string selected: service.running ? service.strategy : connection.strategy
    readonly property var connection: host.connection
    readonly property string status: service.status
    property string previous: ""
    visible: host.nativeTray && available
    icon.source: "qrc:/assets/tray.svg"
    tooltip: "Zapret GUI  ·  " + Strings.states[status]
    onActivated: reason => {
        if (reason === Native.SystemTrayIcon.Trigger || reason === Native.SystemTrayIcon.DoubleClick)
            host.restoreWindow()
    }
    function notifyUpdate(name, version) {
        if (visible && !host.active && Ui.preferences.notifications && supportsMessages)
            showMessage(Strings.updates, name + "  " + version)
    }
    onMessageClicked: host.restoreWindow()
    onStatusChanged: {
        const last = previous
        previous = status
        if (!last || last === "Detecting" || !visible || host.active
                || !Ui.preferences.notifications || !supportsMessages) return
        if (!["Starting", "Stopping", "Restarting", "Detecting", "Confirming"].includes(status))
            showMessage("Zapret GUI", Strings.states[status])
    }

    property Connections alerts: Connections {
        target: tray.service
        function onChanged() {
            if (tray.service.message && tray.visible && !tray.host.active && Ui.preferences.notifications
                    && tray.supportsMessages && tray.service.message !== tray.lastError)
                tray.showMessage("Zapret GUI", Strings.serviceFeedback(tray.service))
            tray.lastError = tray.service.message
        }
    }
    property string lastError: ""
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
            text: tray.service.running ? Strings.stop : Strings.start
            enabled: tray.host.trayCanChange && tray.service.canToggle
            onTriggered: if (enabled) tray.service.toggle()
        }
        Native.MenuItem {
            text: Strings.restart
            enabled: tray.host.trayCanChange && tray.service.canRestart
            onTriggered: if (enabled) tray.service.restart()
        }
        Native.Menu {
            id: choices
            title: Strings.strategy
            enabled: tray.host.trayCanChange && !tray.host.process.locked && tray.connection.strategies.length > 0
                     && !(tray.service.running && tray.connection.launchBlocked)
            Instantiator {
                model: tray.connection.strategies
                delegate: Native.MenuItem {
                    required property int index
                    required property string modelData
                    objectName: "trayStrategy" + index
                    text: (tray.selected === modelData ? "✓  " : "") + modelData.replace(/&/g, "&&")
                    onTriggered: if (choices.enabled && tray.selected !== modelData)
                                     tray.service.choose(modelData)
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
