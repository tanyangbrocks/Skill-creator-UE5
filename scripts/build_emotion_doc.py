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

# ── C++ 資料（SkillCreatorCore/Private/EmotionTypeData.inc；由本腳本產生，不要手改）──
def idx(k): return sum((v + 1) * (3 ** i) for i, v in enumerate(k))
def esc(t): return t.replace('\\', '\\\\').replace('"', '\\"')
inc = ["// 由 scripts/build_emotion_doc.py 產生（資料在 scripts/emotion_types.py），不要手改。{ 鍵, Id, 淡, 中, 濃, 特徵, 軸數 }。鍵＝Σ(軸符號+1)×3^軸序（親、悅、振、火）。"]
for k, s, a, b, c, kind, gloss, cnt in E.rows():
    kk = (0, 0, 0, 0) if isinstance(k, str) else k
    ident = "emo_" + "".join("p" if v > 0 else "n" if v < 0 else "0" for v in kk)
    if cnt == 0: names = ("平靜", "平靜", "平靜")
    elif cnt <= 2: names = (a, b, c)
    else: names = ("輕度" + a, a, "強烈" + a)
    inc.append('\t{ %d, "%s", TEXT("%s"), TEXT("%s"), TEXT("%s"), TEXT("%s"), %d },' % (idx(kk), ident, esc(names[0]), esc(names[1]), esc(names[2]), esc(gloss if cnt else "沒有任何情緒波動"), cnt))
open('Source/SkillCreatorCore/Private/EmotionTypeData.inc', 'w', encoding='utf-8').write("\n".join(inc) + "\n")
