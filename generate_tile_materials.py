"""
generate_tile_materials.py
為「登記表（DA_TileMaterialRegistry）沒有材質」的 EMaterialType 自動建立純色材質，並把登記表補到 EMaterialType::Count 格。

為什麼需要：
  登記表原本只有 17 格（ID 0~16）。ID 17 以後的材質沒有 Entry，會退回預設材質 M_Voxel；
  M_Voxel 只有一個 VertexColor 節點，而 GreedyMesher 把頂點色 R 當材質 ID（最大 50/255），
  所以那些材質會顯示成接近全黑。本腳本用 C++ 的顏色表（MaterialRegistry.cpp 的 GMatColors）
  建出和 M_Tile_Stone 同一種做法的純色不透明材質，顏色只維護 C++ 那一份。

用法（不用開 Editor 畫面，可重複執行；已有材質的格子不動、已存在的材質資產跳過）：
    UnrealEditor-Cmd.exe <uproject> -ExecutePythonScript=<本檔> -unattended -nullrhi -nosplash -NoSound
或在 Editor Python Console：
    py "C:\\SkillCreatorUE5\\_split\\generate_tile_materials.py"

限制：全部做成不透明（和現有 M_Tile_Water 一致）。玻璃、水晶、蛛網等 alpha<1 的材質之後若要半透明，
      要在材質資產改 Blend Mode，不是這支腳本的範圍。
"""

import os
import re
import unreal

HERE = os.path.dirname(os.path.abspath(__file__)) if "__file__" in globals() else r"C:\SkillCreatorUE5\_split"
MATERIAL_TYPE_H = os.path.join(HERE, "Source", "SkillCreatorCore", "Public", "MaterialType.h")
MATERIAL_REGISTRY_CPP = os.path.join(HERE, "Plugins", "VoxelWorld", "Source", "VoxelWorld", "Private", "MaterialRegistry.cpp")

REGISTRY_PATH = "/Game/Data/DA_TileMaterialRegistry"
DEST_PATH = "/Game/VoxelMaterials"


def read_text(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def parse_enum():
    """回傳 {id: 名稱}，不含 Count。"""
    text = read_text(MATERIAL_TYPE_H)
    m = re.search(r"enum class EMaterialType[^{]*\{(.*?)\n\};", text, re.S)
    if not m:
        raise RuntimeError("找不到 EMaterialType")
    result = {}
    for line in m.group(1).splitlines():
        code = line.split("//")[0]
        mm = re.match(r"\s*(\w+)\s*=\s*(\d+)\s*,?", code)
        if mm and mm.group(1) != "Count":
            result[int(mm.group(2))] = mm.group(1)
    return result


def parse_colors():
    """回傳 GMatColors 依序的 (r,g,b,a) 清單。"""
    text = read_text(MATERIAL_REGISTRY_CPP)
    m = re.search(r"GMatColors\[\]\s*=\s*\{(.*?)\n\};", text, re.S)
    if not m:
        raise RuntimeError("找不到 GMatColors")
    colors = []
    for line in m.group(1).splitlines():
        code = line.split("//")[0]
        mm = re.search(r"FLinearColor\(\s*([\d.]+)f?\s*,\s*([\d.]+)f?\s*,\s*([\d.]+)f?\s*,\s*([\d.]+)f?\s*\)", code)
        if mm:
            colors.append(tuple(float(mm.group(i)) for i in range(1, 5)))
    return colors


def make_material(name, rgb):
    """建立只有 BaseColor 的純色不透明材質（做法同現有 M_Tile_*）。"""
    asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
    mat = asset_tools.create_asset(name, DEST_PATH, unreal.Material, unreal.MaterialFactoryNew())
    if mat is None:
        return None
    mel = unreal.MaterialEditingLibrary
    expr = mel.create_material_expression(mat, unreal.MaterialExpressionConstant3Vector, -400, 0)
    expr.set_editor_property("constant", unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
    mel.connect_material_property(expr, "", unreal.MaterialProperty.MP_BASE_COLOR)
    try:
        mel.recompile_material(mat)
    except RuntimeError as ex:
        # 用 -nullrhi 執行時引擎不允許編譯材質；資產照存，著色器會在下次載入／cook 時編譯。
        print(f"  NOTE  {name}: 未能立即編譯（{str(ex)[:60]}...），仍已儲存")
    unreal.EditorAssetLibrary.save_asset(f"{DEST_PATH}/{name}", only_if_is_dirty=False)
    return mat


def main():
    names = parse_enum()
    colors = parse_colors()
    count = max(names.keys()) + 1
    print("=" * 50)
    print(f"generate_tile_materials: EMaterialType 共 {count} 種（含 Air），顏色表 {len(colors)} 筆")
    if len(colors) < count:
        raise RuntimeError(f"顏色表只有 {len(colors)} 筆，少於 {count}；先補 MaterialRegistry.cpp 的 GMatColors")

    reg = unreal.load_asset(REGISTRY_PATH)
    if not reg:
        raise RuntimeError(f"找不到 {REGISTRY_PATH}（先在 Editor 建立這個 UTileMaterialRegistry 資產）")

    old = list(reg.get_editor_property("entries"))
    entries = []
    created = reused = kept = 0
    for i in range(count):
        if i < len(old):
            e = old[i]
        else:
            e = unreal.TileMaterialEntry()
        entries.append(e)
        if i == 0:
            continue  # Air 不需要材質

        if e.get_editor_property("surface_material") is not None:
            kept += 1
            continue

        asset_name = f"M_Tile_{names[i]}"
        full = f"{DEST_PATH}/{asset_name}"
        if unreal.EditorAssetLibrary.does_asset_exist(full):
            mat = unreal.load_asset(full)
            reused += 1
        else:
            mat = make_material(asset_name, colors[i][:3])
            if mat is None:
                print(f"  FAIL  {asset_name}")
                continue
            created += 1
            print(f"  NEW   {asset_name:<34} RGB=({colors[i][0]:.2f},{colors[i][1]:.2f},{colors[i][2]:.2f})")
        e.set_editor_property("surface_material", mat)

    reg.set_editor_property("entries", entries)
    unreal.EditorAssetLibrary.save_asset(REGISTRY_PATH, only_if_is_dirty=False)
    print("=" * 50)
    print(f"Result: 登記表 {len(old)} → {len(entries)} 格；原本就有材質 {kept}、重用既有資產 {reused}、新建 {created}")
    print("=" * 50)


main()
