import QtQuick
import QtQuick.Controls.Basic as Basic
import ZapretGui

Column {
    id: root
    required property var model
    required property var connection
    required property var process
    readonly property bool owned: ["running", "stopped"].includes(model.state)
    readonly property string hint: {
        if (model.busy) return Strings.working
        if (model.message) return Strings.serviceText[model.message]
        if (model.state !== "missing" && model.state !== "stopped") return ""
        if (process.running || process.status === "External") return Strings.serviceText.busy
        if (connection.version !== "2.0.0") return Strings.serviceText.unsupported
        if (!connection.strategy) return Strings.serviceText.choose
        if (owned && model.strategy !== connection.strategy) return Strings.serviceText.outdated
        return ""
    }
    spacing: 15
    function request(operation) {
        review.operation = operation
        review.revision = model.revision
        review.open()
    }
    component Value: Text {
        width: Math.min(implicitWidth, root.width * 0.55)
        textFormat: Text.PlainText
        elide: Text.ElideMiddle
        color: Ui.secondaryText
        font.pixelSize: 15
    }
    component ServiceRow: SettingRow { verticalPadding: 1 }

    SettingsGroup {
        compact: true
        title: Strings.serviceTitle
        ServiceRow {
            title: Strings.serviceText[root.model.state]
            Action {
                objectName: "servicePower"
                visible: root.owned
                property string operation: root.model.state === "running" ? "stop" : "start"
                enabled: root.model.actions.includes(operation)
                text: Strings.serviceActions[operation]
                onClicked: root.request(operation)
            }
        }
        ServiceRow {
            visible: root.owned
            title: Strings.installed
            Value { text: root.model.strategy }
        }
        ServiceRow {
            visible: root.owned
            title: Strings.serviceMode
            Segmented {
                objectName: "serviceStartup"
                options: [Strings.serviceActions.manual, Strings.serviceActions.auto]
                current: root.model.automatic ? 1 : 0
                enabled: root.model.actions.includes(root.model.automatic ? "manual" : "auto")
                onChosen: index => root.request(index ? "auto" : "manual")
            }
        }
        ServiceRow {
            title: Strings.selected
            Value { text: root.connection.strategy || "—" }
        }
    }
    Row {
        spacing: Ui.gap
        visible: root.owned || root.model.state === "missing"
        Action {
            objectName: "serviceInstall"
            property string operation: root.owned ? "reinstall" : "install"
            text: Strings.serviceActions[operation]
            primary: true
            enabled: root.model.actions.includes(operation)
            onClicked: root.request(operation)
        }
        Action {
            objectName: "serviceRemove"
            text: Strings.serviceActions.remove
            visible: root.owned
            enabled: root.model.actions.includes("remove")
            onClicked: root.request("remove")
        }
    }
    Text {
        width: parent.width
        text: root.hint
        wrapMode: Text.WordWrap
        color: Ui.muted
        font.pixelSize: 14
    }
    Basic.Popup {
        id: review
        objectName: "serviceReview"
        property string operation: ""
        property int revision
        readonly property bool stale: revision !== root.model.revision || !root.model.actions.includes(operation)
        parent: Basic.Overlay.overlay
        anchors.centerIn: parent
        width: Math.min(520, root.width)
        padding: 22
        modal: true
        focus: true
        closePolicy: Basic.Popup.CloseOnEscape
        background: Rectangle { radius: Ui.radius; color: Ui.raised }
        Basic.Overlay.modal: Rectangle { color: "#70000000" }
        contentItem: Column {
            spacing: 16
            Text { text: Strings.serviceTitle; color: Ui.text; font.bold: true; font.pixelSize: 18 }
            Text {
                width: parent.width
                text: review.stale ? Strings.serviceText.conflict : Strings.serviceConfirm[review.operation] || ""
                color: Ui.text
                font.pixelSize: 15
                wrapMode: Text.WordWrap
            }
            Text {
                width: parent.width
                textFormat: Text.PlainText
                text: (["install", "reinstall"].includes(review.operation)
                      ? root.connection.strategy : root.model.strategy) + "\n" + root.connection.folder
                wrapMode: Text.WrapAnywhere
                maximumLineCount: 5
                elide: Text.ElideMiddle
                color: Ui.muted
                font.pixelSize: 14
            }
            Row {
                anchors.right: parent.right
                spacing: Ui.gap
                Action { text: Strings.cancel; focus: true; onClicked: review.close() }
                Action {
                    objectName: "serviceConfirm"
                    primary: true
                    text: Strings.serviceActions[review.operation] || ""
                    enabled: !review.stale
                    onClicked: {
                        review.close()
                        root.model.execute(review.operation, review.revision)
                    }
                }
            }
        }
    }
}
