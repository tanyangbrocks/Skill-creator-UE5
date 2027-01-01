# 檢查第五輪圖示（R5_*.png）的「畫面重心」與「可見範圍中心」差多少。
# SSkEdIcon 是用 alpha_bbox 的中心對齊圓徽中心；若圖案帶尾巴、火花等不對稱的淡色部分，bbox 中心就不是人眼看到的中心。
# 用法：python -I scripts/ui-proc/check_icon_center.py [前綴，預設 R5_totem]  --fix 會輸出建議的對稱裁切（不改檔）
import sys, glob, json, os
import numpy as np
from PIL import Image
sys.stdout.reconfigure(encoding='utf-8')
pre = next((a for a in sys.argv[1:] if not a.startswith('-')), 'R5_totem')
p = 'asset/inbox/gpt/UI-StyleA-R5-SourceSeparated/StyleA_R5/assets/'
bad = 0
for f in sorted(glob.glob(p + pre + '*.png')):
    im = np.asarray(Image.open(f).convert('RGBA')).astype(float)
    a = im[..., 3] / 255.0
    lum = im[..., :3].max(axis=2) / 255.0
    w = a * lum                       # 亮且不透明的部分才算「主體」
    ys, xs = np.nonzero(w > 0.35)
    if len(xs) == 0: continue
    cx = (w * np.arange(w.shape[1])[None, :]).sum() / w.sum()
    cy = (w * np.arange(w.shape[0])[:, None]).sum() / w.sum()
    j = json.load(open(f[:-4] + '.json', encoding='utf-8'))
    b = j['alpha_bbox']
    bx, by = (b[0] + b[2]) / 2, (b[1] + b[3]) / 2
    core = ((xs.min() + xs.max()) / 2, (ys.min() + ys.max()) / 2)
    bw, bh = b[2] - b[0], b[3] - b[1]
    dx, dy = cx - bx, cy - by
    flag = abs(dx) > bw * 0.04 or abs(dy) > bh * 0.04
    bad += flag
    print('%-34s bbox中心=(%.0f,%.0f) 重心=(%.0f,%.0f) 主體中心=(%.0f,%.0f) 偏差=(%+.1f,%+.1f)px %s' % (os.path.basename(f), bx, by, cx, cy, core[0], core[1], dx, dy, '← 偏' if flag else ''))
print('偏離超過 4%% 的：%d' % bad)
