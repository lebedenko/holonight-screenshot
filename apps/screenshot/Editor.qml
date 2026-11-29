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

    readonly property bool toolAndZoomShortcutsEnabled: !document.busy && !textFocused
        && !zoom.popup.visible && !propertiesPanel.popupOpen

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
                || zoom.popup.visible || (event.modifiers & ~Qt.KeypadModifier) !== Qt.NoModifier)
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
        sequences: [StandardKey.Copy]
        enabled: !editor.document.busy && !editor.textFocused
        onActivated: editor.workflow.copy()
    }
    Shortcut {
        sequences: [StandardKey.Save]
        enabled: !editor.document.busy
        onActivated: editor.workflow.save()
    }
    Shortcut {
        sequences: [StandardKey.Undo, "Ctrl+U"]
        enabled: editor.document.canUndo && !editor.textFocused
        onActivated: editor.document.undo()
    }
    Shortcut {
        sequences: [StandardKey.Redo, "Ctrl+R"]
        enabled: editor.document.canRedo && !editor.textFocused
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
        enabled: !editor.document.busy && !editor.textFocused
        onActivated: editor.document.deleteSelection()
    }
    Shortcut {
        sequences: ["Return", "Enter"]
        enabled: editor.document.cropping
        onActivated: editor.document.applyCrop()
    }
    Shortcut {
        sequences: ["Ctrl+Return", "Ctrl+Enter"]
        enabled: editor.document.editingText
        onActivated: canvas.commitText()
    }
    Shortcut {
        sequence: "Escape"
        enabled: editor.document.busy
        onActivated: {
            if (editor.document.editingText)
                editor.document.cancelText();
            else if (editor.document.cropping)
                editor.document.cancelCrop();
            else
                editor.document.cancelGesture();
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
                document: editor.document
                tools: editor.tools
                panelColor: editor.panelColor
            }
        }

        RowLayout {
            objectName: "editor-footer"
            Layout.minimumHeight: Math.max(applyCrop.implicitHeight, cancelCrop.implicitHeight,
                applyText.implicitHeight, cancelText.implicitHeight, guides.implicitHeight)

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
                text: qsTr("Show guides")
            }
        }
    }
}
