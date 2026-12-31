"""動作規格（JSON）→ 逐格姿勢，以及自動檢查。docs/plan-角色動作與手持.md 4.1 節。

規格格式（座標：Y 向上、面向 +Z、角色的左邊＝+X，單位公分、角度為度）：
{
  "id": "wave", "fps": 30, "duration": 2.0, "loop": false,
  "base": "idle",                      // 沒寫到的骨頭用這個基礎姿勢（目前只有 idle）
  "airborne_ok": false,                // true＝允許腳離地、不檢查腳滑與穿地（跳、翻滾、飛行）
  "prop": {"bone": "RightHand", "offset": [0, 0, 70]},   // 手持物的尖端（預覽畫線、算軌跡用；之後由握法資料表取代）
  "phases": [{"name": "windup", "t0": 0.0, "t1": 0.3}, ...],   // 階段標註（預備、出手、收招…），檢查與比對用
  "keys": [
    {"t": 0.0, "ease": "smooth",       // ease 套用在「這個 key 到下一個 key」之間：linear／smooth／in／out／back
     "root": {"pos": [0, 0, 0], "rot": [0, 0, 0]},   // Hips 位移與整個身體的旋轉
     "bones": {"RightArm": [0, 0, 60]}}   // 該骨頭的局部歐拉角（x, y, z）；只寫要動的骨頭，其餘維持相鄰 key 的值
  ],
  "tracks": [{"bone": "RightForeArm", "axis": "z", "amp": 18, "freq": 3.0, "t0": 0.4, "t1": 1.6}]   // 疊加的正弦擺動（招手、呼吸）
}
"""
import json, math
import numpy as np
import skeleton as sk

EASES = {
    "linear": lambda u: u,
    "smooth": lambda u: u * u * (3 - 2 * u),
    "in": lambda u: u * u,
    "out": lambda u: 1 - (1 - u) * (1 - u),
    "back": lambda u: 1 + 2.70158 * (u - 1) ** 3 + 1.70158 * (u - 1) ** 2,   # 過衝（出手前的蓄力回彈、出手後的慣性）
}

def load(path):
    return json.load(open(path, encoding="utf-8"))

def _channel(keys, getter):
    """把 keys 中提到某通道的點收集成 [(t, value(np array), ease)]"""
    pts = []
    for k in keys:
        v = getter(k)
        if v is not None:
            pts.append((float(k["t"]), np.array(v, dtype=float), k.get("ease", "smooth")))
    return pts

def _eval(pts, t, default):
    if not pts:
        return np.array(default, dtype=float)
    if t <= pts[0][0]:
        return pts[0][1]
    if t >= pts[-1][0]:
        return pts[-1][1]
    for (t0, v0, e), (t1, v1, _) in zip(pts, pts[1:]):
        if t0 <= t <= t1:
            u = (t - t0) / max(1e-9, t1 - t0)
            return v0 + (v1 - v0) * EASES.get(e, EASES["smooth"])(u)
    return pts[-1][1]

def sample(spec, rest=None):
    """回傳 frames：每格 {t, root_pos, root_rot, local{bone:(x,y,z)}, world{bone:np.array}}"""
    fps = spec.get("fps", 30)
    dur = spec["duration"]
    n = int(round(dur * fps)) + 1
    keys = sorted(spec["keys"], key=lambda k: k["t"])
    root_pos = _channel(keys, lambda k: k.get("root", {}).get("pos"))
    root_rot = _channel(keys, lambda k: k.get("root", {}).get("rot"))
    bones = set()
    for k in keys:
        bones |= set(k.get("bones", {}).keys())
    chans = {b: _channel(keys, lambda k, b=b: k.get("bones", {}).get(b)) for b in bones}
    frames = []
    for i in range(n):
        t = min(dur, i / fps)
        local = dict(sk.IDLE_POSE) if spec.get("base", "idle") == "idle" else {}
        for b, pts in chans.items():
            local[b] = tuple(_eval(pts, t, local.get(b, (0, 0, 0))))
        for tr in spec.get("tracks", []):
            if tr["t0"] <= t <= tr["t1"]:
                ax = {"x": 0, "y": 1, "z": 2}[tr["axis"]]
                v = list(local.get(tr["bone"], (0, 0, 0)))
                span = tr["t1"] - tr["t0"]
                fade = min(1.0, (t - tr["t0"]) / 0.15, (tr["t1"] - t) / 0.15) if span > 0.3 else 1.0   # 頭尾淡入淡出，避免突然啟動
                v[ax] += tr["amp"] * math.sin(2 * math.pi * tr["freq"] * (t - tr["t0"])) * max(0.0, fade)
                local[tr["bone"]] = tuple(v)
        rp = _eval(root_pos, t, (0, 0, 0)); rr = _eval(root_rot, t, (0, 0, 0))
        world, _ = sk.forward_kinematics(local, rp, rr, rest)
        frames.append({"t": t, "root_pos": rp, "root_rot": rr, "local": local, "world": world})
    return frames

