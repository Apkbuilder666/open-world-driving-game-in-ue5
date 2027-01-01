"""After `test.ps1 -Test Handling`, writes the suggested corrections into the car Data Assets.
Run in the editor (Tools > Execute Python Script), then run the handling test again; two or three rounds converge."""
import json, os
import unreal
path = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Saved", "SaltTests", "Handling.json")
with open(path, encoding="utf-8") as f: rows = json.load(f)["rows"]
for r in rows:
    a = unreal.EditorAssetLibrary.load_asset("/Game/Cars/Data/DA_" + r["car"])
    if not a: unreal.log_warning("no Data Asset for " + r["car"]); continue
    a.set_editor_property("drive_torque_scale", r["suggestDrive"]); a.set_editor_property("grip_scale", r["suggestGrip"]); a.set_editor_property("drag_scale", r["suggestDrag"])
    unreal.EditorAssetLibrary.save_loaded_asset(a); unreal.log(f"{r['car']}: drive {r['suggestDrive']:.3f}, grip {r['suggestGrip']:.3f}, drag {r['suggestDrag']:.3f}")
