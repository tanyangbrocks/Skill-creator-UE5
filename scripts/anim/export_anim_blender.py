"""【電腦端執行；需要 Blender】動作規格 JSON → 動畫 FBX（只含骨架與動畫，給 UE 匯入成 AnimSequence）。docs/plan-角色動作與手持.md P3。
用法（PowerShell，在專案根目錄）：
  & "C:\\Program Files\\Blender Foundation\\Blender 5.1\\blender.exe" --background --python scripts\\anim\\export_anim_blender.py -- --rig asset\\3d\\characters\\Ch09_nonPBR.fbx --out asset\\3d\\generated_anim --verify  scripts\\anim\\specs\\wave.json
參數：
  --rig FBX   玩家模型（骨頭名稱、靜止姿勢、比例都以它為準；要符合骨架契約，不符合會停下來）
  --out 資料夾  輸出 AS_<代號>.fbx 到這裡（預設 asset/3d/generated_anim）
  --verify   匯出後驗證：①姿勢後的骨頭位置＝規格 FK（換比例後）②重新匯入匯出的 FBX，逐格位置與匯出前一致；誤差印在最後，超標就結束碼 1
  規格檔…    一個或多個（可用萬用字元）
流程：規格 →（export_pose.py，純 numpy，已有單元測試）→ 每根骨頭每格的位置＋四元數 → Blender 動作 → FBX。
座標／比例：角色座標＝（左, 上, 前），由靜止姿勢的左右髖決定（同 dump_anim_info.py）；比例＝真實髖高／規格髖高；Hips 位移跟著換比例。
"""
import sys, os, glob, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import numpy as np
from mathutils import Quaternion, Vector
import skeleton as sk
import motion as mo
import export_pose as ep

TOL_CM = 0.5   # 驗證容許誤差（公分，世界座標）


def strip(name):
    if name.startswith("mixamorig"):
        for sep in (":", "_"):
            if sep in name:
                return name.split(sep, 1)[1]
    return name


