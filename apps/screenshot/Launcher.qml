pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Controls.impl as Impl
import QtQuick.Templates as T

ApplicationWindow {
    id: root
    required property var workflow

    readonly property var modes: workflow.modes
    readonly property var delays: [0, 3000, 5000, 10000]
    readonly property string diagnostic: workflow.page === "launcher" ? workflow.message : ""
    property var warningPalette: null

    Component.onCompleted: {
        // Keep the optional import isolated from the launcher, and retain the live binding.
        try {
            warningPalette = Qt.createQmlObject(
                'import QtQml; import Holonight.Core; QtObject { readonly property var warning: typeof HoloniightPalette === "undefined" ? undefined : HoloniightPalette.warning }',
                root, "WarningPalette");
        } catch (error) {
            // Standalone installations can use the window palette.
        }
    }

    title: qsTr("HoloNight Screenshot")
    visible: root.workflow.page === "launcher"
    width: 460
    height: Math.max(190, launcher.implicitHeight + 32)
    minimumWidth: 400
    minimumHeight: launcher.implicitHeight + 32
    onClosing: root.workflow.closeWindow()

    function showDiagnostic(): void {
        if (!visible || diagnostic === "" || details.visible)
            return;
        // Popup restores the previously focused control on Escape.
        if (capture.enabled)
            capture.forceActiveFocus(Qt.TabFocusReason);
        details.open();
    }

    onDiagnosticChanged: if (diagnostic !== "")
        Qt.callLater(showDiagnostic)
    onVisibleChanged: if (visible && diagnostic !== "")
        Qt.callLater(showDiagnostic)

    Shortcut {
        sequence: "Escape"
        enabled: root.visible && !details.visible
        autoRepeat: false
        onActivated: root.close()
    }

    component SegmentedBar: Rectangle {
        Layout.fillWidth: true
        color: root.palette.button
        border.color: root.palette.mid
        radius: 10
    }

    component LauncherButton: T.Button {
        id: control

        property bool primary: false
        readonly property bool accented: enabled && (checked || primary)
        readonly property color foreground: accented ? palette.highlightedText : palette.buttonText
        property color iconColor: foreground

        focusPolicy: Qt.StrongFocus
        hoverEnabled: true
        implicitHeight: primary ? 44 : 36
        implicitWidth: contentItem.implicitWidth + 16

        background: Rectangle {
            radius: 8
            color: {
                if (control.accented)
                    return control.down ? Qt.tint(control.palette.highlight, Qt.alpha(control.palette.highlightedText, 0.18))
                                        : control.hovered ? Qt.tint(control.palette.highlight, Qt.alpha(control.palette.highlightedText, 0.09))
                                                          : control.palette.highlight;
                if (control.enabled && (control.down || control.hovered))
                    return Qt.tint(control.palette.button, Qt.alpha(control.palette.buttonText, control.down ? 0.16 : 0.08));
                return control.primary ? control.palette.button : "transparent";
            }
            border.width: control.visualFocus ? 2 : control.primary && !control.enabled ? 1 : 0
            border.color: control.visualFocus ? (control.accented ? control.palette.highlightedText : control.palette.highlight)
                                              : control.palette.mid
        }

        contentItem: Item {
            implicitWidth: caption.implicitWidth
            implicitHeight: caption.implicitHeight

            Row {
                id: caption
                anchors.centerIn: parent
                spacing: 8

                Impl.IconImage {
                    width: 20
                    height: 20
                    anchors.verticalCenter: parent.verticalCenter
                    visible: control.icon.source.toString() !== ""
                    source: control.icon.source
                    color: control.iconColor
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: control.text
                    textFormat: Text.PlainText
                    color: control.foreground
                    font: control.font
                }
            }
        }
    }

    ColumnLayout {
        id: launcher

        anchors.fill: parent
        anchors.margins: 16
        spacing: 12
        visible: root.workflow.page === "launcher"

        ButtonGroup {
            id: targets
        }

        SegmentedBar {
            implicitHeight: targetRow.implicitHeight + 4

            RowLayout {
                id: targetRow
                anchors.fill: parent
                anchors.margins: 2
                spacing: 2

                Repeater {
                    model: root.modes.length

                    delegate: Item {
                        id: targetCell
                        required property int index
                        readonly property var modelData: root.modes[index]

                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredWidth: 1
                        implicitHeight: mode.implicitHeight

                        HoverHandler {
                            id: targetHover
                            enabled: !targetCell.modelData.available && targetCell.modelData.reason !== ""
                        }

                        ToolTip {
                            objectName: "availability-tooltip"
                            visible: targetHover.hovered
                            delay: 500
                            text: targetCell.modelData.reason
                        }

                        LauncherButton {
                            id: mode
                            anchors.fill: parent
                            objectName: "target-" + targetCell.modelData.name
                            text: targetCell.modelData.name === "area" ? qsTr("Region") : targetCell.modelData.name === "window" ? qsTr("Window") : qsTr("Screen")
                            icon.source: targetCell.modelData.name === "area" ? "qrc:/screenshot/icons/region.svg"
                                       : targetCell.modelData.name === "window" ? "qrc:/screenshot/icons/window.svg"
                                       : "qrc:/screenshot/icons/screen.svg"
                            checkable: true
                            checked: root.workflow.target === targetCell.modelData.name
                            enabled: targetCell.modelData.available
                            Accessible.description: targetCell.modelData.reason
                            ButtonGroup.group: targets
                            onClicked: root.workflow.selectMode(targetCell.modelData.name)
                        }
                    }
                }
            }
        }

        SegmentedBar {
            implicitHeight: delayRow.implicitHeight + 4

            RowLayout {
                id: delayRow
                anchors.fill: parent
                anchors.margins: 2
                spacing: 2

                Label {
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    text: qsTr("Capture delay")
                }

                ButtonGroup {
                    id: delayButtons
                }

                Repeater {
                    model: [qsTr("None"), qsTr("3 s"), qsTr("5 s"), qsTr("10 s")]

                    delegate: LauncherButton {
                        required property int index
                        required property string modelData

                        objectName: "delay-" + index
                        Layout.preferredWidth: 60
                        implicitHeight: 32
                        text: modelData
                        checkable: true
                        checked: root.workflow.delayMs === root.delays[index]
                        ButtonGroup.group: delayButtons
                        onClicked: root.workflow.delayMs = root.delays[index]
                    }
                }

            }
        }

        Item {
            id: cursorRow
            Layout.fillWidth: true
            implicitHeight: cursor.implicitHeight

            CheckBox {
                id: cursor
                objectName: "include-cursor"
                text: qsTr("Include mouse cursor")
                checked: root.workflow.includeCursor
                onToggled: root.workflow.includeCursor = checked
            }

            LauncherButton {
                id: detailsButton
                objectName: "capture-details-button"
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                height: cursorRow.height
                visible: root.diagnostic !== ""
                icon.source: "qrc:/screenshot/icons/dialog-warning.svg"
                iconColor: root.warningPalette?.warning ?? root.palette.windowText
                Accessible.name: qsTr("Show capture details")
                ToolTip.text: Accessible.name
                ToolTip.delay: 500
                ToolTip.visible: hovered && !details.opened
                onClicked: details.open()
                onVisibleChanged: if (!visible)
                    details.close()
            }

            Popup {
                id: details
                objectName: "capture-details-popup"
                x: cursorRow.width - width
                y: -height - 4
                width: Math.min(cursorRow.width, 360)
                padding: 12
                focus: true
                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

                contentItem: ScrollView {
                    objectName: "capture-details-scroll"
                    clip: true
                    contentWidth: availableWidth
                    implicitHeight: Math.min(diagnosticLabel.implicitHeight,
                                             Math.max(0, cursorRow.y - details.topPadding - details.bottomPadding))
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ScrollBar.vertical.policy: ScrollBar.AsNeeded

                    Label {
                        id: diagnosticLabel
                        objectName: "capture-diagnostic"
                        width: details.availableWidth - 12
                        text: root.diagnostic
                        textFormat: Text.PlainText
                        wrapMode: Text.Wrap
                    }
                }
            }
        }

        CheckBox {
            objectName: "open-editor"
            text: qsTr("Open annotation editor")
            checked: root.workflow.openEditor
            onToggled: root.workflow.openEditor = checked
        }

        Item {
            Layout.fillHeight: true
        }

        RowLayout {
            Layout.fillWidth: true

            LauncherButton {
                id: capture
                objectName: "capture"
                Layout.fillWidth: true
                text: root.workflow.delayMs === 0 ? qsTr("Capture") : qsTr("Capture (%1 s)").arg(root.workflow.delayMs / 1000)
                Accessible.name: text
                primary: true
                icon.source: "qrc:/screenshot/icons/capture.svg"
                enabled: root.workflow.target !== ""
                onEnabledChanged: if (enabled && visible)
                    forceActiveFocus(Qt.TabFocusReason)
                onVisibleChanged: if (visible && enabled)
                    forceActiveFocus(Qt.TabFocusReason)
                Keys.onPressed: function (event) {
                    if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                        event.accepted = true;
                        if (!event.isAutoRepeat)
                            click();
                    }
                }
                onClicked: root.workflow.startCapture()
            }
        }
    }

    WindowPicker {
        workflow: root.workflow
    }

    Loader {
        active: root.workflow.page === "editor"
        sourceComponent: ApplicationWindow {
            title: qsTr("HoloNight Screenshot")
            transientParent: null
            id: editorWindow
            Component.onCompleted: root.workflow.showEditorWindow(editorWindow)
            minimumWidth: 760
            minimumHeight: 520
            onClosing: function (close) {
                close.accepted = false;
                Qt.callLater(root.workflow.closeWindow);
            }

            Editor {
                anchors.fill: parent
                workflow: root.workflow
            }
        }
    }
}
