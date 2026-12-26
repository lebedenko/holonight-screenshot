import QtQuick

QtObject {
    id: theme

    required property Item target
    property var provider: null
    readonly property var core: provider?.roles

    Component.onCompleted: {
        try {
            provider = Qt.createQmlObject(
                'import QtQml; import Holonight.Core; QtObject { readonly property var roles: HoloniightPalette }',
                theme, "CapturePalette");
        } catch (error) {
            // Standalone Qt installations have no HoloNight module.
        }
    }

    // Only substitute elevated roles for the theme's own window defaults.
    // A different Qt palette (including Fusion) keeps its exact role values.
    readonly property bool themed: !!core && target.palette.window === core.background
    readonly property color elevated: themed ? core.surfaceElevated : target.palette.window
    readonly property color text: target.palette.windowText
    readonly property color secondary: themed && text === core.textPrimary ? core.textSecondary : text
    readonly property color raised: target.palette.button
    readonly property color border: target.palette.mid
    // Some Core versions expose a fully transparent scrim. Keep the
    // outside-selection cue visible unless the Qt shadow itself is transparent.
    readonly property color scrim: themed && core.scrim.a > 0 ? core.scrim
        : Qt.alpha(target.palette.shadow, target.palette.shadow.a * 0.57)
    readonly property color accent: target.palette.accent

    // Accent and Highlight are independent. HighlightedText cannot be assumed
    // to contrast with a custom accent over arbitrary image content.
    function linear(channel: real): real {
        return channel <= 0.04045 ? channel / 12.92 : Math.pow((channel + 0.055) / 1.055, 2.4);
    }
    readonly property real luminance: 0.2126 * linear(accent.r) + 0.7152 * linear(accent.g) + 0.0722 * linear(accent.b)
    readonly property color edge: core && accent === core.primary ? core.onPrimary
        : luminance > 0.179 ? "black" : "white"

    function buttonFill(button: var): color {
        if (!button.enabled || (!button.down && !button.hovered))
            return button.palette.button;
        // The HoloNight button style resolves state roles and palette overrides.
        const colors = button.controlColors?.colors;
        if (colors)
            return button.down ? colors.buttonPressed : colors.buttonHover;
        const fill = button.palette.button;
        if (fill.a < 1)
            return fill;
        return Qt.tint(fill, Qt.alpha(button.palette.buttonText, button.down ? 0.16 : 0.08));
    }
}
