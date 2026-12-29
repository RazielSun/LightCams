# LightCams behavior contract

Authoritative, game-neutral description of LightCams behavior. Implement from this document and the tests.

## Resolver

- Reject invalid requester or mode without altering an existing row.
- A camera runs only its rig's modes (`ULightCamsRigAsset::HasMode`: the default, `Modes` and the modes of transition rows). `RequestMode` with another mode clears that requester's request and warns once; `RequestModeByTag` asks the rig for its mode of exactly that tag (`FindMode`) and clears the request when there is none.
- One requester owns at most one row; repeat requests replace it and receive a new monotonically increasing serial.
- Highest priority wins; newest serial breaks ties.
- Prune invalid weak requesters on request mutation and resolution.
- No request selects `Rig.DefaultMode`.
- Missing/invalid rig or default selects a component-owned built-in fallback: pivot at the target's eyes (`GetActorEyesViewPoint`), the camera `(-400,0,0)` from it along control rotation with pitch clamped to ±89, FOV 90, the mode's default ±89 pitch limits and a collision solver with only its main ray. Log once per component/configuration failure, not once per frame.
- Validity is cached per asset and validation generation (`IsRuntimeValid`). Loading an asset, editing it in the editor and the scripting library move that asset's revision (`MarkModified`, see Assets edited during play); code that changes a validated mode or rig in place calls the asset's `MarkModified()`, or `LightCamsInvalidateValidation()`, which bumps the global generation, for bulk changes. The per-frame paths (resolve, cache lookup, collision) never re-run validation.
- A missing or invalid default mode selects the fallback. A rig whose default mode is valid keeps selecting it even while something else in the rig is invalid (see Assets edited during play).
- Validation rejects a stage, solver or additive of the bare base type: it does nothing, and it is what a typed struct becomes when `TInstancedStruct<Base>::Make(Value)` slices it (always pass the type: `Make<FLightCamsSolver_Collision>(Value)`).
- A mode with positive `MinActiveTime` stays the top once pushed until it has been on top that long, whatever the requests do meanwhile; only a request whose priority is above the priority of the one that pushed it interrupts. A rig default (or fallback) counts as the lowest priority. Zero-time evaluations do not run the hold down.
- `ModeTag` is optional. When set, no two of a rig's modes (default, `Modes` and transition modes) share it: authoring validation (`ValidateAuthoring`, the editor's `IsDataValid`) rejects such a rig, runtime validation does not, and `FindMode` then returns the first in that order, and `IsModeActive(Tag, bExact)` asks whether the resolved top mode carries it (hierarchically unless exact). The plugin's `Config/Tags/LightCams.ini` provides generic `LightCams.Mode.*` tags; the module registers that search path at startup.
- The fallback objects are component-owned and GC-visible. A valid view exists before any rig asset is assigned.
- Pruning requests whose requester is merely inactive is the host's job: the host clears them through the public API.

## Push and stack

- Re-pushing the current top is a no-op.
- Re-pushing a mode already lower in the stack moves it to the top with its current total stack contribution as initial weight. It keeps state and receives neither Reset nor HandOver.
- Fresh push starts at zero when blend time is positive and another mode exists; otherwise at one.
- Fresh push initializes state, then performs eligible hand-over before first evaluation.
- Bottom entry is always weight one.
- Update live entries top-down. Stop after the first weight-one entry and remove entries beneath it.
- Removed entries leave the live stack but retain their initialized cache for later reuse.

## Transition choice

On fresh push, use the first valid match in this order:

1. exact `(current top, incoming)` transition;
2. wildcard `(any, incoming)` transition;
3. incoming mode `BlendIn`.

Validation rejects duplicate exact pairs and duplicate wildcard-to-mode rows, so array order cannot hide ambiguity. A transition row may author its own duration and easing; a mode's `BlendIn` is the default.

## Blend weight shaping

A live entry advances a linear alpha by `DeltaTime / BlendTime`; its weight is the alpha shaped by the authored `ELightCamsBlendFunction` and exponent. Linear is the default. Ease-in is `alpha^e`, ease-out is `1 - (1 - alpha)^e` and ease-in-out is the engine's symmetric `InterpEaseInOut` with exponent `e`. A non-positive exponent counts as 1. A mode that is pushed back on top keeps its stack contribution as weight and resumes from the alpha that produces it, which inverts the curve with exponent `1/e`. Modes and transition rows both author the function and exponent.

## Pose blend

Blend bottom-up. Each live entry blends in its `BlendSpace` (from the chosen transition row, else the mode): `Linear` as below; `AimPoint` blends location, pivot and lens the same way, but the view looks from the blended location at the blend of both poses' aim points (location plus `Rig.BlendAimDistance` along the view), so the screen centre travels a straight path (aim <-> follow) instead of swinging. `Linear`: Location, Pivot and FOV use linear interpolation. `OrthoWidth` (zero: the component's own projection) interpolates when both poses share a projection and switches at weight 0.5 when one is orthographic and the other is not. Rotation uses per-axis shortest delta: normalize `(B-A)`, then add weighted delta to A. The result is therefore not a shortest-arc quaternion blend around ±180; this is intentional.

