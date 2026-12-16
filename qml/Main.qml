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
    readonly property bool managing: page === 2 && connected && connection.stage === ""
                                     && (!process.locked || process.running)
    property int controlTab: 0
    readonly property bool connected: connection.strategies.length > 0
    readonly property bool editing: page === 1 && connected && connection.stage === ""
                                    && (!process.locked || process.running)
    property bool allowClose: false
    property bool restartPending: false
    function navigate(index) {
        if (index === page || controls.stage === "save") return
        if (editing && content.item)
            content.item.confirmLeave(() => window.page = index)
        else
            page = index
    }
    onClosing: event => {
        if (controls.stage === "save") {
            event.accepted = false
            return
        }
        if (!allowClose && editing && content.item && content.item.needsGuard) {
            event.accepted = false
            content.item.confirmLeave(() => {
                window.allowClose = true
                Qt.callLater(() => window.close())
            })
        }
    }
    Connections {
        target: window.process
        function onChanged() {
            if (!window.process.running) window.restartPending = false
        }
    }
    Connections {
        target: window.lists
        function onSaved() { window.restartPending = window.process.running }
    }
    Connections {
        target: window.controls
        function onSaved() { window.restartPending = window.process.running }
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
                visible: window.managing
                objectName: "controlTab"
                options: Strings.controlTabs
                current: window.controlTab
                enabled: !window.controls.stage && !window.controls.preview.kind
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
            sourceComponent: [home, window.editing ? editor : empty, window.managing ? management : empty,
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
            onBrowse: picker.open()
        }
    }
    Component {
        id: editor
        Lists {
            model: window.lists
            folder: window.connection.folder
            process: window.process
            restartPending: window.restartPending
        }
    }
    Component {
        id: management
        Controls {
            model: window.controls
            tab: window.controlTab
            process: window.process
            restartPending: window.restartPending
            version: window.connection.version
            Component.onCompleted: model.open(window.connection.folder, version)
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
            release: window.connected ? window.connection.version || Strings.unknown : Strings.disconnected
        }
    }
    Component { id: settings; SettingsPage {} }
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
