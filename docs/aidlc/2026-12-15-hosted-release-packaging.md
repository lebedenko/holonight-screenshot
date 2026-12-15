# Build release packages on GitHub-hosted runners

Status: Implemented

## Inception

Move the Arch package build to an official Arch x86_64 cloud image on a hosted
Ubuntu runner. Keep the release asset names, tag validation, and full installed
artifact verification.

### Acceptance criteria

- [x] Build the existing release candidate locally using QEMU software emulation.
- Run the unchanged full artifact verifier on a separate hosted runner before
  drafting tagged releases.
- Dispatch a PR branch and confirm all three files are downloadable and the
  draft job is skipped.
- Finish the existing v0.1.1 run with a disposable, single-job Arch runner and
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
- Hosted branch rehearsal and verification of the existing draft are pending.
