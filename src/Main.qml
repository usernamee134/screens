import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1140
    height: 740
    minimumWidth: 820
    minimumHeight: 540
    visible: true
    title: qsTr("Screens")
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false

    function requestQuit() {
        if (backend.dirty || backend.pendingRevert)
            quitDialog.open()
        else
            Qt.quit()
    }

    // Application-wide keyboard shortcuts.
    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; onActivated: win.requestQuit() }
    Shortcut { sequence: "Space"; context: Qt.ApplicationShortcut; onActivated: backend.applyLive() }
    Shortcut { sequence: "Ctrl+S"; context: Qt.ApplicationShortcut; onActivated: backend.saveToConfig() }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; onActivated: backend.refresh() }
    Shortcut { sequence: "I"; context: Qt.ApplicationShortcut; onActivated: backend.identifyMonitors() }
    Shortcut { sequence: "L"; context: Qt.ApplicationShortcut; onActivated: luaDialog.open() }
    Shortcut { sequence: "Tab"; context: Qt.ApplicationShortcut; onActivated: backend.selectNextMonitor() }
    Shortcut { sequence: "Backtab"; context: Qt.ApplicationShortcut; onActivated: backend.selectPreviousMonitor() }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; onActivated: backend.undo() }
    Shortcut { sequences: [StandardKey.Redo]; context: Qt.ApplicationShortcut; onActivated: backend.redo() }
    Shortcut { sequence: "Left"; context: Qt.ApplicationShortcut; onActivated: backend.nudgeSelected(-10, 0) }
    Shortcut { sequence: "Right"; context: Qt.ApplicationShortcut; onActivated: backend.nudgeSelected(10, 0) }
    Shortcut { sequence: "Up"; context: Qt.ApplicationShortcut; onActivated: backend.nudgeSelected(0, -10) }
    Shortcut { sequence: "Down"; context: Qt.ApplicationShortcut; onActivated: backend.nudgeSelected(0, 10) }
    Shortcut { sequence: "Shift+Left"; context: Qt.ApplicationShortcut; onActivated: backend.nudgeSelected(-1, 0) }
    Shortcut { sequence: "Shift+Right"; context: Qt.ApplicationShortcut; onActivated: backend.nudgeSelected(1, 0) }
    Shortcut { sequence: "Shift+Up"; context: Qt.ApplicationShortcut; onActivated: backend.nudgeSelected(0, -1) }
    Shortcut { sequence: "Shift+Down"; context: Qt.ApplicationShortcut; onActivated: backend.nudgeSelected(0, 1) }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.helpVisible)
                win.helpVisible = false
            else if (backend.identifying)
                backend.stopIdentify()
            else if (backend.pendingRevert)
                backend.revertApplied()
        }
    }
    Shortcut {
        sequence: "Return"
        context: Qt.ApplicationShortcut
        enabled: backend.pendingRevert
        onActivated: backend.confirmApplied()
    }

    // Right-to-left languages mirror the window; Translator sets layoutDirection.
    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Top bar.
            Rectangle {
                Layout.fillWidth: true
                height: 54
                color: "#15151a"

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: "#25252e"
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 8

                    Label {
                        text: qsTr("Screens")
                        font.pixelSize: 16
                        font.bold: true
                        color: "#f4f4f8"
                    }

                    // Connection & display count pill.
                    Rectangle {
                        radius: Math.min(4, theme.radius)
                        color: backend.hyprlandConnected ? "#1b2e22" : (backend.demoMode ? "#2c2617" : "#2e1c20")
                        implicitWidth: statusPillRow.implicitWidth + 14
                        implicitHeight: 24

                        RowLayout {
                            id: statusPillRow
                            anchors.centerIn: parent
                            spacing: 6

                            Rectangle {
                                width: 6
                                height: 6
                                radius: 3
                                color: backend.hyprlandConnected ? "#5be08b" : (backend.demoMode ? theme.accent : "#ff7b89")
                            }

                            Label {
                                text: {
                                    void translator.language
                                    var state = backend.hyprlandConnected ? qsTr("Hyprland")
                                              : (backend.demoMode ? qsTr("Demo") : qsTr("Disconnected"))
                                    return state + " • " + qsTr("%n displays", "", backend.monitors.length)
                                }
                                font.pixelSize: 11
                                color: "#dadAE4"
                            }
                        }
                    }

                    Rectangle {
                        visible: backend.dirty
                        radius: Math.min(4, theme.radius)
                        color: "#2e2816"
                        border.width: 1
                        border.color: theme.accent
                        implicitWidth: dirtyLabel.implicitWidth + 12
                        implicitHeight: 22

                        Label {
                            id: dirtyLabel
                            anchors.centerIn: parent
                            text: qsTr("Unsaved")
                            font.pixelSize: 10
                            font.bold: true
                            color: theme.accent
                        }
                    }

                    Item { Layout.fillWidth: true }

                    ToolButton {
                        text: qsTr("Refresh")
                        font.pixelSize: 12
                        onClicked: backend.refresh()
                    }

                    ToolButton {
                        text: qsTr("Identify")
                        font.pixelSize: 12
                        enabled: backend.monitors.length > 0
                        onClicked: backend.identifyMonitors()
                    }

                    ToolButton {
                        text: qsTr("Lua")
                        font.pixelSize: 12
                        enabled: backend.monitors.length > 0
                        onClicked: luaDialog.open()
                    }

                    ToolButton {
                        text: "↶"
                        enabled: backend.canUndo
                        implicitWidth: 34
                        contentItem: Label {
                            text: parent.text
                            font.pixelSize: 16
                            color: parent.enabled ? "#e6e6f0" : "#545464"
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Undo")
                        onClicked: backend.undo()
                    }

                    ToolButton {
                        text: "↷"
                        enabled: backend.canRedo
                        implicitWidth: 34
                        contentItem: Label {
                            text: parent.text
                            font.pixelSize: 16
                            color: parent.enabled ? "#e6e6f0" : "#545464"
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        ToolTip.visible: hovered
                        ToolTip.text: qsTr("Redo")
                        onClicked: backend.redo()
                    }

                    Button {
                        text: qsTr("Apply")
                        enabled: backend.monitors.length > 0
                        implicitHeight: 34
                        leftPadding: 14
                        rightPadding: 14
                        Material.roundedScale: Math.min(4, theme.radius)
                        background: Rectangle {
                            radius: Math.min(4, theme.radius)
                            color: backend.dirty ? theme.accent : (parent.hovered ? "#2a2a35" : "#22222b")
                            border.width: 1
                            border.color: backend.dirty ? theme.accent : "#363644"
                        }
                        contentItem: Label {
                            text: parent.text
                            font.pixelSize: 12
                            font.bold: true
                            color: backend.dirty ? theme.accentForeground : "#e2e2ec"
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: backend.applyLive()
                    }

                    Button {
                        text: qsTr("Save")
                        enabled: backend.monitors.length > 0
                        implicitHeight: 34
                        leftPadding: 14
                        rightPadding: 14
                        Material.roundedScale: Math.min(4, theme.radius)
                        background: Rectangle {
                            radius: Math.min(4, theme.radius)
                            color: parent.hovered ? "#2d2d38" : "#22222b"
                            border.width: 1
                            border.color: "#383846"
                        }
                        contentItem: Label {
                            text: parent.text
                            font.pixelSize: 12
                            font.bold: true
                            color: "#f0f0f6"
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        onClicked: backend.saveToConfig()
                    }

                    ToolButton {
                        text: "?"
                        implicitWidth: 32
                        font.bold: true
                        onClicked: win.helpVisible = !win.helpVisible
                    }
                }
            }

            // Hotplug banner when monitors changed while user has unsaved edits.
            Rectangle {
                Layout.fillWidth: true
                visible: backend.hotplugPending
                height: visible ? 36 : 0
                color: "#221e14"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 12
                    spacing: 10

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Displays changed while you have unsaved edits.")
                        font.pixelSize: 12
                        color: theme.accent
                        elide: Text.ElideRight
                    }

                    Button {
                        text: qsTr("Refresh")
                        implicitHeight: 26
                        leftPadding: 10
                        rightPadding: 10
                        Material.roundedScale: Math.min(4, theme.radius)
                        onClicked: backend.refresh()
                    }
                }
            }

            // Feedback banner (error or status).
            Rectangle {
                Layout.fillWidth: true
                visible: backend.errorMessage !== "" || backend.statusMessage !== ""
                height: visible ? 34 : 0
                color: backend.errorMessage !== "" ? "#2d181c" : "#18241d"

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 12

                    Label {
                        Layout.fillWidth: true
                        text: backend.errorMessage !== "" ? backend.errorMessage : backend.statusMessage
                        font.pixelSize: 12
                        color: backend.errorMessage !== "" ? "#ff9aa6" : "#9ae6b4"
                        elide: Text.ElideRight
                    }

                    ToolButton {
                        text: "×"
                        implicitWidth: 26
                        implicitHeight: 26
                        onClicked: backend.clearFeedback()
                    }
                }
            }

            // Main content split: spatial canvas + inspector panel.
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    MonitorCanvas {
                        anchors.fill: parent
                    }

                    // Floating canvas alignment toolbar (keeps main header uncrowded).
                    Rectangle {
                        visible: backend.monitors.length >= 2 && !backend.pendingRevert
                        anchors.top: parent.top
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.topMargin: 12
                        z: 25
                        height: 36
                        width: alignRowLayout.implicitWidth + 12
                        radius: Math.min(6, theme.radius)
                        color: "#e616161c"
                        border.width: 1
                        border.color: "#2b2b36"

                        RowLayout {
                            id: alignRowLayout
                            anchors.centerIn: parent
                            spacing: 2

                            ToolButton { text: qsTr("Row"); font.pixelSize: 11; implicitHeight: 28; onClicked: backend.alignRow() }
                            ToolButton { text: qsTr("Column"); font.pixelSize: 11; implicitHeight: 28; onClicked: backend.alignColumn() }
                            Rectangle { width: 1; height: 14; color: "#2e2e3a" }
                            ToolButton { text: qsTr("Tops"); font.pixelSize: 11; implicitHeight: 28; onClicked: backend.alignTops() }
                            ToolButton { text: qsTr("Centers"); font.pixelSize: 11; implicitHeight: 28; onClicked: backend.alignCenters() }
                            ToolButton { text: qsTr("Bottoms"); font.pixelSize: 11; implicitHeight: 28; onClicked: backend.alignBottoms() }
                            Rectangle { width: 1; height: 14; color: "#2e2e3a" }
                            ToolButton { text: qsTr("Zero"); font.pixelSize: 11; implicitHeight: 28; onClicked: backend.normalizeOrigin() }
                        }
                    }

                    RevertBanner {
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.margins: 14
                        z: 30
                    }
                }

                InspectorPanel {
                    Layout.preferredWidth: 360
                    Layout.fillHeight: true
                }
            }
        }

        HelpOverlay {
            visible: win.helpVisible
        }
    }

    LuaPreviewDialog {
        id: luaDialog
    }

    IdentifyOverlay {}

    Dialog {
        id: quitDialog
        modal: true
        anchors.centerIn: parent
        title: qsTr("Unsaved changes")
        Material.roundedScale: theme.radius

        background: Rectangle {
            color: "#18181f"
            border.width: 1
            border.color: "#32323e"
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 14
            Label {
                text: qsTr("You have unapplied display changes. Quit anyway?")
                color: "#e2e2ec"
                font.pixelSize: 13
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                spacing: 8
                Button {
                    text: qsTr("Cancel")
                    Material.roundedScale: theme.radius
                    onClicked: quitDialog.close()
                }
                Button {
                    text: qsTr("Discard & Quit")
                    Material.roundedScale: theme.radius
                    onClicked: Qt.quit()
                }
            }
        }
    }
}
