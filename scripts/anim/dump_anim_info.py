"""【電腦端執行；需要 Blender】解析 Mixamo（或任何）FBX 的骨架與動作，輸出 JSON。
用法（PowerShell）：
  & "C:\\Program Files\\Blender Foundation\\Blender 5.1\\blender.exe" --background --python scripts\\anim\\dump_anim_info.py -- --out docs\\動作\\analysis  asset\\3d\\characters\\Ch09_nonPBR.fbx  asset\\3d\\action\\*.fbx
每個 FBX 輸出一個 <檔名>.json：
  skeleton：骨頭名稱（去掉 mixamorig: 前綴）、父骨、靜止姿勢的頭／尾位置（角色座標、公分）、是否符合骨架契約
  clips：每個動作的名稱、fps、影格範圍、長度（秒）
         joints：關鍵關節（Hips、Head、雙手、雙腳）每格的位置（角色座標：X＝角色左、Y＝上、Z＝前；單位＝依角色身高換成「身高 175 公分」的公分）
         bone_stats：每根骨頭局部旋轉（度）的最小／最大、峰值角速度（度／秒）
         root：Hips 的總位移與每格位置（判斷原地版或位移版）
  height_units：模型身高（Blender 單位），換算比例＝175／身高
輸出的 JSON 可以提交進 git，讓雲端的 AI 讀（原始 FBX 不用進 git）。
【大量動作（幾百個）時】完整 JSON 每個約 100～200 KB，幾百個會太大，不要全部提交。腳本會同時產生一份精簡索引 index.json
（每個動作一列：長度、fps、是否原地、Hips 位移、各關節路徑長度／峰值速度／最高與最低點／最遠前伸、手的峰值速度發生的時間比例），
檔案多於 20 個時預設「只輸出索引」，要完整 JSON 用 --full <檔名片段>（可多個，例如 --full Slash --full Roll）。索引可以全部提交。"""
import sys, os, json, math, glob
import bpy
from mathutils import Vector

KEY_JOINTS = ["Hips", "Spine2", "Head", "LeftHand", "RightHand", "LeftFoot", "RightFoot", "LeftToeBase", "RightToeBase", "LeftForeArm", "RightForeArm", "LeftLeg", "RightLeg"]
HEIGHT_CM = 175.0

def strip(name):
    for sep in (":", "_"):
        if name.startswith("mixamorig") and sep in name:
            return name.split(sep, 1)[1]
    return name

def clear_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)

def find_armature():
    for o in bpy.context.scene.objects:
        if o.type == "ARMATURE":
            return o
    return None

def basis_from_rest(arm):
    """用靜止姿勢決定角色座標：左＝RightUpLeg→LeftUpLeg、上＝世界 Z、前＝左×上（右手座標，面向 +Z 時左邊＝+X）"""
    bones = {strip(b.name): b for b in arm.data.bones}
    mw = arm.matrix_world
    def head(n): return mw @ bones[n].head_local
    left = (head("LeftUpLeg") - head("RightUpLeg")); left.z = 0; left.normalize()
    up = Vector((0, 0, 1))
    fwd = left.cross(up).normalized()
    return left, up, fwd

def summarize(clip, source):
    """精簡索引的一列（給大量動作用）。"""
    row = {"source": source, "name": clip["name"], "fps": clip["fps"], "frames": clip["frame_end"] - clip["frame_start"] + 1, "duration_s": clip["duration_s"], "root": clip.get("root", {}), "joints": {}}
    for j, P in clip["joints"].items():
        if len(P) < 2:
            continue
        seg = [math.dist(P[i], P[i + 1]) for i in range(len(P) - 1)]
        v = [x * clip["fps"] for x in seg]
        pk = max(range(len(v)), key=lambda i: v[i])
        row["joints"][j] = {"path_cm": round(sum(seg), 1), "peak_speed": round(max(v), 1), "peak_t": round(pk / max(1, len(v)), 2), "y_min": round(min(p[1] for p in P), 1), "y_max": round(max(p[1] for p in P), 1), "z_max": round(max(p[2] for p in P), 1), "x_range": round(max(p[0] for p in P) - min(p[0] for p in P), 1)}
    return row