## Hand-over

A fresh incoming stage can receive outgoing state when:

- struct types match;
- both configs opt into hand-over;
- `HandOverKey` values match, with empty matching empty;
- the match is unique in each mode.

Validation rejects duplicate hand-over identities in one mode. PivotDamping copies its initialized lag history. Other stages default to Reset.

## Pitch limits

Each mode authors finite `PitchMin <= PitchMax` inside engine-safe bounds. Runtime tracks desired limits from the resolved top and effective limits used by the manager. Effective bounds approach desired bounds by `PitchLimitBlendSpeed * DeltaTime`; non-positive speed snaps. The manager advances them at most once per engine frame before calling `Super::ProcessViewRotation`.

A narrowing bound can move control rotation by at most the authored per-frame rate, rather than jumping directly to the final limit. The Pivot stage clamps picture pitch to the same effective limits.

The game's own limits on its camera manager stay the outer bound: the manager gets the mode's effective limits narrowed to them, never widened past them (a mode at the engine-safe ±89 under a template manager at [-70, 80] keeps [-70, 80]). Limits gameplay sets later become the new game limits. Only the manager of the controller the camera turns with steps limits and recentering, once per engine frame: a spectator's manager, or a second manager processing the same camera in that frame (a view shared in split screen), gets the game limits and no recentering step.

