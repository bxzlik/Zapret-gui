import QtQuick
import QtQuick.Controls.impl
import ZapretGui

IconImage {
    property string symbol
    property int size: 22
    source: symbol ? "qrc:/assets/" + (symbol === "mark" ? "mark" : "icons/" + symbol) + ".svg" : ""
    width: size
    height: size
    sourceSize: Qt.size(size, size)
    color: Ui.text
}
