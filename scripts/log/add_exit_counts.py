#!/usr/bin/env python3
"""把「所有」條件式早退出口補上便宜的計數 log（SC_EXIT；docs/plan-log管理器.md P2/P3）。
處理四種形式（return／continue／break）：
  a) 單行 if (c) return ...;
  b) if (c) 換行 return ...;（沒有大括號）
  c) if (c) { ...; return ...; }（同一行）
  d) 條件區塊 { ... } 裡獨立一行的 return／continue／break（用大括號堆疊判斷最內層是 if／else 區塊）
已經有 SC_EXIT／SC_DECISION／SC_DIAG／log-skip 的位置不重複處理，可重複執行。
頻道依模組／領域：見 channel_for。不處理：Tests、VibeUE、RealtimeMeshComponent、不相依 SkillCreatorCore 的模組、巨集定義內、constexpr 函式。
用法：python scripts/log/add_exit_counts.py [--apply]
"""
import re, os, sys, collections
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
sys.path.insert(0, os.path.dirname(__file__))
apply = '--apply' in sys.argv
from add_exit_logs import DOMAINS, domain_of   # 不會被執行（模組有 __main__ 守衛會更好；這裡直接重用清單）

MODULE_CH = {'VoxelWorld': 'VoxelExit', 'SkillEditorUI': 'SkEdExit', 'AbilitySystem': 'SpellExit', 'NPCBrain': 'NpcExit',
             'SkillCreatorCore': 'CoreExit', 'SkillCreatorEditor': 'EditorExit', 'SkillCreatorUI': 'UiExit', 'SkillCreatorRuntime': 'RuntimeExit'}
def module_of(path):
    d = os.path.dirname(path)
    while len(d) > len(ROOT):
        for f in os.listdir(d):
            if f.endswith('.Build.cs'):
                txt = open(os.path.join(d, f), encoding='utf-8', errors='ignore').read()
                return f[:-9], ('SkillCreatorCore' in txt)
        d = os.path.dirname(d)
    return None, False
def channel_for(stem, mod):
    return domain_of(stem) or MODULE_CH.get(mod, 'GenExit')

EXIT_STMT = re.compile(r'^(return\b[^;]*|continue|break)\s*;\s*(//.*)?$')
IFHEAD = re.compile(r'^(?:\}\s*)?(?:else\s+)?if\s*\(')
FUNC = re.compile(r'^(?![#/}\s])(?!namespace|class|struct|static\s+FAuto|UE_|DEFINE_|IMPLEMENT_)[^;=]*?([A-Za-z_~]\w*(?:::[~A-Za-z_]\w*)*)\s*\([^;]*$')
MARK = re.compile(r'SC_EXIT|SC_DECISION|SC_DIAG|log-skip')
def strip_code(l):
    l = re.sub(r'"(?:\\.|[^"\\])*"', '""', l)
    l = re.sub(r"'(?:\\.|[^'\\])'", "''", l)
    return re.sub(r'//.*$', '', l)
def sanitize(t):
    s = re.sub(r'[^A-Za-z0-9_]+', '_', t).strip('_')
    return s[:56] or 'Cond'
def split_cond(rest):
    depth = 1; i = 0; instr = False
    while i < len(rest):
        c = rest[i]
        if instr:
            if c == '\\': i += 1
            elif c == '"': instr = False
        else:
            if c == '"': instr = True
            elif c == '(': depth += 1
            elif c == ')':
                depth -= 1
                if depth == 0: return rest[:i], rest[i + 1:]
        i += 1
    return None

