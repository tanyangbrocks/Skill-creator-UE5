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
輸出的 JSON 很小，可以提交進 git，讓雲端的 AI 讀（原始 FBX 不用進 git）。"""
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

def dump_file(path, outdir):
    clear_scene()
    bpy.ops.import_scene.fbx(filepath=path)
    arm = find_armature()
    if not arm:
        print("找不到骨架：", path); return
    bones = {strip(b.name): b for b in arm.data.bones}
    left, up, fwd = basis_from_rest(arm)
    mw = arm.matrix_world
    head_top = max((mw @ b.tail_local).z for b in arm.data.bones)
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
    dst = os.path.join(outdir, os.path.splitext(os.path.basename(path))[0] + ".json")
    json.dump(out, open(dst, "w", encoding="utf-8"), ensure_ascii=False)
    print("已輸出", dst, "骨頭", len(skel), "動作", len(out["clips"]))

if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    outdir = "docs/動作/analysis"
    files = []
    i = 0
    while i < len(args):
        if args[i] == "--out": outdir = args[i + 1]; i += 2
        else: files += glob.glob(args[i]) or [args[i]]; i += 1
    for f in files:
        dump_file(f, outdir)
