"""
generate_mobs.py — 生物佔位模型（Blender 5.1 無頭腳本）

  & "C:\\Program Files\\Blender Foundation\\Blender 5.1\\blender.exe" --background --python generate_mobs.py

輸出：asset/3d/generated_mobs/SK_Mob_<Key>.fbx（骨架網格：每個身體部位一根骨頭，單色材質、低面數）
這支腳本只產生自己的輸出，每次執行直接覆寫同名 FBX。

單位：1 Blender 單位 = 1 格 = 1 公尺（= Grain 個 tile；Grain 16 時 1 格 = 100 cm）。FBX 匯出
apply_unit_scale 之後 = 100 UE cm。尺寸一律用「格」寫，不依賴 Grain。

朝向：下方各造型用「面向 Blender -Y、左在 -X」的座標寫（方便讀），build() 會統一換成
「面向 +X、左在 +Y」再匯出，匯入 UE 後（Y 軸翻轉）模型朝 UE +X、左手在角色左側（-Y）。
原因：ANPCCharacter 的根元件就是網格本身，沒有偏轉可用，所以模型必須直接朝 +X。

骨架（部位 Id 之後不能變，對應 docs/設定-身體部位.md）：
  人型  Humanoid： root → Torso → (Head, ArmL, ArmR)；root → (LegL, LegR)
  獸類  其他     ： root → Torso → Head；root → Limbs   （白獸通用「頭、軀幹、四肢」三段，§一）
人型的部位方盒尺寸取自 §二之二「站」表（身高 2 格、寬 1 格）；模型只填在各部位方盒內。
"""
import bpy, bmesh, os, math

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "asset", "3d", "generated_mobs")
os.makedirs(OUT, exist_ok=True)

_mats = {}


def mat(name, rgb):
    if name in _mats:
        return _mats[name]
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = (rgb[0], rgb[1], rgb[2], 1.0)
        bsdf.inputs["Roughness"].default_value = 0.9
    m.diffuse_color = (rgb[0], rgb[1], rgb[2], 1.0)
    _mats[name] = m
    return m


def clear():
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.object.delete()


def box(name, size, center, material):
    """size=(x,y,z) 格；center=(x,y,z)。回傳物件（單一方盒，12 三角面）。"""
    bpy.ops.mesh.primitive_cube_add(size=1, location=center)
    o = bpy.context.active_object
    o.name = name
    o.scale = size
    bpy.ops.object.transform_apply(location=True, rotation=False, scale=True)
    o.data.materials.append(material)
    return o


def build(key, bones, parts, z0=0.0):
    """
    bones: [(骨名, 父骨或None, 頭(x,y,z), 尾(x,y,z))]
    parts: [(骨名, 零件名, size, center, 材質)]  同一骨的零件會合併成一個物件
    z0: 整體往下移的高度（人型原點取身體中心用）
    """
    path = os.path.join(OUT, f"SK_Mob_{key}.fbx")
    T = lambda c: (-c[1], -c[0], c[2])          # 面向 -Y/左 -X  →  面向 +X/左 +Y
    clear()

    arm_data = bpy.data.armatures.new(f"{key}_Skeleton")
    arm = bpy.data.objects.new(f"{key}_Armature", arm_data)
    bpy.context.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    arm.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    for name, parent, head, tail in bones:
        b = arm_data.edit_bones.new(name)
        h = T(head); t = T(tail)
        b.head = (h[0], h[1], h[2] - z0)
        b.tail = (t[0], t[1], t[2] - z0)
        if parent:
            b.parent = arm_data.edit_bones[parent]
    bpy.ops.object.mode_set(mode='OBJECT')

    objs = []
    for bone in [b[0] for b in bones]:
        group = []
        for (bn, pname, size, center, m) in parts:
            if bn != bone:
                continue
            cc = T(center)
            c = (cc[0], cc[1], cc[2] - z0)
            group.append(box(f"{key}_{bone}_{pname}", (size[1], size[0], size[2]), c, m))
        if not group:
            continue
        bpy.ops.object.select_all(action='DESELECT')
        for g in group:
            g.select_set(True)
        bpy.context.view_layer.objects.active = group[0]
        if len(group) > 1:
            bpy.ops.object.join()
        o = bpy.context.active_object
        o.name = f"{key}_{bone}"
        vg = o.vertex_groups.new(name=bone)
        vg.add([v.index for v in o.data.vertices], 1.0, 'REPLACE')
        mod = o.modifiers.new("Armature", 'ARMATURE')
        mod.object = arm
        o.parent = arm
        objs.append(o)

    bpy.ops.object.select_all(action='DESELECT')
    arm.select_set(True)
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.export_scene.fbx(
        filepath=path, use_selection=True,
        apply_unit_scale=True, apply_scale_options='FBX_SCALE_NONE',
        axis_forward='-Y', axis_up='Z',
        object_types={'ARMATURE', 'MESH'},
        use_mesh_modifiers=False, mesh_smooth_type='FACE',
        add_leaf_bones=False, bake_anim=False,
        primary_bone_axis='Y', secondary_bone_axis='X',
    )
    tris = sum(len(o.data.polygons) * 2 for o in objs)
    print(f"  + SK_Mob_{key}  bones={len(bones)}  ~tris={tris}")


