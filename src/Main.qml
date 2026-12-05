import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 460
    height: 630
    minimumWidth: 420
    minimumHeight: 560
    visible: true
    title: qsTr("Clicker")
    color: "#0e0e10"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    readonly property color surface: "#17171a"
    readonly property color inset: "#101013"
    readonly property color line: "#2c2c31"
    readonly property color fg: "#f4f4f5"
    readonly property color muted: "#9d9da6"

    property bool capturing: false
    property bool helpVisible: false
    property bool fieldFocused: intervalField.activeFocus || jitterField.activeFocus
                                || limitField.activeFocus || xField.activeFocus || yField.activeFocus

    function beginCapture() {
        backend.clearError()
        capturing = true
    }

    function handleCaptureKey(event) {
        if (event.isAutoRepeat) {
            event.accepted = true
            return
        }
        if (event.key === Qt.Key_Escape) {
            capturing = false
            backend.clearError()
            event.accepted = true
            return
        }
        // Modifiers alone are not a shortcut.
        if (event.key === Qt.Key_Shift || event.key === Qt.Key_Control || event.key === Qt.Key_Alt
                || event.key === Qt.Key_Meta || event.key === Qt.Key_Super_L || event.key === Qt.Key_Super_R
                || event.key === Qt.Key_CapsLock || event.key === Qt.Key_AltGr) {
            event.accepted = true
            return
        }
        if (backend.setHotkey(event.key, event.modifiers))
            capturing = false
        event.accepted = true
    }

    component NumberField: TextField {
        id: field
        signal committed(int amount)

        property int value: 0
        property int from: 0
        property int to: 60000

        implicitWidth: 62
        implicitHeight: 36
        leftPadding: 8
        rightPadding: 8
        horizontalAlignment: TextInput.AlignRight
        selectByMouse: true
        color: win.fg
        font.pixelSize: 13
        text: value
        validator: IntValidator { bottom: field.from; top: field.to }

        background: Rectangle {
            color: win.inset
            radius: Math.min(4, theme.radius)
            border.width: 1
            border.color: field.activeFocus ? theme.accent : win.line
        }

        onEditingFinished: {
            var number = parseInt(text)
            if (isNaN(number))
                number = value
            number = Math.max(from, Math.min(to, number))
            text = number
            value = number
            committed(number)
        }
    }

    component ChoiceButton: Button {
        id: control
        checkable: true
        focusPolicy: Qt.NoFocus
        implicitHeight: 34
        padding: 6
        background: Rectangle {
            radius: Math.min(4, theme.radius)
            color: control.checked ? theme.accent : "transparent"
            border.width: 1
            border.color: control.checked ? theme.accent : win.line
        }
        contentItem: Text {
            text: control.text
            color: control.checked ? theme.accentForeground : "#c9c9d1"
            font.pixelSize: 12
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    component TextButton: Button {
        id: control
        flat: true
        focusPolicy: Qt.NoFocus
        implicitHeight: 30
        padding: 6
        contentItem: Text {
            text: control.text
            color: control.enabled ? win.muted : "#55555c"
            font.pixelSize: 12
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            color: control.hovered && control.enabled ? "#222226" : "transparent"
            radius: Math.min(4, theme.radius)
        }
    }

    Shortcut {
        sequence: "Space"
        context: Qt.ApplicationShortcut
        enabled: !win.capturing && !win.helpVisible && !win.fieldFocused
        onActivated: backend.toggle()
    }
    Shortcut {
        sequence: "Q"
        context: Qt.ApplicationShortcut
        enabled: !win.capturing && !win.fieldFocused
        onActivated: backend.quit()
    }
    Shortcut {
        sequence: "?"
        context: Qt.ApplicationShortcut
        enabled: !win.capturing && !win.fieldFocused
        onActivated: win.helpVisible = !win.helpVisible
    }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        enabled: win.capturing || win.helpVisible
        onActivated: {
            win.capturing = false
            win.helpVisible = false
            backend.clearError()
        }
    }

    ColumnLayout {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.topMargin: 24
        anchors.bottomMargin: 24
        width: Math.min(parent.width - 48, 600)
        spacing: 12

        RowLayout {
            Layout.fillWidth: true

            Label {
                text: qsTr("Clicker")
                color: win.fg
                font.pixelSize: 22
                font.weight: Font.DemiBold
            }
            Item { Layout.fillWidth: true }

            Rectangle {
                implicitWidth: statusRow.implicitWidth + 22
                implicitHeight: 26
                radius: Math.min(4, theme.radius)
                color: backend.clicking ? "#17251a" : win.surface
                border.width: 1
                border.color: backend.clicking ? "#3f8f4f" : win.line

                RowLayout {
                    id: statusRow
                    anchors.centerIn: parent
                    spacing: 7

                    Rectangle {
                        width: 7
                        height: 7
                        radius: 3.5
                        color: backend.clicking ? "#5bd66f" : win.muted
                    }
                    Label {
                        text: backend.clicking ? qsTr("Running") : qsTr("Idle")
                        color: backend.clicking ? "#8fe39a" : win.muted
                        font.pixelSize: 12
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            visible: backend.error.length > 0
            implicitHeight: errorLabel.implicitHeight + 22
            color: "#291416"
            radius: Math.min(4, theme.radius)
            border.width: 1
            border.color: "#5a2629"

            RowLayout {
                anchors.fill: parent
                anchors.margins: 11
                spacing: 8

                Label {
                    id: errorLabel
                    text: backend.error
                    color: "#ffb4b4"
                    font.pixelSize: 12
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                Button {
                    text: qsTr("Dismiss")
                    flat: true
                    focusPolicy: Qt.NoFocus
                    font.pixelSize: 11
                    onClicked: backend.clearError()
                }
            }
        }

        Button {
            id: startButton
            Layout.fillWidth: true
            Layout.preferredHeight: 72
            focusPolicy: Qt.NoFocus
            onClicked: backend.toggle()

            background: Rectangle {
                radius: Math.min(6, theme.radius)
                color: backend.clicking ? "transparent" : theme.accent
                border.width: backend.clicking ? 2 : 0
                border.color: theme.accent
            }

            contentItem: Item {
                RowLayout {
                    anchors.centerIn: parent
                    spacing: 10

                    Rectangle {
                        visible: backend.clicking
                        width: 12
                        height: 12
                        radius: 2
                        color: theme.accent
                    }
                    Text {
                        text: backend.clicking ? qsTr("Stop") : qsTr("Start")
                        color: backend.clicking ? theme.accent : theme.accentForeground
                        font.pixelSize: 20
                        font.weight: Font.DemiBold
                    }
                }
            }
        }

        Label {
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("%n clicks", "", backend.clicks)
            color: backend.clicks > 0 ? win.fg : win.muted
            font.pixelSize: 13
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.topMargin: 2
            implicitHeight: settingsColumn.implicitHeight + 32
            color: win.surface
            radius: Math.min(6, theme.radius)
            border.width: 1
            border.color: win.line

            GridLayout {
                id: settingsColumn
                anchors.fill: parent
                anchors.margins: 16
                columns: 2
                rowSpacing: 11
                columnSpacing: 12

                Label {
                    text: qsTr("Interval")
                    color: win.muted
                    font.pixelSize: 13
                    Layout.preferredWidth: 76
                }
                RowLayout {
                    spacing: 6
                    Layout.fillWidth: true

                    NumberField {
                        id: intervalField
                        value: backend.interval
                        from: 1
                        to: 60000
                        onCommitted: backend.setInterval(amount)
                    }
                    Label { text: qsTr("ms"); color: win.muted; font.pixelSize: 12 }
                    Item { Layout.fillWidth: true }
                    Label {
                        text: "±"
                        color: win.muted
                        font.pixelSize: 13
                        ToolTip.visible: jitterHover.hovered
                        ToolTip.text: qsTr("Random extra delay")
                        HoverHandler { id: jitterHover }
                    }
                    NumberField {
                        id: jitterField
                        value: backend.jitter
                        from: 0
                        to: 60000
                        onCommitted: backend.setJitter(amount)
                    }
                    Label { text: qsTr("ms"); color: win.muted; font.pixelSize: 12 }
                }

                Label {
                    text: qsTr("Button")
                    color: win.muted
                    font.pixelSize: 13
                }
                RowLayout {
                    spacing: 6
                    Layout.fillWidth: true

                    ButtonGroup { id: buttonsGroup }

                    ChoiceButton {
                        text: qsTr("Left")
                        checked: backend.button === "left"
                        ButtonGroup.group: buttonsGroup
                        onClicked: backend.setButton("left")
                    }
                    ChoiceButton {
                        text: qsTr("Right")
                        checked: backend.button === "right"
                        ButtonGroup.group: buttonsGroup
                        onClicked: backend.setButton("right")
                    }
                    ChoiceButton {
                        text: qsTr("Middle")
                        checked: backend.button === "middle"
                        ButtonGroup.group: buttonsGroup
                        onClicked: backend.setButton("middle")
                    }
                    Item { Layout.fillWidth: true }
                }

                Label {
                    text: qsTr("Limit")
                    color: win.muted
                    font.pixelSize: 13
                }
                RowLayout {
                    spacing: 6
                    Layout.fillWidth: true

                    NumberField {
                        id: limitField
                        value: backend.limit
                        from: 0
                        to: 1000000
                        onCommitted: backend.setLimit(amount)
                    }
                    Label {
                        text: qsTr("0 = no limit")
                        color: win.muted
                        font.pixelSize: 11
                    }
                    Item { Layout.fillWidth: true }
                    CheckBox {
                        id: doubleClickBox
                        text: qsTr("Double click")
                        checked: backend.doubleClick
                        focusPolicy: Qt.NoFocus
                        padding: 0
                        spacing: 6
                        font.pixelSize: 12
                        onToggled: backend.setDoubleClick(checked)
                        contentItem: Text {
                            text: doubleClickBox.text
                            color: win.fg
                            font.pixelSize: 12
                            leftPadding: doubleClickBox.indicator.width + doubleClickBox.spacing
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }

                Label {
                    text: qsTr("Position")
                    color: win.muted
                    font.pixelSize: 13
                }
                RowLayout {
                    spacing: 6
                    Layout.fillWidth: true

                    CheckBox {
                        id: fixedPositionBox
                        text: qsTr("Fixed")
                        checked: backend.fixedPosition
                        focusPolicy: Qt.NoFocus
                        padding: 0
                        spacing: 6
                        font.pixelSize: 12
                        onToggled: backend.setFixedPosition(checked)
                        contentItem: Text {
                            text: fixedPositionBox.text
                            color: win.fg
                            font.pixelSize: 12
                            leftPadding: fixedPositionBox.indicator.width + fixedPositionBox.spacing
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                    NumberField {
                        id: xField
                        value: backend.positionX
                        from: -100000
                        to: 100000
                        enabled: backend.fixedPosition
                        opacity: backend.fixedPosition ? 1 : 0.45
                        onCommitted: backend.setPosition(amount, backend.positionY)
                    }
                    NumberField {
                        id: yField
                        value: backend.positionY
                        from: -100000
                        to: 100000
                        enabled: backend.fixedPosition
                        opacity: backend.fixedPosition ? 1 : 0.45
                        onCommitted: backend.setPosition(backend.positionX, amount)
                    }
                    Item { Layout.fillWidth: true }
                    TextButton {
                        text: qsTr("Use current")
                        enabled: backend.fixedPosition && backend.hyprAvailable
                        onClicked: backend.captureCursor()
                    }
                }

                Label {
                    text: qsTr("Hotkey")
                    color: win.muted
                    font.pixelSize: 13
                }
                RowLayout {
                    spacing: 8
                    Layout.fillWidth: true

                    Rectangle {
                        Layout.fillWidth: true
                        implicitHeight: 38
                        color: win.inset
                        radius: Math.min(4, theme.radius)
                        border.width: 1
                        border.color: hotkeyMouse.containsMouse ? theme.accent : win.line

                        Label {
                            anchors.centerIn: parent
                            text: backend.hasHotkey ? backend.hotkeyText : qsTr("Click to set a shortcut")
                            color: backend.hasHotkey ? win.fg : win.muted
                            font.pixelSize: 13
                        }
                        MouseArea {
                            id: hotkeyMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: win.beginCapture()
                        }
                    }
                    TextButton {
                        text: qsTr("Clear")
                        enabled: backend.hasHotkey
                        onClicked: backend.clearHotkey()
                    }
                }
            }
        }

        Label {
            Layout.fillWidth: true
            visible: !backend.hyprAvailable
            text: qsTr("Global shortcuts need Hyprland. The Start button still works.")
            color: win.muted
            font.pixelSize: 11
            wrapMode: Text.WordWrap
            horizontalAlignment: Text.AlignHCenter
        }

        Item { Layout.fillHeight: true }

        Label {
            Layout.fillWidth: true
            text: qsTr("Space start · Q quit · ? help")
            color: win.muted
            font.pixelSize: 11
            horizontalAlignment: Text.AlignHCenter
        }
    }

    // Dimmed prompt while waiting for the new shortcut.
    Rectangle {
        anchors.fill: parent
        visible: win.capturing
        color: "#e60e0e10"
        z: 20
        focus: visible

        onVisibleChanged: if (visible) forceActiveFocus()

        Keys.onPressed: (event) => win.handleCaptureKey(event)

        MouseArea {
            anchors.fill: parent
            onClicked: {
                win.capturing = false
                backend.clearError()
            }
        }

        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width - 96
            spacing: 14

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Press a key combination")
                color: win.fg
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: backend.error.length > 0 ? backend.error
                                                : qsTr("Hold Ctrl, Alt, or Super and press a key.")
                color: backend.error.length > 0 ? "#ffb4b4" : win.muted
                font.pixelSize: 13
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Esc cancels")
                color: win.muted
                font.pixelSize: 11
            }
        }
    }

    // Shortcut reference.
    Rectangle {
        anchors.fill: parent
        visible: win.helpVisible
        color: "#ee0e0e10"
        z: 30
        focus: visible

        onVisibleChanged: if (visible) forceActiveFocus()

        Keys.onPressed: (event) => {
            if (event.key === Qt.Key_Escape || event.key === Qt.Key_Question || event.key === Qt.Key_Slash)
                win.helpVisible = false
            event.accepted = true
        }

        MouseArea {
            anchors.fill: parent
            onClicked: win.helpVisible = false
        }

        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width - 96
            spacing: 12

            Label {
                text: qsTr("Keyboard shortcuts")
                color: win.fg
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 16
                Label { text: qsTr("Space"); color: theme.accent; font.pixelSize: 13; Layout.preferredWidth: 70 }
                Label { text: qsTr("Start or stop"); color: win.fg; font.pixelSize: 13 }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 16
                Label { text: qsTr("Q"); color: theme.accent; font.pixelSize: 13; Layout.preferredWidth: 70 }
                Label { text: qsTr("Quit"); color: win.fg; font.pixelSize: 13 }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 16
                Label { text: "?"; color: theme.accent; font.pixelSize: 13; Layout.preferredWidth: 70 }
                Label { text: qsTr("Show this help"); color: win.fg; font.pixelSize: 13 }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 16
                Label { text: qsTr("Esc"); color: theme.accent; font.pixelSize: 13; Layout.preferredWidth: 70 }
                Label { text: qsTr("Close help"); color: win.fg; font.pixelSize: 13 }
            }
            Label {
                Layout.fillWidth: true
                Layout.topMargin: 8
                text: qsTr("Click the Hotkey field to bind a shortcut that works from any app.")
                color: win.muted
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
        }
    }
}
