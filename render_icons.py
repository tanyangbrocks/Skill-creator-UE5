"""
render_icons.py — Blender 5.1 無頭腳本：把方塊／物品模型渲染成 64x64 圖示 PNG（與 3D 模型造型一致）

執行：
    & "C:\\Program Files\\Blender Foundation\\Blender 5.1\\blender.exe" --background --python render_icons.py

輸出（asset\\icons\\）：
    ICO_{EItemId 名稱}.png     ← 還沒有圖示的 EItemId（沿用 generate_models.py 的造型與 generate_icons.py 的慣例命名）
    ICO_Mat_{EMaterialType 名稱}.png ← 每個地形材質（Air 除外）；顏色取自 MaterialRegistry.cpp 的 GMatColors
已存在的 PNG 自動跳過；刪除後重跑才重生。匯入用 import_icons.py（會一併匯入 ICO_*）。
"""
import bpy, os, re, sys, math
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import generate_models as gm

OUT_DIR = os.path.join(HERE, "asset", "icons")   # 以本 repo 為準（import_icons.py 用 ICON_DIR 環境變數指過來）
SIZE = 64
BG = (18, 18, 24)

# ── 材質顏色與名稱（直接從原始碼讀，不手抄）──────────────────────────────
def read_materials():
    h = open(os.path.join(HERE, 'Source/SkillCreatorCore/Public/MaterialType.h'), encoding='utf8').read()
    body = h[h.index('enum class EMaterialType'):]
    body = body[body.index('{') + 1:body.index('Count')]
    body = re.sub(r'//.*', '', body)
    names = re.findall(r'([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(\d+)', body)
    c = open(os.path.join(HERE, 'Plugins/VoxelWorld/Source/VoxelWorld/Private/MaterialRegistry.cpp'), encoding='utf8').read()
    c = c[c.index('GMatColors[]'):]
    c = c[:c.index('};')]
    cols = [tuple(float(x.rstrip('f')) for x in m) for m in
            re.findall(r'FLinearColor\(\s*([\d.]+f?)\s*,\s*([\d.]+f?)\s*,\s*([\d.]+f?)\s*,\s*([\d.]+f?)\s*\)', c)]
    return [(n, int(v), cols[int(v)]) for n, v in names if 0 < int(v) < len(cols)]

MAT_ITEM_KEY = {  # EItemId 後綴 → EMaterialType 名稱
    'Tin': 'Ore_Tin', 'Lead': 'Ore_Lead', 'Silver': 'Ore_Silver', 'Tungsten': 'Ore_Tungsten',
    'Platinum': 'Ore_Platinum', 'Diamond': 'Ore_Diamond', 'Sulfur': 'Ore_Sulfur', 'Magnetite': 'Ore_Magnetite',
    'Copper': 'Ore_Copper', 'Iron': 'Ore_Iron', 'Gold': 'Ore_Gold', 'Obsidian': 'Obsidian', 'Brick': 'Brick',
    'Sandstone': 'Sandstone', 'Permafrost': 'Permafrost', 'AncientStone': 'Ancient_Stone', 'Gravel': 'Gravel',
    'Glass': 'Glass', 'Snow': 'Snow', 'RedClay': 'Red_Clay', 'Moss': 'Moss', 'GlowFungus': 'Glow_Fungus',
    'Crystal': 'Crystal', 'Limestone': 'Limestone',
}
WOOD = (0.70, 0.47, 0.24); STEEL = (0.62, 0.64, 0.70); DARK = (0.07, 0.07, 0.08); FLAME = (1.0, 0.65, 0.15)
FILL = {'ToolIronBucket': (0.08, 0.08, 0.10), 'ToolWaterBucket': (0.10, 0.40, 0.90),
        'ToolLavaBucket': (1.0, 0.35, 0.10), 'ToolMudBucket': (0.30, 0.22, 0.12)}

MATS = {}
def mat_color(rgb):
    key = tuple(round(x, 3) for x in rgb)
    if key not in MATS:
        m = bpy.data.materials.new('c')
        m.diffuse_color = (*rgb, 1.0)
        MATS[key] = m
    return MATS[key]

