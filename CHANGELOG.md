# Changelog

## 0.7.1 — 2026-12-29

Fixes; no API removed. Unreal Engine 5.8 and 5.9.

- Under `ALightCamsPlayerCameraManager` view kicks and trauma shakes now reach the rendered picture. The engine renders
  the location and rotation of `GetPlayerViewPoint`, which is the manager's `GetCameraViewPoint`, and that leaves the
  additives out for aim: the picture had lost them. A scene view extension the plugin registers puts the manager's new
  virtual `GetPresentationOffset` back in `SetupViewPoint`; aim (`GetPlayerViewPoint`, `GetAimViewPoint`) still leaves
  it out. A subclass adds its own picture-only offsets there instead of a view extension of its own. FOV punches
  always showed. Spec `LightCams.Robustness...ThePictureUnderTheManagerCarriesTheKicksItsAimLeavesOut`.
- Collision runs when the target's root has its collision off (a dead or ragdolled character): the root still places
  the safe point (by its bounds when it has no shape to query) and the world is swept with the target ignored; the
  camera no longer goes through walls. Both models. Only a target without a root primitive skips the solve. Specs
  `LightCams.Collision...ARootWithItsCollisionOffStillStopsTheCamera`, `...TheArmModelAlsoCastsPastARootWithItsCollisionOff`.
- A frame that cannot solve (no root, a degenerate ray) returns the pose it was given, not that pose turned by the held
  steering; both models, zero-time reads too. Spec `LightCams.Collision...AFrameThatCannotSolveReturnsThePoseUnsteered`.
- A hint that applies while the camera's rig has no mode of its tag (a pawn spawned inside it, a rig still loading)
  asks again every frame while the target is inside, instead of never. Spec
  `LightCams.Hint...AHintAppliedBeforeTheRigHasItsModeRequestsItOnceTheRigDoes`.
- A warmed rig naming more than 16 modes no longer allocates every frame: the rig's validity key and `FindMode` read its
  arrays instead of a copy. Spec `LightCams.Perf.WarmAllocationsWithManyModes`.
- The descriptor no longer enables the engine plugin `CQTest` (it holds only Epic's own CQTest specs, which it loaded
  into every editor); the specs use the engine's `CQTest` module, which needs no plugin.
- The package carries `CONTRIBUTING.md` (the README links it).
- The collision solver's two warnings read "LightCams collision not solved: ..." (was "skipped"; the rest of the text is
  unchanged), so `check_plugin.py` no longer counts the specs that log them as having skipped themselves.
- Contract text matched to the code: the fallback's pivot and orbit, asset edits move revisions (not the generation),
  mode tags are unique across all of a rig's modes in authoring validation only, the collision blend times are rates.
  README: Limitations name world Z and unscaled heights (custom gravity, scaled characters).
- Provenance: Lyra's camera is credited as an inspiration for three concepts (the `IgnoreCameraCollision` tag, the
  front-side `CameraBlockingVolume` rule, a mode stack blending by weight); no code from it is in LightCams. The
  rows of `LightCamsRuntime.cpp`, `LightCamsWorldSweeper.cpp` and `LightCamsSolverCollision.cpp` are `idea credited`.

## 0.7.0 — 2026-12-28

Unreal Engine 5.8 and 5.9 (earlier versions are no longer checked). The first release in its public repository with
a README for users, a standalone check (`Tools/check_plugin.py`) and CI.

- Documentation: `docs/getting-started.md` (five setups), a sample rig spec `Examples/third_person.json` for
  `lc_make_rig.py`, a pipeline diagram and an install section in the README, issue forms and a pull-request template,
  `Resources/Icon128.png`. `docs/integration.md` and `docs/contract.md` describe hints by `ModeTag` and the rule that a
  camera runs only its rig's modes; internal review ids left the comments. Earlier versions are dated from this
  repository's history.

- A zero-time read (paused, or a host asking twice) keeps the collision steering and the trauma shake of the last
  frame instead of dropping them for that view.
