pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

EditorPropertyPopover {
    id: picker
    objectName: "editor-font-dialog"

    signal fontAccepted(string family, int weight, bool italic, int size)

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
    controlPrefix: "editor-font"
    initialFocus: search
    comboOpen: weightBox.popup.visible
    validDraft: validSize

    onApplyDraft: fontAccepted(draftFamily, draftWeight, italic.checked,
        numberBadge ? initialSize : Number(sizeField.text))

    function begin(button: Item, style: var, badge: bool) {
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
        preview.scrollTo(0, 0);
        showFor(button);
    }

    onOpened: {
        if (families.currentIndex >= 0)
            families.positionViewAtIndex(families.currentIndex, ListView.Contain);
    }

    body: ColumnLayout {
        Label {
            Layout.fillWidth: true
            text: qsTr("Family: %1").arg(picker.draftFamily)
            elide: Text.ElideRight
        }
        TextField {
            id: search
            EditorFieldSurface { control: search }
            objectName: "editor-font-search"
            Layout.fillWidth: true
            placeholderText: qsTr("Search font families")
            Accessible.name: placeholderText
            Keys.onDownPressed: families.forceActiveFocus(Qt.TabFocusReason)
        }
        InteractionSurface {
            Layout.fillWidth: true
            Layout.preferredHeight: 136
            control: families
            color: picker.palette.base
            keyboardFocus: families.activeFocus && families.keyboardNavigation
            radius: 4

            ListView {
                id: families
                objectName: "editor-font-families"
                anchors.fill: parent
                anchors.margins: 3
                clip: true
                activeFocusOnTab: true
                keyNavigationEnabled: false
                property bool keyboardNavigation: true
                onActiveFocusChanged: if (!activeFocus)
                    keyboardNavigation = true
                Accessible.name: qsTr("Font families")
                model: picker.matchingFamilies
                currentIndex: picker.matchingFamilies.indexOf(picker.draftFamily)
                ScrollBar.vertical: ScrollBar { id: familyScroll }

                function moveSelection(offset: int) {
                    keyboardNavigation = true;
                    if (count === 0)
                        return;
                    const index = Math.max(0, Math.min(count - 1, currentIndex + offset));
                    picker.draftFamily = picker.matchingFamilies[index];
                    positionViewAtIndex(index, ListView.Contain);
                }

                Keys.onUpPressed: moveSelection(-1)
                Keys.onDownPressed: moveSelection(1)

                delegate: ItemDelegate {
                    id: familyRow
                    required property string modelData
                    width: families.width - familyScroll.width
                    text: modelData
                    highlighted: modelData === picker.draftFamily
                    focusPolicy: Qt.NoFocus
                    // The list frame owns keyboard focus, including empty searches.
                    function configureDelegate(delegate: var): void {
                        if (delegate.keyboardCursor !== undefined)
                            delegate.keyboardCursor = false;
                    }
                    Component.onCompleted: configureDelegate(familyRow)
                    onClicked: {
                        picker.draftFamily = modelData;
                        families.forceActiveFocus(Qt.MouseFocusReason);
                        families.keyboardNavigation = false;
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
                id: weightBox
                EditorFieldSurface { control: weightBox }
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
                text: qsTr("Size")
            }
            TextField {
                id: sizeField
                EditorFieldSurface { control: sizeField }
                onAccepted: picker.apply()
                rightPadding: sizeUnit.implicitWidth + 12
                Label {
                    id: sizeUnit
                    anchors.right: parent.right
                    anchors.rightMargin: 6
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("px")
                    color: sizeField.palette.text
                }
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
        InteractionSurface {
            Layout.fillWidth: true
            Layout.preferredHeight: 76
            control: preview
            color: picker.palette.base
            keyboardFocus: preview.activeFocus
            radius: 4

            Flickable {
                id: preview
                objectName: "editor-font-preview"
                readonly property real maxX: Math.max(0, contentWidth - width)
                readonly property real maxY: Math.max(0, contentHeight - height)
                activeFocusOnTab: maxX > 0 || maxY > 0
                Accessible.role: Accessible.Pane
                Accessible.name: qsTr("Font preview")
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.horizontal: ScrollBar {}
                ScrollBar.vertical: ScrollBar {}

                function scrollTo(x: real, y: real) {
                    cancelFlick();
                    contentX = Math.max(0, Math.min(x, maxX));
                    contentY = Math.max(0, Math.min(y, maxY));
                }

                onMaxXChanged: scrollTo(contentX, contentY)
                onMaxYChanged: scrollTo(contentX, contentY)
                Keys.onLeftPressed: scrollTo(contentX - 40, contentY)
                Keys.onRightPressed: scrollTo(contentX + 40, contentY)
                Keys.onUpPressed: scrollTo(contentX, contentY - 40)
                Keys.onDownPressed: scrollTo(contentX, contentY + 40)
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Home || event.key === Qt.Key_End) {
                        const end = event.key === Qt.Key_End;
                        scrollTo(end ? maxX : 0, end ? maxY : 0);
                        event.accepted = true;
                    }
                }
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
