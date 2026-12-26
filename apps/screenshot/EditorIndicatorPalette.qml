import QtQuick

QtObject {
    id: indicators

    required property var target
    property var provider: null

    Component.onCompleted: {
        try {
            provider = Qt.createQmlObject(
                'import QtQml; import Holonight.Core; QtObject { readonly property var roles: HoloniightPalette }',
                indicators, "EditorIndicatorRoles");
        } catch (error) {
            // Standalone Qt has no HoloNight module.
        }
    }

    // Arbitrary image pixels and HSV artwork need both extremes in either scheme.
    readonly property color light: "white"
    readonly property color dark: "black"
    readonly property color accent: target.palette.accent
    readonly property color edge: provider && accent === provider.roles.primary
        ? provider.roles.onPrimary : ink(accent)
    readonly property color border: target.palette.mid

    function borderEdge(boundary: color): color {
        return Qt.alpha(ink(boundary), boundary.a);
    }

    function linear(c: real): real {
        return c <= 0.04045 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4);
    }

    // HighlightedText belongs to Highlight. Choose the stronger WCAG contrast
    // against the actual sample or a custom Accent instead.
    function ink(sample: color): color {
        const l = 0.2126 * linear(sample.r) + 0.7152 * linear(sample.g) + 0.0722 * linear(sample.b);
        return l > 0.179 ? dark : light;
    }
}
