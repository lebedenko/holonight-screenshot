pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Controls.impl as Impl

ScrollView {
    id: sidebar

    required property var workflow
    required property var document
    required property var tools
    required property var toolBindings

    readonly property bool textInputFocused: widthControl.inputFocused
        || radiusControl.inputFocused || sizeControl.inputFocused || strengthControl.inputFocused
    readonly property bool controlPopupOpen: obscureMode.popup.visible
    readonly property bool dialogOpen: colorPicker.visible || fontPicker.visible
    readonly property real scrollOffset: (contentItem as Flickable)?.contentY ?? 0

    readonly property int tool: document.propertyTool
    readonly property var style: document.properties
    readonly property bool hasStroke: (tool >= 1 && tool <= 4) || tool === 8
    readonly property bool hasFill: tool === 2 || tool === 3
    readonly property bool hasFont: tool === 5 || tool === 6 || tool === 9
    readonly property bool hasSelection: document.selection.width > 0
    readonly property var toolBinding: toolBindings.find(binding => binding.tool === tool)

    component Section: ColumnLayout {
        required property string title
        Layout.fillWidth: true
        spacing: 6

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Qt.alpha(sidebar.palette.mid, 0.55)
        }
        Label {
            text: parent.title
            font.weight: Font.DemiBold
        }
    }

    component VisualChoice: Button {
        id: choice
        readonly property color ink: checked ? palette.highlightedText : palette.buttonText
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        checkable: true
        autoExclusive: true

        background: Rectangle {
            implicitHeight: 36
            radius: 4
            color: choice.checked ? choice.palette.highlight
                : (choice.hovered || choice.down ? choice.palette.midlight : choice.palette.button)
            border.color: choice.visualFocus ? choice.ink : choice.palette.mid
            border.width: choice.visualFocus ? 2 : 1
        }
    }

    component PropertyNumber: RowLayout {
        id: row
        required property string key
        required property string label
        required property string controlName
        property int minimum: 1
        readonly property alias inputFocused: spin.activeFocus
        Layout.fillWidth: true

        Label {
            Layout.fillWidth: true
            text: row.label
            wrapMode: Text.WordWrap
        }
        SpinBox {
            id: spin
            objectName: row.controlName
            Accessible.name: row.label
            editable: true
            from: row.minimum
            to: 256
            value: sidebar.style[row.key] ?? from
            onValueModified: sidebar.document.setPropertyValue(row.key, value)
        }
    }

    EditorColorDialog {
        id: colorPicker
        key: ""
        workflow: sidebar.workflow
        scrollOffset: sidebar.scrollOffset
        onColorAccepted: color => sidebar.document.setPropertyValue(key, color)
    }

    EditorFontDialog {
        id: fontPicker
        scrollOffset: sidebar.scrollOffset
        onFontAccepted: (family, weight, italic, size) =>
            sidebar.document.setFontProperties(family, weight, italic, size)
    }

    Connections {
        target: sidebar.document
        function onChanged() { sidebar.closePickers(); }
    }

    function closePickers() {
        if (colorPicker.visible)
            colorPicker.dismiss(false);
        if (fontPicker.visible)
            fontPicker.dismiss(false);
    }

    onDocumentChanged: closePickers()

    Layout.preferredWidth: 240
    Layout.fillHeight: true
    leftPadding: 12
    rightPadding: 12
    topPadding: 12
    bottomPadding: 12
    contentWidth: availableWidth
    clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
    background: Rectangle {
        color: Qt.tint(sidebar.palette.window, Qt.alpha(sidebar.palette.buttonText, 0.045))
        radius: 6
    }

    ColumnLayout {
        width: sidebar.availableWidth
        enabled: !sidebar.document.busy
        spacing: 8

        RowLayout {
            Layout.fillWidth: true

            Impl.IconImage {
                Layout.preferredWidth: 20
                Layout.preferredHeight: 20
                source: "qrc:/screenshot/icons/" + (sidebar.toolBinding?.icon ?? "select") + ".svg"
                color: sidebar.palette.windowText
            }
            Label {
                Layout.fillWidth: true
                text: sidebar.tools[sidebar.tool] ?? ""
                font.bold: true
                wrapMode: Text.WordWrap
            }
            Label {
                text: sidebar.toolBinding?.shortcut ?? ""
                color: sidebar.palette.windowText
            }
        }

        Section { title: qsTr("Fill"); visible: sidebar.hasFill }

        EditorColorProperty {
            propertyKey: "fill"
            label: qsTr("Fill")
            value: sidebar.style.fill ?? "transparent"
            visible: sidebar.hasFill
            onColorChosen: color => sidebar.document.setPropertyValue(propertyKey, color)
            onCustomRequested: field => {
                colorPicker.key = propertyKey;
                colorPicker.begin(field, value, noFill ? sidebar.style.color : value);
            }
        }

        Section { title: qsTr("Appearance"); visible: sidebar.tool === 6 }

        RowLayout {
            Layout.fillWidth: true
            visible: sidebar.tool === 6

            Repeater {
                model: [qsTr("Circle"), qsTr("Rounded square")]
                delegate: VisualChoice {
                    id: shape
                    required property int index
                    required property string modelData
                    objectName: "editor-badge-shape-" + index
                    Layout.fillHeight: true
                    text: modelData
                    checked: Boolean(sidebar.style.square) === (index === 1)
                    onClicked: sidebar.document.setPropertyValue("square", index === 1)

                    contentItem: ColumnLayout {
                        Rectangle {
                            Layout.alignment: Qt.AlignHCenter
                            implicitWidth: 20
                            implicitHeight: 20
                            radius: shape.index === 0 ? 10 : 4
                            color: shape.ink
                        }
                        Label {
                            Layout.fillWidth: true
                            text: shape.text
                            color: shape.ink
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }
        }

        PropertyNumber {
            id: sizeControl
            controlName: "editor-badge-size"
            key: "size"
            label: qsTr("Badge size (px)")
            visible: sidebar.tool === 6
        }
        Slider {
            objectName: "editor-badge-size-slider"
            Layout.fillWidth: true
            visible: sizeControl.visible
            Accessible.name: sizeControl.label
            from: 1
            to: 256
            stepSize: 1
            live: false
            value: sidebar.style.size ?? from
            onMoved: {
                if (!pressed)
                    sidebar.document.setPropertyValue("size", value);
            }
            onPressedChanged: {
                if (!pressed)
                    sidebar.document.setPropertyValue("size", value);
            }
        }

        Section {
            title: sidebar.hasStroke ? qsTr("Stroke") : qsTr("Color")
            visible: sidebar.hasStroke || sidebar.tool === 5 || sidebar.tool === 9
        }

        EditorColorProperty {
            propertyKey: "color"
            label: sidebar.hasStroke ? qsTr("Stroke") : qsTr("Color")
            value: sidebar.style.color ?? "transparent"
            visible: sidebar.hasStroke || sidebar.hasFont
            onColorChosen: color => sidebar.document.setPropertyValue(propertyKey, color)
            onCustomRequested: field => {
                colorPicker.key = propertyKey;
                colorPicker.begin(field, value, value);
            }
        }

        Section { title: qsTr("Typography"); visible: sidebar.hasFont }

        Button {
            id: fontButton
            objectName: "editor-font-button"
            Layout.fillWidth: true
            readonly property var fontWeight: fontPicker.namedWeights.find(option => option.value === sidebar.style.weight)
            visible: sidebar.hasFont
            text: sidebar.style.family ?? ""
            Accessible.name: qsTr("%1, %2").arg(text).arg(fontDetails.text)
            onClicked: fontPicker.begin(fontButton, sidebar.style, sidebar.tool === 6)

            contentItem: ColumnLayout {
                Label {
                    Layout.fillWidth: true
                    text: fontButton.text
                    color: fontButton.palette.buttonText
                    elide: Text.ElideRight
                }
                Label {
                    id: fontDetails
                    Layout.fillWidth: true
                    color: fontButton.palette.buttonText
                    wrapMode: Text.WordWrap
                    text: {
                        const weight = fontButton.fontWeight?.label ?? qsTr("Custom (%1)").arg(sidebar.style.weight ?? "");
                        const posture = sidebar.style.italic ? qsTr("Italic") : qsTr("Upright");
                        return sidebar.tool === 6 ? qsTr("%1 · %2").arg(weight).arg(posture)
                            : qsTr("%1 · %2 · %3 px").arg(weight).arg(posture).arg(sidebar.style.size ?? "");
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: sidebar.hasStroke
            spacing: 2

            Repeater {
                model: [1, 3, 5, 8, 12]
                delegate: VisualChoice {
                    id: stroke
                    required property int modelData
                    objectName: "editor-stroke-preset-" + modelData
                    text: qsTr("%1 px").arg(modelData)
                    Accessible.name: qsTr("Stroke width: %1").arg(text)
                    checked: sidebar.style.width === modelData
                    onClicked: sidebar.document.setPropertyValue("width", modelData)

                    contentItem: ColumnLayout {
                        spacing: 3
                        Item {
                            Layout.fillWidth: true
                            implicitHeight: 12
                            Rectangle {
                                anchors.centerIn: parent
                                width: parent.width
                                height: stroke.modelData
                                radius: height / 2
                                color: stroke.ink
                            }
                        }
                        Label {
                            Layout.alignment: Qt.AlignHCenter
                            // The section's precise input supplies the source-pixel unit.
                            text: stroke.modelData
                            color: stroke.ink
                        }
                    }
                }
            }
        }

        PropertyNumber {
            id: widthControl
            controlName: "editor-stroke-width"
            key: "width"
            label: qsTr("Width (px)")
            visible: sidebar.hasStroke
        }
        PropertyNumber {
            id: radiusControl
            controlName: "editor-corner-radius"
            key: "radius"
            minimum: 0
            label: qsTr("Corner radius (px)")
            visible: sidebar.tool === 2
        }

        Section { title: qsTr("Mode"); visible: sidebar.tool === 7 }

        ComboBox {
            id: obscureMode
            objectName: "editor-obscure-mode"
            Layout.fillWidth: true
            Accessible.name: qsTr("Obscure mode")
            visible: sidebar.tool === 7
            model: [qsTr("Blur"), qsTr("Redact")]
            currentIndex: sidebar.style.redact ? 1 : 0
            onActivated: index => sidebar.document.setPropertyValue("redact", index === 1)
        }
        PropertyNumber {
            id: strengthControl
            controlName: "editor-blur-strength"
            key: "strength"
            label: qsTr("Blur strength (px)")
            visible: sidebar.tool === 7 && !sidebar.style.redact
        }

        RowLayout {
            visible: sidebar.hasSelection
            Button {
                text: qsTr("Edit text")
                visible: sidebar.tool === 5
                onClicked: sidebar.document.editSelectedText()
            }
            Button {
                text: qsTr("Delete")
                onClicked: sidebar.document.deleteSelection()
            }
        }
    }
}