def process(lines, ch):
    out = []; n = 0; cur = '檔案'; stack = []; in_macro = False; constexpr_fn = False
    def sc(ind, reason): return '%sSC_EXIT(%s, "%s", "%s");' % (ind, ch, cur.replace('"', ''), sanitize(reason))
    i = 0
    while i < len(lines):
        l = lines[i]; st = l.strip()
        code = strip_code(l); cs = code.strip()
        cont = l.rstrip().endswith('\\')
        skip = in_macro or cont or cs.startswith('#')
        in_macro = cont
        if l and not l[0].isspace() and not skip:
            m = FUNC.match(l)
            if m: cur = m.group(1); constexpr_fn = 'constexpr' in l
        ind = re.match(r'\s*', l).group(0)
        handled = False
        if not skip and not constexpr_fn and not MARK.search(l):
            prev = next((x for x in reversed(out) if x.strip()), '')
            prev_marked = bool(MARK.search(prev))
            m = re.match(r'^(\s*)((?:\}\s*)?(?:else\s+)?if\s*\()(.*)$', l)
            if m:
                sc_ = split_cond(m.group(3))
                if sc_:
                    cond, tail = sc_[0], sc_[1].strip()
                    tail_nc = re.sub(r'\s*//.*$', '', tail)
                    if EXIT_STMT.match(tail_nc):                                   # a) 單行
                        out.append('%s%s%s) { %s %s }' % (m.group(1), m.group(2), cond, sc(' ', cond).strip(), tail_nc)); n += 1; handled = True
                    elif tail_nc.startswith('{') and tail_nc.endswith('}') and re.search(r'(return\b[^;]*|continue|break)\s*;\s*\}$', tail_nc):   # c) 同行大括號
                        inner = tail_nc[1:].lstrip()
                        out.append('%s%s%s) { %s %s' % (m.group(1), m.group(2), cond, sc(' ', cond).strip(), inner)); n += 1; handled = True
                    elif tail_nc == '' and i + 1 < len(lines) and EXIT_STMT.match(re.sub(r'\s*//.*$', '', lines[i + 1].strip())) and not MARK.search(lines[i + 1]):   # b) 下一行
                        nxt = lines[i + 1]; nind = re.match(r'\s*', nxt).group(0)
                        out.append(l)
                        out.append('%s{ %s %s }' % (nind, sc(' ', cond).strip(), re.sub(r'\s*//.*$', '', nxt.strip()))); n += 1
                        i += 2
                        # 括號計數不受影響（新增的大括號成對）
                        continue
            if not handled and EXIT_STMT.match(re.sub(r'\s*//.*$', '', st)) and stack and stack[-1][0] == 'cond' and not prev_marked:   # d) 條件區塊內獨立一行
                out.append(sc(ind, stack[-1][1])); out.append(l); n += 1; handled = True
        if not handled: out.append(l)
        # 更新大括號堆疊（用去掉字串與註解的程式碼）
        if not skip:
            head = cs
            if cs == '{' and out:
                prevs = [x for x in lines[:i] if x.strip()]
                head = strip_code(prevs[-1]).strip() if prevs else ''
            pos_open = [k for k, ch2 in enumerate(code) if ch2 == '{']
            for ch2 in code:
                if ch2 == '{':
                    if IFHEAD.match(head):
                        mm = re.match(r'^(?:\}\s*)?(?:else\s+)?if\s*\((.*)$', head); sc2 = split_cond(mm.group(1)) if mm else None
                        stack.append(('cond', sc2[0] if sc2 else 'cond'))
                    elif re.match(r'^(?:\}\s*)?else\b', head): stack.append(('cond', 'else'))
                    else: stack.append(('other', ''))
                elif ch2 == '}':
                    if stack: stack.pop()
        i += 1
    return out, n

def main():
    total = collections.Counter(); files = 0
    for r in ('Source', 'Plugins'):
        for dp, dn, fn in os.walk(os.path.join(ROOT, r)):
            if any(x in dp for x in ('VibeUE', 'Intermediate', 'Binaries', 'ThirdParty', 'RealtimeMeshComponent', 'Tests', '__pycache__')): continue
            for f in fn:
                if not f.endswith('.cpp'): continue
                p = os.path.join(dp, f)
                mod, has_core = module_of(p)
                if not has_core or mod == 'VoxelWorldShaders': continue
                ch = channel_for(f[:-4], mod)
                raw = open(p, 'rb').read().decode('utf-8', 'ignore'); crlf = '\r\n' in raw
                lines = raw.replace('\r\n', '\n').split('\n')
                new, n = process(lines, ch)
                if not n: continue
                txt = '\n'.join(new)
                if 'DiagLog.h' not in txt:
                    incs = list(re.finditer(r'^#include .*$', txt, re.M))
                    if not incs: continue
                    txt = txt[:incs[0].end()] + '\n#include "DiagLog.h"' + txt[incs[0].end():]
                if apply: open(p, 'wb').write((txt.replace('\n', '\r\n') if crlf else txt).encode('utf-8'))
                total[ch] += n; files += 1
    print('%s：%d 個檔案、%d 個出口' % ('已寫入' if apply else 'dry-run', files, sum(total.values())))
    for k, v in total.most_common(): print('  %5d  %s' % (v, k))
if __name__ == '__main__':
    main()
