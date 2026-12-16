pragma Singleton
import QtQuick

QtObject {
    readonly property bool ru: Ui.preferences.language === 0
    readonly property var pages: ru ? ["Главная", "Списки", "Управление", "Диагностика", "Настройки"]
                                    : ["Home", "Lists", "Controls", "Diagnostics", "Settings"]
    readonly property var themes: ru ? ["Авто", "Тёмная", "Светлая"] : ["Auto", "Dark", "Light"]
    readonly property string appearance: ru ? "Оформление" : "Appearance"
    readonly property string language: ru ? "Язык" : "Language"
    readonly property string theme: ru ? "Тема" : "Theme"
    readonly property string disconnected: ru ? "Не подключено" : "Disconnected"
    readonly property string choose: ru ? "Выбрать папку" : "Choose folder"
    readonly property string change: ru ? "Изменить" : "Change"
    readonly property string folder: ru ? "Папка Zapret" : "Zapret folder"
    readonly property string releases: ru ? "Релизы на GitHub" : "GitHub releases"
    readonly property string setup: ru ? "Подключите Zapret" : "Connect Zapret"
    readonly property string guidance: ru ? "Выберите папку с распакованной сборкой Flowseal." : "Choose the folder containing the extracted Flowseal release."
    readonly property string picked: ru ? "Папка выбрана" : "Folder selected"
    readonly property string pending: ru ? "Путь сохранён. Проверка и запуск пока недоступны." : "Path saved. Verification and launch are not available yet."
    readonly property string goHome: ru ? "На главную" : "Go to Home"
    readonly property string listsTitle: ru ? "Списки не загружены" : "No lists loaded"
    readonly property string listsHint: ru ? "Здесь появятся домены, IP-адреса и исключения из папки Zapret." : "Domains, IP addresses and exclusions from your Zapret folder will appear here."
    readonly property string controlsTitle: ru ? "Управление недоступно" : "Controls unavailable"
    readonly property string controlsHint: ru ? "Настройки фильтров и службы зависят от версии подключённой сборки." : "Filter and service settings depend on the connected release."
    readonly property string environment: ru ? "Окружение" : "Environment"
    readonly property string system: ru ? "Система" : "System"
    readonly property string copy: ru ? "Скопировать сведения" : "Copy details"
    readonly property string copied: ru ? "Скопировано" : "Copied"
    readonly property string about: ru ? "О приложении" : "About"
    readonly property string version: ru ? "Версия приложения" : "Application version"
    readonly property string minimize: ru ? "Свернуть" : "Minimize"
    readonly property string maximize: ru ? "Развернуть" : "Maximize"
    readonly property string restore: ru ? "Восстановить" : "Restore"
    readonly property string close: ru ? "Закрыть" : "Close"
}
