# Standalone acceptance

Status: Verified

## Inception

Use the shared pinned Arch image for standalone acceptance and GitHub CI. Keep native development and the extended analyzers available as explicit tasks.

### Acceptance criteria

- Run the shared quality-helper tests, all development CTest entries, formatting, clang-tidy, QML lint, and REUSE in the pinned image.
- Install Release into a disposable prefix and test a separate build against the installed capture package.
- Verify both executable payloads in the staged prefix.

## Construction

Use the shared container launcher and keep the installed-package check in the integration tier.

## Verification and handoff

- The pinned formatter, shared quality-helper tests, formatting check, REUSE, clang-tidy, and QML lint passed.
- All nine development CTest entries passed with Qt offscreen, fake helpers, and private Wayland sockets for capture tests. The launcher assertion now checks the current icon color property. The session test renews its one-shot Wayland connection and enables hover for the tooltip assertion. Clipboard success exits cleanly when a session bus is unavailable.
- Release staging and all eight installed-consumer CTest entries passed with `SCREENSHOT_USE_INSTALLED_CAPTURE=ON`. The staged Screenshot executable printed its help, and the staged Color Picker was executable with all shared libraries resolved.
