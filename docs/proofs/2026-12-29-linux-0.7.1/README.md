# 0.7.1 builds and passes every spec on its own, on UE 5.9.0 (also strict includes) and 5.8.4

Date: 2026-12-29
Machine: AMD Ryzen 7 8845HS, Linux 7.0, UE 5.9.0 and 5.8.4 (each with its bundled clang toolchain), python3
Commit: the 0.7.1 plugin in the working tree of the repository it is developed in, before it was committed

## Command

From the root of this repository, once per engine, one after the other, each with a work folder of its own:

```bash
python3 Tools/check_plugin.py --engine <5.9.0 root> --strict --work <work59>
python3 Tools/check_plugin.py --engine <5.8.4 root> --work <work58>
```

The throwaway project holds only this plugin and an empty game module; its `.uproject` enables no other plugin, and the
descriptor no longer enables `CQTest`.

## Result

- 5.9.0: `ok build: PluginCheckEditor Linux Development, PluginCheck Linux Development, PluginCheck Linux Shipping`,
  `ok tests [LightCams.]: 320 of 320 passed (1 of them skipped themselves), exit 0`,
  `ok strict LightCams: BuildPlugin -StrictIncludes Linux`; exit 0.
- 5.8.4: the same build line and `ok tests [LightCams.]: 320 of 320 passed (1 of them skipped themselves), exit 0`;
  exit 0. `--strict` was not run on 5.8.4.
- The one self-skip on both: `LightCams.Net.Lifecycle...ARespawnedPawnIsMimickedFromItsOwnCamera` ("DefaultPawn_2 has
  no active camera: respawn probe skipped on this host"), as for 0.7.0: the empty project's default pawn has no camera.
- The six specs added for 0.7.1 failed against the 0.7.0 sources and pass on 0.7.1 (run in the host project, which
  builds the same sources): `LightCams.Robustness...ThePictureUnderTheManagerCarriesTheKicksItsAimLeavesOut`,
  `LightCams.Collision...ARootWithItsCollisionOffStillStopsTheCamera`, `...TheArmModelAlsoCastsPastARootWithItsCollisionOff`,
  `...AFrameThatCannotSolveReturnsThePoseUnsteered`, `LightCams.Hint...AHintAppliedBeforeTheRigHasItsModeRequestsItOnceTheRigDoes`,
  `LightCams.Perf.WarmAllocationsWithManyModes`.

## A rendered frame

In the host project (a third-person game whose camera manager derives from `ALightCamsPlayerCameraManager`), offscreen
game runs at 1280x720 of the same map and pose, 60 frames each, `lightcams.Trauma 1` sent every 0.1 s from 0.2 s on:

- with `lightcams.Param LightCams.Param.ShakeScale 0` (trauma sent, shake scaled to nothing) against no trauma at
  all: the wall top within 1-2 px (frame-to-frame noise between runs);
- with the shake against `ShakeScale 0`: the wall top 4-5 px higher across the width, unevenly (a roll), and the
  edges blurred by the camera's motion. Before 0.7.1 the trauma shake did not reach the picture under this manager.
- The host's own picture-only offset through `GetPresentationOffset` (a 250 cm debug pull-back) shows in the frame
  while its aim keeps the normal view point.

## Not shown

- Win64 and Mac: neither was built for 0.7.1.
- No frame of the 0.7.0 build was rendered for comparison; the "before" is the failing spec, not a picture.
- The view kick in a rendered frame (the shake is the same path); FOV punches always showed.
- A cooked or packaged game; `Config/Tags` staging in a package is still unproven.
