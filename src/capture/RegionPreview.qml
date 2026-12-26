pragma ComponentBehavior: Bound
import Holonight.Screenshot
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Layouts

FrozenOutput {
    id: preview

    CaptureTheme {
        id: chrome
        target: preview
    }

    readonly property color selectionAccent: chrome.accent
    readonly property color selectionEdge: chrome.edge
    readonly property color selectionScrim: chrome.scrim
    onSelectionAccentChanged: update()
    onSelectionEdgeChanged: update()
    onSelectionScrimChanged: update()

    property string appName
    property bool desktop: false
    property bool targetChoice: false
    property bool portalMode: false
    property bool selectionOnly: false
    property bool editorAvailable: false
    property bool pointPicker: false
    property bool pickerActive: false
    property point pickerPoint
    property color pickerColor
    property list<color> pickerPixels
    property bool primaryOutput: false
    property bool dragging: false
    property bool hasCrop: false
    property bool actionsAvailable: false
    property bool undoAvailable: false
    property int activeTool: 0
    property color activeColor: "red"
    property size badgePixels
    property rect visibleCrop
    readonly property int cropGap: 8
    // Keep the strip outside the inclusive 10-pixel resize hit area.
    readonly property int actionClearance: 11
    readonly property Item actionBar: selectionOnly ? selectionActions : buttons

    function cropAlignedX(itemWidth: real): real {
        return Math.max(0, Math.min(visibleCrop.x + (visibleCrop.width - itemWidth) / 2, width - itemWidth));
    }

    component SelectionAction: Controls.Button {
        id: action

        required property string keycap

        focusPolicy: Qt.NoFocus
        padding: 5
        width: preview.editorAvailable ? Math.min(implicitWidth, preview.width - 12) : implicitWidth
        background: Rectangle {
            radius: 6
            color: chrome.buttonFill(action)
        }
        contentItem: RowLayout {
            spacing: 6

            Rectangle {
                implicitWidth: keyLabel.implicitWidth + 10
                implicitHeight: 20
                radius: 4
                color: action.palette.button
                border.color: action.palette.mid

                Text {
                    id: keyLabel

                    anchors.centerIn: parent
                    text: action.keycap
                    color: action.palette.buttonText
                    font.pixelSize: 12
                    font.bold: true
                }
            }

            Text {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: action.text
                font.pixelSize: 13
                color: action.palette.buttonText
            }
        }
    }

    Controls.Label {
        id: selectionHint

        objectName: "region-selection-hint"
        enabled: false
        visible: !preview.portalMode && !preview.desktop && !preview.pointPicker && !preview.dragging && !preview.hasCrop
        anchors.horizontalCenter: parent.horizontalCenter
        y: 16
        width: Math.min(implicitWidth, Math.max(0, preview.width - 24))
        leftPadding: 12
        rightPadding: 12
        padding: 8
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        textFormat: Text.StyledText
        text: qsTr("<b>Screen frozen.</b> Drag to select an area. Esc to cancel.")
        color: palette.active.toolTipText
        background: Rectangle {
            radius: 6
            color: selectionHint.palette.active.toolTipBase
        }
    }

    Rectangle {
        id: dimensionsBadge

        readonly property real aboveCrop: preview.visibleCrop.y - height - preview.cropGap
        readonly property real preferredY: Math.max(0, Math.min(aboveCrop >= 0 ? aboveCrop : preview.visibleCrop.y + preview.cropGap,
            preview.height - height))
        readonly property real aboveStrip: selectionActions.y - height
        readonly property real belowStrip: selectionActions.y + selectionActions.height
        readonly property bool overlapsStrip: selectionActions.visible
            && x < selectionActions.x + selectionActions.width && x + width > selectionActions.x
            && preferredY < belowStrip && preferredY + height > selectionActions.y

        objectName: "region-dimensions"
        visible: preview.selectionOnly && preview.badgePixels.width > 0 && preview.badgePixels.height > 0
        x: preview.cropAlignedX(width)
        y: {
            if (overlapsStrip) {
                if (aboveStrip >= 0)
                    return Math.max(0, aboveStrip - preview.cropGap);
                if (belowStrip + height <= preview.height)
                    return Math.min(preview.height - height, belowStrip + preview.cropGap);
            }
            return preferredY;
        }
        width: Math.min(preview.width, dimensions.implicitWidth + 16)
        height: Math.min(preview.height, dimensions.implicitHeight + 8)
        radius: 6
        color: chrome.elevated
        border.color: chrome.border

        Text {
            id: dimensions

            anchors.fill: parent
            anchors.margins: 3
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            fontSizeMode: Text.Fit
            font.pixelSize: 13
            color: chrome.text
            text: qsTr("%1 × %2").arg(preview.badgePixels.width).arg(preview.badgePixels.height)
        }
    }

    Rectangle {
        id: selectionActions

        readonly property real cropBottom: preview.visibleCrop.y + preview.visibleCrop.height
        readonly property real belowCrop: cropBottom + preview.actionClearance
        readonly property real aboveCrop: preview.visibleCrop.y - preview.actionClearance - height

        objectName: "region-selection-actions"

        x: preview.cropAlignedX(width)
        y: belowCrop + height <= preview.height ? belowCrop
            : aboveCrop >= 0 ? aboveCrop : Math.max(0, cropBottom - height - preview.cropGap)
        readonly property real buttonWidth: primaryAction.implicitWidth + cancelAction.implicitWidth
            + selectionButtons.spacing + (preview.editorAvailable ? editorAction.implicitWidth + selectionButtons.spacing : 0)

        width: preview.editorAvailable ? Math.min(preview.width, buttonWidth + 12) : buttonWidth + 12
        height: selectionButtons.implicitHeight + 4
        visible: preview.selectionOnly && preview.hasCrop && preview.visibleCrop.width > 0
        radius: 8
        color: chrome.raised
        border.color: chrome.border

        Flow {
            id: selectionButtons

            anchors.centerIn: parent
            width: selectionActions.width - 12
            spacing: 4

            SelectionAction {
                id: primaryAction

                objectName: "region-primary-action"
                keycap: qsTr("Enter")
                text: preview.editorAvailable ? qsTr("Copy") : qsTr("Capture")
                enabled: preview.actionsAvailable
                onClicked: preview.saveRequested()
            }

            SelectionAction {
                id: editorAction

                objectName: "region-editor-action"
                visible: preview.editorAvailable
                keycap: qsTr("Shift+Enter")
                text: qsTr("Open in editor")
                enabled: preview.actionsAvailable
                onClicked: preview.editorRequested()
            }

            SelectionAction {
                id: cancelAction

                objectName: "region-cancel-action"
                keycap: qsTr("Esc")
                text: qsTr("Cancel")
                onClicked: preview.cancelRequested()
            }
        }
    }

    // This card has no input handlers. The stationary portal controls handle cancellation.
    Rectangle {
        id: pickerCard

        readonly property int gap: 16
        readonly property int gridSize: 11
        readonly property int cellSize: 8

        function beside(pointer: real, extent: real, limit: real): real {
            const forward = pointer + gap;
            return Math.max(0, Math.min(forward + extent <= limit ? forward : pointer - gap - extent,
                limit - extent));
        }

        readonly property int redByte: Math.round(preview.pickerColor.r * 255)
        readonly property int greenByte: Math.round(preview.pickerColor.g * 255)
        readonly property int blueByte: Math.round(preview.pickerColor.b * 255)

        function hexChannel(channel: int): string {
            return ("0" + channel.toString(16)).slice(-2).toUpperCase();
        }

        objectName: "color-picker-card"
        visible: preview.pointPicker && preview.pickerActive
        x: beside(preview.pickerPoint.x, width, preview.width)
        y: beside(preview.pickerPoint.y, height, preview.height)
        width: Math.min(preview.width, cardContent.implicitWidth + 24)
        height: Math.min(preview.height, cardContent.implicitHeight + 24)
        clip: true
        radius: 10
        color: chrome.elevated
        border.color: chrome.border

        Column {
            id: cardContent

            x: 12
            y: 12
            spacing: 9

            Text {
                text: qsTr("Pick Color")
                color: chrome.text
                font.bold: true
            }

            Row {
                spacing: 12

                Rectangle {
                    width: pickerCard.gridSize * pickerCard.cellSize
                    height: width
                    color: chrome.raised

                    Grid {
                        columns: pickerCard.gridSize

                        Repeater {
                            model: preview.pointPicker ? pickerCard.gridSize * pickerCard.gridSize : 0

                            Rectangle {
                                required property int index

                                width: pickerCard.cellSize
                                height: width
                                color: index < preview.pickerPixels.length ? preview.pickerPixels[index] : "transparent"
                            }
                        }
                    }

                    Item {
                        anchors.centerIn: parent
                        width: 17
                        height: 17

                        Rectangle {
                            anchors.centerIn: parent
                            width: parent.width
                            height: 3
                            color: chrome.edge
                        }

                        Rectangle {
                            anchors.centerIn: parent
                            width: 3
                            height: parent.height
                            color: chrome.edge
                        }

                        Rectangle {
                            anchors.centerIn: parent
                            width: parent.width
                            height: 1
                            color: chrome.accent
                        }

                        Rectangle {
                            anchors.centerIn: parent
                            width: 1
                            height: parent.height
                            color: chrome.accent
                        }
                    }
                }

                Column {
                    spacing: 6

                    Row {
                        spacing: 8

                        Rectangle {
                            width: 24
                            height: 24
                            radius: 4
                            color: preview.pickerColor
                            border.color: chrome.border
                        }

                        Text {
                            objectName: "color-picker-hex"
                            anchors.verticalCenter: parent.verticalCenter
                            text: "#" + pickerCard.hexChannel(pickerCard.redByte)
                                + pickerCard.hexChannel(pickerCard.greenByte)
                                + pickerCard.hexChannel(pickerCard.blueByte)
                            color: chrome.text
                        }
                    }

                    Text {
                        objectName: "color-picker-rgb"
                        text: qsTr("RGB %1, %2, %3").arg(pickerCard.redByte).arg(pickerCard.greenByte).arg(pickerCard.blueByte)
                        color: chrome.text
                    }
                }
            }

            Text {
                text: qsTr("Click to pick a color · Esc to cancel")
                color: chrome.secondary
            }
        }
    }

    Column {
        id: buttons

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 24
        spacing: 8
        visible: !preview.selectionOnly && preview.primaryOutput && (preview.hasCrop || preview.portalMode)

        Controls.Label {
            id: portalMessage

            anchors.horizontalCenter: parent.horizontalCenter
            visible: preview.portalMode
            textFormat: Text.PlainText
            width: Math.min(implicitWidth, preview.width - 48)
            wrapMode: Text.Wrap
            padding: 8
            color: palette.windowText
            text: preview.pointPicker ? qsTr("Click a pixel to share its color with %1.").arg(preview.appName) : preview.desktop ? qsTr("Share your desktop with %1?").arg(preview.appName) : qsTr("Select an area to share with %1.").arg(preview.appName)

            background: Rectangle {
                color: portalMessage.palette.window === preview.palette.window ? chrome.elevated : portalMessage.palette.window
                radius: 4
            }

        }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 8
            visible: preview.targetChoice

            Controls.Button {
                objectName: "region-area-action"
                text: qsTr("Area")
                highlighted: !preview.desktop
                onClicked: preview.desktopRequested(false)
            }

            Controls.Button {
                text: qsTr("Desktop")
                highlighted: preview.desktop
                onClicked: preview.desktopRequested(true)
            }

        }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 8
            visible: preview.hasCrop && !preview.pointPicker

            Repeater {
                model: [qsTr("Select"), qsTr("Pen"), qsTr("Arrow"), qsTr("Rectangle")]

                Controls.Button {
                    required property int index
                    required property string modelData

                    text: modelData
                    highlighted: preview.activeTool === index
                    enabled: preview.actionsAvailable
                    onClicked: preview.toolRequested(index)
                }

            }

            Controls.Button {
                text: qsTr("Undo")
                enabled: preview.undoAvailable
                onClicked: preview.undoRequested()
            }

        }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 8

            Repeater {
                model: preview.hasCrop ? [{
                    "label": qsTr("Red"),
                    "color": "red"
                }, {
                    "label": qsTr("Yellow"),
                    "color": "yellow"
                }, {
                    "label": qsTr("White"),
                    "color": "white"
                }, {
                    "label": qsTr("Black"),
                    "color": "black"
                }] : []

                Controls.Button {
                    id: swatch

                    required property var modelData
                    readonly property color swatchColor: modelData.color

                    text: modelData.label
                    highlighted: preview.activeColor === swatchColor
                    enabled: preview.actionsAvailable
                    leftPadding: colorSwatch.width + 12
                    onClicked: preview.colorRequested(swatchColor)

                    Rectangle {
                        id: colorSwatch

                        anchors.left: parent.left
                        anchors.leftMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        width: 12
                        height: 12
                        color: swatch.swatchColor
                        border.color: swatch.palette.mid
                        radius: 2
                    }

                }

            }

            Controls.Button {
                visible: !preview.portalMode
                text: qsTr("Copy")
                enabled: preview.actionsAvailable
                onClicked: preview.copyRequested()
            }

            Controls.Button {
                visible: !preview.pointPicker
                text: preview.desktop ? qsTr("Share Desktop") : preview.portalMode ? qsTr("Share") : qsTr("Save")
                enabled: preview.actionsAvailable
                onClicked: preview.saveRequested()
            }

            Controls.Button {
                visible: preview.portalMode
                text: qsTr("Cancel")
                onClicked: preview.cancelRequested()
            }

        }

    }

}
