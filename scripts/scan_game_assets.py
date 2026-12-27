"""
scan_game_assets.py — 掃描 /Game 下所有資產，輸出 docs/素材記錄/content-scan.json（素材記錄表的更新依據）

⚠️ 草稿：這支腳本是在沒有 UE5 的雲端環境寫的，**從未執行過**。函式與屬性名稱依 UE Python API 慣例，
   第一次執行如果出錯，請把 Output Log 的訊息貼回來修。

執行（不開 Editor 畫面）：
    scripts\\run-editor-python.ps1 scripts\\scan_game_assets.py

輸出每個資產一筆：
    path        /Game/...（物件路徑）
    class       資產類別（StaticMesh、SkeletalMesh、Texture2D、Material、AnimSequence、DataAsset、…）
    source      匯入來源檔（AssetImportData 記錄的原始檔名；程式化建立或在 Editor 手建的資產沒有）
    source_kind 依來源檔路徑推斷：generated（asset/3d/generated 或 asset/icons、skill-editor-icons 等本 repo 產生的）
                / external（來源檔在 repo 之外或其他資料夾）/ none（沒有來源檔：程式化建立、手建、引擎內容）
    size_bytes  檔案大小（取得不到為 -1）
雲端據此更新「蒼究素材記錄表」（docs/素材記錄/index.html）：判斷規則見該頁「欄位說明與更新方式」。
"""
import json
import os
import unreal

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)) if "__file__" in globals() else r"C:\SkillCreatorUE5\scripts",
                   "..", "docs", "素材記錄", "content-scan.json")
OUT = os.path.normpath(OUT)

REPO_GENERATED_HINTS = ("\\asset\\3d\\generated", "/asset/3d/generated", "\\asset\\icons", "/asset/icons",
                        "skill-editor-icons", "skill-editor-ui-bases")

ar = unreal.AssetRegistryHelpers.get_asset_registry()
ar.scan_paths_synchronous(["/Game"], True)
assets = ar.get_assets_by_path("/Game", recursive=True)

rows = []
for a in assets:
    path = str(a.get_editor_property("object_path")) if hasattr(a, "get_editor_property") else str(a.object_path)
    cls = str(a.asset_class_path.asset_name) if hasattr(a, "asset_class_path") else str(a.asset_class)
    source, size = "", -1
    try:
        obj = a.get_asset()
        idata = obj.get_editor_property("asset_import_data") if obj else None
        if idata:
            source = idata.get_first_filename() or ""
    except Exception:
        pass
    if not source:
        kind = "none"
    elif any(h in source for h in REPO_GENERATED_HINTS):
        kind = "generated"
    else:
        kind = "external"
    rows.append({"path": path, "class": cls, "source": source, "source_kind": kind, "size_bytes": size})

rows.sort(key=lambda r: r["path"])
os.makedirs(os.path.dirname(OUT), exist_ok=True)
with open(OUT, "w", encoding="utf-8") as f:
    json.dump({"count": len(rows), "assets": rows}, f, ensure_ascii=False, indent=1)
unreal.log("[scan_game_assets] %d 個資產 → %s" % (len(rows), OUT))
