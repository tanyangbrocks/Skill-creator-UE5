"""依武器類別的攻擊動作變體：一次寫進 ActionDef.cpp（<Id>.<武器類別>）與 asset/data/attack_anim_setup.json（手骨判定區間設定）。
用法：python -I scripts/anim/add_weapon_variants.py [--apply]   （預設只預覽）
武器類別 Id 來自 GripData.cpp；沒列在這裡的類別（工具類、槍、弓、投擲）沿用徒手攻擊動作。
可重複執行：已存在的動作 Id、已存在的動畫資產設定都略過。只改 ActionDef.cpp 與 JSON，不改 .h。
骨頭與峰值速度是 2027-01-02 用 UE 實量（AnimPose，取樣約 40 點）：見下方 CLIPS 註解；半徑（格）與播放速率是我補的【待決定】。
"""
import json, os, re, sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
CPP = os.path.join(ROOT, "Source", "SkillCreatorCore", "Private", "ActionDef.cpp")
JS = os.path.join(ROOT, "asset", "data", "attack_anim_setup.json")

# 動畫代號: (判定骨頭, 半徑格, 實量最快的手與速度)
CLIPS = {
    "StableSwordInwardSlash":       ("RightHand", 0.9, "右手 730cm/s @1.17s，全長 2.2s"),
    "StableSwordOutwardSlash":      ("RightHand", 0.9, "右手 776 @0.86s，全長 2.03s"),
    "ThrustSlash":                  ("RightHand", 0.8, "右手 680 @0.73s，全長 3.0s"),
    "SwordAndShieldAttack":         ("RightHand", 0.9, "右手 762 @0.43s，全長 1.0s"),
    "GreatSwordAttack":             ("LeftHand",  1.2, "左手 416／右手 403 @0.47s，全長 1.2s（雙手，取較快的）"),
    "GreatSwordSlash":              ("LeftHand",  1.2, "左手 688／右手 628 @0.57s，全長 1.27s（雙手，取較快的）"),
    "GreatSwordJumpAttack":         ("RightHand", 1.2, "右手 519 @1.03s（左手峰值在 0.05s 是起手，不算），全長 2.17s"),
    "StandingMeleeAttackDownward":  ("RightHand", 0.9, "右手 733 @0.83s，全長 2.27s"),
    "Smash":                        ("RightHand", 1.0, "右手 539 @1.0s，全長 3.0s"),
    "HeavyWeaponSwing":             ("RightHand", 1.2, "右手 390 @2.57s，全長 5.2s"),
    "SlashAdvance":                 ("LeftHand",  1.0, "左手 891／右手 489 @0.73s，全長 2.5s（動作是左手揮，借用）"),
    "StandingMeleeAttackHorizontal":("RightHand", 1.0, "右手 914 @0.97s，全長 2.4s"),
}

# 動作 Id → (動畫代號, 播放速率)。播放速率把 2～5 秒的 Mixamo 動作壓到約 1～1.5 秒，才像攻擊
VARIANTS = {
    "attack_light.sword":   ("StableSwordInwardSlash", 1.6),
    "attack_heavy.sword":   ("SwordAndShieldAttack", 1.0),
    "attack_light.blade":   ("StableSwordOutwardSlash", 1.5),
    "attack_heavy.blade":   ("SwordAndShieldAttack", 1.0),
    "attack_light.dagger":  ("ThrustSlash", 2.2),
    "attack_heavy.dagger":  ("StableSwordOutwardSlash", 1.6),
    "attack_light.halberd": ("GreatSwordAttack", 1.0),
    "attack_heavy.halberd": ("GreatSwordSlash", 1.0),
    "attack_air.halberd":   ("GreatSwordJumpAttack", 1.4),
    "attack_light.spear":   ("ThrustSlash", 2.2),
    "attack_heavy.spear":   ("GreatSwordAttack", 1.0),
    "attack_air.spear":     ("GreatSwordJumpAttack", 1.4),
    "attack_light.staff":   ("GreatSwordAttack", 1.0),
    "attack_heavy.staff":   ("GreatSwordSlash", 1.0),
    "attack_air.staff":     ("GreatSwordJumpAttack", 1.4),
    "attack_light.axe":     ("StandingMeleeAttackDownward", 1.6),
    "attack_heavy.axe":     ("Smash", 2.0),
    "attack_light.hammer":  ("Smash", 2.0),
    "attack_heavy.hammer":  ("HeavyWeaponSwing", 3.5),
    "attack_light.whip":    ("SlashAdvance", 1.8),
    "attack_heavy.whip":    ("StandingMeleeAttackHorizontal", 1.8),
    "attack_light.fan":     ("SlashAdvance", 1.8),
    "attack_heavy.fan":     ("StandingMeleeAttackHorizontal", 1.8),
}

