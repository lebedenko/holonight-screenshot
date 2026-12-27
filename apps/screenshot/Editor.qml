pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Controls.impl as Impl

FocusScope {
    id: editor

    required property var workflow
    readonly property var document: workflow.document
    readonly property var tools: [qsTr("Select"), qsTr("Pen"), qsTr("Rectangle"), qsTr("Ellipse"),
        qsTr("Arrow"), qsTr("Text"), qsTr("Number"), qsTr("Obscure"), qsTr("Line"), qsTr("Annotation Box")]
    readonly property color panelColor: Qt.tint(palette.window, Qt.alpha(palette.buttonText, 0.045))
    readonly property bool textFocused: canvas.textInputFocused || propertiesPanel.textInputFocused

    readonly property bool dialogOpen: closeConfirmation.visible || modalEditorOpen
    readonly property bool modalEditorOpen: keyboardHelp.visible || propertiesPanel.dialogOpen
    onModalEditorOpenChanged: workflow.setEditorDialogOpen(modalEditorOpen)
    readonly property bool toolAndZoomShortcutsEnabled: !canvas.dragPanning && navigationEnabled
    readonly property bool navigationEnabled: !document.busy && !textFocused
        && !zoom.popup.visible && !propertiesPanel.controlPopupOpen && !editor.dialogOpen

    function openKeyboardHelp() {
        if (!toolAndZoomShortcutsEnabled)
            return;
        keyboardHelp.previousFocus = editor.Window.window.activeFocusItem;
        keyboardHelp.open();
    }

    component IconButton: ToolButton {
        // Fusion otherwise leaves the SVG's original light ink on light chrome.
        icon.color: palette.buttonText
        display: AbstractButton.IconOnly
        icon.width: 20
        icon.height: 20
    }

    component ExportButton: Button {
        id: actionButton

        required property string idleLabel
        required property string progressLabel
        required property bool inProgress

        FontMetrics {
            id: metrics
            font: actionButton.font
        }
        Layout.minimumWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
            leftPadding + icon.width + spacing + Math.ceil(Math.max(metrics.advanceWidth(idleLabel),
                metrics.advanceWidth(progressLabel))) + rightPadding)
        text: inProgress ? progressLabel : idleLabel
        Accessible.name: text
        display: AbstractButton.TextBesideIcon
        enabled: !editor.workflow.exporting && !editor.document.busy
        ToolTip.delay: 500
        ToolTip.visible: hovered || visualFocus
    }

    component ZoomButton: IconButton {
        id: button

        required property bool leftSegment
        required property real cornerRadius
        width: 44
        height: parent.height
        focusPolicy: Qt.StrongFocus
        hoverEnabled: true
        icon.color: surface.foreground

        background: InteractionSurface {
            id: surface
            control: button
            outlined: false
            focusInset: 1
            topLeftRadius: button.leftSegment ? button.cornerRadius : 0
            bottomLeftRadius: topLeftRadius
            topRightRadius: button.leftSegment ? 0 : button.cornerRadius
            bottomRightRadius: topRightRadius
        }
    }

    focus: true
    Component.onCompleted: forceActiveFocus()

    Keys.onReleased: event => {
        canvas.checkWheelModifier(event.key);
        if (event.key === Qt.Key_Space && !event.isAutoRepeat && canvas.spaceHeld) {
            canvas.spaceHeld = false;
            event.accepted = true;
        }
    }
    Keys.priority: Keys.AfterItem
    Keys.onPressed: event => {
        canvas.checkWheelModifier(event.key);
        if (event.key === Qt.Key_Space && !event.isAutoRepeat && event.modifiers === Qt.NoModifier
                && editor.navigationEnabled && (editor.Window.window.activeFocusItem === editor
                    || editor.Window.window.activeFocusItem === canvas)) {
            canvas.spaceHeld = true;
            event.accepted = true;
            return;
        }
        if (canvas.dragPanning || editor.document.tool !== 0 || editor.document.busy || editor.textFocused
                || zoom.popup.visible || editor.dialogOpen || (event.modifiers & ~Qt.KeypadModifier) !== Qt.NoModifier)
            return;

        const step = 40;
        switch (event.key) {
        case Qt.Key_Left:
        case Qt.Key_H:
            canvas.panBy(-step, 0);
            break;
        case Qt.Key_Down:
        case Qt.Key_J:
            canvas.panBy(0, step);
            break;
        case Qt.Key_Up:
        case Qt.Key_K:
            canvas.panBy(0, -step);
            break;
        case Qt.Key_Right:
        case Qt.Key_L:
            canvas.panBy(step, 0);
            break;
        default:
            return;
        }
        event.accepted = true;
    }

    readonly property string undoKeys: qsTr("%1, Ctrl+U").arg(undoShortcut.nativeText)
    readonly property string redoKeys: qsTr("%1, Ctrl+R").arg(redoShortcut.nativeText)

    Shortcut {
        id: copyShortcut
        sequences: [StandardKey.Copy]
        enabled: !editor.workflow.exporting && !editor.dialogOpen && !editor.document.busy && !editor.textFocused
        onActivated: editor.workflow.copy()
    }
    Shortcut {
        id: saveShortcut
        sequences: [StandardKey.Save]
        enabled: !editor.workflow.exporting && !editor.dialogOpen && !editor.document.busy
        onActivated: editor.workflow.save()
    }
    Shortcut {
        id: undoShortcut
        sequences: [StandardKey.Undo, "Ctrl+U"]
        enabled: !editor.dialogOpen && editor.document.canUndo && !editor.textFocused
        onActivated: editor.document.undo()
    }
    Shortcut {
        id: redoShortcut
        sequences: [StandardKey.Redo, "Ctrl+R"]
        enabled: !editor.dialogOpen && editor.document.canRedo && !editor.textFocused
        onActivated: editor.document.redo()
    }
    Shortcut {
        id: zoomInShortcut
        sequences: ["Ctrl++", "Ctrl+Shift++"]
        enabled: editor.toolAndZoomShortcutsEnabled && canvas.zoomInIndex > 0
        onActivated: canvas.zoomTo(canvas.zoomInIndex)
    }
    Shortcut {
        id: zoomOutShortcut
        sequence: "Ctrl+-"
        enabled: editor.toolAndZoomShortcutsEnabled && canvas.zoomOutIndex > 0
        onActivated: canvas.zoomTo(canvas.zoomOutIndex)
    }
    Shortcut {
        id: fitShortcut
        sequence: "Ctrl+0"
        enabled: editor.toolAndZoomShortcutsEnabled
        onActivated: canvas.zoomTo(0)
    }
    Shortcut {
        sequence: "Delete"
        enabled: !editor.dialogOpen && !editor.document.busy && !editor.textFocused
        onActivated: editor.document.deleteSelection()
    }
    Shortcut {
        sequences: ["Return", "Enter"]
        enabled: !editor.dialogOpen && editor.document.cropping
        onActivated: editor.document.applyCrop()
    }
    Shortcut {
        sequences: ["Ctrl+Return", "Ctrl+Enter"]
        enabled: !editor.dialogOpen && editor.document.editingText
        onActivated: canvas.commitText()
    }
    Shortcut {
        sequence: "Escape"
        enabled: !editor.dialogOpen && editor.document.busy
        onActivated: {
            if (editor.document.editingText)
                editor.document.cancelText();
            else if (editor.document.cropping)
                editor.document.cancelCrop();
            else
                editor.document.cancelGesture();
        }
    }

    Shortcut {
        sequences: ["?", "Shift+?"]
        enabled: editor.toolAndZoomShortcutsEnabled
        autoRepeat: false
        onActivated: editor.openKeyboardHelp()
    }

    component ShortcutGroup: ColumnLayout {
        id: group

        required property string title
        required property var rows
        Layout.fillWidth: true

        Label {
            Layout.fillWidth: true
            leftPadding: 8
            rightPadding: 8
            topPadding: 4
            bottomPadding: 4
            text: group.title
            wrapMode: Text.Wrap
            font.weight: Font.DemiBold
            background: Rectangle {
                radius: 4
                color: editor.panelColor
            }
        }
        Repeater {
            model: group.rows

            Item {
                id: shortcutRow

                required property var modelData
                readonly property bool plainText: modelData[2] === true
                readonly property Item shortcutValue: plainText ? shortcutHint : shortcutBadges
                Layout.fillWidth: true
                implicitHeight: Math.max(actionLabel.implicitHeight, shortcutValue.implicitHeight)

                Label {
                    id: actionLabel
                    anchors.left: parent.left
                    anchors.right: shortcutRow.shortcutValue.left
                    anchors.rightMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    text: shortcutRow.modelData[0]
                    wrapMode: Text.Wrap
                }
                Label {
                    id: shortcutHint
                    visible: shortcutRow.plainText
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, Math.floor(shortcutRow.width / 2))
                    text: shortcutRow.modelData[1]
                    horizontalAlignment: Text.AlignRight
                    wrapMode: Text.Wrap
                }
                Row {
                    id: shortcutBadges
                    visible: !shortcutRow.plainText
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 4

                    Repeater {
                        id: combinations

                        model: shortcutRow.plainText ? [] : shortcutRow.modelData[1].split(", ")

                        Row {
                            required property string modelData
                            required property int index

                            Label {
                                leftPadding: 6
                                rightPadding: 6
                                topPadding: 2
                                bottomPadding: 2
                                text: parent.modelData
                                background: Rectangle {
                                    radius: 4
                                    color: editor.palette.button
                                    border.color: editor.palette.mid
                                    border.width: 1
                                }
                            }
                            Label {
                                anchors.verticalCenter: parent.verticalCenter
                                visible: parent.index < combinations.count - 1
                                text: ","
                            }
                        }
                    }
                }
            }
        }
    }

    Connections {
        target: editor.workflow

        function onEditorCloseConfirmationRequested() {
            if (closeConfirmation.visible)
                return;
            closeConfirmation.previousFocus = editor.Window.window.activeFocusItem;
            closeConfirmation.open();
        }
    }

    Dialog {
        id: closeConfirmation
        objectName: "editor-close-confirmation"

        property Item previousFocus
        title: qsTr("Discard changes?")
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape
        anchors.centerIn: Overlay.overlay
        width: Math.min(Math.max(380, closeButtons.implicitWidth + leftPadding + rightPadding), editor.width - 32)
        implicitHeight: closeContents.implicitHeight + topPadding + bottomPadding
        header: null
        footer: null
        onOpened: keepEditing.forceActiveFocus()
        onClosed: {
            if (previousFocus)
                previousFocus.forceActiveFocus();
            previousFocus = null;
        }

        background: Rectangle {
            radius: 8
            color: editor.palette.window
            border.color: editor.palette.mid
            border.width: 1
        }

        contentItem: ColumnLayout {
            id: closeContents
            spacing: 12

            Label {
                text: closeConfirmation.title
                font.bold: true
            }
            Label {
                Layout.fillWidth: true
                text: qsTr("Closing the editor will discard unexported changes and any edit in progress.")
                wrapMode: Text.WordWrap
            }

            RowLayout {
                id: closeButtons
                Layout.alignment: Qt.AlignRight

                Button {
                    id: keepEditing
                    objectName: "editor-keep-editing"
                    text: qsTr("Keep editing")
                    highlighted: true
                    onClicked: closeConfirmation.close()
                }
                Button {
                    objectName: "editor-discard-changes"
                    text: qsTr("Discard changes")
                    onClicked: editor.workflow.discardEditorChanges()
                }
            }
        }
    }

    Dialog {
        id: keyboardHelp
        objectName: "editor-keyboard-help"

        property Item previousFocus
        readonly property real cornerRadius: 8
        title: qsTr("Keyboard shortcuts")
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape
        anchors.centerIn: Overlay.overlay
        width: Math.min(500, editor.width - 32)
        height: Math.min(implicitHeight, editor.height - 32)
        padding: 0
        leftPadding: 1
        rightPadding: 1
        onClosed: {
            if (previousFocus)
                previousFocus.forceActiveFocus();
            previousFocus = null;
        }

        background: Rectangle {
            radius: keyboardHelp.cornerRadius
            color: editor.palette.window
            border.color: editor.palette.mid
            border.width: 1
        }

        header: Label {
            leftPadding: 20
            rightPadding: 20
            topPadding: 12
            bottomPadding: 12
            text: keyboardHelp.title
            font.bold: true
            wrapMode: Text.Wrap
            background: Rectangle {
                x: 1
                y: 1
                width: parent.width - 2
                height: parent.height - 1
                topLeftRadius: keyboardHelp.cornerRadius - 1
                topRightRadius: topLeftRadius
                color: editor.panelColor

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: editor.palette.mid
                }
            }
        }

        footer: Item {
            implicitHeight: closeHelp.implicitHeight + 16

            Rectangle {
                anchors.fill: parent
                anchors.leftMargin: 1
                anchors.rightMargin: 1
                anchors.bottomMargin: 1
                bottomLeftRadius: keyboardHelp.cornerRadius - 1
                bottomRightRadius: bottomLeftRadius
                color: editor.panelColor
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: editor.palette.mid
            }

            Button {
                id: closeHelp
                objectName: "editor-keyboard-help-close"
                anchors.right: parent.right
                anchors.rightMargin: 20
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Close")
                onClicked: keyboardHelp.close()
            }
        }

        contentItem: ScrollView {
            id: shortcutList
            objectName: "editor-keyboard-help-scroll"
            clip: true
            contentWidth: availableWidth
            contentHeight: shortcutGroups.implicitHeight + 32
            ScrollBar.vertical.policy: ScrollBar.AlwaysOn
            leftPadding: 20
            rightPadding: 20 + effectiveScrollBarWidth + 8

            ColumnLayout {
                id: shortcutGroups
                y: 16
                width: shortcutList.availableWidth
                spacing: 16

                ShortcutGroup {
                    title: qsTr("Tools")
                    rows: toolRail.shortcutRows
                }
                ShortcutGroup {
                    title: qsTr("Navigation")
                    rows: [
                        [qsTr("Zoom in"), zoomInShortcut.nativeText],
                        [qsTr("Zoom out"), zoomOutShortcut.nativeText],
                        [qsTr("Fit"), fitShortcut.nativeText],
                        [qsTr("Zoom at pointer"), qsTr("Ctrl+Wheel"), true],
                        [qsTr("Pan with any tool"), qsTr("Middle-button drag"), true],
                        [qsTr("Pan with Space"), qsTr("Space + left drag"), true],
                        [qsTr("Pan in Select mode"), qsTr("Arrow keys or H, J, K, L"), true]
                    ]
                }
                ShortcutGroup {
                    title: qsTr("Editing")
                    rows: [
                        [qsTr("Copy"), copyShortcut.nativeText],
                        [qsTr("Save"), saveShortcut.nativeText],
                        [qsTr("Undo"), editor.undoKeys],
                        [qsTr("Redo"), editor.redoKeys],
                        [qsTr("Delete selection"), qsTr("Delete")],
                        [qsTr("Apply crop or callout"), qsTr("Enter")],
                        [qsTr("Apply color or font size field"), qsTr("Enter")],
                        [qsTr("Apply color or font draft"), qsTr("Ctrl+Enter")],
                        [qsTr("Apply text draft"), qsTr("Ctrl+Enter")],
                        [qsTr("Insert a line break in a callout"), qsTr("Shift+Enter")],
                        [qsTr("Cancel crop, text draft, or callout"), qsTr("Esc")]
                    ]
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 6

        RowLayout {
            Layout.fillWidth: true

            Impl.IconImage {
                Layout.preferredWidth: 20
                Layout.preferredHeight: 20
                source: "qrc:/screenshot/icons/zoom.svg"
                color: zoomLabel.color
            }
            Label {
                id: zoomLabel
                text: qsTr("Zoom")
            }
            ComboBox {
                id: zoom
                objectName: "editor-zoom"
                enabled: !canvas.dragPanning
                Accessible.name: qsTr("Zoom")
                ToolTip.text: qsTr("Zoom level — Fit (%1)").arg(fitShortcut.nativeText)
                ToolTip.delay: 500
                ToolTip.visible: hovered || visualFocus
                model: [qsTr("Fit")].concat(canvas.zoomLevels.map(level => qsTr("%1%").arg(level * 100)))
                currentIndex: canvas.zoomIndex
                onActivated: index => canvas.zoomTo(index)
            }
            Item {
                id: zoomButtons

                readonly property real cornerRadius: 8
                Layout.preferredWidth: segments.implicitWidth
                Layout.preferredHeight: zoom.height

                Row {
                    id: segments
                    anchors.fill: parent

                    ZoomButton {
                        objectName: "editor-zoom-out"
                        leftSegment: true
                        cornerRadius: zoomButtons.cornerRadius
                        icon.source: "qrc:/screenshot/icons/minus.svg"
                        Accessible.name: qsTr("Zoom out")
                        ToolTip.text: qsTr("Zoom out (%1)").arg(zoomOutShortcut.nativeText.replace("-", "−"))
                        ToolTip.delay: 500
                        ToolTip.visible: hovered || visualFocus
                        enabled: canvas.zoomOutIndex > 0
                        onClicked: if (enabled)
                            canvas.zoomTo(canvas.zoomOutIndex)
                    }
                    ZoomButton {
                        objectName: "editor-zoom-in"
                        leftSegment: false
                        cornerRadius: zoomButtons.cornerRadius
                        icon.source: "qrc:/screenshot/icons/plus.svg"
                        Accessible.name: qsTr("Zoom in")
                        ToolTip.text: qsTr("Zoom in (%1)").arg(zoomInShortcut.nativeText)
                        ToolTip.delay: 500
                        ToolTip.visible: hovered || visualFocus
                        enabled: canvas.zoomInIndex > 0
                        onClicked: if (enabled)
                            canvas.zoomTo(canvas.zoomInIndex)
                    }
                }

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 1
                    width: 1
                    height: parent.height - 2
                    color: editor.palette.mid
                }
                Rectangle {
                    anchors.fill: parent
                    radius: zoomButtons.cornerRadius
                    color: "transparent"
                    border.color: editor.palette.mid
                }
            }

            Item { Layout.fillWidth: true }

            ExportButton {
                objectName: "editor-copy"
                ToolTip.text: qsTr("%1 (%2)").arg(text).arg(copyShortcut.nativeText)
                idleLabel: qsTr("Copy")
                progressLabel: qsTr("Copying…")
                inProgress: editor.workflow.exporting && !editor.workflow.saving
                icon.source: "qrc:/screenshot/icons/copy.svg"
                onClicked: editor.workflow.copy()
            }
            ExportButton {
                objectName: "editor-save"
                ToolTip.text: qsTr("%1 (%2)").arg(text).arg(saveShortcut.nativeText)
                idleLabel: editor.workflow.fixedSavePath ? qsTr("Save") : qsTr("Save…")
                progressLabel: qsTr("Saving…")
                inProgress: editor.workflow.saving
                icon.source: "qrc:/screenshot/icons/save.svg"
                onClicked: editor.workflow.save()
            }
            IconButton {
                id: settings
                objectName: "editor-tool-settings-toggle"
                icon.color: settingsSurface.foreground
                background: InteractionSurface {
                    id: settingsSurface
                    control: settings
                    implicitWidth: closeButton.implicitBackgroundWidth
                    implicitHeight: closeButton.implicitBackgroundHeight
                    flat: true
                    selected: settings.checked
                }
                text: checked ? qsTr("Hide tool settings") : qsTr("Show tool settings")
                icon.source: "qrc:/screenshot/icons/sidebar-right.svg"
                Accessible.name: text
                ToolTip.text: text
                ToolTip.delay: 500
                ToolTip.visible: hovered || visualFocus
                focusPolicy: Qt.StrongFocus
                checkable: true
                checked: editor.workflow.toolSettingsVisible
                onToggled: editor.workflow.toolSettingsVisible = checked
            }
            IconButton {
                id: closeButton
                objectName: "editor-close"
                // Mouse activation should preserve focus in the editor for Keep editing.
                focusPolicy: Qt.TabFocus
                icon.source: "qrc:/screenshot/icons/window-close.svg"
                Accessible.name: qsTr("Close editor")
                ToolTip.text: Accessible.name
                ToolTip.delay: 500
                ToolTip.visible: hovered || visualFocus
                onClicked: editor.workflow.closeWindow()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 6

            EditorToolRail {
                id: toolRail
                undoKeys: editor.undoKeys
                redoKeys: editor.redoKeys
                toolShortcutsEnabled: editor.toolAndZoomShortcutsEnabled
                document: editor.document
                tools: editor.tools
                panelColor: editor.panelColor
            }

            EditorCanvas {
                id: canvas
                document: editor.document
                showGuides: guides.checked
                navigationEnabled: editor.navigationEnabled
                onEditorFocusRequested: canvas.forceActiveFocus()
            }

            EditorProperties {
                id: propertiesPanel
                objectName: "editor-tool-settings"
                toolBindings: toolRail.toolBindings
                visible: editor.workflow.toolSettingsVisible
                workflow: editor.workflow
                document: editor.document
                tools: editor.tools
            }
        }

        RowLayout {
            objectName: "editor-footer"
            Layout.minimumHeight: Math.max(applyCrop.implicitHeight, cancelCrop.implicitHeight,
                applyText.implicitHeight, cancelText.implicitHeight, guides.implicitHeight, helpButton.implicitHeight)

            Label {
                text: qsTr("%1 × %2 px").arg(editor.document.crop.width).arg(editor.document.crop.height)
            }
            Item { Layout.fillWidth: true }
            Label { text: editor.document.cropping ? qsTr("Crop mode") : qsTr("Annotation mode") }
            Button {
                id: applyCrop
                objectName: "editor-crop-apply"
                visible: editor.document.cropping
                text: qsTr("Apply")
                highlighted: true
                onClicked: editor.document.applyCrop()
            }
            Button {
                id: cancelCrop
                visible: editor.document.cropping
                text: qsTr("Cancel")
                onClicked: editor.document.cancelCrop()
            }
            Button {
                id: applyText
                visible: editor.document.editingText
                text: qsTr("Apply")
                highlighted: true
                onClicked: canvas.commitText()
            }
            Button {
                id: cancelText
                visible: editor.document.editingText
                text: qsTr("Cancel")
                onClicked: editor.document.cancelText()
            }
            Item { Layout.fillWidth: true }
            CheckBox {
                id: guides
                objectName: "editor-show-guides"
                text: qsTr("Show guides")
            }
            IconButton {
                id: helpButton
                objectName: "editor-keyboard-help-button"
                // Preserve the current editor focus when opening with the mouse.
                focusPolicy: Qt.TabFocus
                icon.source: "qrc:/screenshot/icons/keyboard-help.svg"
                Accessible.name: qsTr("Keyboard shortcuts")
                ToolTip.text: qsTr("Keyboard shortcuts (?)")
                ToolTip.delay: 500
                ToolTip.visible: hovered || visualFocus
                enabled: editor.toolAndZoomShortcutsEnabled
                onClicked: editor.openKeyboardHelp()
            }
        }
    }
}
