# Integrating LightCams into a game

What a host project has to know beyond `Adopt`. Each section names the API and the spec that pins it. The behaviour
itself is in [contract.md](contract.md).

## Aim: read `GetAimViewPoint`, not the camera manager

LightCams splits its view in two:

- the **base pose**: where the camera is (orbit, lag, collision);
- the **presentation**: what additives put on top of it (view kicks, trauma shakes, FOV punches).

The player sees both. Gameplay must aim from the base pose only, otherwise recoil and shakes move the bullets.

| Camera manager | `APlayerController::GetPlayerViewPoint` (AI sight, most weapon code) | What aim code does |
|---|---|---|
| `ALightCamsPlayerCameraManager` | the base pose: `GetCameraViewPoint` takes the additives out | nothing |
| the engine's, a template's (`FirstPersonGame`, `ThirdPersonGame`), Lyra's | the view **with** kicks and shakes | reads `ULightCamsComponent::GetAimViewPoint` |

```cpp
// Where a weapon traces from, whatever the camera manager.
bool GetAim(const APlayerController& Controller, FVector& OutLocation, FRotator& OutRotation)
{
	if (const ULightCamsComponent* Camera = ULightCamsComponent::FindForPlayer(&Controller))
	{
		if (Camera->GetAimViewPoint(OutLocation, OutRotation)) { return true; }
	}
	Controller.GetPlayerViewPoint(OutLocation, OutRotation);
	return true;
}
```

- An adopted pawn's replaced camera follows the base pose (it is a view follower). Weapon code that traces from that
  camera component, as the First Person template does, is already right.
- Lyra: `ULyraGameplayAbility_RangedWeapon::GetTargetingTransform` uses `GetPlayerViewPoint` under the Lyra camera
  manager, so its traces carry the kicks. Replace that call with the helper above (or give the hero
  `ALightCamsPlayerCameraManager`). LightCams does not patch Lyra: see AGENTS.md (provenance).
- Specs: `LightCams.Robustness...TheManagersAimViewPointLeavesOutKicks`,
  `ThirdPersonGame.LightCams...CombatHitShakesTheViewButNotTheAim`,
  `FirstPersonGame.LightCams...ShooterRecoilKicksTheViewButNotTheAim`.

## Cutscenes and sequences

- **A sequence that cuts to its own camera** (a `CineCameraActor`; camera cut track, `SetViewTargetWithBlend`): do
  nothing. The pawn is not the view target meanwhile, so LightCams makes no view, sweeps nothing and leaves the pitch
  limits to the game. When the view comes back, the camera restarts at its view: no flight from where it was before
  the cut. Specs: `LightCams.Adoption.Lifecycle...ASequenceCameraHasTheScreenAndTheViewComesBackFresh`,
  `ThirdPersonGame.LightCams...ASequenceCameraTakesTheScreenAndTheViewComesBack`.
- **A sequence that shows the pawn's own camera** (camera cut bound to the pawn, a shot "through the hero's eyes"):
  the adopted LightCams component would answer for the pawn. Suspend the adoption for the length of the shot:

  ```cpp
  Adoption->Suspend(Pawn, SequencePlayer);   // the pawn's own cameras are back, nothing turns them off
  // ... the sequence plays ...
  Adoption->Resume(Pawn, SequencePlayer);    // LightCams again, restarted at its view
  ```

  Several systems may suspend one pawn; it adopts again when the last one resumes or is destroyed. Possession changes
  and `AdoptPlayers` leave a suspended pawn alone. A staging bridge (DirectorLab `camera: sequence`) calls these.
  Spec: `LightCams.Adoption.Lifecycle...ASuspendedPawnShowsItsOwnCameraUntilTheLastResume`.
- Split screen: a cutscene shown to one player only leaves the other players' LightCams cameras running.

## Level cameras (hints with a camera point)

`ALightCamsHint` with a `Mode` built by `LightCamsPresets::Fixed` (Pivot, LookAt, Lens; `bSolvers` off) and
`bAnchorCamera` places the camera at the hint's `CameraPoint`. The point travels with the hint's mode request
(`RequestMode(Requester, Mode, Priority, Anchor)`): the mode keeps it while it blends out after the player left and
while its `MinActiveTime` holds it, and overlapping hints each keep their own point. Gameplay that places a camera
itself does the same with `RequestMode(..., Anchor)`. Two hints that share one mode asset but have different points
switch points without a blend: give each its own mode for a blend. Specs: `LightCams.Hint...` (LCR-1).

## Players, worlds and travel

- Cameras are for the players on this machine: a pawn is adopted only while a controller with a `ULocalPlayer`
  possesses it (and, in single player, while nobody does yet). The same rule holds on every engine version.
- `AdoptPlayers(Rig)` is the game instance's choice: after `OpenLevel` or a seamless travel the next world adopts its
  local players again, until `ReleaseAll`. An adopted actor that seamless travel carries along keeps its adoption.
  Specs: `LightCams.Adoption.Lifecycle...AdoptingPlayersOutlivesTheWorld`, `...AnActorThatTravelsKeepsItsAdoption`.
- Hosts that adopt in `BeginPlay` (the `*_LC` pawns of the sample hosts) need none of this.

## Editor

The editor's camera preview of a placed pawn and thumbnails ask the component for its view. Outside a game world
LightCams answers with the authored camera and changes nothing on the instance in the level.
Spec: `LightCams.Component.EditorWorld`.

## VR

Not supported yet. `UCameraComponent::GetCameraView` applies the HMD pose (`bLockToHmd`) to the component, and
LightCams then writes its own pose over it, so head tracking is lost. The plan: LightCams overrides
`UCameraComponent::HandleXRCamera`, keeps the HMD's relative pose, and after its evaluation places the camera at
`HmdRelative * LightCamsPose`, with the late update set up against the LightCams pose as the tracking origin. It needs
a headset to verify, so it is not in this release.

## Host specs and AniMantis

The host specs (`<Host>.LightCams.*`, `LightCamsHost.*`) pin which animation the characters run on: AniMantis does
not auto-adopt them unless the run passes `-LightCamsHostAniMantis` (`LightCamsHostMode.h`). A regression in one
plugin therefore cannot turn the other's specs red or green.
