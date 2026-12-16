import QtQuick
import ZapretGui

SettingsScroll {
    id: scroll
    required property var startup
    section: body
    Component.onCompleted: startup.refresh()
    Column {
        id: body
        width: scroll.width
        topPadding: 10
        bottomPadding: 18
        spacing: 22

        SettingsGroup {
            title: Strings.appearance
            SettingRow {
                title: Strings.theme
                Segmented {
                    objectName: "appearance"
                    options: Strings.themes
                    current: Ui.preferences.appearance
                    onChosen: index => Ui.preferences.appearance = index
                }
            }
            SettingRow {
                title: Strings.language
                Segmented {
                    objectName: "language"
                    options: ["Русский", "English"]
                    current: Ui.preferences.language
                    onChosen: index => Ui.preferences.language = index
                }
            }
        }

        SettingsGroup {
            title: Strings.trayTitle
            SettingRow {
                title: Strings.startup
                Segmented {
                    objectName: "autoGui"
                    options: Strings.switches
                    current: Number(scroll.startup.enabled)
                    onChosen: index => scroll.startup.setEnabled(index === 1)
                }
            }
            Text {
                width: parent.width
                visible: scroll.startup.enabled || scroll.startup.failed
                text: scroll.startup.failed ? Strings.startupError : Strings.startupHint
                color: Ui.muted
                wrapMode: Text.WordWrap
                font.pixelSize: 14
            }
            SettingRow {
                title: Strings.onOpen
                Segmented {
                    objectName: "startInTray"
                    options: Strings.openOptions
                    current: Number(Ui.preferences.startInTray)
                    onChosen: index => Ui.preferences.startInTray = index === 1
                }
            }
            SettingRow {
                title: Strings.onClose
                Segmented {
                    objectName: "closeToTray"
                    options: Strings.closeOptions
                    current: Number(Ui.preferences.closeToTray)
                    onChosen: index => Ui.preferences.closeToTray = index === 1
                }
            }
            SettingRow {
                title: Strings.notifications
                Segmented {
                    objectName: "notifications"
                    options: Strings.switches
                    current: Number(Ui.preferences.notifications)
                    onChosen: index => Ui.preferences.notifications = index === 1
                }
            }
        }

        SettingsGroup {
            title: Strings.about
            SettingRow {
                title: Strings.version
                Text {
                    text: "Zapret GUI  " + Qt.application.version
                    color: Ui.muted
                    font.pixelSize: 16
                }
            }
        }
    }
}
