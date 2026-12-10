pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ScrollView {
    id: sidebar

    required property var workflow
    required property var document
    required property var tools
    required property color panelColor
    readonly property bool textInputFocused: widthControl.activeFocus
        || radiusControl.activeFocus || sizeControl.activeFocus || strengthControl.activeFocus

    readonly property bool dialogOpen: colorPicker.visible || fontPicker.visible
    readonly property bool badgeStylePopupOpen: badgeStyle.popup.visible

    component PropertyNumber: SpinBox {
        required property string key
        editable: true
        from: 1
        to: 256
        value: sidebar.document.properties[key] ?? from
        onValueModified: sidebar.document.setPropertyValue(key, value)
    }

    component PropertyColors: GridLayout {
        id: colors
        required property string key
        required property string label
        readonly property color value: sidebar.document.properties[key] ?? "transparent"
        readonly property bool cleared: key === "fill" && value.a === 0
        readonly property var presets: [
            { name: qsTr("%1: Black").arg(label), color: "#000000", check: "white" },
            { name: qsTr("%1: White").arg(label), color: "#ffffff", check: "black" },
            { name: qsTr("%1: Red").arg(label), color: "#ff0000", check: "black" },
            { name: qsTr("%1: Yellow").arg(label), color: "#ffff00", check: "black" },
            { name: qsTr("%1: Cyan").arg(label), color: "#00ffff", check: "black" },
            { name: qsTr("%1: HoloNight purple").arg(label), color: "#c178f1", check: "black" }
        ]
        readonly property bool customSelected: !cleared
            && !presets.some(preset => Qt.colorEqual(preset.color, value))

        columns: 4
        columnSpacing: 4
        rowSpacing: 4

        Repeater {
            model: colors.presets
            delegate: ColorButton {
                required property var modelData
                objectName: "editor-color-preset-" + colors.key + "-" + modelData.color
                Accessible.name: modelData.name
                swatchColor: Qt.color(modelData.color)
                checkColor: modelData.check
                selected: Qt.colorEqual(swatchColor, colors.value)
                onClicked: sidebar.document.setPropertyValue(colors.key, swatchColor)
            }
        }

        ColorButton {
            id: custom
            objectName: "editor-swatch-" + colors.key
            Accessible.name: qsTr("%1: Custom color").arg(colors.label)
            customColor: true
            selected: colors.customSelected
            swatchColor: colors.value
            icon.source: "icons/palette.svg"
            icon.width: 18
            icon.height: 18
            icon.color: palette.buttonText
            onClicked: {
                colorPicker.key = colors.key;
                colorPicker.begin(custom, colors.cleared ? sidebar.document.properties.color : colors.value);
            }
        }
    }

    component ColorButton: ToolButton {
        id: button
        required property color swatchColor
        required property bool selected
        property bool customColor: false
        property color checkColor: "black"

        implicitWidth: 36
        implicitHeight: 36
        padding: 0
        display: AbstractButton.IconOnly
        focusPolicy: Qt.StrongFocus
        hoverEnabled: true
        ToolTip.text: Accessible.name
        ToolTip.visible: hovered || visualFocus

        background: Rectangle {
            radius: 5
            color: button.hovered || button.down ? button.palette.button : "transparent"
            border.color: button.palette.windowText
            border.width: button.visualFocus ? 2 : 0

            Rectangle {
                anchors.centerIn: parent
                width: 28
                height: width
                radius: width / 2
                color: "transparent"
                border.color: button.palette.highlight
                border.width: button.selected ? 2 : 0
                antialiasing: true

                Rectangle {
                    anchors.centerIn: parent
                    width: 20
                    height: width
                    radius: width / 2
                    visible: !button.customColor
                    color: button.swatchColor
                    border.color: button.palette.mid
                    antialiasing: true

                    Label {
                        anchors.centerIn: parent
                        visible: button.selected
                        text: "✓"
                        color: button.checkColor
                        font.bold: true
                    }
                }
            }
        }

        Rectangle {
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 4
            width: 10
            height: width
            radius: width / 2
            visible: button.customColor && button.selected
            color: button.palette.base
            antialiasing: true

            Rectangle {
                anchors.fill: parent
                radius: parent.radius
                color: button.swatchColor
                border.color: button.palette.mid
                antialiasing: true
            }
        }
    }

    EditorColorDialog {
        id: colorPicker
        property string key
        workflow: sidebar.workflow
        onColorAccepted: color => sidebar.document.setPropertyValue(colorPicker.key, color)
    }

    EditorFontDialog {
        id: fontPicker
        onFontAccepted: (family, weight, italic, size) =>
            sidebar.document.setFontProperties(family, weight, italic, size)
    }

    Layout.preferredWidth: 208
    padding: 12
    background: Rectangle {
        color: sidebar.panelColor
        radius: 6
    }
    Layout.fillHeight: true
    contentWidth: availableWidth
    clip: true

    ColumnLayout {
        width: sidebar.availableWidth
        enabled: !sidebar.document.busy
        readonly property int tool: sidebar.document.propertyTool
        readonly property bool hasStroke: (tool > 0 && tool <= 4) || tool === 8
        id: properties

        RowLayout {
            Label {
                Layout.fillWidth: true
                text: sidebar.tools[properties.tool] ?? ""
                font.bold: true
            }
            ToolButton {
                text: qsTr("Delete")
                visible: sidebar.document.selection.width > 0
                onClicked: sidebar.document.deleteSelection()
            }
        }
        RowLayout {
            visible: fillControl.visible
            Label { text: fillControl.label }
            ToolButton {
                objectName: "editor-clear-fill"
                text: qsTr("Clear")
                Accessible.name: qsTr("Clear fill")
                ToolTip.text: Accessible.name
                ToolTip.visible: hovered || visualFocus
                onClicked: sidebar.document.setPropertyValue("fill", Qt.rgba(0, 0, 0, 0))
            }
        }
        PropertyColors {
            id: fillControl
            key: "fill"
            label: qsTr("Fill")
            visible: properties.tool === 2 || properties.tool === 3
        }
        Label {
            text: ink.label
            visible: ink.visible
        }
        PropertyColors {
            id: ink
            key: "color"
            label: properties.hasStroke ? qsTr("Stroke") : qsTr("Color")
            visible: properties.hasStroke || properties.tool === 5 || properties.tool === 6 || properties.tool === 9
        }
        Label { text: qsTr("Stroke width"); visible: widthControl.visible }
        PropertyNumber {
            id: widthControl
            objectName: "editor-stroke-width"
            key: "width"
            Accessible.name: qsTr("Stroke width")
            visible: properties.hasStroke
        }
        Label { text: qsTr("Corner radius"); visible: radiusControl.visible }
        PropertyNumber {
            id: radiusControl
            key: "radius"
            from: 0
            Accessible.name: qsTr("Corner radius")
            visible: properties.tool === 2
        }
        Button {
            text: qsTr("Edit text")
            visible: properties.tool === 5 && sidebar.document.selection.width > 0
            onClicked: sidebar.document.editSelectedText()
        }
        Button {
            id: fontButton
            objectName: "editor-font-button"
            text: qsTr("Font…")
            visible: properties.tool === 5 || properties.tool === 6 || properties.tool === 9
            onClicked: fontPicker.begin(fontButton, sidebar.document.properties, properties.tool === 6)
        }
        ComboBox {
            id: badgeStyle
            visible: properties.tool === 6
            Accessible.name: qsTr("Number badge style")
            model: [qsTr("Circle"), qsTr("Rounded square")]
            currentIndex: sidebar.document.properties.square ? 1 : 0
            onActivated: index => sidebar.document.setPropertyValue("square", index === 1)
        }
        Label { text: qsTr("Badge size"); visible: sizeControl.visible }
        PropertyNumber {
            id: sizeControl
            key: "size"
            Accessible.name: qsTr("Badge size")
            visible: properties.tool === 6
        }
        Label { text: qsTr("Mode"); visible: obscureMode.visible }
        ComboBox {
            id: obscureMode
            objectName: "editor-obscure-mode"
            Accessible.name: qsTr("Obscure mode")
            visible: properties.tool === 7
            model: [qsTr("Blur"), qsTr("Redact")]
            currentIndex: sidebar.document.properties.redact ? 1 : 0
            onActivated: index => sidebar.document.setPropertyValue("redact", index === 1)
        }
        Label { text: qsTr("Blur strength"); visible: strengthControl.visible }
        PropertyNumber {
            id: strengthControl
            objectName: "editor-blur-strength"
            key: "strength"
            Accessible.name: qsTr("Blur strength")
            visible: properties.tool === 7 && !sidebar.document.properties.redact
        }
    }
}
