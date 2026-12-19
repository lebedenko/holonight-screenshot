# Repository workflow

Before changing capture and editor chrome, preserving annotation and image colors, read the umbrella theme usage rules
([coordinated checkout](../docs/design/theme-usage.md) · [standalone](https://github.com/lebedenko/holonight/blob/main/docs/design/theme-usage.md)).

## Codex session scope

The repository where the session starts defines its scope for the entire session.
Start cross-repository work and umbrella work, including changing component
pins and coordinated installation, from the HoloNight umbrella root.

If the session starts in a component checkout or any directory within it,
keep edits, Git operations, and verification scoped to that component. If the
task requires work in the umbrella or another component, stop and tell the
user which work must be done from a new session at the umbrella root. Changing
directories or invoking tools against another checkout does not broaden the
session's scope.

Follow the [AI-DLC workflow](docs/aidlc/README.md) for feature, bug fix, and architecture work. Before implementation, create or update the change record with scope and acceptance criteria. During implementation, track progress there. Before handing off, record verification results and any outstanding checks. Keep the record with the implementation in the same review. Routine typo and formatting fixes can skip the record.
