import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root
    anchors.fill: parent
    color: "#cc0a0a0d"
    z: 100

    MouseArea {
        anchors.fill: parent
        onClicked: root.visible = false
    }

    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width - 64, 520)
        height: contentCol.implicitHeight + 40
        color: "#16161c"
        border.width: 1
        border.color: "#32323e"
        radius: theme.radius

        MouseArea { anchors.fill: parent }

        ColumnLayout {
            id: contentCol
            anchors.fill: parent
            anchors.margins: 20
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: qsTr("Keyboard Shortcuts")
                    font.pixelSize: 16
                    font.bold: true
                    color: "#f4f4f8"
                }
                Item { Layout.fillWidth: true }
                Label {
                    text: "Esc / ?"
                    font.pixelSize: 11
                    font.family: "monospace"
                    color: "#8e8e9c"
                }
            }

            Rectangle { Layout.fillWidth: true; height: 1; color: "#282834" }

            Repeater {
                model: [
                    { key: "Space", desc: qsTr("Apply layout live") },
                    { key: "Ctrl + S", desc: qsTr("Save to monitors.lua") },
                    { key: "Tab / Shift+Tab", desc: qsTr("Next / previous monitor") },
                    { key: "Arrows / Shift+Arrows", desc: qsTr("Nudge selected monitor (10px / 1px)") },
                    { key: "Ctrl+Z / Ctrl+Shift+Z", desc: qsTr("Undo / Redo") },
                    { key: "R", desc: qsTr("Refresh from Hyprland") },
                    { key: "I", desc: qsTr("Identify active displays") },
                    { key: "L", desc: qsTr("Preview generated monitors.lua") },
                    { key: "?", desc: qsTr("Toggle shortcut help") },
                    { key: "Q", desc: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 12

                    Rectangle {
                        radius: Math.min(4, theme.radius)
                        color: "#22222c"
                        border.width: 1
                        border.color: "#343442"
                        implicitWidth: keyLabel.implicitWidth + 14
                        implicitHeight: 24

                        Label {
                            id: keyLabel
                            anchors.centerIn: parent
                            text: modelData.key
                            font.pixelSize: 11
                            font.family: "monospace"
                            color: theme.accent
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: modelData.desc
                        font.pixelSize: 12
                        color: "#d8d8e2"
                    }
                }
            }
        }
    }
}
