"""Mixamo 標準骨架（65 根骨頭）的定義：名稱、階層、靜止姿勢的局部偏移（公分，T 姿勢，Y 向上、面向 +Z、角色的左邊＝+X）。
這份是「預設比例」，用來預覽與檢查；有真實模型的傾印 JSON（dump_anim_info.py 產生）時，預覽會改用真實靜止姿勢。
骨架契約（docs/plan-角色動作與手持.md 第八節）：模型可以換，但骨頭名稱與階層必須符合這份清單。
"""
import math
import numpy as np

PREFIX = "mixamorig:"

BONES = []   # (name, parent, (dx, dy, dz))

def _add(name, parent, off):
    BONES.append((name, parent, off))

_add("Hips", None, (0, 98, 0))
_add("Spine", "Hips", (0, 10, 0)); _add("Spine1", "Spine", (0, 12, 0)); _add("Spine2", "Spine1", (0, 14, 0))
_add("Neck", "Spine2", (0, 16, 0)); _add("Head", "Neck", (0, 10, 0)); _add("HeadTop_End", "Head", (0, 22, 0))
for side, sx in (("Left", 1), ("Right", -1)):
    _add(side + "Shoulder", "Spine2", (sx * 4, 12, 0))
    _add(side + "Arm", side + "Shoulder", (sx * 14, 0, 0))
    _add(side + "ForeArm", side + "Arm", (sx * 27, 0, 0))
    _add(side + "Hand", side + "ForeArm", (sx * 25, 0, 0))
    for fname, fz, base in (("Thumb", 2.0, 3.0), ("Index", 2.5, 9.0), ("Middle", 0.8, 9.5), ("Ring", -0.8, 9.0), ("Pinky", -2.2, 8.0)):
        parent = side + "Hand"
        for k, ln in enumerate((3.5, 2.5, 2.0, 1.5), start=1):
            off = (sx * (base if k == 1 else ln), -1.0 if (fname == "Thumb" and k == 1) else 0.0, fz if k == 1 else 0.0)
            _add(f"{side}Hand{fname}{k}", parent, off)
            parent = f"{side}Hand{fname}{k}"
    _add(side + "UpLeg", "Hips", (sx * 9, -4, 0))
    _add(side + "Leg", side + "UpLeg", (0, -42, 0))
    _add(side + "Foot", side + "Leg", (0, -44, 0))
    _add(side + "ToeBase", side + "Foot", (0, -8, 12))
    _add(side + "Toe_End", side + "ToeBase", (0, 0, 7))

NAMES = [b[0] for b in BONES]
PARENT = {b[0]: b[1] for b in BONES}
REST_OFFSET = {b[0]: np.array(b[2], dtype=float) for b in BONES}
INDEX = {n: i for i, n in enumerate(NAMES)}
assert len(BONES) == 65, len(BONES)

# 預設姿勢（A 姿勢：手臂放下）：骨頭名稱 → 局部歐拉角（度，x＝繞 X 軸、y＝繞 Y 軸、z＝繞 Z 軸）
# 左右對稱約定：Right* 的骨頭在算 FK 時自動鏡射（y、z 取負），所以「同樣的數字」會讓左右兩邊做出對稱的動作。
# 手臂：z＝在身體的冠狀面上抬放（0＝水平向外、−72＝自然下垂、＋100＝舉過頭）、y＝前後擺（負＝往前）、x＝扭轉。
# 前臂：y＝肘彎曲（負＝往前彎，−150 到 5）。腿：x＝前後擺（負＝抬腿向前）；小腿 x＝膝彎曲（正＝往後彎）。
IDLE_POSE = {
    "LeftArm": (0, 0, -72), "RightArm": (0, 0, -72),
    "LeftForeArm": (0, -6, 0), "RightForeArm": (0, -6, 0),
}

# 關節活動範圍（度；粗略的人體限制，用於自動檢查）：名稱 → ((xmin, xmax), (ymin, ymax), (zmin, zmax))
_LIM = {
    "Spine": ((-35, 45), (-45, 45), (-30, 30)), "Spine1": ((-30, 40), (-40, 40), (-30, 30)), "Spine2": ((-30, 40), (-40, 40), (-30, 30)),
    "Neck": ((-45, 50), (-70, 70), (-40, 40)), "Head": ((-40, 45), (-60, 60), (-35, 35)),
    "Shoulder": ((-15, 15), (-20, 20), (-20, 30)),
    "Arm": ((-90, 90), (-120, 100), (-110, 130)),
    "ForeArm": ((-10, 10), (-150, 5), (-25, 25)),
    "UpLeg": ((-130, 40), (-45, 45), (-45, 30)),
    "Leg": ((-5, 150), (-5, 5), (-5, 5)),
    "Foot": ((-50, 40), (-25, 25), (-25, 25)),
}
LIMITS = {}
for _k, _v in _LIM.items():
    if _k in ("Spine", "Spine1", "Spine2", "Neck", "Head"):
        LIMITS[_k] = _v
    else:
        LIMITS["Left" + _k] = _v; LIMITS["Right" + _k] = _v

def rot_matrix(rx, ry, rz):
    """局部旋轉：先 X、再 Y、再 Z 的複合（R = Rz·Ry·Rx），角度為度。"""
    ax, ay, az = math.radians(rx), math.radians(ry), math.radians(rz)
    cx, sx, cy, sy, cz, sz = math.cos(ax), math.sin(ax), math.cos(ay), math.sin(ay), math.cos(az), math.sin(az)
    Rx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]])
    Ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]])
    Rz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]])
    return Rz @ Ry @ Rx

def forward_kinematics(local_rot, root_pos=(0, 0, 0), root_rot=(0, 0, 0), rest=None):
    """local_rot：骨頭名稱 → (rx, ry, rz)；root_pos：Hips 相對預設位置的位移（公分）；root_rot：整個身體繞 Hips 的旋轉（度）。
    回傳 骨頭名稱 → 世界座標（公分）。rest＝自訂靜止偏移（真實模型）。"""
    rest = rest or REST_OFFSET
    world_rot = {}
    pos = {}
    R_root = rot_matrix(*root_rot)
    for name, parent, _ in BONES:
        rx, ry, rz = local_rot.get(name, (0, 0, 0))
        if name.startswith("Right"):
            ry, rz = -ry, -rz   # 左右鏡射約定
        lr = rot_matrix(rx, ry, rz)
        off = np.array(rest[name], dtype=float)
        if parent is None:
            world_rot[name] = R_root @ lr
            pos[name] = off + np.array(root_pos, dtype=float)
        else:
            world_rot[name] = world_rot[parent] @ lr
            pos[name] = pos[parent] + world_rot[parent] @ off
    return pos, world_rot
