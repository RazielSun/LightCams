# Editor Python: make LightCams mode and rig assets from a JSON spec with ULightCamsScriptLibrary, without C++.
#
#   UnrealEditor-Cmd <project> -run=pythonscript -script="<plugin>/Tools/lib/lc_make_rig.py <spec.json>"
#
# spec.json:
# {"out": "/Game/LightCams/X",
#  "modes": [{"name": "DA_X_Explore", "preset": "orbit|head|overhead", "tag": "LightCams.Mode.Explore",
#             "params": {"distance": 300, "shoulder": 50, "fov": 80, ...},          # preset struct fields, snake_case;
#                        nested structs as objects: "recenter": {"enabled": true, "target": "VELOCITY", "delay": 1.5}
#             "mode": {"blend_in": 0.25, "blend_function": "EASE_OUT", "pitch_min": -70, "pitch_max": 70}}],
#  "rigs": [{"name": "DA_X_Rig", "default": "DA_X_Explore", "collision": true, "additives": true,
#            "collision_feel": {"steer_yaw": 25, "steer_pitch": 10, "spring": 12},
#            "transitions": [{"from": "DA_X_Aim", "to": "DA_X_Explore", "time": 0.3, "function": "EASE_OUT",
#                             "space": "AIM_POINT"}]}]}
# Presets: orbit, head, overhead, fixed (a camera at the hint's camera point). "mode" sets mode properties the same
# way as "params" (numbers, enum names in upper case, nested objects).
# A "from" of null is the wildcard row. Existing assets are refreshed in place. Exit code 1 when any asset fails.
import json
import sys

import unreal

# No unreal type or function is kept in a module global: on UE 5.6/5.7 such references crashed the editor while
# Python shut down after the script (access violation in python311.dll), after every asset had been saved.


def presets():
    lib = unreal.LightCamsScriptLibrary
    return {
        "orbit": (unreal.LightCamsOrbitPreset, lib.make_orbit_mode),
        "head": (unreal.LightCamsHeadPreset, lib.make_head_mode),
        "overhead": (unreal.LightCamsOverheadPreset, lib.make_overhead_mode),
        "fixed": (unreal.LightCamsFixedPreset, lib.make_fixed_mode),
    }


def say(message):
    unreal.log_warning("lc_make_rig: " + message)


def asset(out, name, cls):
    path = f"{out}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        return unreal.EditorAssetLibrary.load_asset(path)
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", cls)
    created = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, out, cls, factory)
    if not created:
        raise RuntimeError(f"cannot create {path}")
    return created


def value(field, raw, current=None):
    # A dict fills the struct the field already holds (e.g. "recenter": {"enabled": true, "delay": 1.5}); an
    # upper-case string names an enum value of the field's current type.
    if isinstance(raw, dict) and current is not None:
        for key, item in raw.items():
            current.set_editor_property(key, value(key, item, current.get_editor_property(key)))
        return current
    if isinstance(raw, str) and current is not None and raw.isupper():
        return getattr(type(current), raw)
    if isinstance(raw, list) and raw and all(isinstance(item, list) and len(item) == 2 for item in raw):
        return [unreal.Vector2D(x, y) for x, y in raw]
    if isinstance(raw, list) and len(raw) == 3 and field in ("rotation",):
        return unreal.Rotator(roll=raw[2], pitch=raw[0], yaw=raw[1])
    if isinstance(raw, list) and len(raw) == 3:
        return unreal.Vector(*raw)
    return raw


def make_mode(out, spec):
    mode = asset(out, spec["name"], unreal.LightCamsModeAsset)
    preset_type, build = presets()[spec["preset"]]
    preset = preset_type()
    for field, raw in spec.get("params", {}).items():
        preset.set_editor_property(field, value(field, raw, preset.get_editor_property(field)))
    build(mode, preset)
    tag = unreal.GameplayTag()
    if spec.get("tag"):
        tag.import_text(f'(TagName="{spec["tag"]}")')
    mode.set_editor_property("mode_tag", tag)
    for field, raw in spec.get("mode", {}).items():
        mode.set_editor_property(field, value(field, raw, mode.get_editor_property(field)))
    problem = unreal.LightCamsScriptLibrary.validate_mode(mode, True)
    if problem:
        raise RuntimeError(f"{spec['name']}: {problem}")
    return mode


def make_rig(out, spec, modes):
    rig = asset(out, spec["name"], unreal.LightCamsRigAsset)
    rig.set_editor_property("transitions", [])
    lib = unreal.LightCamsScriptLibrary
    lib.setup_rig(rig, modes[spec["default"]], spec.get("collision", False), spec.get("additives", False))
    feel = spec.get("collision_feel")
    if feel and not lib.set_collision_feel(rig, feel.get("steer_yaw", 0), feel.get("steer_pitch", 0), feel.get("spring", 0)):
        raise RuntimeError(f"{spec['name']}: collision_feel needs \"collision\": true")
    for row in spec.get("transitions", []):
        function = getattr(unreal.LightCamsBlendFunction, row.get("function", "EASE_IN_OUT"))
        space = getattr(unreal.LightCamsBlendSpace, row.get("space", "LINEAR"))
        lib.set_transition(rig, modes.get(row.get("from")), modes[row["to"]], row.get("time", 0.25), function, space)
    problem = lib.validate_rig(rig, True)
    if problem:
        raise RuntimeError(f"{spec['name']}: {problem}")
    return rig


def main():
    with open(sys.argv[1], encoding="utf-8") as handle:
        spec = json.load(handle)
    out = spec["out"]
    made, failed, modes = [], 0, {}
    for entry in spec.get("modes", []):
        try:
            modes[entry["name"]] = make_mode(out, entry)
            made.append(modes[entry["name"]])
        except Exception as error:
            say(f"FAILED {entry.get('name')}: {error}")
            failed += 1
    for entry in spec.get("rigs", []):
        try:
            made.append(make_rig(out, entry, modes))
        except Exception as error:
            say(f"FAILED {entry.get('name')}: {error}")
            failed += 1
    for item in made:
        if unreal.EditorAssetLibrary.save_loaded_asset(item, only_if_is_dirty=False):
            say(f"saved {item.get_path_name()}")
        else:
            say(f"FAILED to save {item.get_path_name()}")
            failed += 1
    say(f"{len(made)} asset(s), {failed} failure(s)")
    if failed:
        raise SystemExit(1)


main()
