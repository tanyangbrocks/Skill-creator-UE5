# -*- coding: utf-8 -*-
"""依 v9 規格表的區域座標，把示意圖與遊戲截圖同一區域裁出來並排（放大），
並產生 docs/檢查-A##.md（抄 v9 每張卡「本圖形態與差異」原文，結果欄待填）。
用法: python -I scripts/ui-proc/crop_components.py A14 shots_all/panel0.png [A_14_personal-panel.png]
"""
import sys, re, os
from PIL import Image, ImageDraw
sys.stdout.reconfigure(encoding='utf-8')
card, shot = sys.argv[1], sys.argv[2]
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
spec = open(f'{root}/asset/inbox/gpt/UI-spec-v9/specs/{card}.md', encoding='utf-8').read()
refdir = f'{root}/asset/inbox/gpt/UI-guide/styles/A/'
refname = sys.argv[3] if len(sys.argv) > 3 else [f for f in os.listdir(refdir) if f.startswith(card[0] + '_' + card[1:]) and f.endswith('.png')][0]
ref = Image.open(refdir + refname).convert('RGB'); game = Image.open(shot).convert('RGB')
W, H = 1586.0, 992.0
rows = re.findall(r'^\| (\d+) \| ([^|]+?) \| \[([\d.\-, ]+)\] \| ([^|]+) \|', spec, re.M)
sent = {}
for m in re.finditer(r'### (\d+)｜.*?\n(.*?)(?=\n### |\Z)', spec, re.S):
    t = re.search(r'\*\*本圖形態與差異：\*\*(.*)', m.group(2))
    if t: sent[m.group(1)] = t.group(1).strip()
out = f'{root}/shots_all/crops/{card}'; os.makedirs(out, exist_ok=True)
md = [f'# 檢查-{card}（由 crop_components.py 產生；結果欄請看 crops/{card}/ 的並排圖後填寫）\n',
      '| # | 元件 | v9「本圖形態與差異」原文 | 結果（一致／差異／沒拍到） |', '|---|---|---|---|']
def crop(im, b, pad=24):
    x, y, w, h = b; sx, sy = im.width / W, im.height / H
    return im.crop((max(0, int((x - pad) * sx)), max(0, int((y - pad) * sy)), min(im.width, int((x + w + pad) * sx)), min(im.height, int((y + h + pad) * sy))))
for n, name, box, fam in rows:
    b = [float(v) for v in box.split(',')]
    if b[2] > 1200 and b[3] > 800: continue   # 整頁底景不裁
    a, g = crop(ref, b), crop(game, b)
    s = max(1, min(4, 700 // max(a.width, 1)))
    a = a.resize((a.width * s, a.height * s), Image.LANCZOS); g = g.resize(a.size, Image.LANCZOS)
    im = Image.new('RGB', (a.width * 2 + 8, a.height + 18), (20, 20, 20)); im.paste(a, (0, 18)); im.paste(g, (a.width + 8, 18))
    ImageDraw.Draw(im).text((4, 3), f'{n} {name.split("／")[-1]}  左=示意圖 右=遊戲', fill=(255, 255, 255))
    im.save(f'{out}/{int(n):02d}.png')
    md.append(f'| {n} | {name} | {sent.get(n,"")} | 待填 |')
open(f'{root}/docs/檢查-{card}.md', 'w', encoding='utf-8').write('\n'.join(md) + '\n')
print(len(rows), '個元件 →', out)
