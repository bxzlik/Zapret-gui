import QtQuick
import ZapretGui

SettingsScroll {
    id: root
    required property var platform
    required property var model
    required property var connection
    required property var service
    required property var process
    required property int tab
    readonly property var t: Strings.diagnostics
    readonly property var snapshot: model.system
    readonly property var environment: [
        [Strings.system, platform.systemName], ["Qt", platform.qtVersion],
        ["Zapret GUI", Qt.application.version],
        ["Flowseal", connection.strategies.length ? connection.version || Strings.unknown : Strings.disconnected]
    ]
    readonly property var components: {
        const rows = [[t.process, Strings.states[process.status]], [Strings.serviceTitle, Strings.serviceText[service.state]]]
        const s = snapshot
        if (s.files) rows.push([t.files, label(s.files) + (s.missing ? " · " + s.missing : "")])
        if (s.path) rows.push([t.path, label(s.path)])
        if (s.bfe) {
            rows.push(["BFE", Strings.serviceText[s.bfe] || t.unknown],
                      ["WinDivert", Strings.serviceText[s.driver] || t.unknown],
                      [t.proxy, label(s.proxy)], ["curl.exe", label(s.curl)], ["ping.exe", label(s.ping)])
        }
        return rows
    }
    readonly property string conflicts: !snapshot.servicesKnown ? t.unknown
            : snapshot.conflicts.length ? snapshot.conflicts.join(" · ") : t.none
    readonly property string stage: model.stage
    readonly property bool testing: stage === "running" || stage === "stopping"
    readonly property var scores: model.scores
    readonly property var last: scores.length ? scores[scores.length - 1] : null
    readonly property string reason: !connection.strategyCompatible ? t.unsupported
            : connection.launchBlocked ? Strings.serviceText[connection.driverStatus]
            : service.state !== "missing" ? (service.state === "checking" ? Strings.states.Detecting
            : ["denied", "failed"].includes(service.state) ? Strings.serviceText[service.state] : t.installed)
            : !process.readyToStart ? t.idle : ""
    readonly property int best: {
        if (stage || scores.length < 2) return -1
        let winner = -1
        for (let i = 0; i < scores.length; ++i) {
            const s = scores[i]
            if (s.status !== "done" || !s.ok) continue
            if (winner < 0 || s.ok > scores[winner].ok
                    || (s.ok === scores[winner].ok && s.ping > scores[winner].ping))
                winner = i
        }
        return winner
    }
    property bool configuring: false
    property bool all: false
    property bool dpi: false
    function label(code) {
        return t[code] || Strings.states[code] || Strings.serviceText[code] || t.unknown
    }
    function eventText(event) {
        return event.time + "    " + (event.number ? "#" + event.number + "  ·  " : "") + label(event.code)
    }
    function details() {
        return components.concat([[t.conflicts, conflicts]], environment).map(row => row.join(" — ")).join("\n")
    }
    onTabChanged: contentY = 0
    onStageChanged: {
        if (stage) configuring = false
        if (tab === 1) contentY = 0
    }
    Component.onCompleted: model.refresh()
    Connections {
        target: root.connection
        function onChanged() {
            if (!root.connection.stage) root.model.refresh()
        }
    }
    section: sections

    component Note: Text {
        width: parent.width
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
        color: Ui.muted
        font.pixelSize: 14
        lineHeight: 1.15
    }
    component Detail: Row {
        required property var entry
        width: parent.width
        spacing: 12
        Note { width: Math.floor(parent.width * 0.41); text: parent.entry[0]; color: Ui.text; font.pixelSize: 15 }
        Note { width: parent.width - x; text: parent.entry[1]; horizontalAlignment: Text.AlignRight }
    }
    component CopyButton: Action {
        required property string value
        text: feedback.running ? Strings.copied : Strings.copy
        glyph: feedback.running ? "check" : "copy"
        onClicked: {
            root.platform.copyText(value)
            feedback.restart()
        }
        Timer { id: feedback; interval: 1700 }
    }

    Column {
        id: sections
        width: root.width - 8
        spacing: 18
        bottomPadding: 18
        Column {
            width: parent.width
            visible: root.tab === 0
            spacing: 18
            Row {
                spacing: 10
                Action {
                    primary: true
                    text: root.model.scanning ? Strings.states.Detecting : Strings.refresh
                    enabled: !root.model.scanning && !root.stage
                    onClicked: root.model.refresh()
                }
                CopyButton { objectName: "copyDetails"; value: root.details(); enabled: !root.model.scanning }
            }
            SettingsGroup {
                title: root.t.system
                compact: true
                Repeater {
                    model: root.components
                    Detail { required property var modelData; entry: modelData }
                }
            }
            SettingsGroup {
                title: root.t.conflicts
                compact: true
                Note { text: root.model.scanning ? Strings.states.Detecting : root.conflicts; color: Ui.text }
            }
            SettingsGroup {
                title: Strings.environment
                compact: true
                Repeater {
                    model: root.environment
                    Detail { required property var modelData; entry: modelData }
                }
            }
        }

        Column {
            width: parent.width
            visible: root.tab === 1
            spacing: 16
            SettingsGroup {
                visible: !root.stage && (!root.scores.length || root.configuring)
                title: "Flowseal  ·  " + (connection.version || Strings.unknown)
                compact: true
                SettingRow {
                    title: root.t.type
                    Segmented {
                        current: root.dpi ? 1 : 0
                        options: Strings.modes
                        onChosen: index => root.dpi = index === 1
                    }
                }
                SettingRow {
                    title: Strings.strategies
                    Segmented {
                        current: root.all ? 1 : 0
                        options: Strings.scopes
                        onChosen: index => root.all = index === 1
                    }
                }
                Note { text: root.reason || (root.dpi ? root.t.dpiHint : root.t.standardHint) }
            }
            Note {
                visible: !!text
                color: Ui.text
                text: root.stage === "confirm" ? root.t.warning + " " + (root.model.dpi ? root.t.dpiWarning : root.t.standardWarning)
                    : root.stage ? root.label(root.stage) : root.model.message ? root.label(root.model.message) : ""
            }
            Note {
                visible: root.testing && root.last !== null
                text: visible ? root.scores.length + " / " + root.model.strategies.length + "    " + root.last.name
                              + "    ·    " + root.last.completed + " / " + root.model.total : ""
            }
            Rectangle {
                visible: root.testing
                width: parent.width
                height: 5
                color: Ui.control
                radius: 3
                Rectangle {
                    width: root.last && root.model.total ? parent.width * (root.scores.length - 1
                           + root.last.completed / root.model.total) / root.model.strategies.length : 0
                    height: parent.height
                    radius: parent.radius
                    color: Ui.accent
                }
            }
            Row {
                spacing: 10
                Action {
                    objectName: "prepareTest"
                    visible: !root.stage
                    primary: true
                    readonly property bool review: root.scores.length > 0 && !root.configuring
                    enabled: review || !root.reason
                    text: review ? root.t.again : root.t.prepare
                    onClicked: {
                        if (review) root.configuring = true
                        else root.model.prepare(root.all, root.dpi)
                    }
                }
                Action {
                    objectName: "cancelTest"
                    visible: !!root.stage
                    enabled: root.stage !== "stopping"
                    text: Strings.cancel
                    onClicked: root.model.cancel()
                }
                Action {
                    objectName: "confirmTest"
                    visible: root.stage === "confirm"
                    primary: true
                    text: root.t.confirm
                    onClicked: root.model.confirm()
                }
            }
            SettingsGroup {
                visible: root.stage === "confirm"
                title: Strings.strategies + "  ·  " + root.model.strategies.length
                Note { text: root.model.strategies.join("  ·  "); color: Ui.text }
            }
            SettingsGroup {
                visible: root.stage === "confirm"
                title: root.t.targets + "  ·  " + root.model.hosts.length
                Note { text: root.model.hosts.join("  ·  ") }
            }
            SettingsGroup {
                visible: root.scores.length > 0
                title: root.t.results + "  ·  " + (root.model.dpi ? "DPI" : "HTTP / TLS")
                Repeater {
                    model: root.scores
                    Column {
                        required property var modelData
                        required property int index
                        width: parent.width
                        spacing: 6
                        Detail { entry: ["#" + (parent.index + 1) + "  " + parent.modelData.name, parent.index === root.best ? root.t.best : root.label(parent.modelData.status)] }
                        Note {
                            readonly property var score: parent.modelData
                            text: "OK  " + score.ok + "    ·    " + root.t.errors + "  " + score.failed
                                + "    ·    " + root.t.skipped + "  " + score.unsupported
                                + "    ·    " + root.t.timeouts + "  " + score.timeouts
                                + (root.model.dpi ? "    ·    " + root.t.blocked + "  " + score.blocked
                                                  : "    ·    Ping  " + score.ping + "/" + (score.ping + score.pingFailed))
                        }
                    }
                }
            }
        }

        Column {
            visible: root.tab === 2
            width: parent.width
            spacing: 16
            Note { text: root.t.privacy }
            Row {
                spacing: 10
                enabled: root.model.events.length > 0
                CopyButton { value: root.model.events.map(event => root.eventText(event)).join("\n") }
                Action { text: root.t.clear; onClicked: root.model.clearEvents() }
            }
            Note { visible: !root.model.events.length; text: root.t.empty }
            Repeater {
                model: root.model.events
                Note { required property var modelData; text: root.eventText(modelData); color: Ui.text }
            }
        }
    }
}
