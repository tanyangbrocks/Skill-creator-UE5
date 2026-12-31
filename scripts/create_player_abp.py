"""建立玩家動畫藍圖的「空殼」資產 /Game/Characters/Player/ABP_Player（父類＝UCharacterAnimInstance，骨架＝玩家骨架）。
電腦端自動執行：scripts\\run-editor-python.ps1 scripts\\create_player_abp.py（不需要開 Editor、不需要手動操作）
殼建好之後，圖表內容要手動做一次（做法見 docs/動作/動畫藍圖做法.md）；圖表做完存檔，遊戲就會自動改用動畫藍圖。
已存在就跳過，不會覆蓋你做好的圖表。
注意：Python API 名稱以 UE 5.9 為準，沒有實測過；如果 AnimBlueprintFactory 的欄位名稱不同，錯誤訊息會說明，請照訊息調整這支腳本。"""
import unreal

PKG = "/Game/Characters/Player"
NAME = "ABP_Player"
PARENT = "/Script/SkillCreatorRuntime.CharacterAnimInstance"

def main():
    path = f"{PKG}/{NAME}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.log(f"[ABP] 已存在，跳過：{path}")
        return
    mesh = unreal.load_asset(f"{PKG}/SK_Player")
    if not mesh:
        unreal.log_error("[ABP] 找不到 /Game/Characters/Player/SK_Player（玩家模型還沒匯入？）")
        return
    parent = unreal.load_class(None, PARENT)
    if not parent:
        unreal.log_error(f"[ABP] 找不到父類 {PARENT}（遊戲模組還沒編譯？）")
        return
    factory = unreal.AnimBlueprintFactory()
    factory.set_editor_property("target_skeleton", mesh.get_editor_property("skeleton"))
    factory.set_editor_property("parent_class", parent)
    asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, PKG, unreal.AnimBlueprint, factory)
    if asset:
        unreal.EditorAssetLibrary.save_loaded_asset(asset)
        unreal.log(f"[ABP] 已建立 {path}（空殼；圖表要照 docs/動作/動畫藍圖做法.md 做一次）")
    else:
        unreal.log_error("[ABP] 建立失敗")

main()
