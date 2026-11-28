pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: root
    required property var workflow

    objectName: "window-picker"
    title: qsTr("Choose a Window")
    transientParent: null
    minimumWidth: 400
    minimumHeight: 260

    function updateVisibility() {
        if (workflow.page === "picker") {
            width = 460;
            height = 380;
            picker.forceActiveFocus();
            show();
        } else {
            hide();
        }
    }

    Component.onCompleted: updateVisibility()

    Connections {
        target: root.workflow
        function onPageChanged() {
            root.updateVisibility();
        }
    }

    onClosing: function (close) {
        close.accepted = false;
        root.workflow.closeWindow();
    }

    Shortcut {
        sequence: "Escape"
        enabled: root.workflow.page === "picker"
        onActivated: root.workflow.cancelPicker()
    }

    Shortcut {
        sequences: ["Return", "Enter"]
        autoRepeat: false
        enabled: root.workflow.page === "picker"
        onActivated: {
            if (pickerCancel.activeFocus)
                root.workflow.cancelPicker();
            else if (root.workflow.selectedWindow !== "")
                root.workflow.confirmWindow();
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 10

        Label {
            text: qsTr("Choose a window to capture")
        }

        ListView {
            id: picker

            objectName: "window-picker-list"
            Layout.fillWidth: true
            Layout.fillHeight: true

            Accessible.name: qsTr("Open windows")
            clip: true
            model: root.workflow.windows
            keyNavigationEnabled: false

            activeFocusOnTab: true
            onCountChanged: Qt.callLater(revealSelection)

            Keys.onUpPressed: root.workflow.moveSelection(-1)
            Keys.onDownPressed: root.workflow.moveSelection(1)

            ScrollBar.vertical: ScrollBar {}

            function revealSelection() {
                for (let i = 0; i < count; ++i) {
                    if (model[i].id === root.workflow.selectedWindow) {
                        positionViewAtIndex(i, ListView.Contain);
                        return;
                    }
                }
            }

            Connections {
                target: root.workflow
                function onSelectionChanged() {
                    Qt.callLater(picker.revealSelection);
                }
            }

            delegate: ItemDelegate {
                id: windowDelegate
                required property var modelData

                width: ListView.view.width
                text: (modelData.title || qsTr("Untitled window")) + (modelData.appName ? "\n" + modelData.appName : "")
                highlighted: root.workflow.selectedWindow === modelData.id
                Accessible.selected: highlighted
                contentItem: Label {
                    text: windowDelegate.text
                    textFormat: Text.PlainText
                    elide: Text.ElideRight
                    maximumLineCount: 2
                }
                onClicked: {
                    root.workflow.selectWindow(modelData.id);
                    picker.forceActiveFocus();
                }
                onDoubleClicked: {
                    root.workflow.selectWindow(modelData.id);
                    root.workflow.confirmWindow();
                }
            }

            Label {
                anchors.centerIn: parent
                visible: picker.count === 0
                text: qsTr("No open windows")
            }
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight

            Button {
                id: pickerCancel

                objectName: "window-picker-cancel"
                text: qsTr("Cancel")
                onClicked: root.workflow.cancelPicker()
            }

            Button {
                objectName: "window-picker-capture"
                text: qsTr("Capture")
                highlighted: true
                enabled: root.workflow.selectedWindow !== ""
                onClicked: root.workflow.confirmWindow()
            }
        }
    }
}
