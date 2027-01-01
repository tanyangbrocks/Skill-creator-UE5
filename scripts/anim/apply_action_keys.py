"""把 action_map.py 各槽位的「主選動作」填進 Source/SkillCreatorCore/Private/ActionDef.cpp 的 AnimKey。
用法：python -I scripts/anim/apply_action_keys.py [--apply]   （預設只預覽）
規則：槽位代號＝ActionDef 的動作 Id 才會填（mine、sleep 另有別名，見 ALIAS）；AnimKey＝主選動作名的駝峰寫法，
      同 sync_mixamo_actions.py 的 anim_key，也就是匯入後的資產名 AS_<AnimKey>。
      KEEP 內的動作不改（attack_basic 沿用現有 AS_Punch，否則測試與現有出拳會壞）。
只改 ActionDef.cpp 裡的字串，不改 .h；可重複執行。
"""
import os, re, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from action_map import G
from sync_mixamo_actions import anim_key

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
CPP = os.path.join(ROOT, "Source", "SkillCreatorCore", "Private", "ActionDef.cpp")
ALIAS = {"mine": "tool_mine", "chop": "tool_axe", "sleep": "status_sleep"}   # ActionDef Id → 對照表槽位代號
KEEP = {"attack_basic"}

slots = {s["id"]: s for _, _, sl in G for s in sl}
src = open(CPP, encoding="utf-8").read()
pat = re.compile(r'(V\.Add\(A\(TEXT\("([a-z_]+)"\),\s*TEXT\(")([A-Za-z0-9]*)("\))')
changed, skipped = [], []


def sub(m):
    aid, old = m.group(2), m.group(3)
    sid = ALIAS.get(aid, aid)
    if aid in KEEP:
        return m.group(0)
    s = slots.get(sid)
    if not s or not s["clips"]:
        skipped.append(aid)
        return m.group(0)
    key = s.get("own_key") or anim_key(s["clips"][0])
    if key != old:
        changed.append((aid, old, key))
    return m.group(1) + key + m.group(4)


out = pat.sub(sub, src)
for a, o, k in changed:
    print("%-14s %-8s → %s" % (a, o or "（空）", k))
print("要改 %d 個；沒有對應槽位、保持原樣：%s" % (len(changed), skipped or "無"))
if "--apply" in sys.argv and out != src:
    open(CPP, "w", encoding="utf-8", newline="").write(out)
    print("已寫入", CPP)
