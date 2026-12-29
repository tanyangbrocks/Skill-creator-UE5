# 地形變灰根因修正：Poly 法線貼圖用 TC_NORMALMAP（BC5 只存 R、G，B=0），材質的 Custom HLSL 直接讀 .rgb，
# 讀到 B=0 → z = -1 → 世界空間法線朝下，上表面幾乎只吃天光，變成暗灰。改成不壓縮的原始 RGBA8，B 才是真值。
import unreal
n = 0
for p in unreal.EditorAssetLibrary.list_assets('/Game/Terrain/Poly', recursive=True, include_folder=False):
    name = p.split('.')[0]
    if name.endswith('_Normal'):
        t = unreal.load_asset(name)
        t.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
        t.set_editor_property('srgb', False)
        unreal.EditorAssetLibrary.save_loaded_asset(t); n += 1
        print('Fixed ' + name)
print('Result: 修正法線貼圖 %d 張' % n)
