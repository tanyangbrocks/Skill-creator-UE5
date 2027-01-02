"""Blender 無頭：把「會前進的」Mixamo 起步／煞停動畫處理成原地版本，匯出 FBX 給 UE 匯入成 AnimSequence。
用法：blender --background --python scripts/anim/make_inplace.py -- --out <資料夾> [--verify] 來源.fbx[:輸出代號[:裁到秒數]] ...
  來源.fbx       Mixamo 動作檔（外部下載的檔案：只匯入、量測、匯出，不執行任何內容）
  輸出代號       輸出檔名 AS_<代號>.fbx（沒寫＝來源檔名轉駝峰＋InPlace）
  裁到秒數       只保留前幾秒（Stop Walking 有 3 秒，後面都是站著不動，留著會鎖住全身動作太久）
做法：每一格把 Hips 的世界座標水平位置（X、Y）釘在第 0 格，只留高度變化；其餘骨頭不動。
偏航（2027-01-02 加）：Run To Stop 0.93 秒內身體自己轉 46.5°、Stop Walking 轉 10°，動畫淡出時旋轉一下消失，畫面上角色會「閃回原朝向」。
預設再把 Hips 繞垂直軸轉回去，讓身體朝向（左右大腿根連線的水平方向）每格都等於第 0 格；其餘骨頭跟著 Hips 走。要保留素材自帶旋轉用 --keep-yaw。
原因（2027-01-02 用 probe_turn_yaw.py 量）：Run To Stop 髖部前移 0.49 m、Stop Walking 0.73 m、Idle To Running 1.17 m、Idle To Sprint 0.99 m，
UE 這邊沒有根骨頭位移，動畫播完角色會瞬間彈回原位。
--verify：重新匯入輸出的 FBX，量髖部水平最大位移（應接近 0）與骨頭數。
"""
import bpy, sys, os, re, math
from mathutils import Matrix
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_anim_blender as E


def camel_inplace(fname):
    base = os.path.splitext(os.path.basename(fname))[0]
    return "".join(w[:1].upper() + w[1:] for w in re.sub(r"[^A-Za-z0-9 ]", " ", base).split()) + "InPlace"


def _fcurves(act):
    if hasattr(act, "fcurves"):
        return list(act.fcurves)
    out = []   # Blender 5：分層動作（layers → strips → channelbags）
    for ly in act.layers:
        for st in ly.strips:
            for cb in st.channelbags:
                out += list(cb.fcurves)
    return out


def hips_bone(arm):
    return next(b for b in arm.pose.bones if b.name.endswith("Hips"))


def _leg_yaw(arm):
    pb = arm.pose.bones
    L = next(b for b in pb if b.name.endswith("LeftUpLeg")); R = next(b for b in pb if b.name.endswith("RightUpLeg"))
    mw = arm.matrix_world
    lp, rp = mw @ L.head, mw @ R.head
    return math.atan2(rp.y - lp.y, rp.x - lp.x)


def _unwrap(prev, cur):
    d = cur - prev
    while d > math.pi: d -= 2 * math.pi
    while d < -math.pi: d += 2 * math.pi
    return prev + d


def pin_hips(arm, trim_seconds=None, pin_yaw=True):
    act = arm.animation_data.action
    f0, f1 = int(act.frame_range[0]), int(act.frame_range[1])
    fps = bpy.context.scene.render.fps
    if trim_seconds:
        f1 = min(f1, f0 + int(round(trim_seconds * fps)))
    hb = hips_bone(arm)
    mw = arm.matrix_world
    mw3_inv = mw.to_3x3().inverted()
    bpy.context.scene.frame_set(f0)
    x0, y0 = (mw @ hb.head).x, (mw @ hb.head).y
    yaw0 = _leg_yaw(arm); yaw_prev = yaw0
    rot_prop = "rotation_quaternion" if hb.rotation_mode == "QUATERNION" else "rotation_euler"
    for f in range(f0, f1 + 1):
        bpy.context.scene.frame_set(f)
        head_w = mw @ hb.head
        m = hb.matrix.copy()
        if pin_yaw:
            yaw_prev = _unwrap(yaw_prev, _leg_yaw(arm))
            d = yaw_prev - yaw0   # 這格身體比第 0 格多轉的角度（世界座標，逆時針為正）
            if abs(d) > 1e-6:
                # 繞「Hips 目前位置」的垂直軸轉 −d：世界矩陣 = T(p)·Rz(−d)·T(−p)·M，再換回骨架空間
                p = head_w
                Mw = mw @ m
                Mw = Matrix.Translation(p) @ Matrix.Rotation(-d, 4, "Z") @ Matrix.Translation(-p) @ Mw
                m = mw.inverted() @ Mw
        delta_w = type(head_w)((x0 - head_w.x, y0 - head_w.y, 0.0))
        m.translation = m.translation + mw3_inv @ delta_w
        hb.matrix = m
        hb.keyframe_insert("location", frame=f)
        if pin_yaw:
            hb.keyframe_insert(rot_prop, frame=f)
    if trim_seconds:   # 裁掉 f1 之後的影格
        for fc in _fcurves(act):
            for idx in reversed([i for i, kp in enumerate(fc.keyframe_points) if kp.co[0] > f1]):
                fc.keyframe_points.remove(fc.keyframe_points[idx], fast=True)
            fc.update()
        act.frame_range = (f0, f1)
        act.use_frame_range = True
    return f0, f1, fps