Kicks and shakes add after the clamp but may not tip the final view over the pole: its pitch stays within ±89.9 (or within the base pose's own pitch when that is already beyond, such as a straight-down view).

## Base pose and additives

`BasePose` is the post-collision pose before LightCams additives and engine shakes. `HasBasePose` becomes true only after successful evaluation and resets on rig replacement/end play. `TryGetBasePose(OutPose)` is the safe public seam; no caller keeps a reference across evaluation or rig replacement.

ViewKick, FovPunch and Trauma modify only final presentation. They never modify control rotation or BasePose. The player sees them: under `ALightCamsPlayerCameraManager`, whose `GetCameraViewPoint` leaves them out (see the component API below), the plugin's scene view extension puts the manager's `GetPresentationOffset` back into the rendered view (`SetupViewPoint`, which `ULocalPlayer::GetViewPoint` runs after it read `GetPlayerViewPoint`). A subclass adds its own picture-only offsets to `GetPresentationOffset`, and they stay out of aim the same way. The plugin provides and tests the APIs; hosts decide when to call them.

World trauma: `ULightCamsComponent::AddTraumaAt(World, Location, Amount, Inner, Outer)` adds `Amount` times a falloff (1 within `Inner` of the camera's target, linear to 0 at `Outer`) to every active component in the world and returns how many it reached.

Camera events: `ULightCamsComponent::SendCameraEvent(FLightCamsEvent)` hands the event to every solver and additive of the rig (`HandleEvent`); it is false when none takes it, the event has no type, a non-finite field, or the rig is suspended. `AddViewKick`, `AddFovPunch` and `AddTrauma` send `LightCams.Event.ViewKick` (Rotation), `FovPunch` (Amount, degrees) and `Trauma` (Amount); the shipped additives take only their own type. A project additive takes its own types the same way.

Trauma: `AddTrauma(Amount)` adds to a trauma value clamped to 0..1 on the next positive step; trauma falls by `DecayPerSecond`. The shake is smooth noise per axis, `MaxAngles` and `MaxOffset` (view space) at full trauma, scaled by `trauma^Exponent` and by the `ScaleParam` parameter (default `LightCams.Param.ShakeScale`, unset reads 1, clamped 0..10). At zero trauma the noise clock restarts, so the same hit plays the same shake.

## Shipped stages

Order in shipped modes is fixed:

1. `FLightCamsStage_Pivot`
2. `FLightCamsStage_CrouchOffset`
3. `FLightCamsStage_OrbitByPitch`
4. `FLightCamsStage_Shoulder`
5. `FLightCamsStage_PivotDamping`
6. `FLightCamsStage_Lens`

| Part | Contract |
|---|---|
| Pivot | Set pose Pivot and Location from target eye pivot or authored socket: on the component named `SocketComponent`, else on the target description's `SocketSource` (a character's mesh), offset by `SocketOffset` in the socket's own space (where a camera hung on the socket sits, turning with the bone). Rotation by `RotationSource`: `Control` (default) reads control rotation and clamps pitch; `Fixed` writes `FixedRotation`; `ActorYaw` writes its pitch and roll with the target's yaw plus its yaw. Invalid socket logs once and falls back to eye pivot. |
| CrouchOffset | Blend accepted crouch eye-height delta at multiplier 5 and apply it to Pivot and Location. State is per mode. |
| OrbitByPitch | Evaluate X/Y/Z `FRuntimeFloatCurve` by view pitch in pivot-rotation space. `bOffsetArmFromCapsuleCenter` subtracts the target CDO base-eye height from the arm endpoint only; it does not move the lag pivot. |
| Shoulder | Add local lateral offset times the `LightCams.Param.Shoulder` parameter. The host smooths the value. |
| PivotDamping | Rebuild the fully authored arm around a motion-integrated damped Pivot. Supports location/rotation damping, max distance and hand-over. Math is written from this contract and pinned by tests. |
| Lens | Set FOV, and with a positive `OrthoWidth` an orthographic width. Both are multiplied by the `ZoomParam` parameter (default `LightCams.Param.Zoom`, unset reads 1) clamped to `ZoomRange`; FOV stays inside (1, 179). |
| Collision solver | Operate once on the blended pose using the contract below. |
| ViewKick | Critically damped view-only rotational impulse. |
| FovPunch | Curve-shaped view-only FOV impulse. |
| Trauma | View-only noise shake by decaying trauma, see Base pose and additives. |

A node's state lives in the runtime's arena; `Reset` (a fresh push, `ResetCamera`, a teleport) restores the state type's defaults unless the node overrides it, and `GetState<T>` checks the declared state type. Every shipped stage except Drive, and the collision solver, has `GetMaxCount() == 1`. Authoring validation rejects a mode holding more stages of one type than that type's `GetMaxCount`; runtime validation does the same for a rig's solvers and additives. Zero allows any number.

Each stage names its phase (`GetPhase`): Pivot (Pivot, CrouchOffset), Arm (OrbitByPitch, Shoulder, LookAt), Offset (LookAhead; Drive arm and offset outputs), Damping (PivotDamping), Lens (Lens), PostLens (Drive lens outputs), Any (Drive view tilts, project stages by default). `GetAuthoringWarnings` (shown as warnings by the editor's data validation, `ULightCamsScriptLibrary::GetModeWarnings` for scripts) names each stage that comes after a stage of a later phase; it never makes a mode invalid and nothing is reordered.

This order is load-bearing: damping must see the complete orbit and shoulder arm, while capsule-height compensation must affect only the arm endpoint to keep moving and crouching behavior stable.

Optional stages (presets add them where noted):

| Part | Contract |
|---|---|
| LookAhead | After the orbit and shoulder, before PivotDamping, at most one per authored mode. Moves Pivot and Location by the target's velocity times `Time` (horizontal only by default), clamped to `MaxDistance` and eased over `SmoothTime`; a fresh mode starts at the lead. |
| LookAt | At most one per authored mode, after Pivot instead of the orbit. Places the camera at the context anchor and looks at the pivot plus `LookOffset`, slerped from the anchor's rotation by `FollowWeight`. The anchor is the one of the request that pushed the mode (`RequestMode(..., Anchor)`, a hint's camera point), for as long as the mode is live (blending out, held by `MinActiveTime`); a mode pushed without one reads the component's (`SetAnchor`). An anchor destroyed while the mode is live is held where it was last. Without any anchor it leaves the pose and warns once. |
| Drive | Any number. Maps one input (`ViewPitch`, `GroundSpeed`, `Speed`, a `Param`) through a curve to one output (`FOVAdd`, `FOVScale`, `ArmScale`, `OffsetRight`, `OffsetUp`, `PitchOffset`, `OrthoWidthScale`, `LookOffsetUp` — centimetres above the pivot the view looks at, turned into pitch by the current arm length), eased over `SmoothTime`; a fresh mode starts at the value. Arm and offset outputs belong before PivotDamping, lens outputs after Lens (Lens writes the lens). A Param input names its parameter. |

## Target description

Stages and solvers do not cast the target. Each evaluation describes it once (`FLightCamsTargetInfo`): location, rotation, velocity, the standing eye pivot, the standing eye height above the collision center, the crouch eye offset, the collision body and its half height, and the component that holds sockets. Defaults: a character gives its class's standing eyes (whatever the current crouch), base and crouched eye heights, capsule and mesh; another pawn its view location and first skeletal mesh; any actor its location and root. An `ILightCamsTargetProvider` on the actor, else on its first component that implements it, then changes what differs (native only). A stage driven directly without a described context describes `Context.Target` itself (`LightCamsTarget::Get`).

## Recentering

`ULightCamsModeAsset::Recenter` (off by default) is the one place LightCams turns control rotation. The camera manager applies it while it processes view rotation, before it adds the look input: `ULightCamsPitchModifier` in any manager, `ALightCamsPlayerCameraManager` itself. After `Delay` seconds without look input (a zero delta) and while the target's ground speed is at least `MinSpeed`, the yaw turns toward the target's motion (`Velocity`) or facing (`ActorForward`) at `YawSpeed`, and with `bPitch` the pitch toward `RestPitch` at `PitchSpeed`. Any look input restarts the wait; a `BlockParam` above 0.5 holds it off.

All of it is `FLightCamsViewControl`, one per component, behind `ULightCamsComponent::ProcessViewRotation` (pitch limits, then `ApplyRecenter`), which both managers call. It first records the delta the manager hands over as the player's look input (`FLightCamsLookInput`: this frame's turn, seconds since the last one, the last yaw direction), before attention or recentering add to it. The next evaluation puts it in `FLightCamsContext::LookInput`, known while a manager processed this frame or the last; without one it is unknown.

Attention runs on the same path and before `Recenter`: `LookAtPoint`/`LookAtActor` (for `Duration` seconds, or until the view faces the goal once) and `TurnTo` (until reached) turn control rotation toward the goal at their speed, pitch within the effective limits, with no idle wait. Any look input ends attention at once.