def load_rig(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    arm = next((o for o in bpy.context.scene.objects if o.type == "ARMATURE"), None)
    if arm is None:
        raise SystemExit("找不到骨架：" + path)
    for o in list(bpy.context.scene.objects):   # 只留骨架；網格不輸出
        if o.type != "ARMATURE":
            bpy.data.objects.remove(o, do_unlink=True)
    arm.animation_data_clear()
    for a in list(bpy.data.actions):
        bpy.data.actions.remove(a)
    return arm


def rig_info(arm):
    """回傳 (名稱對照 {去前綴: 真實名稱}, rest4, M, 世界座標轉換用的 3x3 W)。"""
    nm = {strip(b.name): b.name for b in arm.data.bones}
    missing = [n for n in sk.NAMES if n not in nm]
    if missing:
        raise SystemExit("骨架不符合契約，缺少：%s" % missing)
    mw = arm.matrix_world
    W = np.array(mw.to_3x3())
    def head_w(n):
        return np.array(mw @ arm.data.bones[nm[n]].head_local)
    left = head_w("LeftUpLeg") - head_w("RightUpLeg"); left[2] = 0; left /= np.linalg.norm(left)
    up = np.array([0.0, 0.0, 1.0])
    fwd = np.cross(left, up)
    Cw = np.stack([left, up, fwd], axis=1)              # 規格座標（左, 上, 前）→ 世界
    ground = min(head_w(n)[2] for n in ("LeftToeBase", "RightToeBase", "LeftToe_End", "RightToe_End"))
    ratio = (head_w("Hips")[2] - ground) / ep.spec_hips_height()   # 世界單位 / 規格公分
    M = np.linalg.inv(W) @ (ratio * Cw)
    rest4 = {n: np.array(arm.data.bones[nm[n]].matrix_local) for n in sk.NAMES}
    return nm, rest4, M, W, ratio


def build_action(arm, nm, spec, res, key):
    act = bpy.data.actions.new("AS_" + key)
    arm.animation_data_create()
    arm.animation_data.action = act
    n = len(res["frames"])
    sc = bpy.context.scene
    sc.render.fps = int(res["fps"]); sc.frame_start = 1; sc.frame_end = n
    for i, fr in enumerate(res["frames"]):
        f = i + 1
        for name in sk.NAMES:
            pb = arm.pose.bones[nm[name]]
            pb.rotation_mode = "QUATERNION"
            loc, q = fr["bases"][name]
            pb.rotation_quaternion = Quaternion((float(q[0]), float(q[1]), float(q[2]), float(q[3])))
            pb.keyframe_insert("rotation_quaternion", frame=f, group=nm[name])
            if name == "Hips":   # 其他骨頭的位移恆為 0（骨長不變），只記錄根骨
                pb.location = (float(loc[0]), float(loc[1]), float(loc[2]))
                pb.keyframe_insert("location", frame=f, group=nm[name])
    return act


def posed_heads(arm, nm, frame):
    bpy.context.scene.frame_set(frame)
    bpy.context.view_layer.update()
    return {n: np.array(arm.pose.bones[nm[n]].head) for n in sk.NAMES}


def sample_frames(n):
    s = list(range(1, n + 1, 5))
    if s[-1] != n:
        s.append(n)
    return s


def verify_pose(arm, nm, res, W):
    """姿勢後的骨頭位置（骨架空間）＝ export_pose 預期的位置；誤差換成世界公分。"""
    worst = 0.0
    for f in sample_frames(len(res["frames"])):
        got = posed_heads(arm, nm, f)
        exp = res["frames"][f - 1]["heads"]
        for n in sk.NAMES:
            e = np.linalg.norm(W @ (got[n] - exp[n])) * 100.0
            worst = max(worst, e)
    return worst


def world_heads(arm, nm, frame):
    bpy.context.scene.frame_set(frame)
    bpy.context.view_layer.update()
    mw = arm.matrix_world
    return {n: np.array(mw @ arm.pose.bones[nm[n]].head) for n in sk.NAMES}


def export_fbx(arm, path):
    """Blender 的 FBX 匯出器會把「匯出當下那一格的姿勢」寫成骨頭的靜止姿勢（靜止姿勢一變，UE 的骨架就對不上）。
    所以：動作改放進 NLA 條帶（條帶外不外推），匯出時停在條帶之前的第 0 格、姿勢清成靜止，再用 bake_anim_use_nla_strips 烘焙。"""
    ad = arm.animation_data
    act = ad.action
    ad.action = None
    for pb in arm.pose.bones:
        pb.location = (0, 0, 0); pb.rotation_quaternion = (1, 0, 0, 0)
    tr = ad.nla_tracks.new()
    st = tr.strips.new(act.name, 1, act)
    st.extrapolation = "NOTHING"; st.blend_type = "REPLACE"
    bpy.context.scene.frame_set(0)
    bpy.context.view_layer.update()
    bpy.ops.object.select_all(action="DESELECT")
    arm.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.export_scene.fbx(
        filepath=path, use_selection=True, object_types={"ARMATURE"}, add_leaf_bones=False,
        bake_anim=True, bake_anim_use_all_bones=True, bake_anim_use_nla_strips=True, bake_anim_use_all_actions=False,
        bake_anim_force_startend_keying=True, bake_anim_step=1.0, bake_anim_simplify_factor=0.0,
        apply_unit_scale=True, use_armature_deform_only=False, path_mode="AUTO")


def process(rig, spec_path, outdir, verify):
    spec = mo.load(spec_path)
    key = ep.anim_key(spec)
    arm = load_rig(rig)
    nm, rest4, M, W, ratio = rig_info(arm)
    rest_world = {n: np.array(arm.matrix_world @ arm.data.bones[nm[n]].head_local) for n in sk.NAMES}
    warns, _ = mo.check(spec, mo.sample(spec))
    for w in warns:
        print("  規格警告：", w)
    res = ep.solve(spec, rest4, M)
    build_action(arm, nm, spec, res, key)
    n = len(res["frames"])
    err_pose = verify_pose(arm, nm, res, W) if verify else None
    ref = {f: world_heads(arm, nm, f) for f in sample_frames(n)} if verify else None
    os.makedirs(outdir, exist_ok=True)
    out = os.path.join(outdir, "AS_%s.fbx" % key)
    bpy.context.scene.frame_set(1)
    export_fbx(arm, out)
    print("已輸出 %s（%d 格 @ %d fps，比例 %.4f）" % (out, n, res["fps"], ratio))
    err_rt = None
    err_rest = None
    if verify:   # 重新匯入匯出的 FBX，比對逐格位置
        arm2 = load_rig_anim(out)
        nm2 = {strip(b.name): b.name for b in arm2.data.bones}
        err_rest = max(float(np.linalg.norm(np.array(arm2.matrix_world @ arm2.data.bones[nm2[n]].head_local) - rest_world[n])) * 100.0 for n in sk.NAMES)
        err_rt = 0.0
        off = int(round(bpy.data.actions[0].frame_range[0])) - 1   # 匯入器把動作放在哪一格開始（通常比 1 大 1）
        for f, heads in ref.items():
            got = world_heads(arm2, nm2, f + off)
            for name in sk.NAMES:
                err_rt = max(err_rt, float(np.linalg.norm(got[name] - heads[name])) * 100.0)
    return key, err_pose, err_rt, err_rest


def load_rig_anim(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=path)
    arm = next(o for o in bpy.context.scene.objects if o.type == "ARMATURE")
    act = bpy.data.actions[0]
    arm.animation_data_create(); arm.animation_data.action = act
    return arm


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    rig, outdir, verify, specs = None, "asset/3d/generated_anim", False, []
    i = 0
    while i < len(args):
        if args[i] == "--rig": rig = args[i + 1]; i += 2
        elif args[i] == "--out": outdir = args[i + 1]; i += 2
        elif args[i] == "--verify": verify = True; i += 1
        else: specs += glob.glob(args[i]) or [args[i]]; i += 1
    if not rig or not specs:
        raise SystemExit("用法：-- --rig <玩家模型.fbx> [--out 資料夾] [--verify] 規格.json…")
    bad = False
    for sp in specs:
        print("== 規格", sp)
        key, e1, e2, e3 = process(rig, sp, outdir, verify)
        if verify:
            ok = e1 < TOL_CM and e2 < TOL_CM and e3 < TOL_CM
            print("驗證 %s：姿勢 vs 預期 最大誤差 %.3f cm；FBX 重新匯入 vs 匯出前 最大誤差 %.3f cm；靜止姿勢 vs 原模型 最大誤差 %.3f cm（容許 %.1f）→ %s" % (key, e1, e2, e3, TOL_CM, "通過" if ok else "未通過"))
            bad = bad or not ok
    sys.exit(1 if bad else 0)
