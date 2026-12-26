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
        required property color outline
        implicitWidth: 18
        implicitHeight: 18
        radius: 4
        color: control.palette.base

        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: parent.ink
            // A single stroke keeps both edges concentric at fractional scales.
            border.width: 2
            border.pixelAligned: false
            border.color: parent.outline.a < 1 ? parent.outline
                : Qt.tint(parent.outline, Qt.alpha(indicators.ink(parent.outline), 0.45))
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

    EditorIndicatorPalette { id: indicators; target: control }

    Layout.fillWidth: true
    spacing: 4

    Button {
        id: field
        objectName: "editor-swatch-" + control.propertyKey
        Layout.fillWidth: true
        text: control.noFill ? qsTr("No fill") : control.colorLabel(control.value)
        Accessible.name: qsTr("%1: %2").arg(control.label).arg(text)
        onClicked: control.customRequested(field)

        background: InteractionSurface {
            id: fieldSurface
            control: field
            baseFill: true
            implicitHeight: 36
            radius: 7
        }

        contentItem: RowLayout {
            Swatch {
                outline: field.palette.mid
                ink: control.value
                slashed: control.noFill
            }
            Label {
                Layout.fillWidth: true
                text: field.text
                color: fieldSurface.foreground
                elide: Text.ElideRight
            }
            Label {
                text: "▾"
                color: fieldSurface.foreground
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

                EditorIndicatorPalette { id: presetColors; target: preset }

                background: InteractionSurface {
                    control: preset
                    flat: true
                    // The hit target stretches to fill the row, but the feedback stays circular.
                    anchors.centerIn: parent
                    width: Math.min(preset.width, preset.height)
                    height: width
                    radius: width / 2
                    // Leave room for both rings even at the 32 px minimum.
                    focusInset: -1

                    Rectangle {
                        objectName: "preset-selection"
                        anchors.centerIn: parent
                        width: 32
                        height: 32
                        radius: width / 2
                        color: "transparent"
                        border.color: presetColors.edge
                        border.width: preset.enabled && preset.selected ? 1 : 0

                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: 1
                            radius: width / 2
                            color: "transparent"
                            border.color: presetColors.accent
                            border.width: parent.border.width * 2
                        }

                        Swatch {
                            anchors.centerIn: parent
                            width: 26
                            height: 26
                            radius: width / 2
                            ink: preset.swatchColor
                            slashed: preset.slashed
                            outline: presetColors.border

                            Label {
                                anchors.centerIn: parent
                                visible: preset.selected && !preset.slashed
                                text: "✓"
                                font.weight: Font.Bold
                                objectName: "preset-check"
                                color: presetColors.ink(preset.swatchColor)
                            }
                        }
                    }
                }
            }
        }
    }
}
