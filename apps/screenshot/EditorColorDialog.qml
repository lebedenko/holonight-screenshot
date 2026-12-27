pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

EditorPropertyPopover {
    id: picker
    objectName: "editor-color-dialog"

    required property var workflow
    required property string key
    signal colorAccepted(color color)

    EditorIndicatorPalette { id: indicators; target: picker }

    property list<color> recentColors
    property color original
    property bool validOpacity: true
    property color draft: "black"
    property real hue: 0
    property real saturation: 0
    property real brightness: 0
    property bool validInput: true
    property string pickError

    title: qsTr("Annotation color")
    controlPrefix: "editor-color"
    initialFocus: hex
    comboOpen: mode.popup.visible
    validDraft: validInput && validOpacity

    function begin(field: Item, current: color, seed: color) {
        original = current;
        hue = 0;
        pickError = "";
        mode.currentIndex = 0;
        setDraft(seed, false);
        showFor(field);
    }

    onApplyDraft: {
        const applied = Qt.rgba(draft.r, draft.g, draft.b, draft.a);
        if (Qt.colorEqual(Qt.rgba(original.r, original.g, original.b, original.a), applied)
                || (original.a === 0 && applied.a === 0 && key === "fill"))
            return;
        recentColors = [applied, ...recentColors.filter(color => !Qt.colorEqual(color, applied))].slice(0, 8);
        colorAccepted(applied);
    }

    function setDraft(color: color, preserveHex: bool) {
        draft = color;
        if (color.hsvHue >= 0)
            hue = color.hsvHue;
        saturation = color.hsvSaturation;
        brightness = color.hsvValue;
        if (preserveHex)
            refreshOpacity();
        else
            refreshFields(true);
    }

    function setHsv(h: real, s: real, v: real) {
        hue = h;
        saturation = s;
        brightness = v;
        draft = Qt.hsva(h % 1, s, v, draft.a);
        refreshFields(true);
    }

    function hexByte(value: real): string {
        return Math.round(value * 255).toString(16).padStart(2, "0").toUpperCase();
    }

    function channels(): list<real> {
        switch (mode.currentIndex) {
        case 1: return [draft.r * 255, draft.g * 255, draft.b * 255];
        case 2: return [hue * 360, saturation * 100, brightness * 100];
        case 3: return [hue * 360, draft.hslSaturation * 100, draft.hslLightness * 100];
        default: return [];
        }
    }

    function refreshOpacity() {
        opacityField.text = String(Math.round(draft.a * 100));
        validOpacity = true;
    }

    function refreshFields(updateOpacity: bool) {
        hex.text = "#" + (draft.a < 1 ? hexByte(draft.a) : "")
            + hexByte(draft.r) + hexByte(draft.g) + hexByte(draft.b);
        if (updateOpacity)
            refreshOpacity();
        const values = channels();
        for (let i = 0; i < values.length; ++i) {
            const field = numericFields.itemAt(i) as TextField;
            if (field)
                field.text = String(Math.round(values[i]));
        }
        validInput = true;
    }

    function editHex() {
        validInput = /^#(?:[0-9a-f]{6}|[0-9a-f]{8})$/i.test(hex.text);
        if (validInput)
            setDraft(Qt.color(hex.text), true);
    }

    function editChannels() {
        const values = [];
        for (let i = 0; i < numericFields.count; ++i) {
            const field = numericFields.itemAt(i) as TextField;
            const text = field?.text ?? "";
            const value = Number(text);
            const maximum = mode.currentIndex === 1 ? 255 : (i === 0 ? 360 : 100);
            if (!/^[0-9]{1,3}$/.test(text) || value > maximum) {
                validInput = false;
                return;
            }
            values.push(value);
        }
        validInput = true;
        switch (mode.currentIndex) {
        case 1:
            draft = Qt.rgba(values[0] / 255, values[1] / 255, values[2] / 255, draft.a);
            if (draft.hsvHue >= 0)
                hue = draft.hsvHue;
            saturation = draft.hsvSaturation;
            brightness = draft.hsvValue;
            break;
        case 2:
            hue = values[0] / 360;
            saturation = values[1] / 100;
            brightness = values[2] / 100;
            draft = Qt.hsva(hue % 1, saturation, brightness, draft.a);
            break;
        case 3:
            hue = values[0] / 360;
            draft = Qt.hsla(hue % 1, values[1] / 100, values[2] / 100, draft.a);
            saturation = draft.hsvSaturation;
            brightness = draft.hsvValue;
            break;
        }
    }

    onAboutToHide: workflow.cancelColorPick()
    Connections {
        target: picker.workflow
        function onScreenColorPicked(color: color) {
            if (picker.visible)
                picker.setDraft(color, false);
        }
        function onScreenColorPickFailed() {
            if (picker.visible)
                picker.pickError = qsTr("Screen color picking is unavailable.");
        }
    }

    component Sample: Rectangle {
        anchors.fill: parent
        border.color: indicators.border
        Rectangle {
            anchors.fill: parent
            anchors.margins: 1
            color: "transparent"
            border.color: indicators.borderEdge(parent.border.color)
        }
    }

    component Checkerboard: Rectangle {
        id: board
        color: "white"

        Repeater {
            model: Math.ceil(board.width / 6) * Math.ceil(board.height / 6)
            delegate: Rectangle {
                required property int index
                readonly property int columns: Math.max(1, Math.ceil(board.width / 6))
                x: (index % columns) * 6
                y: Math.floor(index / columns) * 6
                width: Math.min(6, board.width - x)
                height: Math.min(6, board.height - y)
                visible: ((index % columns) + Math.floor(index / columns)) % 2 === 0
                color: "#808080"
            }
        }
    }

    body: ColumnLayout {
        spacing: 6
        Rectangle {
            id: plane
            Layout.fillWidth: true
            implicitHeight: 120
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "white" }
                GradientStop { position: 1; color: Qt.hsva(picker.hue % 1, 1, 1, 1) }
            }
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0; color: "transparent" }
                    GradientStop { position: 1; color: "black" }
                }
            }
            Rectangle {
                objectName: "editor-hsv-marker"
                width: 12
                height: 12
                radius: 6
                x: (plane.width - width) * picker.saturation
                y: (plane.height - height) * (1 - picker.brightness)
                color: Qt.hsva(picker.hue % 1, picker.saturation, picker.brightness, 1)
                border.color: indicators.dark
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 1
                    radius: width / 2
                    color: "transparent"
                    border.color: indicators.light
                }
            }
            MouseArea {
                anchors.fill: parent
                function updateColor(x: real, y: real) {
                    picker.setHsv(picker.hue, Math.max(0, Math.min(1, x / width)),
                        Math.max(0, Math.min(1, 1 - y / height)));
                }
                onPressed: mouse => updateColor(mouse.x, mouse.y)
                onPositionChanged: mouse => {
                    if (pressed)
                        updateColor(mouse.x, mouse.y);
                }
            }
        }

        GridLayout {
            columns: 2
            Layout.fillWidth: true

            Label { text: qsTr("Hue") }
            Slider {
                Layout.fillWidth: true
                id: hueTrack
                Accessible.name: qsTr("Hue")
                background: Rectangle {
                    x: hueTrack.leftPadding
                    y: (hueTrack.height - height) / 2
                    width: hueTrack.availableWidth
                    height: 10
                    radius: 5
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: "red" }
                        GradientStop { position: 1 / 6; color: "yellow" }
                        GradientStop { position: 2 / 6; color: "lime" }
                        GradientStop { position: 3 / 6; color: "cyan" }
                        GradientStop { position: 4 / 6; color: "blue" }
                        GradientStop { position: 5 / 6; color: "magenta" }
                        GradientStop { position: 1; color: "red" }
                    }
                }
                value: picker.hue
                onMoved: picker.setHsv(value, picker.saturation, picker.brightness)
            }
            Label { text: qsTr("Opacity") }
            Slider {
                id: opacityTrack
                Layout.fillWidth: true
                Accessible.name: qsTr("Opacity")
                background: Checkerboard {
                    x: opacityTrack.leftPadding
                    y: (opacityTrack.height - height) / 2
                    width: opacityTrack.availableWidth
                    height: 10

                    Rectangle {
                        anchors.fill: parent
                        gradient: Gradient {
                            orientation: Gradient.Horizontal
                            GradientStop { position: 0; color: "transparent" }
                            GradientStop { position: 1; color: Qt.alpha(picker.draft, 1) }
                        }
                    }
                }
                value: picker.draft.a
                onMoved: {
                    picker.draft = Qt.alpha(picker.draft, value);
                    picker.refreshFields(true);
                }
            }
        }

        RowLayout {
            Checkerboard {
                implicitWidth: 32
                implicitHeight: 32
                Sample {
                    objectName: "editor-draft-sample"
                    color: picker.draft
                }
            }
            ComboBox {
                id: mode
                EditorFieldSurface { control: mode }
                objectName: "editor-color-mode"
                Accessible.name: qsTr("Color format")
                model: ["Hex", "RGB", "HSV", "HSL"]
                onActivated: picker.refreshFields(true)
            }
            TextField {
                id: hex
                EditorFieldSurface { control: hex }
                onAccepted: picker.apply()
                objectName: "editor-color-hex"
                Layout.fillWidth: true
                visible: mode.currentIndex === 0
                Accessible.name: qsTr("Hex color")
                onTextEdited: picker.editHex()
            }
            Repeater {
                id: numericFields
                model: [[], ["R", "G", "B"], ["H", "S", "V"], ["H", "S", "L"]][mode.currentIndex] ?? []
                delegate: TextField {
                    required property int index
                    required property string modelData
                    Layout.fillWidth: true
                    Layout.preferredWidth: 48
                    Accessible.name: modelData
                    id: channel
                    EditorFieldSurface { control: channel }
                    objectName: "editor-color-channel-" + index
                    onAccepted: picker.apply()
                    leftPadding: channelLabel.width + 10
                    Label {
                        id: channelLabel
                        anchors.left: parent.left
                        anchors.leftMargin: 5
                        anchors.verticalCenter: parent.verticalCenter
                        text: channel.modelData
                    }
                    inputMethodHints: Qt.ImhDigitsOnly
                    onTextEdited: picker.editChannels()
                    Component.onCompleted: text = String(Math.round(picker.channels()[index]))
                }
            }
        }

        Label {
            Layout.fillWidth: true
            visible: !picker.validInput
            wrapMode: Text.WordWrap
            text: mode.currentIndex === 0 ? qsTr("Enter #RRGGBB or #AARRGGBB.")
                : mode.currentIndex === 1 ? qsTr("Enter RGB values from 0 to 255.")
                : qsTr("Enter hue from 0 to 360 and percentages from 0 to 100.")
        }

        RowLayout {
            Label { text: qsTr("Opacity (%)") }
            TextField {
                id: opacityField
                EditorFieldSurface { control: opacityField }
                onAccepted: picker.apply()
                objectName: "editor-color-opacity"
                Accessible.name: qsTr("Opacity percentage")
                Layout.preferredWidth: 64
                inputMethodHints: Qt.ImhDigitsOnly
                onTextEdited: {
                    const percentage = Number(text);
                    picker.validOpacity = /^[0-9]{1,3}$/.test(text) && percentage <= 100;
                    if (picker.validOpacity) {
                        picker.draft = Qt.alpha(picker.draft, percentage / 100);
                        if (picker.validInput)
                            picker.refreshFields(false);
                    }
                }
            }
            Label {
                Layout.fillWidth: true
                visible: !picker.validOpacity
                text: qsTr("Enter 0 to 100.")
                wrapMode: Text.WordWrap
            }
        }

        Label {
            text: qsTr("Recent colors")
            visible: picker.recentColors.length > 0
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            visible: picker.recentColors.length > 0

            Repeater {
                model: picker.recentColors
                delegate: ToolButton {
                    id: recent
                    required property int index
                    required property color modelData
                    objectName: "editor-color-recent-" + index
                    implicitWidth: 28
                    implicitHeight: 28
                    Accessible.name: qsTr("Recent color %1").arg(String(modelData))
                    ToolTip.text: Accessible.name
                    ToolTip.delay: 500
                    ToolTip.visible: hovered || visualFocus
                    onClicked: picker.setDraft(modelData, false)

                    contentItem: Checkerboard {
                        Sample {
                            objectName: "editor-recent-sample"
                            color: recent.modelData
                            border.color: recent.palette.mid
                        }
                    }
                }
            }
            Item { Layout.fillWidth: true }
        }

        Button {
            objectName: "editor-color-eyedropper"
            text: picker.workflow.colorPickPending ? qsTr("Picking screen color…") : qsTr("Pick screen color")
            enabled: !picker.workflow.colorPickPending
            onClicked: {
                picker.pickError = "";
                picker.workflow.pickScreenColor();
            }
        }

        Label {
            objectName: "editor-color-pick-error"
            Layout.fillWidth: true
            visible: text.length > 0
            wrapMode: Text.WordWrap
            text: picker.pickError
        }
    }
}
