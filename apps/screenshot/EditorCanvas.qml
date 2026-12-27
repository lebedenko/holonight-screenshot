pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: canvas

    required property var document
    required property bool navigationEnabled
    property bool spaceHeld: false
    onNavigationEnabledChanged: {
        canvasWheel.remainder = 0;
        if (!navigationEnabled)
            spaceHeld = false;
    }
    Connections {
        target: canvas.Window.window
        function onActiveChanged() {
            if (!canvas.Window.window.active)
                canvas.spaceHeld = false;
        }
        function onActiveFocusItemChanged() {
            canvas.spaceHeld = false;
        }
    }
    readonly property bool dragPanning: panDrag.pressed
    required property bool showGuides
    readonly property bool textInputFocused: draftInput.activeFocus
    signal editorFocusRequested()

    function refreshShapePreview(event: KeyEvent, constrain: bool) {
        if (event.key === Qt.Key_Control && pointerArea.pressed && document.drawingShape) {
            document.move(pointerArea.lastImagePoint, constrain);
            event.accepted = true;
        }
    }

    Keys.onPressed: event => refreshShapePreview(event, true)
    Keys.onReleased: event => refreshShapePreview(event, false)

    function commitText() {
        document.commitText(draftInput.text);
    }

    function panBy(dx: real, dy: real) {
        viewport.contentX = Math.max(0, Math.min(viewport.contentWidth - viewport.width, viewport.contentX + dx));
        viewport.contentY = Math.max(0, Math.min(viewport.contentHeight - viewport.height, viewport.contentY + dy));
    }

    readonly property var zoomLevels: [0.125, 0.25, 0.5, 0.75, 1, 1.5, 2, 3, 4]
    property int zoomIndex: 0
    readonly property real fitScale: Math.min(viewport.width / Math.max(1, document.view.width),
        viewport.height / Math.max(1, document.view.height))
    readonly property real scaleFactor: zoomIndex === 0 ? Math.max(0.001, fitScale) : zoomLevels[zoomIndex - 1]
    readonly property int zoomInIndex: zoomLevels.findIndex(level => level > scaleFactor) + 1
    readonly property int zoomOutIndex: zoomLevels.filter(level => level < scaleFactor).length

    function zoomTo(index: int, anchor = Qt.point(viewport.width / 2, viewport.height / 2)) {
        if (dragPanning || index === zoomIndex)
            return;

        const view = document.view;
        const sourceX = view.x + Math.max(0, Math.min(view.width,
            (viewport.contentX + anchor.x - raster.x) / scaleFactor));
        const sourceY = view.y + Math.max(0, Math.min(view.height,
            (viewport.contentY + anchor.y - raster.y) / scaleFactor));
        zoomIndex = index;
        panBy((sourceX - view.x) * scaleFactor - anchor.x - viewport.contentX,
            (sourceY - view.y) * scaleFactor - anchor.y - viewport.contentY);
    }

    function checkWheelModifier(key: int) {
        if (key === Qt.Key_Control || key === Qt.Key_Shift || key === Qt.Key_Alt || key === Qt.Key_Meta)
            canvasWheel.remainder = 0;
    }

    Layout.fillWidth: true
    Layout.fillHeight: true
    EditorIndicatorPalette { id: indicators; target: canvas }
    color: canvas.palette.base

    Flickable {
        id: viewport

        objectName: "editor-viewport"
        anchors.fill: parent
        clip: true
        contentWidth: Math.max(width, raster.width)
        contentHeight: Math.max(height, raster.height)
        interactive: false
        boundsBehavior: Flickable.StopAtBounds
        onContentWidthChanged: canvas.panBy(0, 0)
        onContentHeightChanged: canvas.panBy(0, 0)
        onWidthChanged: canvas.panBy(0, 0)
        onHeightChanged: canvas.panBy(0, 0)
        ScrollBar.horizontal: ScrollBar {}
        ScrollBar.vertical: ScrollBar {}

        Image {
            id: raster
            objectName: "editor-canvas"
            x: Math.max(0, (viewport.width - width) / 2)
            y: Math.max(0, (viewport.height - height) / 2)
            width: canvas.document.view.width * canvas.scaleFactor
            height: canvas.document.view.height * canvas.scaleFactor
            source: "image://capture/" + canvas.document.revision
            cache: false

            readonly property bool boxSelected: canvas.document.selectionBox.width > 0
            readonly property rect outline: canvas.document.cropping ? canvas.document.pendingCrop
                : canvas.document.textBox.width > 0 ? canvas.document.textBox
                : boxSelected ? canvas.document.selectionBox : canvas.document.selection

            component ResizeHandle: Rectangle {
                id: resizeHandle

                property int edges: 0
                property int endpoint: -1
                property bool textHandle: false
                property bool resizeEnabled: true
                property int resizeCursor: Qt.SizeAllCursor

                width: 8
                height: 8
                color: indicators.accent
                border.color: indicators.edge

                MouseArea {
                    objectName: resizeHandle.textHandle ? "annotation-text-handle-" + resizeHandle.edges
                        : resizeHandle.endpoint >= 0 ? "annotation-endpoint-handle-" + resizeHandle.endpoint
                        : "annotation-box-handle-" + resizeHandle.edges
                    anchors.fill: parent
                    enabled: resizeHandle.resizeEnabled
                    preventStealing: true
                    cursorShape: resizeHandle.resizeCursor

                    function imagePoint(mouse: MouseEvent): point {
                        const point = mapToItem(raster, mouse.x, mouse.y);
                        return pointerArea.imagePoint(point.x, point.y);
                    }

                    onPressed: mouse => {
                        if (resizeHandle.textHandle) {
                            canvas.document.beginTextResize(imagePoint(mouse), resizeHandle.edges);
                        } else {
                            canvas.editorFocusRequested();
                            canvas.document.beginAnnotationResize(imagePoint(mouse), resizeHandle.edges, resizeHandle.endpoint);
                        }
                    }
                    onPositionChanged: mouse => {
                        if (pressed)
                            canvas.document.move(imagePoint(mouse));
                    }
                    onReleased: mouse => canvas.document.finish(imagePoint(mouse))
                    onCanceled: canvas.document.cancelGesture()
                }
            }

            Rectangle {
                id: outline
                objectName: "editor-outline"
                visible: !canvas.document.editingCallout && raster.outline.width > 0 && raster.outline.height > 0
                x: (raster.outline.x - canvas.document.view.x) * canvas.scaleFactor
                y: (raster.outline.y - canvas.document.view.y) * canvas.scaleFactor
                width: raster.outline.width * canvas.scaleFactor
                height: raster.outline.height * canvas.scaleFactor
                color: "transparent"
                border.color: indicators.accent
                z: canvas.document.textBoxResizable || raster.boxSelected ? 1 : 0
                border.width: canvas.document.textBox.width > 0 ? 1 : 2

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: outline.border.width
                    color: "transparent"
                    border.color: indicators.edge
                }

                Repeater {
                    model: canvas.document.cropping || canvas.document.textBoxResizable || raster.boxSelected ? [0, 0.5, 1] : []
                    Item {
                        id: handleRow
                        required property real modelData
                        Repeater {
                            model: [0, 0.5, 1]
                            ResizeHandle {
                                id: handle
                                required property real modelData
                                edges:
                                    (modelData === 0 ? Qt.LeftEdge : modelData === 1 ? Qt.RightEdge : 0)
                                    | (handleRow.modelData === 0 ? Qt.TopEdge : handleRow.modelData === 1 ? Qt.BottomEdge : 0)
                                visible: modelData !== 0.5 || handleRow.modelData !== 0.5
                                x: modelData * outline.width - width / 2
                                y: handleRow.modelData * outline.height - height / 2
                                textHandle: canvas.document.textBoxResizable
                                resizeEnabled: textHandle || raster.boxSelected
                                resizeCursor: modelData === 0.5 ? Qt.SizeVerCursor
                                    : handleRow.modelData === 0.5 ? Qt.SizeHorCursor
                                    : modelData === handleRow.modelData ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
                            }
                        }
                    }
                }
            }

            Repeater {
                model: canvas.document.selectionEndpoints.length
                ResizeHandle {
                    required property int index
                    readonly property point imagePosition: canvas.document.selectionEndpoints[index] ?? Qt.point(0, 0)
                    endpoint: index
                    x: (imagePosition.x - canvas.document.view.x) * canvas.scaleFactor - width / 2
                    y: (imagePosition.y - canvas.document.view.y) * canvas.scaleFactor - height / 2
                    z: 1
                }
            }

            Item {
                id: grid
                objectName: "editor-guide-grid"
                visible: canvas.showGuides
                readonly property bool useCrop: canvas.document.cropping && outline.visible
                x: useCrop ? outline.x : 0
                y: useCrop ? outline.y : 0
                width: useCrop ? outline.width : raster.width
                height: useCrop ? outline.height : raster.height

                Repeater {
                    model: [1 / 3, 2 / 3]
                    Item {
                        id: third
                        required property real modelData
                        Rectangle {
                            x: third.modelData * grid.width
                            width: 1
                            height: grid.height
                            color: Qt.alpha(indicators.dark, 0.6)
                            Rectangle {
                                x: 1
                                width: parent.width
                                height: parent.height
                                color: Qt.alpha(indicators.light, 0.6)
                            }
                        }
                        Rectangle {
                            y: third.modelData * grid.height
                            width: grid.width
                            height: 1
                            color: Qt.alpha(indicators.dark, 0.6)
                            Rectangle {
                                y: 1
                                width: parent.width
                                height: parent.height
                                color: Qt.alpha(indicators.light, 0.6)
                            }
                        }
                    }
                }
            }

            MouseArea {
                id: pointerArea
                property bool panning: false
                property point lastPanPoint
                property point lastImagePoint

                anchors.fill: parent
                cursorShape: canvas.document.tool === 0 && !canvas.document.cropping
                    ? Qt.ArrowCursor : Qt.CrossCursor
                function imagePoint(x: real, y: real): point {
                    return Qt.point(canvas.document.view.x + x / canvas.scaleFactor,
                        canvas.document.view.y + y / canvas.scaleFactor);
                }
                onPressed: mouse => {
                    if (canvas.document.editingText) {
                        canvas.commitText();
                        mouse.accepted = false;
                        return;
                    }
                    canvas.editorFocusRequested();
                    lastImagePoint = imagePoint(mouse.x, mouse.y);
                    canvas.document.begin(lastImagePoint, 6 / canvas.scaleFactor);
                    // A Select miss clears the selection and leaves no document gesture.
                    panning = canvas.document.tool === 0 && !canvas.document.busy;
                    if (panning)
                        lastPanPoint = mapToItem(viewport, mouse.x, mouse.y);
                }
                onDoubleClicked: mouse => {
                    mouse.accepted = canvas.document.editTextAt(imagePoint(mouse.x, mouse.y));
                }
                onPositionChanged: mouse => {
                    if (panning) {
                        const point = mapToItem(viewport, mouse.x, mouse.y);
                        canvas.panBy(lastPanPoint.x - point.x, lastPanPoint.y - point.y);
                        lastPanPoint = point;
                    } else if (pressed) {
                        lastImagePoint = imagePoint(mouse.x, mouse.y);
                        canvas.document.move(lastImagePoint, (mouse.modifiers & Qt.ControlModifier) !== 0);
                    }
                }
                onReleased: mouse => {
                    if (!panning)
                        canvas.document.finish(imagePoint(mouse.x, mouse.y),
                            (mouse.modifiers & Qt.ControlModifier) !== 0);
                    panning = false;
                }
                onCanceled: {
                    if (!panning)
                        canvas.document.cancelGesture();
                    panning = false;
                }
            }

            Item {
                id: textBox
                readonly property rect bounds: canvas.document.textBox
                visible: canvas.document.editingText
                x: (bounds.x - canvas.document.view.x) * canvas.scaleFactor
                y: (bounds.y - canvas.document.view.y) * canvas.scaleFactor
                width: bounds.width
                height: bounds.height
                scale: canvas.scaleFactor
                transformOrigin: Item.TopLeft

                Flickable {
                    id: textViewport
                    anchors.fill: parent
                    anchors.margins: canvas.document.textInset
                    clip: true
                    contentWidth: width
                    contentHeight: Math.max(height, draftInput.contentHeight)
                    boundsBehavior: Flickable.StopAtBounds

                    onVisibleChanged: {
                        if (visible) {
                            draftInput.text = canvas.document.draftText;
                            draftInput.cursorPosition = draftInput.length;
                            contentY = 0;
                            draftInput.forceActiveFocus();
                        } else if (draftInput.activeFocus) {
                            canvas.editorFocusRequested();
                        }
                    }

                    TextEdit {
                        id: draftInput
                        objectName: "annotation-text-input"
                        width: textViewport.width
                        height: textViewport.contentHeight
                        textFormat: TextEdit.PlainText
                        wrapMode: TextEdit.Wrap
                        selectByMouse: true
                        color: canvas.document.editingCallout ? "white" : canvas.document.properties.color
                        Binding {
                            target: draftInput
                            property: "horizontalAlignment"
                            value: TextEdit.AlignHCenter
                            when: canvas.document.editingCallout
                        }
                        onTextChanged: canvas.document.updateCalloutText(text)
                        Keys.onPressed: event => {
                            if (canvas.document.editingCallout && (event.modifiers & ~Qt.KeypadModifier) === Qt.NoModifier
                                    && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)) {
                                canvas.commitText();
                                event.accepted = true;
                            }
                        }
                        // This font is drawn in source pixels, then scaled with the canvas.
                        font: canvas.document.annotationFont
                        Accessible.name: qsTr("Annotation text")
                        onCursorRectangleChanged: {
                            const bottom = cursorRectangle.y + cursorRectangle.height;
                            if (cursorRectangle.y < textViewport.contentY)
                                textViewport.contentY = cursorRectangle.y;
                            else if (bottom > textViewport.contentY + textViewport.height)
                                textViewport.contentY = bottom - textViewport.height;
                        }
                    }
                }
            }
        }
    }

    MouseArea {
        id: panDrag
        anchors.fill: parent
        objectName: "editor-pan-drag"
        // Keep the grab until button release even when Space is released first.
        acceptedButtons: Qt.MiddleButton | (canvas.spaceHeld || pressed ? Qt.LeftButton : Qt.NoButton)
        hoverEnabled: canvas.spaceHeld
        onCanceled: canvas.spaceHeld = false
        enabled: canvas.navigationEnabled && !pointerArea.pressed && (canvas.Window.window?.active ?? false)
        preventStealing: true
        cursorShape: pressed ? Qt.ClosedHandCursor : canvas.spaceHeld ? Qt.OpenHandCursor : undefined
        property point lastPoint

        onPressed: mouse => {
            lastPoint = Qt.point(mouse.x, mouse.y);
            canvasWheel.remainder = 0;
        }
        onPositionChanged: mouse => {
            if (pressed) {
                canvas.panBy(lastPoint.x - mouse.x, lastPoint.y - mouse.y);
                lastPoint = Qt.point(mouse.x, mouse.y);
            }
        }
    }

    WheelHandler {
        id: canvasWheel
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        property real remainder: 0
        property int modifiers: 0
        onActiveChanged: {
            if (!active)
                remainder = 0;
        }
        onWheel: event => {
            const horizontal = (event.modifiers & Qt.ShiftModifier) !== 0;
            if (modifiers !== event.modifiers || event.phase === Qt.ScrollBegin)
                remainder = 0;
            modifiers = event.modifiers;
            if (canvas.dragPanning)
                return;
            if (!horizontal && (event.modifiers & Qt.ControlModifier)) {
                event.accepted = true;
                if (!canvas.navigationEnabled || pointerArea.pressed) {
                    remainder = 0;
                    return;
                }
                const delta = event.angleDelta.y || event.pixelDelta.y * 3;
                if (remainder * delta < 0)
                    remainder = 0;
                remainder += delta;
                while (Math.abs(remainder) >= 120) {
                    const index = remainder > 0 ? canvas.zoomInIndex : canvas.zoomOutIndex;
                    remainder -= Math.sign(remainder) * 120;
                    if (!index) {
                        remainder = 0;
                        break;
                    }
                    canvas.zoomTo(index, Qt.point(event.x, event.y));
                }
                if (event.phase === Qt.ScrollEnd)
                    remainder = 0;
                return;
            }
            const delta = event.pixelDelta.x || event.pixelDelta.y
                ? event.pixelDelta : Qt.point(event.angleDelta.x / 3, event.angleDelta.y / 3);
            canvas.panBy(-(horizontal ? delta.y : delta.x), horizontal ? 0 : -delta.y);
        }
    }
}