def item_main_color(name, matcol):
    suffix = None
    for pre in ('Ore', 'Ingot', 'Fragment', 'Block', 'Material'):
        if name.startswith(pre):
            suffix = name[len(pre):]; break
    if suffix:
        suffix = suffix.replace('Raw', '')
        if suffix in MAT_ITEM_KEY:
            c = matcol[MAT_ITEM_KEY[suffix]][:3]
            return tuple(min(1.0, x * 1.15) for x in c) if name.startswith('Ingot') else c
    return {'MaterialCharcoal': (0.14, 0.14, 0.16), 'MaterialFlint': (0.36, 0.38, 0.42),
            'MaterialSpiderSilk': (0.93, 0.93, 0.93), 'WeaponWoodSword': WOOD,
            'PlaceableBed': (0.62, 0.30, 0.25),
            'CoinCopper1': (0.72, 0.45, 0.25), 'CoinCopper2': (0.80, 0.50, 0.28), 'CoinCopper3': (0.90, 0.58, 0.30),
            'CoinMana1': (0.95, 0.95, 0.95), 'CoinMana2': (0.4, 0.9, 0.5), 'CoinMana3': (0.35, 0.55, 1.0), 'CoinMana4': (0.7, 0.4, 0.95), 'CoinMana5': (0.95, 0.3, 0.3),
            'CoinSpirit1': (0.75, 0.9, 0.95), 'CoinSpirit2': (0.6, 0.85, 0.95), 'CoinSpirit3': (0.45, 0.8, 0.95), 'CoinSpirit4': (0.9, 0.95, 1.0), 'CoinTech': (0.85, 0.8, 0.4),
            'MaterialHide': (0.45, 0.30, 0.20), 'MaterialLeather': (0.60, 0.40, 0.20), 'MaterialGrassRope': (0.55, 0.65, 0.25), 'MaterialRope': (0.72, 0.62, 0.42), 'MaterialBottle': (0.75, 0.90, 0.92),
            'MaterialGunpowder': (0.25, 0.25, 0.28), 'ConsumableBomb': (0.18, 0.18, 0.20), 'BlockCrystalLamp': (0.80, 0.70, 1.00),
            'PlaceableFurnace': (0.50, 0.50, 0.52), 'PlaceableAnvil': (0.34, 0.35, 0.40),
            'ToolFlintSteel': (0.36, 0.38, 0.42), 'ConsumableTorch': WOOD}.get(name, (0.7, 0.7, 0.7))

def part_color(obj_name, main, item):
    n = obj_name
    if n.startswith('Dark'): return DARK
    if n.startswith('Flame'): return FLAME
    if n.startswith('Metal'): return STEEL
    if n.startswith('Fill'): return FILL.get(item, main)
    if n.startswith('Stick'): return WOOD
    if n.startswith('Head'): return (0.25, 0.17, 0.10)
    if n.startswith('Stone'): return (0.36, 0.38, 0.42)
    if n.startswith('Body') and 'Bucket' in item: return (0.55, 0.57, 0.63)
    return main

def setup_scene():
    sc = bpy.context.scene
    sc.render.engine = 'BLENDER_WORKBENCH'
    sc.render.resolution_x = sc.render.resolution_y = SIZE
    sc.render.film_transparent = False
    sc.render.image_settings.file_format = 'PNG'
    sc.render.image_settings.color_mode = 'RGB'
    sc.view_settings.view_transform = 'Standard'
    sh = sc.display.shading
    sh.light = 'STUDIO'; sh.color_type = 'MATERIAL'
    sh.show_object_outline = True; sh.object_outline_color = (0, 0, 0)
    sc.display.render_aa = '16'
    w = bpy.data.worlds.get('World') or bpy.data.worlds.new('World')
    sc.world = w
    w.color = tuple((c / 255.0) ** 2.2 for c in BG)
    return sc, None

