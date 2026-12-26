pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Controls.impl as Impl

ScrollView {
    id: sidebar

    readonly property int panelWidth: 264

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
        id: section
        required property string title
        property int dividerSpacing: 4
        Layout.fillWidth: true
        spacing: 7

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            Layout.topMargin: section.dividerSpacing
            color: Qt.alpha(sidebar.palette.mid, 0.45)
        }
        Label {
            text: section.title
            font.weight: Font.DemiBold
        }
    }

    component VisualChoice: Button {
        id: choice
        readonly property color ink: choiceSurface.foreground
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        checkable: true
        autoExclusive: true

        background: InteractionSurface {
            id: choiceSurface
            control: choice
            selected: choice.checked
            implicitHeight: 36
            radius: 7
        }
    }

    component PropertyNumber: RowLayout {
        id: row
        required property string key
        required property string label
        required property string controlName
        property int minimum: 1
        required property string unitName
        readonly property alias inputFocused: spin.activeFocus
        Layout.fillWidth: true

        Label {
            Layout.fillWidth: true
            text: row.label
            wrapMode: Text.WordWrap
        }
        SpinBox {
            id: spin
            Layout.preferredWidth: 112
            objectName: row.controlName
            Accessible.name: row.unitName
            editable: true
            from: row.minimum
            to: 256
            value: sidebar.style[row.key] ?? from
            onValueModified: sidebar.document.setPropertyValue(row.key, value)

            // Keep the unit separate from the locale-aware numeric input.
            contentItem: TextField {
                id: input
                // Fusion reserves space for both arrows on one side. Keep its
                // text geometry but let the SpinBox handle both step targets.
                containmentMask: QtObject {
                    function contains(point: point): bool {
                        if (point.x < 0 || point.x >= input.width || point.y < 0 || point.y >= input.height)
                            return false;
                        const x = input.x + point.x;
                        return x >= spin.down.indicator.width + 1 && x < spin.width - spin.up.indicator.width - 1;
                    }
                }
                background: null
                padding: 0
                leftPadding: 0
                text: spin.displayText
                font: spin.font
                color: spin.palette.text
                selectionColor: spin.palette.highlight
                selectedTextColor: spin.palette.highlightedText
                horizontalAlignment: Qt.AlignHCenter
                verticalAlignment: Qt.AlignVCenter
                rightPadding: unit.implicitWidth + 3
                selectByMouse: true
                validator: spin.validator
                inputMethodHints: spin.inputMethodHints

                Label {
                    id: unit
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("px")
                    color: spin.palette.text
                }
            }

            background: InteractionSurface {
                control: spin
                focusOverlay: true
                baseFill: true
                pressed: false
                hovered: spin.hovered && !spin.up.hovered && !spin.down.hovered
                implicitWidth: 116
                implicitHeight: 32
                radius: 7
            }

            up.indicator: StepIndicator {
                x: spin.mirrored ? 1 : spin.width - width - 1
                text: "+"
                pressed: spin.up.pressed
                stepHovered: spin.up.hovered
            }

            down.indicator: StepIndicator {
                x: spin.mirrored ? spin.width - width - 1 : 1
                text: "−"
                pressed: spin.down.pressed
                stepHovered: spin.down.hovered
            }
        }
    }

    component StepIndicator: Label {
        id: step
        required property bool pressed
        required property bool stepHovered
        color: stepSurface.foreground
        y: 1
        width: 25
        height: parent.height - 2
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        background: InteractionSurface {
            id: stepSurface
            control: step
            radius: 6
            outlined: false
            pressed: step.pressed
            hovered: step.stepHovered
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

    Layout.minimumWidth: panelWidth
    Layout.preferredWidth: panelWidth
    Layout.maximumWidth: panelWidth
    Layout.fillHeight: true
    padding: 12
    contentWidth: availableWidth
    clip: true
    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
    background: Rectangle {
        color: Qt.tint(sidebar.palette.window, Qt.alpha(sidebar.palette.buttonText, 0.045))
        radius: 6
    }

    Connections {
        target: sidebar.Window.window
        function onActiveFocusItemChanged() {
            const field = sidebar.Window.window?.activeFocusItem;
            const flickable = sidebar.contentItem as Flickable;
            for (let item = field; item && flickable; item = item.parent) {
                if (item !== fields)
                    continue;
                const top = field.mapToItem(flickable.contentItem, 0, 0).y;
                const bottom = top + field.height;
                const viewportBottom = flickable.contentY + flickable.height;
                if (top < flickable.contentY)
                    flickable.contentY = top;
                else if (bottom > viewportBottom)
                    flickable.contentY = bottom - flickable.height;
                break;
            }
        }
    }

    ColumnLayout {
        id: fields
        width: sidebar.availableWidth
        enabled: !sidebar.document.busy
        spacing: 6

        RowLayout {
            Layout.fillWidth: true

            spacing: 9

            Rectangle {
                implicitWidth: 36
                implicitHeight: 36
                radius: 9
                color: Qt.tint(sidebar.palette.window, Qt.alpha(sidebar.palette.highlight, 0.16))

                Impl.IconImage {
                    anchors.centerIn: parent
                    width: 20
                    height: 20
                    source: "qrc:/screenshot/icons/" + (sidebar.toolBinding?.icon ?? "select") + ".svg"
                    color: sidebar.palette.windowText
                }
            }
            Label {
                Layout.fillWidth: true
                objectName: "editor-tool-title"
                text: sidebar.tools[sidebar.tool] ?? ""
                font.weight: Font.DemiBold
                font.pointSize: 14
                wrapMode: Text.WordWrap
            }
            Label {
                text: sidebar.toolBinding?.shortcut ?? ""
                visible: text.length > 0
                leftPadding: 8
                rightPadding: 8
                topPadding: 4
                bottomPadding: 4
                color: sidebar.palette.windowText
                background: Rectangle {
                    radius: 5
                    color: sidebar.palette.base
                    border.color: sidebar.palette.mid
                }
            }
        }

        Label {
            objectName: "editor-inspector-context"
            Layout.fillWidth: true
            visible: !sidebar.document.cropping
            text: sidebar.document.hasSelection ? qsTr("Selected mark")
                : sidebar.tool === 0 ? qsTr("Select a mark on the canvas to edit its properties.")
                : qsTr("Tool defaults")
            wrapMode: Text.WordWrap
            color: sidebar.palette.placeholderText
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

        Section {
            title: sidebar.hasStroke ? qsTr("Stroke") : qsTr("Color")
            dividerSpacing: sidebar.hasFill ? 12 : 4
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

        RowLayout {
            Layout.fillWidth: true
            visible: sidebar.tool === 6

            Label {
                text: qsTr("Shape")
            }

            Repeater {
                model: [qsTr("Circle"), qsTr("Rounded square")]
                delegate: VisualChoice {
                    id: shape
                    required property int index
                    required property string modelData
                    objectName: "editor-badge-shape-" + index
                    Layout.fillHeight: true
                    padding: 6
                    text: modelData
                    checked: Boolean(sidebar.style.square) === (index === 1)
                    onClicked: sidebar.document.setPropertyValue("square", index === 1)

                    ToolTip.text: text
                    ToolTip.delay: 500
                    ToolTip.visible: hovered || visualFocus

                    contentItem: Item {
                        Rectangle {
                            anchors.centerIn: parent
                            width: 22
                            height: 22
                            radius: shape.index === 0 ? 11 : 5
                            color: "transparent"
                            border.color: shape.ink

                            Label {
                                anchors.centerIn: parent
                                text: "1"
                                color: shape.ink
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                }
            }
        }

        PropertyNumber {
            id: sizeControl
            controlName: "editor-badge-size"
            key: "size"
            label: qsTr("Badge size")
            unitName: qsTr("Badge size in source pixels")
            visible: sidebar.tool === 6
        }
        Slider {
            objectName: "editor-badge-size-slider"
            Layout.fillWidth: true
            visible: sizeControl.visible
            Accessible.name: sizeControl.unitName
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

        Section { title: qsTr("Typography"); visible: sidebar.hasFont }

        Button {
            id: fontButton
            objectName: "editor-font-button"
            Layout.fillWidth: true
            readonly property var fontWeight: fontPicker.namedWeights.find(option => option.value === sidebar.style.weight)
            visible: sidebar.hasFont
            text: sidebar.style.family ?? ""
            Accessible.name: sidebar.tool === 6 ? qsTr("%1, %2").arg(text).arg(fontDetails.text)
                : qsTr("%1, %2, %3 source pixels").arg(text).arg(fontDetails.face).arg(sidebar.style.size ?? "")
            onClicked: fontPicker.begin(fontButton, sidebar.style, sidebar.tool === 6)

            background: InteractionSurface {
                id: fontButtonSurface
                control: fontButton
                baseFill: true
                implicitHeight: 44
                radius: 7
            }

            contentItem: RowLayout {
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1

                    Label {
                        Layout.fillWidth: true
                        text: fontButton.text
                        color: fontButtonSurface.foreground
                        elide: Text.ElideRight
                    }
                    Label {
                        id: fontDetails
                        Layout.fillWidth: true
                        color: fontButtonSurface.foreground
                        elide: Text.ElideRight
                        readonly property string weight: fontButton.fontWeight?.label ?? qsTr("Custom (%1)").arg(sidebar.style.weight ?? "")
                        readonly property string face: sidebar.tool === 6 && !sidebar.style.italic ? weight
                            : qsTr("%1 · %2").arg(weight).arg(sidebar.style.italic ? qsTr("Italic") : qsTr("Upright"))
                        text: sidebar.tool === 6 ? face : qsTr("%1 · %2 px").arg(face).arg(sidebar.style.size ?? "")
                    }
                }
                Label {
                    text: "▾"
                    color: fontButtonSurface.foreground
                }
            }
        }

        PropertyNumber {
            id: widthControl
            Layout.topMargin: sidebar.hasFill ? 8 : 0
            controlName: "editor-stroke-width"
            key: "width"
            label: qsTr("Width")
            unitName: qsTr("Stroke width in source pixels")
            visible: sidebar.hasStroke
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
                    Accessible.name: qsTr("Stroke width: %1 source pixels").arg(modelData)
                    checked: sidebar.style.width === modelData
                    onClicked: sidebar.document.setPropertyValue("width", modelData)

                    ToolTip.text: text
                    ToolTip.delay: 500
                    ToolTip.visible: hovered || visualFocus

                    contentItem: Item {
                        Rectangle {
                            anchors.centerIn: parent
                            width: parent.width
                            height: stroke.modelData
                            radius: height / 2
                            color: stroke.ink
                        }
                    }
                }
            }
        }

        PropertyNumber {
            id: radiusControl
            controlName: "editor-corner-radius"
            key: "radius"
            minimum: 0
            label: qsTr("Corner radius")
            unitName: qsTr("Corner radius in source pixels")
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
            background: InteractionSurface {
                control: obscureMode
                keyboardFocus: obscureMode.visualFocus && !obscureMode.popup.visible
                baseFill: true
                implicitHeight: 36
                radius: 7
            }
            onActivated: index => sidebar.document.setPropertyValue("redact", index === 1)
        }
        PropertyNumber {
            id: strengthControl
            controlName: "editor-blur-strength"
            key: "strength"
            label: qsTr("Blur strength")
            unitName: qsTr("Blur strength in source pixels")
            visible: sidebar.tool === 7 && !sidebar.style.redact
        }

        RowLayout {
            visible: sidebar.hasSelection
            Button {
                objectName: "editor-edit-text"
                text: qsTr("Edit text")
                visible: sidebar.tool === 5 || sidebar.tool === 9
                onClicked: sidebar.document.editSelectedText()
            }
            Button {
                text: qsTr("Delete")
                onClicked: sidebar.document.deleteSelection()
            }
        }
    }
}
