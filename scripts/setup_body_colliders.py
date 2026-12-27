"""
setup_body_colliders.py — 骨架網格的 Physics Asset 與「骨頭→部位」對照檢查（docs/plan-動畫通知攻擊判定.md §八）

  .\\scripts\\run-editor-python.ps1 scripts\\setup_body_colliders.py

設定來源：asset/data/attack_anim_setup.json 的 skeletons（環境變數 ATTACK_SETUP_DATA 可指定別的檔）。
對每個骨架網格：
  1. 讀所有骨頭名，依 rules（正規表達式，由上往下第一個符合者）歸到部位 Id；part=null 的骨頭刻意不歸類。
  2. 檢查 required_parts 每個部位都至少有一根骨頭；列出沒歸到任何規則的骨頭。
  3. 自動建立 Physics Asset（SkeletalMeshEditorSubsystem.CreatePhysicsAsset）；已存在則略過（不覆蓋你手調過的）。
  4. 讀回 Physics Asset 的約束數當成「有幾個骨頭盒」的粗略驗證。
缺漏用例外回報（commandlet 非 0 結束）。⚠ Physics Asset 的身體列表 Python 讀不到，盒子大小不會自動調整，
要微調請在資料檔加每骨頭覆寫（尚未實作；階段 2）。
"""
import os, re, json
import unreal

def log(m): unreal.log("[BodyColliders] " + str(m))

def _find_data():
    p = os.environ.get("ATTACK_SETUP_DATA")
    if p: return p
    try: here = os.path.dirname(os.path.abspath(__file__))
    except NameError: here = os.path.join(unreal.Paths.project_dir(), "scripts")
    return os.path.join(here, "..", "asset", "data", "attack_anim_setup.json")

DRY = os.environ.get("ATTACK_SETUP_DRYRUN") == "1"   # 乾跑：只檢查骨頭對照，不建、不存任何資產
problems = []

def all_bones(mesh, anchor):
    """Python 沒有直接列骨頭的 API（SkeletonModifier 在 commandlet 讀不到）：從已知骨頭往上爬到最上層，再往下展開整棵樹"""
    if not anchor: return []
    try:
        top = anchor
        while True:
            par = mesh.get_bone_parent(top)
            if par is None or str(par) in ("", "None"): break
            top = str(par)
        out, stack = [], [top]
        while stack:
            b = stack.pop(0); out.append(str(b))
            stack += [str(c) for c in mesh.get_bone_children(b)]
        return out
    except Exception as e:
        return []

def main():
    path = _find_data()
    with open(path, encoding="utf-8") as f: cfg = json.load(f)
    sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
    for s in cfg["skeletons"]:
        mp = s["mesh"]
        mesh = unreal.EditorAssetLibrary.load_asset(mp)
        if not mesh: problems.append("找不到骨架網格 " + mp); continue
        bones = all_bones(mesh, s.get("anchor_bone"))
        if not bones: problems.append("%s 讀不到骨頭（資料檔 anchor_bone=%r 不存在？）" % (mp, s.get("anchor_bone"))); continue
        rules = [(re.compile(r["bone"], re.I), r.get("part")) for r in s["rules"]]
        parts = {}; unmatched = []
        for b in bones:
            hit = False
            for rx, part in rules:
                if rx.search(b):
                    hit = True
                    if part: parts.setdefault(part, []).append(b)
                    break
            if not hit: unmatched.append(b)
        missing = [p for p in s.get("required_parts", []) if p not in parts]
        log("%s：骨頭 %d 根；部位 %s" % (mp, len(bones), {k: len(v) for k, v in parts.items()}))
        if unmatched: log("  沒歸類的骨頭（%d）：%s" % (len(unmatched), unmatched[:20]))
        if missing: problems.append("%s 缺部位 %s（骨頭名與規則對不上）" % (mp, missing))
        if unmatched: problems.append("%s 有 %d 根骨頭沒對到任何規則" % (mp, len(unmatched)))
        pap = s.get("physics_asset")
        if not pap or DRY: continue
        if unreal.EditorAssetLibrary.does_asset_exist(pap):
            log("  Physics Asset 已存在，略過建立：" + pap)
        else:
            try:
                r = sub.create_physics_asset_at_path(mesh, pap, True)
                log("  建立 Physics Asset：%s" % r)
            except Exception as e:
                problems.append("%s 建立 Physics Asset 失敗：%r" % (mp, e))
        pa = unreal.EditorAssetLibrary.load_asset(pap)
        if pa:
            n = len(pa.get_constraints(False))
            log("  Physics Asset 約束 %d 個（骨頭盒約 %d 個）" % (n, n + 1))
            if n + 1 < s.get("min_boxes", 0):
                problems.append("%s 的 Physics Asset 盒子太少（%d < %d）：自動產生對這種網格不夠用，見資料檔 _說明" % (mp, n + 1, s["min_boxes"]))
            unreal.EditorAssetLibrary.save_loaded_asset(pa)
            unreal.EditorAssetLibrary.save_loaded_asset(mesh)
        else:
            problems.append("%s 的 Physics Asset 讀不回來" % mp)
    for p in problems: log("缺漏：" + p)
    if problems:
        raise RuntimeError("setup_body_colliders：%d 項缺漏（見上方 [BodyColliders] 缺漏）" % len(problems))
    log("全部完成，無缺漏")

main()
