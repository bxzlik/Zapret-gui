import QtQuick
import QtQuick.Dialogs
import QtQuick.Controls.Basic as Basic
import ZapretGui

Item {
    id: root
    required property var model
    required property string folder
    required property var service
    required property bool restartPending
    readonly property bool pendingInput: input.text.trim().length > 0
    readonly property bool needsGuard: model.dirty || pendingInput || model.busy || confirm.visible
    readonly property int group: model.indexOfFile < 3 ? 0 : 3
    readonly property bool editable: model.ready && !model.busy
    readonly property bool needsReload: model.conflict || (!model.ready && !model.busy)
    property real scrollBeforeRemoval
    property int removedIndex

    function removeLine(index) {
        if (!editable || index < 0) return
        scrollBeforeRemoval = entries.contentY - entries.originY
        removedIndex = index
        model.removeRowAt(index)
    }

    function confirmLeave(callback) {
        if (model.busy || confirm.visible) return
        if (!model.dirty && !pendingInput) {
            callback()
            return
        }
        confirm.callback = callback
        confirm.open()
    }
    function chooseFile(index) {
        confirmLeave(() => {
            filter.clear()
            input.clear()
            model.open(folder, index)
        })
    }
    function feedback() {
        const messages = Strings.listMessages
        if (model.busy) return Strings.working
        if (model.conflict && model.message !== "exported" && model.message !== "exportFailed")
            return messages.conflict
        if (model.message && model.message !== "saved" && model.message !== "conflict")
            return (model.errorLine ? Strings.line + model.errorLine + " · " : "") + messages[model.message]
        if (model.dirty && !model.canSave) return messages.empty
        if (model.dirty) return Strings.draft
        if (service.message && Strings.serviceText[service.message]) return Strings.serviceText[service.message]
        if (restartPending && !pendingInput) return messages.restart
        if (model.message === "saved")
            return ["Service", "External", "otherRunning"].includes(service.status) ? messages.external : messages.saved
        if (model.missing) return messages.missing
        return group ? messages.main : ""
    }
    Component.onCompleted: model.open(folder, model.indexOfFile)
    Component.onDestruction: model.close()
    Connections {
        target: root.model
        function onAdded() {
            if (root.model.message !== "imported") input.clear()
            filter.clear()
            entries.positionViewAtEnd()
            input.forceActiveFocus()
        }
        function onRemoved() {
            entries.forceLayout()
            entries.currentIndex = Math.min(root.removedIndex, entries.count - 1)
            const last = Math.max(0, entries.contentHeight - entries.height)
            entries.contentY = entries.originY + Math.min(last, root.scrollBeforeRemoval)
        }
    }

    Item {
        id: selector
        width: 184
        height: 42
        enabled: !root.model.busy
        Action {
            objectName: "listType"
            anchors.fill: parent
            text: Strings.listTypes[root.model.indexOfFile]
            glyph: "list"
            onClicked: types.toggle()
        }
        ChoiceMenu {
            id: types
            anchor: selector
            width: 212
            options: Strings.listTypes.slice(root.group, root.group + 3)
            current: root.model.indexOfFile % 3
            onChosen: index => {
                if (index !== current) root.chooseFile(root.group + index)
            }
        }
    }
    Field {
        id: filter
        objectName: "listSearch"
        anchors { left: selector.right; right: more.left; margins: Ui.gap }
        placeholderText: Strings.search
        Accessible.name: placeholderText
        enabled: root.model.ready
        onTextChanged: root.model.search(text)
        Keys.onEscapePressed: clear()
    }
    Item {
        id: more
        anchors.right: parent.right
        height: 42
        width: moreButton.implicitWidth
        enabled: root.editable
        Action {
            id: moreButton
            text: Strings.more
            onClicked: actions.toggle()
        }
        ChoiceMenu {
            id: actions
            anchor: more
            x: more.width - width
            transformOrigin: Basic.Popup.TopRight
            width: 225
            options: Strings.listActions
            current: -1
            onChosen: index => {
                if (index === 0) importer.open()
                if (index === 1) exporter.open()
                if (index === 2) root.confirmLeave(() => root.model.restore())
                if (index === 3) root.chooseFile(root.model.indexOfFile)
            }
        }
    }
    Rectangle {
        id: surface
        anchors { top: selector.bottom; bottom: composer.top; left: parent.left; right: parent.right
                  topMargin: 14; bottomMargin: 14 }
        color: Ui.settingsSurface
        radius: Ui.radius
        Text {
            id: file
            anchors { left: parent.left; leftMargin: 16; top: parent.top; topMargin: 12 }
            text: root.model.fileName + (root.model.dirty ? "  •" : "")
            font.weight: Font.Medium
            font.pixelSize: 13
            color: Ui.secondaryText
        }
        Text {
            anchors { right: parent.right; rightMargin: 16; baseline: file.baseline }
            visible: root.model.ready
            text: (root.model.issues ? Strings.problems + "  " + root.model.issues + "    ·    " : "")
                  + (filter.text ? entries.count + " / " : "") + root.model.total
            color: Ui.muted
            font.pixelSize: 13
        }
        Text {
            anchors.centerIn: parent
            visible: !entries.count && root.model.ready && !root.model.busy
            text: filter.text ? Strings.noResults : Strings.noEntries
            color: Ui.muted
        }
        ListView {
            id: entries
            objectName: "listRows"
            anchors { top: file.bottom; bottom: parent.bottom; left: parent.left; right: parent.right; margins: 6 }
            clip: true
            visible: root.model.ready
            model: root.model
            boundsBehavior: Flickable.StopAtBounds
            Basic.ScrollBar.vertical: Basic.ScrollBar { policy: Basic.ScrollBar.AsNeeded }
            keyNavigationEnabled: true
            activeFocusOnTab: true
            highlightMoveDuration: 0
            Keys.onDeletePressed: root.removeLine(currentIndex)
            delegate: Rectangle {
                id: row
                required property string entry
                required property string issue
                required property bool comment
                required property int index
                width: entries.width - 8
                height: 36
                radius: 10
                color: hover.hovered || (entries.activeFocus && ListView.isCurrentItem) ? Ui.overlay(0.05) : "transparent"
                HoverHandler { id: hover }
                TapHandler {
                    onTapped: {
                        entries.currentIndex = row.index
                        entries.forceActiveFocus()
                    }
                }
                Text {
                    anchors { left: parent.left; leftMargin: 10; right: problem.left; rightMargin: Ui.gap; verticalCenter: parent.verticalCenter }
                    text: row.entry
                    textFormat: Text.PlainText
                    color: row.comment ? Ui.muted : Ui.text
                    elide: Text.ElideMiddle
                }
                Text {
                    id: problem
                    anchors { right: remove.left; verticalCenter: parent.verticalCenter }
                    text: row.issue ? Strings.listMessages[row.issue] : ""
                    color: Ui.muted
                    font.pixelSize: 12
                }
                Action {
                    id: remove
                    anchors.right: parent.right
                    height: parent.height
                    glyph: "dismiss"
                    glyphSize: 16
                    focusPolicy: Qt.NoFocus
                    enabled: root.editable
                    Accessible.name: Strings.remove + " " + (row.index + 1)
                    onClicked: root.removeLine(row.index)
                }
            }
        }
    }
    Item {
        id: composer
        anchors { left: parent.left; right: parent.right; bottom: status.top }
        height: input.lineCount > 1 ? 72 : 42
        enabled: root.editable
        Rectangle {
            anchors { left: parent.left; right: addButton.left; rightMargin: Ui.gap; top: parent.top; bottom: parent.bottom }
            color: input.activeFocus ? Ui.hover : Ui.control
            radius: 12
            Basic.ScrollView {
                anchors.fill: parent
                contentWidth: availableWidth
                clip: true
                Basic.TextArea {
                    id: input
                    objectName: "listInput"
                    textFormat: TextEdit.PlainText
                    placeholderText: root.model.indexOfFile % 3 === 2 ? Strings.newIp : Strings.newDomain
                    Accessible.name: placeholderText
                    placeholderTextColor: Ui.muted
                    color: Ui.text
                    background: null
                    wrapMode: TextEdit.WrapAnywhere
                    padding: 12
                    font.pixelSize: 14
                    selectByMouse: true
                    activeFocusOnTab: true
                    selectionColor: Ui.accent
                    selectedTextColor: Ui.accentText
                    Keys.onPressed: event => {
                        if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                                && !(event.modifiers & Qt.ShiftModifier)) {
                            if (addButton.enabled) addButton.click()
                            event.accepted = true
                        }
                    }
                    KeyNavigation.tab: addButton
                }
            }
        }
        Action {
            id: addButton
            anchors { right: saveButton.left; rightMargin: Ui.gap; verticalCenter: parent.verticalCenter }
            text: Strings.add
            enabled: root.pendingInput
            onClicked: root.model.add(input.text)
        }
        Action {
            id: saveButton
            objectName: "saveList"
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            text: Strings.save
            primary: true
            enabled: root.model.canSave && !root.pendingInput
            onClicked: root.model.save()
        }
    }
    Item {
        id: status
        anchors { bottom: parent.bottom; left: parent.left; right: parent.right; bottomMargin: Ui.gap }
        height: 56
        Text {
            objectName: "listFeedback"
            anchors { left: parent.left; right: apply.left; rightMargin: Ui.gap; verticalCenter: parent.verticalCenter }
            text: root.feedback()
            color: Ui.muted
            font.pixelSize: 13
            wrapMode: Text.WordWrap
        }
        Action {
            id: apply
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            visible: root.needsReload || (root.service.canRestart && root.restartPending && !root.model.dirty && !root.pendingInput)
            width: visible ? implicitWidth : 0
            enabled: !root.model.busy
            text: root.needsReload ? Strings.readAgain : Strings.restart
            onClicked: {
                if (root.needsReload) root.chooseFile(root.model.indexOfFile)
                else root.service.restart()
            }
        }
    }
    Shortcut { sequence: StandardKey.Find; onActivated: filter.forceActiveFocus() }
    Shortcut { sequence: StandardKey.Save; enabled: saveButton.enabled; onActivated: saveButton.click() }

    FileDialog {
        id: importer
        title: Strings.listActions[0]
        nameFilters: ["TXT (*.txt)"]
        onAccepted: root.model.importFile(selectedFile)
    }
    FileDialog {
        id: exporter
        title: Strings.listActions[1]
        nameFilters: ["TXT (*.txt)"]
        fileMode: FileDialog.SaveFile
        defaultSuffix: "txt"
        onAccepted: root.model.exportFile(selectedFile)
    }
    Basic.Popup {
        id: confirm
        objectName: "discardChanges"
        property var callback
        parent: Basic.Overlay.overlay
        anchors.centerIn: parent
        width: 398
        padding: 22
        modal: true
        focus: true
        closePolicy: Basic.Popup.CloseOnEscape
        background: Rectangle { radius: Ui.radius; color: Ui.raised }
        Basic.Overlay.modal: Rectangle { color: "#70000000" }
        contentItem: Column {
            spacing: 20
            Text {
                width: parent.width
                text: Strings.discardPrompt
                wrapMode: Text.WordWrap
                color: Ui.text
                font.pixelSize: 16
                font.weight: Font.Medium
            }
            Row {
                anchors.right: parent.right
                spacing: Ui.gap
                Action {
                    text: Strings.cancel
                    focus: true
                    onClicked: confirm.close()
                }
                Action {
                    objectName: "discardList"
                    text: Strings.discard
                    primary: true
                    onClicked: {
                        confirm.close()
                        confirm.callback()
                    }
                }
            }
        }
    }
}
