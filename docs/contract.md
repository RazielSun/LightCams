# LightCams behavior contract

Authoritative, game-neutral description of LightCams behavior. Implement from this document and the tests.

## Resolver

- Reject invalid requester or mode without altering an existing row.
- One requester owns at most one row; repeat requests replace it and receive a new monotonically increasing serial.
- Highest priority wins; newest serial breaks ties.
- Prune invalid weak requesters on request mutation and resolution.
- No request selects `Rig.DefaultMode`.
- Missing/invalid rig or default selects a component-owned built-in fallback: target pivot, flat `(-400,0,0)` orbit, FOV 90, ±89 pitch and default collision. Log once per component/configuration failure, not once per frame.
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

Blend bottom-up. Location, Pivot and FOV use linear interpolation. Rotation uses per-axis shortest delta: normalize `(B-A)`, then add weighted delta to A. The result is therefore not a shortest-arc quaternion blend around ±180; this is intentional.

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

## Base pose and additives

`BasePose` is the post-collision pose before LightCams additives and engine shakes. `HasBasePose` becomes true only after successful evaluation and resets on rig replacement/end play. `TryGetBasePose(OutPose)` is the safe public seam; no caller keeps a reference across evaluation or rig replacement.

ViewKick and FovPunch modify only final presentation. They never modify control rotation or BasePose. The plugin provides and tests the APIs; hosts decide when to call them.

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
| Pivot | Set pose Pivot and Location from target eye pivot or authored socket; rotation reads control rotation and clamps pitch. Invalid socket logs once and falls back to eye pivot. |
| CrouchOffset | Blend accepted crouch eye-height delta at multiplier 5 and apply it to Pivot and Location. State is per mode. |
| OrbitByPitch | Evaluate X/Y/Z `FRuntimeFloatCurve` by view pitch in pivot-rotation space. `bOffsetArmFromCapsuleCenter` subtracts the target CDO base-eye height from the arm endpoint only; it does not move the lag pivot. |
| Shoulder | Add local lateral offset times the `LightCams.Param.Shoulder` parameter. The host smooths the value. |
| PivotDamping | Rebuild the fully authored arm around a motion-integrated damped Pivot. Supports location/rotation damping, max distance and hand-over. Math is written from this contract and pinned by tests. |
| Lens | Set FOV. |
| Collision solver | Operate once on the blended pose using the contract below. |
| ViewKick | Critically damped view-only rotational impulse. |
| FovPunch | Curve-shaped view-only FOV impulse. |

This order is load-bearing: damping must see the complete orbit and shoulder arm, while capsule-height compensation must affect only the arm endpoint to keep moving and crouching behavior stable.

## Collision contract

- Collision runs once after pose blending.
- Safe location is recomputed from the target primitive/capsule and blended view line using the accepted closest-point/capsule-axis rule. Missing target/root collision skips solving and logs once.
- Main ray is always enabled. Validation rejects collision config without it.
- Every due ray makes one `SweepMultiByChannel` call on `ECC_Camera`.
- Filter the view target, every `APawn`, and actors tagged `IgnoreCameraCollision`; choose nearest remaining blocking hit. Ignored hits cannot hide geometry behind them.
- Front-side `CameraBlockingVolume` handling is covered by a dedicated test; a host export must either keep it or fail rather than silently omit it.
- Main ray determines hard push-in. It snaps inward to prevent clipping.
- Predictive probes use authored yaw/pitch, radius, weight and frame interval. Probe state belongs to the rig runtime. A due probe may request soft push-in; pull-out interpolates over 0.15 s. Default soft push-in is 0.1 s.
- Blocked percentage initializes to 1.0 and survives mode changes because solver state is rig-level.
- Degenerate rays and non-finite inputs return the unsolved pose with a rate-limited warning.

The structural count is one main scene query per collision-enabled frame plus one query for each due probe. A multi-hit query still counts as one query.

## Parameters

`FLightCamsParams` stores at most 16 tagged floats inline. Native plugin tags include:

- `LightCams.Param.Shoulder`
- `LightCams.Param.AimAlpha`

`SetParam` overwrites existing keys. A new seventeenth key is rejected with one warning and leaves the table unchanged. Non-finite values are rejected. Reads return caller-provided defaults. Parameters reset on EndPlay, not on mode changes.

## Frame order and lifecycle

Each camera evaluation resolves and prunes requests, pushes a changed winner, evaluates the live stack bottom-up, blends it, then runs rig solvers once. The collision solver is therefore post-blend. The resulting pose becomes `BasePose`; additives then produce the final camera pose. The component writes its transform and `FMinimalViewInfo` but never control rotation.

`OnRegister` creates the component-owned fallback and installs its rig when no valid configured rig exists. `SetRig` clears mode and rig arenas, live stack and base pose, preserves requester rows and parameters, and rebuilds state before the next winner is evaluated. `EndPlay` destroys runtime state once and drops requests, parameters and the world sweeper.

Mode layouts map every authored config index to either an aligned state-arena slot or `INDEX_NONE` for a stateless config. Rig layouts do the same independently for solvers and additives. A warmed mode never allocates from LightCams during evaluation.

Pivot damping integrates the pivot with the authored exponential damping step and rebuilds the arm from that pivot; rotation damping uses the corresponding quaternion step. Collision's hard ray snaps inward. Its soft probes blend inward over `BlendInTime` and pull out over `BlendOutTime`; default authored values are 0.1 s and 0.15 s. Pitch limits advance before `APlayerCameraManager::ProcessViewRotation`, at the rig's provisional `180°/s`, and the Pivot stage uses the current effective values.

## Diagnostics and performance

`stat LightCams` exposes Evaluate and Solve cycle rows plus live-mode, stage, query and due-probe counters. Insights CPU scopes are named `LightCams_Evaluate` and `LightCams_Solve`; state-arena allocation is under the `LightCams_State` LLM tag.

- `lightcams.Debug 0|1` draws one bounded component row in non-Shipping builds.
- `lightcams.Dump` logs only `ULightCamsComponent` instances in the command world.
- `lightcams.Force <loaded object name or path>` requires exactly one loaded mode match and requests it at `MAX_int32` with the component as requester; no argument clears that request. Force and screen debug are compiled out of Shipping.

Run `Tools/lc_test.sh LightCams.Perf`, then `Tools/lc_perf_compare.sh --update` to deliberately refresh the current host's baseline. `--strict` fails only a judged result more than 20% worse or an absolute ceiling violation. Capacity and arena growth ceilings are structural and remain zero; timings are recorded but CQTest never fails directly on timing. Baselines are host/config-specific by design; a missing current-host baseline exits 2. Manual Unreal Insights capture is not yet captured.

Baselines live in `Fixtures/perf/baseline-<hostname>.json`. The committed one, `baseline-rzsmf-mini-ubnt.json` (Development build): Evaluate 6.6419 cycles/frame, Churn 11.567 cycles/frame, Fleet 2.886 (8) / 2.556125 (64) cycles per runtime-frame.