def render_current(path, colorer):
    sc = bpy.context.scene
    cam = bpy.data.objects.new('Cam', bpy.data.cameras.new('Cam'))   # clear() 會連相機一起刪，每張重建
    cam.data.type = 'ORTHO'
    sc.collection.objects.link(cam); sc.camera = cam
    meshes = [o for o in sc.objects if o.type == 'MESH']
    for o in meshes:
        if not o.data.materials:        # 已在 join 前上色的零件（PART_HOOK）不重設
            o.data.materials.append(mat_color(colorer(o.name)))
    pts = [o.matrix_world @ Vector(c) for o in meshes for c in o.bound_box]
    lo = Vector((min(p.x for p in pts), min(p.y for p in pts), min(p.z for p in pts)))
    hi = Vector((max(p.x for p in pts), max(p.y for p in pts), max(p.z for p in pts)))
    ctr = (lo + hi) / 2
    d = Vector((1.0, -1.15, 0.9)).normalized()
    cam.location = ctr + d * 5
    cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler()
    cam.data.ortho_scale = max((hi - lo).length * 0.95, 1e-3)
    cam.data.clip_start, cam.data.clip_end = 0.01, 20
    sc.render.filepath = path
    bpy.ops.render.render(write_still=True)
    print('  ✓', os.path.basename(path))

def block_with_nuggets(ore_rgb, base_rgb):
    gm.clear()
    c = gm.box(0.10, 0.10, 0.10, n='Base'); gm.bev(c, w=0.006)
    for i, (x, y, z) in enumerate([(-0.02, -0.05, 0.02), (0.05, 0.02, -0.02), (0.0, 0.0, 0.05), (0.05, -0.02, 0.03), (-0.025, -0.05, -0.025)]):
        gm.box(0.03, 0.03, 0.03, x=x, y=y, z=z, n=f'Ore{i}')
    return base_rgb, ore_rgb

import subprocess
def keep(path):
    """已存在且（已進 git，或沒設 FORCE_ICONS）就保留；FORCE_ICONS=1 只會覆寫「還沒進 git」的檔（本腳本自己產生的）。"""
    if not os.path.exists(path): return False
    if not os.environ.get('FORCE_ICONS'): return True
    rel = os.path.relpath(path, HERE).replace('\\', '/')
    return subprocess.run(['git', 'ls-files', '--error-unmatch', rel], cwd=HERE, capture_output=True).returncode == 0

def main():
    os.makedirs(OUT_DIR, exist_ok=True)
    mats = read_materials()
    matcol = {n: col for n, _, col in mats}
    setup_scene()
    done = 0

    # 1) 沒有圖示的 EItemId：用 generate_models 的造型（hook 取代 FBX 匯出）
    cur = {}
    gm.EXPORT_HOOK = lambda name: render_current(cur['path'], lambda on: part_color(on, cur['main'], name))
    gm.PART_HOOK = lambda on: mat_color(part_color(on, cur['main'], cur['name']))
    for name, fn in gm.ITEMS.items():
        path = os.path.join(OUT_DIR, f'ICO_{name}.png')
        if keep(path): continue
        cur.update(path=path, name=name, main=item_main_color(name, matcol))
        fn(name); done += 1

    # 2) 每個地形材質
    gas = {'Fire', 'Steam', 'Mist', 'Miasma'}
    for name, val, col in mats:
        path = os.path.join(OUT_DIR, f'ICO_Mat_{name}.png')
        if keep(path): continue
        r, g, b, a = col
        k = max(0.0, 1.0 - a)             # 半透明材質往白色偏，圖示才看得出「透明」
        rgb = (r + (1 - r) * k * 0.6, g + (1 - g) * k * 0.6, b + (1 - b) * k * 0.6)
        if name.startswith('Ore_'):
            base, ore = block_with_nuggets(rgb, (0.50, 0.50, 0.50))
            render_current(path, lambda on: ore if on.startswith('Ore') else base)
        elif name in gas:
            gm.clear(); gm.sph(0.06, s=10, rn=7, n='Gas')
            render_current(path, lambda on: rgb)
        elif name == 'Torch':
            cur.update(path=path, name='Torch', main=WOOD)
            gm.gen_torch('Torch')
        else:
            gm.clear(); o = gm.box(0.10, 0.10, 0.10, n='Cube'); gm.bev(o, w=0.006)
            render_current(path, lambda on: rgb)
        done += 1
    print(f'完成：{done} 張')

main()
