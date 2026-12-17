cmake_minimum_required(VERSION 3.21)
project(ZapretGui VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 Svg Network Concurrent Widgets)
qt_standard_project_setup(REQUIRES 6.8)

include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(miniz
    URL https://github.com/richgel999/miniz/releases/download/3.1.2/miniz-3.1.2.zip
    URL_HASH SHA256=f0446d863f9c19926ad9483c523fdc42e42b8d4a6a431d27e09d49c79a140d9a
)
FetchContent_MakeAvailable(miniz)
add_library(miniz STATIC ${miniz_SOURCE_DIR}/miniz.c)
target_include_directories(miniz PUBLIC ${miniz_SOURCE_DIR})
target_compile_definitions(miniz PUBLIC MINIZ_NO_STDIO MINIZ_NO_ZLIB_COMPATIBLE_NAMES)
configure_file(${miniz_SOURCE_DIR}/LICENSE miniz-LICENSE.txt COPYONLY)

add_library(distribution STATIC
    src/core/DiagnosticsController.cpp
    src/zapret/StrategyTests.cpp
    src/core/ServiceController.cpp
    src/zapret/ServiceCommand.cpp
    src/platform/Startup.h
    src/platform/Instance.h
    src/core/FlowsealController.cpp
    src/zapret/Flowseal.cpp
    src/zapret/Hosts.cpp
    src/platform/ListFiles.cpp
    src/platform/ServiceFolder.cpp
    src/platform/DriverCleanup.cpp
    src/zapret/ListDocument.cpp
    src/core/ListEditor.cpp
    src/zapret/Inspection.cpp
    src/updates/UpdateChannel.cpp
    src/updates/Packages.cpp
    src/updates/GuiInstall.cpp
    src/updates/FlowMigration.cpp
    src/updates/Release.cpp
    src/updates/ReleaseDownload.cpp
    src/updates/DriverTrust.cpp
    src/platform/ProtectedDriverCache.cpp
    src/core/Connection.cpp
    src/core/ProcessController.cpp
)
target_include_directories(distribution PUBLIC src)
target_link_libraries(distribution PUBLIC Qt6::Core Qt6::Network PRIVATE Qt6::Concurrent miniz advapi32)

add_executable(ZapretStartup WIN32 src/platform/StartupLauncher.cpp)
target_link_libraries(ZapretStartup PRIVATE shell32)
qt_add_executable(ZapretGUI WIN32 src/main.cpp src/WindowChrome.cpp src/WindowChrome.h
    src/platform/WindowsDiagnostics.cpp
    src/platform/WindowsService.cpp
    src/platform/WindowsProcess.cpp)
qt_add_executable(ZapretUpdate WIN32 src/platform/UpdateRunner.cpp)
target_link_libraries(ZapretUpdate PRIVATE distribution user32)
add_dependencies(ZapretGUI ZapretStartup ZapretUpdate)
target_link_libraries(ZapretGUI PRIVATE distribution Qt6::Widgets Qt6::Quick Qt6::QuickControls2 Qt6::Svg dwmapi shell32 advapi32 ole32 uuid)
target_compile_definitions(ZapretGUI PRIVATE APP_VERSION="${PROJECT_VERSION}")
if(MSVC)
    target_link_options(ZapretGUI PRIVATE "/MANIFESTUAC:level='requireAdministrator' uiAccess='false'")
    target_compile_options(ZapretGUI PRIVATE /utf-8 /W3)
    target_compile_options(ZapretUpdate PRIVATE /utf-8 /W3)
    target_compile_options(distribution PRIVATE /utf-8 /W3)
endif()

set(qml_files
    qml/Main.qml
    qml/Ui.qml
    qml/Strings.qml
    qml/kit/Glyph.qml
    qml/kit/Action.qml
    qml/kit/Segmented.qml
    qml/kit/SettingsScroll.qml
    qml/kit/SettingsGroup.qml
    qml/kit/SettingRow.qml
    qml/kit/Field.qml
    qml/kit/AnchorPopup.qml
    qml/kit/ChoiceMenu.qml
    qml/kit/SignalArt.qml
    qml/shell/TitleBar.qml
    qml/shell/Tray.qml
    qml/shell/Updates.qml
    qml/shell/ServiceWarning.qml
    qml/shell/Rail.qml
    qml/pages/Home.qml
    qml/pages/Lists.qml
    qml/pages/Controls.qml
    qml/pages/SettingsPage.qml
    qml/pages/Diagnostics.qml
    qml/pages/Disconnected.qml
)
set_source_files_properties(qml/Ui.qml qml/Strings.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
foreach(file IN LISTS qml_files)
    get_filename_component(name "${file}" NAME)
    set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()
file(GLOB icons CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" assets/icons/*.svg)
set(artwork
    ${icons} assets/mark.svg assets/tray.svg
    assets/fonts/Inter-Regular.ttf
    assets/fonts/Inter-Medium.ttf
    assets/fonts/Inter-Bold.ttf
)
qt_add_qml_module(ZapretGUI URI ZapretGui QML_FILES ${qml_files})
qt_add_resources(ZapretGUI artwork PREFIX "/" FILES ${artwork})

option(ZAPRET_TESTS "Build isolated distribution and UI tests" OFF)
if(ZAPRET_TESTS)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)
    qt_add_executable(ZapretTests tests/DistributionTest.cpp)
    target_link_libraries(ZapretTests PRIVATE distribution miniz Qt6::Test Qt6::Widgets Qt6::Quick Qt6::QuickControls2 Qt6::Svg)
    if(MSVC)
        target_compile_options(ZapretTests PRIVATE /utf-8)
    endif()
    qt_add_qml_module(ZapretTests URI ZapretGui NO_CACHEGEN OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/tests/ZapretGui"
        QML_FILES ${qml_files})
    qt_add_resources(ZapretTests artwork PREFIX "/" FILES ${artwork})
    add_test(NAME distribution COMMAND ZapretTests)
    set_tests_properties(distribution PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QPA_FONTDIR=${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts")
endif()