- `FLightCamsSolver_Collision::Model = Arm` (clean-room; idea credited: separate damping in and out after
  an obstruction, Cinemachine's Deoccluder smoothing time): the state is the arm's pull-in in centimetres. A hard cast
  from the pivot (after a first leg from inside the body when the pivot pokes out) clamps the arm on the same frame and
  restarts `ReleaseHold`; a generated fan (`FanAngle`, `FanCount`, one feeler a frame) pulls the arm in early by how soon
  it sweeps onto what a feeler found (`FeelerHorizon`); a spring moves it in and out (`HalfLifeIn`, `HalfLifeOut`).
  `CastRadius` zero takes the near plane's half diagonal. Steering works on both models. `Share` (default) is
  unchanged. One critically damped spring step (`Internal/LightCamsSpring.h`) now serves the pivot, the view kick and
  both collision models. Spec `LightCams.Collision.Arm`; `LightCams.Collision.Jitter` runs on both models.
- `ULightCamsRigAsset::BlendModel = OffsetDecay` (clean-room; idea credited: inertialization in
  animation, D. Bollo, GDC 2018): only the top mode runs; a switch keeps the gap from the shown picture (location in the
  new pose's frame, quaternion rotation, FOV, ortho width; the aim point for `AimPoint`) and eases it out with the
  entry's curve over its time, a returning mode over `(1 - share)` of it, at least a quarter. The switch frame runs the
  outgoing mode once more so a moving picture does not stand still. `Stack` (default) is unchanged; weights and the
  solver share still come from the stack. Spec `LightCams.Blend.OffsetDecay`.
- Pivot `Anchor = Feet` (clean-room): `PivotHeight` above the body's feet times its scale, lowered by
  `CrouchDrop` times the stance through a critically damped spring (`CrouchSettleTime`, 95 % of a change). A capsule
  resize leaves the feet in place, so the pivot does not hop. `FLightCamsTargetInfo` gains `Up`, `Feet`, `Scale` and
  `Stance` (from the character's standing and crouched half heights). `Eyes` (default) is unchanged. Spec
  `LightCams.Stages.PivotFeet`.
- Breaking: nine public headers. `LightCamsStages.h` holds every shipped stage, solver and additive (was the seven
  `Stages/*.h`); `LightCamsBuild.h` holds presets and the script library (was `LightCamsPresets.h`,
  `LightCamsScriptLibrary.h`); `LightCamsPlayerCameraManager.h` holds the pitch modifier too; `LightCamsTypes.h` holds
  the target description and provider interface (was `LightCamsTarget.h`). Class and struct names are unchanged.
- Breaking: a camera runs only its rig's modes (`ULightCamsRigAsset::HasMode`: default, `Modes`, transition modes).
  `RequestMode` with another mode clears the requester's request and warns once; the resolver skips such rows after a
  `SetRig`. So the per-camera mode state is bounded by the rig: the cache eviction and its growth warning are gone
  (`FModeState`, kept until `SetRig`). Listed modes are checked at authoring, not at runtime, so a mode mid-edit only
  sits out. Spec `LightCams.Stack.StateIsBoundedByTheRigsModesAndAForeignModeIsNotRun`.
- The runtime internals left `Public/`: `LightCamsRuntime.h`, `LightCamsParams.h`, `LightCamsViewControl.h`,
  `LightCamsWorldSweeper.h`, `LightCamsWorldSubsystem.h`, `LightCamsLog.h` and `LightCamsModule.h` are in
  `Source/LightCams/Internal/`, which only this plugin's modules see. The component holds them behind one pointer
  (`FLightCamsComponentCore`). `FLightCamsPitchLimits`, `FLightCamsMemoryProbe` and `FLightCamsRuntimeCounters` moved
  to `LightCamsTypes.h`. Stage headers and `LightCamsPresets.h` no longer include the runtime. Breaking for hosts that
  included the moved headers: include `LightCamsAssets.h` or `LightCamsComponent.h`. `Tools/lc_header_check.sh` keeps
  public headers off internal ones.
- Breaking: `ALightCamsHint::Mode` is gone; a hint names `ModeTag` and requests the camera rig's mode of that tag
  (`RequestModeByTag`), so a rig without it gets no request. Spec `LightCams.Hint.AHintWhoseTagTheRigLacksRequestsNothing`.
- Strict-include fixes found by `BuildPlugin -StrictIncludes` on 5.6 and 5.8: `LightCamsRuntime.cpp` includes
  `GameFramework/Actor.h`, `AdoptionLifecycleSpec.cpp` includes `Engine/Level.h`.
- The rig owns its modes: `ULightCamsRigAsset::Modes` (each tagged), `FindMode(Tag)` over the default, listed and
  transition modes, and `ULightCamsComponent::RequestModeByTag`, which clears the requester's request when the rig has
  no such mode. A listed mode without a tag fails runtime validation; two modes with one tag fail authoring validation.
  Spec `LightCams.Component.RequestModeByTagPicksTheRigsModeAndAnUnknownTagClearsTheRequest`.
- `LightCamsTests` is an `Editor` module and `CQTest` is enabled for editor targets only: a Development game no longer
  compiles the specs or loads `CQTest`.
- `Tools/lc_provenance_check.sh`: every tracked source, tool, fixture and config file has one row in
  `docs/provenance.md`.
- The committed perf baseline is `Fixtures/perf/reference-linux.json` (pass it with `--baseline`).
- Collision: the main ray's safe point stays inside the capsule by the ray's radius and push-out. A view line through
  the capsule near its side took the safe point there, and with the character against a wall (hugging cover) the
  sphere started inside the wall and the camera collapsed onto the character for a frame. Spec
  `LightCams.Collision.ASafePointNearTheCapsuleSideStillStartsTheRayInsideIt`.
- `ULightCamsModeAsset::bBlockLook`: while the mode is on top the camera manager records the player's look delta and
  drops it, so a level camera's "forward" does not turn unseen; a mode above it (aiming) gets look back. Spec
  `LightCams.ViewControl.ABlockingTopModeRecordsTheLookButDropsItAndTheModeAboveGetsItBack`.
- `ALightCamsHint::BlockParam`: a camera parameter above 0.5 holds the hint off (counts as outside). Spec
  `LightCams.Hint.ABlockParamHoldsTheHintOffAndLetsAnAppliedOneGo`.

## 0.6.0 — 2026-11-18

- Test paths match their folders again (as they were before the 0.6.0 import):
  `LightCams.Blend.AimBlend`, `.Blend.LookAt`, `.Collision.Feel`, `.Collision.Jitter`, `.Events.FindForPlayer`,
  `.Events.SameViewControl`, `.Manager.PitchModifier`, `.Recenter.Impulse`, `.Runtime.OneViewPerFrame`,
  `.Validation.Cache`.

Fixes from a code review of 2026-11-18.

Behaviour
- The anchor belongs to the request: `RequestMode(Requester, Mode, Priority, Anchor)`; the live entry keeps it
  while its mode blends out or `MinActiveTime` holds it, so leaving a hint no longer drops a Fixed camera into the
  character's head, and overlapping hints keep their own camera points. Hints pass their `CameraPoint` that way (a hint
  without a mode still lends it with `SetAnchor`). LookAt holds the last place of an anchor destroyed while its mode is
  live. `GetAnchor` returns what the top mode reads.
- Every runtime entry that touches node state checks the layouts first (`EnsureLayoutsCurrent`): `SendEvent`,
  `AddViewKick`, `AddFovPunch`, `AddTrauma` as well as `Evaluate`. The check compares each config's type and state
  type (a retype without `MarkModified` is caught too), and a node whose config does not match its slot is skipped.
- `ULightCamsPitchModifier` restores the game's limits once, on the transition away from LightCams, and then
  leaves them to the game (a vehicle's own limits work and bound the mode when LightCams is back).
- `GetCameraView` outside a game world (editor camera preview, thumbnails) returns the authored view and changes
  nothing on the placed component.
- Solver share: solvers get `FLightCamsContext::SolverWeight`; the collision solver mixes its steering and
  soft distance by it and applies the hard main ray of the mixed pose whole (`AppliesSolverWeight`), so a blend with a
  level camera never enters a wall. At a zero share nothing is swept and the solver state restarts when a mode with
  solvers comes back.
- The world sweeper remembers pass-through pawns for a second (one query per frame behind a vehicle), and when
  its retries run out with a blocker still in the way the ray counts as blocked there, not free. Collision
  `bPawnsBlock` lets pawn bodies (vehicles, ragdolls) stop the camera.
- Per-asset revisions: `MarkModified`, editor edits, presets and loads move only the edited asset's revision; a
  rig follows the revisions of the modes it names; a runtime rechecks only when its rig or a cached mode changed (or the
  global `LightCamsInvalidateValidation`). `FLightCamsRuntimeCounters::LayoutRefreshes`.
- The teleport check allows the target's own velocity over the step (times 1.5): a fast vehicle through a
  hitch is no longer taken for a teleport.
- `AdoptPlayers` is the game instance's (`ULightCamsAdoptionTravel`): the next world after a map change adopts
  its players again; an adopted actor carried by seamless travel keeps its adoption in the next world.
- `ULightCamsAdoptionSubsystem::Suspend/Resume(Actor, By)`: a sequence that shows the pawn's own camera gets it
  back for its length; a cut to a sequence camera needs nothing (pinned by specs, also in PIE).
- 5.6: adoption, hints and seen views count only controllers with a `ULocalPlayer` as local players (5.6 calls every
  standalone controller local; `OnlyALocalPlayersPawnIsAdoptedAndPossessionMovesIt` failed in a 5.6 First Person template project).

Performance
- No allocation in the collision `Solve` (an `FString` per frame); `LightCams.Perf.WarmAllocations` counts every
  heap allocation of a warmed shipped rig: 4000 in 2000 evaluations before, 0 after.
- A target's provider and mesh are looked up once (`FLightCamsTargetLookup`), not on every description; a second
  `GetCameraView` in a frame no longer copies whole views (post-process settings) and the component no longer turns
  toward control rotation before the pose places it.

Structure
- `FLightCamsNode::Reset` restores the state type's defaults by default (a new stateful node needs no Reset);
  `GetState<T>` checks the type. Trivial Reset overrides removed.
- `LightCamsRuntime.h` split into `LightCamsTypes.h`, `LightCamsNodes.h`, `LightCamsAssets.h` and the runtime
  (it still includes them all); `Evaluate` in steps (`PrepareStep`, `SelectTop`, `BlendModes`, `Solve`, `Present`);
  `ApplyRecenter` and the component's `AdvancePitchLimits` are protected (only `ProcessViewRotation` steps them).
- Adoption is an explicit state machine (`ELightCamsAdoptionState`: Waiting, Adopted, Suspended) with the undo record
  (`FLightCamsAdoptionRow::FApplied`) instead of six flags.
- `docs/integration.md`: aim through `GetAimViewPoint`, cutscenes, level cameras, travel, VR status.
- Host specs pin AniMantis off (`LightCamsHostMode.h`, `-LightCamsHostAniMantis` for the other mode).

## 0.5.0 — 2026-11-05

Toward the follow camera described in J. Gregory, T. McIntosh, "The Cameras of Uncharted 3" (2011).

Robustness round (2026-11-17)
- Rotation source: without a controller the stages read the pawn's replicated aim (`GetBaseAimRotation`), not the
  camera's last output, which carried kicks and shakes into the next frame (a simulated proxy's view drifted to the
  pole). `SetControlRotation`/`ClearControlRotation` give a rig without a pawn (camera actor, cutscene or staging
  camera) its rotation; otherwise such a rig holds the rotation of its first view.
- Adoption only for local players: a pawn is adopted while a local player controls it (in single player also
  before its first possession), remembered and adopted on possession otherwise, given back when a remote player or an
  AI takes it over; nothing on a dedicated server (`Adopt` returns null). `IsWaiting`. Host pawns that kept the
  component `Adopt` returned now look it up when they use it.
- The adopted actor's cameras are watched; one the game turns on (`SetActive`) is switched off again and
  follows the view (a mimic copies it), `Release` turns on the one the game chose last. A replaced camera's spring arm
  stops ticking while adopted.
- `ResetCamera()`; automatic restart on a rising camera cut (`SetGameCameraCutThisFrame`), after a frame without
  a view from the camera, and when the target jumps farther than the rig's `TeleportDistance` (1000 cm). The Orbit and
  Overhead presets bound the lag trail (`LagMaxDistance`, 300 cm; it was unbounded).
- A target describing a non-finite place skips the step; a non-finite pose restarts the state on the next step;
  both warn once (the camera froze for good).
- `ULightCamsCollisionCache` scans the world once and then learns tagged actors from hits (it scanned every
  actor every frame). A pawn whose body is no capsule (ragdoll, vehicle), or a tagged actor, that ended a multi-sweep
  no longer hides the wall behind it: the query goes again without it (at most four).
- Pitch: kicks and shakes no longer tip the view over the pole (pitch 109 seen); the game's own manager limits stay
  the outer bound of a mode's limits; only the manager of the controller the camera turns with steps recentering, once
  per frame (two managers on one camera recentered twice as fast).
- `ALightCamsPlayerCameraManager::GetCameraViewPoint` (aim, AI sight) leaves the additives out; `GetAimViewPoint`
  for code under an engine manager.
- Respawn: a mimic built in the frame of a possession no longer copies the previous pawn's cached view (4 km arm).
  Without a view a player saw, the mimic starts from the camera's own `GetCameraView`, not its transform: Lyra's
  camera keeps a stale transform until it makes a view (a 43 m arm on a fresh hero).
- Pivot `SocketOffset` (Head preset field, set by the mimic): a camera's place on the socket in the socket's space,
  turning with the bone like the template camera. The First Person template's Shooter variant moved the arms 2 cm more in view than
  the template with the view-space offset.
- Specs `LightCams.Net.*` (listen server, dedicated server, split screen, lifecycle on the host's own game mode),
  `LightCams.Robustness.*`, new rows in `LightCams.Adoption`, `LightCams.World.Sweeper`, `LightCams.Presets`.

Runtime
- Collision steering: when the main ray is blocked the arm and view turn toward the side whose probes are freer
  (`SteerYawMax`, `SteerPitchMax`, speeds, blocked by `LightCams.Param.Combat`); picture only.
- Steering fix (shake at edges and uneven curved walls with a third-person rig): it chased its own probes, so the main
  ray flipped between blocked and free every few frames, the view turned against the player's turn and held a turn
  while any probe touched a wall. Now a turn picks its side once from the unsteered pose, grows only while the shown
  ray is blocked and the player is not turning, gives up when it made the view worse, and goes back once an extra
  unsteered main ray has been free for `SteerReturnDelay` (0.25 s), easing out. Steering also waits
  `SteerInputCooldown` (1 s) after the player's last view turn, and returns in that window only the way the player
  turned: pauses between stick nudges pulled the view back up to `SteerYawMax`. Specs `LightCams.Collision.Jitter`.
- `lightcams.LogCollision 1`: one log line per frame from every collision solver.

Correctness (from an architecture review of 0.4)
- Assets edited during play: adding, removing or retyping a stage, solver or additive of a mode or rig in use indexed
  state of another type (an assert, or a corrupted heap with the collision solver). Layouts now remember the config and
  state types they were built for and are rebuilt when the validation generation changes or a count no longer
  matches; edited values keep their state. A mode that becomes invalid leaves the stack; a rig that becomes invalid
  (an empty solver just added in Details) keeps its default mode with solvers and additives off until it validates.
  Specs `LightCams.Runtime.LayoutFollowsEdits`.
- `GetCameraView` steps once per engine frame; a second call in the same frame (split screen, a spectator, gameplay
  `CalcCamera`) returns the same view instead of stepping springs and timers twice. `EvaluateViewNow` steps regardless.
- Parameters have owners: `SetParam` is gameplay's base, `SetParamOverride`/`ClearParamOverrides(Source)` mix values on
  top by weight and priority. Hints override with themselves as the source and mix from gameplay's value (else
  `OutsideValue`), and letting go only removes their overrides: a hint no longer overwrites, or resets to
  `OutsideValue`, what gameplay set. `lightcams.Param <tag> <value>` forces over everything, `lightcams.Param <tag>`
  gives it back. `ClearParam`, `GetParam`; ShowDebug lists who holds each parameter. Specs `LightCams.Params.Sources`;
  `LightCams.Hint` (a parameter is unset after the hint lets go, instead of left at `OutsideValue`).
- The collision solver no longer re-validates its whole config every frame.
- Adopting without a rig keeps the aspect ratio the player saw, not the replaced camera's. With the engine's default
  `AspectRatio_MaintainYFOV` the FOV is horizontal at the view's ratio: a camera manager that computes the view itself
  and never sets it (4:3, as the side-scrolling template's) framed a third more height than the 16:9 copy did.
  Spec `LightCams.Adoption.MimicKeepsTheAspectRatioThePlayerSaw`; `LightCamsHost.Adoption` checks the ratio too.
- Pivot `SocketComponent`: the target's component, by name, whose `SocketName` the pivot follows (head preset
  `SocketComponent`). The First Person template hangs its camera on the head of the arms mesh, not of the character's
  mesh; following the body's head let the arms and weapon swing up to 23 cm through the view as the pitch changed
  (Shooter). Mimic names the component the replaced camera hung on. Specs `LightCams.Stages.Pivot`,
  `LightCams.Presets.MimicFollowsTheSocketOfTheComponentTheCameraHangsOn`.

View control (changes the feel of steering near recentering)
- `FLightCamsViewControl`: look input, attention and recentering, moved out of the component behind the one call the
  camera managers make. It records the player's own delta before attention or recentering add to it
  (`FLightCamsLookInput`), and the next evaluation reads it from `FLightCamsContext::LookInput`
  (`ULightCamsComponent::GetLookInput`).
- Collision steering takes the player's turns from that input instead of guessing them from the stages' rotation:
  recentering, attention, `ActorYaw` and mode blends no longer hold steering still or restart its cooldown. Without a
  camera manager the old guess remains. Specs `LightCams.ViewControl`.

Simpler structure (no behavior change)
- `FLightCamsNode`: the one base of stages, solvers and additives (state type, validation, reset, `GetMaxCount`,
  `HandleEvent`); the runtime walks all three with one loop. Struct paths are unchanged, assets load as they are.
- Camera events: `FLightCamsEvent` (tag, rotation, amount) and `HandleEvent` replace the additive `QueueViewKick`,
  `QueueFovPunch` and `QueueTrauma` virtuals (a native project additive overrides `HandleEvent` instead).
  `SendEvent`/`SendCameraEvent` reach every solver and additive of the rig; tags `LightCams.Event.ViewKick`, `FovPunch`,
  `Trauma`; `AddViewKick`, `AddFovPunch`, `AddTrauma` send them. Console `lightcams.Event <tag> [amount] [p y r]`.
- `GetMaxCount` replaces the validator's list of single-use stages and its collision-solver rule: a project stage or
  solver limits itself.
- `ULightCamsComponent::ProcessViewRotation` is what both `ALightCamsPlayerCameraManager` and
  `ULightCamsPitchModifier` do with the component; `FindForPlayer(Controller)` finds a player's camera (hints,
  ShowDebug).
- `ULightCamsWorldSubsystem`: the components registered in a world (`OnRegister`/`OnUnregister`). World trauma
  (`AddTraumaAt`), the pitch modifier's last-owner check and the console walk it instead of every object of the class.
  Spec `LightCams.World.Registry`.
- Stage phases (`GetPhase`, `ELightCamsStagePhase`): data validation warns about a stage placed after one of a later
  phase, such as a Drive FOV output before Lens that Lens overwrites (`GetAuthoringWarnings`, script
  `GetModeWarnings`). Warnings only; presets and the hosts' modes have none. Specs `LightCams.Validation.Phases`.
- The collision solver's `Solve` is three blocks with their own part of the state: probes (the rays of the frame and
  the unsteered main ray), distance (hard snap, spring or timed blends) and steering (the player's turns, then side,
  growth, give-up and return). Spec `LightCams.Collision.Golden` pins a scripted pass to the value recorded before.
