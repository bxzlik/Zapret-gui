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
    readonly property string start: ru ? "Включить Zapret" : "Turn on Zapret"
    readonly property string stop: ru ? "Выключить Zapret и удалить службу" : "Turn off Zapret and remove service"
    readonly property string restart: ru ? "Перезапустить" : "Restart"
    readonly property var states: ({
        Testing: ru ? "Идёт тестирование" : "Testing strategies",
        Confirming: ru ? "Ожидаем подтверждения" : "Waiting for confirmation",
        Detecting: ru ? "Проверяем состояние…" : "Checking status…",
        Off: ru ? "Выключен" : "Off",
        stopped: ru ? "Служба остановлена" : "Service stopped",
        otherRunning: ru ? "Работает другая служба Zapret" : "Another Zapret service is running",
        otherStopped: ru ? "Установлена другая служба Zapret" : "Another Zapret service is installed",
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
        otherRunning: ru ? "Не удалось связать службу с подключённой сборкой. Доступен только просмотр." : "The service could not be matched to the connected release. View only.",
        otherStopped: ru ? "Проверьте папку установленной службы и выбранную стратегию." : "Check the installed service folder and strategy.",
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
        unrecognizedService: ru ? "Проверьте папку службы, формат service.bat и выбранную стратегию." : "Check the service folder, service.bat format and selected strategy.",
        checking: ru ? "Проверяем папку…" : "Checking folder…",
        noRelease: ru ? "Нет опубликованной сборки Flowseal." : "No published Flowseal release.",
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
    readonly property string trayTitle: ru ? "Окно и трей" : "Window and tray"
    readonly property string startup: ru ? "Запуск GUI при входе в Windows" : "Start GUI at Windows sign-in"
    readonly property string movedStartup: ru ? "Прежний файл автозапуска не найден — %1" : "Previous startup launcher missing — %1"
    readonly property string repairStartup: ru ? "Использовать эту копию GUI при входе" : "Use this copy of the GUI at sign-in"
    readonly property string startupError: ru ? "Проверьте ZapretStartup.exe и запись автозапуска ZapretGUI." : "Check ZapretStartup.exe and the ZapretGUI startup entry."
    readonly property string startupHint: ru ? "При входе Windows может запросить права администратора." : "Windows may request administrator permission at sign-in."
    readonly property string onOpen: ru ? "При запуске GUI" : "When starting GUI"
    readonly property string onClose: ru ? "При закрытии окна" : "When closing the window"
    readonly property string notifications: ru ? "Уведомления" : "Notifications"
    readonly property var switches: ru ? ["Выкл.", "Вкл."] : ["Off", "On"]
    readonly property var openOptions: ru ? ["Окно", "В трее"] : ["Window", "In tray"]
    readonly property var closeOptions: ru ? ["Выйти", "В трей"] : ["Exit", "To tray"]
    readonly property string showGui: ru ? "Открыть Zapret GUI" : "Show Zapret GUI"
    readonly property string exitGui: ru ? "Выйти из Zapret GUI" : "Exit Zapret GUI"
    readonly property string strategy: ru ? "Стратегия" : "Strategy"
    readonly property string batchService: ru ? "Служба из service.bat" : "Service from service.bat"
    readonly property string serviceTitle: ru ? "Служба Zapret" : "Zapret service"
    readonly property string serviceMode: ru ? "Запуск Zapret при загрузке Windows" : "Start Zapret at Windows boot"
    readonly property string nextInstall: ru ? "Настройка применится при следующем включении Zapret." : "Applies the next time you turn on Zapret."
    readonly property string autoOn: ru ? "Автозапуск включён" : "Autostart on"
    readonly property string autoOff: ru ? "Автозапуск выключен" : "Autostart off"
    readonly property string installAuto: ru ? "При включении установится служба с автозапуском." : "Turning on installs a service that starts with Windows."
    readonly property string installManual: ru ? "При включении установится служба без автозапуска." : "Turning on installs a service without autostart."
    readonly property string removeStopped: ru ? "Удалить службу" : "Remove service"
    readonly property string folderWarning: ru ? "Папка Zapret не защищена" : "Zapret folder is not protected"
    readonly property string recoveryHint: ru ? "При ошибке GUI попробует вернуть прежнюю стратегию." : "If the switch fails, the GUI will try to restore the previous strategy."
    readonly property string folderRisk: ru
        ? "Файлы в этой папке могут изменить программы без прав администратора. Если их подменят, служба может запустить чужой код с системными правами. Безопаснее хранить сборку в Program Files."
        : "Apps without administrator rights may change these files. If replaced, the service could run untrusted code with system privileges. Storing Zapret in Program Files is safer."
    readonly property string bootRisk: ru
        ? "Служба будет запускаться при загрузке Windows без повторного запроса."
        : "The service will start at Windows boot without asking again."
    readonly property var serviceProceed: ({
        migrate: ru ? "Сменить сборку" : "Switch release",
        enable: ru ? "Включить Zapret" : "Turn on Zapret",
        restart: restart,
        change: ru ? "Сменить стратегию" : "Switch strategy",
        auto: ru ? "Включить автозапуск" : "Enable autostart"
    })
    function serviceFeedback(service) {
        const reason = serviceText[service.message] || updateText[service.message] || messages[service.message] || ""
        return service.recovery ? reason + " " + serviceText[service.recovery] : reason
    }
    readonly property var serviceText: ({
        driverChecking: ru ? "Сверяем WinDivert.dll с релизом на GitHub…" : "Checking WinDivert.dll against the GitHub release…",
        driverUnverified: ru ? "Не удалось проверить WinDivert.dll. Повторите проверку при доступе к GitHub." : "Could not verify WinDivert.dll. Check again when GitHub is available.",
        driverMismatch: ru ? "Хеш WinDivert.dll отличается от эталона. Запуск заблокирован. Проверьте сборку и нажмите «Проверить»." : "WinDivert.dll hash mismatch. Start blocked. Verify your release and click Check.",
        restored: ru ? "Прежняя стратегия снова работает." : "The previous strategy is running again.",
        restoreSkipped: ru ? "Откат пропущен. Проверьте состояние службы и файлы." : "Recovery skipped. Check the service and files.",
        restoreFailed: ru ? "Откат не завершён. Проверьте службу." : "Recovery incomplete. Check the service.",
        serviceDisabled: ru ? "Служба отключена в Windows. Проверьте тип запуска." : "Service disabled in Windows. Check its startup type.",
        serviceFile: ru ? "Windows не нашла файл службы. Проверьте папку сборки." : "Service file not found. Check the release folder.",
        serviceBinary: ru ? "Windows не распознала EXE службы. Проверьте сборку x64." : "Invalid service executable. Check your x64 release.",
        serviceDependency: ru ? "Не запустилась зависимая служба. Проверьте журнал Windows." : "A service dependency failed. Check Event Viewer.",
        serviceExited: ru ? "Служба завершилась при запуске. Проверьте стратегию." : "Service exited during startup. Check the strategy.",
        driverSession: ru ? "Хеш WinDivert.dll проверен, но сохранить его для работы без сети не удалось." : "WinDivert.dll verified, but its hash could not be saved for offline use.",
        checking: states.Detecting,
        missing: ru ? "Не установлена" : "Not installed",
        stopped: ru ? "Остановлена" : "Stopped",
        running: states.Running,
        pending: ru ? "Переходное состояние" : "Changing state",
        otherRunning: states.otherRunning,
        otherStopped: states.otherStopped,
        unsupported: ru ? "Не распознан формат service.bat или стратегий winws2." : "Unrecognized service.bat or winws2 strategy format.",
        driverKept: ru ? "Служба Zapret удалена. WinDivert занят или его безопасное отключение не подтверждено." : "Zapret service removed. WinDivert is in use or its safe removal could not be verified.",
        cleanup: ru ? "Запуск не удался. Проверьте состояние службы и удалите её вручную." : "Startup failed. Check the service status and remove it manually.",
        changed: ru ? "Сборка изменилась. Проверьте папку на главной." : "Release changed. Check the folder on Home.",
        unsafe: ru ? "Не удалось проверить папку. Выберите доступную локальную папку без ссылок и перенаправлений." : "Folder verification failed. Choose an accessible local folder without links or redirects.",
        format: ru ? "Не удалось прочитать параметры стратегии Flowseal." : "Could not read the Flowseal strategy settings.",
        denied: ru ? "Windows отказала в доступе к службе." : "Windows denied access to the service.",
        failed: ru ? "Ошибка службы Windows. Проверьте журнал событий." : "Windows service error. Check Event Viewer.",
        lists: ru ? "Не удалось подготовить пользовательские списки." : "Could not prepare user lists.",
        conflict: ru ? "Состояние изменилось. Проверьте службу и процессы." : "State changed. Check the service and processes.",
        deleting: ru ? "Windows завершает удаление службы." : "Windows is completing service removal.",
        timeout: ru ? "Служба не ответила вовремя. Проверяем состояние." : "Service timed out. Checking status.",
        done: ru ? "Готово" : "Done"
    })
    readonly property var gameOptions: [ru ? "Выкл." : "Off", "TCP + UDP", "TCP", "UDP"]
    readonly property var wsOptions: [ru ? "Выкл." : "Off", "ws-fake", "ws-disorder", "ws-disorder2"]
    readonly property var ipOptions: ru ? ["По списку", "Нет", "Любой"] : ["List", "None", "Any"]
    readonly property var checkOptions: ru ? ["Вручную", "При запуске BAT"] : ["Manual", "On BAT launch"]
    readonly property string portTitle: ru ? "Порты Game Filter" : "Game Filter ports"
    readonly property string portHint: ru ? "Порты от 1 до 65535 и диапазоны через запятую, например 1024-1934,1936-65535."
                                          : "Enter ports from 1 to 65535 and ranges separated by commas, e.g. 1024-1934,1936-65535."
    readonly property string noMatch: ru ? "Выбрать файл" : "Choose file"
    readonly property string noBins: ru ? "Нет файлов .bin" : "No .bin files"
    readonly property string onStart: ru ? "Проверка обновлений" : "Check for updates"
    readonly property string updates: ru ? "Обновления" : "Updates"
    readonly property string updateAction: ru ? "Обновить" : "Update"
    readonly property string manageUpdates: ru ? "Проверка и установка" : "Check and install"
    readonly property string rollback: ru ? "Вернуть %1" : "Restore %1"
    readonly property string install: ru ? "Установить %1" : "Install %1"
    readonly property string history: ru ? "История версий" : "Version history"
    readonly property string autoUpdates: ru ? "Автоматическая проверка" : "Automatic checks"
    readonly property var intervals: ru ? ["Выкл.", "При запуске", "Раз в сутки", "Раз в неделю"]
                                        : ["Off", "At startup", "Daily", "Weekly"]
    readonly property string updateGui: ru ? "GUI закроется и запустится снова. Служба продолжит работу."
                                          : "The GUI will close and restart. The service will keep running."
    readonly property string updateFlow: ru ? "Списки и фильтры будут перенесены. Работающая служба перезапустится."
                                           : "Lists and filters will be migrated. A running service will restart."
    readonly property var updateText: ({
        checking: ru ? "Проверяем GitHub…" : "Checking GitHub…",
        noRelease: ru ? "Пока нет опубликованных релизов." : "No published releases yet.",
        noBaseline: ru ? "Нет пакета текущей версии для отката. Установка отменена." : "No current package for recovery. Installation cancelled.",
        available: ru ? "Доступно обновление" : "Update available",
        current: ru ? "Установлена актуальная версия." : "Up to date.",
        downloading: ru ? "Загрузка обновления" : "Downloading update",
        baseline: ru ? "Загрузка текущей версии для отката" : "Downloading current version for recovery",
        preparing: ru ? "Проверяем пакеты и готовим файлы…" : "Verifying packages and preparing files…",
        switching: ru ? "Применяем изменения…" : "Applying changes…",
        installed: ru ? "Сборка подключена." : "Release connected.",
        dev: ru ? "Сборка для разработки. Установка из приложения недоступна." : "Development build. In-app installation unavailable.",
        digest: ru ? "У пакета нет SHA-256. Загрузка заблокирована." : "Package has no SHA-256. Download blocked.",
        hash: ru ? "Контрольная сумма пакета не совпала. Повторите загрузку." : "Package checksum mismatch. Download again.",
        release: ru ? "В релизе нет подходящего пакета." : "No matching package in this release.",
        package: ru ? "Проверьте состав пакета и тип установки." : "Check package contents and installation type.",
        merge: ru ? "Не удалось совместить списки. Проверьте локальные изменения." : "Cannot merge lists. Review local edits.",
        incompatible: ru ? "Не удалось перенести настройки или стратегию. Текущая сборка сохранена." : "Settings or strategy incompatible. Current release retained.",
        helper: ru ? "Не удалось запустить помощник обновления." : "Could not start the updater.",
        serviceChanged: ru ? "Команда службы отличается. Проверьте настройки и перезапустите службу." : "Service command differs. Review settings and restart the service.",
        cacheError: ru ? "Сборка подключена, но пакет для отката не сохранён." : "Connected, but could not save the rollback package.",
        network: ru ? "GitHub недоступен. Повторите проверку позже." : "GitHub unavailable. Try again later.",
        unsafe: ru ? "Не удалось подтвердить безопасность папки или архива." : "Cannot verify the folder or archive.",
        write: ru ? "Не удалось записать файлы. Проверьте права и место на диске." : "Could not write files. Check permissions and disk space."
    })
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
        unsupported: ru ? "Не распознан формат настроек Flowseal." : "Unrecognized Flowseal settings format.",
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
        backup: ru ? "Не удалось создать резервную копию." : "Could not create a backup."
    })
    readonly property string controlsHint: ru ? "Настройки фильтров и службы зависят от версии подключённой сборки." : "Filter and service settings depend on the connected release."
    readonly property var diagnosticTabs: ru ? ["Обзор", "Тесты", "Журнал"] : ["Overview", "Tests", "Log"]
    readonly property var modes: ru ? ["Стандартный", "DPI"] : ["Standard", "DPI"]
    readonly property var scopes: ru ? ["Выбранная", "Все"] : ["Selected", "All"]
    readonly property var diagnostics: ({
        system: ru ? "Компоненты" : "Components",
        process: ru ? "Процесс Zapret" : "Zapret process",
        files: ru ? "Файлы сборки" : "Release files",
        path: ru ? "Путь к сборке" : "Release path",
        proxy: ru ? "Системный прокси" : "System proxy",
        conflicts: ru ? "Возможные конфликты" : "Potential conflicts",
        none: ru ? "Не обнаружены" : "None detected",
        unknown: ru ? "Не удалось проверить" : "Could not check",
        enabled: ru ? "Включён" : "Enabled",
        disabled: ru ? "Выключен" : "Disabled",
        ok: ru ? "В порядке" : "OK",
        found: ru ? "Доступен" : "Available",
        missingFile: ru ? "Не найден" : "Missing",
        badFiles: ru ? "Проверьте папку на главной" : "Recheck the folder on Home",
        cloud: ru ? "Папка в OneDrive" : "Folder in OneDrive",
        pathHint: ru ? "Есть спецсимволы или кириллица" : "Special or non-ASCII characters",
        scanned: ru ? "Проверка компонентов завершена" : "Component check finished",
        standardTest: ru ? "Стандартный тест" : "Standard test",
        dpiTest: ru ? "Тест DPI" : "DPI test",
        type: ru ? "Режим" : "Mode",
        standardHint: ru ? "Проверим HTTP, TLS 1.2, TLS 1.3 и ping по 16 адресам Flowseal 2.0.0."
                         : "Check HTTP, TLS 1.2, TLS 1.3 and ping for 16 Flowseal 2.0.0 targets.",
        dpiHint: ru ? "Сначала загрузим адреса с hyperion-cs.github.io. Для теста нужен IPSet «Любой»."
                    : "First fetch targets from hyperion-cs.github.io. DPI requires IPSet set to Any.",
        unsupported: ru ? "Для тестов подключите совместимую сборку Flowseal и выберите стратегию на главной."
                        : "Connect a compatible Flowseal build and select a strategy on Home to run tests.",
        installed: ru ? "Тесты доступны только при отсутствии службы Zapret." : "Tests require that the Zapret service is not installed.",
        idle: ru ? "Для теста нужен остановленный Zapret. Проверьте состояние в обзоре."
                 : "Zapret must be off. Check its status in Overview.",
        prepare: ru ? "Подготовить тест" : "Prepare test",
        preparing: ru ? "Готовим тест…" : "Preparing test…",
        confirm: ru ? "Запустить тест" : "Run test",
        warning: ru ? "GUI запустит указанные BAT с правами администратора по очереди. Они могут менять TCP и файлы сборки. Отмена остановит запущенную тестом стратегию, но не отменит эти изменения."
                    : "The GUI will run the listed BAT files one at a time as administrator. They may change TCP settings and release files. Cancelling stops the test process but cannot undo those changes.",
        dpiWarning: ru ? "Каждая проверка отправит 64 КБ случайных данных по HTTPS без прокси."
                       : "Each check sends 64 KB of random data over HTTPS without a proxy.",
        standardWarning: ru ? "HTTPS-запросы пойдут напрямую, без прокси." : "HTTPS requests will bypass the proxy.",
        targets: ru ? "Адреса" : "Targets",
        running: ru ? "Идёт тестирование" : "Testing",
        stopping: ru ? "Останавливаем тест…" : "Stopping test…",
        measuring: ru ? "Проверяем доступность" : "Checking connectivity",
        cancelled: ru ? "Тест отменён" : "Test cancelled",
        partial: ru ? "Завершено с неполными результатами" : "Finished with partial results",
        done: ru ? "Готово" : "Complete",
        tools: ru ? "Проверьте доступность системных curl.exe и ping.exe." : "Check the system curl.exe and ping.exe tools.",
        suiteError: ru ? "Не удалось загрузить или проверить список адресов DPI." : "Could not load or validate the DPI target list.",
        noBfe: ru ? "Служба BFE не работает." : "BFE is not running.",
        needAny: ru ? "Для DPI выберите IPSet «Любой» в разделе «Управление»." : "Select IPSet Any in Controls for DPI tests.",
        results: ru ? "Результаты" : "Results",
        best: ru ? "Лучший результат" : "Best result",
        again: ru ? "Новый тест" : "New test",
        errors: ru ? "Ошибки" : "Errors",
        timeouts: ru ? "Тайм-ауты" : "Timeouts",
        skipped: ru ? "Нет поддержки" : "Unsupported",
        blocked: ru ? "Возможная блокировка" : "Possibly blocked",
        privacy: ru ? "В журнале только события текущего сеанса и номера стратегий. Пути, адреса и содержимое списков не записываются."
                    : "Only session events and strategy numbers are logged. Paths, addresses and list contents are excluded.",
        clear: ru ? "Очистить" : "Clear",
        empty: ru ? "Событий пока нет" : "No events yet"
    })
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
