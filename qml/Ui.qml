pragma Singleton
import QtQuick
import QtCore

QtObject {
    readonly property Settings preferences: Settings {
        category: "Interface"
        property int appearance: 0
        property int language: Qt.locale().name.startsWith("ru") ? 0 : 1
        property bool startInTray: false
        property bool closeToTray: false
        property bool notifications: true
    }
    readonly property bool dark: preferences.appearance === 0
                                ? Qt.styleHints.colorScheme === Qt.Dark
                                : preferences.appearance === 1
    readonly property color background: dark ? "#0a0a0a" : "#f0f0f0"
    readonly property color panel: dark ? "#0d0d0d" : "#f5f5f5"
    readonly property color text: dark ? "#ffffff" : "#111111"
    function mix(a, b, amount) {
        return Qt.rgba(a.r + (b.r - a.r) * amount,
                       a.g + (b.g - a.g) * amount,
                       a.b + (b.b - a.b) * amount, 1)
    }
    function overlay(alpha) {
        return dark ? Qt.rgba(1, 1, 1, alpha) : Qt.rgba(0, 0, 0, alpha)
    }
    readonly property color secondaryText: mix(text, panel, 0.40)
    readonly property color accent: dark ? "#ffffff" : "#000000"
    readonly property color accentText: dark ? "#101010" : "#ffffff"
    readonly property color muted: dark ? "#a3a3a3" : "#626262"
    readonly property color subtle: dark ? "#888888" : "#747474"
    readonly property color control: dark ? "#1b1b1b" : "#e8e8e8"
    readonly property color hover: dark ? "#262626" : "#dedede"
    readonly property color raised: mix(panel, text, 0.0125)
    readonly property color settingsSurface: dark ? "#131313" : "#ebebeb"
    readonly property color optionFill: dark ? "#1b1b1b" : "#e3e3e3"
    readonly property color optionHover: dark ? "#282828" : "#d6d6d6"
    readonly property int radius: 16
    readonly property int gap: 9
    readonly property int padding: 28
    readonly property int titleHeight: 44
    readonly property int railWidth: 68
    readonly property var easeSheet: [0.22, 1, 0.36, 1, 1, 1]
    readonly property var pageIcons: ["home", "list", "tuning", "pulse", "settings"]
    readonly property var themeIcons: ["monitor", "moon", "sun"]
}
