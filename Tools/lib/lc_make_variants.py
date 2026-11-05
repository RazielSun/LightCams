# Editor Python: make LightCams variants of a host's pawn, player controller and game mode Blueprints, so a level
# switches to LightCams by its GameMode override (or `?game=` in the URL) and nothing of the host is edited.
#
#   UnrealEditor-Cmd <project> -run=pythonscript -script="<plugin>/Tools/lib/lc_make_variants.py <spec.json>"
#
# spec.json: {"variants": [{"out": "/Game/LightCams/X", "character": "/Game/.../BP_Char", "parent": "/Script/Mod.Class",
#   "controller": "/Game/.../BP_PC", "game_mode": "/Game/.../BP_GM", "respawn_property": "character_class"}]}
# Every key but "out" and "character" is optional. Duplicates are named <source>_LC and refreshed when they exist:
# the pawn is reparented to "parent", the controller gets ALightCamsPlayerCameraManager (and, with respawn_property,
# respawns the LC pawn), the game mode spawns both. Exit code 1 when any variant failed.
import json
import sys

import unreal

# No unreal type is kept in a module global: on UE 5.6/5.7 such references crashed Python's shutdown after the script.


def duplicate(source, out):
    target = f"{out}/{source.rsplit('/', 1)[1]}_LC"
    if not unreal.EditorAssetLibrary.does_asset_exist(target) and not unreal.EditorAssetLibrary.duplicate_asset(source, target):
        raise RuntimeError(f"cannot duplicate {source} to {target}")
    asset = unreal.EditorAssetLibrary.load_asset(target)
    if not isinstance(asset, unreal.Blueprint):
        raise RuntimeError(f"{target} is not a Blueprint")
    return asset


def defaults(blueprint):
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    return unreal.get_default_object(blueprint.generated_class())


def make(variant, manager):
    out = variant["out"]
    made = []
    pawn = duplicate(variant["character"], out)
    if variant.get("parent"):
        parent = unreal.load_class(None, variant["parent"])
        if not parent:
            raise RuntimeError(f"no class {variant['parent']}; build the project first")
        unreal.BlueprintEditorLibrary.reparent_blueprint(pawn, parent)
    unreal.BlueprintEditorLibrary.compile_blueprint(pawn)
    made.append(pawn)
    controller = None
    if variant.get("controller"):
        controller = duplicate(variant["controller"], out)
        values = defaults(controller)
        values.set_editor_property("player_camera_manager_class", manager)
        if variant.get("respawn_property"):
            values.set_editor_property(variant["respawn_property"], pawn.generated_class())
        made.append(controller)
    if variant.get("game_mode"):
        mode = duplicate(variant["game_mode"], out)
        values = defaults(mode)
        values.set_editor_property("default_pawn_class", pawn.generated_class())
        if controller:
            values.set_editor_property("player_controller_class", controller.generated_class())
        made.append(mode)
    for asset in made:
        if not unreal.EditorAssetLibrary.save_loaded_asset(asset, only_if_is_dirty=False):
            raise RuntimeError(f"cannot save {asset.get_path_name()}")
        print(f"lc_make_variants: saved {asset.get_path_name()}")


def main():
    with open(sys.argv[1], encoding="utf-8") as handle:
        spec = json.load(handle)
    manager = unreal.load_class(None, "/Script/LightCams.LightCamsPlayerCameraManager")
    failed = 0
    for variant in spec["variants"]:
        try:
            make(variant, manager)
        except Exception as error:  # report every variant, then fail the run
            unreal.log_error(f"lc_make_variants: {variant.get('character')}: {error}")
            failed += 1
    print(f"lc_make_variants: {len(spec['variants']) - failed} ok, {failed} failed")
    if failed:
        raise SystemExit(1)


main()
