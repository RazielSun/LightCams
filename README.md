# LightCams

A light, data-driven camera plugin for Unreal Engine: Data Asset modes made of C++ stages, a plain-C++ runtime
that needs no world to test, and one collision solve after the blend.

**Status:** internal, not released. Version 0.6.0 (beta); changes in [CHANGELOG.md](CHANGELOG.md), integration notes (aim, cutscenes, travel) in [docs/integration.md](docs/integration.md). Public distribution is blocked on the
provenance gate: the owner must approve [docs/provenance.md](docs/provenance.md) and the notices before any
release.

## Modules

| Module | Type | Purpose |
|---|---|---|
| `LightCams` | Runtime | Camera runtime, presets, adoption and scripting library. Depends on `Core`, `CoreUObject`, `Engine`, `GameplayTags` (+ `Projects` privately). |
| `LightCamsTests` | DeveloperTool | Headless CQTest specs; no game code. |

## Documents

- [docs/contract.md](docs/contract.md) — the authoritative behavior contract; implement from it.
- [docs/provenance.md](docs/provenance.md) — origin class of every source file.
- [docs/contract.md#diagnostics-and-performance](docs/contract.md#diagnostics-and-performance) — runtime diagnostics and repeatable bench policy.
- [AGENTS.md](AGENTS.md) — rules for agents working in this plugin.

## Install and test

Copy or clone this repository into a project's `Plugins/LightCams`, enable `LightCams` in the `.uproject`
(it needs `CQTest`, enabled by the plugin descriptor), build the editor target, then run
`Plugins/LightCams/Tools/lc_test.sh`. Commands and exit codes: [AGENTS.md](AGENTS.md#build-and-test).

License: [MIT](LICENSE).
