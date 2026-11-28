pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: rail

    required property var document
    required property var tools
    required property color panelColor

    component RailButton: ToolButton {
        id: button
        display: AbstractButton.IconOnly
        icon.width: 20
        icon.height: 20
        property bool selected: false
        property bool grouped: false
        property string tooltip: text

        objectName: "editor-rail-" + iconName
        required property string iconName
        icon.source: "qrc:/screenshot/icons/" + iconName + ".svg"
        icon.color: selected ? rail.palette.highlightedText : rail.palette.buttonText
        Accessible.name: text
        ToolTip {
            objectName: "editor-rail-tooltip"
            x: button.width + 4
            y: (button.height - height) / 2
            text: button.tooltip
            visible: button.hovered
        }

        background: Rectangle {
            radius: 8
            color: {
                if (button.selected)
                    return rail.palette.highlight;
                if (button.enabled && (button.down || button.hovered))
                    return Qt.tint(rail.palette.button, Qt.alpha(rail.palette.highlight, button.down ? 0.24 : 0.12));
                return button.grouped ? "transparent" : rail.palette.button;
            }
            border.width: button.visualFocus ? 2 : (button.grouped ? 0 : 1)
            border.color: button.visualFocus
                ? (button.selected ? rail.palette.highlightedText : rail.palette.highlight)
                : (button.selected ? rail.palette.highlight : rail.palette.mid)
        }

        opacity: enabled || selected ? 1 : 0.5
    }

    objectName: "editor-tool-rail"
    Layout.preferredWidth: 60
    Layout.fillHeight: true
    radius: 6
    color: rail.panelColor
    border.color: rail.palette.mid

    readonly property int inset: 8
    readonly property int buttonCount: annotationButtons.count + historyButtons.children.length + 1
    readonly property int gapCount: annotationButtons.count + 2
    readonly property int buttonHeight: Math.max(0, Math.min(44, Math.floor(
        (height - 2 * inset - gapCount * railButtons.spacing - divider.height) / buttonCount)))

    Column {
        id: railButtons
        anchors.top: parent.top
        anchors.topMargin: rail.inset
        anchors.horizontalCenter: parent.horizontalCenter
        width: 44
        spacing: 4

        Repeater {
            id: annotationButtons
            model: [
                { tool: 0, icon: "select" },
                { tool: 2, icon: "rectangle" },
                { tool: 3, icon: "ellipse" },
                { tool: 4, icon: "arrow" },
                { tool: 8, icon: "line" },
                { tool: 5, icon: "text" },
                { tool: 9, icon: "annotation-box", tooltip: qsTr("Click the target or drag from it to place the label.") },
                { tool: 6, icon: "number" },
                { tool: 7, icon: "blur" },
                { tool: 1, icon: "pen" }
            ]

            RailButton {
                required property var modelData
                width: railButtons.width
                height: rail.buttonHeight
                iconName: modelData.icon
                text: rail.tools[modelData.tool]
                tooltip: modelData.tooltip ?? text
                selected: !rail.document.cropping && rail.document.tool === modelData.tool
                Accessible.checkable: true
                Accessible.checked: selected
                enabled: !rail.document.busy
                onClicked: rail.document.tool = modelData.tool
            }
        }

        RailButton {
            width: railButtons.width
            height: rail.buttonHeight
            iconName: "crop"
            text: qsTr("Crop")
            selected: rail.document.cropping
            Accessible.checkable: true
            Accessible.checked: selected
            enabled: !rail.document.busy
            onClicked: rail.document.startCrop()
        }

        Rectangle {
            id: divider
            width: railButtons.width
            height: 1
            color: rail.palette.mid
        }

        Rectangle {
            width: railButtons.width
            height: historyButtons.height
            radius: 8
            color: rail.palette.button
            border.color: rail.palette.mid

            Column {
                id: historyButtons
                width: parent.width

                RailButton {
                    width: historyButtons.width
                    height: rail.buttonHeight
                    grouped: true
                    iconName: "undo"
                    text: qsTr("Undo")
                    enabled: rail.document.canUndo
                    onClicked: rail.document.undo()
                }
                RailButton {
                    width: historyButtons.width
                    height: rail.buttonHeight
                    grouped: true
                    iconName: "redo"
                    text: qsTr("Redo")
                    enabled: rail.document.canRedo
                    onClicked: rail.document.redo()
                }
            }
        }
    }
}