def hip_yaw_travel(arm):
    """身體朝向（左右大腿根連線）相對第 0 格的最大偏離（度）。"""
    act = arm.animation_data.action
    f0, f1 = int(act.frame_range[0]), int(act.frame_range[1])
    best = 0.0; y0 = None; prev = None
    for f in range(f0, f1 + 1):
        bpy.context.scene.frame_set(f)
        y = _leg_yaw(arm)
        if y0 is None: y0 = prev = y
        prev = _unwrap(prev, y)
        best = max(best, abs(math.degrees(prev - y0)))
    return best


def hip_horizontal_travel(arm):
    act = arm.animation_data.action
    f0, f1 = int(act.frame_range[0]), int(act.frame_range[1])
    hb = hips_bone(arm); mw = arm.matrix_world
    p0 = None; best = 0.0
    for f in range(f0, f1 + 1):
        bpy.context.scene.frame_set(f)
        h = mw @ hb.head
        if p0 is None: p0 = (h.x, h.y)
        best = max(best, math.hypot(h.x - p0[0], h.y - p0[1]))
    return best, (f1 - f0 + 1)


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    out, verify, items, pin_yaw = "asset/3d/generated_anim", False, [], True
    i = 0
    while i < len(args):
        if args[i] == "--out": out = args[i + 1]; i += 2
        elif args[i] == "--verify": verify = True; i += 1
        elif args[i] == "--keep-yaw": pin_yaw = False; i += 1
        else: items.append(args[i]); i += 1
    if not items:
        raise SystemExit("用法：-- --out 資料夾 [--verify] 來源.fbx[:代號[:秒數]] …")
    os.makedirs(out, exist_ok=True)
    bad = False
    for it in items:
        parts = it.split("|")   # 用 | 分隔，避免 Windows 路徑的冒號
        src = parts[0]
        key = parts[1] if len(parts) > 1 and parts[1] else camel_inplace(src)
        trim = float(parts[2]) if len(parts) > 2 and parts[2] else None
        arm = E.load_rig_anim(src)
        before, nb = hip_horizontal_travel(arm)
        yaw_before = hip_yaw_travel(arm)
        f0, f1, fps = pin_hips(arm, trim, pin_yaw)
        after, na = hip_horizontal_travel(arm)
        yaw_after = hip_yaw_travel(arm)
        dst = os.path.join(out, "AS_%s.fbx" % key)
        E.export_fbx(arm, dst)
        line = "%s → %s：髖部水平位移 %.2f m → %.3f m，身體偏航最大偏離 %.1f° → %.1f°，%d 格（%.2f 秒）" % (os.path.basename(src), os.path.basename(dst), before, after, yaw_before, yaw_after, na, na / fps)
        if verify:
            arm2 = E.load_rig_anim(dst)
            again, n2 = hip_horizontal_travel(arm2)
            yaw_again = hip_yaw_travel(arm2)
            ok = again < 0.02 and after < 0.02 and (not pin_yaw or (yaw_again < 2.0 and yaw_after < 2.0))
            line += "；重新匯入 FBX 量：%.3f m、偏航 %.1f°、%d 格 → %s" % (again, yaw_again, n2, "通過" if ok else "未通過")
            bad = bad or not ok
        print(line)
    sys.exit(1 if bad else 0)
