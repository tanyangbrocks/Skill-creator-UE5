"""動作規格 → 「真實骨架」每格每根骨頭的變換（純 numpy，不需要 Blender／UE）。docs/plan-角色動作與手持.md P3 的匯出核心。

為什麼需要這一層：規格用的是理想化的 Mixamo T 姿勢（`skeleton.py`），骨頭沿 ±X／Y 擺放、局部歐拉角各軸意義固定。
真實模型（例如 Ch09）每根骨頭的局部軸向（roll）是任意的，物件還可能旋轉 90°、縮放 0.01，所以不能把規格的歐拉角直接寫進骨頭。
做法：規格的 FK 給每根骨頭一個「世界空間的旋轉增量 D」（相對靜止姿勢、繞關節）；真實骨架的世界方向＝D·靜止方向，
再用 Blender 的姿勢階層公式反推每根骨頭的 `matrix_basis`（位置＋四元數）。比例用真實骨架的靜止偏移，只有 Hips 的位移要換算比例。

Blender 的姿勢階層（骨架空間，bone.matrix_local 為靜止矩陣）：
    pose[b] = pose[parent] · (rest[parent]⁻¹ · rest[b]) · basis[b]        （根骨：pose = rest · basis）
所以  basis[b] = (rest[parent]⁻¹ · rest[b])⁻¹ · pose[parent]⁻¹ · pose[b]。

輸入：
  rest4：{骨頭名稱（去前綴）: 4×4 靜止矩陣（骨架空間，Blender 的 bone.matrix_local）}
  M：3×3，把「規格座標的向量（公分，X＝角色左、Y＝上、Z＝前）」變成「骨架空間的向量」；含比例（真實身高／規格身高）與骨架空間的軸向。
輸出：每格 {"bases": {名稱: (loc[3], quat_wxyz[4])}, "heads": {名稱: 骨架空間的姿勢後 head 位置}}。
"""
import os, sys
sys.path.insert(0, os.path.dirname(__file__))
import numpy as np
import skeleton as sk
import motion as mo


def split_scale(M):
    """M ＝ 比例 × 正交矩陣 → (比例, 正交矩陣)。"""
    M = np.asarray(M, dtype=float)
    s = abs(np.linalg.det(M)) ** (1.0 / 3.0)
    return s, M / s


def _orthonormalize(R):
    u, _, vt = np.linalg.svd(R)
    r = u @ vt
    if np.linalg.det(r) < 0:
        u[:, -1] *= -1
        r = u @ vt
    return r


def mat_to_quat(R):
    """3×3 旋轉矩陣 → 四元數 (w, x, y, z)。"""
    R = _orthonormalize(R)
    t = R[0, 0] + R[1, 1] + R[2, 2]
    if t > 0:
        s = np.sqrt(t + 1.0) * 2
        q = [0.25 * s, (R[2, 1] - R[1, 2]) / s, (R[0, 2] - R[2, 0]) / s, (R[1, 0] - R[0, 1]) / s]
    elif R[0, 0] > R[1, 1] and R[0, 0] > R[2, 2]:
        s = np.sqrt(1.0 + R[0, 0] - R[1, 1] - R[2, 2]) * 2
        q = [(R[2, 1] - R[1, 2]) / s, 0.25 * s, (R[0, 1] + R[1, 0]) / s, (R[0, 2] + R[2, 0]) / s]
    elif R[1, 1] > R[2, 2]:
        s = np.sqrt(1.0 + R[1, 1] - R[0, 0] - R[2, 2]) * 2
        q = [(R[0, 2] - R[2, 0]) / s, (R[0, 1] + R[1, 0]) / s, 0.25 * s, (R[1, 2] + R[2, 1]) / s]
    else:
        s = np.sqrt(1.0 + R[2, 2] - R[0, 0] - R[1, 1]) * 2
        q = [(R[1, 0] - R[0, 1]) / s, (R[0, 2] + R[2, 0]) / s, (R[1, 2] + R[2, 1]) / s, 0.25 * s]
    q = np.array(q, dtype=float)
    return q / np.linalg.norm(q)


def _rot4(R, p):
    T = np.eye(4)
    T[:3, :3] = R
    T[:3, 3] = p
    return T


def solve_frame(frame, rest4, M):
    """單格：回傳 (bases, heads)。frame 是 motion.sample 的一格。"""
    s, Q = split_scale(M)
    _, rots = sk.forward_kinematics(frame["local"], frame["root_pos"], frame["root_rot"])
    pose4, heads, bases = {}, {}, {}
    for name, parent, _ in sk.BONES:
        R_rest = _orthonormalize(rest4[name][:3, :3])
        head_rest = rest4[name][:3, 3]
        D = Q @ rots[name] @ Q.T                      # 世界空間的旋轉增量，換到骨架空間
        if parent is None:
            pos = head_rest + M @ np.asarray(frame["root_pos"], dtype=float)
        else:
            Dp = Q @ rots[parent] @ Q.T
            pos = heads[parent] + Dp @ (head_rest - rest4[parent][:3, 3])
        heads[name] = pos
        pose4[name] = _rot4(D @ R_rest, pos)
        if parent is None:
            basis = np.linalg.inv(rest4[name]) @ pose4[name]
        else:
            rel = np.linalg.inv(rest4[parent]) @ rest4[name]
            basis = np.linalg.inv(rel) @ np.linalg.inv(pose4[parent]) @ pose4[name]
        bases[name] = (basis[:3, 3].copy(), mat_to_quat(basis[:3, :3]))
    return bases, heads


def solve(spec, rest4, M):
    """整個動作：回傳 {"fps", "frames": [{"t", "bases", "heads"}, ...]}；四元數已處理正負號連續。"""
    frames = mo.sample(spec)
    out, prev = [], {}
    for f in frames:
        bases, heads = solve_frame(f, rest4, M)
        for n, (loc, q) in list(bases.items()):
            if n in prev and np.dot(prev[n], q) < 0:
                q = -q
            prev[n] = q
            bases[n] = (loc, q)
        out.append({"t": f["t"], "bases": bases, "heads": heads})
    return {"fps": spec.get("fps", 30), "frames": out}


def anim_key(spec):
    """素材登記表代號（＝ActionDef 的 AnimKey，也是 UE 動畫序列 AS_<代號> 的名稱）。
    規格有 "anim_key" 就用；沒有就把 id 的底線單字轉駝峰（slash_horizontal → SlashHorizontal）。"""
    k = spec.get("anim_key")
    if k:
        return str(k)
    return "".join(w[:1].upper() + w[1:] for w in str(spec["id"]).split("_") if w)


def spec_hips_height():
    """規格預設骨架的髖高（Hips 離地，公分）；地面＝腳趾末端的最低點。"""
    pos, _ = sk.forward_kinematics({})
    ground = min(pos[n][1] for n in ("LeftToe_End", "RightToe_End", "LeftToeBase", "RightToeBase"))
    return float(pos["Hips"][1] - ground)
