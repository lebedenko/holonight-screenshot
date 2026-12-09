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

    component PropertyColor: Button {
        id: swatch
        required property string key
        readonly property color value: sidebar.document.properties[key] ?? "transparent"
        text: value.a === 0 ? qsTr("None") : String(value)
        objectName: "editor-swatch-" + key
        onClicked: {
            colorPicker.key = key;
            colorPicker.begin(swatch, value.a === 0 ? sidebar.document.properties.color : value);
        }
        contentItem: Row {
            spacing: 6
            Rectangle {
                width: 16
                height: 16
                radius: 3
                color: swatch.value
                border.color: swatch.palette.mid
                anchors.verticalCenter: parent.verticalCenter
            }
            Label { text: swatch.text }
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
        Label { text: qsTr("Fill"); visible: fillControl.visible }
        RowLayout {
            id: fillControl
            visible: properties.tool === 2 || properties.tool === 3
            PropertyColor { key: "fill"; Accessible.name: qsTr("Fill color") }
            ToolButton {
                text: qsTr("Clear")
                onClicked: sidebar.document.setPropertyValue("fill", Qt.rgba(0, 0, 0, 0))
            }
        }
        Label {
            text: properties.hasStroke ? qsTr("Stroke") : qsTr("Color")
            visible: ink.visible
        }
        PropertyColor {
            id: ink
            key: "color"
            Accessible.name: qsTr("Annotation color")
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
