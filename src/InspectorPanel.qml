import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: root
    color: "#15151a"
    border.width: 0

    property var mon: backend.selectedMonitor
    property bool hasMonitor: mon && mon.name !== undefined && mon.name !== ""

    Rectangle {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        width: 1
        color: "#25252e"
    }

    ScrollView {
        anchors.fill: parent
        anchors.leftMargin: 1
        contentWidth: availableWidth
        clip: true

        ColumnLayout {
            width: parent.width
            spacing: 16

            Item { height: 2 }

            // Empty selection fallback.
            Label {
                visible: !root.hasMonitor
                Layout.fillWidth: true
                Layout.margins: 18
                text: qsTr("Select a monitor on the canvas to configure it.")
                wrapMode: Text.WordWrap
                color: "#8f8f9e"
                font.pixelSize: 13
            }

            // Monitor settings content.
            ColumnLayout {
                visible: root.hasMonitor
                Layout.fillWidth: true
                Layout.leftMargin: 18
                Layout.rightMargin: 18
                spacing: 14

                // Header + Enabled switch.
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2

                        Label {
                            text: root.hasMonitor ? root.mon.name : ""
                            font.pixelSize: 18
                            font.bold: true
                            color: "#f4f4f8"
                        }

                        Label {
                            Layout.fillWidth: true
                            text: root.hasMonitor ? root.mon.description : ""
                            font.pixelSize: 12
                            color: "#9696a4"
                            elide: Text.ElideRight
                        }
                    }

                    Switch {
                        id: enabledSwitch
                        checked: root.hasMonitor ? !root.mon.disabled : false
                        enabled: root.hasMonitor && (root.mon.disabled || backend.enabledCount > 1)
                        text: checked ? qsTr("Active") : qsTr("Disabled")
                        onToggled: backend.setMonitorDisabled(backend.selectedIndex, !checked)
                    }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: "#262630" }

                // Resolution & Refresh Rate.
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    enabled: root.hasMonitor && !root.mon.disabled

                    Label {
                        text: qsTr("Resolution")
                        font.pixelSize: 11
                        font.bold: true
                        color: "#9a9aa8"
                    }

                    ComboBox {
                        id: resCombo
                        Layout.fillWidth: true
                        Material.roundedScale: theme.radius
                        model: root.hasMonitor ? root.mon.resolutions : []
                        currentIndex: {
                            if (!root.hasMonitor || !root.mon.resolutions) return -1
                            return root.mon.resolutions.indexOf(root.mon.resolutionKey)
                        }
                        onActivated: function(idx) {
                            if (!root.hasMonitor || idx < 0) return
                            var res = root.mon.resolutions[idx]
                            var parts = res.split("x")
                            var w = parseInt(parts[0], 10)
                            var h = parseInt(parts[1], 10)
                            var rates = root.mon.ratesByResolution[res]
                            var hz = (rates && rates.length > 0) ? rates[0] : 60.0
                            backend.setMonitorMode(backend.selectedIndex, w, h, hz)
                        }
                    }

                    Label {
                        text: qsTr("Refresh Rate")
                        font.pixelSize: 11
                        font.bold: true
                        color: "#9a9aa8"
                    }

                    ComboBox {
                        id: hzCombo
                        Layout.fillWidth: true
                        Material.roundedScale: theme.radius
                        property var currentRates: {
                            if (!root.hasMonitor || !root.mon.ratesByResolution) return []
                            var list = root.mon.ratesByResolution[root.mon.resolutionKey]
                            return list ? list : []
                        }
                        model: {
                            void translator.language
                            var out = []
                            for (var i = 0; i < currentRates.length; i++)
                                out.push(Number(currentRates[i]).toLocaleString(Qt.locale(), 'f', 2) + " Hz")
                            return out
                        }
                        currentIndex: {
                            if (!root.hasMonitor) return -1
                            var best = 0, bestDiff = 1e9
                            for (var i = 0; i < currentRates.length; i++) {
                                var d = Math.abs(Number(currentRates[i]) - root.mon.refreshRate)
                                if (d < bestDiff) { bestDiff = d; best = i }
                            }
                            return currentRates.length > 0 ? best : -1
                        }
                        onActivated: function(idx) {
                            if (!root.hasMonitor || idx < 0 || idx >= currentRates.length) return
                            backend.setMonitorMode(backend.selectedIndex,
                                                   root.mon.width,
                                                   root.mon.height,
                                                   Number(currentRates[idx]))
                        }
                    }
                }

                // Scale chips (Hyprland 1/120 clean scales).
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    enabled: root.hasMonitor && !root.mon.disabled

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: qsTr("Scale")
                            font.pixelSize: 11
                            font.bold: true
                            color: "#9a9aa8"
                        }
                        Item { Layout.fillWidth: true }
                        Label {
                            text: {
                                void translator.language
                                return root.hasMonitor
                                    ? qsTr("Logical size: %1 × %2")
                                          .arg(root.mon.logicalWidth)
                                          .arg(root.mon.logicalHeight)
                                    : ""
                            }
                            font.pixelSize: 11
                            color: "#8a8a98"
                        }
                    }

                    Flow {
                        Layout.fillWidth: true
                        spacing: 6

                        Repeater {
                            model: root.hasMonitor ? root.mon.cleanScales : []
                            delegate: Button {
                                required property var modelData
                                property bool active: root.hasMonitor && Math.abs(root.mon.scale - Number(modelData)) < 0.005
                                text: {
                                    var v = Math.round(Number(modelData) * 100) / 100
                                    return v + "×"
                                }
                                implicitHeight: 32
                                leftPadding: 10
                                rightPadding: 10
                                topPadding: 4
                                bottomPadding: 4
                                highlighted: active
                                flat: !active
                                Material.roundedScale: Math.min(4, theme.radius)
                                background: Rectangle {
                                    radius: Math.min(4, theme.radius)
                                    color: parent.active ? theme.accent : (parent.hovered ? "#2a2a34" : "#1f1f27")
                                    border.width: 1
                                    border.color: parent.active ? theme.accent : "#32323e"
                                }
                                contentItem: Label {
                                    text: parent.text
                                    font.pixelSize: 12
                                    font.bold: parent.active
                                    color: parent.active ? theme.accentForeground : "#d8d8e2"
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: backend.setMonitorScale(backend.selectedIndex, Number(modelData))
                            }
                        }
                    }
                }

                // Orientation (transform 0..3 + flip bit).
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    enabled: root.hasMonitor && !root.mon.disabled

                    Label {
                        text: qsTr("Orientation")
                        font.pixelSize: 11
                        font.bold: true
                        color: "#9a9aa8"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Repeater {
                            model: [
                                { rot: 0, label: "0°" },
                                { rot: 1, label: "90°" },
                                { rot: 2, label: "180°" },
                                { rot: 3, label: "270°" }
                            ]
                            delegate: Button {
                                required property var modelData
                                property bool active: root.hasMonitor && (root.mon.transform % 4) === modelData.rot
                                Layout.fillWidth: true
                                implicitHeight: 34
                                text: modelData.label
                                Material.roundedScale: Math.min(4, theme.radius)
                                background: Rectangle {
                                    radius: Math.min(4, theme.radius)
                                    color: parent.active ? theme.accent : (parent.hovered ? "#2a2a34" : "#1f1f27")
                                    border.width: 1
                                    border.color: parent.active ? theme.accent : "#32323e"
                                }
                                contentItem: Label {
                                    text: parent.text
                                    font.pixelSize: 12
                                    font.bold: parent.active
                                    color: parent.active ? theme.accentForeground : "#d8d8e2"
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: {
                                    var flipOffset = root.mon.transform >= 4 ? 4 : 0
                                    backend.setMonitorTransform(backend.selectedIndex, modelData.rot + flipOffset)
                                }
                            }
                        }
                    }

                    CheckBox {
                        text: qsTr("Flip horizontally")
                        checked: root.hasMonitor && root.mon.transform >= 4
                        onToggled: {
                            var baseRot = root.mon.transform % 4
                            backend.setMonitorTransform(backend.selectedIndex, baseRot + (checked ? 4 : 0))
                        }
                    }
                }

                // Position X / Y.
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    enabled: root.hasMonitor && !root.mon.disabled && root.mon.mirrorOf === ""

                    Label {
                        text: qsTr("Position")
                        font.pixelSize: 11
                        font.bold: true
                        color: "#9a9aa8"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 10

                        TextField {
                            id: posXField
                            Layout.fillWidth: true
                            placeholderText: "X"
                            text: root.hasMonitor ? String(root.mon.x) : "0"
                            validator: IntValidator { bottom: -20000; top: 20000 }
                            Material.roundedScale: theme.radius
                            onEditingFinished: {
                                var val = parseInt(text, 10)
                                if (!isNaN(val))
                                    backend.moveMonitor(backend.selectedIndex, val, root.mon.y, false, true)
                            }
                        }

                        TextField {
                            id: posYField
                            Layout.fillWidth: true
                            placeholderText: "Y"
                            text: root.hasMonitor ? String(root.mon.y) : "0"
                            validator: IntValidator { bottom: -20000; top: 20000 }
                            Material.roundedScale: theme.radius
                            onEditingFinished: {
                                var val = parseInt(text, 10)
                                if (!isNaN(val))
                                    backend.moveMonitor(backend.selectedIndex, root.mon.x, val, false, true)
                            }
                        }
                    }
                }

                // Mirroring / Arrangement.
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    enabled: root.hasMonitor && !root.mon.disabled
                    visible: root.hasMonitor && root.mon.mirrorTargets && root.mon.mirrorTargets.length > 0

                    Label {
                        text: qsTr("Arrangement")
                        font.pixelSize: 11
                        font.bold: true
                        color: "#9a9aa8"
                    }

                    ComboBox {
                        id: mirrorCombo
                        Layout.fillWidth: true
                        Material.roundedScale: theme.radius
                        property var targets: root.hasMonitor ? root.mon.mirrorTargets : []
                        model: {
                            void translator.language
                            var items = [qsTr("Extend (independent)")]
                            for (var i = 0; i < targets.length; i++)
                                items.push(qsTr("Mirror %1").arg(targets[i]))
                            return items
                        }
                        currentIndex: {
                            if (!root.hasMonitor || root.mon.mirrorOf === "") return 0
                            var idx = targets.indexOf(root.mon.mirrorOf)
                            return idx >= 0 ? idx + 1 : 0
                        }
                        onActivated: function(idx) {
                            if (idx === 0)
                                backend.setMonitorMirror(backend.selectedIndex, "")
                            else if (idx - 1 < targets.length)
                                backend.setMonitorMirror(backend.selectedIndex, targets[idx - 1])
                        }
                    }
                }

                // VRR & Color Depth.
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    enabled: root.hasMonitor && !root.mon.disabled

                    Label {
                        text: qsTr("Variable Refresh Rate (VRR)")
                        font.pixelSize: 11
                        font.bold: true
                        color: "#9a9aa8"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Repeater {
                            model: [
                                { val: 0, label: qsTr("Off") },
                                { val: 1, label: qsTr("On") },
                                { val: 2, label: qsTr("Fullscreen") }
                            ]
                            delegate: Button {
                                required property var modelData
                                property bool active: root.hasMonitor && root.mon.vrr === modelData.val
                                Layout.fillWidth: true
                                implicitHeight: 32
                                text: modelData.label
                                Material.roundedScale: Math.min(4, theme.radius)
                                background: Rectangle {
                                    radius: Math.min(4, theme.radius)
                                    color: parent.active ? theme.accent : (parent.hovered ? "#2a2a34" : "#1f1f27")
                                    border.width: 1
                                    border.color: parent.active ? theme.accent : "#32323e"
                                }
                                contentItem: Label {
                                    text: parent.text
                                    font.pixelSize: 11
                                    font.bold: parent.active
                                    color: parent.active ? theme.accentForeground : "#d8d8e2"
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                    elide: Text.ElideRight
                                }
                                onClicked: backend.setMonitorVrr(backend.selectedIndex, modelData.val)
                            }
                        }
                    }

                    Label {
                        text: qsTr("Color Depth")
                        font.pixelSize: 11
                        font.bold: true
                        color: "#9a9aa8"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Repeater {
                            model: [
                                { val: 8, label: qsTr("8-bit") },
                                { val: 10, label: qsTr("10-bit") }
                            ]
                            delegate: Button {
                                required property var modelData
                                property bool active: root.hasMonitor && root.mon.bitdepth === modelData.val
                                Layout.fillWidth: true
                                implicitHeight: 32
                                text: modelData.label
                                Material.roundedScale: Math.min(4, theme.radius)
                                background: Rectangle {
                                    radius: Math.min(4, theme.radius)
                                    color: parent.active ? theme.accent : (parent.hovered ? "#2a2a34" : "#1f1f27")
                                    border.width: 1
                                    border.color: parent.active ? theme.accent : "#32323e"
                                }
                                contentItem: Label {
                                    text: parent.text
                                    font.pixelSize: 12
                                    font.bold: parent.active
                                    color: parent.active ? theme.accentForeground : "#d8d8e2"
                                    horizontalAlignment: Text.AlignHCenter
                                    verticalAlignment: Text.AlignVCenter
                                }
                                onClicked: backend.setMonitorBitdepth(backend.selectedIndex, modelData.val)
                            }
                        }
                    }
                }

                // Per-monitor brightness (backlight / DDC/CI).
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    visible: root.hasMonitor && !root.mon.disabled && (backend.selectedBrightness >= 0 || backend.brightnessBusy)

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: qsTr("Brightness")
                            font.pixelSize: 11
                            font.bold: true
                            color: "#9a9aa8"
                        }
                        Item { Layout.fillWidth: true }
                        Label {
                            text: backend.selectedBrightness >= 0 ? (backend.selectedBrightness + "%") : "…"
                            font.pixelSize: 11
                            font.family: "monospace"
                            color: "#d4d4e0"
                        }
                    }

                    Slider {
                        Layout.fillWidth: true
                        from: 1
                        to: 100
                        stepSize: 1
                        enabled: backend.selectedBrightness >= 0
                        value: backend.selectedBrightness >= 0 ? backend.selectedBrightness : 50
                        onMoved: backend.setSelectedBrightness(Math.round(value))
                    }
                }

                // Night Light (hyprsunset temperature).
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    visible: backend.nightLightAvailable

                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: qsTr("Night Light")
                            font.pixelSize: 11
                            font.bold: true
                            color: "#9a9aa8"
                        }
                        Item { Layout.fillWidth: true }
                        Label {
                            text: backend.nightLightTemp + " K"
                            font.pixelSize: 11
                            font.family: "monospace"
                            color: backend.nightLightEnabled ? theme.accent : "#8a8a98"
                        }
                        Switch {
                            checked: backend.nightLightEnabled
                            onToggled: backend.toggleNightLight()
                        }
                    }

                    Slider {
                        Layout.fillWidth: true
                        from: 2500
                        to: 6500
                        stepSize: 100
                        value: backend.nightLightTemp
                        onMoved: backend.setNightLightTemp(Math.round(value))
                    }
                }

                Rectangle { Layout.fillWidth: true; height: 1; color: "#262630" }

                // Saved Profiles section.
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Label {
                        text: qsTr("Profiles")
                        font.pixelSize: 11
                        font.bold: true
                        color: "#9a9aa8"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        TextField {
                            id: profileNameField
                            Layout.fillWidth: true
                            placeholderText: qsTr("Profile name")
                            Material.roundedScale: theme.radius
                            onAccepted: {
                                if (backend.saveProfile(text))
                                    text = ""
                            }
                        }

                        Button {
                            text: qsTr("Save Profile")
                            implicitHeight: 36
                            Material.roundedScale: theme.radius
                            onClicked: {
                                if (backend.saveProfile(profileNameField.text))
                                    profileNameField.text = ""
                            }
                        }
                    }

                    Label {
                        visible: backend.profiles.length === 0
                        text: qsTr("No saved profiles yet")
                        font.pixelSize: 12
                        color: "#767686"
                    }

                    Repeater {
                        model: backend.profiles
                        delegate: Rectangle {
                            required property var modelData
                            Layout.fillWidth: true
                            implicitHeight: 36
                            radius: Math.min(4, theme.radius)
                            color: "#1c1c23"
                            border.width: 1
                            border.color: "#2b2b36"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 6
                                spacing: 6

                                Label {
                                    Layout.fillWidth: true
                                    text: modelData.name
                                    font.pixelSize: 12
                                    color: "#e2e2ea"
                                    elide: Text.ElideRight
                                }

                                Button {
                                    property bool autoOn: Boolean(modelData.autoApply)
                                    text: qsTr("Auto")
                                    implicitHeight: 24
                                    leftPadding: 8
                                    rightPadding: 8
                                    Material.roundedScale: Math.min(4, theme.radius)
                                    background: Rectangle {
                                        radius: Math.min(4, theme.radius)
                                        color: parent.autoOn ? theme.accent : "#252530"
                                        border.width: 1
                                        border.color: parent.autoOn ? theme.accent : "#353544"
                                    }
                                    contentItem: Label {
                                        text: parent.text
                                        font.pixelSize: 10
                                        font.bold: parent.autoOn
                                        color: parent.autoOn ? theme.accentForeground : "#9c9caa"
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTr("Auto-apply when these displays connect")
                                    onClicked: backend.setProfileAutoApply(modelData.name, !autoOn)
                                }

                                ToolButton {
                                    text: qsTr("Load")
                                    implicitHeight: 28
                                    font.pixelSize: 11
                                    onClicked: backend.loadProfile(modelData.name)
                                }

                                ToolButton {
                                    text: "×"
                                    implicitHeight: 28
                                    implicitWidth: 28
                                    font.pixelSize: 14
                                    onClicked: backend.deleteProfile(modelData.name)
                                }
                            }
                        }
                    }
                }

                Item { height: 14 }
            }
        }
    }
}
