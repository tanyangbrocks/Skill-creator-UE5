# -*- coding: utf-8 -*-
"""量遊戲截圖與示意圖的「面板位置與大小」差異（不靠肉眼）。
錨點：面板內側的深藍黑底。找出最大的暗色連通區塊，取外接矩形，換算成佔整張圖的比例（0~1）。
輸出每個畫面的：區塊左上、寬高（比例），以及「遊戲要往哪移、放大幾倍」。
用法：python scripts/ui-proc/compare_panels.py [名稱 ...]    例：compare_panels.py map shape
限制：只量外形與位置；背景若本身很暗（夜晚）會抓錯，結果要搭配並排圖看。
"""
import os, sys
import numpy as np
from PIL import Image
from scipy import ndimage

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
REF = os.path.join(ROOT, 'asset', 'inbox', 'gpt', 'UI-guide', 'styles')
SHOTS = os.path.join(ROOT, 'shots_all')

# 名稱 -> 示意圖（與 shot_all.ps1 同步；沒有示意圖的不列）
PAIRS = {
    'title': 'A/A_01_title.png', 'charselect': 'A/A_02_character-select.png',
    'charcreate': 'A/A_05_character-review.png', 'panel0': 'A/A_14_personal-panel.png',
    'panel2': 'A/A_15_skill-space.png', 'worldcreate': 'A/A_07_world-create.png',
    'hud': 'B/B_10_hud-explore_v2.png', 'shape': 'B/B_12_shape.png', 'map': 'B/B_13_map.png',
}


def _box_at(im, vmax, min_a, max_a):
    h, w, _ = im.shape
    r, g, b = im[..., 0], im[..., 1], im[..., 2]
    v = im.max(axis=2)
    # 暗、偏藍紫（b 不小於 r、g），排除亮地形與黃橘框
    mask = (v < vmax) & (b >= r - 2) & (b >= g - 4) & (v > 8)
    mask = ndimage.binary_closing(mask, iterations=3)
    mask = ndimage.binary_opening(mask, iterations=2)
    lab, n = ndimage.label(mask)
    best = None
    for k in range(1, n + 1):
        ys, xs = np.where(lab == k)
        if len(xs) < min_a * w * h:
            continue
        x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
        fill = len(xs) / ((x1 - x0) * (y1 - y0))   # 填滿率：面板近似實心矩形
        area = (x1 - x0) * (y1 - y0) / (w * h)
        if fill < 0.6 or area > max_a:
            continue
        if best is None or len(xs) > best[0]:
            best = (len(xs), (x0 / w, y0 / h, (x1 - x0) / w, (y1 - y0) / h))
    return best[1] if best else None


def dark_box(path, min_a=0.01, max_a=0.75):
    """多個亮度門檻由嚴到鬆，取第一個找得到實心矩形的；回傳 ((x,y,w,h)比例, 用到的門檻)。"""
    im = np.asarray(Image.open(path).convert('RGB')).astype(np.int32)
    for vmax in (50, 62, 80, 100, 125):
        box = _box_at(im, vmax, min_a, max_a)
        if box:
            return box, vmax
    return None


def main():
    sys.stdout.reconfigure(encoding='utf-8')
    names = sys.argv[1:] or list(PAIRS)
    print('名稱\t遊戲(x,y,w,h)\t示意圖(x,y,w,h)\t平移(Δx,Δy 佔畫面%)\t縮放(寬,高)')
    for n in names:
        g = os.path.join(SHOTS, n + '.png'); r = os.path.join(REF, PAIRS.get(n, ''))
        if n not in PAIRS or not os.path.exists(g) or not os.path.exists(r):
            print(f'{n}\t（缺圖或無示意圖）'); continue
        a = dark_box(g); b = dark_box(r)
        if not a or not b:
            print(f'{n}\t找不到暗色面板（遊戲={bool(a)} 示意圖={bool(b)}）'); continue
        (ax, ay, aw, ah), va = a; (bx, by, bw, bh), vb = b
        print(f'{n}\t({ax:.3f},{ay:.3f},{aw:.3f},{ah:.3f})\t({bx:.3f},{by:.3f},{bw:.3f},{bh:.3f})\t'
              f'({(bx-ax)*100:+.1f}%,{(by-ay)*100:+.1f}%)\t(×{bw/aw:.2f},×{bh/ah:.2f})\t門檻 {va}/{vb}')


if __name__ == '__main__':
    main()
