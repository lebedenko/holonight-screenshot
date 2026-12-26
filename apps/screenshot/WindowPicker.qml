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
            search.forceActiveFocus(Qt.TabFocusReason);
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
        autoRepeat: false
        onActivated: {
            if (search.text.length)
                search.clear();
            else
                root.workflow.cancelPicker();
        }
    }

    Shortcut {
        sequence: "Ctrl+F"
        enabled: root.workflow.page === "picker"
        onActivated: {
            search.forceActiveFocus(Qt.ShortcutFocusReason);
            search.selectAll();
        }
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

        TextField {
            id: search
            objectName: "window-picker-search"
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.bottomMargin: 12
            placeholderText: qsTr("Search windows…")
            Accessible.name: qsTr("Search windows")
            text: root.workflow.windowSearch
            onTextChanged: root.workflow.windowSearch = text
            Keys.onDownPressed: picker.navigate(1)
            Keys.onUpPressed: picker.navigate(-1)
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

            property bool keyboardNavigation: true
            onActiveFocusChanged: keyboardNavigation = activeFocus

            function navigate(direction: int): void {
                forceActiveFocus(Qt.TabFocusReason);
                keyboardNavigation = true;
                root.workflow.moveSelection(direction);
                revealSelection();
            }

            Keys.onUpPressed: navigate(-1)
            Keys.onDownPressed: navigate(1)
            Keys.onPressed: function(event) {
                if (event.modifiers !== Qt.NoModifier)
                    return;
                if (event.key === Qt.Key_J)
                    navigate(1);
                else if (event.key === Qt.Key_K)
                    navigate(-1);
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
                required property int index
                required property string windowId
                required property string title
                required property string appName
                required property string appIcon

                readonly property string displayTitle: title || qsTr("Untitled window")
                readonly property string subtitle: appName === displayTitle ? "" : appName

                readonly property bool keyboardTarget: picker.activeFocus && picker.keyboardNavigation
                    && (root.workflow.selectedWindow ? highlighted : index === 0)
                focusPolicy: Qt.NoFocus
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

                // Holonight ItemDelegate owns the live palette, state fills and focus ring.
                // Other styles need a solid selection and a separate list cursor.
                function configureStyle(control: var): void {
                    if (control.keyboardCursor !== undefined && control.controlColors) {
                        control.keyboardCursor = Qt.binding(() => windowDelegate.keyboardTarget);
                        styleColors = Qt.binding(() => control.controlColors.colors);
                    } else {
                        const surface = fallbackBackground.createObject(control);
                        background = surface;
                        selectedInk = Qt.binding(() => surface.ink);
                    }
                }

                property var styleColors: null
                Component.onCompleted: configureStyle(windowDelegate)
                property color selectedInk: styleColors?.onPrimary ?? palette.highlightedText
                readonly property color normalInk: styleColors?.textPrimary ?? palette.windowText

                Component {
                    id: fallbackBackground

                    Rectangle {
                        id: fill
                        radius: 8
                        color: windowDelegate.highlighted ? (windowDelegate.down ? Qt.darker(windowDelegate.palette.accent, 1.15)
                            : windowDelegate.hovered ? Qt.lighter(windowDelegate.palette.accent, 1.08) : windowDelegate.palette.accent)
                            : windowDelegate.down ? windowDelegate.palette.mid
                            : windowDelegate.hovered ? windowDelegate.palette.midlight : "transparent"

                        // Qt has no on-accent role. Choose a contrasting foreground for each state.
                        function linear(c: real): real {
                            return c <= 0.04045 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4);
                        }
                        readonly property real luminance: 0.2126 * linear(color.r) + 0.7152 * linear(color.g) + 0.0722 * linear(color.b)
                        readonly property color ink: luminance > 0.179 ? "black" : "white"

                        Rectangle {
                            anchors.fill: parent
                            radius: fill.radius
                            visible: windowDelegate.keyboardTarget
                            color: "transparent"
                            border.width: 2
                            border.color: windowDelegate.palette.highlight

                            Rectangle {
                                anchors.fill: parent
                                anchors.margins: parent.border.width
                                visible: windowDelegate.highlighted
                                radius: parent.radius - anchors.margins
                                color: "transparent"
                                border.color: fill.ink
                            }
                        }
                    }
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
                            objectName: "window-picker-title"
                            color: windowDelegate.highlighted ? windowDelegate.selectedInk : windowDelegate.normalInk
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
                            objectName: "window-picker-subtitle"
                            color: windowDelegate.highlighted ? windowDelegate.selectedInk
                                : windowDelegate.styleColors?.textSecondary ?? windowDelegate.palette.placeholderText
                            Accessible.ignored: true
                        }
                    }
                }
                onClicked: {
                    root.workflow.selectWindow(windowDelegate.windowId);
                    picker.forceActiveFocus(Qt.MouseFocusReason);
                    picker.keyboardNavigation = false;
                }
                onDoubleClicked: {
                    root.workflow.selectWindow(windowDelegate.windowId);
                    root.workflow.confirmWindow();
                }
            }

            Label {
                anchors.centerIn: parent
                visible: picker.count === 0
                objectName: "window-picker-empty"
                text: root.workflow.unfilteredWindowCount ? qsTr("No matching windows") : qsTr("No open windows")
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
