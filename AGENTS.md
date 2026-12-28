# AGENTS.md — LightCams

Rules for a coding agent working inside the LightCams plugin. Links and paths are relative to this plugin.
A host project's own `AGENTS.md` / `CLAUDE.md` rules apply on top of these.

- **No host includes.** The plugin never includes a host project's headers, nor Slate, ImGui or editor headers.
  The runtime depends only on `Core`, `CoreUObject`, `Engine` and `GameplayTags`, plus `Projects` (private) to find its
  own `Config/Tags`. Runtime scripting (`BlueprintCallable` control APIs, `ULightCamsScriptLibrary`) stays in the runtime
  module; camera logic is never authored in Blueprint. Game integration, export and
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
| `LightCams.*` automation tests | `Tools/lc_test.sh [--project <uproject|dir>] [--standalone] [filter]`; extra editor args in `LC_TEST_ARGS` (standalone runs) |
| Plugin alone in a throwaway project (editor, Development, Shipping, tests) | `python3 Tools/check_plugin.py --engine <engine root>` |
| Provenance table covers every tracked file | `Tools/lc_provenance_check.sh` |
| No public header includes an internal one | `Tools/lc_header_check.sh` |
| Bench comparison after `lc_test.sh LightCams.Perf` | `Tools/lc_perf_compare.sh [--project ...] [--update] [--strict]` |
| Win64: build the host editor | `powershell -ExecutionPolicy Bypass -File Tools\lc_build_win64.ps1 [-Project <uproject>]` |
| Win64: tests (same filter and exit codes) | `Tools\lc_test_win64.ps1 [-Project ...] [-Standalone] [filter]`; extra editor args in `LC_TEST_ARGS` |
| Win64: drop-in PIE smoke on the host map | `Tools\lc_test_win64.ps1 LightCamsHost.` with `LC_TEST_ARGS=-LightCamsHostMap=<map> -LightCamsHostRig=<rig>` |
| Win64: bench comparison | `Tools\lc_perf_compare_win64.ps1 [-Update] [-Strict]` |
| Win64: plugin alone, strict includes | `Tools\lc_buildplugin_win64.ps1 [-Association 5.8 \| -Engine <root>] -OutDir D:\lcpkg [-TargetPlatforms Win64+Android]` |
| `*_LC` Blueprint variants of a host's pawn, controller, game mode | `UnrealEditor-Cmd <uproject> -run=pythonscript -script="<plugin>/Tools/lib/lc_make_variants.py <spec.json>"` |

The project is `--project`, else the Git root, else the nearest ancestor holding exactly one `.uproject`.
`lc_test.sh` hands the filter to the project's `Tools/run_tests.sh` when it exists; `--standalone` runs
`UnrealEditor-Cmd` directly (Linux; engine from `UE_ROOT` or the `.uproject`'s `EngineAssociation`).
Exit codes: `0` clean, `1` failed tests or a strict regression, `2` usage or setup, `3` timeout, crash or an
incomplete run.
