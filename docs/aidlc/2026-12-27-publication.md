# Publish HoloNight Screenshot 0.2.0

Status: In progress

## Inception

Refresh the [README](../../README.md) and publish the [release notes](../releases/v0.2.0.md) with fresh packages from the verified tag. Preserve the [local candidate](2026-12-27-release-candidate.md), its physical testing limitations, application behavior and workflows.

### Acceptance criteria

- [x] Three current Wayland screenshots illustrate the documented actions without personal content.
- [x] Documentation checks, native tests, licensing, integration and version checks pass.
- [ ] GitHub Acceptance passes before tagging. Release builds and tests both downloads.
- [ ] The latest public release has matching notes, checksums, source revision and package version.

## Construction

- [x] Capture isolated sample sessions and review documentation and installation commands.
- [ ] Push main, verify Acceptance and push the annotated tag.
- [ ] Verify the draft, publish and confirm public downloads.

## Verification and handoff

- Captured the launcher, CLI region overlay and editor with the dev executable in headless Sway using a temporary home, private session bus and synthetic weekly distances. Reviewed all PNGs at native size and with a maximum width of 830 pixels.
- Checked local Markdown targets, anchors and image references, including the tagged guide paths against the release tree. External URLs responded successfully. Tested checksum filters with both local candidate files, incorrect hashes and missing entries. Both failure cases blocked the next command.
- The sandbox denied Unix sockets. With socket access, `task test` passed all 12 targets. `task license-check` and `git diff --check` passed. The executable and generated HolonightScreenshotConfigVersion.cmake report 0.2.0.
- With Docker access, `task check:integration` passed all 12 in-tree and 9 installed-consumer tests, static analysis and installation checks. GitHub checks are pending. Physical multi-monitor pointer travel at fractional scale, keyboard focus, live appearance changes and GPU frame pacing remain unverified on hardware.
