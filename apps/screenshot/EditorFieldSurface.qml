import QtQuick

InteractionSurface {
    id: frame

    // Retain the style's implicit background dimensions and input padding.
    anchors.fill: parent
    z: -1
    radius: 7
    baseFill: true
    pressed: false
    hovered: false
    keyboardFocus: control.activeFocus && (control.focusReason === Qt.TabFocusReason
        || control.focusReason === Qt.BacktabFocusReason || control.focusReason === Qt.ShortcutFocusReason)

    Binding {
        target: frame.control.background
        property: "visible"
        value: false
    }
}
