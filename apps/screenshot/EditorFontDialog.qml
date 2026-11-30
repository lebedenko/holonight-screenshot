pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: picker
    objectName: "editor-font-dialog"

    signal fontAccepted(string family, int weight, bool italic, int size)

    property Item openingButton
    property string draftFamily
    property int draftWeight: Font.Normal
    property bool numberBadge
    property int initialSize: 24
    readonly property bool validSize: numberBadge
        || (/^[0-9]{1,3}$/.test(sizeField.text) && Number(sizeField.text) >= 1 && Number(sizeField.text) <= 256)
    readonly property int sampleSize: numberBadge ? Math.max(1, Math.floor(initialSize / 2))
        : (validSize ? Number(sizeField.text) : initialSize)

    property list<string> installedFamilies
    readonly property list<string> matchingFamilies: {
        const query = search.text.trim().toLowerCase();
        return installedFamilies.filter(family => family.toLowerCase().includes(query));
    }

    property var weights: []
    readonly property var namedWeights: [
        { label: qsTr("Thin"), value: Font.Thin },
        { label: qsTr("Extra Light"), value: Font.ExtraLight },
        { label: qsTr("Light"), value: Font.Light },
        { label: qsTr("Normal"), value: Font.Normal },
        { label: qsTr("Medium"), value: Font.Medium },
        { label: qsTr("Demi Bold"), value: Font.DemiBold },
        { label: qsTr("Bold"), value: Font.Bold },
        { label: qsTr("Extra Bold"), value: Font.ExtraBold },
        { label: qsTr("Black"), value: Font.Black }
    ]

    title: qsTr("Annotation font")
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

    function begin(button: Item, style: var, badge: bool) {
        openingButton = button;
        draftFamily = style.family;
        draftWeight = style.weight;
        initialSize = style.size;
        numberBadge = badge;
        search.clear();
        const families = Qt.fontFamilies();
        if (!families.includes(draftFamily))
            families.unshift(draftFamily);
        installedFamilies = families;
        const options = namedWeights.slice();
        if (!options.some(option => option.value === draftWeight))
            options.push({ label: qsTr("Custom (%1)").arg(draftWeight), value: draftWeight });
        weights = options.sort((a, b) => a.value - b.value);
        italic.checked = style.italic;
        sizeField.text = String(initialSize);
        open();
    }

    onOpened: {
        search.forceActiveFocus();
        if (families.currentIndex >= 0)
            families.positionViewAtIndex(families.currentIndex, ListView.Contain);
    }

    onClosed: {
        if (openingButton)
            openingButton.forceActiveFocus();
        openingButton = null;
    }

    footer: Item {
        implicitHeight: buttons.implicitHeight + picker.padding

        RowLayout {
            id: buttons
            anchors.right: parent.right
            anchors.rightMargin: picker.rightPadding

            Button {
                objectName: "editor-font-cancel"
                text: qsTr("Cancel")
                onClicked: picker.reject()
            }
            Button {
                objectName: "editor-font-ok"
                text: qsTr("OK")
                enabled: picker.validSize
                onClicked: {
                    picker.fontAccepted(picker.draftFamily, picker.draftWeight, italic.checked,
                        picker.numberBadge ? picker.initialSize : Number(sizeField.text));
                    picker.accept();
                }
            }
        }
    }

    contentItem: ColumnLayout {
        Label {
            Layout.fillWidth: true
            text: qsTr("Family: %1").arg(picker.draftFamily)
            elide: Text.ElideRight
        }
        TextField {
            id: search
            objectName: "editor-font-search"
            Layout.fillWidth: true
            placeholderText: qsTr("Search font families")
            Accessible.name: placeholderText
            Keys.onDownPressed: families.forceActiveFocus()
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: 136
            color: picker.palette.base
            border.color: picker.palette.mid
            radius: 4

            ListView {
                id: families
                objectName: "editor-font-families"
                anchors.fill: parent
                anchors.margins: 3
                clip: true
                activeFocusOnTab: true
                keyNavigationEnabled: false
                Accessible.name: qsTr("Font families")
                model: picker.matchingFamilies
                currentIndex: picker.matchingFamilies.indexOf(picker.draftFamily)
                ScrollBar.vertical: ScrollBar { id: familyScroll }

                function moveSelection(offset: int) {
                    if (count === 0)
                        return;
                    const index = Math.max(0, Math.min(count - 1, currentIndex + offset));
                    picker.draftFamily = picker.matchingFamilies[index];
                    positionViewAtIndex(index, ListView.Contain);
                }

                Keys.onUpPressed: moveSelection(-1)
                Keys.onDownPressed: moveSelection(1)

                delegate: ItemDelegate {
                    required property string modelData
                    width: families.width - familyScroll.width
                    text: modelData
                    highlighted: modelData === picker.draftFamily
                    focusPolicy: Qt.NoFocus
                    onClicked: {
                        picker.draftFamily = modelData;
                        families.forceActiveFocus();
                    }
                }

                Label {
                    anchors.centerIn: parent
                    visible: families.count === 0
                    text: qsTr("No matching fonts")
                }
            }
        }
        GridLayout {
            Layout.fillWidth: true
            columns: 2
            Label { text: qsTr("Weight") }
            ComboBox {
                objectName: "editor-font-weight"
                Layout.fillWidth: true
                Accessible.name: qsTr("Font weight")
                model: picker.weights
                textRole: "label"
                valueRole: "value"
                currentIndex: picker.weights.findIndex(option => option.value === picker.draftWeight)
                onActivated: index => picker.draftWeight = picker.weights[index].value
            }
            Label {
                visible: sizeField.visible
                text: qsTr("Size (px)")
            }
            TextField {
                id: sizeField
                objectName: "editor-font-size"
                visible: !picker.numberBadge
                Layout.fillWidth: true
                Accessible.name: qsTr("Font size in source pixels")
                inputMethodHints: Qt.ImhDigitsOnly
            }
        }
        RowLayout {
            Layout.fillWidth: true
            CheckBox {
                id: italic
                objectName: "editor-font-italic"
                text: qsTr("Italic")
            }
            Label {
                Layout.fillWidth: true
                visible: !picker.validSize
                text: qsTr("Enter a size from 1 to 256.")
                wrapMode: Text.WordWrap
            }
        }
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 76
            color: picker.palette.base
            border.color: picker.palette.mid
            radius: 4

            Flickable {
                anchors.fill: parent
                anchors.margins: 4
                clip: true
                contentWidth: Math.max(width, sample.implicitWidth)
                contentHeight: Math.max(height, sample.implicitHeight)

                Text {
                    id: sample
                    objectName: "editor-font-sample"
                    width: parent.width
                    height: parent.height
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    text: picker.numberBadge ? "123" : qsTr("Aa Bb Cc 123")
                    color: picker.palette.text
                    font.family: picker.draftFamily
                    font.weight: picker.draftWeight
                    font.italic: italic.checked
                    // The sample uses the same source-pixel size as the raster annotations.
                    font.pixelSize: picker.sampleSize
                }
            }
        }
    }
}
