import QtQuick
import QtQuick.Shapes
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 780
    height: 540
    minimumWidth: 680
    minimumHeight: 420
    visible: true
    flags: Qt.Tool
    title: qsTr("Clicker")
    color: "#0a0b0e"

    Material.theme: Material.Dark
    Material.accent: theme.accent

    // Soft-glass tokens: translucent white surfaces layered over a dark
    // gradient, hairline white borders, and the desktop accent (muted
    // blue-gray under Omarchy themes) reserved for the primary action.
    readonly property color accent: theme.accent
    readonly property color surface: Qt.rgba(1, 1, 1, 0.055)
    readonly property color raised: Qt.rgba(1, 1, 1, 0.09)
    readonly property color inset: Qt.rgba(0, 0, 0, 0.32)
    readonly property color solidSurface: "#121317"
    readonly property color solidRaised: "#191a1f"
    readonly property color line: Qt.rgba(1, 1, 1, 0.10)
    readonly property color lineStrong: Qt.rgba(1, 1, 1, 0.18)
    readonly property color fg: "#f5f6f8"
    readonly property color muted: "#a7abb5"
    readonly property color faint: "#6f7480"
    readonly property color green: "#4cc38a"
    readonly property color red: "#e5484d"
    readonly property color amber: "#d9b45a"
    readonly property int cardRadius: Math.min(16, Math.max(10, theme.radius > 0 ? theme.radius + 4 : 12))

    property bool capturing: false
    property int captureIndex: -1
    property string captureKind: "shortcut"
    property string profileAction: "create"
    property bool helpVisible: false
    property bool settingsVisible: false
    property bool fieldFocused: intervalField.activeFocus || jitterField.activeFocus
                                || limitField.activeFocus || delayField.activeFocus
                                || keyIntervalField.activeFocus
                                || xField.activeFocus || yField.activeFocus
                                || repeatField.activeFocus

    readonly property var countValue: backend.mode === "clicker" ? backend.clicks
                                      : backend.mode === "sequence" ? backend.sequenceActions
                                                                  : backend.keyPresses
    readonly property string countCaption: backend.mode === "clicker" ? qsTr("clicks")
                                           : backend.mode === "sequence" ? qsTr("steps run")
                                                                       : qsTr("key presses")
    readonly property string statusKind: backend.starting ? "starting"
                                         : (backend.clicking || backend.sequencing
                                            || (backend.keying && backend.soberFocused)) ? "running"
                                         : backend.keying ? "waiting" : "idle"
    readonly property string statusText: backend.starting
                                         ? qsTr("Starting in %1").arg(backend.countdown)
                                         : backend.mode === "key"
                                           ? (backend.keying
                                              ? (backend.soberFocused ? qsTr("Running")
                                                                      : qsTr("Waiting for Sober"))
                                              : qsTr("Idle"))
                                           : (backend.clicking || backend.sequencing) ? qsTr("Running")
                                                                                       : qsTr("Idle")
    readonly property color statusColor: statusKind === "running" ? green
                                         : statusKind === "waiting" ? amber
                                         : statusKind === "starting" ? theme.accent : faint
    readonly property bool showLimit: backend.limit > 0
                                      && (backend.mode === "clicker" || backend.mode === "sequence")
    readonly property real limitFrac: showLimit ? Math.min(1, countValue / backend.limit) : 0
    readonly property real countdownFrac: backend.starting && backend.delay > 0
                                          ? Math.max(0, Math.min(1, (backend.delay - backend.countdown) / backend.delay))
                                          : 0
    readonly property bool canStart: backend.keying || backend.sequencing || backend.mode === "clicker"
                                     || (backend.mode === "sequence" && backend.sequenceSteps.length > 0)
                                     || (backend.autoKeyAvailable && backend.autoKeys.length > 0)
    // The one primary action: Start when idle, Stop while anything runs,
    // Cancel during the countdown. Space and the global shortcut toggle it too.
    readonly property bool busy: backend.running
    readonly property string summaryText: backend.mode === "clicker"
                                          ? backend.interval + " " + qsTr("ms") + " · "
                                            + (backend.button === "left" ? qsTr("Left")
                                               : backend.button === "right" ? qsTr("Right") : qsTr("Middle"))
                                            + (backend.doubleClick ? " ×2" : "")
                                          : backend.mode === "key"
                                          ? backend.keyInterval + " " + qsTr("ms") + " · "
                                            + (backend.autoKeyAvailable ? qsTr("Sober only") : qsTr("Unavailable"))
                                          : qsTr("Click Sequence") + " · " + backend.sequenceSteps.length

    property real lastPulse: 0

    function pulseCounter() {
        const now = Date.now()
        if (now - lastPulse > 180) {
            lastPulse = now
            counterPulse.restart()
        }
    }

    function rateText(ms) {
        if (ms <= 0)
            return ""
        const rate = 1000 / ms
        return (rate >= 10 ? Math.round(rate).toString() : rate.toFixed(1)) + "/s"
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

    Connections {
        target: backend
        function onClicksChanged() { win.pulseCounter() }
        function onKeyPressesChanged() { win.pulseCounter() }
        function onSequenceActionsChanged() { win.pulseCounter() }
    }

    // --- Shared components -------------------------------------------------

    component NumberField: TextField {
        id: field
        signal committed(int amount)

        property int value: 0
        property int from: 0
        property int to: 60000

        implicitWidth: 58
        implicitHeight: 28
        leftPadding: 8
        rightPadding: 8
        topPadding: 0
        bottomPadding: 0
        verticalAlignment: TextInput.AlignVCenter
        horizontalAlignment: TextInput.AlignRight
        selectByMouse: true
        color: win.fg
        font.pixelSize: 12
        text: value
        validator: IntValidator { bottom: field.from; top: field.to }

        background: Rectangle {
            color: win.inset
            radius: 6
            border.width: 1
            border.color: field.activeFocus ? theme.accent : (field.hovered ? win.lineStrong : win.line)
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

    component IconButton: Button {
        id: control
        flat: true
        focusPolicy: Qt.NoFocus
        implicitWidth: 26
        implicitHeight: 26
        padding: 0
        property string tip: ""
        scale: pressed && enabled ? 0.92 : 1.0

        Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

        contentItem: Text {
            text: control.text
            color: control.enabled ? (control.hovered ? win.fg : win.muted) : win.faint
            font.pixelSize: 13
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            Behavior on color { ColorAnimation { duration: 100 } }
        }
        background: Rectangle {
            radius: 7
            color: control.pressed && control.enabled ? win.inset
                 : (control.hovered && control.enabled ? win.raised : "transparent")
            border.width: 1
            border.color: control.hovered && control.enabled ? win.line : "transparent"
        }
        ToolTip.visible: hovered && tip.length > 0 && enabled
        ToolTip.text: tip
        Accessible.name: tip
    }

    component TextButton: Button {
        id: control
        flat: true
        focusPolicy: Qt.NoFocus
        implicitHeight: 26
        leftPadding: 8
        rightPadding: 8
        topPadding: 0
        bottomPadding: 0
        property int fontSize: 11
        scale: pressed && enabled ? 0.97 : 1.0

        Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

        contentItem: Text {
            text: control.text
            color: control.enabled ? (control.hovered ? win.fg : win.muted) : win.faint
            font.pixelSize: control.fontSize
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 7
            color: control.hovered && control.enabled ? win.raised : "transparent"
        }
    }

    component AddButton: Button {
        id: control
        focusPolicy: Qt.NoFocus
        implicitHeight: 30
        padding: 0
        scale: pressed && enabled ? 0.985 : 1.0

        Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

        background: Rectangle {
            radius: 7
            color: control.hovered && control.enabled ? win.raised : "transparent"
            border.width: 1
            border.color: control.enabled ? win.lineStrong : win.line
        }
        contentItem: Text {
            text: control.text
            color: control.enabled ? win.muted : win.faint
            font.pixelSize: 11
            font.weight: Font.DemiBold
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    // A switch driven by a binding: `checked` reflects the backend value and
    // `clicked` asks it to flip, so the visual state never diverges.
    component Toggle: Item {
        id: control
        property bool checked: false
        signal clicked

        implicitWidth: 30
        implicitHeight: 18

        Rectangle {
            anchors.fill: parent
            radius: 9
            color: control.checked ? theme.accent : (area.containsMouse ? Qt.rgba(1, 1, 1, 0.14) : Qt.rgba(1, 1, 1, 0.10))
            border.width: 1
            border.color: control.checked ? theme.accent : win.lineStrong
            Behavior on color { ColorAnimation { duration: 130 } }
        }
        Rectangle {
            width: 14
            height: 14
            radius: 7
            y: 2
            x: control.checked ? control.width - 16 : 2
            color: control.checked ? theme.accentForeground : win.muted
            Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
        }
        MouseArea {
            id: area
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: control.clicked()
        }
    }

    component KeyCap: Rectangle {
        id: cap
        property string capText: ""
        implicitWidth: Math.max(22, capLabel.implicitWidth + 12)
        implicitHeight: 20
        radius: 5
        color: win.raised
        border.width: 1
        border.color: win.lineStrong

        Label {
            id: capLabel
            anchors.centerIn: parent
            text: cap.capText
            color: win.fg
            font.pixelSize: 10
            font.weight: Font.DemiBold
        }
    }

    component KeyChip: Rectangle {
        id: chip
        property string keyLabel: ""
        property bool assigned: false
        property bool highlighted: false

        Layout.fillWidth: true
        implicitHeight: 28
        color: win.inset
        radius: 6
        border.width: 1
        border.color: highlighted ? theme.accent : win.line

        Label {
            anchors.centerIn: parent
            text: chip.assigned ? chip.keyLabel : qsTr("Not set")
            color: chip.assigned ? win.fg : win.faint
            font.pixelSize: 11
            font.weight: Font.DemiBold
        }
        Rectangle {
            id: pulseRing
            anchors.fill: parent
            radius: parent.radius
            color: "transparent"
            border.width: 1
            border.color: theme.accent
            visible: chip.highlighted
            opacity: 0
        }
        SequentialAnimation {
            running: chip.highlighted
            loops: Animation.Infinite
            NumberAnimation { target: pulseRing; property: "opacity"; from: 0.25; to: 0.9; duration: 600; easing.type: Easing.OutCubic }
            NumberAnimation { target: pulseRing; property: "opacity"; from: 0.9; to: 0.25; duration: 600; easing.type: Easing.InOutQuad }
        }
    }

    component Badge: Rectangle {
        id: badge
        property string badgeText: ""
        implicitWidth: badgeLabel.implicitWidth + 14
        implicitHeight: 18
        radius: 9
        color: win.inset
        border.width: 1
        border.color: win.line

        Label {
            id: badgeLabel
            anchors.centerIn: parent
            text: badge.badgeText
            color: win.muted
            font.pixelSize: 9
            font.weight: Font.DemiBold
        }
    }

    component Card: Rectangle {
        id: card
        default property alias content: cardCol.data
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        implicitHeight: cardCol.implicitHeight + 28
        color: win.surface
        radius: win.cardRadius
        border.width: 1
        border.color: win.line

        ColumnLayout {
            id: cardCol
            anchors.fill: parent
            anchors.margins: 14
            spacing: 8
        }
    }

    component Divider: Rectangle {
        Layout.fillWidth: true
        implicitHeight: 1
        color: win.line
    }

    component RowLabel: Label {
        color: win.muted
        font.pixelSize: 12
        verticalAlignment: Text.AlignVCenter
        Layout.preferredWidth: 88
    }

    component Segmented: Rectangle {
        id: seg
        property var options: []
        property int currentIndex: 0
        signal activated(int index)

        implicitHeight: 32
        color: win.inset
        radius: 9
        border.width: 1
        border.color: win.line

        readonly property real segWidth: options.length > 0 ? (width - 6) / options.length : 0

        Rectangle {
            radius: 6
            color: win.raised
            border.width: 1
            border.color: win.lineStrong
            width: seg.options.length > 0 ? seg.segWidth : 0
            height: seg.height - 6
            y: 3
            x: 3 + seg.segWidth * seg.currentIndex

            Behavior on x { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }
            Behavior on width { NumberAnimation { duration: 170; easing.type: Easing.OutCubic } }
        }

        RowLayout {
            anchors.fill: parent
            anchors.margins: 3
            spacing: 0

            Repeater {
                model: seg.options.length

                delegate: Button {
                    id: segButton
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumWidth: 0
                    focusPolicy: Qt.NoFocus
                    flat: true
                    padding: 0
                    property bool isCurrent: index === seg.currentIndex

                    onClicked: seg.activated(index)

                    background: Item {}
                    contentItem: Text {
                        text: seg.options[index]
                        color: segButton.isCurrent ? win.fg : win.muted
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        Behavior on color { ColorAnimation { duration: 140 } }
                    }
                }
            }
        }
    }

    component StyledCombo: ComboBox {
        id: combo
        implicitHeight: 28
        font.pixelSize: 12

        background: Rectangle {
            color: win.inset
            radius: 6
            border.width: 1
            border.color: combo.activeFocus ? theme.accent : (combo.hovered ? win.lineStrong : win.line)
        }
        contentItem: Text {
            leftPadding: 10
            rightPadding: 26
            text: combo.displayText
            color: win.fg
            font.pixelSize: 12
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        indicator: Text {
            x: combo.width - width - 9
            y: (combo.height - height) / 2
            text: "▾"
            color: win.muted
            font.pixelSize: 9
        }
        popup: Popup {
            y: combo.height + 4
            implicitWidth: combo.width
            implicitHeight: Math.min(contentItem.implicitHeight + 4, 196)
            padding: 2

            background: Rectangle {
                color: win.solidRaised
                radius: 8
                border.width: 1
                border.color: win.lineStrong
            }
            contentItem: ListView {
                clip: true
                implicitHeight: contentHeight
                model: combo.popup.visible ? combo.delegateModel : null
                currentIndex: combo.highlightedIndex
                ScrollIndicator.vertical: ScrollIndicator { }
            }
        }
        delegate: ItemDelegate {
            id: comboItem
            required property int index
            required property string modelData
            width: combo.width - 4
            implicitHeight: 30
            contentItem: Text {
                leftPadding: 10
                rightPadding: 8
                text: comboItem.modelData
                color: comboItem.highlighted ? win.fg : win.muted
                font.pixelSize: 12
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            background: Rectangle {
                radius: 5
                color: comboItem.highlighted ? win.raised : "transparent"
            }
            highlighted: combo.highlightedIndex === index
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
        enabled: win.capturing || win.helpVisible || win.settingsVisible
        onActivated: {
            win.cancelCapture()
            win.helpVisible = false
            win.settingsVisible = false
        }
    }

    // Backdrop: layered dark gradient with a faint accent glow.
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            orientation: Gradient.Vertical
            GradientStop { position: 0; color: "#15171e" }
            GradientStop { position: 1; color: "#0a0b0e" }
        }
    }
    Rectangle {
        width: 620
        height: 620
        radius: 310
        x: parent.width - 380
        y: -380
        color: win.accent
        opacity: 0.05
    }
    Rectangle {
        width: 380
        height: 380
        radius: 190
        x: parent.width - 260
        y: -260
        color: win.accent
        opacity: 0.04
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12

        // Header
        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Rectangle {
                Layout.preferredWidth: 26
                Layout.preferredHeight: 26
                radius: 7
                color: theme.accent

                Shape {
                    anchors.centerIn: parent
                    width: 15
                    height: 15

                    ShapePath {
                        strokeWidth: 0
                        fillColor: theme.accentForeground
                        startX: 3; startY: 1
                        PathLine { x: 13; y: 8 }
                        PathLine { x: 8.2; y: 9.4 }
                        PathLine { x: 10.2; y: 14 }
                        PathLine { x: 7.6; y: 14.8 }
                        PathLine { x: 5.6; y: 10.4 }
                        PathLine { x: 3.2; y: 12.4 }
                        PathLine { x: 3; y: 1 }
                    }
                }
            }
            Label {
                text: qsTr("Clicker")
                color: win.fg
                font.pixelSize: 15
                font.weight: Font.DemiBold
            }
            Item { Layout.fillWidth: true }
            IconButton {
                text: "⚙"
                tip: qsTr("Settings")
                visible: !win.settingsVisible
                onClicked: win.settingsVisible = true
            }
            TextButton {
                text: qsTr("Done")
                visible: win.settingsVisible
                onClicked: win.settingsVisible = false
            }
            IconButton {
                text: "?"
                tip: qsTr("Keyboard shortcuts")
                onClicked: win.helpVisible = !win.helpVisible
            }
        }

        // Error banner
        Rectangle {
            Layout.fillWidth: true
            visible: backend.error.length > 0
            implicitHeight: errorRow.implicitHeight + 16
            color: Qt.rgba(0.85, 0.28, 0.30, 0.12)
            radius: 8
            border.width: 1
            border.color: Qt.rgba(0.85, 0.28, 0.30, 0.30)

            RowLayout {
                id: errorRow
                anchors.fill: parent
                anchors.margins: 8
                spacing: 6

                Label {
                    text: "!"
                    color: "#ff8f8f"
                    font.pixelSize: 12
                    font.weight: Font.Bold
                }
                Label {
                    text: backend.error
                    color: "#ffb4b4"
                    font.pixelSize: 11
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

        // Main view: control column + mode settings column.
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12
            visible: !win.settingsVisible

            ColumnLayout {
                Layout.preferredWidth: 292
                Layout.minimumWidth: 292
                Layout.maximumWidth: 292
                Layout.fillHeight: true
                spacing: 10

                Segmented {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 34
                    options: [qsTr("Auto Clicker"), qsTr("Auto Key"), qsTr("Sequence")]
                    currentIndex: backend.mode === "key" ? 1 : backend.mode === "sequence" ? 2 : 0
                    onActivated: index => backend.setMode(["clicker", "key", "sequence"][index])
                }

                // Hero: status, counter, and the one primary action.
                Rectangle {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    color: win.surface
                    radius: win.cardRadius
                    border.width: 1
                    border.color: win.statusKind === "running" ? Qt.rgba(0.30, 0.76, 0.54, 0.38) : win.line

                    Behavior on border.color { ColorAnimation { duration: 200 } }

                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

                            Rectangle {
                                Layout.preferredWidth: 7
                                Layout.preferredHeight: 7
                                radius: 3.5
                                color: win.statusColor
                                opacity: win.statusKind === "running" ? 1 : 0.85

                                SequentialAnimation {
                                    running: win.statusKind === "running"
                                    loops: Animation.Infinite
                                    NumberAnimation { target: parent; property: "opacity"; from: 1; to: 0.45; duration: 750; easing.type: Easing.InOutQuad }
                                    NumberAnimation { target: parent; property: "opacity"; from: 0.45; to: 1; duration: 750; easing.type: Easing.InOutQuad }
                                }
                            }
                            Label {
                                text: win.statusText
                                color: win.statusColor
                                font.pixelSize: 12
                                font.weight: Font.DemiBold

                                Behavior on color { ColorAnimation { duration: 180 } }
                            }
                            Item { Layout.fillWidth: true }
                            Label {
                                text: win.summaryText
                                color: win.faint
                                font.pixelSize: 11
                            }
                        }

                        Item { Layout.fillHeight: true }

                        RowLayout {
                            Layout.alignment: Qt.AlignHCenter
                            spacing: 8

                            Label {
                                id: counterLabel
                                text: win.countValue.toLocaleString(Qt.locale(), 'f', 0)
                                color: win.fg
                                font.pixelSize: 42
                                font.weight: Font.DemiBold
                                transformOrigin: Item.Center
                            }
                            Label {
                                text: win.countCaption
                                color: win.faint
                                font.pixelSize: 12
                                Layout.alignment: Qt.AlignBottom
                                bottomPadding: 8
                            }
                        }

                        SequentialAnimation {
                            id: counterPulse
                            NumberAnimation { target: counterLabel; property: "scale"; to: 1.05; duration: 70; easing.type: Easing.OutCubic }
                            NumberAnimation { target: counterLabel; property: "scale"; to: 1.0; duration: 110; easing.type: Easing.OutCubic }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 4
                            radius: 2
                            color: win.inset
                            visible: win.showLimit

                            Rectangle {
                                anchors.left: parent.left
                                anchors.verticalCenter: parent.verticalCenter
                                height: parent.height
                                radius: 2
                                color: theme.accent
                                width: parent.width * win.limitFrac

                                Behavior on width { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
                            }
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 4
                            radius: 2
                            color: win.inset
                            visible: backend.starting

                            Rectangle {
                                anchors.left: parent.left
                                anchors.verticalCenter: parent.verticalCenter
                                height: parent.height
                                radius: 2
                                color: theme.accent
                                width: parent.width * win.countdownFrac

                                Behavior on width { NumberAnimation { duration: 220; easing.type: Easing.Linear } }
                            }
                        }

                        Item { Layout.fillHeight: true }

                        Button {
                            id: startButton
                            Layout.fillWidth: true
                            Layout.preferredHeight: 48
                            focusPolicy: Qt.NoFocus
                            padding: 0
                            enabled: win.canStart
                            opacity: enabled ? 1 : 0.55
                            scale: pressed && enabled ? 0.985 : 1.0
                            onClicked: backend.toggle()

                            Behavior on scale { NumberAnimation { duration: 90; easing.type: Easing.OutCubic } }

                            readonly property color baseColor: win.busy
                                                               ? (backend.starting ? win.raised : win.red)
                                                               : theme.accent
                            readonly property color labelColor: !enabled ? win.faint
                                                               : win.busy
                                                                 ? (backend.starting ? theme.accent : "#ffffff")
                                                                 : theme.accentForeground

                            background: Rectangle {
                                radius: 10
                                color: startButton.enabled
                                       ? (startButton.hovered ? Qt.lighter(startButton.baseColor, 1.08) : startButton.baseColor)
                                       : win.raised
                                border.width: backend.starting ? 1.5 : (startButton.enabled ? 0 : 1)
                                border.color: backend.starting ? theme.accent : win.line

                                Behavior on color { ColorAnimation { duration: 150 } }
                            }

                            contentItem: RowLayout {
                                spacing: 8

                                Text {
                                    Layout.alignment: Qt.AlignVCenter
                                    text: win.busy ? "■" : "▶"
                                    color: startButton.labelColor
                                    font.pixelSize: 12
                                }
                                Text {
                                    Layout.alignment: Qt.AlignVCenter
                                    text: win.busy ? (backend.starting ? qsTr("Cancel") : qsTr("Stop"))
                                                   : qsTr("Start")
                                    color: startButton.labelColor
                                    font.pixelSize: 15
                                    font.weight: Font.DemiBold
                                }
                            }
                        }

                        RowLayout {
                            Layout.alignment: Qt.AlignHCenter
                            spacing: 6

                            KeyCap { capText: "Space" }
                            Label {
                                text: qsTr("Start or stop")
                                color: win.faint
                                font.pixelSize: 10
                            }
                            Label {
                                visible: backend.startStopEnabled
                                text: "·"
                                color: win.faint
                                font.pixelSize: 10
                            }
                            KeyCap {
                                visible: backend.startStopEnabled
                                capText: backend.startStopShortcut
                            }
                            Label {
                                visible: backend.startStopEnabled
                                text: qsTr("global")
                                color: win.faint
                                font.pixelSize: 10
                            }
                        }

                        Label {
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            visible: backend.feedback.length > 0
                            text: backend.feedback
                            color: win.green
                            font.pixelSize: 10
                        }
                    }
                }
            }

            // Auto Clicker settings
            Card {
                Layout.fillHeight: true
                visible: backend.mode === "clicker"

                Flickable {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: width
                    contentHeight: clickerCol.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds

                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    ColumnLayout {
                        id: clickerCol
                        width: parent.width
                        spacing: 8

                        GridLayout {
                            Layout.fillWidth: true
                            columns: win.width >= 730 ? 2 : 1
                            rowSpacing: 8
                            columnSpacing: 18

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.alignment: Qt.AlignTop
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            RowLabel { text: qsTr("Interval"); Layout.preferredWidth: 64 }
                            NumberField {
                                id: intervalField
                                value: backend.interval
                                from: 1
                                to: 60000
                                onCommitted: backend.setInterval(amount)
                            }
                            Label { text: qsTr("ms"); color: win.faint; font.pixelSize: 11 }
                            Item { Layout.fillWidth: true }
                            Badge {
                                visible: backend.interval > 0
                                badgeText: win.rateText(backend.interval)
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            RowLabel { text: qsTr("Jitter"); Layout.preferredWidth: 64 }
                            NumberField {
                                id: jitterField
                                value: backend.jitter
                                from: 0
                                to: 60000
                                onCommitted: backend.setJitter(amount)
                            }
                            Label { text: qsTr("ms"); color: win.faint; font.pixelSize: 11 }
                            Item { Layout.fillWidth: true }
                            Label {
                                text: "±"
                                color: win.faint
                                font.pixelSize: 12
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            RowLabel { text: qsTr("Button"); Layout.preferredWidth: 64 }
                            Segmented {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                Layout.preferredHeight: 28
                                radius: 7
                                options: [qsTr("Left"), qsTr("Right"), qsTr("Middle")]
                                currentIndex: backend.button === "left" ? 0 : backend.button === "right" ? 1 : 2
                                onActivated: index => backend.setButton(["left", "right", "middle"][index])
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            RowLabel { text: qsTr("Double click"); Layout.preferredWidth: 64 }
                            Toggle {
                                checked: backend.doubleClick
                                onClicked: backend.setDoubleClick(!backend.doubleClick)
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.alignment: Qt.AlignTop
                        spacing: 8

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            RowLabel { text: qsTr("Limit"); Layout.preferredWidth: 64 }
                            NumberField {
                                id: limitField
                                value: backend.limit
                                from: 0
                                to: 1000000
                                onCommitted: backend.setLimit(amount)
                            }
                            Label {
                                text: qsTr("0 = no limit")
                                color: win.faint
                                font.pixelSize: 10
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            RowLabel { text: qsTr("Delay"); Layout.preferredWidth: 64 }
                            NumberField {
                                id: delayField
                                value: backend.delay
                                from: 0
                                to: 60
                                onCommitted: backend.setDelay(amount)
                            }
                            Label { text: qsTr("s"); color: win.faint; font.pixelSize: 11 }
                        }
                    }
                        }

                Label {
                    Layout.fillWidth: true
                    visible: backend.clickTarget === "sober" && !backend.autoKeyAvailable
                    text: qsTr("Sober-only clicking is paused because focus detection is unavailable.")
                    color: win.amber
                    font.pixelSize: 10
                    wrapMode: Text.WordWrap
                }

                Divider { }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    RowLabel { text: qsTr("Position"); Layout.preferredWidth: 70 }
                    Toggle {
                        checked: backend.fixedPosition
                        onClicked: backend.setFixedPosition(!backend.fixedPosition)
                    }
                    Label { text: qsTr("Fixed"); color: win.fg; font.pixelSize: 12 }
                    NumberField {
                        id: xField
                        Layout.preferredWidth: 56
                        value: backend.positionX
                        from: -100000
                        to: 100000
                        enabled: backend.fixedPosition
                        opacity: backend.fixedPosition ? 1 : 0.45
                        onCommitted: backend.setPosition(amount, backend.positionY)
                    }
                    NumberField {
                        id: yField
                        Layout.preferredWidth: 56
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

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    RowLabel { text: qsTr("Target") }
                    StyledCombo {
                        Layout.fillWidth: true
                        model: [qsTr("Any Application"), qsTr("Sober Only")]
                        currentIndex: backend.clickTarget === "sober" ? 1 : 0
                        onActivated: backend.setClickTarget(index === 1 ? "sober" : "any")
                    }
                }
                    }
                }
            }

            // Auto Key settings
            Card {
                Layout.fillHeight: true
                visible: backend.mode === "key"

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Label {
                        text: qsTr("Auto Key")
                        color: win.fg
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    Badge {
                        badgeText: backend.autoKeyAvailable ? qsTr("Sober only") : qsTr("Unavailable")
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    RowLabel { text: qsTr("Interval") }
                    NumberField {
                        id: keyIntervalField
                        value: backend.keyInterval
                        from: 1
                        to: 60000
                        onCommitted: backend.setKeyInterval(amount)
                    }
                    Label { text: qsTr("ms"); color: win.faint; font.pixelSize: 11 }
                    Item { Layout.fillWidth: true }
                    Badge {
                        visible: backend.keyInterval > 0
                        badgeText: win.rateText(backend.keyInterval)
                    }
                }

                Repeater {
                    model: backend.autoKeys

                    delegate: RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Label {
                            text: "" + (index + 1)
                            color: win.faint
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                            horizontalAlignment: Text.AlignHCenter
                            Layout.preferredWidth: 18
                        }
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

                AddButton {
                    Layout.fillWidth: true
                    visible: backend.autoKeys.length < 3
                    text: "+  " + qsTr("Add Key")
                    onClicked: {
                        var index = backend.addAutoKey()
                        if (index >= 0)
                            win.beginCapture(index, "autokey")
                    }
                }

                Item { Layout.fillHeight: true }

                Label {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 15
                    visible: backend.autoKeys.length === 0
                    text: qsTr("Use + to add a key.")
                    color: win.faint
                    font.pixelSize: 10
                }
                Label {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 30
                    text: qsTr("One key per interval, only while Sober is focused.")
                    color: win.muted
                    font.pixelSize: 10
                    wrapMode: Text.WordWrap
                }
                Label {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 15
                    visible: !backend.autoKeyAvailable
                    text: qsTr("Auto Key needs Hyprland or X11 focus detection.")
                    color: win.amber
                    font.pixelSize: 10
                    wrapMode: Text.WordWrap
                }
            }

            // Sequence settings
            Card {
                Layout.fillHeight: true
                visible: backend.mode === "sequence"

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Label {
                        text: qsTr("Click Sequence")
                        color: win.fg
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                    }
                    Badge { badgeText: "" + backend.sequenceSteps.length }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    RowLabel { text: qsTr("Repeat") }
                    NumberField {
                        id: repeatField
                        value: backend.sequenceRepeat
                        from: 0
                        to: 1000000
                        onCommitted: backend.setSequenceRepeat(amount)
                    }
                    Label {
                        text: qsTr("0 = forever")
                        color: win.faint
                        font.pixelSize: 10
                    }
                }

                Flickable {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    contentWidth: width
                    contentHeight: seqList.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    visible: backend.sequenceSteps.length > 0

                    ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                    ColumnLayout {
                        id: seqList
                        width: parent.width
                        spacing: 6

                        Repeater {
                            model: backend.sequenceSteps

                            delegate: Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: stepCol.implicitHeight + 16
                                color: win.raised
                                radius: 10
                                border.width: 1
                                border.color: win.line

                                ColumnLayout {
                                    id: stepCol
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    spacing: 6

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6

                                        Rectangle {
                                            Layout.preferredWidth: 20
                                            Layout.preferredHeight: 20
                                            radius: 6
                                            color: win.inset
                                            border.width: 1
                                            border.color: win.line

                                            Label {
                                                anchors.centerIn: parent
                                                text: "" + (index + 1)
                                                color: win.muted
                                                font.pixelSize: 10
                                                font.weight: Font.DemiBold
                                            }
                                        }
                                        StyledCombo {
                                            Layout.preferredWidth: 92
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
                                        spacing: 6
                                        visible: modelData.type === "click"

                                        StyledCombo {
                                            Layout.preferredWidth: 84
                                            model: [qsTr("Left"), qsTr("Right"), qsTr("Middle")]
                                            currentIndex: modelData.button === "left" ? 0
                                                          : modelData.button === "right" ? 1 : 2
                                            onActivated: buttonIndex => backend.setSequenceStepButton(index, ["left", "right", "middle"][buttonIndex])
                                        }
                                        Toggle {
                                            checked: modelData.hasPosition
                                            onClicked: backend.setSequenceStepPosition(index, modelData.x, modelData.y, !modelData.hasPosition)
                                        }
                                        Label { text: qsTr("Position"); color: win.muted; font.pixelSize: 11 }
                                        NumberField {
                                            Layout.preferredWidth: 52
                                            value: modelData.x
                                            from: -100000
                                            to: 100000
                                            enabled: modelData.hasPosition
                                            opacity: modelData.hasPosition ? 1 : 0.45
                                            onCommitted: amount => backend.setSequenceStepPosition(index, amount, modelData.y, modelData.hasPosition)
                                        }
                                        NumberField {
                                            Layout.preferredWidth: 52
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
                                        spacing: 6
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
                                        spacing: 6
                                        visible: modelData.type === "wait"

                                        NumberField {
                                            value: modelData.waitMs
                                            from: 0
                                            to: 60000
                                            onCommitted: amount => backend.setSequenceStepWait(index, amount)
                                        }
                                        Label { text: qsTr("ms"); color: win.faint; font.pixelSize: 11 }
                                    }
                                }
                            }
                        }
                    }
                }

                AddButton {
                    Layout.fillWidth: true
                    enabled: backend.sequenceSteps.length < 50
                    text: "+  " + qsTr("Add Step")
                    onClicked: backend.addSequenceStep()
                }

                Label {
                    Layout.fillWidth: true
                    visible: backend.sequenceSteps.length === 0
                    text: qsTr("Use + to add a step.")
                    color: win.faint
                    font.pixelSize: 10
                }
                Label {
                    Layout.fillWidth: true
                    text: qsTr("Steps run in order, then the whole sequence repeats. Position moves need Hyprland; elsewhere a click lands at the cursor.")
                    color: win.muted
                    font.pixelSize: 10
                    wrapMode: Text.WordWrap
                }
            }
        }

        // Settings view (opened from the gear in the header).
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 12
            visible: win.settingsVisible

            Card {
                Layout.fillHeight: true
                Layout.preferredWidth: 330
                Layout.minimumWidth: 330
                Layout.maximumWidth: 330

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Label {
                        text: qsTr("Settings")
                        color: win.fg
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }
                    Item { Layout.fillWidth: true }
                    TextButton {
                        text: qsTr("Done")
                        onClicked: win.settingsVisible = false
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Label {
                        text: qsTr("Start/Stop Shortcut")
                        color: win.fg
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                    Item { Layout.fillWidth: true }
                    Label { text: qsTr("Enabled"); color: win.muted; font.pixelSize: 11 }
                    Toggle {
                        checked: backend.startStopEnabled
                        onClicked: backend.setStartStopEnabled(!backend.startStopEnabled)
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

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
                }
                Label {
                    Layout.fillWidth: true
                    text: qsTr("Toggles the selected mode from any app, including while Clicker is minimized.")
                    color: win.muted
                    font.pixelSize: 10
                    wrapMode: Text.WordWrap
                }
                Label {
                    Layout.fillWidth: true
                    visible: !backend.startStopSupported
                    text: qsTr("Global shortcuts are not available in this session.")
                    color: win.amber
                    font.pixelSize: 10
                    wrapMode: Text.WordWrap
                }

                Divider { }

                Label {
                    text: qsTr("Feedback")
                    color: win.fg
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Label {
                        text: qsTr("Play a sound")
                        color: win.muted
                        font.pixelSize: 12
                        Layout.fillWidth: true
                    }
                    Toggle {
                        checked: backend.feedbackSound
                        onClicked: backend.setFeedbackSound(!backend.feedbackSound)
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8

                    Label {
                        text: qsTr("Show a notification")
                        color: win.muted
                        font.pixelSize: 12
                        Layout.fillWidth: true
                    }
                    Toggle {
                        checked: backend.feedbackNotify
                        onClicked: backend.setFeedbackNotify(!backend.feedbackNotify)
                    }
                }
                Label {
                    Layout.fillWidth: true
                    text: qsTr("A short sound and/or desktop notification when automation starts or stops, so the shortcut confirms itself from any app.")
                    color: win.muted
                    font.pixelSize: 10
                    wrapMode: Text.WordWrap
                }
                Item { Layout.fillHeight: true }
            }

            Card {
                Layout.fillHeight: true

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 7
                    visible: backend.mode === "clicker"

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Label {
                            text: qsTr("Custom Key Bindings")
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
                        color: win.amber
                        font.pixelSize: 10
                        wrapMode: Text.WordWrap
                    }
                    Repeater {
                        model: backend.bindings

                        delegate: RowLayout {
                            Layout.fillWidth: true
                            spacing: 6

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
                        visible: !backend.hotkeysSupported
                        text: qsTr("Global shortcuts are not available in this session.")
                        color: win.amber
                        font.pixelSize: 10
                        wrapMode: Text.WordWrap
                    }
                }

                Label {
                    Layout.fillWidth: true
                    visible: backend.mode !== "clicker"
                    text: backend.mode === "key"
                          ? qsTr("Custom shortcuts are paused in Auto Key mode; Start/Stop still works.")
                          : qsTr("Custom shortcuts are paused in Sequence mode; Start/Stop still works.")
                    color: win.faint
                    font.pixelSize: 10
                    wrapMode: Text.WordWrap
                }

                Divider { }

                Label {
                    text: qsTr("Profile")
                    color: win.fg
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    StyledCombo {
                        Layout.fillWidth: true
                        model: backend.profiles
                        currentIndex: Math.max(0, backend.profiles.indexOf(backend.activeProfile))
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
                Item { Layout.fillHeight: true }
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

        background: Rectangle {
            color: win.solidRaised
            radius: 10
            border.width: 1
            border.color: win.lineStrong
        }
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
            color: win.fg
            font.pixelSize: 12
            selectByMouse: true

            background: Rectangle {
                color: win.inset
                radius: 6
                border.width: 1
                border.color: profileNameField.activeFocus ? theme.accent : win.line
            }
            Keys.onReturnPressed: profileDialog.accept()
            Keys.onEnterPressed: profileDialog.accept()
        }
    }

    Dialog {
        id: deleteProfileDialog
        title: qsTr("Delete Profile")
        modal: true
        standardButtons: Dialog.Yes | Dialog.No
        width: Math.min(300, win.width - 32)
        anchors.centerIn: parent

        background: Rectangle {
            color: win.solidRaised
            radius: 10
            border.width: 1
            border.color: win.lineStrong
        }
        onAccepted: backend.deleteProfile(backend.activeProfile)
        Label { text: qsTr("Delete the active profile?"); color: win.fg; font.pixelSize: 12 }
    }

    // Dimmed prompt while waiting for the new shortcut.
    Rectangle {
        anchors.fill: parent
        visible: win.capturing
        color: "#cc0a0a0d"
        z: 20
        focus: visible

        onVisibleChanged: if (visible) forceActiveFocus()

        Keys.onPressed: (event) => win.handleCaptureKey(event)

        MouseArea {
            anchors.fill: parent
            onClicked: win.cancelCapture()
        }

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(300, parent.width - 56)
            implicitHeight: captureCol.implicitHeight + 36
            color: win.solidSurface
            radius: 12
            border.width: 1
            border.color: win.lineStrong

            MouseArea {
                anchors.fill: parent
                onClicked: { }
            }

            ColumnLayout {
                id: captureCol
                anchors.fill: parent
                anchors.margins: 18
                spacing: 10

                Rectangle {
                    Layout.alignment: Qt.AlignHCenter
                    Layout.preferredWidth: 58
                    Layout.preferredHeight: 42
                    radius: 9
                    color: win.inset
                    border.width: 1
                    border.color: win.lineStrong

                    Label {
                        anchors.centerIn: parent
                        text: "?"
                        color: win.faint
                        font.pixelSize: 18
                        font.weight: Font.DemiBold
                    }
                    Rectangle {
                        id: captureRing
                        anchors.fill: parent
                        radius: 9
                        color: "transparent"
                        border.width: 1.5
                        border.color: theme.accent
                        visible: win.capturing
                    }
                    SequentialAnimation {
                        running: win.capturing
                        loops: Animation.Infinite
                        NumberAnimation { target: captureRing; property: "opacity"; from: 0.3; to: 1; duration: 650; easing.type: Easing.OutCubic }
                        NumberAnimation { target: captureRing; property: "opacity"; from: 1; to: 0.3; duration: 650; easing.type: Easing.InOutQuad }
                    }
                }
                Label {
                    Layout.alignment: Qt.AlignHCenter
                    text: win.captureKind === "startStop"
                          ? qsTr("Start/Stop Shortcut")
                          : win.captureKind === "autokey"
                          ? qsTr("Auto Key %1").arg(win.captureIndex + 1)
                          : win.captureKind === "sequencekey"
                          ? qsTr("Sequence step %1").arg(win.captureIndex + 1)
                          : qsTr("Shortcut %1").arg(win.captureIndex + 1)
                    color: theme.accent
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }
                Label {
                    Layout.alignment: Qt.AlignHCenter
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
                          : win.captureKind === "sequencekey"
                            ? qsTr("Press a single key to press at this step.")
                            : qsTr("Press a single key. It will be grabbed globally while Clicker runs.")
                    color: backend.error.length > 0 ? "#ffb4b4" : win.muted
                    font.pixelSize: 12
                }
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 6

                    KeyCap { capText: "Esc" }
                    Label {
                        text: qsTr("Esc cancels")
                        color: win.muted
                        font.pixelSize: 11
                    }
                }
                RowLayout {
                    Layout.alignment: Qt.AlignHCenter
                    spacing: 4

                    TextButton {
                        text: qsTr("Bind Escape instead")
                        onClicked: win.assignEscape()
                    }
                    TextButton {
                        text: qsTr("Cancel")
                        onClicked: win.cancelCapture()
                    }
                }
            }
        }
    }

    // Shortcut reference.
    Rectangle {
        anchors.fill: parent
        visible: win.helpVisible
        color: "#cc0a0a0d"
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

        Rectangle {
            anchors.centerIn: parent
            width: Math.min(308, parent.width - 56)
            implicitHeight: helpCol.implicitHeight + 36
            color: win.solidSurface
            radius: 12
            border.width: 1
            border.color: win.lineStrong

            MouseArea {
                anchors.fill: parent
                onClicked: { }
            }

            ColumnLayout {
                id: helpCol
                anchors.fill: parent
                anchors.margins: 18
                spacing: 12

                Label {
                    text: qsTr("Keyboard shortcuts")
                    color: win.fg
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    KeyCap { capText: qsTr("Space"); Layout.preferredWidth: 72 }
                    Label { text: qsTr("Start or stop"); color: win.fg; font.pixelSize: 12 }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    KeyCap { capText: backend.startStopShortcut; Layout.preferredWidth: 72 }
                    Label { text: qsTr("Start or stop (global)"); color: win.fg; font.pixelSize: 12 }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    KeyCap { capText: qsTr("Q"); Layout.preferredWidth: 72 }
                    Label { text: qsTr("Quit"); color: win.fg; font.pixelSize: 12 }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    KeyCap { capText: "?"; Layout.preferredWidth: 72 }
                    Label { text: qsTr("Show this help"); color: win.fg; font.pixelSize: 12 }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12
                    KeyCap { capText: qsTr("Esc"); Layout.preferredWidth: 72 }
                    Label { text: qsTr("Close help"); color: win.fg; font.pixelSize: 12 }
                }
            }
        }
    }
}
