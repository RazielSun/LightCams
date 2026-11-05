# Provenance

Every plugin source file has one row. Classes:

- `new` — written from the LightCams specification.
- `clean reimplementation` — rewritten from the documented behavior of the camera LightCams replaced, using [contract.md](contract.md) and tests only.
- `MIT-derived` — derived from an MIT source with its notice retained.
- `idea credited` — an idea credited without code use.

No file is copied from Lyra, Gameplay Cameras, ModularCameraSystem or GPL ComposableCameraSystem.
Public release is blocked until the owner approves this table.

| File | Class | Notes |
|---|---|---|
| LightCams.uplugin | new | Plugin descriptor. |
| Source/LightCams/LightCams.Build.cs | new | Runtime module rules. |
| Source/LightCams/Public/LightCamsLog.h | new | Log category declaration. |
| Source/LightCams/Public/LightCamsModule.h | new | Module class. |
| Source/LightCams/Private/LightCamsModule.cpp | new | Module entry point and log category; registers the `ShowDebug LightCams` hook. |
| Source/LightCamsTests/LightCamsTests.Build.cs | new | Test module rules. |
| Source/LightCamsTests/Private/LightCamsTestsModule.cpp | new | Test module entry point. |
| Source/LightCamsTests/Specs/Module/ModuleSmokeSpec.cpp | new | Module loaded and log category smoke test. |
| Source/LightCams/Public/LightCamsRuntime.h | new | Runtime value types, reflected configs, raw state ownership and resolver API. |
| Source/LightCams/Private/LightCamsRuntime.cpp | new | Runtime implementation written from contract and tests. |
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
| Source/LightCams/Public/Stages/LightCamsStagePivot.h | new | Pivot, CrouchOffset and Lens stage configs and states. |
| Source/LightCams/Private/Stages/LightCamsStagePivot.cpp | new | Eye/socket pivot, linear crouch-height blend and validated FOV, written from the contract. |
| Source/LightCams/Public/Stages/LightCamsStageOrbit.h | new | OrbitByPitch and Shoulder stage configs. |
| Source/LightCams/Private/Stages/LightCamsStageOrbit.cpp | new | Pitch-curve arm, endpoint-only capsule compensation and shoulder offset. |
| Source/LightCams/Public/Stages/LightCamsStagePivotDamping.h | new | PivotDamping stage config and lag history. |
| Source/LightCams/Private/Stages/LightCamsStagePivotDamping.cpp | clean reimplementation | Motion-integrated pivot lag derived from the replaced camera's documented behavior and the contract, not copied source. |
| Source/LightCams/Public/LightCamsWorldSweeper.h | new | Reusable one-query world sweeper contract. |
| Source/LightCams/Private/LightCamsWorldSweeper.cpp | clean reimplementation | Multi-hit filtering behavior from the replaced camera's documented behavior, not copied source. |
| Source/LightCams/Public/Stages/LightCamsSolverCollision.h | new | Reflected post-blend collision config and rig state. |
| Source/LightCams/Private/Stages/LightCamsSolverCollision.cpp | clean reimplementation | Safe-point, hard push-in and smoothing behavior from the replaced camera's documented behavior, not copied source. |
| Source/LightCamsTests/Specs/Collision/CollisionSpec.cpp | new | Scripted-sweeper collision state and scheduling proof. |
| Source/LightCamsTests/Specs/World/SweeperSpec.cpp | new | Real transient-world filtering and one-query counter proof. |
| Source/LightCamsTests/Specs/Support/LightCamsStageFixture.h | new | Transient-world character and context for stage specs. |
| Source/LightCamsTests/Specs/Stages/PivotStageSpec.cpp | new | Pivot, CrouchOffset and Lens proofs. |
| Source/LightCamsTests/Specs/Stages/OrbitShoulderStageSpec.cpp | new | OrbitByPitch and Shoulder proofs. |
| Source/LightCamsTests/Specs/Stages/PivotDampingStageSpec.cpp | new | PivotDamping proofs across frame rates, hand-over and reset. |
| Source/LightCams/Public/Stages/LightCamsAdditives.h | new | ViewKick, FovPunch and Trauma additive configs and their pending-impulse states. Trauma: idea credited to the trauma-squared shake in Squirrel Eiserloh, "Math for Game Programmers: Juicing Your Cameras With Math" (GDC 2016); written from the contract. |
| Source/LightCams/Private/Stages/LightCamsAdditives.cpp | new | Closed-form critically damped spring, curve-sampled FOV punch and noise trauma shake, written from the contract. |
| Source/LightCams/Public/LightCamsPlayerCameraManager.h | new | Player camera manager that applies effective pitch limits through the shared view control. |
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
| Source/LightCams/Public/LightCamsPitchModifier.h | new | Camera modifier that brings mode pitch limits into any player camera manager. |
| Source/LightCams/Private/LightCamsPitchModifier.cpp | new | Limit apply and restore, written from the engine's documented modifier order. |
| Source/LightCams/Public/LightCamsPresets.h | new | Orbit, head and overhead preset structs and builders, camera mimic. |
| Source/LightCams/Private/LightCamsPresets.cpp | new | Preset stage lists in shipped order and the mimic rig. |
| Source/LightCams/Public/LightCamsScriptLibrary.h | new | Scripting library for stage and rig authoring and validation. |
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
| Source/LightCams/Public/LightCamsTarget.h | new | Target description and the target provider interface. |
| Source/LightCams/Private/LightCamsTarget.cpp | new | Default description of characters, pawns and actors; provider lookup. |
| Source/LightCams/Public/Stages/LightCamsStageDrive.h | new | Drive (input curve to pose output) and LookAhead stages. Idea credited: input-driven camera parameters (Cinemachine FreeLook Modifier), look-ahead (Cinemachine Position Composer); written from the contract. |
| Source/LightCams/Private/Stages/LightCamsStageDrive.cpp | new | Drive sampling, outputs and exponential easing; velocity lead. |
| Source/LightCamsTests/Specs/Target/TargetSpec.cpp | new | Default description, actor and component providers, crouch through a provider. |
| Source/LightCamsTests/Specs/Drive/DriveSpec.cpp | new | Drive inputs, outputs, easing and validation; LookAhead lead and singleton. |
| Source/LightCams/Public/Stages/LightCamsStageLookAt.h | new | Level-placed camera stage at the component anchor. Idea credited: the pivot camera of J. Gregory, T. McIntosh, "The Cameras of Uncharted 3" (2011); written from the contract. |
| Source/LightCams/Private/Stages/LightCamsStageLookAt.cpp | new | Anchor placement and follow-weight slerp. |
| Source/LightCamsTests/Specs/Collision/CollisionFeelSpec.cpp | new | Collision steering, spring, stiffness parameter and combat block proofs. |
| Source/LightCamsTests/Specs/Blend/AimBlendLookAtSpec.cpp | new | Aim-point blend path, transition blend space, LookAt anchor and solver-weight proofs. |
| Source/LightCamsTests/Specs/Recenter/RecenterSpec.cpp | new | Recenter delay, speed, input reset, block and engine-manager proofs; world trauma falloff. |
| Source/LightCams/Public/LightCamsParams.h | new | Camera parameters with owners: gameplay's base value per tag and weighted, prioritised overrides by source. |
| Source/LightCams/Private/LightCamsParams.cpp | new | Base, override and forced-value resolution, written from the contract. |
| Source/LightCams/Public/LightCamsViewControl.h | new | Control-rotation layer behind the one call camera managers make: look input, attention, recentering. |
| Source/LightCams/Private/LightCamsViewControl.cpp | new | Raw look input recorded before attention and recentering add to the delta; any input cancels attention. |
| Source/LightCams/Public/LightCamsWorldSubsystem.h | new | Registry of the LightCams components of one world. |
| Source/LightCams/Private/LightCamsWorldSubsystem.cpp | new | Register and unregister from the component lifecycle. |
| Source/LightCams/Private/LightCamsConsole.cpp | new | The `lightcams.*` console commands, non-Shipping only; split out of the module source. |
| Source/LightCams/Private/LightCamsDiagnostics.cpp | new | Stats, cvars, `ShowDebug LightCams` lines and `lightcams.Dump`; split out of the module source. |
| Source/LightCamsTests/Specs/Collision/CollisionGoldenSpec.cpp | new | Scripted solver pass pinned to a checksum recorded before the solver was split into blocks. |
| Source/LightCamsTests/Specs/Collision/CollisionJitterSpec.cpp | new | Steering at edges and curved walls with an analytic box sweeper: no flip-flop, return delay, input cooldown. |
| Source/LightCamsTests/Specs/Events/EventSpec.cpp | new | Camera events reach solvers and additives; `FindForPlayer`; both managers share one view control. |
| Source/LightCamsTests/Specs/Params/ParamsSpec.cpp | new | Parameter base, overrides by weight and priority, release by source and console force. |
| Source/LightCamsTests/Specs/Runtime/LayoutEditsSpec.cpp | new | Layout rebuilt after stage, solver and additive edits during play; one view step per engine frame. |
| Source/LightCamsTests/Specs/Validation/PhaseSpec.cpp | new | Stage phase-order authoring warnings. |
| Source/LightCamsTests/Specs/ViewControl/ViewControlSpec.cpp | new | Recorded look input, and steering that ignores recentering and attention turns. |
| Source/LightCamsTests/Specs/World/RegistrySpec.cpp | new | World registry membership across register, unregister and worlds. |
| Fixtures/perf/ceilings.json | new | Bench ceilings for `lc_perf_compare`. |
| Fixtures/perf/baseline-rzsmf-mini-ubnt.json | new | Linux bench baseline of the author's machine. |
