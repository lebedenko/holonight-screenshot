# M10 — Inspector borders

Status: Verified

## Inception

Align property fields and separators while preserving samples and layout.

### Acceptance criteria

- [x] Check keyboard focus, pointer activation, live palettes, accents and Fusion.

## Construction

- [x] Use InteractionSurface for popover fields and the palette mid role for dividers.

## Verification and handoff

EditorProperties uses the same mid role as the popover frame. EditorColorDialog and EditorFontDialog use EditorFieldSurface to retain style metrics while sharing the InteractionSurface ring. The session and editor targets passed after enabling local sockets. Explicit Fusion color, font and save tests passed (including live palette and yellow accent changes). QML lint passed. Physical theme review remains pending.
