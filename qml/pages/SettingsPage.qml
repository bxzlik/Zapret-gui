import QtQuick
import ZapretGui

Column {
    topPadding: 10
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
