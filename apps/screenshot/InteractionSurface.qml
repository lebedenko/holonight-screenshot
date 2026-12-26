import QtQuick

Rectangle {
    id: surface

    required property var control
    property bool selected: false
    property bool flat: false
    property bool baseFill: false
    property bool outlined: !flat
    property bool hovered: control.hovered ?? false
    property bool pressed: control.down ?? false
    property bool keyboardFocus: control.visualFocus ?? false
    property int focusInset: 0
    property bool focusOverlay: false
    readonly property bool filled: control.enabled && selected
    readonly property color resting: filled ? control.palette.accent
        : baseFill ? control.palette.base : control.palette.button

    // Template buttons have no style-owned palette resolver. Load the same
    // roles optionally, keeping the effective Qt palette in standalone builds.
    property var provider: null
    Component.onCompleted: {
        try {
            provider = Qt.createQmlObject(`
                import QtQuick
                import Holonight.Core
                import Holonight.impl as Impl
                QtObject {
                    readonly property color focusColor: HoloniightPalette.borderFocus
                    readonly property int focusWidth: HnMetrics.focusBorderWidth
                    readonly property bool themed: surface.control.palette.window === HoloniightPalette.background
                    readonly property Impl.ControlPalette resolver: Impl.ControlPalette {
                        palette: surface.control.palette
                        colorGroup: !surface.control.enabled ? Impl.ControlPalette.Disabled
                            : surface.Window.window && !surface.Window.window.active ? Impl.ControlPalette.Inactive
                            : Impl.ControlPalette.Active
                        textRole: Impl.ControlPalette.ButtonText
                        fillRole: surface.baseFill ? Impl.ControlPalette.Base : Impl.ControlPalette.Button
                    }
                }`, surface, "InteractionPalette");
        } catch (error) {
            // Qt-only installation.
        }
    }
    readonly property var roles: provider?.themed ? provider.resolver.colors : null

    function linear(c: real): real {
        return c <= 0.04045 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4);
    }
    function luminance(c: color): real {
        return 0.2126 * linear(c.r) + 0.7152 * linear(c.g) + 0.0722 * linear(c.b);
    }
    // Qt has no on-accent role. HighlightedText belongs to text selection.
    readonly property color foreground: {
        if (!filled)
            return control.palette.buttonText;
        const l = luminance(color);
        if (roles) {
            const ink = luminance(roles.onPrimary);
            if (roles.onPrimary.a < 1 || (Math.max(l, ink) + 0.05) >= 4.5 * (Math.min(l, ink) + 0.05))
                return roles.onPrimary;
        }
        return l > 0.179 ? "black" : "white";
    }

    radius: 8
    color: {
        if (!control.enabled || (!hovered && !pressed))
            return flat && !filled ? "transparent" : resting;
        if (resting.a < 1)
            return resting;
        if (roles) {
            if (filled)
                return pressed ? roles.primaryPressed : roles.primaryHover;
            return pressed ? roles.buttonPressed : roles.buttonHover;
        }
        // Keep feedback visible even at the ends of the Qt palette range.
        const dark = luminance(resting) < 0.08;
        const lighten = pressed ? dark : luminance(resting) < 0.85;
        return Qt.tint(resting, Qt.alpha(lighten ? "white" : "black", pressed ? 0.16 : 0.08));
    }
    border.width: outlined && !filled ? 1 : 0
    border.color: control.palette.mid

    Rectangle {
        id: ring
        objectName: "interaction-focus"
        // SpinBox indicators sit above its background.
        parent: surface.focusOverlay ? surface.control : surface
        z: 1
        anchors.fill: parent
        anchors.margins: surface.focusInset
        visible: surface.control.enabled && surface.keyboardFocus
        color: "transparent"
        border.width: surface.provider?.focusWidth ?? 2
        border.color: surface.provider?.themed ? surface.provider.focusColor : surface.control.palette.link
        topLeftRadius: Math.max(0, surface.topLeftRadius - anchors.margins)
        topRightRadius: Math.max(0, surface.topRightRadius - anchors.margins)
        bottomLeftRadius: Math.max(0, surface.bottomLeftRadius - anchors.margins)
        bottomRightRadius: Math.max(0, surface.bottomRightRadius - anchors.margins)

        Rectangle {
            anchors.fill: parent
            anchors.margins: ring.border.width
            visible: surface.filled
            color: "transparent"
            radius: Math.max(0, surface.radius - anchors.margins)
            border.color: surface.foreground
        }
    }
}
