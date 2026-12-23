import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root
    visible: backend.pendingRevert
    height: visible ? 58 : 0
    color: "#221e14"
    border.width: 1
    border.color: theme.accent
    radius: Math.min(6, theme.radius)

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 12
        spacing: 10

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 2

            Label {
                text: qsTr("Keep these display settings?")
                font.pixelSize: 13
                font.bold: true
                color: "#f6f6f9"
            }

            Label {
                text: {
                    void translator.language
                    return qsTr("Reverting in %n seconds", "", backend.revertSecondsLeft)
                }
                font.pixelSize: 11
                color: theme.accent
            }
        }

        Button {
            text: qsTr("Revert")
            implicitHeight: 34
            leftPadding: 14
            rightPadding: 14
            Material.roundedScale: Math.min(4, theme.radius)
            background: Rectangle {
                radius: Math.min(4, theme.radius)
                color: parent.hovered ? "#30303a" : "#22222b"
                border.width: 1
                border.color: "#444454"
            }
            contentItem: Label {
                text: parent.text
                font.pixelSize: 12
                font.bold: true
                color: "#e6e6ee"
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            onClicked: backend.revertApplied()
        }

        Button {
            text: qsTr("Keep")
            implicitHeight: 34
            leftPadding: 16
            rightPadding: 16
            Material.roundedScale: Math.min(4, theme.radius)
            background: Rectangle {
                radius: Math.min(4, theme.radius)
                color: theme.accent
            }
            contentItem: Label {
                text: parent.text
                font.pixelSize: 12
                font.bold: true
                color: theme.accentForeground
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
            }
            onClicked: backend.confirmApplied()
        }
    }
}
