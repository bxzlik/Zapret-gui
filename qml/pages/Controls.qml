import QtQuick
import QtQuick.Controls.Basic as Basic
import ZapretGui

Item {
    id: root
    required property var model
    required property var process
    required property bool restartPending
    required property int tab
    required property string version
    readonly property var values: model.values
    readonly property bool ready: values.game !== undefined
    readonly property bool busy: model.stage !== ""
    readonly property string info: {
        if (busy) return Strings.working
        const msg = model.message
        if (msg === "newVersion") return Strings.controlMessages.newVersion.arg(model.latest)
        if (msg && msg !== "saved")
            return Strings.controlMessages[msg] || Strings.listMessages[msg] || Strings.messages[msg] || ""
        if (tab === 0 && process.status === "Service") return Strings.controlMessages.service
        if (tab === 0 && process.status === "External") return Strings.listMessages.external
        if (restartPending) return Strings.listMessages.restart
        return msg ? Strings.listMessages.saved : ""
    }
    onTabChanged: scroll.contentY = 0

    component Picker: Item {
        id: picker
        required property string setting
        required property var choices
        readonly property int current: root.values[setting] ?? -1
        width: Math.min(290, root.width * 0.53)
        height: 42
        Action {
            objectName: picker.setting + "Picker"
            anchors.right: parent.right
            maxLabelWidth: picker.width - 36
            text: picker.choices[picker.current] || (picker.choices.length ? Strings.noMatch : Strings.noBins)
            enabled: picker.choices.length > 0
            onClicked: {
                const above = picker.mapToItem(root.Window.window.contentItem, 0, 0).y
                choicesMenu.y = above > choicesMenu.height + 16 ? -choicesMenu.height - 5 : picker.height + 5
                choicesMenu.toggle()
            }
        }
        ChoiceMenu {
            id: choicesMenu
            objectName: picker.setting + "Menu"
            anchor: picker
            width: picker.width
            transformOrigin: y < 0 ? Basic.Popup.BottomRight : Basic.Popup.TopRight
            margins: 12
            maxRows: 5
            options: picker.choices
            current: picker.current
            onChosen: index => {
                if (index !== picker.current) root.model.change(picker.setting, index)
            }
        }
    }

    component CompactGroup: SettingsGroup { compact: true }
    component CompactRow: SettingRow { verticalPadding: 0 }

    Flickable {
        id: scroll
        anchors { top: parent.top; bottom: footer.top; left: parent.left; right: parent.right }
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        contentWidth: width
        contentHeight: body.implicitHeight
        visible: root.ready
        Basic.ScrollBar.vertical: Basic.ScrollBar { policy: Basic.ScrollBar.AsNeeded }
        Connections {
            target: root.Window.window
            function onActiveFocusItemChanged() {
                const item = root.Window.window.activeFocusItem
                if (!item || !item.visualFocus) return
                let p = item
                while (p && p !== body) p = p.parent
                if (!p) return
                const y = item.mapToItem(body, 0, 0).y
                if (y < scroll.contentY) scroll.contentY = Math.max(0, y - 10)
                else if (y + item.height > scroll.contentY + scroll.height)
                    scroll.contentY = y + item.height - scroll.height + 10
            }
        }
        Column {
            id: body
            width: scroll.width
            spacing: 14
            bottomPadding: 6
            enabled: !root.busy
            CompactGroup {
                visible: root.tab === 0
                title: "Flowseal  ·  " + root.version
                CompactRow {
                    title: "Game Filter"
                    Segmented {
                        objectName: "gameMode"
                        options: Strings.gameOptions
                        current: root.values.game ?? -1
                        onChosen: index => root.model.change("game", index)
                    }
                }
                CompactRow {
                    title: Strings.portTitle
                    Action {
                        objectName: "editPorts"
                        maxLabelWidth: root.width * 0.48
                        text: (root.values.tcp || "") + (root.values.tcp === root.values.udp ? "" : "  /  " + root.values.udp)
                        onClicked: ports.open()
                    }
                }
                CompactRow {
                    title: "IPSet Filter"
                    Segmented {
                        objectName: "ipMode"
                        options: Strings.ipOptions
                        current: root.values.ipset ?? -1
                        onChosen: index => root.model.change("ipset", index)
                    }
                }
                CompactRow {
                    title: "YouTube WS"
                    Picker { setting: "youtube"; choices: Strings.wsOptions }
                }
            }
            CompactGroup {
                visible: root.tab === 0
                title: "Replace Active Fakes"
                CompactRow {
                    title: "Discord UDP"
                    Picker { setting: "discord"; choices: root.values.candidates || [] }
                }
                CompactRow {
                    title: "Game Filter UDP"
                    Picker { setting: "games"; choices: root.values.candidates || [] }
                }
            }
            CompactGroup {
                visible: root.tab === 1
                title: "Flowseal  ·  " + root.version
                CompactRow {
                    title: Strings.onStart
                    Segmented {
                        objectName: "autoCheck"
                        options: Strings.checkOptions
                        current: root.values.updates ?? -1
                        onChosen: index => root.model.change("updates", index)
                    }
                }
                CompactRow {
                    title: "Flowseal"
                    Action {
                        text: Strings.checkNow
                        onClicked: root.model.request("version")
                    }
                }
                CompactRow {
                    title: "ipset-all.txt"
                    Action {
                        text: Strings.updateIP
                        onClicked: root.model.request("ipset")
                    }
                }
            }
            CompactGroup {
                visible: root.tab === 1
                title: "Windows"
                CompactRow {
                    title: Strings.systemHosts
                    Row {
                        spacing: Ui.gap
                        Action {
                            objectName: "restoreHosts"
                            text: Strings.restore
                            onClicked: root.model.request("restore")
                        }
                        Action {
                            text: Strings.preview
                            onClicked: root.model.request("hosts")
                        }
                    }
                }
            }
        }
    }
    Text {
        anchors.centerIn: parent
        visible: !root.ready
        width: parent.width
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        color: Ui.muted
        font.pixelSize: 16
        text: root.info
    }
    Item {
        id: footer
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 58
        Text {
            anchors { left: parent.left; right: actions.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
            visible: root.ready
            text: root.info
            color: Ui.muted
            font.pixelSize: 13
            wrapMode: Text.WordWrap
        }
        Row {
            id: actions
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            spacing: Ui.gap
            Action {
                text: Strings.cancel
                visible: root.model.stage === "download"
                onClicked: root.model.cancel()
            }
            Action {
                text: Strings.readAgain
                visible: !root.busy && ((!root.ready && root.version === "2.0.0") || root.model.message === "conflict")
                onClicked: root.model.reload()
            }
            Action {
                text: Strings.restart
                visible: root.restartPending && !root.busy && root.ready
                onClicked: root.process.restart()
            }
        }
    }

    component Sheet: Basic.Popup {
        parent: Basic.Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(540, root.width)
        padding: 22
        modal: true
        focus: true
        closePolicy: Basic.Popup.CloseOnEscape
        background: Rectangle { radius: Ui.radius; color: Ui.raised }
        Basic.Overlay.modal: Rectangle { color: "#70000000" }
    }
    component Caption: Text {
        width: parent.width
        wrapMode: Text.WordWrap
        color: Ui.text
        font.pixelSize: 16
        font.weight: Font.Medium
    }
    Sheet {
        id: ports
        property var initial: ({})
        readonly property bool stale: initial.tcp !== root.values.tcp || initial.udp !== root.values.udp
                                     || initial.game !== root.values.game
        onAboutToShow: {
            initial = root.values
            tcp.text = initial.tcp
            udp.text = initial.udp
        }
        onOpened: tcp.forceActiveFocus()
        contentItem: Column {
            spacing: 14
            Caption { text: Strings.portTitle }
            Caption {
                text: ports.stale ? Strings.controlMessages.conflict : Strings.portHint
                font.pixelSize: 14
                color: Ui.muted
            }
            SettingRow {
                title: "TCP"
                Field { id: tcp; objectName: "tcp"; width: ports.availableWidth - 66; Accessible.name: "TCP" }
            }
            SettingRow {
                title: "UDP"
                Field { id: udp; objectName: "udp"; width: ports.availableWidth - 66; Accessible.name: "UDP" }
            }
            Row {
                anchors.right: parent.right
                spacing: Ui.gap
                Action { text: Strings.cancel; onClicked: ports.close() }
                Action {
                    objectName: "savePorts"
                    text: Strings.save
                    primary: true
                    enabled: !root.busy && !ports.stale && root.model.validPorts(tcp.text) && root.model.validPorts(udp.text)
                    onClicked: {
                        ports.close()
                        root.model.change("game", root.values.game, tcp.text, udp.text)
                    }
                }
            }
        }
    }
    Connections {
        target: root.model
        function onChanged() {
            if (root.model.preview.kind && !review.visible) review.open()
        }
    }
    Sheet {
        id: review
        objectName: "reviewFiles"
        readonly property var dataView: root.model.preview
        readonly property bool ip: dataView.kind === "ipset"
        onClosed: root.model.cancel()
        contentItem: Column {
            spacing: 15
            Caption { text: review.ip ? Strings.updateIP : review.dataView.kind === "restore" ? Strings.restoreHosts : Strings.systemHosts }
            Caption {
                font.pixelSize: 14
                color: Ui.muted
                text: review.ip ? Strings.ipPreview.arg(review.dataView.count)
                                : Strings.hostsHint.arg(review.dataView.skipped)
            }
            ListView {
                visible: !review.ip
                width: parent.width
                height: Math.min(contentHeight, 235, root.height - 185)
                clip: true
                model: review.dataView.lines
                boundsBehavior: Flickable.StopAtBounds
                activeFocusOnTab: true
                keyNavigationEnabled: true
                Basic.ScrollBar.vertical: Basic.ScrollBar {}
                delegate: Text {
                    required property string modelData
                    text: modelData
                    textFormat: Text.PlainText
                    color: Ui.text
                    width: ListView.view.width - 12
                    wrapMode: Text.WrapAnywhere
                    bottomPadding: 5
                }
            }
            Row {
                anchors.right: parent.right
                spacing: Ui.gap
                Action { text: Strings.cancel; focus: true; onClicked: review.close() }
                Action {
                    objectName: "applyFiles"
                    primary: true
                    text: Strings.apply
                    onClicked: {
                        root.model.confirm()
                        review.close()
                    }
                }
            }
        }
    }
}