- The module source is split: `LightCamsDiagnostics.cpp` (stats, cvars, ShowDebug, Dump), `LightCamsConsole.cpp`
  (commands). Specs `LightCams.Events`, `LightCams.Events.FindForPlayer`, `LightCams.Events.SameViewControl`.
- Collision spring: `SpringFrequency` (times `LightCams.Param.CollisionStiffness`) moves the camera in and out by a
  critically damped spring; the hard main ray still snaps.
- `ELightCamsBlendSpace::AimPoint` on modes and transition rows: the screen centre travels straight between the two
  aim points (`Rig.BlendAimDistance`).
- `Drive` output `LookOffsetUp`: the look-target curve by pitch, in centimetres; orbit preset `PitchLook`.
- Attention: `LookAtPoint`, `LookAtActor`, `TurnTo`, `StopAttention` on the component, through the camera manager,
  ended by any look input; hint `Attention`.
- Level-placed camera: `FLightCamsStage_LookAt` at the component anchor (`SetAnchor`/`ClearAnchor`), hint
  `CameraPoint` + `bAnchorCamera`, preset `Fixed`, mode `bSolvers` with a weight-blended solver share.
- Presets/scripting: `CollisionFeel`, `Fixed`, transition blend space; `lc_make_rig.py`: `fixed`, `collision_feel`,
  transition `space`, mode properties through the same value rules. Tag `LightCams.Mode.Fixed`.

