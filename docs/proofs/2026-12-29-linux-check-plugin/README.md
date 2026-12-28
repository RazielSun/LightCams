# 0.7.0 builds and passes every spec on its own, on UE 5.9.0 and 5.8.4; the quick start runs on 5.9.0

Date: 2026-12-29
Machine: AMD Ryzen 7 8845HS, Linux 7.0, UE 5.9.0 and 5.8.4 (each with its bundled clang toolchain), python3
Commit: the 0.7.0 export in this repository's working tree, before it was committed

## Command

From the root of this repository, once per engine, one after the other (two UnrealBuildTool runs at once collide on
their shared log file), each with a work folder of its own:

```bash
python3 Tools/check_plugin.py --engine <engine root> --work <work>
```

Then, in the 5.9.0 work project (which holds only this plugin and an empty game module):

1. The engine's `PythonScriptPlugin` and `EditorScriptingUtilities` enabled in `PluginCheck.uproject`, and
   `docs/getting-started.md` setup 2:

   ```bash
   UnrealEditor-Cmd <work>/PluginCheck.uproject -run=pythonscript -script="<work>/Plugins/LightCams/Tools/lib/lc_make_rig.py <work>/Plugins/LightCams/Examples/third_person.json" -unattended -nullrhi
   ```

2. Quick start steps 1, 2 and 4 headless, on the engine's default map with its `DefaultPawn`:

   ```bash
   UnrealEditor-Cmd <work>/PluginCheck.uproject -game -nullrhi -unattended -ExecCmds="lightcams.Adopt, lightcams.Dump, lightcams.Release, lightcams.Adopt /Game/LightCams/ThirdPerson/DA_TP_Rig.DA_TP_Rig, lightcams.Dump, quit"
   ```

3. The C++ of `docs/getting-started.md` setup 3 (a character with a `ULightCamsComponent`, a rig built with
   `LightCamsPresets::Orbit`, `Collision`, `Additives`, an aim mode in `Modes`, `RequestModeByTag`, `ClearRequest`) and
   the README's `AdoptPlayers` line, in a file of the game module with `LightCams` and `GameplayTags` added to its
   `Build.cs`; the editor target built.

## Result

- On both engines: `ok build: PluginCheckEditor Linux Development, PluginCheck Linux Development, PluginCheck Linux
  Shipping`, then `ok tests [LightCams.]: 314 of 314 passed, exit 0`.
- `lc_make_rig.py`: `saved` for `DA_TP_Explore`, `DA_TP_Aim`, `DA_TP_Level`, `DA_TP_Rig`, then
  `4 asset(s), 0 failure(s)`; exit 0. The rig validated (the script refuses an invalid one).
- Headless game: `lightcams.Adopt: 1 actor(s), rig None.` with `rig=LightCamsBuiltInFallbackRig` (the `DefaultPawn`
  has no camera to copy), `lightcams.Release: done.`, then `lightcams.Adopt: 1 actor(s), rig DA_TP_Rig.`; exit 0.
- The setup 3 C++ compiled and linked (`Result: Succeeded`).

## Not shown

- Win64 and Mac: neither was built for 0.7.0.
- No frame was evaluated in the headless game run: the commands ran in one frame and quit, so `lightcams.Dump`
  shows `eval=0`. The camera's behaviour is what the 314 specs cover; nobody looked at a picture.
- `ShowDebug LightCams` (a HUD, nothing to see with `-nullrhi`), `lightcams.DrawProbes`, and copying a pawn's own
  camera (the default pawn has none; the specs `LightCams.Adoption` and `LightCams.Presets` cover the mimic).
- The setup 3 character was compiled, not spawned; `ALightCamsHint` (setup 4) was not placed in a level here.
- `RunUAT BuildPlugin -StrictIncludes` was not run for this release.
