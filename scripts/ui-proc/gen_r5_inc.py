# 重新產生 SkEdR5Parts.inc（第五輪素材的畫布與可見範圍表）。用法：python -I scripts/ui-proc/gen_r5_inc.py
import json, glob
import numpy as np
from PIL import Image
p = 'asset/inbox/gpt/UI-StyleA-R5-SourceSeparated/StyleA_R5/assets/'
rows = []
for f in sorted(glob.glob(p + 'R5_*.json')):
    a = json.load(open(f, encoding='utf-8'))
    c = a['canvas']; b = list(a['alpha_bbox'])
    if a['id'].startswith('R5_totem'):
        # 圖騰圖案常帶尾巴、火花等淡色部分，alpha_bbox 的中心會偏離人眼看到的主體（例：執行的雙箭頭偏上 16px）。
        # 改成以「主體（亮且不透明）的外框中心」為中心、左右上下取到能包住整個可見範圍的對稱裁切，再夾在畫布內。
        im = np.asarray(Image.open(f[:-5] + '.png').convert('RGBA')).astype(float)
        w = im[..., 3] / 255.0 * (im[..., :3].max(axis=2) / 255.0)
        ys, xs = np.nonzero(w > 0.35)
        if len(xs):
            cx = (xs.min() + xs.max()) / 2.0; cy = (ys.min() + ys.max()) / 2.0
            hx = min(max(cx - b[0], b[2] - cx), cx, c[0] - cx); hy = min(max(cy - b[1], b[3] - cy), cy, c[1] - cy)
            hx = min(hx, (xs.max() - xs.min()) / 2.0 * 1.3 + 4); hy = min(hy, (ys.max() - ys.min()) / 2.0 * 1.3 + 4)   # 太長的淡尾巴不算，免得圖案被縮太小
            b = [int(round(cx - hx)), int(round(cy - hy)), int(round(cx + hx)), int(round(cy + hy))]
    rows.append('\t{ TEXT("%s"), %d, %d, %d, %d, %d, %d },' % ('A_R5_' + a['id'][3:], c[0], c[1], b[0], b[1], b[2], b[3]))
hdr = '// 由 scripts/ui-proc/gen_r5_inc.py 產生（資料來源：GPT 第五輪包的各件 JSON 的 canvas 與 alpha_bbox，單位＝貼圖像素）。不要手改。\n// 欄位：名稱、畫布寬、畫布高、可見範圍 x0、y0、x1、y1（用來裁切 UV，讓圖不帶透明邊地貼進版面）\n'
open('Plugins/SkillEditorUI/Source/SkillEditorUI/Private/UI/SkEdR5Parts.inc', 'w', encoding='utf-8').write(hdr + '\n'.join(rows) + '\n')
print(len(rows))