## 0.4.0 — not released on its own

Developed before this repository existed; these changes were first published with 0.5.0 (2026-11-05).

Runtime
- `FLightCamsTargetInfo` and `ILightCamsTargetProvider`: stages and the collision solver read one description of
  the target per evaluation instead of casting to `ACharacter`; an actor or component provider frames vehicles,
  mounts and cutscene dummies like characters. Project stages read it through `LightCamsTarget::Get`.
- `FLightCamsStage_Drive`: a curve from view pitch, ground speed, speed or a parameter to FOV, arm scale, offsets,
  pitch offset or ortho width, eased.
- `FLightCamsStage_LookAhead`: leads the target's motion, clamped and eased.
- `ULightCamsModeAsset::Recenter`: turns control rotation back toward the target's motion or facing after a look
  pause, through the camera manager (`ULightCamsPitchModifier`, `ALightCamsPlayerCameraManager`); opt-in per mode.
- `ULightCamsComponent::AddTraumaAt` and `lightcams.TraumaAt`: world-space trauma with distance falloff.
- Presets: `LookAheadTime`/`LookAheadMax` (orbit and overhead), `SpeedFov`/`SpeedFovAt` and `Recenter` (orbit);
  `lc_make_rig.py` fills nested structs and enum names from JSON.
- `ALightCamsPlayerCameraManager` no longer prints its own `showdebug lightcams` block; `ShowDebug LightCams` from the
  module covers every manager.

