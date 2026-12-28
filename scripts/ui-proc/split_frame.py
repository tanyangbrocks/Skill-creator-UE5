"""把 GPT 的「整張完成圖」拆成：框層、孔位遮罩、孔內原圖層，並量出孔位尺寸。
用法：python split_frame.py 輸入.png 輸出資料夾 名稱 [--close 半徑] [--min-hole 面積] [--min-frame 面積]
輸入請先經 clean_matte.py 清過去背殘邊。輸出：
  <名稱>_frame.png        只含框（金屬色像素），其餘透明
  <名稱>_inner.png        孔位內部的原圖內容（內膜、角落網格等；血液、能量這類要動態畫的，用不到可忽略）
  <名稱>_hole<N>.png      第 N 個孔的白色遮罩
  <名稱>_layout.json      每個孔的種類、外框、中心、半徑（像素與 0~1 正規化）
  <名稱>_check.png        除錯：框與孔位的上色疊圖
方法限制：以顏色（青銅色）分割，換配色的框要調 BRONZE 參數；框有缺口時用 --close 補。
"""
import sys, json, argparse, os
import numpy as np
from PIL import Image
from scipy import ndimage as ndi

def disk(r):
    y, x = np.ogrid[-r:r + 1, -r:r + 1]
    return (x * x + y * y) <= r * r

def bronze_mask(im):
    r, g, b, a = [im[..., i] for i in range(4)]
    mx = np.maximum(np.maximum(r, g), b); mn = np.minimum(np.minimum(r, g), b)
    sat = (mx - mn) / np.maximum(mx, 1)
    return ((r > g) & (g > b * 0.95) & (sat > 0.12) & (sat < 0.62) & (mx > 95) & (a > 128)
            & ~(g < 0.45 * r) & ~(b > r * 0.95))

