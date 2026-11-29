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
        qsTr("Arrow"), qsTr("Text"), qsTr("Number"), qsTr("Blur"), qsTr("Line"), qsTr("Annotation Box")]
    readonly property color panelColor: Qt.tint(palette.window, Qt.alpha(palette.buttonText, 0.045))
    readonly property bool textFocused: canvas.textInputFocused || propertiesPanel.textInputFocused

    readonly property bool dialogOpen: keyboardHelp.visible || propertiesPanel.colorDialogOpen
    readonly property bool toolAndZoomShortcutsEnabled: !document.busy && !textFocused
        && !zoom.popup.visible && !propertiesPanel.badgeStylePopupOpen && !editor.dialogOpen

    function openKeyboardHelp() {
        if (!toolAndZoomShortcutsEnabled)
            return;
        keyboardHelp.previousFocus = editor.Window.window.activeFocusItem;
        keyboardHelp.open();
    }

    component IconButton: ToolButton {
        display: AbstractButton.IconOnly
        icon.width: 20
        icon.height: 20
    }

    component ZoomButton: IconButton {
        id: button

        required property bool leftSegment
        required property real cornerRadius
        width: 44
        height: parent.height
        focusPolicy: Qt.StrongFocus
        hoverEnabled: true
        icon.color: button.enabled ? editor.palette.buttonText : editor.palette.disabled.buttonText

        background: Rectangle {
            topLeftRadius: button.leftSegment ? button.cornerRadius : 0
            bottomLeftRadius: topLeftRadius
            topRightRadius: button.leftSegment ? 0 : button.cornerRadius
            bottomRightRadius: topRightRadius
            color: button.enabled && (button.down || button.hovered)
                ? Qt.tint(editor.palette.button, Qt.alpha(editor.palette.highlight, button.down ? 0.24 : 0.12))
                : editor.palette.button

            Rectangle {
                anchors.fill: parent
                anchors.margins: 2
                visible: button.visualFocus
                radius: 4
                color: "transparent"
                border.color: editor.palette.highlight
                border.width: 2
            }
        }
    }

    focus: true
    Component.onCompleted: forceActiveFocus()

    Keys.priority: Keys.AfterItem
    Keys.onPressed: event => {
        if (editor.document.tool !== 0 || editor.document.busy || editor.textFocused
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

    Shortcut {
        id: copyShortcut
        sequences: [StandardKey.Copy]
        enabled: !editor.dialogOpen && !editor.document.busy && !editor.textFocused
        onActivated: editor.workflow.copy()
    }
    Shortcut {
        id: saveShortcut
        sequences: [StandardKey.Save]
        enabled: !editor.dialogOpen && !editor.document.busy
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
        sequences: ["Ctrl++", "Ctrl+Shift++"]
        enabled: editor.toolAndZoomShortcutsEnabled && canvas.zoomInIndex > 0
        onActivated: canvas.zoomIndex = canvas.zoomInIndex
    }
    Shortcut {
        sequence: "Ctrl+-"
        enabled: editor.toolAndZoomShortcutsEnabled && canvas.zoomOutIndex > 0
        onActivated: canvas.zoomIndex = canvas.zoomOutIndex
    }
    Shortcut {
        sequence: "Ctrl+0"
        enabled: editor.toolAndZoomShortcutsEnabled
        onActivated: canvas.zoomIndex = 0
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
            text: group.title
            font.bold: true
        }
        Repeater {
            model: group.rows

            RowLayout {
                id: shortcutRow

                required property var modelData
                Layout.fillWidth: true
                spacing: 16

                Label {
                    Layout.fillWidth: true
                    text: shortcutRow.modelData[0]
                    wrapMode: Text.Wrap
                }
                Label {
                    text: shortcutRow.modelData[1]
                }
            }
        }
    }

    Dialog {
        id: keyboardHelp
        objectName: "editor-keyboard-help"

        property Item previousFocus
        title: qsTr("Keyboard shortcuts")
        modal: true
        focus: true
        closePolicy: Popup.CloseOnEscape
        anchors.centerIn: Overlay.overlay
        width: Math.min(500, editor.width - 32)
        height: Math.min(implicitHeight, editor.height - 32)
        onClosed: {
            if (previousFocus)
                previousFocus.forceActiveFocus();
            previousFocus = null;
        }

        footer: Item {
            implicitHeight: closeHelp.implicitHeight + keyboardHelp.padding

            Button {
                id: closeHelp
                objectName: "editor-keyboard-help-close"
                anchors.right: parent.right
                anchors.rightMargin: keyboardHelp.rightPadding
                text: qsTr("Close")
                onClicked: keyboardHelp.close()
            }
        }

        contentItem: ScrollView {
            objectName: "editor-keyboard-help-scroll"
            clip: true
            contentWidth: availableWidth
            contentHeight: shortcutGroups.implicitHeight
            ScrollBar.vertical.policy: ScrollBar.AlwaysOn
            rightPadding: effectiveScrollBarWidth

            ColumnLayout {
                id: shortcutGroups
                width: parent.width
                spacing: 16

                ShortcutGroup {
                    title: qsTr("Tools")
                    rows: toolRail.shortcutRows
                }
                ShortcutGroup {
                    title: qsTr("Navigation")
                    rows: [
                        [qsTr("Zoom in"), "Ctrl++"],
                        [qsTr("Zoom out"), "Ctrl+-"],
                        [qsTr("Fit"), "Ctrl+0"],
                        [qsTr("Pan in Select mode"), qsTr("Arrow keys or H, J, K, L")]
                    ]
                }
                ShortcutGroup {
                    title: qsTr("Editing")
                    rows: [
                        [qsTr("Copy"), copyShortcut.nativeText],
                        [qsTr("Save"), saveShortcut.nativeText],
                        [qsTr("Undo"), qsTr("%1, Ctrl+U").arg(undoShortcut.nativeText)],
                        [qsTr("Redo"), qsTr("%1, Ctrl+R").arg(redoShortcut.nativeText)],
                        [qsTr("Delete selection"), qsTr("Delete")],
                        [qsTr("Apply crop or callout"), qsTr("Enter")],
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
                Accessible.name: qsTr("Zoom")
                model: [qsTr("Fit")].concat(canvas.zoomLevels.map(level => qsTr("%1%").arg(level * 100)))
                currentIndex: canvas.zoomIndex
                onActivated: index => canvas.zoomIndex = index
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
                        enabled: canvas.zoomOutIndex > 0
                        onClicked: if (enabled)
                            canvas.zoomIndex = canvas.zoomOutIndex
                    }
                    ZoomButton {
                        objectName: "editor-zoom-in"
                        leftSegment: false
                        cornerRadius: zoomButtons.cornerRadius
                        icon.source: "qrc:/screenshot/icons/plus.svg"
                        Accessible.name: qsTr("Zoom in")
                        enabled: canvas.zoomInIndex > 0
                        onClicked: if (enabled)
                            canvas.zoomIndex = canvas.zoomInIndex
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

            Button {
                objectName: "editor-copy"
                text: qsTr("Copy")
                display: AbstractButton.TextBesideIcon
                icon.source: "qrc:/screenshot/icons/copy.svg"
                enabled: !editor.document.busy
                onClicked: editor.workflow.copy()
            }
            Button {
                objectName: "editor-save"
                text: editor.workflow.fixedSavePath ? qsTr("Save") : qsTr("Save…")
                display: AbstractButton.TextBesideIcon
                icon.source: "qrc:/screenshot/icons/save.svg"
                enabled: !editor.document.busy
                onClicked: editor.workflow.save()
            }
            IconButton {
                icon.source: "qrc:/screenshot/icons/window-close.svg"
                Accessible.name: qsTr("Close editor")
                onClicked: editor.workflow.closeWindow()
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 6

            EditorToolRail {
                id: toolRail
                toolShortcutsEnabled: editor.toolAndZoomShortcutsEnabled
                document: editor.document
                tools: editor.tools
                panelColor: editor.panelColor
            }

            EditorCanvas {
                id: canvas
                document: editor.document
                showGuides: guides.checked
                onEditorFocusRequested: canvas.forceActiveFocus()
            }

            EditorProperties {
                id: propertiesPanel
                workflow: editor.workflow
                document: editor.document
                tools: editor.tools
                panelColor: editor.panelColor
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
                ToolTip.text: "?"
                ToolTip.visible: hovered
                enabled: editor.toolAndZoomShortcutsEnabled
                onClicked: editor.openKeyboardHelp()
            }
        }
    }
}