# ── 1. 人型（NPC 全部 164 種種族共用）──────────────────────────────────────
# 站姿部位表（docs/設定-身體部位.md §二之二）：頭 1.7~2.0、軀幹 0.9~1.7（寬 ±0.25）、
# 臂 0.9~1.7（0.25~0.5）、腿 0~0.9（各 0.5 寬）。原點取身體中心（z0=1.0）：NPC 的位置
# 慣例＝身體中心（ANPCCharacter::GetBodyBoxTile 的 FeetTile = P.Y + PlayerH*0.5）。
def humanoid():
    skin = mat("Mob_Skin", (0.85, 0.65, 0.50))
    hair = mat("Mob_Hair", (0.25, 0.17, 0.10))
    cloth = mat("Mob_Cloth", (0.25, 0.42, 0.70))
    pants = mat("Mob_Pants", (0.28, 0.24, 0.20))
    bones = [
        ("root", None, (0, 0, 0.9), (0, 0, 1.0)),
        ("Torso", "root", (0, 0, 0.9), (0, 0, 1.7)),
        ("Head", "Torso", (0, 0, 1.7), (0, 0, 2.0)),
        ("ArmL", "Torso", (-0.375, 0, 1.7), (-0.375, 0, 0.9)),
        ("ArmR", "Torso", (0.375, 0, 1.7), (0.375, 0, 0.9)),
        ("LegL", "root", (-0.25, 0, 0.9), (-0.25, 0, 0.0)),
        ("LegR", "root", (0.25, 0, 0.9), (0.25, 0, 0.0)),
    ]
    parts = [
        ("Head", "skull", (0.40, 0.40, 0.24), (0, 0, 1.82), skin),
        ("Head", "hair", (0.42, 0.42, 0.06), (0, 0.0, 1.97), hair),
        ("Head", "nose", (0.08, 0.08, 0.08), (0, -0.24, 1.80), skin),
        ("Torso", "chest", (0.50, 0.30, 0.80), (0, 0, 1.30), cloth),
        ("ArmL", "arm", (0.25, 0.25, 0.80), (-0.375, 0, 1.30), skin),
        ("ArmR", "arm", (0.25, 0.25, 0.80), (0.375, 0, 1.30), skin),
        ("LegL", "leg", (0.25, 0.30, 0.90), (-0.25, 0, 0.45), pants),
        ("LegR", "leg", (0.25, 0.30, 0.90), (0.25, 0, 0.45), pants),
    ]
    build("Humanoid", bones, parts, z0=1.0)


