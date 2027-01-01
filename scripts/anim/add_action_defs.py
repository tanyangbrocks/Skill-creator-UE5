"""把 action_map.py 標為『action』、但 ActionDef.cpp 還沒有同名動作的槽位，補成 ActionDef 條目。
用法：python -I scripts/anim/add_action_defs.py [--apply]   （預設只預覽）
AnimKey＝該槽位主選動作名的駝峰寫法（同 apply_action_keys.py），Slot／混合時間／鎖移動寫在下面的 SPEC。
只新增條目，不改既有條目；可重複執行（已存在的 Id 略過）。只改 ActionDef.cpp，不改 .h。
"""
import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from action_map import G
from sync_mixamo_actions import anim_key

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
CPP = os.path.join(ROOT, "Source", "SkillCreatorCore", "Private", "ActionDef.cpp")
ALIAS_DONE = {"tool_mine", "tool_axe", "status_sleep"}   # 已由 mine、chop、sleep 涵蓋

# Id: (槽位 U 上半身／F 全身, 淡入, 淡出, 鎖移動)。上半身＝腿照常走跑；全身＝動作自己帶腳步（踢、旋風、踏地）
SPEC = {
    "cast_form_combo":   ("U", 0.08, 0.2),
    "cast_form_whirl":   ("F", 0.1, 0.25),
    "cast_form_fan":     ("U", 0.08, 0.2),
    "unarmed_kick":      ("F", 0.08, 0.2),
    "sword_slash":       ("U", 0.08, 0.2),
    "sword_thrust":      ("U", 0.08, 0.2),
    "sword_heavy":       ("U", 0.1, 0.25),
    "sword_draw":        ("U", 0.1, 0.15),
    "sword_react":       ("U", 0.05, 0.15),
    "greatsword_attack": ("U", 0.1, 0.25),
    "greatsword_draw":   ("U", 0.1, 0.15),
    "cast_form_smash":   ("U", 0.1, 0.25),
    "cast_form_chop":    ("U", 0.1, 0.2),
    "whip_fan_light":    ("U", 0.08, 0.2),
    "tool_dig":          ("U", 0.1, 0.15),
    "bow_shoot":         ("U", 0.1, 0.2),
    "bow_equip":         ("U", 0.1, 0.15),
    "gun_fire":          ("U", 0.05, 0.15),
    "gun_equip":         ("U", 0.1, 0.15),
    "cast_area":         ("F", 0.1, 0.25),
    "cast_buff":         ("U", 0.15, 0.2),
    "cast_weapon":       ("U", 0.1, 0.2),
}

slots = {s["id"]: s for _, _, sl in G for s in sl}
src = open(CPP, encoding="utf-8").read()
have = set(re.findall(r'A\(TEXT\("([\w.]+)"\)', src))
need = [s["id"] for _, _, sl in G for s in sl
        if s["wire"] == "action" and s["id"] not in have and s["id"] not in ALIAS_DONE]
missing_spec = [i for i in need if i not in SPEC]
if missing_spec:
    sys.exit("SPEC 缺這些槽位的設定：%s" % missing_spec)

lines = []
for i in need:
    s = slots[i]
    slot, bi, bo = SPEC[i]
    key = s.get("own_key") or anim_key(s["clips"][0])
    note = s["use"] + ("（借用：" + s["note"] + "）" if s["status"] == "borrow" else "")
    lines.append('                V.Add(A(TEXT("%s"), TEXT("%s"), %s, %sf, %sf, false, TEXT("%s")));' % (i, key, slot, bi, bo, note.replace('"', "'")))

print("要新增 %d 個：" % len(lines))
print("\n".join(lines))
anchor = '                V.Add(A(TEXT("sleep"),'
if anchor not in src:
    sys.exit("找不到插入位置（sleep 那一行）")
idx = src.index(anchor)
end = src.index("\n", idx) + 1
out = src[:end] + "                // 對照表補齊（add_action_defs.py）：各武器類別與施放形式的動作；之後依武器類別用 <Id>.<武器類別> 變體\n" + "\n".join(lines) + "\n" + src[end:]
if "--apply" in sys.argv and lines:
    open(CPP, "w", encoding="utf-8", newline="").write(out)
    print("已寫入", CPP)