Tests
- New specs: Target, Drive, Recenter, Impulse.

## 0.3.0 — not released on its own

First published with 0.5.0 (2026-11-05).

Fixes
- `LightCamsPresets::Collision` stored a bare `FLightCamsSolver`: `TInstancedStruct<Base>::Make(Value)` with a
  non-const value picks the forwarding overload and slices it to the base. Rigs made by the presets, the scripting
  library or `lc_make_rig.py` in 0.2.0 had no working collision; make them again. Validation now rejects bare base
  stages, solvers and additives, so a sliced struct shows up as an invalid asset instead of a silent no-op.

Runtime
- `ULightCamsModeAsset::MinActiveTime`: a pushed mode stays on top that long; only a request above the one that
  pushed it interrupts (hysteresis against border flicker and fast toggles).
- `ALightCamsHint` and `ULightCamsHintSubsystem`: level-placed box hints that request a mode on local players'
  LightCams cameras and write parameters blended by depth, with enter and exit delays.
- `FLightCamsAdditive_Trauma`: view-only trauma shake (noise scaled by trauma^exponent, decaying), scaled by the
  `LightCams.Param.ShakeScale` parameter; `AddTrauma` on the component and runtime, `lightcams.Trauma`.
- `ULightCamsComponent`: `GetModeWeight(Tag)` (live blend contribution), `SetRigAsync` and the `SoftRig` property,
  removal of the pitch modifier it added when the last component driving that manager ends play.
