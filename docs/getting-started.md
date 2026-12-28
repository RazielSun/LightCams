# Getting started

Five setups, from "see it in a minute" to "a camera of your own". Each one names the API it uses; the behaviour behind
it is in [contract.md](contract.md), and what a game must know beyond these (aim, cutscenes, travel) is in
[integration.md](integration.md).

| You want | Setup |
|---|---|
| To see LightCams on the pawn you already have, without code | [1. Adopt from the console](#1-adopt-from-the-console) |
| A third-person camera with an aim mode, from data | [2. A rig from the example](#2-a-rig-from-the-example) |
| Your own pawn to own its camera in C++ | [3. A component on your pawn](#3-a-component-on-your-pawn) |
| A camera placed in the level that frames the player | [4. A level camera](#4-a-level-camera) |
| A behaviour no shipped stage has | [5. A stage of your own](#5-a-stage-of-your-own) |

## 1. Adopt from the console

With the plugin enabled, start the game (PIE or standalone, any build but Shipping) and open the console:

```text
lightcams.Adopt
ShowDebug LightCams
```

`lightcams.Adopt` puts a LightCams component on every local player's pawn and switches the pawn's own camera off.
With no rig named it copies that camera (arm length, socket, lens: `LightCamsPresets::MimicCamera`), so the picture
should not jump. `ShowDebug LightCams` shows the rig, the live stack with weights, requests and parameters.
`lightcams.Release` gives the pawn its camera back. A pawn without a camera of its own (the engine's `DefaultPawn`)
gets the built-in fallback: a 400 cm orbit with collision.

In code the same is `ULightCamsAdoptionSubsystem` (a world subsystem):

```cpp
#include "LightCamsAdoption.h"

// Once the world has begun play, e.g. in your game mode's BeginPlay. Null rig: mimic each pawn's camera.
GetWorld()->GetSubsystem<ULightCamsAdoptionSubsystem>()->AdoptPlayers(Rig);
```

`AdoptPlayers` follows respawns and possession, and the next world after a map change, until `ReleaseAll`.

## 2. A rig from the example

[Examples/third_person.json](../Examples/third_person.json) describes three modes and one rig:

- `DA_TP_Explore` (`LightCams.Mode.Explore`): an orbit whose arm grows with pitch, a shoulder offset, lag;
- `DA_TP_Aim` (`LightCams.Mode.Aim`): a short arm over the shoulder at FOV 65;
- `DA_TP_Level` (`LightCams.Mode.Fixed`): a camera at a hint's camera point that turns toward the player;
- `DA_TP_Rig`: Explore by default, collision with steering and a spring, kick, FOV punch and shake additives, and
  transitions (Explore and Aim blend through the aim point, so the screen centre travels straight).

Make the assets with the editor's Python (enable the engine's **Python Editor Script Plugin** and **Editor Scripting Utilities** in your project first; LightCams itself needs neither):

```bash
UnrealEditor-Cmd <your.uproject> -run=pythonscript -script="<project>/Plugins/LightCams/Tools/lib/lc_make_rig.py <project>/Plugins/LightCams/Examples/third_person.json"
```

On Windows it is `UnrealEditor-Cmd.exe`. The script prints `lc_make_rig: saved ...` per asset and
`4 asset(s), 0 failure(s)`, and writes them to `/Game/LightCams/ThirdPerson`. Running it again refreshes them in place.
Copy the JSON to change numbers; the format is at the top of `lc_make_rig.py`. Then use the rig:

```text
lightcams.Adopt /Game/LightCams/ThirdPerson/DA_TP_Rig.DA_TP_Rig
```

or pass it to `AdoptPlayers`, or set it on a component (setup 3). Switch to aim from gameplay:

```cpp
Camera->RequestModeByTag(this, FGameplayTag::RequestGameplayTag("LightCams.Mode.Aim"), 10);  // aim pressed
Camera->ClearRequest(this);                                                                    // aim released
```

`Camera` is the pawn's `ULightCamsComponent` (adoption returns it; `ULightCamsComponent::FindForPlayer(Controller)`
finds it). The highest priority wins; with no request the rig's default mode runs.

## 3. A component on your pawn

A pawn that owns its camera adds the component and uses LightCams' camera manager. In the module's `Build.cs`:

```csharp
PublicDependencyModuleNames.AddRange(new string[] { "LightCams", "GameplayTags" });
```

```cpp
// MyCharacter.h
UPROPERTY(VisibleAnywhere) TObjectPtr<class ULightCamsComponent> Camera;

// MyCharacter.cpp
#include "LightCamsComponent.h"

AMyCharacter::AMyCharacter()
{
	Camera = CreateDefaultSubobject<ULightCamsComponent>(TEXT("Camera"));
	Camera->SetupAttachment(RootComponent);
}
```

Set **Configured Rig** on the component in the pawn's Blueprint (or `SetDefaultRig` in the constructor from a rig you
load), and set `PlayerCameraManagerClass` to `ALightCamsPlayerCameraManager` in your player controller. Without a rig
the component runs the built-in fallback. Remove the spring arm and camera component the pawn had; LightCams does the
arm and its collision itself.

Rigs can also be built in C++ with the presets in `LightCamsBuild.h`:

```cpp
#include "LightCamsAssets.h"
#include "LightCamsBuild.h"

ULightCamsModeAsset* Explore = NewObject<ULightCamsModeAsset>(this);
FLightCamsOrbitPreset Orbit;
Orbit.Distance = 350.0f;
Orbit.Shoulder = 45.0f;
LightCamsPresets::Orbit(*Explore, Orbit);
Explore->ModeTag = FGameplayTag::RequestGameplayTag("LightCams.Mode.Explore");

ULightCamsModeAsset* Aim = NewObject<ULightCamsModeAsset>(this);
Orbit.Distance = 160.0f;
Orbit.FOV = 65.0f;
LightCamsPresets::Orbit(*Aim, Orbit);
Aim->ModeTag = FGameplayTag::RequestGameplayTag("LightCams.Mode.Aim");

ULightCamsRigAsset* Rig = NewObject<ULightCamsRigAsset>(this);
Rig->DefaultMode = Explore;
Rig->Modes.Add(Aim);  // a camera runs only its rig's modes: the default, Modes, transition rows
LightCamsPresets::Collision(*Rig);
LightCamsPresets::Additives(*Rig);
Camera->SetRig(Rig);
```

The camera manager matters for two things: mode pitch limits and recentering reach control rotation, and
`GetPlayerViewPoint` returns the base pose without kicks and shakes. Under another camera manager LightCams adds a
`ULightCamsPitchModifier` itself, and aim code reads `ULightCamsComponent::GetAimViewPoint`
([integration.md](integration.md#aim-read-getaimviewpoint-not-the-camera-manager)).

## 4. A level camera

Place an `ALightCamsHint` in the level, size its box, set **Mode Tag** to `LightCams.Mode.Fixed` and turn on
**Anchor Camera**; move its **Camera Point** where the camera should stand. While a local player's pawn is inside, the
hint asks that player's camera for its rig's mode with that tag, and the camera blends to the point and looks at the
player (`DA_TP_Level` in the example; `FollowWeight` below 1 keeps some of the player's own view direction). A rig
without a mode of that tag gets no request. Hints can also write parameters by depth (`Params`), call attention to an
actor, and wait before they apply (`EnterDelay`, `ExitDelay`).

## 5. A stage of your own

A stage is a `USTRUCT` deriving from `FLightCamsStage` (`LightCamsNodes.h`) with a state struct if it keeps anything
between frames. It reads the pose so far and the target description from the context and writes the pose. Shipped
stages in `LightCamsStages.h` are the examples; `Private/Stages/` holds their code. Add it to a mode in the Details
panel (the stage list offers every `FLightCamsStage` type) or with `ULightCamsScriptLibrary`. Test it the way the
plugin does, with numbers and no world: see the specs under `Source/LightCamsTests/Specs/Stages/`.

## When it does not look right

| You see | Look at |
|---|---|
| The fallback orbit instead of your rig | the log: an invalid rig or mode is reported once (`LogLightCams`); `ShowDebug LightCams` shows the rig in use |
| `RequestModeByTag` does nothing | the rig must hold a mode with that tag (default, `Modes`, or a transition row); the log warns once |
| Recoil moves the bullets | aim code under a non-LightCams camera manager must read `GetAimViewPoint` |
| The camera pops through a wall | `lightcams.DrawProbes 1` draws every sweep; `lightcams.LogCollision 1` logs them |
| Pitch limits of a mode are ignored | another camera manager that overrides `ProcessViewRotation` without calling the base |
