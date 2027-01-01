"""Blender 無頭：量測 Mixamo 轉身類動作「身體朝向轉了多少度」與「髖部水平位移」。
用法：blender --background --python scripts/anim/probe_turn_yaw.py -- <輸出.json> <檔案1.fbx> [檔案2.fbx ...]
朝向＝左右大腿根（LeftUpLeg→RightUpLeg）連線在水平面上的方向（世界座標），逐幀展開角度；
輸出每個檔：秒數、fps、起訖朝向、總轉動（度，右手定則正＝Blender 俯視逆時針）、髖部水平位移（公尺）、髖部最大單幀朝向變化。
目的：判斷轉身動作是「動畫自己帶著身體轉（需要搭配根運動或由程式補角色朝向）」還是「原地踏步不轉」。
讀的是外部下載的 FBX（不可信資料）：只匯入與量測，不執行任何內容。
"""
import bpy, sys, json, math

argv = sys.argv[sys.argv.index("--") + 1:]
out, files = argv[0], argv[1:]
res = {}

for path in files:
    name = path.replace("\\", "/").split("/")[-1]
    try:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=path)
        arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
        act = arm.animation_data.action
        f0, f1 = int(act.frame_range[0]), int(act.frame_range[1])
        fps = bpy.context.scene.render.fps
        pb = arm.pose.bones
        def find(suffix):
            return next(b for b in pb if b.name.endswith(suffix))
        L, R, H = find("LeftUpLeg"), find("RightUpLeg"), find("Hips")
        yaws, hips = [], []
        for f in range(f0, f1 + 1):
            bpy.context.scene.frame_set(f)
            m = arm.matrix_world
            lp, rp, hp = m @ L.head, m @ R.head, m @ H.head
            yaws.append(math.atan2(rp.y - lp.y, rp.x - lp.x))
            hips.append((hp.x, hp.y))
        un = [yaws[0]]
        for y in yaws[1:]:
            d = y - un[-1]
            while d > math.pi: d -= 2 * math.pi
            while d < -math.pi: d += 2 * math.pi
            un.append(un[-1] + d)
        steps = [abs(un[i] - un[i - 1]) for i in range(1, len(un))]
        trav = max(math.hypot(h[0] - hips[0][0], h[1] - hips[0][1]) for h in hips)
        res[name] = {
            "seconds": round((f1 - f0) / fps, 2), "fps": fps, "frames": f1 - f0 + 1,
            "yaw_start_deg": round(math.degrees(un[0]), 1), "yaw_end_deg": round(math.degrees(un[-1]), 1),
            "yaw_total_deg": round(math.degrees(un[-1] - un[0]), 1),
            "max_step_deg": round(math.degrees(max(steps)), 1) if steps else 0,
            "hip_travel_m": round(trav, 2),
        }
    except Exception as e:
        res[name] = {"error": str(e)}
json.dump(res, open(out, "w", encoding="utf-8"), ensure_ascii=False, indent=2)
print("done", len(res))
