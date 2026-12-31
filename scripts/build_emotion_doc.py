import sys, json
sys.path.insert(0, 'scripts')
import emotion_types as E

def key_s(k): return "(" + ",".join(("+" if v > 0 else "−" if v < 0 else "0") for v in k) + ")"
lines = []
lines.append("| # | 組成（活躍的心情值） | 淡 25～50 | 中 50～75 | 濃 75～100 | 特徵 | 各軸範圍（四軸有號值） |")
lines.append("|---|---|---|---|---|---|---|")
n = 0
for k, s, a, b, c, kind, gloss, cnt in E.rows():
    n += 1
    kk = (0,0,0,0) if isinstance(k, str) else k
    if cnt == 0:
        lines.append(f"| {n} | 全部不活躍 | 平靜／無感 | — | — | 沒有任何情緒波動；每軸絕對值 < 20 | {E.range_str(kk)} |")
    elif cnt <= 2:
        lines.append(f"| {n} | {s} | {a} | {b} | {c} | {gloss} | {E.range_str(k)} |")
    else:
        lines.append(f"| {n} | {s} | 輕度「{a}」 | 「{a}」 | 強烈「{a}」 | {gloss} | {E.range_str(k)} |")
TABLE = "\n".join(lines)

doc = open('scripts/emotion_doc_template.md', encoding='utf-8').read().replace("{{TABLE}}", TABLE)
open('docs/設定-情緒系統.md', 'w', encoding='utf-8').write(doc)

# JSON（設定集與之後資料表用）
js = []
for k, s, a, b, c, kind, gloss, cnt in E.rows():
    kk = [0,0,0,0] if isinstance(k, str) else list(k)
    js.append({"axes": kk, "combo": s, "names": [a, b, c] if cnt <= 2 else [a], "count": cnt, "gloss": gloss})
json.dump(js, open('docs/設定-情緒類型表.json', 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
print(n, "rows")