# ── 2. 獸類（頭、軀幹、四肢 三段通用）─────────────────────────────────────
def beast_bones(neck_z, torso_y):
    return [
        ("root", None, (0, 0, 0.1), (0, 0, 0.2)),
        ("Torso", "root", (0, torso_y, neck_z), (0, torso_y, neck_z + 0.2)),
        ("Head", "Torso", (0, -0.4, neck_z), (0, -0.6, neck_z)),
        ("Limbs", "root", (0, 0, 0.3), (0, 0, 0.0)),
    ]


def legs(parts, m, xs, ys, w, h):
    for x in xs:
        for y in ys:
            parts.append(("Limbs", "leg", (w, w, h), (x, y, h / 2), m))


# 魔獸·近戰（紅）：一般敵人 1×1 格（寬 1、高 1）。低伏的狼形，爪與尾。
def beast_melee():
    body = mat("Mob_MeleeBody", (0.90, 0.15, 0.15))
    dark = mat("Mob_MeleeDark", (0.45, 0.06, 0.06))
    white = mat("Mob_White", (0.95, 0.92, 0.85))
    bones = beast_bones(0.7, 0.05)
    parts = [
        ("Torso", "body", (0.50, 0.80, 0.40), (0, 0.10, 0.60), body),
        ("Torso", "tail", (0.12, 0.35, 0.12), (0, 0.65, 0.70), dark),
        ("Head", "skull", (0.40, 0.34, 0.34), (0, -0.50, 0.78), body),
        ("Head", "snout", (0.22, 0.20, 0.18), (0, -0.74, 0.72), dark),
        ("Head", "earL", (0.08, 0.08, 0.14), (-0.14, -0.45, 1.00), dark),
        ("Head", "earR", (0.08, 0.08, 0.14), (0.14, -0.45, 1.00), dark),
        ("Head", "fang", (0.14, 0.04, 0.06), (0, -0.84, 0.62), white),
    ]
    legs(parts, dark, (-0.22, 0.22), (-0.20, 0.40), 0.14, 0.40)
    build("Beast_Melee", bones, parts)


# 魔獸·遠程（橙）：瘦長，頭頂浮一顆發光球（投射物來源）。
def beast_ranged():
    body = mat("Mob_RangedBody", (0.90, 0.50, 0.10))
    dark = mat("Mob_RangedDark", (0.50, 0.25, 0.05))
    glow = mat("Mob_RangedGlow", (1.00, 0.85, 0.30))
    bones = beast_bones(0.75, 0.05)
    parts = [
        ("Torso", "body", (0.38, 0.70, 0.36), (0, 0.10, 0.62), body),
        ("Torso", "neck", (0.16, 0.16, 0.30), (0, -0.28, 0.85), body),
        ("Head", "skull", (0.30, 0.30, 0.28), (0, -0.36, 1.02), body),
        ("Head", "orb", (0.18, 0.18, 0.18), (0, -0.36, 1.32), glow),
        ("Head", "beak", (0.10, 0.18, 0.08), (0, -0.56, 0.98), dark),
    ]
    legs(parts, dark, (-0.16, 0.16), (-0.10, 0.30), 0.10, 0.44)
    build("Beast_Ranged", bones, parts)


# 魔獸·巡邏（藍紫）：又長又低，背上一排棘刺。
def beast_patrol():
    body = mat("Mob_PatrolBody", (0.35, 0.25, 0.80))
    dark = mat("Mob_PatrolDark", (0.18, 0.12, 0.45))
    spike = mat("Mob_PatrolSpike", (0.80, 0.80, 0.95))
    bones = beast_bones(0.65, 0.05)
    parts = [
        ("Torso", "body", (0.44, 1.00, 0.36), (0, 0.10, 0.58), body),
        ("Torso", "tail", (0.14, 0.40, 0.12), (0, 0.80, 0.55), dark),
    ]
    for i, y in enumerate((-0.15, 0.10, 0.35)):
        parts.append(("Torso", f"spike{i}", (0.08, 0.10, 0.20), (0, y, 0.86), spike))
    parts += [
        ("Head", "skull", (0.36, 0.34, 0.30), (0, -0.55, 0.64), body),
        ("Head", "snout", (0.20, 0.20, 0.14), (0, -0.78, 0.58), dark),
        ("Head", "eye", (0.28, 0.04, 0.05), (0, -0.72, 0.72), spike),
    ]
    legs(parts, dark, (-0.22, 0.22), (-0.30, 0.45), 0.12, 0.40)
    build("Beast_Patrol", bones, parts)


