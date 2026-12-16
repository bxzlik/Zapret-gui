cmake_minimum_required(VERSION 3.21)
project(ZapretGui VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 Svg)
qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(ZapretGUI WIN32 src/main.cpp src/WindowChrome.cpp src/WindowChrome.h)
target_link_libraries(ZapretGUI PRIVATE Qt6::Quick Qt6::QuickControls2 Qt6::Svg dwmapi shell32)
target_compile_definitions(ZapretGUI PRIVATE APP_VERSION="${PROJECT_VERSION}")
if(MSVC)
    target_compile_options(ZapretGUI PRIVATE /utf-8 /W3)
endif()

set(qml_files
    qml/Main.qml
    qml/Ui.qml
    qml/Strings.qml
    qml/kit/Glyph.qml
    qml/kit/Action.qml
    qml/kit/Segmented.qml
    qml/kit/SettingsGroup.qml
    qml/kit/SettingRow.qml
    qml/kit/Field.qml
    qml/kit/AnchorPopup.qml
    qml/kit/ChoiceMenu.qml
    qml/kit/SignalArt.qml
    qml/shell/TitleBar.qml
    qml/shell/Rail.qml
    qml/pages/Home.qml
    qml/pages/SettingsPage.qml
    qml/pages/Diagnostics.qml
    qml/pages/Disconnected.qml
)
set_source_files_properties(qml/Ui.qml qml/Strings.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
foreach(file IN LISTS qml_files)
    get_filename_component(name "${file}" NAME)
    set_source_files_properties("${file}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()
qt_add_qml_module(ZapretGUI URI ZapretGui QML_FILES ${qml_files})
file(GLOB icons CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" assets/icons/*.svg)
qt_add_resources(ZapretGUI artwork PREFIX "/" FILES
    ${icons} assets/mark.svg
    assets/fonts/Inter-Regular.ttf
    assets/fonts/Inter-Medium.ttf
    assets/fonts/Inter-Bold.ttf
)
