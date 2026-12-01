pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: root
    required property var workflow
    property bool pickerHoverEnabled: false

    objectName: "window-picker"
    title: qsTr("Choose a Window")
    transientParent: null
    minimumWidth: 400
    minimumHeight: 260

    function updateVisibility() {
        if (workflow.page === "picker") {
            pickerHoverEnabled = false;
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
        enabled: root.workflow.page === "picker" && (pickerCancel.activeFocus || root.workflow.selectedWindow !== "")
        onActivated: {
            if (pickerCancel.activeFocus)
                root.workflow.cancelPicker();
            else
                root.workflow.confirmWindow();
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Label {
            Layout.leftMargin: 16
            Layout.topMargin: 16
            Layout.bottomMargin: 12
            text: qsTr("Choose a window to capture")
            font.weight: Font.Medium
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: root.palette.mid
        }

        ListView {
            id: picker

            objectName: "window-picker-list"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.topMargin: 8
            Layout.bottomMargin: 8

            Accessible.name: qsTr("Open windows")
            spacing: 4
            clip: true
            model: root.workflow.windows
            keyNavigationEnabled: false

            activeFocusOnTab: true

            Keys.onUpPressed: root.workflow.moveSelection(-1)
            Keys.onDownPressed: root.workflow.moveSelection(1)
            Keys.onPressed: function(event) {
                if (event.modifiers !== Qt.NoModifier)
                    return;
                if (event.key === Qt.Key_J)
                    root.workflow.moveSelection(1);
                else if (event.key === Qt.Key_K)
                    root.workflow.moveSelection(-1);
                else
                    return;
                event.accepted = true;
            }

            ScrollBar.vertical: ScrollBar {
                hoverEnabled: root.pickerHoverEnabled
            }

            function revealSelection() {
                const row = root.workflow.selectedWindowRow();
                if (row >= 0)
                    positionViewAtIndex(row, ListView.Contain);
            }

            Connections {
                target: root.workflow
                function onSelectionChanged() {
                    Qt.callLater(picker.revealSelection);
                }
            }

            delegate: ItemDelegate {
                id: windowDelegate
                required property string windowId
                required property string title
                required property string appName
                required property string appIcon

                readonly property string displayTitle: title || qsTr("Untitled window")
                readonly property string subtitle: appName === displayTitle ? "" : appName

                width: picker.width
                implicitHeight: Math.max(46, implicitContentHeight + topPadding + bottomPadding)
                horizontalPadding: 10
                verticalPadding: 5
                hoverEnabled: root.pickerHoverEnabled
                text: displayTitle
                highlighted: root.workflow.selectedWindow === windowDelegate.windowId
                Accessible.name: subtitle ? displayTitle + "\n" + subtitle : displayTitle
                Accessible.selected: highlighted

                ToolTip.visible: root.pickerHoverEnabled && hovered && titleLabel.truncated
                ToolTip.delay: 500
                ToolTip.text: displayTitle

                background: Rectangle {
                    radius: 8
                    color: windowDelegate.highlighted ? Qt.alpha(windowDelegate.palette.accent, 0.18)
                           : windowDelegate.hovered ? Qt.alpha(windowDelegate.palette.text, 0.08)
                           : "transparent"
                    border.width: windowDelegate.highlighted ? 1 : 0
                    border.color: windowDelegate.palette.accent
                }

                contentItem: RowLayout {
                    spacing: 10

                    Image {
                        objectName: "window-picker-app-icon"
                        Layout.preferredWidth: 24
                        Layout.preferredHeight: 24
                        sourceSize: Qt.size(24, 24)
                        fillMode: Image.PreserveAspectFit
                        source: windowDelegate.appIcon ? "image://window-icon/" + encodeURIComponent(windowDelegate.appIcon) : ""
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1

                        Label {
                            id: titleLabel

                            Layout.fillWidth: true
                            text: windowDelegate.displayTitle
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            maximumLineCount: 1
                            font.weight: Font.Medium
                            Accessible.ignored: true
                        }

                        Label {
                            Layout.fillWidth: true
                            visible: windowDelegate.subtitle !== ""
                            text: windowDelegate.subtitle
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            maximumLineCount: 1
                            font.pointSize: windowDelegate.font.pointSize * 0.9
                            opacity: 0.72
                            Accessible.ignored: true
                        }
                    }
                }
                onClicked: {
                    root.workflow.selectWindow(windowDelegate.windowId);
                    picker.forceActiveFocus();
                }
                onDoubleClicked: {
                    root.workflow.selectWindow(windowDelegate.windowId);
                    root.workflow.confirmWindow();
                }
            }

            Label {
                anchors.centerIn: parent
                visible: picker.count === 0
                text: qsTr("No open windows")
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: root.palette.mid
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: actions.implicitHeight + actions.anchors.topMargin + actions.anchors.bottomMargin
            color: Qt.tint(root.palette.window, Qt.alpha(root.palette.buttonText, 0.045))

            RowLayout {
                id: actions

                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.rightMargin: 16
                anchors.topMargin: 12
                anchors.bottomMargin: 16

                Button {
                    id: pickerCancel

                    objectName: "window-picker-cancel"
                    text: qsTr("Cancel")
                    hoverEnabled: root.pickerHoverEnabled
                    onClicked: root.workflow.cancelPicker()
                }

                Button {
                    objectName: "window-picker-capture"
                    text: qsTr("Capture")
                    hoverEnabled: root.pickerHoverEnabled
                    highlighted: true
                    enabled: root.workflow.selectedWindow !== ""
                    onClicked: root.workflow.confirmWindow()
                }
            }
        }
    }
}
