import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Dialog {
    id: root
    modal: true
    anchors.centerIn: parent
    width: Math.min(parent.width - 80, 740)
    height: Math.min(parent.height - 80, 480)
    title: qsTr("Config Preview")
    Material.roundedScale: theme.radius

    background: Rectangle {
        color: "#16161c"
        border.width: 1
        border.color: "#32323e"
        radius: theme.radius
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 10

        Label {
            Layout.fillWidth: true
            text: backend.monitorsLuaPath
            font.pixelSize: 12
            font.family: "monospace"
            color: "#9a9aa8"
            elide: Text.ElideMiddle
        }

        ScrollView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            TextArea {
                readOnly: true
                selectByMouse: true
                text: backend.generatedLuaPreview
                font.family: "monospace"
                font.pixelSize: 12
                color: "#e2e2ec"
                background: Rectangle {
                    color: "#0e0e12"
                    border.width: 1
                    border.color: "#262632"
                    radius: Math.min(4, theme.radius)
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Item { Layout.fillWidth: true }

            Button {
                text: qsTr("Close")
                Material.roundedScale: theme.radius
                onClicked: root.close()
            }

            Button {
                text: qsTr("Save to Config")
                Material.roundedScale: theme.radius
                background: Rectangle {
                    radius: Math.min(4, theme.radius)
                    color: theme.accent
                }
                contentItem: Label {
                    text: parent.text
                    font.bold: true
                    color: theme.accentForeground
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
                onClicked: {
                    if (backend.saveToConfig())
                        root.close()
                }
            }
        }
    }
}
