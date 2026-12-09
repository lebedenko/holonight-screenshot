# Opaque editor redaction

Status: Verified

## Inception

Obscure starts each capture in Blur mode and retains saved strength. Redact covers source pixels with opaque black in preview and both output actions. Selected marks support mode changes, movement, resize, crop, and history.

## Construction

- [x] Added per-mark mode and composed opaque masks before Blur samples pixels and above all marks in the [editor document](../../apps/screenshot/editor_document.cpp).
- [x] Exposed mode and conditional strength in the [properties panel](../../apps/screenshot/EditorProperties.qml).

## Verification and handoff

- The focused editor and session tests passed. The editor test compares exports where source pixels differ only inside a fractional redaction overlapping an earlier Blur and a later Line. It checks black opacity and coverage, nearby pixels, mode changes, movement, resizing, crop, and undo and redo.
- The session test used the editor’s Copy and Save buttons and decoded both PNGs. It checked their pixels, crop dimensions, and Display P3 profile against the rendered image.
- `task test` passed all 10 suites. `task qml-lint` passed.
