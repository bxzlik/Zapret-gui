import QtQuick
import QtQuick.Window
import QtQuick.Dialogs
import ZapretGui

Window {
    id: window
    required property var platform
    required property var connection
    required property var process
    required property var lists
    required property var controls
    required property var service
    required property var diagnosticsModel
    required property var startup
    required property var guiUpdates
    required property var flowUpdates
    readonly property bool updateAvailable: !!guiUpdates.latest || !!flowUpdates.latest
    readonly property bool updating: [guiUpdates, flowUpdates].some(u => !!u.stage && u.stage !== "checking")
    function showUpdates(flow) {
        if (!trayCanChange || serviceWarning.visible) return
        updates.flow = flow
        updates.open()
    }
    Updates { id: updates; host: window }
    Connections {
        target: window.guiUpdates
        function onAvailable() { tray.notifyUpdate("Zapret GUI", window.guiUpdates.latest) }
    }
    Connections {
        target: window.flowUpdates
        function onAvailable() { tray.notifyUpdate("Flowseal", window.flowUpdates.latest) }
    }
    property bool nativeTray: false
    property bool trayReady: nativeTray && tray.available
    readonly property bool startHidden: trayReady && Ui.preferences.startInTray
    readonly property bool changingSystem: updating || service.busy || controls.stage === "save"
    readonly property bool guarded: editing && content.item && content.item.needsGuard
    readonly property bool trayCanChange: !updates.visible && !diagnosticsModel.stage && !changingSystem && !guarded && !controls.stage
                                           && !controls.preview.kind && !connection.stage
    function restoreWindow() {
        if (visibility === Window.Minimized) showNormal()
        else if (!visible) show()
        if (nativeTray) raise()
        requestActivate()
        process.checkStatus()
        service.refresh()
    }
    function exitGui() {
        if (changingSystem || guarded) {
            restoreWindow()
            if (!changingSystem)
                content.item.confirmLeave(() => Qt.callLater(window.exitGuiConfirmed))
            return
        }
        exitGuiConfirmed()
    }
    function exitGuiConfirmed() {
        if (changingSystem) return
        allowClose = true
        if (!visible) Qt.quit()
        else close()
    }
    Tray { id: tray; host: window }
    ServiceWarning { id: serviceWarning; host: window }
    readonly property bool managing: page === 2 && connected && connection.stage === ""
                                     && !process.locked
    property int controlTab: 0
    property int diagnosticsTab: 0
    readonly property bool connected: connection.strategies.length > 0
    readonly property bool editing: page === 1 && connected && connection.stage === ""
                                    && !process.locked
    property bool allowClose: false
    readonly property bool restartPending: service.restartPending
    function navigate(index) {
        if (index === page || changingSystem || updates.visible) return
        if (page === 3 && ["preparing", "confirm"].includes(diagnosticsModel.stage))
            diagnosticsModel.cancel()
        if (editing && content.item)
            content.item.confirmLeave(() => window.page = index)
        else
            page = index
    }
    onClosing: event => {
        if (serviceWarning.visible) {
            event.accepted = false
            serviceWarning.close()
            return
        }
        if (!allowClose && trayReady && Ui.preferences.closeToTray) {
            event.accepted = false
            hide()
            return
        }
        if (changingSystem) {
            event.accepted = false
            return
        }
        if (!allowClose && guarded) {
            event.accepted = false
            exitGui()
        }
    }
    function configurationSaved() {
        service.configurationSaved()
        diagnosticsModel.invalidateResults()
    }
    Connections {
        target: window.lists
        function onSaved() { window.configurationSaved() }
    }
    Connections {
        target: window.controls
        function onSaved() { window.configurationSaved() }
    }
    required property var chrome
    property int page: 0
    width: 900
    height: 600
    minimumWidth: 690
    minimumHeight: 500
    flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowMinMaxButtonsHint
    color: Ui.background
    title: "Zapret GUI"
    // The Windows frame is configured in main.cpp before the first show.
    visible: false

    TitleBar { id: bar; width: parent.width; host: window; chrome: window.chrome }
    Rail {
        id: rail
        anchors { left: parent.left; top: bar.bottom; bottom: parent.bottom; leftMargin: Ui.gap; bottomMargin: Ui.gap }
        current: window.page
        onNavigate: index => window.navigate(index)
    }
    Rectangle {
        anchors { left: rail.right; top: bar.bottom; right: parent.right; bottom: parent.bottom
                  leftMargin: Ui.gap; rightMargin: Ui.gap; bottomMargin: Ui.gap }
        color: Ui.panel
        radius: Ui.radius
        Item {
            id: heading
            x: Ui.padding
            width: parent.width - 2 * x
            height: 76
            Text {
                objectName: "pageTitle"
                anchors.verticalCenter: parent.verticalCenter
                text: Strings.pages[window.page]
                color: Ui.text
                font.pixelSize: 23
                font.bold: true
            }
            Row {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: 9
                visible: window.page === 0
                Glyph { visible: window.connected; symbol: "check"; size: 17; color: Ui.text }
                Rectangle { visible: !window.connected; anchors.verticalCenter: parent.verticalCenter; color: Ui.subtle; width: 7; height: 7; radius: 4 }
                Text {
                    text: window.connected ? "Flowseal  ·  " + (window.connection.version || Strings.unknown)
                         : ["Service", "External"].includes(window.process.status)
                            ? Strings.states[window.process.status] : Strings.disconnected
                    color: Ui.muted
                    font.pixelSize: 14
                }
            }
            Segmented {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                visible: window.page === 3
                objectName: "diagnosticsTab"
                options: Strings.diagnosticTabs
                current: window.diagnosticsTab
                onChosen: index => window.diagnosticsTab = index
            }
            Segmented {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                visible: window.managing
                objectName: "controlTab"
                options: Strings.controlTabs
                current: window.controlTab
                enabled: !window.service.busy && !window.controls.stage && !window.controls.preview.kind
                onChosen: index => window.controlTab = index
            }
            Segmented {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                visible: window.editing
                options: Strings.listGroups
                current: window.lists.indexOfFile < 3 ? 0 : 1
                enabled: !window.lists.busy
                onChosen: index => content.item.chooseFile(3 * index + window.lists.indexOfFile % 3)
            }
        }
        Loader {
            id: content
            anchors { top: heading.bottom; bottom: parent.bottom; left: heading.left; right: heading.right }
            sourceComponent: [home, window.editing ? editor : empty,
                              window.managing ? management : empty,
                              diagnostics, settings][window.page]
            onLoaded: enter.restart()
            NumberAnimation {
                id: enter
                target: content
                property: "opacity"
                from: 0.4
                to: 1
                duration: 150
                easing.type: Easing.OutQuad
            }
        }
    }
    Component {
        id: home
        Home {
            connection: window.connection
            process: window.process
            service: window.service
            onBrowse: picker.open()
        }
    }
    Component {
        id: editor
        Lists {
            model: window.lists
            folder: window.connection.folder
            service: window.service
            enabled: !window.service.busy
            restartPending: window.restartPending
        }
    }
    Component {
        id: management
        Controls {
            model: window.controls
            tab: window.controlTab
            service: window.service
            enabled: !window.service.busy
            restartPending: window.restartPending
            version: window.connection.version
            onOpenUpdates: window.showUpdates(true)
            Component.onCompleted: model.open(window.connection.folder, version)
            Connections {
                target: window.service
                function onSwitched(error) {
                    if (!error) window.controls.open(window.connection.folder, window.connection.version)
                }
            }
            Component.onDestruction: model.close()
        }
    }
    Component {
        id: empty
        Disconnected { page: window.page; onGoHome: window.page = 0 }
    }
    Component {
        id: diagnostics
        Diagnostics {
            platform: window.platform
            model: window.diagnosticsModel
            connection: window.connection
            service: window.service
            process: window.process
            tab: window.diagnosticsTab
        }
    }
    Component {
        id: settings
        SettingsPage {
            startup: window.startup
            service: window.service
            available: window.updateAvailable
            onOpenUpdates: window.showUpdates(!window.guiUpdates.latest && !!window.flowUpdates.latest)
        }
    }
    FolderDialog {
        id: picker
        title: Strings.folder
        onAccepted: window.connection.check(selectedFolder)
    }
    Instantiator {
        model: 5
        delegate: Shortcut {
            required property int index
            sequence: "Ctrl+" + (index + 1)
            onActivated: window.navigate(index)
        }
    }
}
