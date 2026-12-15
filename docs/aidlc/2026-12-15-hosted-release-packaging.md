# Build release packages on GitHub-hosted runners

Status: Verified

## Inception

Move the Arch package build to an official Arch x86_64 cloud image on a hosted
Ubuntu runner. Keep the release asset names, tag validation, and full installed
artifact verification.

### Acceptance criteria

- [x] Build the existing release candidate locally using QEMU software emulation.
- [x] Run the unchanged full artifact verifier on a separate hosted runner before
  drafting tagged releases.
- [x] Dispatch a PR branch and confirm all three files are downloadable and the
  draft job is skipped.
- [x] Finish the existing v0.1.1 run with a disposable, single-job Arch runner and
  verify its draft before publication approval.

## Construction

- [x] Add the [signed-image QEMU helper](../../scripts/ci/build-arch-release.sh)
  and wire it into the [release workflow](../../.github/workflows/release.yml).
- [x] Document [branch rehearsal and log locations](../DEVELOPMENT.md#release-packaging).

## Verification and handoff

- ShellCheck, actionlint, and Git whitespace checks passed.
- The signature-verified Arch VM built commit `6deca00` using forced QEMU
  software emulation. Both asset checksums passed, and the package metadata
  confirmed version `0.1.1-1` and the `tomlplusplus` dependency.
- The hosted rehearsal at `fdbbf45` passed native packaging, dependency
  installation, headless Sway launcher and 800 × 600 PNG capture, clean
  package uninstall, all eight installed-consumer tests, and the source
  installer checks. The three release files downloaded successfully, both
  checksums matched, and the draft job was skipped.
  [Hosted rehearsal](https://github.com/lebedenko/holonight-screenshot/actions/runs/49567353867)
- The disposable runner finished the original release job and deregistered.
  Both draft checksums matched, the archive identified commit `6deca00`, the
  package declared version `0.1.1-1` and `tomlplusplus`, and the draft notes
  matched the tagged notes. Publication awaits approval.
  [Original release run](https://github.com/lebedenko/holonight-screenshot/actions/runs/49548742336)