A mode with `bBlockLook` on top drops the player's look delta after recording it: the look input stays known to stages and solvers, control rotation does not turn by it. Attention and recentering still add their own turn. Any other mode on top (aiming pushed above a level camera) passes look through again at once.

## Collision contract

- Collision runs once after pose blending, with the share of the picture the modes that want solvers own (`FLightCamsContext::SolverWeight`). Below a full share (a blend with a mode placed in the level, `bSolvers` off) steering and the soft distance mix in by the share and the hard main ray of the mixed pose applies whole: the camera never enters a wall during the blend. At a zero share nothing is swept; the solver state restarts when a mode that wants solvers comes back. A solver that does not apply the share itself (`AppliesSolverWeight` false) has its output mixed with its input by the runtime.
- `bPawnsBlock` (off by default) lets pawn bodies that block the camera channel (vehicles, ragdolls) stop the camera; character capsules never do. The world sweeper goes again without a pass-through blocker (a few times at most), remembers such pawns for 60 sweeper frames (about a second) so the next frames need one query, and when the retries run out with one still in the way the ray counts as blocked there, never as free.
- Safe location is recomputed from the target primitive/capsule and blended view line using the accepted closest-point/capsule-axis rule. On a capsule the main ray's sphere starts wholly inside it (at most radius minus the main ray's radius and push-out from the axis), so a character against a wall never starts the ray inside the wall. A target without a root primitive skips solving, returns the unsolved pose (no steering applied) and logs once. A root whose collision is off (a ragdoll, a dead character) still places the safe point, by its bounds when it has no shape to query, and the world is still swept with the target ignored, so the camera never goes through walls.
- Main ray is always enabled. Validation rejects collision config without it.
- Every due ray makes one `SweepMultiByChannel` call on `ECC_Camera`.
- `ULightCamsComponent::SetCollisionIgnoredActors` gives the camera's sweeper actors to go through until the next call (an empty list clears): geometry the target passes through on purpose, such as a climb's obstacle, whose inside would otherwise hold the pivot and pull the camera into the target.
- The `IgnoreCameraCollision` actors are known to `ULightCamsCollisionCache`: the world is scanned once per world on first use (or after `Invalidate`); afterwards the list learns a tagged actor from the sweep that runs into it and drops actors that are gone or untagged once per frame. No frame pays for a scan of every actor. Geometry that never blocks the camera is cheaper with an `ECC_Camera: Ignore` response than with the tag.
- Filter the view target, every `APawn`, and actors tagged `IgnoreCameraCollision`; choose nearest remaining blocking hit. Ignored hits cannot hide geometry behind them: a pawn whose blocking body is no capsule (ragdoll, vehicle) or a tagged actor that ended the multi-sweep makes the query go again without it, at most four queries per ray, each one counted.
- Front-side `CameraBlockingVolume` handling is covered by a dedicated test; a host export must either keep it or fail rather than silently omit it.
- Main ray determines hard push-in. It snaps inward to prevent clipping.
- Predictive probes use authored yaw/pitch, radius, weight and frame interval. Probe state belongs to the rig runtime. A due probe may request soft push-in. Without the spring, each frame the pull-out closes `DeltaTime / BlendOutTime` of the remaining gap (0.15 s default) and the soft push-in `DeltaTime / BlendInTime` (0.1 s default); a time at or below the frame's `DeltaTime` snaps.
- Blocked percentage initializes to 1.0 and survives mode changes because solver state is rig-level.
- Degenerate rays and non-finite inputs return the unsolved pose (no steering applied) with a rate-limited warning.
- Spring (`SpringFrequency` > 0, times the `LightCams.Param.CollisionStiffness` parameter): soft push-in and pull-out move `BlockedPct` by an exact critically damped spring instead of the timed blends; the hard main ray still snaps in.
- Steering (`SteerYawMax`/`SteerPitchMax` > 0): each traced probe remembers its free share and on which side of the main ray it points (about world up, and about the arm's horizontal axis). A turn starts only from zero, where the shown pose is the unsteered one: while the main ray is blocked it picks the side whose probes are freer and keeps that side until it is back at zero, so turning never changes what chose it. It grows toward that side at `SteerSpeed` (scaled by how blocked the shown main ray is), within the maximum, only while the shown main ray is blocked, the unsteered one is blocked too and the player has not turned the view for `SteerInputCooldown` (1 s); the player's turns are the context's known look input, so recentering, attention, `ActorYaw` and blends turning the view do not count; without a known look input the stages' rotation changing faster than 5 deg/s counts as the player turning, so a pause between stick nudges never pulls the view back. While turned, one extra main ray along the unsteered pose decides the return: once it has been free for `SteerReturnDelay`, or at once when the turn left the shown ray more blocked than the unsteered one (then no new turn until the player turns the view or the unsteered ray clears), or while `SteerBlockParam` (default `LightCams.Param.Combat`) is above 0.5, the angle goes back at `SteerReturnSpeed`, slowing over its last 5 degrees; within `SteerInputCooldown` of the player's last turn a yaw return only runs the way that turn went, and a pitch return waits. The angle turns arm and view together about the pivot before the next frame's rays, so collision always tests the shown pose. Steering is picture only: control rotation is untouched.
- Modes with `bSolvers` off (a level-placed camera) take their share of the blend back unsolved: the final pose is the solved pose blended from the unsolved one by the summed live contribution of modes that keep solvers, so switching it never pops.

The structural count is one main scene query per collision-enabled frame plus one query for each due probe, plus the unsteered main ray while steering is turned. A multi-hit query still counts as one query.

### Arm model (`Model = Arm`)

- State is how far the arm is pulled in from its authored length, in centimetres, and its rate; a mode's own arm change is no motion. `BlockedPct` reports the shown share for diagnostics.
- Start: the pivot. When a cast sphere at the pivot pokes out of the body, a first leg casts from the pivot's height clamped onto the body's axis (shortened by the radius, so a sphere there is inside a capsule) out to the pivot, and the arm starts where it stopped. The arm then runs from the start to the unsolved camera.
- Every cast backs off by `PushOutDistance` from what it hit, so a cast from there along a wall does not start touching it.
- Hard limit: the arm's cast. The arm clamps to it on the same frame, which restarts `ReleaseHold`.
- Anticipation: `FanCount` feelers stand `FanAngle` off the arm, evenly round it; one is traced per frame in turn and keeps its free share. A blocked feeler would block the arm at its hit distance once the arm has swept onto it; the arm's point at that distance closes the gap at its sideways speed toward the feeler. The sooner within `FeelerHorizon`, the more of that shortening applies. A still arm, or one moving along a wall, ignores the feelers.
- Motion: an exact critically damped spring moves the pull in (`HalfLifeIn`) and out (`HalfLifeOut`, only after the hold); a half-life is the time a step from rest takes to cover half its way. Both are divided by `LightCams.Param.CollisionStiffness`.
- `CastRadius` zero takes the near plane's half diagonal at the pose's field of view (16:9).
- No front-side `CameraBlockingVolume` rule: a one-sided wall is a camera-channel response.
- Steering works as above, reading the hard cast as probe zero and the feelers as the other probes.
- Below a full solver share, the zero-time read and the warnings behave as for `Share`; a zero-time read queries nothing, so its arm starts at the pivot.
- Query count: the arm's cast and one feeler per frame, plus the first leg while the pivot pokes out, plus the unsteered cast (and its first leg) while steering is turned.

## Parameters

`FLightCamsParams` stores at most 16 tagged floats inline. Native plugin tags include:

- `LightCams.Param.Shoulder`
- `LightCams.Param.AimAlpha`
- `LightCams.Param.Zoom` (Lens multiplier)
- `LightCams.Param.ShakeScale` (Trauma multiplier)

A component's parameters have owners (`FLightCamsParamTable`):
- `SetParam` writes gameplay's base value and overwrites an existing key; `ClearParam` unsets it.
- `SetParamOverride(Source, Name, Value, Weight, Below, Priority)` adds or updates Source's override on top. Stages read the base, then every override from the lowest priority up (the earlier one first at equal priority; an update keeps its place), each as `Lerp(value below, Value, Weight)`, where the value below is the base or a lower override, else the override's `Below`. `ClearParamOverride(s)` take Source's overrides away; overrides of destroyed sources drop out.
- `GetParam` returns what stages read.

The base and the result each store at most 16 tagged floats inline. A new seventeenth key is rejected with one warning and leaves the table unchanged. Non-finite values are rejected. Reads return caller-provided defaults. Parameters reset on EndPlay, not on mode changes.

## Frame order and lifecycle

Each camera evaluation resolves and prunes requests, pushes a changed winner, evaluates the live stack bottom-up, blends it, then runs rig solvers once. The collision solver is therefore post-blend. The resulting pose becomes `BasePose`; additives then produce the final camera pose. The component writes its transform and `FMinimalViewInfo` but never control rotation; only an opted-in mode Recenter or attention turns it, and `bBlockLook` drops the player's delta, through the camera manager (see Recentering).

`OnRegister` registers the component with its world's `ULightCamsWorldSubsystem` (`OnUnregister` takes it out); world trauma, the pitch modifier's last-owner check and the console commands find the world's components there. `OnRegister` also creates the component-owned fallback and installs its rig when no valid configured rig exists. `SetRig` clears mode and rig arenas, live stack and base pose, preserves requester rows and parameters, and rebuilds state before the next winner is evaluated. `EndPlay` destroys runtime state once and drops requests, parameters and the world sweeper.

Mode layouts map every authored config index to either an aligned state-arena slot or `INDEX_NONE` for a stateless config. Rig layouts do the same independently for solvers and additives. A warmed mode never allocates from LightCams during evaluation, whatever the number of modes the rig names (`LightCams.Perf.WarmAllocations` counts every heap allocation of a warmed shipped rig with collision and additives, `...WarmAllocationsWithManyModes` the same for a rig of 20 modes).

`GetCameraView` steps the pipeline at most once per engine frame (`GFrameCounter`): a second call in the same frame (split screen, a spectator, gameplay calling `CalcCamera`) returns the view of the first. `EvaluateViewNow` steps regardless; tests use it. Outside a game world (the editor's camera preview, thumbnails) `GetCameraView` returns the authored camera's view and changes nothing on the component.

### Assets edited during play

Each layout remembers what it was built for: every config's type and state type in order. Every mode and rig has a revision that moves on with its own edits (an edit in Details, `MarkModified`, the scripting library and presets, a load); a rig's validity also follows the revisions of the modes it names. A runtime rechecks when the revision of its rig, of a mode in its cache or the global generation (`LightCamsInvalidateValidation`, for bulk changes) moved on, or when a config no longer matches its layout key (an edit that forgot `MarkModified`); an edit of an asset it does not use costs it nothing. Every entry point that touches node state checks first: the evaluation, `SendEvent` (kicks, trauma, project events sent from gameplay before the camera's update) and the reset. The check compares the layouts with the assets before anything indexes state:
- same types: nothing is rebuilt, state survives (changed values take effect, springs keep moving);
- added, removed or retyped stages: that mode's layout and arena are rebuilt and all its stages reset; the live stack and weights stay;
- a mode that became invalid leaves the live stack and the cache (one warning), and the resolver picks what replaces it;
- a rig that became invalid (an empty solver just added in Details) keeps its default mode but its solvers, additives and transitions sit out until it validates again (one warning); changed solvers or additives rebuild the rig layout and reset its state.

A node whose config no longer matches its slot (emptied or retyped without `MarkModified`, between two checks) is skipped instead of reading another type's memory.

Pivot damping integrates the pivot with the authored exponential damping step and rebuilds the arm from that pivot; rotation damping uses the corresponding quaternion step. Collision's hard ray snaps inward. Its soft probes blend inward over `BlendInTime` and pull out over `BlendOutTime`; default authored values are 0.1 s and 0.15 s. Pitch limits advance before `APlayerCameraManager::ProcessViewRotation`, at the rig's provisional `180°/s`, and the Pivot stage uses the current effective values.

## Target and output

- `SetTarget(Actor)` makes stages frame another actor; null returns to the owner. Control rotation comes from `SetControlRotation` while set (a camera actor, a cutscene or staging rig), else the owner's controller, else the target's; a pawn without a controller (a simulated proxy, a body after unpossess) gives its replicated aim, `GetBaseAimRotation`; a camera on any other actor holds the rotation it had at its first view. The camera's own output, with kicks and shakes, never feeds back.
- `ResetCamera()` restarts the camera on the next view: stage and rig state (lag, springs, kicks, collision) start from the target, the blend stack collapses onto its top mode, the pitch limits snap; requests and parameters stay. The component does it by itself on a rising camera cut of the viewing manager (`SetGameCameraCutThisFrame`), after an engine frame without a view from it (another view target had the screen), and when the target moves farther than the rig's `TeleportDistance` (1000 cm; zero never) plus 1.5 times what its own velocity covers in that step (a fast vehicle through a hitch is no teleport).
- A target that describes a non-finite place skips the step (the last view stays) and warns once; a non-finite pose from a stage, solver or additive restarts the state on the next step and warns once, instead of freezing the camera.
- `GetAimViewPoint` is the base pose (no kicks, shakes or FOV punches) for gameplay aim. `ALightCamsPlayerCameraManager::GetCameraViewPoint` (`GetPlayerViewPoint`, AI sight) leaves the additives out of the cached view, and the rendered picture gets them back (see Base pose and additives); an engine manager cannot, so aim code under one reads `GetAimViewPoint` or the replaced camera, which follows the base pose.
- `SetDefaultRig(Rig)` is the constructor-safe way for native hosts to author the rig: no validation, no rebuild; `OnRegister` applies it like an authored rig.
- A positive pose `OrthoWidth` writes an orthographic projection with that width into the view; zero leaves the component's projection settings.
- The first time a component drives the view of a player camera manager that is not `ALightCamsPlayerCameraManager`, it adds a `ULightCamsPitchModifier` there. The engine runs modifiers before it clamps pitch, so the mode limits reach control rotation in any manager that calls the base `ProcessViewRotation`. Without an active LightCams component on the view target, the modifier restores the game's limits once, on the transition away from LightCams, and then leaves them to the game (a vehicle's own limits work); limits the game sets meanwhile are the outer bound once LightCams is back. When the last component driving that manager ends play, the modifier a component added is removed and the limits restored; one the host installed stays.
- `GetModeWeight(Tag, bExact)` is the summed blend contribution of live modes carrying the tag: what the picture owes them now, rising through a blend in. `IsModeActive` answers only for the top.
- `SetRigAsync(SoftRig)` sets a loaded rig at once; otherwise it loads asynchronously and keeps the current rig (or fallback) meanwhile; a later `SetRig`/`SetRigAsync` cancels a pending load, a failed load logs and keeps the current rig. The `SoftRig` property is used from `OnRegister` when no `ConfiguredRig` is set.

## Presets and scripting

`LightCamsPresets` builds modes and rigs from code: `Orbit`, `Head` and `Overhead` replace a mode's stages in shipped order; `Collision`, `Additives` (ViewKick, FovPunch, Trauma) and `Transition` fill a rig; `MimicCamera` returns a transient rig whose single mode reproduces what a camera component shows of a target now: a control-following orbit when the camera or its spring arm uses pawn control rotation (or the seen view matches control rotation), with collision when it sits behind the target and on the mesh socket the camera is attached to when it is a first-person camera; otherwise `ActorYaw` when every attachment up to the root inherits rotation (a spring arm also yaw), else a fixed view; same FOV and orthographic width. A spring arm shortened by collision at that moment counts at its free length. `ULightCamsScriptLibrary` exposes the same to scripts, plus stage editing by type, by ExportText and by property ImportText, and validation as text. The component and adoption APIs that hosts drive at runtime are `BlueprintCallable`; camera logic itself is not authored in Blueprint.

## Adoption

`ULightCamsAdoptionSubsystem` (world subsystem) lets a host try LightCams on an actor that already owns a camera,
without host code, and is the one seam host pawns use too.

- `Adopt(Actor, Rig)` reuses the actor's LightCams component or adds a transient one attached to the root. An added
  component first copies every property `UCameraComponent` declares (lens, projection, first-person, post process)
  from the actor's active camera. A non-null rig is set; null on an added component uses `MimicCamera` of that
  camera, so the picture does not jump; null on an existing component keeps its rig. When a local player views the
  actor, that mimic starts from the view the player saw, aspect ratio included: under `AspectRatio_MaintainYFOV` the
  ratio scales the picture as the FOV does. With a rig the component keeps the copied camera's ratio; a host whose
  camera manager computed the view itself sets the ratio it used after `Adopt`.
  Every other active camera on the actor is deactivated and becomes a view follower; a spring arm it hangs on stops
  ticking (tracing) meanwhile. Adopting again changes nothing but the rig.
- Only local players get cameras: a pawn is adopted while a local player's controller (a local controller with a `ULocalPlayer`, on every engine version) possesses it, and
  in single player also while nobody does yet (BeginPlay before possession). A pawn a remote player or an AI controls,
  or a networked pawn with no controller (a simulated proxy, a client's pawn before its controller replicates), is
  remembered and adopted when a local player possesses it (the game instance's controller-changed event, else the next
  tick); a remote player or an AI taking it over gives the cameras back. An adopted pawn that loses its controller
  keeps the camera. On a dedicated server `Adopt` adopts and remembers nothing and returns null; it also returns null
  while a pawn waits (`IsWaiting`). `IsAdopted` and `NumAdopted` count what is adopted now.
- The adopted actor's cameras are watched: a camera the game turns on meanwhile (`SetActive`: first or
  third person, a seat) is switched off again and follows the view; a mimic rig copies it instead of the old camera;
  it is logged once. `Release` turns on the camera the game turned on last instead of the original.
- A mimic starts from the view a local player saw only when the manager had this actor as its view target at the
  last tick, before it cached that view: on a respawn the cache still shows the previous pawn, so the camera is used.
- `Release(Actor)` reactivates exactly the cameras Adopt switched off, at the relative transforms they had, removes
  them as followers, destroys an added component and deactivates an authored one that was inactive before.
- `AdoptPlayers(Rig)` adopts every local player's pawn now and on every later tick, so respawns and possession
  changes stay adopted until `ReleaseAll`. The choice belongs to the game instance (`ULightCamsAdoptionTravel`): the
  next world after a map change adopts its players again. Pitch limits reach control rotation through
  `ULightCamsPitchModifier`.
- Each actor is in one state (`ELightCamsAdoptionState`): Waiting (for a local player), Adopted, or Suspended.
  `Suspend(Actor, By)` gives the actor its cameras back on behalf of By (a sequence that shows the pawn's own camera)
  and keeps possession and `AdoptPlayers` from adopting it; it is adopted again, restarted at its view, when the last
  suspender resumes (`Resume`) or is destroyed.
- When a world ends, an adopted actor that seamless travel moved into the next world keeps its adoption: the next
  world's subsystem takes over its row (and its camera watching). Everything else is released.
- Only the camera `AActor::CalcCamera` picks is swapped. A pawn overriding `CalcCamera`, a camera manager computing
  the view itself (`UpdateViewTarget`) and gameplay writing to the old camera (ortho width, FOV) keep doing so. An
  adopted actor that is a local player's view target while its component makes no view for 30 frames is reported
  once with a warning naming the camera manager.

## Level hints

`ALightCamsHint` is a level actor with a box (`Area`). `ULightCamsHintSubsystem` applies registered hints once per
frame to the LightCams camera of each local player controller (the active component on the camera manager's view
target, else on the pawn).

- Depth is the distance from the target's location to the nearest box face, positive inside. A hint applies once the
  target has been inside for `EnterDelay`, and lets go once it has been outside for `ExitDelay`.
- While it applies, the hint requests its camera rig's mode of `ModeTag` (`RequestModeByTag`) at `Priority` with itself as the requester (a rig without such a mode gets no request; while the target stays inside the hint asks again every frame, so a pawn spawned inside a hint, or a rig that arrives later, still gets the mode), and overrides each of its
  `Params` with itself as the source: `Value` at weight `clamp(Depth / BlendDistance)` (1 anywhere inside when
  `BlendDistance` is zero), at `Priority`, over gameplay's value or else `OutsideValue`. Letting go clears the request
  and the overrides; gameplay's own values were never touched.
- A camera no local player views any more, an unregistered hint and subsystem shutdown let go at once.
- Optional: `Attention` (an actor) starts `LookAtActor` on the camera when the hint applies; `bAnchorCamera` makes the hint's `CameraPoint` the anchor of its mode request (for `LookAt` modes): the mode keeps it while it blends out or is held after the hint let go, and overlapping hints keep their own points. A hint without a `ModeTag` lends the point to the component (`SetAnchor`) while it applies.
- Optional: `BlockParam` (a parameter tag) above 0.5 on the camera holds the hint off: the target counts as outside, so an applied hint lets go after `ExitDelay` and a held-off one does not apply.
- Overlapping hints request independently and the resolver decides; two hints overriding one parameter apply in
  priority order, the earlier applied one first at equal priority. Mode flicker is handled by the mode's
  `MinActiveTime`, border noise by the delays.

A view follower is a scene component the component moves to the base pose (not the presentation pose) after every
successful evaluation, so gameplay that reads a replaced camera (aim traces, attached lights) follows LightCams and
view kicks never move aim. `AddViewFollower` refuses the component itself and its attach parents.

## Diagnostics and performance

`stat LightCams` exposes Evaluate and Solve cycle rows plus live-mode, stage, query and due-probe counters. Insights CPU scopes are named `LightCams_Evaluate` and `LightCams_Solve`; state-arena allocation is under the `LightCams_State` LLM tag.

- `lightcams.Debug 0|1` draws one bounded component row in non-Shipping builds.
- `ShowDebug LightCams` (non-Shipping) lists for the HUD owner's view: rig (and a rejected configured one), view,
  desired and effective pitch limits, remaining hold, the live stack top-down with weight and contribution, requests
  in winning order, parameters, applied hints and counters. The plugin draws through the engine HUD debug delegate;
  it adds no UI module.
- `lightcams.DrawProbes 0|1` (non-Shipping) draws every camera sweep: green when free, red up to the blocking hit.
- `lightcams.LogCollision 0|1` (non-Shipping) logs one `LogLightCams` line per frame from every collision solver: target, unsteered view, look input, steering angles and sides, give-up, the unsteered ray, the shown hard and soft free shares, `BlockedPct` and its velocity, distance over arm length, unsteered free time and each probe's free share with the actor it hit.
- `lightcams.Dump` logs only `ULightCamsComponent` instances in the command world, with the same lines.
- `lightcams.Force <loaded object name or path>` requires exactly one loaded mode match and requests it at `MAX_int32` with the component as requester (dropped with a warning when it is not one of that component's rig modes); no argument clears that request. Force and screen debug are compiled out of Shipping.
- `lightcams.Adopt [rig object path or unique loaded name]` calls `AdoptPlayers` in the command world; `lightcams.Release` calls `ReleaseAll`. Both are compiled out of Shipping.
- `lightcams.Param <registered tag> <number>` forces the parameter on every component in the command world with an override at `MAX_int32` whose source is the component (over gameplay and hints); `lightcams.Param <tag>` takes it away. `lightcams.ViewKick <pitch> [yaw]`, `lightcams.FovPunch <degrees>`, `lightcams.Trauma <amount>` and `lightcams.TraumaAt <x> <y> <z> <amount> <inner> <outer>` call `AddViewKick`, `AddFovPunch` and `AddTrauma` on every component in the command world. Non-Shipping only. They make the host-driven inputs reachable from a console or an editor automation bridge.
- `lightcams.Event <registered tag> [amount] [pitch yaw roll]` sends a `FLightCamsEvent` to every component in the command world (`SendCameraEvent`).
- `ShowDebug LightCams` and `lightcams.Dump` print each parameter with who holds it: `param <tag> = <value> (base <v>; <source> <value> x<weight>)`.
- `LightCamsHost.Adoption` (opt-in filter) opens the host's game default map in PIE, or `-LightCamsHostMap=`, adopts the player pawn with `-LightCamsHostRig=` or the fallback, proves the view comes from LightCams and releases it.

Run `Tools/lc_test.sh LightCams.Perf`, then `Tools/lc_perf_compare.sh --update` to deliberately refresh the current host's baseline. `--strict` fails only a judged result more than 20% worse or an absolute ceiling violation. Capacity and arena growth ceilings are structural and remain zero; timings are recorded but CQTest never fails directly on timing. Baselines are host/config-specific by design; a missing current-host baseline exits 2. Manual Unreal Insights capture is not yet captured.

Baselines live in `Fixtures/perf/baseline-<hostname>.json`, one per machine. The committed reference, `Fixtures/perf/reference-linux.json` (Linux, Development build; compare with `--baseline Fixtures/perf/reference-linux.json`): Evaluate 6.6419 cycles/frame, Churn 11.567 cycles/frame, Fleet 2.886 (8) / 2.556125 (64) cycles per runtime-frame.
