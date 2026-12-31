"""把「我們生成的動作規格」與「Mixamo 參考動作的傾印 JSON」比對，回傳可量的差距（P3 用）。
用法：python3 scripts/anim/compare.py scripts/anim/specs/slash_horizontal.json docs/動作/analysis/Sword_Slash.json [--clip 名稱]
指標：長度比、手的路徑長度比、手峰值速度比與峰值發生的時間比例差、Hips 位移差。差距越小越像；各指標都給「參考值／生成值」，由人判斷要不要照抄。"""
import sys, os, json, argparse
sys.path.insert(0, os.path.dirname(__file__))
import numpy as np
import motion as mo

def path_stats(P, fps):
    P = np.array(P, dtype=float)
    seg = np.linalg.norm(np.diff(P, axis=0), axis=1)
    v = seg * fps
    return {"length_cm": float(seg.sum()), "peak_speed": float(v.max()) if len(v) else 0.0, "peak_t": float(np.argmax(v) / max(1, len(v))) if len(v) else 0.0}

def compare(spec, ref_clip):
    frames = mo.sample(spec)
    fps = spec.get("fps", 30)
    out = {"duration_s": (spec["duration"], ref_clip["duration_s"])}
    for j in ("RightHand", "LeftHand"):
        if j in ref_clip["joints"]:
            a = path_stats([f["world"][j] for f in frames], fps)
            b = path_stats(ref_clip["joints"][j], ref_clip["fps"])
            out[j] = {k: (round(a[k], 2), round(b[k], 2)) for k in a}
    hp = ref_clip["joints"].get("Hips")
    if hp:
        out["Hips_displacement_cm"] = ([round(float(v), 1) for v in (frames[-1]["world"]["Hips"] - frames[0]["world"]["Hips"])], [round(hp[-1][i] - hp[0][i], 1) for i in range(3)])
    return out

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("spec"); ap.add_argument("ref"); ap.add_argument("--clip")
    a = ap.parse_args()
    spec = mo.load(a.spec); ref = json.load(open(a.ref, encoding="utf-8"))
    clips = [c for c in ref["clips"] if not a.clip or a.clip in c["name"]]
    for c in clips:
        print(c["name"]); print(json.dumps(compare(spec, c), ensure_ascii=False, indent=1))
