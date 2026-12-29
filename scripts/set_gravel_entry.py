# 把 Poly Haven 落葉礫石材質（M_TileTex_LeafGravel）設給 DA_TileMaterialRegistry 的 Gravel(36)
import unreal
reg = unreal.load_asset('/Game/Data/DA_TileMaterialRegistry')
mat = unreal.load_asset('/Game/Terrain/Materials/M_TileTex_LeafGravel')
entries = list(reg.get_editor_property('entries'))
e = entries[36]
e.set_editor_property('surface_material', mat)
entries[36] = e
reg.set_editor_property('entries', entries)
unreal.EditorAssetLibrary.save_asset('/Game/Data/DA_TileMaterialRegistry', only_if_is_dirty=False)
unreal.log('[TileTex] Result: Gravel 已指向 M_TileTex_LeafGravel')
