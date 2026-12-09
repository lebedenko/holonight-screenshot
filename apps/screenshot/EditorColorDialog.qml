pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: picker
    objectName: "editor-color-dialog"

    required property var workflow
    signal colorAccepted(color color)

    property Item openingSwatch
    property color draft: "black"
    property real hue: 0
    property real saturation: 0
    property real brightness: 0
    property bool validInput: true
    property string pickError

    title: qsTr("Annotation color")
    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    parent: Overlay.overlay
    anchors.centerIn: parent
    width: Math.min(440, (parent?.width ?? 472) - 32)
    height: Math.min(implicitHeight, (parent?.height ?? 552) - 32)

    background: Rectangle {
        radius: 8
        antialiasing: true
        color: picker.palette.window
        border.color: picker.palette.mid
        border.width: 1
    }

    header: Label {
        text: picker.title
        color: picker.palette.windowText
        font.weight: Font.DemiBold
        horizontalAlignment: Text.AlignLeft
        leftPadding: picker.leftPadding
        rightPadding: picker.rightPadding
        topPadding: 12
        bottomPadding: 12
    }

    function begin(swatch: Item, color: color) {
        openingSwatch = swatch;
        hue = 0;
        pickError = "";
        mode.currentIndex = 0;
        setDraft(color, false);
        open();
    }

    function setDraft(color: color, preserveHex: bool) {
        draft = color;
        if (color.hsvHue >= 0)
            hue = color.hsvHue;
        saturation = color.hsvSaturation;
        brightness = color.hsvValue;
        if (!preserveHex)
            refreshFields();
    }

    function setHsv(h: real, s: real, v: real) {
        hue = h;
        saturation = s;
        brightness = v;
        draft = Qt.hsva(h % 1, s, v, draft.a);
        refreshFields();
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

    function refreshFields() {
        hex.text = "#" + (draft.a < 1 ? hexByte(draft.a) : "")
            + hexByte(draft.r) + hexByte(draft.g) + hexByte(draft.b);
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

    onOpened: hex.forceActiveFocus()
    onAboutToHide: workflow.cancelColorPick()
    onClosed: {
        if (openingSwatch)
            openingSwatch.forceActiveFocus();
        openingSwatch = null;
    }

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

    footer: Item {
        implicitHeight: buttons.implicitHeight + picker.padding

        RowLayout {
            id: buttons
            anchors.right: parent.right
            anchors.rightMargin: picker.rightPadding

            Button {
                objectName: "editor-color-cancel"
                text: qsTr("Cancel")
                onClicked: picker.reject()
            }
            Button {
                objectName: "editor-color-ok"
                text: qsTr("OK")
                enabled: picker.validInput
                onClicked: {
                    picker.colorAccepted(picker.draft);
                    picker.accept();
                }
            }
        }
    }

    contentItem: ScrollView {
        objectName: "editor-color-controls"
        clip: true
        contentWidth: availableWidth
        contentHeight: controls.implicitHeight
        rightPadding: effectiveScrollBarWidth

        ColumnLayout {
            id: controls
            width: parent.width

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
                    width: 12
                    height: 12
                    radius: 6
                    x: (plane.width - width) * picker.saturation
                    y: (plane.height - height) * (1 - picker.brightness)
                    color: Qt.hsva(picker.hue % 1, picker.saturation, picker.brightness, 1)
                    border.color: picker.brightness > 0.6 ? "black" : "white"
                    border.width: 2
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
                    Accessible.name: qsTr("Hue")
                    value: picker.hue
                    onMoved: picker.setHsv(value, picker.saturation, picker.brightness)
                }
                Label { text: qsTr("Alpha") }
                Slider {
                    Layout.fillWidth: true
                    Accessible.name: qsTr("Alpha")
                    value: picker.draft.a
                    onMoved: {
                        picker.draft = Qt.alpha(picker.draft, value);
                        picker.refreshFields();
                    }
                }
            }

            RowLayout {
                Rectangle {
                    implicitWidth: 32
                    implicitHeight: 32
                    color: "white"
                    Rectangle { width: parent.width / 2; height: parent.height / 2; color: "#808080" }
                    Rectangle {
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        width: parent.width / 2
                        height: parent.height / 2
                        color: "#808080"
                    }
                    Rectangle {
                        anchors.fill: parent
                        color: picker.draft
                        border.color: picker.palette.mid
                    }
                }
                ComboBox {
                    id: mode
                    Accessible.name: qsTr("Color format")
                    model: ["Hex", "RGB", "HSV", "HSL"]
                    onActivated: picker.refreshFields()
                }
                TextField {
                    id: hex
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

            RowLayout {
                Repeater {
                    model: [
                        { name: qsTr("Black"), color: "#000000" },
                        { name: qsTr("White"), color: "#ffffff" },
                        { name: qsTr("Red"), color: "#ff0000" },
                        { name: qsTr("Yellow"), color: "#ffff00" },
                        { name: qsTr("Cyan"), color: "#00ffff" },
                        { name: qsTr("HoloNight purple"), color: "#c178f1" }
                    ]
                    delegate: Button {
                        id: preset
                        required property var modelData
                        objectName: "editor-color-preset-" + modelData.color
                        Accessible.name: modelData.name
                        implicitWidth: 36
                        implicitHeight: 32
                        ToolTip.text: modelData.name
                        ToolTip.visible: hovered || visualFocus
                        contentItem: Rectangle {
                            radius: 3
                            color: preset.modelData.color
                            border.color: preset.palette.mid
                        }
                        onClicked: picker.setDraft(Qt.color(modelData.color), false)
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

            Button {
                text: picker.workflow.colorPickPending ? qsTr("Picking screen color…") : qsTr("Pick screen color")
                enabled: !picker.workflow.colorPickPending
                onClicked: {
                    picker.pickError = "";
                    picker.workflow.pickScreenColor();
                }
            }

            Label {
                Layout.fillWidth: true
                visible: text.length > 0
                wrapMode: Text.WordWrap
                text: picker.pickError
            }
        }
    }
}
