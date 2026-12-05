import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 410
    height: 680
    minimumWidth: 390
    minimumHeight: 520
    visible: true
    flags: Qt.Tool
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
    property int captureIndex: -1
    property string captureKind: "shortcut"
    property bool helpVisible: false
    property bool fieldFocused: intervalField.activeFocus || jitterField.activeFocus
                                || limitField.activeFocus || delayField.activeFocus
                                || keyIntervalField.activeFocus
                                || xField.activeFocus || yField.activeFocus
    readonly property bool keyMode: backend.mode === "key"
    readonly property bool busy: backend.clicking || backend.starting || backend.keying
    readonly property bool waitingForKey: backend.keying && !backend.soberFocused

    function beginCapture(index, kind) {
        captureIndex = index
        captureKind = kind
        backend.clearError()
        backend.beginKeyCapture()
        capturing = true
    }

    function finishCapture() {
        capturing = false
        captureIndex = -1
        backend.endKeyCapture()
    }

    function cancelCapture() {
        const wasCapturing = capturing
        capturing = false
        captureIndex = -1
        if (wasCapturing)
            backend.endKeyCapture()
        backend.clearError()
    }

    function assignCaptureKey(key) {
        const accepted = captureKind === "autokey"
                         ? backend.setAutoKey(captureIndex, key)
                         : backend.setBindingKey(captureIndex, key)
        if (accepted)
            finishCapture()
    }

    function assignEscape() {
        assignCaptureKey(Qt.Key_Escape)
    }

    function handleCaptureKey(event) {
        if (event.isAutoRepeat) {
            event.accepted = true
            return
        }
        if (event.key === Qt.Key_Escape) {
            cancelCapture()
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
        assignCaptureKey(event.key)
        event.accepted = true
    }

    component NumberField: TextField {
        id: field
        signal committed(int amount)

        property int value: 0
        property int from: 0
        property int to: 60000

        implicitWidth: 56
        implicitHeight: 30
        leftPadding: 6
        rightPadding: 6
        horizontalAlignment: TextInput.AlignRight
        selectByMouse: true
        color: win.fg
        font.pixelSize: 12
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
        implicitHeight: 30
        padding: 5
        background: Rectangle {
            radius: Math.min(4, theme.radius)
            color: control.checked ? theme.accent : "transparent"
            border.width: 1
            border.color: control.checked ? theme.accent : win.line
        }
        contentItem: Text {
            text: control.text
            color: control.checked ? theme.accentForeground : "#c9c9d1"
            font.pixelSize: 11
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    component TextButton: Button {
        id: control
        flat: true
        focusPolicy: Qt.NoFocus
        implicitHeight: 26
        padding: 5
        property int fontSize: 11
        contentItem: Text {
            text: control.text
            color: control.enabled ? win.muted : "#55555c"
            font.pixelSize: control.fontSize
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
                 && !backend.spaceKeyBound
        onActivated: backend.toggle()
    }
    Shortcut {
        sequence: "Q"
        context: Qt.ApplicationShortcut
        enabled: !win.capturing && !win.fieldFocused && !backend.quitKeyBound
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
            win.cancelCapture()
            win.helpVisible = false
        }
    }

    // The window is often tiled smaller than its preferred height, so let the
    // whole page scroll rather than clip the footer and the settings card.
    Flickable {
        id: page
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.margins: 10
        contentWidth: width
        contentHeight: Math.max(height, pageContent.implicitHeight)
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        ColumnLayout {
            id: pageContent
            x: (page.width - width) / 2
            y: 0
            width: Math.min(page.width - 20, 600)
            spacing: 8

            RowLayout {
                Layout.fillWidth: true

                Label {
                    text: qsTr("Clicker")
                    color: win.fg
                    font.pixelSize: 18
                    font.weight: Font.DemiBold
                }
                Item { Layout.fillWidth: true }

                Rectangle {
                    implicitWidth: statusRow.implicitWidth + 18
                    implicitHeight: 22
                    radius: Math.min(4, theme.radius)
                    color: (backend.clicking || (backend.keying && backend.soberFocused)) ? "#17251a"
                           : (backend.starting || backend.keying) ? "#2a2412" : win.surface
                    border.width: 1
                    border.color: (backend.clicking || (backend.keying && backend.soberFocused)) ? "#3f8f4f"
                                  : (backend.starting || backend.keying) ? "#8a7420" : win.line

                    RowLayout {
                        id: statusRow
                        anchors.centerIn: parent
                        spacing: 6

                        Rectangle {
                            width: 6
                            height: 6
                            radius: 3
                            color: (backend.clicking || (backend.keying && backend.soberFocused)) ? "#5bd66f"
                                   : (backend.starting || backend.keying) ? theme.accent : win.muted
                        }
                        Label {
                            text: backend.mode === "clicker"
                                  ? (backend.clicking ? qsTr("Running")
                                     : backend.starting ? qsTr("Starting in %1").arg(backend.countdown)
                                                        : qsTr("Idle"))
                                  : (backend.keying ? (backend.soberFocused ? qsTr("Running")
                                                                            : qsTr("Waiting for Sober"))
                                                    : qsTr("Idle"))
                            color: (backend.clicking || (backend.keying && backend.soberFocused)) ? "#8fe39a"
                                   : (backend.starting || backend.keying) ? theme.accent : win.muted
                            font.pixelSize: 11
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                visible: backend.error.length > 0
                implicitHeight: errorLabel.implicitHeight + 18
                color: "#291416"
                radius: Math.min(4, theme.radius)
                border.width: 1
                border.color: "#5a2629"

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 6

                    Label {
                        id: errorLabel
                        text: backend.error
                        color: "#ffb4b4"
                        font.pixelSize: 11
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

            RowLayout {
                Layout.fillWidth: true
                spacing: 8

                ButtonGroup { id: modeGroup }

                ChoiceButton {
                    Layout.fillWidth: true
                    text: qsTr("Auto Clicker")
                    checked: backend.mode === "clicker"
                    ButtonGroup.group: modeGroup
                    onClicked: backend.setMode("clicker")
                }
                ChoiceButton {
                    Layout.fillWidth: true
                    text: qsTr("Auto Key")
                    checked: backend.mode === "key"
                    ButtonGroup.group: modeGroup
                    onClicked: backend.setMode("key")
                }
            }

            Button {
                id: startButton
                Layout.fillWidth: true
                Layout.preferredHeight: 56
                focusPolicy: Qt.NoFocus
                enabled: backend.keying || backend.mode === "clicker"
                         || (backend.autoKeyAvailable && backend.autoKeys.length > 0)
                opacity: enabled ? 1 : 0.55
                onClicked: backend.toggle()

                background: Rectangle {
                    radius: Math.min(6, theme.radius)
                    color: win.busy ? "transparent" : theme.accent
                    border.width: win.busy ? 2 : 0
                    border.color: theme.accent
                }

                contentItem: Item {
                    RowLayout {
                        anchors.centerIn: parent
                        spacing: 10

                        Rectangle {
                            visible: backend.clicking || backend.keying
                            width: 12
                            height: 12
                            radius: 2
                            color: theme.accent
                        }
                        Text {
                            text: backend.busy ? (backend.starting ? qsTr("Cancel") : qsTr("Stop"))
                                               : qsTr("Start")
                            color: win.busy ? theme.accent : theme.accentForeground
                            font.pixelSize: 17
                            font.weight: Font.DemiBold
                        }
                    }
                }
            }

            Label {
                Layout.alignment: Qt.AlignHCenter
                text: backend.mode === "clicker"
                      ? qsTr("%n clicks", "", backend.clicks)
                      : qsTr("%n key presses", "", backend.keyPresses)
                color: (backend.mode === "clicker" ? backend.clicks : backend.keyPresses) > 0
                       ? win.fg : win.muted
                font.pixelSize: 12
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.topMargin: 2
                visible: backend.mode === "clicker"
                implicitHeight: settingsColumn.implicitHeight + 24
                color: win.surface
                radius: Math.min(6, theme.radius)
                border.width: 1
                border.color: win.line

                GridLayout {
                    id: settingsColumn
                    anchors.fill: parent
                    anchors.margins: 12
                    columns: 2
                    rowSpacing: 8
                    columnSpacing: 8

                    Label {
                        text: qsTr("Interval")
                        color: win.muted
                        font.pixelSize: 12
                        Layout.preferredWidth: 68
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
                        Label { text: qsTr("ms"); color: win.muted; font.pixelSize: 11 }
                        Item { Layout.fillWidth: true }
                        Label {
                            text: "±"
                            color: win.muted
                            font.pixelSize: 12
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
                        Label { text: qsTr("ms"); color: win.muted; font.pixelSize: 11 }
                    }

                    Label {
                        text: qsTr("Button")
                        color: win.muted
                        font.pixelSize: 12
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
                        font.pixelSize: 12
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
                            font.pixelSize: 11
                            onToggled: backend.setDoubleClick(checked)
                            contentItem: Text {
                                text: doubleClickBox.text
                                color: win.fg
                                font.pixelSize: 11
                                leftPadding: doubleClickBox.indicator.width + doubleClickBox.spacing
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }

                    Label {
                        text: qsTr("Delay")
                        color: win.muted
                        font.pixelSize: 12
                    }
                    RowLayout {
                        spacing: 6
                        Layout.fillWidth: true

                        NumberField {
                            id: delayField
                            value: backend.delay
                            from: 0
                            to: 60
                            onCommitted: backend.setDelay(amount)
                        }
                        Label { text: qsTr("s"); color: win.muted; font.pixelSize: 11 }
                        Label {
                            text: qsTr("0 = start now")
                            color: win.muted
                            font.pixelSize: 11
                        }
                        Item { Layout.fillWidth: true }
                    }

                    Label {
                        text: qsTr("Position")
                        color: win.muted
                        font.pixelSize: 12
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
                            font.pixelSize: 11
                            onToggled: backend.setFixedPosition(checked)
                            contentItem: Text {
                                text: fixedPositionBox.text
                                color: win.fg
                                font.pixelSize: 11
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
                            text: "⌖"
                            Layout.preferredWidth: 28
                            fontSize: 14
                            enabled: backend.fixedPosition && backend.hyprAvailable
                            ToolTip.visible: hovered
                            ToolTip.text: qsTr("Use current")
                            Accessible.name: qsTr("Use current")
                            onClicked: backend.captureCursor()
                        }
                    }

                }
            }

            Rectangle {
                Layout.fillWidth: true
                visible: backend.mode === "clicker"
                implicitHeight: bindingsColumn.implicitHeight + 24
                color: win.surface
                radius: Math.min(6, theme.radius)
                border.width: 1
                border.color: win.line

                ColumnLayout {
                    id: bindingsColumn
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true

                        Label {
                            text: qsTr("Custom Key Bindings")
                            color: win.fg
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                        Item { Layout.fillWidth: true }
                        Label {
                            text: backend.hotkeysSupported ? backend.hotkeyBackend
                                                           : qsTr("Unavailable")
                            color: win.muted
                            font.pixelSize: 11
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Any of these shortcuts starts or stops clicking.")
                        color: win.muted
                        font.pixelSize: 10
                        wrapMode: Text.WordWrap
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: backend.singleKeyBinding
                        text: qsTr("Single-key shortcuts take over that key everywhere while Clicker is running.")
                        color: "#d9b45a"
                        font.pixelSize: 10
                        wrapMode: Text.WordWrap
                    }

                    Repeater {
                        model: backend.bindings

                        delegate: RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 28
                                color: win.inset
                                radius: Math.min(4, theme.radius)
                                border.width: 1
                                border.color: win.capturing && win.captureKind === "shortcut"
                                              && win.captureIndex === index ? theme.accent : win.line

                                Label {
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.left: parent.left
                                    anchors.leftMargin: 8
                                    text: modelData.set ? modelData.label : qsTr("Not set")
                                    color: modelData.set ? win.fg : win.muted
                                    font.pixelSize: 11
                                }
                            }
                            TextButton {
                                text: qsTr("Set Key")
                                onClicked: win.beginCapture(index, "shortcut")
                            }
                            TextButton {
                                text: qsTr("Remove")
                                onClicked: backend.removeBinding(index)
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: backend.feedback.length > 0
                        text: backend.feedback
                        color: "#8fe39a"
                        font.pixelSize: 10
                    }

                    RowLayout {
                        Layout.fillWidth: true

                        TextButton {
                            text: qsTr("Add Binding")
                            enabled: backend.bindings.length < 3
                            onClicked: {
                                var index = backend.addBinding()
                                if (index >= 0)
                                    win.beginCapture(index, "shortcut")
                            }
                        }
                        Item { Layout.fillWidth: true }
                        TextButton {
                            text: qsTr("Reset to Default")
                            onClicked: backend.resetBindings()
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                visible: backend.mode === "key"
                implicitHeight: autoKeyColumn.implicitHeight + 24
                color: win.surface
                radius: Math.min(6, theme.radius)
                border.width: 1
                border.color: win.line

                ColumnLayout {
                    id: autoKeyColumn
                    anchors.fill: parent
                    anchors.margins: 12
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true

                        Label {
                            text: qsTr("Auto Key")
                            color: win.fg
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                        }
                        Item { Layout.fillWidth: true }
                        Label {
                            text: backend.autoKeyAvailable ? qsTr("Sober only") : qsTr("Unavailable")
                            color: win.muted
                            font.pixelSize: 11
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Presses one key per interval, in order. Only while Sober/Roblox is focused.")
                        color: win.muted
                        font.pixelSize: 10
                        wrapMode: Text.WordWrap
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Label {
                            text: qsTr("Interval")
                            color: win.muted
                            font.pixelSize: 12
                            Layout.preferredWidth: 68
                        }
                        NumberField {
                            id: keyIntervalField
                            value: backend.keyInterval
                            from: 1
                            to: 60000
                            onCommitted: backend.setKeyInterval(amount)
                        }
                        Label { text: qsTr("ms"); color: win.muted; font.pixelSize: 11 }
                        Item { Layout.fillWidth: true }
                    }

                    Label {
                        text: qsTr("Keys")
                        color: win.muted
                        font.pixelSize: 12
                    }

                    Repeater {
                        model: backend.autoKeys

                        delegate: RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 28
                                color: win.inset
                                radius: Math.min(4, theme.radius)
                                border.width: 1
                                border.color: win.capturing && win.captureKind === "autokey"
                                              && win.captureIndex === index ? theme.accent : win.line

                                Label {
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.left: parent.left
                                    anchors.leftMargin: 8
                                    text: modelData.set ? modelData.label : qsTr("Not set")
                                    color: modelData.set ? win.fg : win.muted
                                    font.pixelSize: 11
                                }
                            }
                            TextButton {
                                text: qsTr("Set Key")
                                onClicked: win.beginCapture(index, "autokey")
                            }
                            TextButton {
                                text: qsTr("Remove")
                                onClicked: backend.removeAutoKey(index)
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: backend.feedback.length > 0
                        text: backend.feedback
                        color: "#8fe39a"
                        font.pixelSize: 10
                    }

                    RowLayout {
                        Layout.fillWidth: true

                        TextButton {
                            text: qsTr("Add Key")
                            enabled: backend.autoKeys.length < 3
                            onClicked: {
                                var index = backend.addAutoKey()
                                if (index >= 0)
                                    win.beginCapture(index, "autokey")
                            }
                        }
                        Item { Layout.fillWidth: true }
                        Label {
                            visible: backend.keying && !backend.soberFocused
                            text: qsTr("Waiting for Sober")
                            color: "#d9b45a"
                            font.pixelSize: 10
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: !backend.autoKeyAvailable
                        text: qsTr("Auto Key needs Hyprland or X11 focus detection.")
                        color: "#d9b45a"
                        font.pixelSize: 10
                        wrapMode: Text.WordWrap
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Global hotkeys are paused in Auto Key mode.")
                        color: win.muted
                        font.pixelSize: 10
                        wrapMode: Text.WordWrap
                    }
                }
            }

            Label {
                Layout.fillWidth: true
                visible: backend.mode === "clicker" && !backend.hotkeysSupported
                text: qsTr("Global shortcuts are not available in this session. Use the Start button, or bind clicker --toggle in your desktop's shortcut settings.")
                color: win.muted
                font.pixelSize: 10
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
            }

            Label {
                Layout.fillWidth: true
                text: qsTr("Space start · Q quit · ? help")
                color: win.muted
                font.pixelSize: 10
                horizontalAlignment: Text.AlignHCenter
            }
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
            onClicked: win.cancelCapture()
        }

        ColumnLayout {
            anchors.centerIn: parent
            width: parent.width - 96
            spacing: 14

            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                visible: win.captureIndex >= 0
                text: win.captureKind === "autokey"
                      ? qsTr("Auto Key %1").arg(win.captureIndex + 1)
                      : qsTr("Shortcut %1").arg(win.captureIndex + 1)
                color: theme.accent
                font.pixelSize: 12
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("Press a key")
                color: win.fg
                font.pixelSize: 20
                font.weight: Font.DemiBold
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: backend.error.length > 0 ? backend.error
                      : win.captureKind === "autokey"
                        ? qsTr("Press a single key to auto-press while Sober is focused.")
                        : qsTr("Press a single key. It will be grabbed globally while Clicker runs.")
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
            TextButton {
                Layout.alignment: Qt.AlignHCenter
                text: qsTr("Bind Escape instead")
                enabled: win.captureIndex >= 0
                onClicked: win.assignEscape()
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
                text: qsTr("Use Custom Key Bindings to add up to three shortcuts that work from any app.")
                color: win.muted
                font.pixelSize: 12
                wrapMode: Text.WordWrap
            }
        }
    }
}