- `MarkModified()` on mode and rig assets for runtime edits from scripts and Blueprints.
- `Pivot` `ActorYaw` adds `FixedRotation.Yaw` to the target's yaw (unchanged at zero).
- `MimicCamera`: a spring arm shortened by collision counts at its free length; a first-person camera on a socket of
  the character mesh pivots on that socket; a camera that inherits the actor's rotation turns with it (`ActorYaw`).
- Adoption warns once when an adopted view target's component makes no view for 30 frames (a camera manager or
  `CalcCamera` computes the view itself).

Diagnostics and tooling
- `ShowDebug LightCams`: rig, view, pitch limits, hold, live stack with weights and contributions, requests in
  winning order, parameters and applied hints; `lightcams.Dump` logs the same lines.
- `lightcams.DrawProbes 1` draws every camera sweep (green free, red blocked).
- Details categories per stage (`Pivot`, `Lens`, `Orbit`, `Collision`, `Trauma`, ...) and per asset section.
- `lc_test.sh` passes `LC_TEST_ARGS` to the editor like `lc_test_win64.ps1`.

Tests
- New specs: Hold, Hint; additions to Additives (Trauma), ValidationCache (MarkModified, bare base types), Presets
  (actor yaw, absolute spring arm, collision type), Adoption (stalled view), PitchModifier (removal), Component
  (mode weight, request order, async rig), Console (Trauma).

