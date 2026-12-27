"""
setup_attack_anims.py — 攻擊動畫的「近戰判定區間」通知，一鍵設定（docs/plan-動畫通知攻擊判定.md §八）

  .\\scripts\\run-editor-python.ps1 scripts\\setup_attack_anims.py
  乾跑（只算區間、不改資產）：環境變數 ATTACK_SETUP_DRYRUN=1

設定來源：asset/data/attack_anim_setup.json（環境變數 ATTACK_SETUP_DATA 可指定別的檔）。
對每個動畫：
  1. 區間：window.mode = "auto_by_bone_speed"→用掛球骨頭在每一幀的元件空間速度，取速度 ≥ 峰值×peak_ratio 的連續幀；
             "fixed"→用 start_ratio／end_ratio（動畫長度的比例）；自動失敗時退回 fallback_* 並在報告標示。
  2. 通知：在 track 軌道上放一個 notify_state_class（已存在就先清掉該軌道再放，可重複執行），
     並把 BoneName、RadiusUnits 寫進通知實例。
  3. 存檔。
任何缺漏（找不到動畫、找不到骨頭、通知類別沒編進來、回讀驗證失敗）都列在報告，並用「例外」讓 commandlet 以非 0 結束。
"""
import os, json
import unreal

def log(m): unreal.log("[AttackSetup] " + str(m))

def _find_data():
    p = os.environ.get("ATTACK_SETUP_DATA")
    if p: return p
    try: here = os.path.dirname(os.path.abspath(__file__))
    except NameError: here = os.path.join(unreal.Paths.project_dir(), "scripts")
    return os.path.join(here, "..", "asset", "data", "attack_anim_setup.json")

AL = unreal.AnimationLibrary
PE = unreal.AnimPoseExtensions
DRY = os.environ.get("ATTACK_SETUP_DRYRUN") == "1"
problems = []
report = []

def bone_track(anim, bone):
    """逐幀取骨頭元件空間位置：[(time, Vector)]"""
    n = AL.get_num_frames(anim)
    opts = unreal.AnimPoseEvaluationOptions()
    out = []
    for f in range(n):
        t = AL.get_time_at_frame(anim, f)
        pose = PE.get_anim_pose_at_time(anim, t, opts)
        out.append((t, PE.get_bone_pose(pose, bone, unreal.AnimPoseSpaces.WORLD).translation))
    return out

def auto_window(anim, bone, peak_ratio):
    tr = bone_track(anim, bone)
    if len(tr) < 3: return None
    sp = []
    for i in range(1, len(tr)):
        dt = max(tr[i][0] - tr[i-1][0], 1e-6)
        sp.append((tr[i][1] - tr[i-1][1]).length() / dt)   # 區間 i-1→i 的速度
    peak = max(sp)
    if peak <= 1e-3: return None
    pk = sp.index(peak)
    thr = peak * peak_ratio
    a = pk
    while a - 1 >= 0 and sp[a-1] >= thr: a -= 1
    b = pk
    while b + 1 < len(sp) and sp[b+1] >= thr: b += 1
    return tr[a][0], tr[b+1][0], peak

def main():
    path = _find_data()
    with open(path, encoding="utf-8") as f: cfg = json.load(f)
    log("設定檔 %s（乾跑=%s）" % (os.path.abspath(path), DRY))
    cls = None
    try: cls = unreal.load_class(None, cfg["notify_state_class"])
    except Exception as e: pass
    if cls is None and not DRY:
        problems.append("通知類別 %s 載不到（C++ 還沒編譯進來？）" % cfg["notify_state_class"])
    for a in cfg["animations"]:
        ap = a["asset"]
        anim = unreal.EditorAssetLibrary.load_asset(ap)
        if not anim: problems.append("找不到動畫 " + ap); continue
        length = anim.get_editor_property("sequence_length")
        bone = a["bone"]
        w = a.get("window", {})
        start = end = None; how = ""
        try:
            if w.get("mode") == "auto_by_bone_speed":
                r = auto_window(anim, bone, float(w.get("peak_ratio", 0.5)))
                if r: start, end, peak = r; how = "自動（手骨速度峰值 %.0f cm/s）" % peak
        except Exception as e:
            problems.append("%s 自動找區間失敗（骨頭 %s 不存在？）：%r" % (ap, bone, e))
        if start is None:
            fs = w.get("start_ratio", w.get("fallback_start_ratio")); fe = w.get("end_ratio", w.get("fallback_end_ratio"))
            if fs is None or fe is None:
                problems.append("%s 沒有區間（自動失敗且資料檔沒填 start_ratio／end_ratio）" % ap); continue
            start, end = fs * length, fe * length
            how = "固定比例" if w.get("mode") == "fixed" else "自動失敗，退回備用比例（請檢查）"
            if w.get("mode") != "fixed": problems.append("%s 自動區間失敗，用備用比例" % ap)
        dur = max(end - start, 1.0 / 60.0)
        report.append("%s：區間 %.3f~%.3f 秒（長 %.3f／動畫 %.3f）%s 骨頭=%s 半徑=%.2f格" % (ap, start, start + dur, dur, length, how, bone, a["radius_units"]))
        if DRY: continue
        track = a["track"]
        if track in [str(x) for x in AL.get_animation_notify_track_names(anim)]:
            AL.remove_animation_notify_events_by_track(anim, track)
        else:
            AL.add_animation_notify_track(anim, track)
        if cls is None: continue
        inst = AL.add_animation_notify_state_event(anim, track, start, dur, cls)
        inst.set_editor_property("bone_name", bone)
        inst.set_editor_property("radius_units", float(a["radius_units"]))
        # 回讀驗證
        evs = AL.get_animation_notify_events_for_track(anim, track)
        ok = len(evs) == 1
        if not ok: problems.append("%s 回讀通知數量=%d（應為 1）" % (ap, len(evs)))
        # 2026-12-27：只用 save_loaded_asset(anim) 時資產沒有被標成「已修改」，commandlet 不會真的寫檔
        # （AS_Punch.uasset 修改時間沒變、裡面沒有通知類別），所以強制存檔並檢查回傳值。
        try: anim.modify(True)
        except Exception: pass
        saved = unreal.EditorAssetLibrary.save_asset(ap, False)
        if not saved: problems.append("%s 存檔失敗" % ap)
    log("===== 報告 =====")
    for r in report: log(r)
    for p in problems: log("缺漏：" + p)
    if problems:
        raise RuntimeError("setup_attack_anims：%d 項缺漏（見上方 [AttackSetup] 缺漏）" % len(problems))
    log("全部完成，無缺漏")

main()
