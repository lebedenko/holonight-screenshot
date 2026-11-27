pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

FocusScope {
    id: editor

    required property var workflow
    readonly property var document: workflow.document
    readonly property var tools: [qsTr("Select"), qsTr("Pen"), qsTr("Rectangle"), qsTr("Ellipse"),
        qsTr("Arrow"), qsTr("Text"), qsTr("Number"), qsTr("Blur")]
    readonly property color panelColor: Qt.tint(palette.window, Qt.alpha(palette.buttonText, 0.045))
    readonly property bool textFocused: canvas.textInputFocused || propertiesPanel.textInputFocused

    component IconButton: ToolButton {
        display: AbstractButton.IconOnly
        icon.width: 20
        icon.height: 20
    }

    focus: true
    Component.onCompleted: forceActiveFocus()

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
        sequences: [StandardKey.Undo]
        enabled: editor.document.canUndo && !editor.textFocused
        onActivated: editor.document.undo()
    }
    Shortcut {
        sequences: [StandardKey.Redo]
        enabled: editor.document.canRedo && !editor.textFocused
        onActivated: editor.document.redo()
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

            ToolButton {
                text: qsTr("Crop")
                enabled: !editor.document.busy
                onClicked: editor.document.startCrop()
            }
            ComboBox {
                objectName: "editor-zoom"
                Accessible.name: qsTr("Zoom")
                model: [qsTr("Fit")].concat(canvas.zoomLevels.map(level => qsTr("%1%").arg(level * 100)))
                currentIndex: canvas.zoomIndex
                onActivated: index => canvas.zoomIndex = index
            }
            IconButton {
                objectName: "editor-zoom-out"
                icon.source: "qrc:/screenshot/icons/minus.svg"
                Accessible.name: qsTr("Zoom out")
                enabled: canvas.zoomOutIndex > 0
                onClicked: if (enabled)
                    canvas.zoomIndex = canvas.zoomOutIndex
            }
            IconButton {
                objectName: "editor-zoom-in"
                icon.source: "qrc:/screenshot/icons/plus.svg"
                Accessible.name: qsTr("Zoom in")
                enabled: canvas.zoomInIndex > 0
                onClicked: if (enabled)
                    canvas.zoomIndex = canvas.zoomInIndex
            }

            Item { Layout.fillWidth: true }

            Button {
                text: qsTr("Copy")
                enabled: !editor.document.busy
                onClicked: editor.workflow.copy()
            }
            Button {
                text: editor.workflow.fixedSavePath ? qsTr("Save") : qsTr("Save…")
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
                document: editor.document
                tools: editor.tools
                panelColor: editor.panelColor
            }

            EditorCanvas {
                id: canvas
                document: editor.document
                showGuides: guides.checked
                onEditorFocusRequested: editor.forceActiveFocus()
            }

            EditorProperties {
                id: propertiesPanel
                document: editor.document
                tools: editor.tools
                panelColor: editor.panelColor
            }
        }

        RowLayout {
            Label {
                text: qsTr("%1 × %2 px").arg(editor.document.crop.width).arg(editor.document.crop.height)
            }
            Item { Layout.fillWidth: true }
            Label { text: editor.document.cropping ? qsTr("Crop mode") : qsTr("Annotation mode") }
            Button {
                visible: editor.document.cropping
                text: qsTr("Apply")
                highlighted: true
                onClicked: editor.document.applyCrop()
            }
            Button {
                visible: editor.document.cropping
                text: qsTr("Cancel")
                onClicked: editor.document.cancelCrop()
            }
            Button {
                visible: editor.document.editingText
                text: qsTr("Apply")
                highlighted: true
                onClicked: canvas.commitText()
            }
            Button {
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
