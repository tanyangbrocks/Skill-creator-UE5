"""Blender 無頭：逐個量測 Mixamo 動作 FBX 的基本資料，判斷是「原地」還是「會位移」。
用法：blender --background --python scripts/anim/probe_mixamo_clips.py -- <清單.json> <輸出.json>
清單.json ＝ {"檔名": "完整路徑", ...}；輸出每個檔：fps、影格數、秒數、骨頭前綴、骨頭數、是否帶網格、
  hip_travel_m（髖骨水平位移最大距離，公尺）、hip_drop_m（髖骨高度最大變化）、in_place（水平位移 < 0.25 m 視為原地）。
讀的是外部下載的 FBX（不可信資料）：只匯入與量測，不執行任何內容。
"""
import bpy, sys, json, math, os

argv = sys.argv[sys.argv.index("--") + 1:]
src, out = argv[0], argv[1]
files = json.load(open(src, encoding="utf-8"))
res = {}


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


for i, (name, path) in enumerate(sorted(files.items())):
    try:
        reset()
        bpy.ops.import_scene.fbx(filepath=path)
        arms = [o for o in bpy.data.objects if o.type == "ARMATURE"]
        meshes = [o for o in bpy.data.objects if o.type == "MESH"]
        if not arms:
            res[name] = {"error": "沒有骨架"}
            continue
        arm = arms[0]
        act = arm.animation_data.action if arm.animation_data else None
        if not act:
            res[name] = {"error": "沒有動作"}
            continue
        f0, f1 = int(act.frame_range[0]), int(act.frame_range[1])
        fps = bpy.context.scene.render.fps
        names = [b.name for b in arm.pose.bones]
        hips = next((b for b in arm.pose.bones if b.name.endswith("Hips")), None)
        prefix = hips.name[: -len("Hips")] if hips else ""
        pts = []
        step = max(1, (f1 - f0) // 40)
        for f in list(range(f0, f1 + 1, step)) + [f1]:
            bpy.context.scene.frame_set(f)
            pts.append(arm.matrix_world @ hips.head) if hips else None
        p0 = pts[0]
        travel = max(math.hypot(p.x - p0.x, p.y - p0.y) for p in pts)
        drop = max(abs(p.z - p0.z) for p in pts)
        res[name] = {"fps": fps, "frames": f1 - f0 + 1, "seconds": round((f1 - f0 + 1) / fps, 3),
                     "bone_prefix": prefix, "bones": len(names), "has_mesh": bool(meshes),
                     "hip_travel_m": round(travel, 3), "hip_drop_m": round(drop, 3), "in_place": travel < 0.25}
    except Exception as e:  # 單檔壞掉不影響其他
        res[name] = {"error": str(e)[:200]}
    if i % 25 == 0:
        json.dump(res, open(out, "w", encoding="utf-8"), ensure_ascii=False, indent=1)
json.dump(res, open(out, "w", encoding="utf-8"), ensure_ascii=False, indent=1)
print("probe done", len(res))
