import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 390
    height: 400
    minimumWidth: 360
    minimumHeight: 300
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
    property string profileAction: "create"
    property bool helpVisible: false
    property bool fieldFocused: intervalField.activeFocus || jitterField.activeFocus
                                || limitField.activeFocus || delayField.activeFocus
                                || keyIntervalField.activeFocus
                                || xField.activeFocus || yField.activeFocus
                                || repeatField.activeFocus
    readonly property bool keyMode: backend.mode === "key"
    readonly property bool busy: backend.clicking || backend.starting || backend.keying
                                 || backend.sequencing

    onKeyModeChanged: {
        height = keyMode ? 330 : 400
        backend.resizeFloatingWindow(width, keyMode ? 330 : 400)
    }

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
        const accepted = captureKind === "startStop"
                         ? backend.setStartStopKey(key)
                         : captureKind === "emergency"
                         ? backend.setEmergencyStopKey(key)
                         : captureKind === "autokey"
                         ? backend.setAutoKey(captureIndex, key)
                         : captureKind === "sequencekey"
                         ? backend.setSequenceStepKey(captureIndex, key)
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

        implicitWidth: 50
        implicitHeight: 24
        leftPadding: 4
        rightPadding: 4
        topPadding: 0
        bottomPadding: 0
        verticalAlignment: TextInput.AlignVCenter
        horizontalAlignment: TextInput.AlignRight
        selectByMouse: true
        color: win.fg
        font.pixelSize: 11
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
        implicitHeight: 24
        padding: 4
        background: Rectangle {
            radius: Math.min(4, theme.radius)
            color: control.checked ? theme.accent : "transparent"
            border.width: 1
            border.color: control.checked ? theme.accent : win.line
        }
        contentItem: Text {
            text: control.text
            color: control.checked ? theme.accentForeground : "#c9c9d1"
            font.pixelSize: 10
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    component TextButton: Button {
        id: control
        flat: true
        focusPolicy: Qt.NoFocus
        implicitHeight: 22
        padding: 3
        property int fontSize: 10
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


    component FieldLabel: Label {
        color: win.muted
        font.pixelSize: 10
        verticalAlignment: Text.AlignVCenter
        Layout.preferredWidth: 52
    }

    component IconButton: Button {
        id: control
        flat: true
        focusPolicy: Qt.NoFocus
        implicitWidth: 22
        implicitHeight: 22
        padding: 0
        property string tip: ""

        contentItem: Text {
            text: control.text
            color: control.enabled ? win.muted : "#55555c"
            font.pixelSize: 12
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: Math.min(4, theme.radius)
            color: control.hovered && control.enabled ? "#222226" : "transparent"
        }
        ToolTip.visible: hovered && tip.length > 0
        ToolTip.text: tip
        Accessible.name: tip
    }

    component CompactCheckBox: CheckBox {
        id: control
        focusPolicy: Qt.NoFocus
        padding: 0
        spacing: 4
        font.pixelSize: 10

        contentItem: Text {
            text: control.text
            color: win.fg
            font.pixelSize: 10
            leftPadding: control.indicator.width + control.spacing
            verticalAlignment: Text.AlignVCenter
        }
    }

    component KeyChip: Rectangle {
        property string keyLabel: ""
        property bool assigned: false
        property bool highlighted: false

        Layout.fillWidth: true
        implicitHeight: 22
        color: win.inset
        radius: Math.min(4, theme.radius)
        border.width: 1
        border.color: highlighted ? theme.accent : win.line

        Label {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.leftMargin: 6
            text: parent.assigned ? parent.keyLabel : qsTr("Not set")
            color: parent.assigned ? win.fg : win.muted
            font.pixelSize: 10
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
        anchors.margins: 8
        contentWidth: width
        contentHeight: Math.max(height, pageContent.implicitHeight)
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        ColumnLayout {
            id: pageContent
            x: (page.width - width) / 2
            y: 0
            width: page.width
            spacing: 6

            RowLayout {
                Layout.fillWidth: true
                spacing: 6

                Label {
                    text: qsTr("Clicker")
                    color: win.fg
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                }
                Item { Layout.fillWidth: true }

                RowLayout {
                    spacing: 2

                    ButtonGroup { id: modeGroup }

                    ChoiceButton {
                        text: qsTr("Auto Clicker")
                        checked: backend.mode === "clicker"
                        ButtonGroup.group: modeGroup
                        onClicked: backend.setMode("clicker")
                    }
                    ChoiceButton {
                        text: qsTr("Auto Key")
                        checked: backend.mode === "key"
                        ButtonGroup.group: modeGroup
                        onClicked: backend.setMode("key")
                    }
                    ChoiceButton {
                        text: qsTr("Sequence")
                        checked: backend.mode === "sequence"
                        ButtonGroup.group: modeGroup
                        onClicked: backend.setMode("sequence")
                    }
                }

                IconButton {
                    text: "?"
                    tip: qsTr("Keyboard shortcuts")
                    onClicked: win.helpVisible = !win.helpVisible
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 3
                Label {
                    text: qsTr("Profile")
                    color: win.muted
                    font.pixelSize: 10
                }
                ComboBox {
                    id: profileSelector
                    Layout.fillWidth: true
                    implicitHeight: 25
                    model: backend.profiles
                    currentIndex: Math.max(0, backend.profiles.indexOf(backend.activeProfile))
                    font.pixelSize: 10
                    onActivated: index => backend.selectProfile(model[index])
                }
                IconButton {
                    text: "+"
                    tip: qsTr("Create Profile")
                    onClicked: { win.profileAction = "create"; profileNameField.text = ""; profileDialog.open() }
                }
                IconButton {
                    text: "✎"
                    tip: qsTr("Rename Profile")
                    onClicked: { win.profileAction = "rename"; profileNameField.text = backend.activeProfile; profileDialog.open() }
                }
                IconButton {
                    text: "⧉"
                    tip: qsTr("Duplicate Profile")
                    onClicked: { win.profileAction = "duplicate"; profileNameField.text = backend.activeProfile + " copy"; profileDialog.open() }
                }
                IconButton {
                    text: "−"
                    tip: qsTr("Delete Profile")
                    enabled: backend.profiles.length > 1
                    onClicked: deleteProfileDialog.open()
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: startStopColumn.implicitHeight + 16
                color: win.surface
                radius: Math.min(5, theme.radius)
                border.width: 1
                border.color: win.line

                ColumnLayout {
                    id: startStopColumn
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 4
                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: qsTr("Start/Stop Shortcut")
                            color: win.fg
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                        Item { Layout.fillWidth: true }
                        CompactCheckBox {
                            text: qsTr("Enabled")
                            checked: backend.startStopEnabled
                            onToggled: backend.setStartStopEnabled(checked)
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        KeyChip { keyLabel: backend.startStopShortcut; assigned: true }
                        IconButton {
                            text: "✎"
                            tip: qsTr("Set Start/Stop Key")
                            onClicked: win.beginCapture(-1, "startStop")
                        }
                        IconButton {
                            text: "↺"
                            tip: qsTr("Reset to Default")
                            onClicked: backend.resetStartStopKey()
                        }
                        Item { Layout.fillWidth: true }
                        Label {
                            visible: !backend.startStopSupported
                            text: qsTr("Global shortcuts are not available in this session.")
                            color: "#d9b45a"
                            font.pixelSize: 9
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Toggles the selected mode from any app, including while Clicker is minimized.")
                        color: win.muted
                        font.pixelSize: 9
                        wrapMode: Text.WordWrap
                    }
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Single-key shortcuts take over that key everywhere while Clicker is running.")
                        color: "#d9b45a"
                        font.pixelSize: 9
                        wrapMode: Text.WordWrap
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: emergencyColumn.implicitHeight + 16
                color: win.surface
                radius: Math.min(5, theme.radius)
                border.width: 1
                border.color: win.line

                ColumnLayout {
                    id: emergencyColumn
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 4
                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            text: qsTr("Emergency Stop")
                            color: win.fg
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                        Item { Layout.fillWidth: true }
                        CompactCheckBox {
                            text: qsTr("Enabled")
                            checked: backend.emergencyStopEnabled
                            onToggled: backend.setEmergencyStopEnabled(checked)
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        KeyChip { keyLabel: backend.emergencyStopShortcut; assigned: true }
                        IconButton {
                            text: "✎"
                            tip: qsTr("Set Emergency Stop Key")
                            onClicked: win.beginCapture(-1, "emergency")
                        }
                        IconButton {
                            text: "↺"
                            tip: qsTr("Reset to Default")
                            onClicked: backend.resetEmergencyStopKey()
                        }
                        Item { Layout.fillWidth: true }
                        Label {
                            visible: !backend.emergencyStopSupported
                            text: qsTr("Global shortcut unavailable; use Stop below.")
                            color: "#d9b45a"
                            font.pixelSize: 9
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Stops both automation modes and releases virtual inputs.")
                        color: win.muted
                        font.pixelSize: 9
                        wrapMode: Text.WordWrap
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                implicitHeight: feedbackColumn.implicitHeight + 16
                color: win.surface
                radius: Math.min(5, theme.radius)
                border.width: 1
                border.color: win.line

                ColumnLayout {
                    id: feedbackColumn
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 4

                    Label {
                        text: qsTr("Start/Stop Feedback")
                        color: win.fg
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        CompactCheckBox {
                            text: qsTr("Play a sound")
                            checked: backend.feedbackSound
                            onToggled: backend.setFeedbackSound(checked)
                        }
                        CompactCheckBox {
                            text: qsTr("Show a notification")
                            checked: backend.feedbackNotify
                            onToggled: backend.setFeedbackNotify(checked)
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        text: qsTr("A short sound and/or desktop notification when automation starts or stops, so the shortcut confirms itself from any app.")
                        color: win.muted
                        font.pixelSize: 9
                        wrapMode: Text.WordWrap
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                visible: backend.error.length > 0
                implicitHeight: errorRow.implicitHeight + 10
                color: "#291416"
                radius: Math.min(4, theme.radius)
                border.width: 1
                border.color: "#5a2629"

                RowLayout {
                    id: errorRow
                    anchors.fill: parent
                    anchors.margins: 5
                    spacing: 4

                    Label {
                        text: backend.error
                        color: "#ffb4b4"
                        font.pixelSize: 10
                        wrapMode: Text.WordWrap
                        Layout.fillWidth: true
                    }
                    IconButton {
                        text: "×"
                        tip: qsTr("Dismiss")
                        onClicked: backend.clearError()
                    }
                }
            }

            Button {
                id: startButton
                Layout.fillWidth: true
                Layout.preferredHeight: 44
                focusPolicy: Qt.NoFocus
                enabled: backend.keying || backend.sequencing || backend.mode === "clicker"
                         || (backend.mode === "sequence" && backend.sequenceSteps.length > 0)
                         || (backend.autoKeyAvailable && backend.autoKeys.length > 0)
                opacity: enabled ? 1 : 0.55
                onClicked: backend.toggle()

                background: Rectangle {
                    radius: Math.min(5, theme.radius)
                    color: win.busy ? "transparent" : theme.accent
                    border.width: win.busy ? 2 : 0
                    border.color: theme.accent
                }

                contentItem: Text {
                    text: win.busy ? (backend.starting ? qsTr("Cancel") : qsTr("Stop")) : qsTr("Start")
                    color: win.busy ? theme.accent : theme.accentForeground
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                }
            }

            RowLayout {
                Layout.alignment: Qt.AlignHCenter
                spacing: 4

                Label {
                    text: backend.mode === "clicker"
                          ? (backend.clicking ? qsTr("Running")
                             : backend.starting ? qsTr("Starting in %1").arg(backend.countdown)
                                                : qsTr("Idle"))
                          : backend.mode === "sequence"
                          ? (backend.sequencing ? qsTr("Running")
                             : backend.starting ? qsTr("Starting in %1").arg(backend.countdown)
                                                : qsTr("Idle"))
                          : (backend.keying ? (backend.soberFocused ? qsTr("Running")
                                                                    : qsTr("Waiting for Sober"))
                                            : qsTr("Idle"))
                    color: (backend.clicking || backend.sequencing
                            || (backend.keying && backend.soberFocused)) ? "#8fe39a"
                           : (backend.starting || backend.keying) ? theme.accent : win.muted
                    font.pixelSize: 10
                }
                Label {
                    text: "·"
                    color: win.muted
                    font.pixelSize: 10
                }
                Label {
                    text: backend.mode === "clicker"
                          ? qsTr("%n clicks", "", backend.clicks)
                          : backend.mode === "sequence"
                          ? qsTr("%n steps run", "", backend.sequenceActions)
                          : qsTr("%n key presses", "", backend.keyPresses)
                    color: (backend.mode === "clicker" ? backend.clicks
                            : backend.mode === "sequence" ? backend.sequenceActions
                                                          : backend.keyPresses) > 0
                           ? win.fg : win.muted
                    font.pixelSize: 10
                }
            }

            Rectangle {
                Layout.fillWidth: true
                visible: backend.mode === "clicker"
                implicitHeight: clickGrid.implicitHeight + 16
                color: win.surface
                radius: Math.min(5, theme.radius)
                border.width: 1
                border.color: win.line

                GridLayout {
                    id: clickGrid
                    anchors.fill: parent
                    anchors.margins: 8
                    columns: 2
                    rowSpacing: 5
                    columnSpacing: 6

                    FieldLabel { text: qsTr("Interval") }
                    RowLayout {
                        spacing: 4
                        Layout.fillWidth: true

                        NumberField {
                            id: intervalField
                            value: backend.interval
                            from: 1
                            to: 60000
                            onCommitted: backend.setInterval(amount)
                        }
                        Label { text: qsTr("ms"); color: win.muted; font.pixelSize: 10 }
                        Item { Layout.fillWidth: true }
                        Label {
                            text: "±"
                            color: win.muted
                            font.pixelSize: 10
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
                        Label { text: qsTr("ms"); color: win.muted; font.pixelSize: 10 }
                    }

                    FieldLabel { text: qsTr("Button") }
                    RowLayout {
                        spacing: 4
                        Layout.fillWidth: true

                        ComboBox {
                            id: mouseButtonBox
                            Layout.preferredWidth: 84
                            Layout.preferredHeight: 24
                            font.pixelSize: 10
                            model: [qsTr("Left"), qsTr("Right"), qsTr("Middle")]
                            currentIndex: backend.button === "left" ? 0
                                          : backend.button === "right" ? 1 : 2
                            onActivated: backend.setButton(index === 0 ? "left"
                                                                       : index === 1 ? "right" : "middle")

                            background: Rectangle {
                                color: win.inset
                                radius: Math.min(4, theme.radius)
                                border.width: 1
                                border.color: mouseButtonBox.activeFocus ? theme.accent : win.line
                            }
                            contentItem: Text {
                                leftPadding: 6
                                rightPadding: 16
                                text: mouseButtonBox.displayText
                                color: win.fg
                                font.pixelSize: 10
                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideRight
                            }
                            indicator: Text {
                                x: mouseButtonBox.width - width - 6
                                y: (mouseButtonBox.height - height) / 2
                                text: "▾"
                                color: win.muted
                                font.pixelSize: 9
                            }
                        }
                        Item { Layout.fillWidth: true }
                        CompactCheckBox {
                            id: doubleClickBox
                            text: qsTr("Double click")
                            checked: backend.doubleClick
                            onToggled: backend.setDoubleClick(checked)
                        }
                    }

                    FieldLabel { text: qsTr("Limit") }
                    RowLayout {
                        spacing: 4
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
                            font.pixelSize: 9
                        }
                        Item { Layout.fillWidth: true }
                        Label {
                            text: qsTr("Delay")
                            color: win.muted
                            font.pixelSize: 10
                        }
                        NumberField {
                            id: delayField
                            value: backend.delay
                            from: 0
                            to: 60
                            onCommitted: backend.setDelay(amount)
                        }
                        Label { text: qsTr("s"); color: win.muted; font.pixelSize: 10 }
                    }

                    FieldLabel { text: qsTr("Position") }
                    RowLayout {
                        spacing: 4
                        Layout.fillWidth: true

                        CompactCheckBox {
                            id: fixedPositionBox
                            text: qsTr("Fixed")
                            checked: backend.fixedPosition
                            onToggled: backend.setFixedPosition(checked)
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
                        IconButton {
                            text: "⌖"
                            tip: qsTr("Use current")
                            enabled: backend.fixedPosition && backend.hyprAvailable
                            onClicked: backend.captureCursor()
                        }
                    }

                    FieldLabel { text: qsTr("Target") }
                    ComboBox {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 24
                        font.pixelSize: 10
                        model: [qsTr("Any Application"), qsTr("Sober Only")]
                        currentIndex: backend.clickTarget === "sober" ? 1 : 0
                        onActivated: backend.setClickTarget(index === 1 ? "sober" : "any")
                    }
                    Label {
                        Layout.columnSpan: 2
                        Layout.fillWidth: true
                        visible: backend.clickTarget === "sober" && !backend.autoKeyAvailable
                        text: qsTr("Sober-only clicking is paused because focus detection is unavailable.")
                        color: "#d9b45a"
                        font.pixelSize: 9
                        wrapMode: Text.WordWrap
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                visible: backend.mode === "clicker"
                implicitHeight: shortcutsColumn.implicitHeight + 16
                color: win.surface
                radius: Math.min(5, theme.radius)
                border.width: 1
                border.color: win.line

                ColumnLayout {
                    id: shortcutsColumn
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 4

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Label {
                            text: qsTr("Shortcuts")
                            color: win.fg
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                        Item { Layout.fillWidth: true }
                        IconButton {
                            text: "+"
                            tip: qsTr("Add Binding")
                            enabled: backend.bindings.length < 3
                            onClicked: {
                                var index = backend.addBinding()
                                if (index >= 0)
                                    win.beginCapture(index, "shortcut")
                            }
                        }
                        IconButton {
                            text: "↺"
                            tip: qsTr("Reset to Default")
                            onClicked: backend.resetBindings()
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: backend.bindings.length > 0
                        text: qsTr("Single-key shortcuts take over that key everywhere while Clicker is running.")
                        color: "#d9b45a"
                        font.pixelSize: 9
                        wrapMode: Text.WordWrap
                    }

                    Repeater {
                        model: backend.bindings

                        delegate: RowLayout {
                            Layout.fillWidth: true
                            spacing: 4

                            KeyChip {
                                keyLabel: modelData.label
                                assigned: modelData.set
                                highlighted: win.capturing && win.captureKind === "shortcut"
                                             && win.captureIndex === index
                            }
                            IconButton {
                                text: "✎"
                                tip: qsTr("Set Key")
                                onClicked: win.beginCapture(index, "shortcut")
                            }
                            IconButton {
                                text: "×"
                                tip: qsTr("Remove")
                                onClicked: backend.removeBinding(index)
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: backend.feedback.length > 0
                        text: backend.feedback
                        color: "#8fe39a"
                        font.pixelSize: 9
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: !backend.hotkeysSupported
                        text: qsTr("Global shortcuts are not available in this session.")
                        color: "#d9b45a"
                        font.pixelSize: 9
                        wrapMode: Text.WordWrap
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                visible: backend.mode === "sequence"
                implicitHeight: sequenceColumn.implicitHeight + 16
                color: win.surface
                radius: Math.min(5, theme.radius)
                border.width: 1
                border.color: win.line

                ColumnLayout {
                    id: sequenceColumn
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 4

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Label {
                            text: qsTr("Click Sequence")
                            color: win.fg
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                        Item { Layout.fillWidth: true }
                        IconButton {
                            text: "+"
                            tip: qsTr("Add Step")
                            enabled: backend.sequenceSteps.length < 50
                            onClicked: backend.addSequenceStep()
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        FieldLabel { text: qsTr("Repeat") }
                        NumberField {
                            id: repeatField
                            value: backend.sequenceRepeat
                            from: 0
                            to: 1000000
                            onCommitted: backend.setSequenceRepeat(amount)
                        }
                        Label {
                            text: qsTr("0 = forever")
                            color: win.muted
                            font.pixelSize: 9
                        }
                        Item { Layout.fillWidth: true }
                    }

                    Repeater {
                        model: backend.sequenceSteps

                        delegate: ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 3

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 4

                                Label {
                                    text: (index + 1).toString()
                                    color: win.muted
                                    font.pixelSize: 10
                                    Layout.preferredWidth: 14
                                }
                                ComboBox {
                                    Layout.preferredWidth: 76
                                    Layout.preferredHeight: 24
                                    font.pixelSize: 10
                                    model: [qsTr("Click"), qsTr("Key"), qsTr("Wait")]
                                    currentIndex: modelData.type === "key" ? 1
                                                  : modelData.type === "wait" ? 2 : 0
                                    onActivated: typeIndex => backend.setSequenceStepType(index, ["click", "key", "wait"][typeIndex])
                                }
                                Item { Layout.fillWidth: true }
                                IconButton {
                                    text: "↑"
                                    tip: qsTr("Move Up")
                                    enabled: index > 0
                                    onClicked: backend.moveSequenceStep(index, -1)
                                }
                                IconButton {
                                    text: "↓"
                                    tip: qsTr("Move Down")
                                    enabled: index < backend.sequenceSteps.length - 1
                                    onClicked: backend.moveSequenceStep(index, 1)
                                }
                                IconButton {
                                    text: "×"
                                    tip: qsTr("Remove Step")
                                    onClicked: backend.removeSequenceStep(index)
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                visible: modelData.type === "click"

                                ComboBox {
                                    Layout.preferredWidth: 84
                                    Layout.preferredHeight: 24
                                    font.pixelSize: 10
                                    model: [qsTr("Left"), qsTr("Right"), qsTr("Middle")]
                                    currentIndex: modelData.button === "left" ? 0
                                                  : modelData.button === "right" ? 1 : 2
                                    onActivated: buttonIndex => backend.setSequenceStepButton(index, ["left", "right", "middle"][buttonIndex])
                                }
                                CompactCheckBox {
                                    text: qsTr("Position")
                                    checked: modelData.hasPosition
                                    onToggled: checked => backend.setSequenceStepPosition(index, modelData.x, modelData.y, checked)
                                }
                                NumberField {
                                    value: modelData.x
                                    from: -100000
                                    to: 100000
                                    enabled: modelData.hasPosition
                                    opacity: modelData.hasPosition ? 1 : 0.45
                                    onCommitted: amount => backend.setSequenceStepPosition(index, amount, modelData.y, modelData.hasPosition)
                                }
                                NumberField {
                                    value: modelData.y
                                    from: -100000
                                    to: 100000
                                    enabled: modelData.hasPosition
                                    opacity: modelData.hasPosition ? 1 : 0.45
                                    onCommitted: amount => backend.setSequenceStepPosition(index, modelData.x, amount, modelData.hasPosition)
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                visible: modelData.type === "key"

                                KeyChip {
                                    keyLabel: modelData.key
                                    assigned: modelData.key.length > 0
                                    highlighted: win.capturing && win.captureKind === "sequencekey"
                                                 && win.captureIndex === index
                                }
                                IconButton {
                                    text: "✎"
                                    tip: qsTr("Set Key")
                                    onClicked: win.beginCapture(index, "sequencekey")
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 4
                                visible: modelData.type === "wait"

                                NumberField {
                                    value: modelData.waitMs
                                    from: 0
                                    to: 60000
                                    onCommitted: amount => backend.setSequenceStepWait(index, amount)
                                }
                                Label { text: qsTr("ms"); color: win.muted; font.pixelSize: 10 }
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: backend.sequenceSteps.length === 0
                        text: qsTr("Use + to add a step.")
                        color: win.muted
                        font.pixelSize: 9
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Steps run in order, then the whole sequence repeats. Position moves need Hyprland; elsewhere a click lands at the cursor.")
                        color: win.muted
                        font.pixelSize: 9
                        wrapMode: Text.WordWrap
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: backend.feedback.length > 0
                        text: backend.feedback
                        color: "#8fe39a"
                        font.pixelSize: 9
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Custom shortcuts are paused in Sequence mode; Start/Stop and Emergency Stop still work.")
                        color: win.muted
                        font.pixelSize: 9
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                visible: backend.mode === "key"
                implicitHeight: autoKeyColumn.implicitHeight + 16
                color: win.surface
                radius: Math.min(5, theme.radius)
                border.width: 1
                border.color: win.line

                ColumnLayout {
                    id: autoKeyColumn
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 4

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Label {
                            text: qsTr("Auto Key")
                            color: win.fg
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }
                        Label {
                            text: backend.autoKeyAvailable ? qsTr("Sober only") : qsTr("Unavailable")
                            color: win.muted
                            font.pixelSize: 9
                        }
                        Item { Layout.fillWidth: true }
                        IconButton {
                            text: "+"
                            tip: qsTr("Add Key")
                            enabled: backend.autoKeys.length < 3
                            onClicked: {
                                var index = backend.addAutoKey()
                                if (index >= 0)
                                    win.beginCapture(index, "autokey")
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        FieldLabel { text: qsTr("Interval") }
                        NumberField {
                            id: keyIntervalField
                            value: backend.keyInterval
                            from: 1
                            to: 60000
                            onCommitted: backend.setKeyInterval(amount)
                        }
                        Label { text: qsTr("ms"); color: win.muted; font.pixelSize: 10 }
                        Item { Layout.fillWidth: true }
                    }

                    Repeater {
                        model: backend.autoKeys

                        delegate: RowLayout {
                            Layout.fillWidth: true
                            spacing: 4

                            KeyChip {
                                keyLabel: modelData.label
                                assigned: modelData.set
                                highlighted: win.capturing && win.captureKind === "autokey"
                                             && win.captureIndex === index
                            }
                            IconButton {
                                text: "✎"
                                tip: qsTr("Set Key")
                                onClicked: win.beginCapture(index, "autokey")
                            }
                            IconButton {
                                text: "×"
                                tip: qsTr("Remove")
                                onClicked: backend.removeAutoKey(index)
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: backend.autoKeys.length === 0
                        text: qsTr("Use + to add a key.")
                        color: win.muted
                        font.pixelSize: 9
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("One key per interval, only while Sober is focused.")
                        color: win.muted
                        font.pixelSize: 9
                        wrapMode: Text.WordWrap
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: !backend.autoKeyAvailable
                        text: qsTr("Auto Key needs Hyprland or X11 focus detection.")
                        color: "#d9b45a"
                        font.pixelSize: 9
                        wrapMode: Text.WordWrap
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: backend.feedback.length > 0
                        text: backend.feedback
                        color: "#8fe39a"
                        font.pixelSize: 9
                    }

                    Label {
                        Layout.fillWidth: true
                        text: qsTr("Custom shortcuts are paused in Auto Key mode; Start/Stop and Emergency Stop still work.")
                        color: win.muted
                        font.pixelSize: 9
                    }
                }
            }

        }
    }

    Dialog {
        id: profileDialog
        title: win.profileAction === "create" ? qsTr("Create Profile")
              : win.profileAction === "rename" ? qsTr("Rename Profile") : qsTr("Duplicate Profile")
        modal: true
        standardButtons: Dialog.Ok | Dialog.Cancel
        width: Math.min(300, win.width - 32)
        anchors.centerIn: parent
        onAccepted: {
            if (win.profileAction === "create") backend.createProfile(profileNameField.text)
            else if (win.profileAction === "rename") backend.renameProfile(profileNameField.text)
            else backend.duplicateProfile(profileNameField.text)
        }
        TextField {
            id: profileNameField
            placeholderText: qsTr("Profile name")
            maximumLength: 40
            width: parent.width
        }
    }

    Dialog {
        id: deleteProfileDialog
        title: qsTr("Delete Profile")
        modal: true
        standardButtons: Dialog.Yes | Dialog.No
        width: Math.min(300, win.width - 32)
        anchors.centerIn: parent
        onAccepted: backend.deleteProfile(backend.activeProfile)
        Label { text: qsTr("Delete the active profile?"); color: win.fg }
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
                visible: win.captureIndex >= 0 || win.captureKind === "startStop"
                         || win.captureKind === "emergency"
                text: win.captureKind === "startStop"
                      ? qsTr("Start/Stop Shortcut")
                      : win.captureKind === "emergency"
                      ? qsTr("Emergency Stop")
                      : win.captureKind === "autokey"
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
                      : win.captureKind === "startStop"
                        ? qsTr("Press a single key to start or stop the selected mode from any app.")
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
                enabled: win.captureIndex >= 0 || win.captureKind === "startStop"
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
            }        }
    }
}