## 0.2.0 — not released on its own

First published with 0.5.0 (2026-11-05).

Packaging
- Builds alone with `RunUAT BuildPlugin -StrictIncludes` on UE 5.6, 5.7 and 5.8 (Win64, and Android on 5.8):
  `Category` on every editable property, strict-include fixes, `AddReferencedObject` through `TObjectPtr`
  (5.8 deprecation tied to incremental GC), `Config/FilterPlugin.ini`.
- Win64 tooling: `Tools/lc_{build,test,perf_compare,buildplugin}_win64.ps1`, `Tools/lib/lc_env_win64.ps1`.

Runtime
- Validation results are cached per validation generation (`IsRuntimeValid`, `LightCamsInvalidateValidation`);
  the per-frame paths no longer re-validate assets.
- `IgnoreCameraCollision` actors are gathered once per frame per world (`ULightCamsCollisionCache`) instead of per ray.
- `Pivot.RotationSource`: `Control`, `Fixed`, `ActorYaw`.
- Pose `OrthoWidth`; `Lens` gets `OrthoWidth`, `ZoomParam` (default `LightCams.Param.Zoom`) and `ZoomRange`; the
  component writes orthographic projection into the view.
- `ULightCamsPitchModifier`: mode pitch limits in any player camera manager; components add it on demand.
- `ULightCamsComponent`: `SetTarget`/`GetTarget`, `SetDefaultRig`, `IsModeActive`, `FindActive`, view followers;
  control API is `BlueprintCallable`.
