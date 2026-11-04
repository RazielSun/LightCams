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
| Source/LightCams/Private/LightCamsModule.cpp | new | Module entry point and log category definition. |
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
| Source/LightCams/Public/Stages/LightCamsAdditives.h | new | ViewKick and FovPunch additive configs and their pending-impulse states. |
| Source/LightCams/Private/Stages/LightCamsAdditives.cpp | new | Closed-form critically damped spring and curve-sampled FOV punch, written from the contract. |
| Source/LightCams/Public/LightCamsPlayerCameraManager.h | new | Player camera manager that applies effective pitch limits and shows `showdebug lightcams`. |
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
