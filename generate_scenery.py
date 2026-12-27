"""
generate_scenery.py — Blender 5.1 headless：結構／群系元件佔位模型（不碰 generate_models.py）

Run:
    & "C:\Program Files\Blender Foundation\Blender 5.1\blender.exe" --background --python "<repo>\generate_scenery.py"

輸出：<repo 根>\asset\3d\generated_scenery\SM_*.fbx（已存在的檔案跳過；刪除後重跑才重生）
匯入：scripts\run-editor-python.ps1 import_scenery.py
尺寸：1 Blender 單位＝1 公尺＝1 格；裝飾原點在底面中心，可放置物原點在中心（對齊引擎 Cube 的樞紐）。
"""
import bpy, os, math, random

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(os.environ.get('SC_REPO_ROOT', HERE), 'asset', '3d', 'generated_scenery')
os.makedirs(OUT, exist_ok=True)

def act(): return bpy.context.view_layer.objects.active
def clear():
    bpy.ops.object.select_all(action='SELECT'); bpy.ops.object.delete()
def tf(o):
    bpy.context.view_layer.objects.active = o
    bpy.ops.object.select_all(action='DESELECT'); o.select_set(True)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True); return o
def box(sx, sy, sz, x=0, y=0, z=0):
    bpy.ops.mesh.primitive_cube_add(size=1, location=(x, y, z)); o = act(); o.scale = (sx, sy, sz); return tf(o)
def cyl(r, h, v=8, x=0, y=0, z=0, rot=None):
    bpy.ops.mesh.primitive_cylinder_add(vertices=v, radius=r, depth=h, location=(x, y, z)); o = act()
    if rot: o.rotation_euler = rot
    return tf(o)
def cone(r1, r2, h, v=6, x=0, y=0, z=0):
    bpy.ops.mesh.primitive_cone_add(vertices=v, radius1=r1, radius2=r2, depth=h, location=(x, y, z)); return tf(act())
def ico(r, x=0, y=0, z=0, sub=1, sc=(1, 1, 1)):
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=sub, radius=r, location=(x, y, z)); o = act(); o.scale = sc; return tf(o)
def join():
    bpy.ops.object.select_all(action='SELECT'); bpy.ops.object.join(); return act()
def export(name):
    path = os.path.join(OUT, f"SM_{name}.fbx")
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, apply_unit_scale=True,
        apply_scale_options='FBX_SCALE_NONE', axis_forward='-Z', axis_up='Y',
        use_mesh_modifiers=True, mesh_smooth_type='FACE', add_leaf_bones=False, bake_anim=False)
    print("  OK SM_" + name)

# ── 裝飾（原點在底面中心）────────────────────────────────────────
def rock():       # 約 0.6 格寬
    ico(0.3, z=0.18, sc=(1, 0.85, 0.6)); ico(0.16, x=0.28, y=0.1, z=0.1, sc=(1, 1, 0.7))
def mushroom():   # 約 0.5 格高
    cyl(0.06, 0.3, 8, z=0.15); cone(0.28, 0.02, 0.2, 10, z=0.38)
def cactus():     # 約 1.2 格高
    cyl(0.14, 1.2, 8, z=0.6); cyl(0.07, 0.4, 6, x=0.22, z=0.55); box(0.22, 0.1, 0.1, x=0.13, z=0.35)
    cyl(0.07, 0.35, 6, x=-0.22, z=0.8); box(0.22, 0.1, 0.1, x=-0.13, z=0.62)
def crystal():    # 約 0.9 格高
    cone(0.18, 0.0, 0.9, 6, z=0.45)
    c = cone(0.12, 0.0, 0.6, 6, x=0.2, y=0.05, z=0.3); c.rotation_euler = (0, 0.3, 0); tf(c)
    c = cone(0.1, 0.0, 0.5, 6, x=-0.18, y=-0.05, z=0.25); c.rotation_euler = (0, -0.3, 0); tf(c)
def weed():       # 雜草叢，約 0.4 格高
    random.seed(3)
    for i in range(7):
        a = i * 2 * math.pi / 7; c = cone(0.04, 0.0, 0.4, 4, x=math.cos(a) * 0.12, y=math.sin(a) * 0.12, z=0.2)
        c.rotation_euler = (math.sin(a) * 0.35, -math.cos(a) * 0.35, 0); tf(c)
# ── 可放置物（原點在中心，約 1 格見方，對齊引擎 Cube）────────────
def chest():
    box(0.9, 0.6, 0.45, z=-0.275); box(0.9, 0.6, 0.2, z=0.0)
    cyl(0.3, 0.9, 10, z=0.0, rot=(0, math.pi / 2, 0)); box(0.08, 0.64, 0.5, x=0.3, z=-0.2); box(0.08, 0.64, 0.5, x=-0.3, z=-0.2)
    box(0.1, 0.05, 0.12, y=-0.32, z=-0.05)
def workbench():
    box(1.0, 0.7, 0.12, z=0.3)
    for sx in (-1, 1):
        for sy in (-1, 1): box(0.12, 0.12, 0.78, x=sx * 0.4, y=sy * 0.27, z=-0.1)
    box(0.8, 0.5, 0.06, z=-0.25); box(0.15, 0.04, 0.3, x=0.25, y=-0.1, z=0.5)
def furnace():
    box(0.9, 0.9, 0.9); box(0.5, 0.05, 0.3, y=-0.46, z=-0.1); box(0.3, 0.3, 0.25, z=0.55)
    cyl(0.12, 0.3, 8, z=0.8)
def anvil():
    box(0.5, 0.5, 0.15, z=-0.4); box(0.3, 0.3, 0.3, z=-0.2); box(0.9, 0.35, 0.2, z=0.0)
    cone(0.17, 0.02, 0.35, 6, x=0.62, z=0.0).rotation_euler = (0, math.pi / 2, 0)
# ── 碎片（原點在中心，約 1 格見方，遊戲內縮到 0.15）──────────────
def debris():
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=0.45); o = act()
    random.seed(7)
    for v in o.data.vertices:
        v.co.x *= random.uniform(0.7, 1.15); v.co.y *= random.uniform(0.7, 1.15); v.co.z *= random.uniform(0.7, 1.15)
    tf(o)

ITEMS = {'Rock_Small': rock, 'Mushroom_Red': mushroom, 'Cactus': cactus, 'Crystal_Blue': crystal, 'Weed_Grass': weed,
         'Chest': chest, 'Workbench': workbench, 'Furnace': furnace, 'Anvil': anvil, 'Debris': debris}
for name, fn in ITEMS.items():
    if os.path.exists(os.path.join(OUT, f"SM_{name}.fbx")): print("  skip SM_" + name); continue
    clear(); fn(); join(); export(name)
