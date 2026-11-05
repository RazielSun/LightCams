# Changelog

## 0.5.0 — unreleased

Toward the follow camera described in J. Gregory, T. McIntosh, "The Cameras of Uncharted 3" (2011).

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

## 0.4.0 — unreleased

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

## 0.3.0 — unreleased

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

## 0.2.0 — unreleased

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

## 0.1.0

- Import from SimpleCommando.
