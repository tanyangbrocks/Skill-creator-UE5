#!/usr/bin/env python3
"""覆蓋稽核（docs/plan-log管理器.md P3）：找出「不做事的早退出口」前後沒有任何 log 的位置。
出口＝獨立一行的 if (...) return/continue/break; 或 `return` 等；前後 2 行內（含同一個大括號區塊內）有 SC_DIAG／SC_DECISION／UE_LOG 就算有覆蓋。
用法：python scripts/log/check_log_coverage.py [--file 檔名子字串] [--list] [--out 報告路徑]
不帶 --list 只印每檔數量與總覆蓋率；--list 列出每一個未覆蓋位置（檔:行）。
註：單純的 getter、純運算函式的 return 也會被算進去，所以這是「待審清單」，不是全部都要補；不補的要在計畫書寫理由。
"""
import re, os, sys, collections
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
args = sys.argv[1:]
flt = args[args.index('--file') + 1] if '--file' in args else None
out = args[args.index('--out') + 1] if '--out' in args else None
EXIT = re.compile(r'^\s*(?:(?:else\s+)?if\s*\(.*\)\s*|else\s+)?(return\b[^;]*|continue|break)\s*;\s*(//.*)?$')
LOG = re.compile(r'SC_DIAG|SC_EXIT|SC_DECISION|UE_LOG|GEngine->AddOnScreenDebugMessage')
# 只算「帶條件」的早退（if (...) return;）：無條件的函式結尾 return 不是「不做事的分岔」
COND = re.compile(r'^\s*(?:else\s+)?if\s*\(')
total = covered = 0
per = collections.Counter(); perfile = collections.defaultdict(list)
for r in ('Source', 'Plugins'):
    for dp, dn, fn in os.walk(os.path.join(ROOT, r)):
        if any(x in dp for x in ('VibeUE', 'Intermediate', 'Binaries', 'ThirdParty', 'RealtimeMeshComponent', 'Tests', '__pycache__')): continue
        for f in fn:
            if not f.endswith('.cpp') or (flt and flt not in f): continue
            p = os.path.join(dp, f)
            lines = open(p, encoding='utf-8', errors='ignore').read().replace('\r\n', '\n').split('\n')
            for i, l in enumerate(lines):
                if COND.match(l) and re.search(r'SC_(DECISION|EXIT).*(return|continue|break)|log-skip', l): total += 1; covered += 1; continue   # 已由 add_exit_logs.py 補過，或標 // log-skip（刻意不記，要寫理由）
                if not COND.match(l) or not EXIT.match(l): continue
                total += 1
                ctx = lines[max(0, i - 2): i + 3]
                if any(LOG.search(x) for x in ctx): covered += 1; continue
                perfile[os.path.relpath(p, ROOT)].append(i + 1); per[os.path.relpath(p, ROOT)] += 1
rep = ['條件式早退出口共 %d 個，有 log 覆蓋 %d 個（%.1f%%），未覆蓋 %d 個' % (total, covered, 100.0 * covered / max(1, total), total - covered)]
for k, v in per.most_common(25 if '--list' not in args else 10**6):
    rep.append('  %4d  %s' % (v, k))
    if '--list' in args: rep.append('        行：' + ','.join(map(str, perfile[k])))
txt = '\n'.join(rep)
print(txt)
if out: open(out, 'w', encoding='utf-8').write(txt)
sys.exit(0 if total == covered else 1)
