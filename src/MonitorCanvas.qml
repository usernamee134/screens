import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root
    color: "#111115"
    clip: true

    property int padding: 56
    property bool isDragging: false
    property int dragIndex: -1
    property int dragStartMonitorX: 0
    property int dragStartMonitorY: 0

    // Compute bounding box of all monitors in logical coordinates.
    property var bounds: {
        var list = backend.monitors
        if (!list || list.length === 0)
            return { minX: 0, minY: 0, maxX: 1920, maxY: 1080, w: 1920, h: 1080 }
        var minX = 1e9, minY = 1e9, maxX = -1e9, maxY = -1e9
        for (var i = 0; i < list.length; i++) {
            var m = list[i]
            var x1 = m.x
            var y1 = m.y
            var x2 = m.x + m.logicalWidth
            var y2 = m.y + m.logicalHeight
            if (x1 < minX) minX = x1
            if (y1 < minY) minY = y1
            if (x2 > maxX) maxX = x2
            if (y2 > maxY) maxY = y2
        }
        var w = Math.max(400, maxX - minX)
        var h = Math.max(300, maxY - minY)
        return { minX: minX, minY: minY, maxX: maxX, maxY: maxY, w: w, h: h }
    }

    // Freeze view transform while dragging so monitors do not jump under the pointer.
    property var lockedBounds: null
    property var activeBounds: isDragging && lockedBounds ? lockedBounds : bounds

    property real viewScale: {
        var availW = Math.max(200, width - padding * 2)
        var availH = Math.max(200, height - padding * 2)
        var s = Math.min(availW / activeBounds.w, availH / activeBounds.h)
        return Math.min(0.32, Math.max(0.05, s))
    }

    property real originX: (width - activeBounds.w * viewScale) / 2 - activeBounds.minX * viewScale
    property real originY: (height - activeBounds.h * viewScale) / 2 - activeBounds.minY * viewScale

    function toCanvasX(lx) { return originX + lx * viewScale }
    function toCanvasY(ly) { return originY + ly * viewScale }

    // Subtle architectural grid background.
    Canvas {
        id: gridCanvas
        anchors.fill: parent
        onPaint: {
            var ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            var step = 28
            ctx.fillStyle = "#24242c"
            for (var x = step; x < width; x += step) {
                for (var y = step; y < height; y += step) {
                    ctx.fillRect(x, y, 1.5, 1.5)
                }
            }
        }
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
    }

    // Snap alignment guide lines shown during drag.
    Repeater {
        model: backend.snapGuides
        delegate: Rectangle {
            required property var modelData
            color: theme.accent
            opacity: 0.7
            x: modelData.orientation === "vertical" ? root.toCanvasX(modelData.position) : 0
            y: modelData.orientation === "horizontal" ? root.toCanvasY(modelData.position) : 0
            width: modelData.orientation === "vertical" ? 1 : root.width
            height: modelData.orientation === "horizontal" ? 1 : root.height
            z: 20
        }
    }

    // Monitor cards.
    Repeater {
        model: backend.monitors
        delegate: Rectangle {
            id: card
            required property var modelData
            required property int index

            property bool isSelected: backend.selectedIndex === index
            property bool isDisabled: modelData.disabled
            property bool isMirrored: modelData.mirrorOf !== ""

            x: root.toCanvasX(modelData.x)
            y: root.toCanvasY(modelData.y)
            width: Math.max(90, modelData.logicalWidth * root.viewScale)
            height: Math.max(66, modelData.logicalHeight * root.viewScale)
            z: isSelected ? 10 : 5

            radius: Math.min(8, theme.radius)
            color: isDisabled ? "#17171c" : (isSelected ? "#23232c" : "#1b1b22")
            opacity: isDisabled ? 0.55 : 1.0
            border.width: (isSelected || (backend.identifying && !isDisabled)) ? 2 : 1
            border.color: (isSelected || (backend.identifying && !isDisabled)) ? theme.accent : (hoverHandler.hovered ? "#4b4b59" : "#2f2f39")

            // Orientation indicator bar along the display's physical bottom edge.
            Rectangle {
                visible: !card.isDisabled
                color: card.isSelected ? theme.accent : "#484856"
                opacity: card.isSelected ? 0.9 : 0.6
                radius: Math.min(2, theme.radius)
                property int rot: card.modelData.transform % 4
                width: (rot === 0 || rot === 2) ? Math.min(44, card.width * 0.35) : 3
                height: (rot === 0 || rot === 2) ? 3 : Math.min(44, card.height * 0.35)
                anchors.bottom: rot === 0 ? parent.bottom : undefined
                anchors.top: rot === 2 ? parent.top : undefined
                anchors.right: rot === 1 ? parent.right : undefined
                anchors.left: rot === 3 ? parent.left : undefined
                anchors.horizontalCenter: (rot === 0 || rot === 2) ? parent.horizontalCenter : undefined
                anchors.verticalCenter: (rot === 1 || rot === 3) ? parent.verticalCenter : undefined
                anchors.margins: 6
            }

            HoverHandler {
                id: hoverHandler
                cursorShape: card.isDisabled ? Qt.PointingHandCursor : (dragArea.pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor)
            }

            // Center label block inside monitor rectangle.
            ColumnLayout {
                anchors.centerIn: parent
                width: parent.width - 16
                spacing: 3

                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 6

                    Label {
                        text: card.modelData.name
                        font.pixelSize: Math.max(12, Math.min(18, Math.round(card.height * 0.14)))
                        font.bold: true
                        color: card.isSelected ? theme.accent : "#f3f3f6"
                        elide: Text.ElideRight
                    }

                    Rectangle {
                        visible: card.modelData.scale !== 1.0 && !card.isDisabled
                        radius: Math.min(4, theme.radius)
                        color: card.isSelected ? theme.accent : "#2c2c36"
                        implicitWidth: scaleBadgeText.implicitWidth + 10
                        implicitHeight: scaleBadgeText.implicitHeight + 4

                        Label {
                            id: scaleBadgeText
                            anchors.centerIn: parent
                            text: card.modelData.scaleLabel + "×"
                            font.pixelSize: 10
                            font.bold: true
                            color: card.isSelected ? theme.accentForeground : "#d0d0d8"
                        }
                    }
                }

                Label {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.maximumWidth: parent.width
                    visible: card.height >= 92
                    text: card.modelData.model !== "" ? card.modelData.model : card.modelData.description
                    font.pixelSize: 11
                    color: "#9a9aa8"
                    elide: Text.ElideRight
                }

                Label {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.maximumWidth: parent.width
                    visible: !card.isDisabled
                    text: {
                        void translator.language
                        return card.modelData.width + "×" + card.modelData.height
                               + " @ " + Math.round(card.modelData.refreshRate) + " Hz"
                    }
                    font.pixelSize: 11
                    color: "#c8c8d4"
                    elide: Text.ElideRight
                }

                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 4
                    visible: card.height >= 110

                    Rectangle {
                        visible: card.isDisabled
                        radius: Math.min(4, theme.radius)
                        color: "#382529"
                        implicitWidth: disabledLabel.implicitWidth + 10
                        implicitHeight: disabledLabel.implicitHeight + 4
                        Label {
                            id: disabledLabel
                            anchors.centerIn: parent
                            text: qsTr("Disabled")
                            font.pixelSize: 10
                            color: "#ff8c9a"
                        }
                    }

                    Rectangle {
                        visible: card.isMirrored && !card.isDisabled
                        radius: Math.min(4, theme.radius)
                        color: "#223344"
                        implicitWidth: mirrorLabel.implicitWidth + 10
                        implicitHeight: mirrorLabel.implicitHeight + 4
                        Label {
                            id: mirrorLabel
                            anchors.centerIn: parent
                            text: qsTr("Mirror") + " " + card.modelData.mirrorOf
                            font.pixelSize: 10
                            color: "#8cc8ff"
                        }
                    }

                    Rectangle {
                        visible: card.modelData.transform !== 0 && !card.isDisabled
                        radius: Math.min(4, theme.radius)
                        color: "#2a2a34"
                        implicitWidth: rotLabel.implicitWidth + 10
                        implicitHeight: rotLabel.implicitHeight + 4
                        Label {
                            id: rotLabel
                            anchors.centerIn: parent
                            text: ((card.modelData.transform % 4) * 90) + "°" + (card.modelData.transform >= 4 ? " ⇄" : "")
                            font.pixelSize: 10
                            color: "#d4d4df"
                        }
                    }

                    Rectangle {
                        visible: card.modelData.vrr > 0 && !card.isDisabled
                        radius: Math.min(4, theme.radius)
                        color: "#233329"
                        implicitWidth: vrrLabel.implicitWidth + 10
                        implicitHeight: vrrLabel.implicitHeight + 4
                        Label {
                            id: vrrLabel
                            anchors.centerIn: parent
                            text: "VRR"
                            font.pixelSize: 10
                            color: "#8ce0a8"
                        }
                    }
                }
            }

            // Corner logical coordinate badge on selected monitor.
            Rectangle {
                visible: card.isSelected && !card.isDisabled
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.margins: 6
                radius: Math.min(4, theme.radius)
                color: "#121216"
                border.width: 1
                border.color: "#2d2d38"
                implicitWidth: coordLabel.implicitWidth + 10
                implicitHeight: coordLabel.implicitHeight + 4

                Label {
                    id: coordLabel
                    anchors.centerIn: parent
                    text: card.modelData.x + ", " + card.modelData.y
                    font.pixelSize: 10
                    font.family: "monospace"
                    color: "#bdbdca"
                }
            }

            MouseArea {
                id: dragArea
                anchors.fill: parent
                preventStealing: true

                property real pressGlobalX: 0
                property real pressGlobalY: 0
                property int initialMonX: 0
                property int initialMonY: 0

                onPressed: function(mouse) {
                    backend.selectMonitor(card.index)
                    if (card.isDisabled || card.isMirrored)
                        return
                    var pt = mapToItem(root, mouse.x, mouse.y)
                    pressGlobalX = pt.x
                    pressGlobalY = pt.y
                    initialMonX = card.modelData.x
                    initialMonY = card.modelData.y
                    root.lockedBounds = root.bounds
                    root.isDragging = true
                    root.dragIndex = card.index
                    root.dragStartMonitorX = initialMonX
                    root.dragStartMonitorY = initialMonY
                }

                onPositionChanged: function(mouse) {
                    if (!root.isDragging || root.dragIndex !== card.index)
                        return
                    var pt = mapToItem(root, mouse.x, mouse.y)
                    var dx = (pt.x - pressGlobalX) / root.viewScale
                    var dy = (pt.y - pressGlobalY) / root.viewScale
                    var rawX = Math.round(initialMonX + dx)
                    var rawY = Math.round(initialMonY + dy)
                    var snapEnabled = !(mouse.modifiers & Qt.ShiftModifier)
                    backend.moveMonitor(card.index, rawX, rawY, snapEnabled, false)
                }

                onReleased: {
                    if (root.isDragging && root.dragIndex === card.index) {
                        backend.commitDrag(card.index, root.dragStartMonitorX, root.dragStartMonitorY)
                        root.isDragging = false
                        root.dragIndex = -1
                        root.lockedBounds = null
                    }
                }

                onCanceled: {
                    if (root.isDragging && root.dragIndex === card.index) {
                        backend.moveMonitor(card.index, root.dragStartMonitorX, root.dragStartMonitorY, false, false)
                        backend.clearSnapGuides()
                        root.isDragging = false
                        root.dragIndex = -1
                        root.lockedBounds = null
                    }
                }
            }
        }
    }

    // Empty / disconnected state.
    ColumnLayout {
        anchors.centerIn: parent
        visible: backend.monitors.length === 0
        spacing: 12

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("No displays detected")
            font.pixelSize: 18
            font.bold: true
            color: "#e6e6ec"
        }

        Label {
            Layout.alignment: Qt.AlignHCenter
            Layout.maximumWidth: 420
            visible: backend.errorMessage !== ""
            text: backend.errorMessage
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: 13
            color: "#ff9aa4"
        }

        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: 10

            Button {
                text: qsTr("Retry Hyprland")
                Material.roundedScale: theme.radius
                onClicked: backend.refresh()
            }

            Button {
                text: qsTr("Load Demo Layout")
                highlighted: true
                Material.roundedScale: theme.radius
                onClicked: backend.loadDemoMonitors()
            }
        }
    }

    // Bottom hint bar.
    Rectangle {
        visible: backend.monitors.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 30
        color: "#141419"

        Rectangle {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 1
            color: "#23232b"
        }

        Label {
            anchors.centerIn: parent
            text: qsTr("Drag monitors to arrange • Hold Shift to disable snapping • Arrows nudge")
            font.pixelSize: 11
            color: "#8b8b99"
            elide: Text.ElideRight
            width: parent.width - 24
            horizontalAlignment: Text.AlignHCenter
        }
    }
}