- `ModeTag` is optional; generic `LightCams.Mode.*` tags ship in `Config/Tags/LightCams.ini`.

Adoption and authoring
- `ULightCamsAdoptionSubsystem` (`Adopt`, `Release`, `AdoptPlayers`, `ReleaseAll`): LightCams on an actor that owns
  another camera without host code; copies lens settings, the replaced cameras follow the base pose, and with no rig
  the view is reproduced by `LightCamsPresets::MimicCamera`.
- `LightCamsPresets` (`Orbit`, `Head`, `Overhead`, `Collision`, `Additives`, `Transition`, `MimicCamera`) and
  `ULightCamsScriptLibrary` for Python and editor automation; `Tools/lib/lc_make_rig.py` (assets from JSON) and
  `Tools/lib/lc_make_variants.py` (`*_LC` Blueprint variants).
- Console: `lightcams.Adopt`, `lightcams.Release`, `lightcams.Param`, `lightcams.ViewKick`, `lightcams.FovPunch`.

Tests
- New specs: Adoption, Console.Param, Stages.RotationLens, ValidationCache, Presets, Scripting, PitchModifier,
  World.Sweeper cache, Component target/ortho/tag, Perf.Shipped; opt-in PIE drop-in smoke `LightCamsHost.Adoption`.

## 0.1.0 — 2026-11-04

- First import into this repository from the game LightCams was written for.