def prop_tip(frame, spec):
    p = spec.get("prop")
    if not p:
        return None
    world, rots = sk.forward_kinematics(frame["local"], frame["root_pos"], frame["root_rot"])
    return world[p["bone"]] + rots[p["bone"]] @ np.array(p["offset"], dtype=float)

KEY_JOINTS = ["Hips", "Head", "LeftHand", "RightHand", "LeftFoot", "RightFoot"]

def check(spec, frames):
    """回傳警告清單（字串）與數字指標 dict。"""
    fps = spec.get("fps", 30)
    warns, m = [], {}
    # 1 關節活動範圍
    worst = {}
    for f in frames:
        for b, (rx, ry, rz) in f["local"].items():
            lim = sk.LIMITS.get(b)
            if not lim:
                continue
            for ax, (lo, hi), v in zip("xyz", lim, (rx, ry, rz)):
                over = max(lo - v, v - hi, 0.0)
                if over > worst.get((b, ax), 0.0):
                    worst[(b, ax)] = over
    for (b, ax), o in sorted(worst.items(), key=lambda x: -x[1]):
        if o > 3.0:
            warns.append(f"關節超出活動範圍：{b}.{ax} 超出 {o:.0f}°")
    m["joint_over_deg_max"] = max(worst.values()) if worst else 0.0
    # 2 穿地與腳滑
    if not spec.get("airborne_ok", False):
        miny = min(min(f["world"][b][1] for b in ("LeftToeBase", "RightToeBase", "LeftFoot", "RightFoot")) for f in frames)
        m["min_foot_y"] = float(miny)
        if miny < -1.5:
            warns.append(f"腳穿進地面 {-miny:.1f} 公分")
        slide, cnt = 0.0, 0
        for a, b in zip(frames, frames[1:]):
            for foot in ("LeftToeBase", "RightToeBase"):
                if a["world"][foot][1] < 3 and b["world"][foot][1] < 3:
                    sp = np.linalg.norm((b["world"][foot] - a["world"][foot])[[0, 2]]) * fps
                    slide += sp; cnt += 1
        m["stance_foot_speed_avg"] = slide / cnt if cnt else 0.0
        if cnt and slide / cnt > 8.0:
            warns.append(f"腳滑：著地的腳平均水平速度 {slide / cnt:.1f} cm/s（>8）")
    # 3 突變（加速度尖峰）
    maxacc = {}
    for j in KEY_JOINTS:
        P = np.array([f["world"][j] for f in frames])
        if len(P) >= 3:
            acc = np.linalg.norm((P[2:] - 2 * P[1:-1] + P[:-2]) * fps * fps, axis=1)
            maxacc[j] = float(acc.max())
    m["max_accel_cm_s2"] = maxacc
    for j, a in maxacc.items():
        if a > 60000:
            warns.append(f"突變：{j} 加速度尖峰 {a:.0f} cm/s²")
    # 4 循環閉合
    if spec.get("loop"):
        d = np.mean([np.linalg.norm(frames[0]["world"][b] - frames[-1]["world"][b]) for b in sk.NAMES])
        m["loop_gap_cm"] = float(d)
        if d > 2.0:
            warns.append(f"循環接不上：首尾姿勢平均差 {d:.1f} 公分")
    # 5 階段時間
    ph = spec.get("phases", [])
    if ph:
        total = sum(p["t1"] - p["t0"] for p in ph)
        m["phase_total_s"] = total
        if abs(total - spec["duration"]) > 0.05:
            warns.append(f"階段總長 {total:.2f}s 與動作長度 {spec['duration']}s 不符")
    # 6 起訖回到待機
    if not spec.get("loop") and spec.get("returns_to_idle", True):
        idle, _ = sk.forward_kinematics(sk.IDLE_POSE)
        for tag, fr in (("起始", frames[0]), ("結尾", frames[-1])):
            d = np.mean([np.linalg.norm((fr["world"][b] - fr["root_pos"]) - idle[b] + np.array([0, 0, 0])) for b in ("LeftHand", "RightHand", "Head")])
            m["idle_gap_" + tag] = float(d)
    return warns, m