src = open(CPP, encoding="utf-8").read()
have = set(re.findall(r'A[R]?\(TEXT\("([\w.]+)"\)', src))
new = {i: v for i, v in VARIANTS.items() if i not in have}
lines = []
for i, (key, rate) in new.items():
    cls = i.split(".", 1)[1]
    what = i.split(".", 1)[0]
    lines.append('                V.Add(AR(TEXT("%s"), TEXT("%s"), U, 0.1f, 0.2f, %sf, TEXT("%s（%s）；判定區間見 attack_anim_setup.json")));'
                 % (i, key, rate, {"attack_light": "輕攻擊", "attack_heavy": "重攻擊", "attack_air": "空中攻擊"}[what], cls))

# AR 輔助函式（帶播放速率）
helper_anchor = "        const TArray<FActionDef>& Table()"
need_helper = "FActionDef AR(" not in src
helper = ('        FActionDef AR(const TCHAR* Id, const TCHAR* Key, ESlot Slot, float In, float Out, float Rate, const TCHAR* Note)\n'
          '        {\n'
          '            FActionDef D = A(Id, Key, Slot, In, Out, false, Note); D.PlayRate = Rate; return D;\n'
          '        }\n')

cfg = json.load(open(JS, encoding="utf-8"))
have_assets = {a["asset"] for a in cfg["animations"]}
adds = []
for key in sorted({k for k, _ in new.values()}):
    asset = "/Game/Characters/Player/Anim/AS_" + key
    if asset in have_assets: continue
    bone, rad, note = CLIPS[key]
    adds.append({"asset": asset, "track": "MeleeWindow", "bone": bone, "radius_units": rad,
                 "window": {"mode": "auto_by_bone_speed", "peak_ratio": 0.5, "fallback_start_ratio": 0.3, "fallback_end_ratio": 0.6},
                 "_說明": "依武器類別的攻擊動作（add_weapon_variants.py）。實量：" + note + "。半徑是我補的【待決定】，武器比拳頭長所以比徒手大。"})

print("ActionDef 要新增 %d 個；判定設定要新增 %d 筆" % (len(lines), len(adds)))
print("\n".join(lines))
for a in adds: print(" +", a["asset"], a["bone"], a["radius_units"])
if "--apply" in sys.argv:
    out = src
    if need_helper and lines:
        out = out.replace(helper_anchor, helper + helper_anchor, 1)
    anchor = '                V.Add(A(TEXT("attack_air"),'
    if lines:
        idx = out.index(anchor); end = out.index("\n", idx) + 1
        out = out[:end] + "                // 依武器類別的攻擊變體（add_weapon_variants.py）：FindForWeapon 先找 <Id>.<武器類別>，沒有的類別沿用徒手\n" + "\n".join(lines) + "\n" + out[end:]
        open(CPP, "w", encoding="utf-8", newline="").write(out)
    if adds:
        cfg["animations"].extend(adds)
        open(JS, "w", encoding="utf-8", newline="").write(json.dumps(cfg, ensure_ascii=False, indent=2) + "\n")
    print("已寫入")
