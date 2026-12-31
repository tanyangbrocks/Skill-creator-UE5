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
    print("OK")

if __name__ == "__main__":
    main()
