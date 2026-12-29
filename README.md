# LightCams

<p>
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-blue.svg" alt="License: MIT"></a>
  <img src="https://img.shields.io/badge/Unreal_Engine-5.8_%7C_5.9-313131.svg" alt="Unreal Engine 5.8 and 5.9">
  <img src="https://img.shields.io/badge/tested_on-Linux-lightgrey.svg" alt="Tested on Linux">
  <img src="https://img.shields.io/badge/version-0.7.1_beta-orange.svg" alt="Version 0.7.1 beta">
</p>

A light, data-driven camera plugin for Unreal Engine: Data Asset modes made of C++ stages, a plain-C++ runtime
that needs no world to test, and one collision solve after the blend.

**Status:** beta, version 0.7.1, for Unreal Engine 5.8 and 5.9 (built and tested on Linux for this release; Win64 was
last recorded as built for 0.2.0; Mac is not built; see [What was run](#what-was-run)). The C++ API may still change between
minor versions; breaking changes are marked in [CHANGELOG.md](CHANGELOG.md). License: [MIT](LICENSE).

<p align="center"><img src="docs/images/pipeline.png" alt="One LightCams frame: gameplay requests and level hints go to a resolver, the winning mode is pushed onto a blend stack, each live mode runs its chain of C++ stages (Pivot, OrbitByPitch, Shoulder, PivotDamping, Lens), the poses blend, collision runs once on the blended pose, the result is the base pose gameplay aims from, and additives (view kick, FOV punch, trauma shake) change only the picture" width="100%"></p>

## Why

A third-person camera in Unreal usually starts as a spring arm and a camera component, then grows Blueprint graphs for
aiming, crouching, cover and level shots, each one tuning the same arm in a different place. LightCams is for C++
projects that want that camera as data instead:

- **Modes are assets.** A mode is a Data Asset holding a short chain of C++ stages (pivot, orbit, shoulder, lens,
  look-at, drive, collision, shakes). Aim, crouch or a fixed level camera is another asset, not another graph.
- **One blend, then one collision solve.** Modes blend as poses; collision runs once on the result, so two modes
  blending never fight over the arm.
- **The camera never writes control rotation.** Gameplay aims from the base pose; view kicks, shakes and FOV punches
  sit on top and never move the bullets ([docs/integration.md](docs/integration.md#aim-read-getaimviewpoint-not-the-camera-manager)).
- **Testable without a world.** The runtime is plain C++ over value types, so a stage is tested with numbers;
  the plugin ships more than 300 headless specs and a bench with committed ceilings.
- **Drops into an existing game.** `Adopt` takes over an actor that already has a camera, copying its lens so the
  picture does not jump, and `Release` gives it back.

It is not for projects that want to build cameras without C++ in a node graph, or that need a camera editor with live
preview tooling: see the comparison below. It does not support VR yet, and it ships no art, maps or Blueprint content.
What else it does not do is under [Limitations](#limitations).

## Install

1. A C++ project (a Blueprint-only project gets a C++ class from **Tools > New C++ Class** first).
2. Put the plugin in `<Project>/Plugins/LightCams`: `git clone https://github.com/RazielSun/LightCams Plugins/LightCams`,
   or unpack a release there. Copy or clone it; do not symlink it, since UnrealBuildTool can fail on a plugin reached
   through a link. A plugin kept outside the project is listed in the `.uproject`'s `AdditionalPluginDirectories`.
3. Enable it in the `.uproject` (or **Edit > Plugins > Camera > LightCams**):

   ```json
   "Plugins": [ { "Name": "LightCams", "Enabled": true } ]
   ```

4. For C++ that uses LightCams types, add the module to your game module's `Build.cs`:

   ```csharp
   PublicDependencyModuleNames.AddRange(new string[] { "LightCams", "GameplayTags" });
   ```

5. Build the editor target. The runtime needs only engine modules (`Core`, `CoreUObject`, `Engine`, `GameplayTags`);
   no other plugin. The test module and `CQTest` are for editor targets only.

## Quick start

With the plugin installed and the editor built:

1. Press Play on any map with a pawn, open the console (`` ` ``) and type `lightcams.Adopt`. LightCams takes over the
   pawn's camera; with no rig named it copies that camera, so the picture should not jump.
2. Type `ShowDebug LightCams`: the rig, the live stack with weights, requests and parameters. `lightcams.DrawProbes 1`
   draws the collision sweeps; `lightcams.Release` gives the pawn its own camera back.
3. Make a real rig from the sample: enable **Python Editor Script Plugin** and **Editor Scripting Utilities**, then
   run [`Tools/lib/lc_make_rig.py`](Tools/lib/lc_make_rig.py) on [`Examples/third_person.json`](Examples/third_person.json)
   (command in [getting started](docs/getting-started.md#2-a-rig-from-the-example)). It makes an explore mode, an aim
   mode, a level-camera mode and a rig with collision and shakes under `/Game/LightCams/ThirdPerson`.
4. Play again and type `lightcams.Adopt /Game/LightCams/ThirdPerson/DA_TP_Rig.DA_TP_Rig`.
5. From gameplay, aim with `Camera->RequestModeByTag(this, FGameplayTag::RequestGameplayTag("LightCams.Mode.Aim"), 10)`
   and stop with `Camera->ClearRequest(this)`; or place an `ALightCamsHint` volume whose `ModeTag` is
   `LightCams.Mode.Fixed`.

In code, step 1 is `GetWorld()->GetSubsystem<ULightCamsAdoptionSubsystem>()->AdoptPlayers(Rig)`. A pawn that owns its
camera, a level camera and a stage of your own are in [docs/getting-started.md](docs/getting-started.md).

## Compared with other cameras

| | Spring arm + camera component | Camera manager / modifiers in Blueprint | Gameplay Cameras (engine plugin) | LightCams |
|---|---|---|---|---|
| Authoring | components and Blueprint | a `PlayerCameraManager` subclass, `CameraModifier`s | node graphs in a camera asset editor | Data Assets of C++ stages, or JSON through a script |
| Several modes (aim, crouch, level shots) | by hand, per arm | by hand | built in | a resolver by priority and a blend stack |
| Blending modes | by hand | `SetViewTargetWithBlend` between actors | built in | pose blend (linear or through the aim point) or offset decay |
| Collision | per arm (`SpringArm` probe) | up to the game | a node in the camera graph | once, after the blend; steering and a spring |
| Recoil and shakes vs aim | up to the game | camera shakes, up to the game | up to the game | presentation layer kept out of the aim view |
| An existing pawn | is the setup | is the setup | needs its camera component | `Adopt` takes over its camera and copies it |
| Tests shipped to users | none | none | none | 300+ headless specs, bench ceilings |
| Status | stable, part of the engine | stable, part of the engine | engine plugin, still evolving | one author, beta |

Where the others are better: the spring arm is the simplest thing that works and every tutorial uses it. A camera
manager of your own is the most direct place for a one-off camera. Gameplay Cameras comes with the engine, has a
visual editor and debugger, and lets designers build cameras without C++. LightCams has neither an editor nor a node
graph, its stage set is smaller, and one person maintains it. The Gameplay Cameras column is from Epic's public
documentation. LightCams copies no code from it or from any other camera system: it is written from its own
[contract](docs/contract.md) and tests. Some of its ideas come from elsewhere and are credited: Lyra's camera (Epic's Lyra
Starter Game) inspired the `IgnoreCameraCollision` actor tag, the front-side `CameraBlockingVolume` rule and the
stack of modes blending by weight, reimplemented without its code ([provenance](docs/provenance.md)).

## Documentation

Read these in this order:

| Document | For |
|---|---|
| [docs/getting-started.md](docs/getting-started.md) | Five setups: adopt from the console, the sample rig, a component on your pawn, a level camera, a stage of your own |
| [Examples/third_person.json](Examples/third_person.json) | The sample rig: explore, aim and level-camera modes, collision, shakes, transitions |
| [docs/integration.md](docs/integration.md) | What a game must know: aim, cutscenes, level cameras, travel, editor preview, VR |
| [docs/contract.md](docs/contract.md) | The authoritative behaviour of every stage, blend, solver and lifecycle rule |
| [CHANGELOG.md](CHANGELOG.md) | What changed per version; breaking changes are marked |
| [docs/provenance.md](docs/provenance.md) | The origin class of every file |
| [CONTRIBUTING.md](CONTRIBUTING.md), [AGENTS.md](AGENTS.md) | Working on the plugin: rules, build and test commands |

**Coding agents** in a project that uses LightCams: add a line to the project's own `AGENTS.md` / `CLAUDE.md` such as
"Camera: LightCams plugin; read `Plugins/LightCams/docs/getting-started.md` and `docs/contract.md` before camera work;
the camera never writes control rotation". The plugin's own `AGENTS.md` is for working on the plugin itself.

## Modules and headers

| Module | Type | Purpose |
|---|---|---|
| `LightCams` | Runtime | Camera runtime, presets, adoption and scripting library. Depends on `Core`, `CoreUObject`, `Engine`, `GameplayTags` (+ `Projects` privately). |
| `LightCamsTests` | Editor | Headless CQTest specs; no game code. Editor targets only, so a game build carries neither the specs nor `CQTest`. |

`LightCamsTypes.h` (pose, context, events, target), `LightCamsNodes.h` (base types for your own stages),
`LightCamsAssets.h` (mode and rig assets), `LightCamsStages.h` (the shipped stages, solvers, additives),
`LightCamsBuild.h` (presets, script library), `LightCamsComponent.h`, `LightCamsPlayerCameraManager.h`,
`LightCamsAdoption.h`, `LightCamsHint.h`. Everything else is `Internal/` or `Private/` to the plugin.

The code is platform-neutral (engine modules only, no platform-specific code); the descriptor lists no platforms.

## Limitations

- No node graph or camera editor; modes are edited as Data Assets in the Details panel, or made from JSON or C++.
- VR: not supported; head tracking is lost ([integration.md](docs/integration.md#vr)).
- Multiplayer: cameras are local to each machine; adoption is for local players only and does nothing on a dedicated server.
- Mac is never built; Win64 was not built for 0.7.0 or 0.7.1 (see below).
- Sample content is a JSON spec, not assets: no demo map ships.
- Custom gravity and scaled characters: the default `Eyes` pivot, `CrouchOffset` and the collision safe point work in
  world Z, and a character's eye height and crouch drop are its unscaled values. The `Feet` pivot anchor follows the
  actor's up vector and scale; a `ILightCamsTargetProvider` can describe the rest.

## What was run

Unreal Engine 5.8 and 5.9 only; earlier engines are no longer checked.

| Engine, platform | Version, date | What ran |
|---|---|---|
| 5.9.0 and 5.8.4, Linux (bundled clang) | 0.7.1, 2026-12-29 | `python3 Tools/check_plugin.py --engine <root>` (on 5.9.0 also `--strict`: `BuildPlugin -StrictIncludes`): editor, Development and Shipping builds of a project holding only this plugin, and every `LightCams.` spec: 320 of 320 passed on each engine (one skips itself: no camera on the empty project's pawn). A rendered frame in a host game shows the trauma shake ([proof](docs/proofs/2026-12-29-linux-0.7.1/README.md)) |
| 5.9.0 and 5.8.4, Linux (bundled clang) | 0.7.0, 2026-12-29 | `python3 Tools/check_plugin.py --engine <root>` from this repository: editor, Development and Shipping game builds of a project holding only this plugin, and every `LightCams.` spec: 314 of 314 passed on each engine. On 5.9.0 also the quick start in that project: `lc_make_rig.py` on the sample (4 assets), `lightcams.Adopt` with and without the sample rig in a headless game, and the getting-started C++ compiled ([proof](docs/proofs/2026-12-29-linux-check-plugin/README.md)) |
| 5.8, Win64 (and Android) | 0.2.0 | `BuildPlugin -StrictIncludes`, as the [CHANGELOG](CHANGELOG.md) records; nothing newer is recorded for Win64 |
| Win64 for 0.7.0 and 0.7.1, Mac | | not built |

## Test

Inside a project: build the editor target, then run `Plugins/LightCams/Tools/lc_test.sh` (the specs use the engine's
`CQTest` module, editor targets only). On its own: `python3 Tools/check_plugin.py --engine <engine root>` builds the plugin
in a throwaway project (editor, Development, Shipping) and runs every `LightCams.` spec. Commands and exit codes:
[AGENTS.md](AGENTS.md#build-and-test).

## License

MIT, see [LICENSE](LICENSE). Issues and pull requests: [CONTRIBUTING.md](CONTRIBUTING.md).
