import QtQuick
import QtQuick.Window
import ZapretGui

Item {
    id: bar
    required property Window host
    required property var chrome
    readonly property bool maximized: host.visibility === Window.Maximized
    implicitHeight: Ui.titleHeight
    Item {
        anchors { left: parent.left; right: buttons.left; top: parent.top; bottom: parent.bottom }
        TapHandler { onDoubleTapped: bar.chrome.toggleMaximize() }
        DragHandler {
            target: null
            onActiveChanged: if (active) bar.host.startSystemMove()
        }
    }
    Row {
        x: 19
        anchors.verticalCenter: parent.verticalCenter
        spacing: 9
        Glyph { symbol: "mark"; size: 23 }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: "Zapret GUI"
            color: Ui.text
            font.pixelSize: 14
            font.weight: Font.Medium
        }
    }
    Row {
        id: buttons
        anchors.right: parent.right
        anchors.rightMargin: 7
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Action {
            objectName: "updateBadge"
            height: 29
            anchors.verticalCenter: parent.verticalCenter
            visible: bar.host.updateAvailable
            enabled: bar.host.trayCanChange
            text: Strings.updateAction
            primary: true
            onClicked: bar.host.showUpdates(!bar.host.guiUpdates.latest)
        }
        Item {
            id: themeSlot
            width: 36
            height: 32
            Action {
                objectName: "themeMenu"
                anchors.fill: parent
                Accessible.name: Strings.theme
                glyph: Ui.themeIcons[Ui.preferences.appearance]
                glyphSize: 18
                selected: choices.visible
                onClicked: choices.toggle()
            }
            ChoiceMenu {
                id: choices
                objectName: "choices"
                anchor: themeSlot
                options: Strings.themes
                icons: Ui.themeIcons
                current: Ui.preferences.appearance
                onChosen: index => Ui.preferences.appearance = index
            }
        }
        Item { width: 8; height: 1 }
        Repeater {
            model: 3
            Action {
                id: control
                required property int index
                objectName: ["minimize", "maximize", "close"][index]
                width: 40
                height: 32
                Accessible.name: [Strings.minimize, bar.maximized ? Strings.restore : Strings.maximize, Strings.close][index]
                glyph: ["minimize", bar.maximized ? "restore" : "maximize", "dismiss"][index]
                glyphSize: 16
                onClicked: {
                    if (index === 0) bar.chrome.minimize()
                    else if (index === 1) bar.chrome.toggleMaximize()
                    else bar.host.close()
                }
            }
        }
    }
}
