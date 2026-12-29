# -*- coding: utf-8 -*-
"""量測九宮格框素材的邊距（不靠人工估、不靠 GPT 文件上的數字）。
用法：python scripts/ui-proc/measure_frames.py
輸出：scripts/ui-proc/frames.json（每個框的視覺邊界、透明留邊、九宮格 LTRB 邊距）
      scripts/ui-proc/frames_check/<名稱>.png（把框套在小／中／大三種假面板上的檢查圖，不用進遊戲就能看四角有沒有變形）

方法：
 1. alpha>=16 的外接框＝視覺邊界；外面是透明留邊（inset）。
 2. 沿水平／垂直中線，找出「框帶」的厚度剖面；中段重複不變的部分＝可拉伸直邊，
    兩端與中段剖面不同的部分＝角飾，角飾占的寬度＝九宮格邊距。
"""
import json, os, sys
import numpy as np
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
SRC_DIRS = [os.path.join(ROOT, 'asset', 'inbox', 'gpt', 'UI-parts-B'), os.path.join(ROOT, 'asset', 'inbox', 'gpt', 'UI-parts-A')]
OUT = os.path.join(os.path.dirname(__file__), 'frames.json')
CHK = os.path.join(os.path.dirname(__file__), 'frames_check')
NAMES = ['B_frame_nine_v1', 'B_shape_outer_nine_v1', 'B_map_outer_nine_v1', 'B_hpmp_frame_v1', 'B_leftpanel_frame_v1',
         'B_clock_frame_v1', 'B_ring_frame_v1', 'B_survival_frame_v1', 'B_npc_center_frame_v1']
THR = 16

def find(name):
    for d in SRC_DIRS:
        p = os.path.join(d, name + '.png')
        if os.path.exists(p): return p
    return None

def band_profile_h(a, x):
    """第 x 欄的 alpha 剖面（由上到下）。"""
    return a[:, x].astype(np.int16)

def stretch_range(a, axis, min_run=10):
    """可拉伸段 [s, e)：先取「最常見的框帶剖面」當基準（所有欄／列的中位數，不受中央裝飾影響），
    再從兩端各找第一段連續 min_run 欄／列與基準一致的位置：該位置之前＝角飾（九宮格邊距）。"""
    h, w = a.shape
    n = w if axis == 1 else h
    prof = np.stack([(a[:, i] if axis == 1 else a[i, :]).astype(np.int16) for i in range(n)])
    ref = np.median(prof, axis=0)
    same = np.abs(prof - ref).max(axis=1) <= 110
    def first_run(order):
        run = 0
        for k, i in enumerate(order):
            run = run + 1 if same[i] else 0
            if run >= min_run: return k - min_run + 1
        return n // 3
    s = first_run(range(n))
    e = n - first_run(range(n - 1, -1, -1))
    return s, e

def measure(path):
    im = Image.open(path).convert('RGBA'); arr = np.array(im)
    a = arr[:, :, 3]; h, w = a.shape
    ys, xs = np.where(a >= THR)
    x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1
    # 只在視覺邊界內量
    sub = a[y0:y1, x0:x1]
    sx, ex = stretch_range(sub, 1)
    sy, ey = stretch_range(sub, 0)
    return {
        'size': [w, h],
        'visible_bbox': [int(x0), int(y0), int(x1), int(y1)],
        'inset_ltrb': [int(x0), int(y0), int(w - x1), int(h - y1)],
        # 九宮格邊距（相對整張圖左上，含透明留邊）：角飾區＝可拉伸段之外
        'nine_slice_ltrb': [int(x0 + sx), int(y0 + sy), int(w - (x0 + ex)), int(h - (y0 + ey))],
        'stretch_x': [int(x0 + sx), int(x0 + ex)], 'stretch_y': [int(y0 + sy), int(y0 + ey)],
    }

def nine_slice(im, ltrb, size):
    L, T, R, B = ltrb; W, H = im.size; tw, th = size
    out = Image.new('RGBA', size, (0, 0, 0, 0))
    xs = [(0, L, 0, L), (L, W - R, L, tw - R), (W - R, W, tw - R, tw)]
    ys = [(0, T, 0, T), (T, H - B, T, th - B), (H - B, H, th - B, th)]
    for sy0, sy1, dy0, dy1 in ys:
        for sx0, sx1, dx0, dx1 in xs:
            if sx1 <= sx0 or sy1 <= sy0 or dx1 <= dx0 or dy1 <= dy0: continue
            out.alpha_composite(im.crop((sx0, sy0, sx1, sy1)).resize((dx1 - dx0, dy1 - dy0), Image.LANCZOS), (dx0, dy0))
    return out

def check_image(name, path, m, scale=0.5):
    im = Image.open(path).convert('RGBA')
    W, H = im.size
    sizes = [(int(W * scale * 0.6), int(H * scale * 0.6)), (int(W * scale), int(H * scale)), (int(W * scale * 1.4), int(H * scale * 1.2))]
    ltrb = [max(1, int(v * scale)) for v in m['nine_slice_ltrb']]
    ims = im.resize((int(W * scale), int(H * scale)), Image.LANCZOS)
    tot_w = sum(s[0] for s in sizes) + 40; tot_h = max(s[1] for s in sizes) + 20
    canvas = Image.new('RGBA', (tot_w, tot_h), (10, 8, 30, 255))
    x = 10
    for s in sizes:
        canvas.alpha_composite(nine_slice(ims, ltrb, s), (x, 10)); x += s[0] + 10
    os.makedirs(CHK, exist_ok=True)
    canvas.convert('RGB').save(os.path.join(CHK, name + '.png'))

def main():
    res = {}
    for n in NAMES:
        p = find(n)
        if not p:
            print('找不到', n); continue
        m = measure(p); res[n] = m
        check_image(n, p, m)
        print(n, m['size'], 'inset', m['inset_ltrb'], 'nine', m['nine_slice_ltrb'])
    json.dump(res, open(OUT, 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
    print('寫入', OUT)

if __name__ == '__main__':
    main()
