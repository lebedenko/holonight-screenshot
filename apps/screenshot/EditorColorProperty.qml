pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: control

    required property string propertyKey
    required property string label
    required property color value
    readonly property bool isFill: propertyKey === "fill"
    readonly property bool noFill: isFill && value.a === 0
    signal colorChosen(color color)
    signal customRequested(Item field)

    function colorLabel(color: color): string {
        const byte = component => Math.round(component * 255).toString(16).padStart(2, "0").toUpperCase();
        return "#" + (color.a < 1 ? byte(color.a) : "") + byte(color.r) + byte(color.g) + byte(color.b);
    }

    component Swatch: Rectangle {
        required property color ink
        property bool slashed: false
        property color outline: control.palette.mid
        implicitWidth: 18
        implicitHeight: 18
        radius: 4
        color: control.palette.base
        border.color: outline

        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: parent.ink
            border.color: parent.outline
        }
        Rectangle {
            anchors.centerIn: parent
            visible: parent.slashed
            width: parent.width - 2
            height: 1
            rotation: -45
            color: control.palette.text
            antialiasing: true
        }
    }

    Layout.fillWidth: true
    spacing: 4

    Button {
        id: field
        objectName: "editor-swatch-" + control.propertyKey
        Layout.fillWidth: true
        text: control.noFill ? qsTr("No fill") : control.colorLabel(control.value)
        Accessible.name: qsTr("%1: %2").arg(control.label).arg(text)
        onClicked: control.customRequested(field)

        background: Rectangle {
            implicitHeight: 36
            radius: 7
            color: field.hovered || field.down ? field.palette.button : field.palette.base
            border.color: field.visualFocus ? field.palette.highlight : field.palette.mid
            border.width: field.visualFocus ? 2 : 1
        }

        contentItem: RowLayout {
            Swatch {
                ink: control.value
                slashed: control.noFill
            }
            Label {
                Layout.fillWidth: true
                text: field.text
                color: field.palette.buttonText
                elide: Text.ElideRight
            }
            Label {
                text: "▾"
                color: field.palette.buttonText
            }
        }
    }

    RowLayout {
        objectName: "editor-swatches-" + control.propertyKey
        Layout.fillWidth: true
        spacing: 2

        Repeater {
            model: [
                { name: qsTr("Black"), color: "#000000" },
                { name: qsTr("White"), color: "#ffffff" },
                { name: qsTr("Red"), color: "#ff0000" },
                { name: qsTr("Yellow"), color: "#ffff00" },
                { name: qsTr("Cyan"), color: "#00ffff" },
                { name: qsTr("HoloNight purple"), color: "#c178f1" }
            ].concat(control.isFill ? [{ name: qsTr("No fill"), color: "transparent" }] : [])

            ToolButton {
                id: preset
                required property var modelData
                readonly property bool slashed: modelData.color === "transparent"
                readonly property color swatchColor: Qt.color(modelData.color)
                readonly property bool selected: slashed ? control.noFill : Qt.colorEqual(swatchColor, control.value)
                objectName: slashed ? "editor-clear-fill"
                    : "editor-color-preset-" + control.propertyKey + "-" + modelData.color
                Accessible.name: qsTr("%1: %2").arg(control.label).arg(modelData.name)
                Accessible.checkable: true
                Accessible.checked: selected
                Layout.fillWidth: true
                Layout.minimumWidth: 32
                implicitWidth: 34
                implicitHeight: 34
                padding: 0
                focusPolicy: Qt.StrongFocus
                hoverEnabled: true
                ToolTip.text: Accessible.name
                ToolTip.delay: 500
                ToolTip.visible: hovered || visualFocus
                onClicked: control.colorChosen(swatchColor)

                background: Rectangle {
                    radius: Math.min(width, height) / 2
                    color: preset.hovered || preset.down ? preset.palette.button : "transparent"
                    border.color: preset.visualFocus ? preset.palette.windowText : "transparent"
                    border.width: 2

                    Rectangle {
                        anchors.centerIn: parent
                        width: 32
                        height: 32
                        radius: Math.min(width, height) / 2
                        color: "transparent"
                        border.color: preset.palette.highlight
                        border.width: preset.selected ? 2 : 0

                        Swatch {
                            anchors.centerIn: parent
                            width: 26
                            height: 26
                            radius: width / 2
                            ink: preset.swatchColor
                            slashed: preset.slashed
                            outline: slashed ? control.palette.mid : Qt.alpha(control.palette.mid, 0.35)

                            Label {
                                anchors.centerIn: parent
                                visible: preset.selected && !preset.slashed
                                text: "✓"
                                font.weight: Font.Bold
                                color: (0.213 * preset.swatchColor.r + 0.715 * preset.swatchColor.g
                                    + 0.072 * preset.swatchColor.b) > 0.5 ? "black" : "white"
                            }
                        }
                    }
                }
            }
        }
    }
}