def dump_file(path, outdir, write_full=True, index=None):
    clear_scene()
    bpy.ops.import_scene.fbx(filepath=path)
    arm = find_armature()
    if not arm:
        print("找不到骨架：", path); return
    bones = {strip(b.name): b for b in arm.data.bones}
    left, up, fwd = basis_from_rest(arm)
    mw = arm.matrix_world
    head_top = max((mw @ b.head_local).z for b in arm.data.bones)   # 用 head 不用 tail：Mixamo 末端骨（HeadTop_End）的 tail 是外推的，Ch09 會多算 0.55 公尺（2026-12-31 實測）
    foot = min((mw @ b.head_local).z for b in arm.data.bones)
    height = max(1e-6, head_top - foot)
    scale = HEIGHT_CM / height
    hips0 = mw @ bones["Hips"].head_local
    def conv(v):
        d = v - Vector((hips0.x, hips0.y, foot))
        return [round(d.dot(left) * scale, 2), round(d.dot(up) * scale, 2), round(d.dot(fwd) * scale, 2)]
    skel = []
    for n, b in bones.items():
        skel.append({"name": n, "parent": strip(b.parent.name) if b.parent else None, "head": conv(mw @ b.head_local), "tail": conv(mw @ b.tail_local)})
    out = {"source": os.path.basename(path), "height_units": height, "scale_to_cm": scale, "skeleton": skel, "clips": []}
    actions = list(bpy.data.actions)
    for act in actions:
        arm.animation_data_create(); arm.animation_data.action = act
        f0, f1 = int(act.frame_range[0]), int(act.frame_range[1])
        fps = bpy.context.scene.render.fps
        clip = {"name": act.name, "fps": fps, "frame_start": f0, "frame_end": f1, "duration_s": round((f1 - f0) / fps, 3), "joints": {}, "bone_stats": {}, "root": {}}
        for j in KEY_JOINTS:
            clip["joints"][j] = []
        prev = {}
        stats = {}
        for f in range(f0, f1 + 1):
            bpy.context.scene.frame_set(f)
            for j in KEY_JOINTS:
                if j in {strip(pb.name) for pb in arm.pose.bones}:
                    pb = next(p for p in arm.pose.bones if strip(p.name) == j)
                    clip["joints"][j].append(conv(mw @ pb.head))
            for pb in arm.pose.bones:
                n = strip(pb.name)
                eul = pb.rotation_quaternion.to_euler() if pb.rotation_mode == "QUATERNION" else pb.rotation_euler
                deg = [math.degrees(eul.x), math.degrees(eul.y), math.degrees(eul.z)]
                st = stats.setdefault(n, {"min": deg[:], "max": deg[:], "peak_speed": 0.0})
                for i in range(3):
                    st["min"][i] = min(st["min"][i], deg[i]); st["max"][i] = max(st["max"][i], deg[i])
                if n in prev:
                    sp = max(abs(deg[i] - prev[n][i]) for i in range(3)) * fps
                    st["peak_speed"] = max(st["peak_speed"], sp)
                prev[n] = deg
        clip["bone_stats"] = {n: {"min": [round(v, 1) for v in s["min"]], "max": [round(v, 1) for v in s["max"]], "peak_speed": round(s["peak_speed"], 1)} for n, s in stats.items() if (s["max"][0] - s["min"][0]) + (s["max"][1] - s["min"][1]) + (s["max"][2] - s["min"][2]) > 1.0}
        hp = clip["joints"].get("Hips", [])
        if hp:
            clip["root"] = {"total_displacement_cm": [round(hp[-1][i] - hp[0][i], 1) for i in range(3)], "in_place": abs(hp[-1][0] - hp[0][0]) + abs(hp[-1][2] - hp[0][2]) < 5.0}
        out["clips"].append(clip)
    os.makedirs(outdir, exist_ok=True)
    base = os.path.splitext(os.path.basename(path))[0]
    if index is not None:
        for c in out["clips"]:
            row = summarize(c, os.path.basename(path))
            if row["name"].lower().startswith("mixamo"):   # Mixamo 的動作名稱常是 mixamo.com，改用檔名
                row["name"] = base
            index.append(row)
    if write_full:
        dst = os.path.join(outdir, base + ".json")
        json.dump(out, open(dst, "w", encoding="utf-8"), ensure_ascii=False)
        print("已輸出", dst, "骨頭", len(skel), "動作", len(out["clips"]))
    else:
        print("已加入索引", base, "動作", len(out["clips"]))

if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    outdir = "docs/動作/analysis"
    files, full = [], []
    i = 0
    while i < len(args):
        if args[i] == "--out": outdir = args[i + 1]; i += 2
        elif args[i] == "--full": full.append(args[i + 1].lower()); i += 2
        else: files += glob.glob(args[i]) or [args[i]]; i += 1
    many = len(files) > 20
    index = []
    for f in files:
        want_full = (not many) or any(k in os.path.basename(f).lower() for k in full)
        dump_file(f, outdir, want_full, index)
    os.makedirs(outdir, exist_ok=True)
    idx_path = os.path.join(outdir, "index.json")
    old = []
    if os.path.exists(idx_path):   # 增量：保留之前的列，同來源檔名的覆蓋
        old = [r for r in json.load(open(idx_path, encoding="utf-8")) if r["source"] not in {r2["source"] for r2 in index}]
    json.dump(old + index, open(idx_path, "w", encoding="utf-8"), ensure_ascii=False)
    print("索引：", idx_path, "共", len(old) + len(index), "列")
