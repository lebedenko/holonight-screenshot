# Publish HoloNight Screenshot 0.2.0

Status: Verified

## Inception

Refresh the [README](../../README.md) and publish the [release notes](../releases/v0.2.0.md) with fresh packages from the verified tag. Preserve the [local candidate](2026-12-27-release-candidate.md), its physical testing limitations, application behavior and workflows.

### Acceptance criteria

- [x] Three current Wayland screenshots illustrate the documented actions without personal content.
- [x] Documentation checks, native tests, licensing, integration and version checks pass.
- [x] GitHub Acceptance passes before tagging. Release builds and tests both downloads.
- [x] The latest public release has matching notes, checksums, source revision and package version.

## Construction

- [x] Capture isolated sample sessions and review documentation and installation commands.
- [x] Push main, verify Acceptance and push the annotated tag.
- [x] Verify the draft, publish and confirm public downloads.

## Verification and handoff

- Captured the launcher, CLI region overlay and editor with the dev executable in headless Sway using a temporary home, private session bus and synthetic weekly distances. Reviewed all PNGs at native size and with a maximum width of 830 pixels.
- Checked local Markdown targets, anchors and image references, including the tagged guide paths against the release tree. External URLs responded successfully. Tested checksum filters with both local candidate files, incorrect hashes and missing entries. Both failure cases blocked the next command.
- The sandbox denied Unix sockets. With socket access, `task test` passed all 12 targets. `task license-check` and `git diff --check` passed. The executable and generated HolonightScreenshotConfigVersion.cmake report 0.2.0.
- With Docker access, `task check:integration` passed all 12 in-tree and 9 installed-consumer tests, static analysis and installation checks. Physical multi-monitor pointer travel at fractional scale, keyboard focus, live appearance changes and GPU frame pacing remain unverified on hardware.

### Publication

- Fast-forwarded main to `f93147d753e1794b717eacf8ab556624fbcdeb34`. [Acceptance](https://github.com/lebedenko/holonight-screenshot/actions/runs/52122926516) passed before the annotated v0.2.0 tag was pushed. GitHub reported a tag-creation restriction bypass on the ordinary push. The remote tag resolves to that commit.
- [Tag Acceptance](https://github.com/lebedenko/holonight-screenshot/actions/runs/52123838154) and the [Release workflow](https://github.com/lebedenko/holonight-screenshot/actions/runs/52123838147) passed, including source packaging, native Arch packaging, disposable installation tests and draft creation.
- Downloaded the draft and checked the notes against the tagged Markdown, both SHA256SUMS entries, the Git archive commit and screenshots, Arch metadata (0.2.0-1, x86_64) and Capture metadata (0.2.0).
- Published [v0.2.0](https://github.com/lebedenko/holonight-screenshot/releases/tag/v0.2.0) as latest stable. The public latest URL resolved to the release with both pinned guide links. All three anonymous downloads returned HTTP 200 and matched the draft byte for byte. Both archive checksums passed again.

| Public asset | SHA-256 |
| --- | --- |
| `holonight-screenshot-0.2.0.tar.gz` | `b0656e4d037cce652757d002eb0e8bd6bc7c8e681096a1b1a7bf176ab2d2c63c` |
| `holonight-screenshot-0.2.0-1-x86_64.pkg.tar.zst` | `3abd8e24c95e8689315fcdfdacef098ed1f46f3d424816ab61fedb9cdc6e9716` |
