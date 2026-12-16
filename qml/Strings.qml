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
    readonly property string start: ru ? "Запустить Zapret" : "Start Zapret"
    readonly property string stop: ru ? "Остановить Zapret" : "Stop Zapret"
    readonly property string restart: ru ? "Перезапустить" : "Restart"
    readonly property var states: ({
        Detecting: ru ? "Проверяем состояние…" : "Checking status…",
        Off: ru ? "Выключен" : "Off",
        Starting: ru ? "Запускаем…" : "Starting…",
        Running: ru ? "Работает" : "Running",
        Stopping: ru ? "Останавливаем…" : "Stopping…",
        Restarting: ru ? "Перезапускаем…" : "Restarting…",
        External: ru ? "Запущен отдельно" : "Running externally",
        Service: ru ? "Запущена служба Zapret" : "Zapret service active",
        Unavailable: ru ? "Состояние недоступно" : "Status unavailable",
        Denied: ru ? "Нет прав для запуска" : "Access denied",
        InvalidPath: ru ? "Неподдерживаемый путь" : "Unsupported path",
        LaunchFailed: ru ? "Не удалось запустить" : "Launch failed",
        EarlyExit: ru ? "Сбой при запуске" : "Failed during startup",
        Timeout: ru ? "Время запуска истекло" : "Startup timed out",
        UnexpectedExit: ru ? "Процесс завершился" : "Process exited unexpectedly",
        StopFailed: ru ? "Остановка не подтверждена" : "Stop not confirmed"
    })
    readonly property var runHints: ({
        External: ru ? "Остановите другой экземпляр, чтобы запустить выбранную стратегию." : "Stop the other instance to start this strategy.",
        Service: ru ? "Ручной запуск будет доступен после остановки службы." : "Manual start is available once the service stops.",
        Unavailable: ru ? "Не удалось проверить службу или процессы. Проверка повторится автоматически." : "Could not check the service or processes. Retrying automatically.",
        InvalidPath: ru ? "Выберите локальную папку и BAT без спецсимволов." : "Choose a local folder and a BAT name without special characters.",
        EarlyExit: ru ? "Проверьте сборку или выберите другую стратегию." : "Check the release or try a different strategy.",
        Timeout: ru ? "За 30 секунд процесс Zapret не появился." : "No Zapret process appeared within 30 seconds."
    })
    readonly property string folder: ru ? "Папка Zapret" : "Zapret folder"
    readonly property string releases: ru ? "Релизы на GitHub" : "GitHub releases"
    readonly property string setup: ru ? "Подключите Zapret" : "Connect Zapret"
    readonly property string guidance: ru ? "Выберите папку со сборкой Flowseal или скачайте её с GitHub." : "Choose an extracted Flowseal folder or download a release from GitHub."
    readonly property string download: ru ? "Скачать Zapret" : "Download Zapret"
    readonly property string refresh: ru ? "Проверить" : "Recheck"
    readonly property string cancel: ru ? "Отмена" : "Cancel"
    readonly property string unknown: ru ? "Версия неизвестна" : "Unknown version"
    readonly property string strategies: ru ? "Стратегии" : "Strategies"
    readonly property string selectBat: ru ? "Выберите стратегию" : "Choose a strategy"
    readonly property string pathHint: ru ? "Кириллица и спецсимволы в пути могут мешать запуску BAT." : "Non-ASCII and special characters in the path can prevent BAT files from running."
    readonly property var messages: ({
        checking: ru ? "Проверяем папку…" : "Checking folder…",
        query: ru ? "Ищем релиз Flowseal…" : "Looking up the Flowseal release…",
        download: ru ? "Скачиваем Zapret" : "Downloading Zapret",
        unpack: ru ? "Проверяем SHA-256 и распаковываем…" : "Checking SHA-256 and extracting…",
        cancelled: ru ? "Операция отменена." : "Operation cancelled.",
        changed: ru ? "Сборка изменилась. Выберите стратегию заново." : "The release has changed. Select a strategy again.",
        folder: ru ? "Папка недоступна. Проверьте путь или выберите другую папку." : "Folder unavailable. Check the path or choose another folder.",
        missing: ru ? "Отсутствуют или недоступны" : "Missing or inaccessible",
        read: ru ? "Не удалось прочитать файл" : "Could not read file",
        limit: ru ? "Слишком много файлов или превышен лимит размера." : "Too many files or size limit exceeded.",
        network: ru ? "Не удалось получить данные с GitHub. Повторите попытку или выберите папку." : "Could not reach GitHub. Try again or choose a folder.",
        release: ru ? "В релизе Flowseal не найден подходящий ZIP." : "No matching ZIP found in the Flowseal release.",
        digest: ru ? "Для ZIP нет SHA-256. Выберите распакованную папку." : "ZIP has no SHA-256 digest. Choose an extracted folder.",
        hash: ru ? "Контрольная сумма ZIP не совпала. Повторите загрузку." : "ZIP checksum mismatch. Download again.",
        archive: ru ? "ZIP повреждён или не поддерживается." : "Corrupt or unsupported ZIP.",
        unsafe: ru ? "В ZIP обнаружен небезопасный путь или ссылка." : "Unsafe path or link in ZIP.",
        write: ru ? "Не удалось распаковать ZIP. Проверьте место на диске и права записи." : "Cannot extract ZIP. Check disk space and write permissions.",
        settings: ru ? "Не удалось сохранить выбор для следующего запуска." : "Could not save your selection for next time."
    })
    readonly property string goHome: ru ? "На главную" : "Go to Home"
    readonly property string listsTitle: ru ? "Списки не загружены" : "No lists loaded"
    readonly property var listGroups: ru ? ["Пользовательские", "Основные"] : ["User", "Main"]
    readonly property var listTypes: ru ? ["Домены", "Исключения", "Исключения IP", "Домены", "Исключения", "IP и подсети"]
                                        : ["Domains", "Exclusions", "IP exclusions", "Domains", "Exclusions", "IP addresses"]
    readonly property var listActions: ru ? ["Импорт из TXT", "Экспорт в TXT", "Восстановить копию", "Перечитать файл"]
                                          : ["Import from TXT", "Export to TXT", "Restore backup", "Reload file"]
    readonly property string more: ru ? "Ещё" : "More"
    readonly property string search: ru ? "Поиск по списку" : "Search list"
    readonly property string add: ru ? "Добавить" : "Add"
    readonly property string save: ru ? "Сохранить" : "Save"
    readonly property string remove: ru ? "Удалить строку" : "Remove line"
    readonly property string newDomain: ru ? "Домены, по одному в строке" : "Domains, one per line"
    readonly property string newIp: ru ? "IP или подсеть, по одному в строке" : "IP or subnet, one per line"
    readonly property string noResults: ru ? "Ничего не найдено" : "No matches"
    readonly property string noEntries: ru ? "Список пуст" : "Empty list"
    readonly property string draft: ru ? "Не сохранено" : "Unsaved"
    readonly property string discard: ru ? "Сбросить" : "Discard"
    readonly property string discardPrompt: ru ? "Сбросить несохранённые изменения и введённый текст?"
                                               : "Discard unsaved changes and input?"
    readonly property string readAgain: ru ? "Перечитать" : "Reload"
    readonly property string working: ru ? "Обработка…" : "Working…"
    readonly property string line: ru ? "Строка " : "Line "
    readonly property string problems: ru ? "Замечаний" : "Issues"
    readonly property var listMessages: ({
        domain: ru ? "Нужен домен без протокола и пути." : "Enter a domain without protocol or path.",
        ip: ru ? "Проверьте IP-адрес или подсеть." : "Check the IP address or subnet.",
        duplicate: ru ? "Такая запись уже есть." : "Duplicate entry.",
        empty: ru ? "Добавьте хотя бы одну запись." : "Add at least one entry.",
        limit: ru ? "Лимит — 8 МБ, 250 000 строк, 8 КБ на строку." : "Limit of 8 MB, 250,000 lines and 8 KB per line.",
        encoding: ru ? "Нужен текст UTF-8 с переносами LF или CRLF." : "Use UTF-8 text with LF or CRLF line breaks.",
        read: ru ? "Не удалось прочитать файл. Проверьте доступ." : "Cannot read file. Check access.",
        write: ru ? "Не удалось сохранить файл. Проверьте место и права." : "Save failed. Check disk space and permissions.",
        unsafe: ru ? "Выберите локальный файл без ссылок." : "Choose a local file without links.",
        backup: ru ? "Не удалось создать копию. Список не изменён." : "Backup failed. List unchanged.",
        noBackup: ru ? "Резервная копия ещё не создана." : "No backup yet.",
        conflict: ru ? "Файл изменён извне. Экспортируйте правки или перечитайте файл." : "File changed on disk. Export your edits or reload.",
        saved: ru ? "Сохранено" : "Saved",
        restored: ru ? "Копия открыта. Для применения нажмите «Сохранить»." : "Backup loaded. Save to apply.",
        imported: ru ? "Строки добавлены. Сохраните изменения." : "Lines added. Save to apply.",
        exported: ru ? "Список экспортирован." : "List exported.",
        exportFailed: ru ? "Экспорт не удался. Укажите новое имя TXT и проверьте доступ." : "Export failed. Choose a new TXT name and check access.",
        missing: ru ? "Файл будет создан при сохранении." : "File will be created on save.",
        main: ru ? "Обновление сборки может заменить этот список." : "An update may replace this list.",
        restart: ru ? "Перезапустите Zapret, чтобы применить изменения." : "Restart Zapret to apply changes.",
        external: ru ? "Для применения перезапустите Zapret вручную." : "Restart Zapret manually to apply changes."
    })
    readonly property string listsHint: ru ? "Здесь появятся домены, IP-адреса и исключения из папки Zapret." : "Domains, IP addresses and exclusions from your Zapret folder will appear here."
    readonly property string controlsTitle: ru ? "Управление недоступно" : "Controls unavailable"
    readonly property var controlTabs: ru ? ["Фильтры", "Обновления"] : ["Filters", "Updates"]
    readonly property var gameOptions: [ru ? "Выкл." : "Off", "TCP + UDP", "TCP", "UDP"]
    readonly property var wsOptions: [ru ? "Выкл." : "Off", "ws-fake", "ws-disorder", "ws-disorder2"]
    readonly property var ipOptions: ru ? ["По списку", "Нет", "Любой"] : ["List", "None", "Any"]
    readonly property var checkOptions: ru ? ["Вручную", "При запуске"] : ["Manual", "On start"]
    readonly property string portTitle: ru ? "Порты Game Filter" : "Game Filter ports"
    readonly property string portHint: ru ? "Порты от 1 до 65535 и диапазоны через запятую, например 1024-1934,1936-65535."
                                          : "Enter ports from 1 to 65535 and ranges separated by commas, e.g. 1024-1934,1936-65535."
    readonly property string noMatch: ru ? "Выбрать файл" : "Choose file"
    readonly property string noBins: ru ? "Нет файлов .bin" : "No .bin files"
    readonly property string onStart: ru ? "Проверка обновлений" : "Check for updates"
    readonly property string checkNow: ru ? "Проверить сейчас" : "Check now"
    readonly property string updateIP: ru ? "Обновить IPSet" : "Update IPSet"
    readonly property string ipPreview: ru ? "Адресов и подсетей — %1. Заменить ipset-all.txt и включить режим «По списку»? Предыдущий файл сохранится в .zapretgui.bak."
                                          : "%1 addresses and networks. Replace ipset-all.txt and switch to List mode? The previous file will be saved as .zapretgui.bak."
    readonly property string systemHosts: ru ? "Системный файл hosts" : "System hosts file"
    readonly property string preview: ru ? "Предпросмотр" : "Preview"
    readonly property string apply: ru ? "Применить" : "Apply"
    readonly property string hostsHint: ru ? "Изменения затронут всю систему. Проверьте адреса перед сохранением. Строк с уже заданными доменами пропущено — %1."
                                          : "These changes affect the entire system. Review the addresses before saving. Skipped entries for existing domains — %1."
    readonly property string restoreHosts: ru ? "Восстановить блок hosts" : "Restore hosts block"
    readonly property var controlMessages: ({
        unsupported: ru ? "Настройки доступны только для Flowseal 2.0.0." : "Settings are available for Flowseal 2.0.0 only.",
        format: ru ? "Неизвестный формат настроек Game Filter или YouTube WS." : "Unrecognized Game Filter or YouTube WS settings.",
        ports: ru ? "Проверьте диапазоны портов." : "Check the port ranges.",
        missingIPSet: ru ? "Нет сохранённого IPSet. Загрузите список в «Обновлениях»." : "No IPSet backup. Download the list in Updates.",
        mixed: ru ? "В IPSet есть и маркер отключения, и другие строки. Проверьте список." : "IPSet has a disabled marker and other entries. Review the list.",
        conflict: ru ? "Файл изменился. Перечитайте настройки и повторите действие." : "File changed on disk. Reload settings and try again.",
        invalidDownload: ru ? "Данные не прошли проверку. Файлы не изменены." : "Invalid data. Files unchanged.",
        unchanged: ru ? "Изменений нет." : "Already up to date.",
        alreadySet: ru ? "Домены уже заданы в hosts. Изменений нет." : "Domains already in hosts. No changes.",
        hostsChanged: ru ? "Проверьте кодировку hosts и целостность блока Zapret GUI." : "Check the hosts encoding and the Zapret GUI block.",
        externalChange: ru ? "Настройки изменились извне и перечитаны." : "Settings changed on disk and were reloaded.",
        network: ru ? "Не удалось получить данные с GitHub. Повторите попытку." : "Could not reach GitHub. Try again.",
        current: ru ? "Установлена актуальная версия Flowseal." : "Flowseal is up to date.",
        newVersion: ru ? "Доступен Flowseal %1." : "Flowseal %1 is available.",
        backup: ru ? "Не удалось создать резервную копию." : "Could not create a backup.",
        service: ru ? "Для применения может потребоваться переустановка службы." : "You may need to reinstall the service to apply changes."
    })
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
