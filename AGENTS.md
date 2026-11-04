# AGENTS.md — LightCams

Rules for a coding agent working inside the LightCams plugin. Links and paths are relative to this plugin.
A host project's own `AGENTS.md` / `CLAUDE.md` rules apply on top of these.

- **No host includes.** The plugin never includes a host project's headers, nor Slate, ImGui or editor headers.
  The runtime depends only on `Core`, `CoreUObject`, `Engine` and `GameplayTags`. Game integration, export and
  debug UI live in the host's modules.
- **Work from the contract.** [docs/contract.md](docs/contract.md) and the tests are the authority. Never copy,
  transcribe or work side by side with Lyra, Gameplay Cameras, ModularCameraSystem, ComposableCameraSystem or any
  other camera system's source.
- **Provenance row per file.** Every plugin source file adds a `File | Class | Notes` row to
  [docs/provenance.md](docs/provenance.md) in the step that creates it. Classes: `new`,
  `clean reimplementation`, `MIT-derived`, `idea credited`.
- **Tests live in `LightCamsTests`.** Specs sit under `Specs/<Area>/` and register `LightCams.<Area>.*`.

## Build and test

Build the host project's editor target first (its own build script, or UBT), with the editor closed.

| Task | Command |
|---|---|
| `LightCams.*` automation tests | `Tools/lc_test.sh [--project <uproject|dir>] [--standalone] [filter]` |
| Bench comparison after `lc_test.sh LightCams.Perf` | `Tools/lc_perf_compare.sh [--project ...] [--update] [--strict]` |

The project is `--project`, else the Git root, else the nearest ancestor holding exactly one `.uproject`.
`lc_test.sh` hands the filter to the project's `Tools/run_tests.sh` when it exists; `--standalone` runs
`UnrealEditor-Cmd` directly (Linux; engine from `UE_ROOT` or the `.uproject`'s `EngineAssociation`).
Exit codes: `0` clean, `1` failed tests or a strict regression, `2` usage or setup, `3` timeout, crash or an
incomplete run.
