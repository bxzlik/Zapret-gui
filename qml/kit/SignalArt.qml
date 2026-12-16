import QtQuick
import ZapretGui

Item {
    id: art
    property string glyph: "power"
    readonly property color ink: Ui.text
    implicitHeight: 192
    implicitWidth: 700

    // A static dot field. Redraw only on resize or palette change.
    Canvas {
        id: field
        anchors.fill: parent
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        Connections {
            target: art
            function onInkChanged() { field.requestPaint() }
        }
        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            ctx.fillStyle = art.ink
            const columns = Math.floor(width / 5)
            for (let i = 0; i <= columns; ++i) {
                const u = i / columns
                const taper = Math.sin(Math.PI * u)
                for (let j = 0; j <= 22; ++j) {
                    const v = j / 22
                    const x = width * u
                    const wave = Math.sin(u * 13 + v * 3.8) * 0.47
                               + Math.cos(u * 23 - v * 2.6) * 0.19
                    const y = height * (0.50 + taper * (wave * 0.45 + (v - 0.5) * 0.32))
                    const d = Math.hypot(x - width / 2, y - height / 2)
                    if (d < 80) continue
                    const strength = taper * (0.35 + Math.sin(Math.PI * v) * 0.65)
                    ctx.globalAlpha = strength * (0.33 + 0.27 * Math.cos(6 * v + u * 7))
                    ctx.beginPath()
                    ctx.arc(x, y, 0.55 + 0.62 * strength, 0, Math.PI * 2)
                    ctx.fill()
                }
            }
        }
    }
    Repeater {
        model: 72
        Rectangle {
            required property int index
            width: 2
            height: index % 6 === 0 ? 8 : 4
            radius: 1
            color: Ui.text
            opacity: index % 6 === 0 ? 0.48 : 0.21
            x: art.width / 2 - 1
            y: art.height / 2 - 73
            transform: Rotation { origin.x: 1; origin.y: 73; angle: index * 5 }
        }
    }
    Glyph { anchors.centerIn: parent; symbol: art.glyph; size: 50 }
}
