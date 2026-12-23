import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQuick.Window

Item {
    id: root
    visible: false

    // Spawn a centered, frameless overlay on each physical screen when Identify is active.
    Instantiator {
        active: backend.identifying && backend.hyprlandConnected && !backend.demoMode
        model: Qt.application.screens

        delegate: Window {
            id: badgeWin
            required property var modelData

            property var matchedMonitor: {
                var list = backend.monitors
                for (var i = 0; i < list.length; i++) {
                    if (list[i].name === modelData.name && !list[i].disabled)
                        return list[i]
                }
                return null
            }

            screen: modelData
            visible: matchedMonitor !== null
            width: 340
            height: 150
            x: modelData.virtualX + Math.round((modelData.width - width) / 2)
            y: modelData.virtualY + Math.round((modelData.height - height) / 2)
            color: "transparent"
            flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.ToolTip | Qt.WindowDoesNotAcceptFocus

            Rectangle {
                anchors.fill: parent
                radius: Math.max(4, theme.radius)
                color: "#eb121217"
                border.width: 2
                border.color: theme.accent

                MouseArea {
                    anchors.fill: parent
                    onClicked: backend.stopIdentify()
                }

                ColumnLayout {
                    anchors.centerIn: parent
                    width: parent.width - 32
                    spacing: 6

                    Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: badgeWin.matchedMonitor ? badgeWin.matchedMonitor.name : badgeWin.modelData.name
                        font.pixelSize: 34
                        font.bold: true
                        color: theme.accent
                    }

                    Label {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.maximumWidth: parent.width
                        visible: badgeWin.matchedMonitor && badgeWin.matchedMonitor.model !== ""
                        text: badgeWin.matchedMonitor ? badgeWin.matchedMonitor.model : ""
                        font.pixelSize: 13
                        color: "#c6c6d4"
                        elide: Text.ElideRight
                    }

                    Label {
                        Layout.alignment: Qt.AlignHCenter
                        text: badgeWin.matchedMonitor
                            ? (badgeWin.matchedMonitor.width + "×" + badgeWin.matchedMonitor.height
                               + " @ " + Math.round(badgeWin.matchedMonitor.refreshRate) + " Hz • "
                               + badgeWin.matchedMonitor.scaleLabel + "×")
                            : ""
                        font.pixelSize: 12
                        font.family: "monospace"
                        color: "#9a9aa8"
                    }
                }
            }
        }
    }
}
