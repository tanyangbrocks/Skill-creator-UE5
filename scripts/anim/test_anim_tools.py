"""動作工具的自我測試：python3 scripts/anim/test_anim_tools.py（雲端與電腦端都能跑，不需要 Blender／UE）。"""
import sys, os, glob
sys.path.insert(0, os.path.dirname(__file__))
import numpy as np
import skeleton as sk, motion as mo, check_contract as cc

def main():
    assert len(sk.NAMES) == 65 and len(set(sk.NAMES)) == 65
    assert sk.PARENT["Hips"] is None
    pos, _ = sk.forward_kinematics(sk.IDLE_POSE)
    assert 150 < pos["Head"][1] < 190, pos["Head"]
    assert abs(pos["LeftHand"][0] + pos["RightHand"][0]) < 1e-6, "idle 姿勢要左右對稱"
    assert abs(pos["LeftHand"][1] - pos["RightHand"][1]) < 1e-6
    # 左右鏡射約定：同樣的數字讓兩邊對稱
    a, _ = sk.forward_kinematics({"LeftArm": (0, -30, 40), "RightArm": (0, -30, 40)})
    assert abs(a["LeftHand"][0] + a["RightHand"][0]) < 1e-6 and abs(a["LeftHand"][2] - a["RightHand"][2]) < 1e-6
    # 緩動端點
    for name, f in mo.EASES.items():
        assert abs(f(0)) < 1e-9 and abs(f(1) - 1) < 1e-9, name
    # 每個範例規格都能取樣、起訖回到待機、不出現 NaN
    for path in glob.glob(os.path.join(os.path.dirname(__file__), "specs", "*.json")):
        spec = mo.load(path)
        fr = mo.sample(spec)
        assert len(fr) == int(round(spec["duration"] * spec.get("fps", 30))) + 1
        assert all(np.isfinite(v).all() for f in fr for v in f["world"].values()), path
        warns, m = mo.check(spec, fr)
        print(os.path.basename(path), "警告", len(warns), warns)
    # 契約
    missing, extra = cc.check(["mixamorig:" + n for n in sk.NAMES])
    assert not missing and not extra
    missing, _ = cc.check(["mixamorig:" + n for n in sk.NAMES if n != "Hips"])
    assert missing == ["Hips"]
    test_export_pose()
    print("OK")

def _rand_rot(rng):
    q = rng.normal(size=4); q /= np.linalg.norm(q)
    w, x, y, z = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])

def test_export_pose():
    """匯出核心：用「骨頭軸向（roll）隨機、整個骨架空間旋轉＋縮放」的假骨架，
    驗證 basis 經 Blender 的姿勢階層公式還原後，每個關節位置＝規格 FK 位置（換到骨架空間）。"""
    import export_pose as ep
    rng = np.random.default_rng(7)
    M = 0.37 * _rand_rot(rng)                                  # 規格公分 → 骨架空間：比例 0.37、任意旋轉
    rest_world, _ = sk.forward_kinematics({})                  # T 姿勢靜止位置（規格座標）
    rest4 = {}
    for n in sk.NAMES:
        T = np.eye(4); T[:3, :3] = _rand_rot(rng); T[:3, 3] = M @ rest_world[n]
        rest4[n] = T
    for path in sorted(glob.glob(os.path.join(os.path.dirname(__file__), "specs", "*.json"))):
        spec = mo.load(path)
        res = ep.solve(spec, rest4, M)
        frames = mo.sample(spec)
        assert len(res["frames"]) == len(frames)
        worst = 0.0
        for fr, spec_fr in zip(res["frames"], frames):
            fk, _ = sk.forward_kinematics(spec_fr["local"], spec_fr["root_pos"], spec_fr["root_rot"])
            pose = {}
            for name, parent, _ in sk.BONES:       # 照 Blender 公式從 basis 還原
                loc, q = fr["bases"][name]
                w, x, y, z = q
                B = np.eye(4)
                B[:3, :3] = _rand_rot_from_q(w, x, y, z); B[:3, 3] = loc
                pose[name] = rest4[name] @ B if parent is None else pose[parent] @ (np.linalg.inv(rest4[parent]) @ rest4[name]) @ B
                if parent is not None:
                    assert np.linalg.norm(loc) < 1e-6, ("非根骨頭不該有位移", name, loc)
                worst = max(worst, np.linalg.norm(pose[name][:3, 3] - M @ fk[name]))
        assert worst < 1e-6, (path, worst)
        print(os.path.basename(path), "匯出核心：還原後與規格 FK 最大誤差", f"{worst:.2e}")
    # 待機（所有骨頭零旋轉）時，真實骨架應維持靜止姿勢（IDLE_POSE 的手臂下垂不算，這裡用空姿勢）
    spec0 = {"id": "t", "fps": 30, "duration": 0.1, "base": "none", "keys": [{"t": 0, "root": {"pos": [0, 0, 0]}}]}
    r0 = ep.solve(spec0, rest4, M)["frames"][0]
    for n in sk.NAMES:
        loc, q = r0["bases"][n]
        assert np.linalg.norm(loc) < 1e-6 and abs(abs(q[0]) - 1) < 1e-6, ("空姿勢要是單位變換", n, loc, q)
    assert ep.anim_key({"id": "slash_horizontal"}) == "SlashHorizontal" and ep.anim_key({"id": "x", "anim_key": "Roll"}) == "Roll"
    assert 90 < ep.spec_hips_height() < 100

def _rand_rot_from_q(w, x, y, z):
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])

if __name__ == "__main__":
    main()
