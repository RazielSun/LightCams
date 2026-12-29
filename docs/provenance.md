# Provenance

Every plugin source file has one row. Classes:

- `new` — written from the LightCams specification.
- `clean reimplementation` — rewritten from the documented behavior of the camera LightCams replaced, using [contract.md](contract.md) and tests only.
- `MIT-derived` — derived from an MIT source with its notice retained.
- `idea credited` — an idea credited without code use; the row names the idea and where it comes from.

No file is copied from Lyra, Gameplay Cameras, ModularCameraSystem or GPL ComposableCameraSystem, and no code from
them is transcribed. Lyra's camera (Epic's Lyra Starter Game) was an inspiration for concepts, not code: an actor tag
the camera's collision ignores (`IgnoreCameraCollision`), the front-side `CameraBlockingVolume` rule, and a stack of
camera modes that blend by weight with the modes beneath a full-weight one dropped. LightCams reimplements them from
[contract.md](contract.md) and its tests; the rows below that carry them are `idea credited`.
Reviewed and approved by the author for the public release (2026-12-28); the Lyra credit added for 0.7.1 at the
author's decision (2026-12-29).

| File | Class | Notes |
|---|---|---|
| LightCams.uplugin | new | Plugin descriptor. |
| Source/LightCams/LightCams.Build.cs | new | Runtime module rules. |
| Source/LightCams/Internal/LightCamsLog.h | new | Log category declaration. |
| Source/LightCams/Internal/LightCamsModule.h | new | Module class. |
| Source/LightCams/Private/LightCamsModule.cpp | new | Module entry point, log category, console commands and the `ShowDebug LightCams` HUD lines. |
| Source/LightCamsTests/LightCamsTests.Build.cs | new | Test module rules. |
| Source/LightCamsTests/Private/LightCamsTestsModule.cpp | new | Test module entry point. |
| Source/LightCamsTests/Specs/Module/ModuleSmokeSpec.cpp | new | Module loaded and log category smoke test. |
| Source/LightCams/Internal/LightCamsRuntime.h | new | Runtime value types, reflected configs, raw state ownership and resolver API. |
| Source/LightCams/Private/LightCamsRuntime.cpp | idea credited | Runtime implementation written from contract and tests; idea: a stack of camera modes blending by weight, the modes under a full-weight one dropped (Lyra's camera mode stack, concept only, no code). |
| Source/LightCams/Public/LightCamsComponent.h | new | Camera component and diagnostics snapshot API. |
| Source/LightCams/Private/LightCamsComponent.cpp | new | Component lifecycle and camera-view bridge. |
| Source/LightCamsTests/Specs/Core/CoreSpec.cpp | new | Core pose, blend and bounded-parameter tests. |
| Source/LightCams/Private/LightCamsFallbackStage.h | new | Private reflected built-in fallback stage config. |
| Source/LightCamsTests/Specs/Support/LightCamsTestTypes.h | new | Reflected fake configs, aligned states and component seam for runtime proofs. |
| Source/LightCamsTests/Specs/Support/LightCamsTestHelpers.h | new | Small transient mode, rig and context builders for specs. |
| Source/LightCamsTests/Specs/State/StateSpec.cpp | new | Layout, alignment, mapping, move and balanced-lifecycle proofs. |
| Source/LightCamsTests/Specs/State/StateGCSpec.cpp | new | Forced-GC proof for UObject references held only by raw arena state. |
| Source/LightCamsTests/Specs/Resolver/ResolverSpec.cpp | new | Request replacement, ordering, pruning and fallback proofs. |
| Source/LightCamsTests/Specs/Stack/StackSpec.cpp | new | Stack contribution, cache and delta-time proofs. |
| Source/LightCamsTests/Specs/Component/ComponentSpec.cpp | new | Component lifecycle and fallback-view proofs. |
| Source/LightCamsTests/Specs/Transition/TransitionSpec.cpp | new | Transition precedence and state hand-over proofs. |
| Source/LightCamsTests/Specs/Snapshot/SnapshotSpec.cpp | new | On-demand snapshot content and capacity proofs. |
| Source/LightCams/Private/Stages/LightCamsStagePivot.cpp | new | Eye/socket pivot, linear crouch-height blend and validated FOV, written from the contract. |
| Source/LightCams/Private/Stages/LightCamsStageOrbit.cpp | new | Pitch-curve arm, endpoint-only capsule compensation and shoulder offset. |
| Source/LightCams/Private/Stages/LightCamsStagePivotDamping.cpp | clean reimplementation | Motion-integrated pivot lag derived from the replaced camera's documented behavior and the contract, not copied source. |
| Source/LightCams/Internal/LightCamsWorldSweeper.h | new | Reusable one-query world sweeper contract. |
| Source/LightCams/Private/LightCamsWorldSweeper.cpp | idea credited | Multi-hit filtering, a clean reimplementation from the replaced camera's documented behavior, not copied source; idea: the `IgnoreCameraCollision` actor tag (Lyra's camera, concept only, no code). |
| Source/LightCams/Private/Stages/LightCamsSolverCollision.cpp | idea credited | Safe-point, hard push-in and smoothing behavior, a clean reimplementation from the replaced camera's documented behavior, not copied source; idea: front-side `CameraBlockingVolume` handling (Lyra's camera, concept only, no code). |
| Source/LightCamsTests/Specs/Collision/CollisionSpec.cpp | new | Scripted-sweeper collision state and scheduling proof. |
| Source/LightCamsTests/Specs/World/SweeperSpec.cpp | new | Real transient-world filtering and one-query counter proof. |
| Source/LightCamsTests/Specs/Support/LightCamsStageFixture.h | new | Transient-world character and context for stage specs. |
| Source/LightCamsTests/Specs/Stages/PivotStageSpec.cpp | new | Pivot, CrouchOffset and Lens proofs. |
| Source/LightCamsTests/Specs/Stages/OrbitShoulderStageSpec.cpp | new | OrbitByPitch and Shoulder proofs. |
| Source/LightCamsTests/Specs/Stages/PivotDampingStageSpec.cpp | new | PivotDamping proofs across frame rates, hand-over and reset. |
| Source/LightCams/Private/Stages/LightCamsAdditives.cpp | new | Closed-form critically damped spring, curve-sampled FOV punch and noise trauma shake, written from the contract. |
| Source/LightCams/Public/LightCamsPlayerCameraManager.h | new | Player camera manager and the camera modifier that apply effective pitch limits and recentering to control rotation (the modifier merged in 2026-12-27). |
| Source/LightCams/Private/LightCamsPlayerCameraManager.cpp | new | Default restore, deterministic component selection and once-per-frame limit advance. |
| Source/LightCams/Private/LightCamsRuntimePrivate.h | new | Hand-over identity helper shared by validation and the runtime. |
| Source/LightCams/Private/LightCamsValidation.cpp | new | Runtime-safe validation rules and the editor `IsDataValid` translation. |
| Source/LightCamsTests/Specs/Additives/AdditivesSpec.cpp | new | Kick decay, pending dt-zero, curve punch, base-pose divergence and rig-change proofs. |
| Source/LightCamsTests/Specs/Pitch/PitchLimitSpec.cpp | new | Rate-limited effective pitch limit proofs. |
| Source/LightCamsTests/Specs/Manager/ManagerSpec.cpp | new | Manager clamp, duplicate frame, default restore and component selection proofs. |
| Source/LightCamsTests/Specs/Validation/ValidationSpec.cpp | new | One named row per validation rule plus runtime fallback. |
| Source/LightCams/Private/LightCamsDiagnostics.h | new | Private stats and bounded diagnostic helper declarations. |
| Source/LightCamsTests/Specs/Perf/PerfSpec.cpp | new | Warmed Evaluate, Churn and Fleet structural/performance bench proofs. |
| Source/LightCamsTests/Specs/Console/ConsoleSpec.cpp | new | World-scoped dump/force, clear, ambiguity and destruction diagnostics proof. |
| Tools/lc_test.sh | new | Headless test runner; hands off to a project `Tools/run_tests.sh` when present. |
| Tools/lib/lc_env.sh | MIT-derived | Project and engine resolution, adapted from AdamskAI `Tools/lib/adsk_env.sh` (same author, MIT). |
| Tools/lib/lc_test_report.py | MIT-derived | Automation report verdict, adapted from AdamskAI `Tools/lib/adsk_test_report.py` (same author, MIT). |
| Tools/lc_perf_compare.sh | new | Shell performance comparison wrapper. |
| Tools/lib/lc_perf_compare.py | new | Nested bench-values comparator and exit policy. |
| Source/LightCams/Public/LightCamsAdoption.h | new | Adoption subsystem: puts LightCams on an actor that owns another camera, and takes it off again, without host code. |
| Source/LightCams/Private/LightCamsAdoption.cpp | new | Camera swap, settings copy from the replaced camera, view followers, local-player re-adoption. |
| Source/LightCamsTests/Specs/Adoption/AdoptionSpec.cpp | new | Adopt and release swap, follower restore and authored-component reuse proofs. |
| Source/LightCamsTests/Specs/Host/HostAdoptionSpec.cpp | new | Opt-in PIE drop-in smoke on the host's own map (`LightCamsHost.*`). |
| Config/FilterPlugin.ini | new | Files BuildPlugin packages besides the sources. |
| Tools/lib/lc_env_win64.ps1 | MIT-derived | Win64 project and engine resolution, adapted from AdamskAI `Tools/lib/adsk_env_win64.ps1` (same author, MIT). |
| Tools/lc_test_win64.ps1 | MIT-derived | Win64 twin of `lc_test.sh`, adapted from AdamskAI `Tools/adsk_test_win64.ps1` (same author, MIT). |
| Tools/lc_perf_compare_win64.ps1 | MIT-derived | Win64 twin of `lc_perf_compare.sh`, adapted from AdamskAI `Tools/adsk_perf_compare_win64.ps1` (same author, MIT). |
| Tools/lc_build_win64.ps1 | MIT-derived | Host editor or game build on Win64, adapted from AdamskAI `Tools/adsk_build_win64.ps1` (same author, MIT). |
| Tools/lc_buildplugin_win64.ps1 | MIT-derived | `RunUAT BuildPlugin -StrictIncludes`, adapted from AdamskAI `Tools/adsk_buildplugin_win64.ps1` (same author, MIT). |
| Tools/lib/lc_make_variants.py | new | Editor Python: `*_LC` Blueprint variants of a host's pawn, controller and game mode. |
| Config/Tags/LightCams.ini | new | Generic `LightCams.Mode.*` gameplay tags. |
| Source/LightCams/Private/LightCamsPitchModifier.cpp | new | Limit apply and restore, written from the engine's documented modifier order. |
| Source/LightCams/Private/LightCamsPresets.cpp | new | Preset stage lists in shipped order and the mimic rig. |
| Source/LightCams/Private/LightCamsScriptLibrary.cpp | new | Stage add/edit by type, ExportText and ImportText; preset wrappers. |
| Source/LightCamsTests/Specs/Stages/RotationLensStageSpec.cpp | new | Pivot rotation sources, lens zoom and ortho blend proofs. |
| Source/LightCamsTests/Specs/Validation/ValidationCacheSpec.cpp | new | Validation generation cache and optional mode tag proofs. |
| Source/LightCamsTests/Specs/Presets/PresetsSpec.cpp | new | Preset validity and camera mimic proofs. |
| Source/LightCamsTests/Specs/Scripting/ScriptLibrarySpec.cpp | new | Scripting library authoring proofs. |
| Source/LightCamsTests/Specs/Manager/PitchModifierSpec.cpp | new | Pitch limits through a plain engine camera manager and restore proofs. |
| Tools/lib/lc_make_rig.py | new | Editor Python: modes and rigs from a JSON spec through the scripting library. |
| CHANGELOG.md | new | Version history. |
| Source/LightCams/Public/LightCamsHint.h | new | Level-placed box hint and the subsystem that applies hints to players' cameras. |
| Source/LightCams/Private/LightCamsHint.cpp | new | Box depth, enter and exit delays, depth-blended parameters, local-player camera discovery. |
| Source/LightCamsTests/Specs/Hold/ModeHoldSpec.cpp | new | Mode MinActiveTime hold and live mode weight proofs. |
| Source/LightCamsTests/Specs/Hint/HintSpec.cpp | new | Hint request, delays, parameter blend, unregister and local-player tick proofs. |
| Source/LightCams/Private/LightCamsTarget.cpp | new | Default description of characters, pawns and actors; provider lookup. |
| Source/LightCams/Private/Stages/LightCamsStageDrive.cpp | new | Drive sampling, outputs and exponential easing; velocity lead. |
| Source/LightCamsTests/Specs/Target/TargetSpec.cpp | new | Default description, actor and component providers, crouch through a provider. |
| Source/LightCamsTests/Specs/Drive/DriveSpec.cpp | new | Drive inputs, outputs, easing and validation; LookAhead lead and singleton. |
| Source/LightCams/Private/Stages/LightCamsStageLookAt.cpp | new | Anchor placement and follow-weight slerp. |
| Source/LightCamsTests/Specs/Collision/CollisionFeelSpec.cpp | new | Collision steering, spring, stiffness parameter and combat block proofs. |
| Source/LightCamsTests/Specs/Blend/AimBlendLookAtSpec.cpp | new | Aim-point blend path, transition blend space, LookAt anchor and solver-weight proofs. |
| Source/LightCamsTests/Specs/Recenter/RecenterSpec.cpp | new | Recenter delay, speed, input reset, block and engine-manager proofs; world trauma falloff. |
| Source/LightCamsTests/Specs/Robustness/RobustnessSpec.cpp | new | Rotation source without a controller, non-finite poses, kicks at the pole, game pitch limits, one recenter per frame, aim view point, resets and lag bounds. |
| Source/LightCamsTests/Specs/Net/NetSpec.cpp | new | Listen and dedicated server, split screen and lifecycle probes on the host game mode through CQTest's PIE network component. |
| Fixtures/perf/ceilings.json | new | Absolute bench ceilings `lc_perf_compare` enforces on every machine. |
| Fixtures/perf/reference-linux.json | new | Reference bench numbers of one Linux Development build, for `--baseline`. |
| Source/LightCams/Private/LightCamsConsole.cpp | new | The `lightcams.*` console commands (non-Shipping). |
| Source/LightCams/Private/LightCamsDiagnostics.cpp | new | Dump and `ShowDebug` text of a component, its rig, modes and parameters. |
| Source/LightCams/Private/LightCamsParams.cpp | new | Parameter table: base values and weighted overrides by source. |
| Source/LightCams/Private/LightCamsPlayers.h | new | Which controllers are local players on this machine. |
| Source/LightCams/Private/LightCamsViewControl.cpp | new | Look input, recentering, attention and the look block a camera manager applies. |
| Source/LightCams/Private/LightCamsWorldSubsystem.cpp | new | Per-world registry of components. |
| Source/LightCams/Public/LightCamsAssets.h | new | Mode and rig data assets: stage chains, blends, pitch, transitions. |
| Source/LightCams/Public/LightCamsNodes.h | new | Base types for project stages, solvers and additives. |
| Source/LightCams/Internal/LightCamsParams.h | new | Parameter override and table API. |
| Source/LightCams/Public/LightCamsTypes.h | new | Pose, parameters, sweeps, look input, step context, validation results, diagnostics, the target description and the target provider interface (LightCamsTarget.h merged in 2026-12-27). |
| Source/LightCams/Internal/LightCamsViewControl.h | new | View-control API a camera manager calls while it processes view rotation. |
| Source/LightCams/Internal/LightCamsWorldSubsystem.h | new | Registry of the components in one world. |
| Source/LightCamsTests/Specs/Adoption/AdoptionLifecycleSpec.cpp | new | Adoption of a local pawn with its own camera, and release. |
| Source/LightCamsTests/Specs/Collision/CollisionGoldenSpec.cpp | new | Pinned solver pass through a scripted wall and pillar course. |
| Source/LightCamsTests/Specs/Collision/CollisionJitterSpec.cpp | new | Exact sphere sweeps against boxes; jitter bounds at edges. |
| Source/LightCamsTests/Specs/Collision/CollisionShareSpec.cpp | new | Solver share while blending between a level camera and an orbit. |
| Source/LightCamsTests/Specs/Component/EditorWorldSpec.cpp | new | Editor camera preview leaves the placed component unchanged. |
| Source/LightCamsTests/Specs/Events/EventSpec.cpp | new | Event routing to additives. |
| Source/LightCamsTests/Specs/Params/ParamsSpec.cpp | new | Parameter override order and mixing. |
| Source/LightCamsTests/Specs/Runtime/LayoutEditsSpec.cpp | new | State layout rebuilt after an asset edit. |
| Source/LightCamsTests/Specs/State/NodeResetSpec.cpp | new | Node state reset on a cut, teleport or push; typed state access. |
| Source/LightCamsTests/Specs/Support/LightCamsAllocCounter.h | new | Counts the heap allocations of the creating thread. |
| Source/LightCamsTests/Specs/Support/LightCamsHostMode.h | new | Which animation the host specs run on. |
| Source/LightCamsTests/Specs/Validation/PhaseSpec.cpp | new | Stage phase order validation. |
| Source/LightCamsTests/Specs/ViewControl/ViewControlSpec.cpp | new | Steering solver against look input, recentering and attention. |
| Source/LightCamsTests/Specs/World/RegistrySpec.cpp | new | Per-world component registry. |
| Tools/lc_provenance_check.sh | new | Fails on a tracked file without a row here, a duplicate or a stale row. |
| Tools/check_plugin.py | new | Builds the plugin alone in a throwaway project (editor, Development, Shipping) and runs its specs; the same file as in the author's other plugins. |
| .github/workflows/checks.yml | new | CI for the checks that need no engine: provenance rows and the public-header rule. |
| Source/LightCams/Internal/LightCamsComponentCore.h | new | What a component runs on (runtime, parameters, sweeper, view control), behind its one pointer. |
| Tools/lc_header_check.sh | new | Fails when a public header includes an internal one. |
| Source/LightCams/Public/LightCamsStages.h | new | Shipped stage, solver and additive configs and states (Pivot, CrouchOffset, Lens, PivotDamping, OrbitByPitch, Shoulder, LookAt, Drive, LookAhead, Collision, ViewKick, FovPunch, Trauma); merged 2026-12-27 from the seven Stages/ headers, all 'new'. |
| Source/LightCams/Public/LightCamsBuild.h | new | Orbit, head and overhead presets, camera mimicry, and the scripting library for stage and rig authoring; merged 2026-12-27 from LightCamsPresets.h and LightCamsScriptLibrary.h. |
| Source/LightCamsTests/Specs/Stages/PivotFeetStageSpec.cpp | new | Feet-anchored pivot: resize at scale 1 and 1.5, custom up, fresh state, crouch spring at 30/60/120 Hz, interruption, validation. |
| Source/LightCamsTests/Specs/Blend/OffsetDecaySpec.cpp | new | Offset-decay blend: start from the shown pose, 10 000 random switches without a pop, tap return, aim-point path, cut. |
| Source/LightCams/Private/LightCamsOffsetDecay.cpp | idea credited | Offset-decay mode blend; idea: inertialization in animation (D. Bollo, GDC 2018), written from behaviour. |
| Source/LightCams/Private/Stages/LightCamsSolverArm.cpp | idea credited | Collision arm model; idea: separate damping in and out after an obstruction (Cinemachine Deoccluder smoothing time, public docs), written from behaviour. |
| Source/LightCams/Private/Stages/LightCamsCollisionShared.h | new | What the two collision models share: steering, warnings, one frame's cast results. |
| Source/LightCams/Internal/LightCamsSpring.h | new | The one exact critically damped spring step (textbook closed form). |
| Source/LightCamsTests/Specs/Collision/ArmCollisionSpec.cpp | new | Arm model invariants on scripted box scenes. |
| Source/LightCamsTests/Specs/Support/LightCamsBoxSweeper.h | new | Exact sphere sweeps against plan boxes, for collision specs. |
| Resources/Icon128.png | new | Plugin browser icon, drawn for LightCams (an arm arc, a camera, a pivot). |
| docs/images/pipeline.svg | new | Diagram of one camera frame, drawn from contract.md; the source of pipeline.png. |
| docs/images/pipeline.png | new | pipeline.svg rendered by a headless browser, for the README. |
| Examples/third_person.json | new | Sample rig spec for `lc_make_rig.py`: explore, aim and level-camera modes, collision, additives, transitions. |
| .github/ISSUE_TEMPLATE/bug.yml | new | Bug report form. |
| .github/ISSUE_TEMPLATE/feature.yml | new | Feature request form. |
| .github/ISSUE_TEMPLATE/config.yml | new | Issue chooser link to the getting-started guide. |
| .github/pull_request_template.md | new | Pull request checklist. |
| docs/getting-started.md | new | Setups for common cameras. |