def run(src, outdir, name, close_r=12, min_hole=2000, min_frame=2500, override=None):
    os.makedirs(outdir, exist_ok=True)
    img = np.array(Image.open(src).convert('RGBA')).astype(float)
    H, W = img.shape[:2]
    m = ndi.binary_opening(ndi.binary_closing(bronze_mask(img), iterations=3), iterations=1)
    lab, n = ndi.label(m)
    sizes = ndi.sum(m, lab, range(1, n + 1))
    keep = np.isin(lab, [i + 1 for i, s in enumerate(sizes) if s > min_frame])
    touch = np.unique(lab[ndi.binary_dilation(keep, iterations=6) & m]); keep |= np.isin(lab, touch[touch > 0])
    # 框層
    alpha = ndi.gaussian_filter(keep.astype(float), 0.7)
    fr = img.copy(); fr[..., 3] = np.minimum(img[..., 3], alpha * 255); fr[fr[..., 3] < 30, :3] = 0
    Image.fromarray(fr.astype(np.uint8)).save(f'{outdir}/{name}_frame.png')
    # 孔位：補缺口後，找被框圍住、不連到邊界的區域
    if override:
        keep2 = keep.copy()
        holes = np.zeros((H, W), bool)
        hl_over = np.zeros((H, W), np.int32)
        for idx, (ox, oy, ow, oh) in enumerate(override, 1):
            holes[oy:oy + oh, ox:ox + ow] = True
            hl_over[oy:oy + oh, ox:ox + ow] = idx
            keep2[oy:oy + oh, ox:ox + ow] = False      # 孔內若被誤判成框（能量色與青銅同色）就清掉
        keep = keep2
        alpha = ndi.gaussian_filter(keep.astype(float), 0.7)
        fr = img.copy(); fr[..., 3] = np.minimum(img[..., 3], alpha * 255); fr[fr[..., 3] < 30, :3] = 0
        Image.fromarray(fr.astype(np.uint8)).save(f'{outdir}/{name}_frame.png')
        hl, hn = hl_over, len(override)
        closed = keep
    else:
        closed = ndi.binary_closing(keep, structure=disk(close_r))
        filled = ndi.binary_fill_holes(closed)
        holes = filled & ~closed
        hl, hn = ndi.label(holes)
    layout = {'source': os.path.basename(src), 'size': [W, H], 'holes': []}
    check = np.zeros((H, W, 3), np.uint8); check[keep] = (230, 170, 90)
    palette = [(80, 160, 255), (255, 90, 120), (110, 230, 140), (240, 220, 80), (200, 120, 255), (90, 230, 230)]
    inner = np.zeros_like(img)
    k = 0
    for i in range(1, hn + 1):
        mk = hl == i
        area = int(mk.sum())
        if area < min_hole: continue
        k += 1
        ys, xs = np.where(mk)
        x0, x1, y0, y1 = int(xs.min()), int(xs.max()), int(ys.min()), int(ys.max())
        cx, cy = float(xs.mean()), float(ys.mean())
        bw, bh = x1 - x0 + 1, y1 - y0 + 1
        hole_inside = ndi.binary_fill_holes(mk) & ~mk    # 環形孔的中心被框佔據
        kind = 'rect'
        info = {}
        dist_c = np.hypot(xs - cx, ys - cy)
        if hole_inside.sum() > 0.05 * area:
            kind = 'annulus'
            info = {'inner_radius_px': float(dist_c.min()), 'outer_radius_px': float(dist_c.max())}
        else:
            fill_ratio = area / float(bw * bh)
            circ = abs(bw - bh) / max(bw, bh) < 0.08 and 0.70 < fill_ratio < 0.84
            if circ:
                kind = 'circle'; info = {'radius_px': float(np.sqrt(area / np.pi))}
            elif fill_ratio > 0.9:
                kind = 'rect'
            else:
                kind = 'rounded_rect'
            if kind in ('rect', 'rounded_rect'):
                info = {'aspect_h_over_w': round(bh / bw, 3)}
        hid = f'hole{k}'
        Image.fromarray((mk * 255).astype(np.uint8)).save(f'{outdir}/{name}_{hid}.png')
        inner[mk] = img[mk]
        check[mk] = palette[(k - 1) % len(palette)]
        entry = {'id': hid, 'kind': kind, 'area_px': area,
                 'bbox_px': [x0, y0, bw, bh], 'center_px': [round(cx, 1), round(cy, 1)],
                 'bbox_norm': [round(x0 / W, 4), round(y0 / H, 4), round(bw / W, 4), round(bh / H, 4)],
                 'center_norm': [round(cx / W, 4), round(cy / H, 4)]}
        entry.update(info)
        if kind == 'annulus':
            entry['inner_radius_norm_of_width'] = round(info['inner_radius_px'] / W, 4)
            entry['outer_radius_norm_of_width'] = round(info['outer_radius_px'] / W, 4)
        if kind == 'circle':
            entry['radius_norm_of_width'] = round(info['radius_px'] / W, 4)
        layout['holes'].append(entry)
    Image.fromarray(inner.astype(np.uint8)).save(f'{outdir}/{name}_inner.png')
    Image.fromarray(check).save(f'{outdir}/{name}_check.png')
    json.dump(layout, open(f'{outdir}/{name}_layout.json', 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
    return layout

if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('src'); ap.add_argument('outdir'); ap.add_argument('name')
    ap.add_argument('--close', type=int, default=12); ap.add_argument('--min-hole', type=int, default=2000)
    ap.add_argument('--min-frame', type=int, default=2500)
    ap.add_argument('--override', default=None, help='JSON 檔：[[x,y,w,h],...] 手動孔位')
    a = ap.parse_args()
    ov = json.load(open(a.override)) if a.override else None
    L = run(a.src, a.outdir, a.name, a.close, a.min_hole, a.min_frame, ov)
    for h in L['holes']:
        print(h['id'], h['kind'], h['bbox_px'], {k: v for k, v in h.items() if 'radius' in k or 'aspect' in k})
