#!/usr/bin/env python3
"""刻印／動作編號覆蓋稽核：資料庫定義了哪些編號、執行端（runtime 程式碼）到底有沒有引用。
用法：python scripts/audit/engraving_coverage.py [--out 檔名]
定義來源：Plugins/AbilitySystem/.../TotemLibrary.cpp 的 Add(TEXT("id")...) 與 Engraving.cpp 的 BuildDefs。
引用來源：Source/SkillCreatorRuntime、Plugins/AbilitySystem（排除定義檔、Tests）中出現的 "id" 字串。
"""
import re, os, sys
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
def rd(p): return open(p, encoding='utf-8', errors='ignore').read()
defs = {}
for f in ('Plugins/AbilitySystem/Source/AbilitySystem/Private/TotemLibrary.cpp', 'Plugins/AbilitySystem/Source/AbilitySystem/Private/Engraving.cpp', 'Plugins/AbilitySystem/Source/AbilitySystem/Private/NodeContent.cpp'):
    t = rd(os.path.join(ROOT, f))
    for m in re.finditer(r'\bAdd\(\s*TEXT\("([a-z][a-z0-9_]+)"\)\s*,\s*TEXT\("([^"]*)"\)', t):
        defs.setdefault(m.group(1), (m.group(2), f.split('/')[-1]))
refs = {}
def scan(root, skip_names):
    for dp, dn, fn in os.walk(os.path.join(ROOT, root)):
        if any(x in dp for x in ('Intermediate', 'Binaries', 'Tests', 'VibeUE')): continue
        for f in fn:
            if not f.endswith(('.cpp', '.h')) or f in skip_names: continue
            t = rd(os.path.join(dp, f))
            for m in re.finditer(r'"([a-z][a-z0-9_]{3,})"', t):
                refs.setdefault(m.group(1), set()).add(f)
scan('Source/SkillCreatorRuntime', set())
scan('Plugins/AbilitySystem', {'TotemLibrary.cpp', 'Engraving.cpp', 'NodeContent.cpp', 'EngraveParams.cpp', 'SpellMigrator.cpp'})
rows = []
for k, (name, src) in sorted(defs.items()):
    r = refs.get(k, set())
    rows.append((k, name, src, sorted(r)))
def by_prefix(k):
    return sorted({f for lit, fs in refs.items() if len(lit) >= 6 and k.startswith(lit) and lit != k for f in fs})
none = []
for r in rows:
    if r[3]: continue
    pf = by_prefix(r[0])
    if pf: r[3].extend(['(前綴比對)' + x for x in pf])
    else: none.append(r)

out = ['定義 %d 個編號；執行端完全沒引用（含前綴比對）%d 個；有引用 %d 個' % (len(rows), len(none), len(rows) - len(none)), '']
out.append('== 完全沒被執行端引用（玩家放了可能沒有效果；要再確認是否走別的機制）==')
for k, n, s, _ in none: out.append('  %-30s %s  (%s)' % (k, n, s))
out.append('')
out.append('== 動作刻印 act_* 的引用情形 ==')
for k, n, s, r in rows:
    if k.startswith('act_'): out.append('  %-28s %s  引用於：%s' % (k, n, ', '.join(r) or '（無）'))
# --check：比對面板「尚未實作」清單（NodeContent.cpp 的 IsUnimplementedModifier）與腳本算出的「執行端沒引用的修飾刻印」
EDITOR_SUGAR = {'green_call_container', 'act_attach_mark'}   # 編輯器轉換層處理，不走執行端字串
REMOVED = {'blue_condition_trigger', 'orange_prop_change', 'yellow_use_condition', 'purple_discover', 'purple_bullet_ctrl', 'purple_fps'}
if '--check' in sys.argv:
    nc = rd(os.path.join(ROOT, 'Plugins/AbilitySystem/Source/AbilitySystem/Private/NodeContent.cpp'))
    blk = nc[nc.index('bool FNodeContentLowering::IsUnimplementedModifier'):]
    blk = blk[:blk.index('return Unimpl.Contains')]
    listed = set(re.findall(r'TEXT\("([a-z][a-z0-9_]+)"\)', blk))
    # 修飾刻印＝不是 act_*，且名稱不是舊式圖騰編號（沒有底線前綴色名的算圖騰）
    colors = ('white_', 'red_', 'orange_', 'yellow_', 'green_', 'blue_', 'purple_', 'law_')
    actual = {k for k, *_ in none if k.startswith(colors)} - EDITOR_SUGAR - REMOVED
    print('\n== 面板「尚未實作」清單比對 ==')
    print('清單有、腳本沒算到（可能已實作，請確認後移出清單）：', sorted(listed - actual) or '無')
    print('腳本算到、清單沒有（新增刻印漏登記，或誤判）：', sorted(actual - listed) or '無')
    sys.exit(0 if listed == actual else 1)
txt = '\n'.join(out)
print(txt)
if '--out' in sys.argv: open(sys.argv[sys.argv.index('--out') + 1], 'w', encoding='utf-8').write(txt)
