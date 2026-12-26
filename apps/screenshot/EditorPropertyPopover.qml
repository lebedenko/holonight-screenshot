pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: popover

    required property string controlPrefix
    required property Item body
    required property Item initialFocus
    required property bool comboOpen
    required property bool validDraft
    property Item opener
    property real scrollOffset
    property bool restoreFocus: false
    property int focusReason: Qt.OtherFocusReason
    property bool closing: false
    signal applyDraft()

    readonly property point fieldPosition: {
        if (!opener || !parent)
            return Qt.point(0, 0);
        // Mapping alone does not track ancestor movement. The viewport and
        // inspector scroll position account for movement of the field.
        return positionFor(opener, parent, parent.width, parent.height, scrollOffset,
            opener.x, opener.y, opener.width, opener.height);
    }

    function positionFor(field: Item, viewport: Item, width: real, height: real,
                         offset: real, x: real, y: real, w: real, h: real): point {
        return field.mapToItem(viewport, 0, 0);
    }

    readonly property int viewportMargin: 8
    readonly property int fieldGap: 6
    readonly property real below: fieldPosition.y + (opener?.height ?? 0) + fieldGap
    readonly property bool fitsBelow: below + height <= (parent?.height ?? 0) - viewportMargin

    parent: Overlay.overlay
    modal: false
    focus: true
    closePolicy: Popup.CloseOnPressOutside
    width: Math.min(364, (parent?.width ?? 380) - 2 * viewportMargin)
    height: Math.min(implicitHeight, (parent?.height ?? 536) - 2 * viewportMargin)
    x: Math.max(viewportMargin, Math.min(fitsBelow ? fieldPosition.x : fieldPosition.x - width - fieldGap,
        (parent?.width ?? 380) - width - viewportMargin))
    y: Math.max(viewportMargin, Math.min(fitsBelow ? below : fieldPosition.y,
        (parent?.height ?? 536) - height - viewportMargin))

    function showFor(field: var) {
        focusReason = field.visualFocus ? Qt.TabFocusReason : Qt.MouseFocusReason;
        opener = field;
        restoreFocus = false;
        open();
    }

    function apply(keyboard = true) {
        if (!visible || closing || comboOpen || !validDraft)
            return;
        dismiss(true, keyboard);
        applyDraft();
    }

    function dismiss(returnFocus, keyboard = true) {
        if (closing)
            return;
        focusReason = keyboard ? Qt.TabFocusReason : Qt.MouseFocusReason;
        restoreFocus = returnFocus;
        close();
    }

    onAboutToShow: {
        closing = false;
        const flickable = scroll.contentItem as Flickable;
        if (flickable)
            flickable.contentY = 0;
    }
    onOpened: initialFocus.forceActiveFocus(focusReason)
    onAboutToHide: closing = true
    onClosed: {
        const field = opener;
        opener = null;
        if (restoreFocus && field?.visible && field.enabled)
            field.forceActiveFocus(focusReason);
    }
    onOpenerChanged: {
        if (visible && !opener)
            dismiss(false);
    }

    Connections {
        target: popover.opener
        function onVisibleChanged() {
            if (!popover.opener?.visible)
                popover.dismiss(false);
        }
        function onEnabledChanged() {
            if (!popover.opener?.enabled)
                popover.dismiss(false);
        }
    }

    Shortcut {
        sequence: "Escape"
        enabled: popover.visible && !popover.comboOpen
        autoRepeat: false
        onActivated: popover.dismiss(true)
    }

    Shortcut {
        sequences: ["Ctrl+Return", "Ctrl+Enter"]
        enabled: popover.visible && !popover.comboOpen
        autoRepeat: false
        onActivated: popover.apply()
    }

    Connections {
        target: scroll.Window.window
        function onActiveFocusItemChanged() {
            if (!popover.visible)
                return;
            let field = scroll.Window.window?.activeFocusItem;
            const flickable = scroll.contentItem as Flickable;
            for (let item = field; item && flickable; item = item.parent) {
                // Include the ring around the font list and oversized preview.
                if (item instanceof InteractionSurface)
                    field = item;
                if (item !== popover.body)
                    continue;
                const top = field.mapToItem(flickable.contentItem, 0, 0).y;
                const bottom = top + field.height;
                if (top < flickable.contentY)
                    flickable.contentY = Math.max(0, top);
                else if (bottom > flickable.contentY + flickable.height)
                    flickable.contentY = Math.min(flickable.contentHeight - flickable.height, bottom - flickable.height);
                break;
            }
        }
    }

    background: Rectangle {
        radius: 8
        color: popover.palette.window
        border.color: popover.palette.mid
    }

    header: Label {
        text: popover.title
        color: popover.palette.windowText
        font.weight: Font.DemiBold
        leftPadding: popover.leftPadding
        rightPadding: popover.rightPadding
        topPadding: 12
        bottomPadding: 8
    }

    contentItem: ScrollView {
        id: scroll
        objectName: popover.controlPrefix + "-controls"
        clip: true
        contentWidth: availableWidth
        contentHeight: popover.body.implicitHeight
        implicitHeight: contentHeight
        rightPadding: effectiveScrollBarWidth
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

        Component.onCompleted: popover.body.parent = scroll.contentItem
    }

    Binding {
        popover.body.width: scroll.availableWidth
    }

    footer: Item {
        implicitHeight: buttons.implicitHeight + popover.padding

        RowLayout {
            id: buttons
            anchors.right: parent.right
            anchors.rightMargin: popover.rightPadding

            Button {
                objectName: popover.controlPrefix + "-cancel"
                text: qsTr("Cancel")
                onClicked: popover.dismiss(true, visualFocus)
            }
            Button {
                objectName: popover.controlPrefix + "-ok"
                text: qsTr("Apply")
                enabled: popover.validDraft
                onClicked: popover.apply(visualFocus)
            }
        }
    }
}