# 魔獸·重裝（暗紅）：重型 2×2 格（寬 2、高 2），牛頭熊身，頭上雙角。
def beast_heavy():
    body = mat("Mob_HeavyBody", (0.55, 0.08, 0.08))
    dark = mat("Mob_HeavyDark", (0.28, 0.04, 0.04))
    horn = mat("Mob_HeavyHorn", (0.90, 0.88, 0.78))
    bones = [
        ("root", None, (0, 0, 0.4), (0, 0, 0.6)),
        ("Torso", "root", (0, 0.1, 1.2), (0, 0.1, 1.8)),
        ("Head", "Torso", (0, -0.7, 1.4), (0, -1.0, 1.4)),
        ("Limbs", "root", (0, 0, 0.9), (0, 0, 0.0)),
    ]
    parts = [
        ("Torso", "body", (1.50, 1.50, 0.90), (0, 0.15, 1.35), body),
        ("Torso", "hump", (0.90, 0.80, 0.40), (0, -0.10, 1.95), dark),
        ("Torso", "tail", (0.20, 0.50, 0.20), (0, 1.15, 1.40), dark),
        ("Head", "skull", (0.90, 0.70, 0.80), (0, -0.95, 1.45), body),
        ("Head", "snout", (0.50, 0.30, 0.40), (0, -1.40, 1.30), dark),
        ("Head", "hornL", (0.14, 0.14, 0.50), (-0.50, -0.90, 2.05), horn),
        ("Head", "hornR", (0.14, 0.14, 0.50), (0.50, -0.90, 2.05), horn),
    ]
    legs(parts, dark, (-0.55, 0.55), (-0.55, 0.65), 0.40, 0.90)
    build("Beast_Heavy", bones, parts)


# 白獸通用三段（頭、軀幹、四肢；之後 61 種各自換模，部位 Id 不變）：鹿形中型四足，淺褐色。
def white_beast():
    body = mat("Mob_WhiteBody", (0.72, 0.58, 0.40))
    belly = mat("Mob_WhiteBelly", (0.92, 0.86, 0.74))
    dark = mat("Mob_WhiteDark", (0.35, 0.26, 0.18))
    bones = beast_bones(0.9, 0.0)
    parts = [
        ("Torso", "body", (0.45, 0.95, 0.45), (0, 0.10, 0.80), body),
        ("Torso", "belly", (0.40, 0.80, 0.08), (0, 0.10, 0.60), belly),
        ("Torso", "tail", (0.10, 0.15, 0.12), (0, 0.65, 0.95), belly),
        ("Torso", "neck", (0.18, 0.20, 0.35), (0, -0.40, 1.05), body),
        ("Head", "skull", (0.24, 0.30, 0.22), (0, -0.52, 1.28), body),
        ("Head", "snout", (0.14, 0.14, 0.12), (0, -0.72, 1.22), dark),
        ("Head", "earL", (0.06, 0.06, 0.14), (-0.12, -0.46, 1.44), dark),
        ("Head", "earR", (0.06, 0.06, 0.14), (0.12, -0.46, 1.44), dark),
    ]
    legs(parts, dark, (-0.16, 0.16), (-0.25, 0.45), 0.10, 0.58)
    build("WhiteBeast", bones, parts)


if __name__ == "__main__":
    print("generate_mobs: 輸出到", OUT)
    humanoid()
    beast_melee()
    beast_ranged()
    beast_patrol()
    beast_heavy()
    white_beast()
    print("done")
