#!/usr/bin/env python3
"""把 UE_LOG(LogTemp, 等級, TEXT("[前綴] ...")) 搬到 SC_DIAG(前綴, 等級, TEXT("..."))。docs/plan-log管理器.md P1。
用法：python scripts/log/migrate_ue_log.py [--apply] [--skip 檔名,檔名]
預設只列差異（dry-run）；--apply 才寫檔。沒有 [前綴] 的 UE_LOG 與不相依 SkillCreatorCore 的模組只列清單，不動。
"""
import re, os, sys, collections
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
LV = {'Log': 'Info', 'Display': 'Info', 'Warning': 'Warn', 'Error': 'Error', 'Verbose': 'Detail', 'VeryVerbose': 'Trace'}
PAT = re.compile(r'UE_LOG\(\s*LogTemp\s*,\s*(\w+)\s*,\s*TEXT\(\s*"\[([A-Za-z0-9_]+)\]\s?')
apply = '--apply' in sys.argv   # --unprefixed：沒有 [前綴] 的 UE_LOG 依檔名補前綴
skip = set()
if '--skip' in sys.argv:
    skip = set(sys.argv[sys.argv.index('--skip') + 1].split(','))

def module_has_core(path):
    d = os.path.dirname(path)
    while len(d) > len(ROOT):
        for f in os.listdir(d):
            if f.endswith('.Build.cs'):
                return 'SkillCreatorCore' in open(os.path.join(d, f), encoding='utf-8', errors='ignore').read()
        d = os.path.dirname(d)
    return False

changed = collections.Counter(); unprefixed = collections.Counter(); skipped_mod = set(); skipped_file = []
for r in ('Source', 'Plugins'):
    for dp, dn, fn in os.walk(os.path.join(ROOT, r)):
        if any(x in dp for x in ('VibeUE', 'Intermediate', 'Binaries', 'ThirdParty', 'RealtimeMeshComponent', '__pycache__')): continue
        for f in fn:
            if not f.endswith('.cpp') or f == 'DiagLog.cpp': continue
            p = os.path.join(dp, f)
            raw = open(p, 'rb').read()
            try: t = raw.decode('utf-8')
            except: continue
            crlf = '\r\n' in t
            s = t.replace('\r\n', '\n')
            if '--unprefixed' in sys.argv and f not in skip and module_has_core(p):
                pre = re.sub(r'^[UAFE](?=[A-Z])', '', f[:-4])
                s2 = re.sub(r'UE_LOG\(\s*LogTemp\s*,\s*(\w+)\s*,\s*TEXT\(\s*"(?!\[[A-Za-z0-9_]+\])', lambda m: 'SC_DIAG(%s, %s, TEXT("' % (pre, LV.get(m.group(1), 'Info')), s)
                if s2 != s:
                    s = s2
                    if 'DiagLog.h' not in s:
                        incs = list(re.finditer(r'^#include .*$', s, re.M))
                        if incs: s = s[:incs[0].end()] + '\n#include "DiagLog.h"' + s[incs[0].end():]
                    if apply: open(p, 'wb').write((s.replace('\n', '\r\n') if crlf else s).encode('utf-8'))
                    changed[os.path.relpath(p, ROOT) + '（補前綴）'] = 1
                    continue
            n_pref = len(PAT.findall(s)); n_all = len(re.findall(r'UE_LOG\(\s*LogTemp', s))
            unprefixed[p] += n_all - n_pref
            if n_pref == 0: continue
            if f in skip: skipped_file.append(f); continue
            if not module_has_core(p): skipped_mod.add(os.path.relpath(p, ROOT)); continue
            new = PAT.sub(lambda m: 'SC_DIAG(%s, %s, TEXT("' % (m.group(2), LV.get(m.group(1), 'Info')), s)
            if 'DiagLog.h' not in new:
                incs = list(re.finditer(r'^#include .*$', new, re.M))   # 插在第一個 #include 後（頂層，不會落進 #if 區塊）
                if not incs: continue
                first = incs[0]
                new = new[:first.end()] + '\n#include "DiagLog.h"' + new[first.end():]
            changed[os.path.relpath(p, ROOT)] = n_pref
            if apply:
                open(p, 'wb').write((new.replace('\n', '\r\n') if crlf else new).encode('utf-8'))
print('%s：改動檔案 %d 個、共 %d 行' % ('已寫入' if apply else 'dry-run', len(changed), sum(changed.values())))
for k, v in sorted(changed.items(), key=lambda x: -x[1])[:15]: print('  %4d  %s' % (v, k))
print('因指定 --skip 略過：', skipped_file)
print('因模組不相依 SkillCreatorCore 略過：', sorted(skipped_mod))
print('沒有 [前綴] 的 UE_LOG(LogTemp) 共 %d 行（需人工指定前綴）：' % sum(unprefixed.values()))
for k, v in sorted(unprefixed.items(), key=lambda x: -x[1])[:12]:
    if v: print('  %4d  %s' % (v, os.path.relpath(k, ROOT)))
