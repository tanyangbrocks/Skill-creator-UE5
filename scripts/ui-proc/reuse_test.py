"""素材重用測試：拿現有素材做「翻轉、縮放、旋轉±15°、平移」，找出最能蓋住示意圖某區域橘粉墨的擺法。

用法：python -I scripts/ui-proc/reuse_test.py [G-01 G-02 ...]   （不給 ID＝全部）
輸出：shots_all/reuse/<ID>.png（左：示意圖區域；中：最佳候選擺上去；右：疊圖，紅＝示意圖墨、綠＝候選、黃＝重疊）
      shots_all/reuse/result.json、result.md
做法：貪婪拼貼。每一步從所有現有素材與變換中，選「蓋到最多還沒蓋的示意圖墨、且少蓋到非墨處」的擺法，
最多 6 件，直到再放也沒有明顯增益。兩種模式：
  strict：縮放限制在素材「自然尺寸」的 0.7～1.3 倍（規範的 ±30%）
  loose ：縮放放寬到 0.4～2.0 倍（只當參考，看放寬能多蓋多少）
自然尺寸＝原圖寬超過 1200 者取 0.47 倍（與遊戲內 2048 寬角落放成約 960 寬一致），否則 1 倍。
指標：Coverage＝示意圖該區域的墨被蓋到幾成；Precision＝擺上去的素材墨有幾成落在示意圖的墨上。
分數門檻不在這裡定；由使用者看過結果後決定。墨＝暖色（橘、粉）且夠亮的像素。
"""
import glob, hashlib, json, os, sys
import numpy as np
from PIL import Image
import cv2

REF = 'asset/inbox/gpt/UI-guide/styles/A/'
PAGE = (1586, 992)
Q = 0.25   # 工作解析度（示意圖座標的 1/4）

ITEMS = {  # ID: (示意圖檔, 區域 x,y,w,h)
 'G-01': ('A_01_title.png', (0, 565.4, 1586, 426.6)),
 'G-02': ('A_01_title.png', (0, 0, 413.9, 188.5)),
 'G-03': ('A_01_title.png', (902.4, 319.4, 301.3, 221.2)),
 'G-04': ('A_02_character-select.png', (0, 505.4, 1588, 485.6)),
 'G-05': ('A_05_character-review.png', (904, 0, 682, 135.9)),
 'G-06': ('A_05_character-review.png', (0, 705.3, 1586, 286.7)),
 'G-07': ('A_05_character-review.png', (17.4, 0, 517, 110.1)),
 'G-08': ('A_07_world-create.png', (0, 0, 1586, 138.9)),
 'G-09': ('A_07_world-create.png', (0, 623, 1586, 369)),
 'G-10': ('A_07_world-create.png', (1229.2, 861.1, 333.1, 90.3)),
 'G-11': ('A_14_personal-panel.png', (22.2, 742, 858, 229.2)),
 'G-12': ('A_14_personal-panel.png', (0, 0, 775, 126)),
 'G-13': ('A_15_skill-space.png', (0, 0, 1586, 126)),
 'G-14': ('A_15_skill-space.png', (22.2, 87.3, 1544.8, 67.5)),
 'G-15': ('A_15_skill-space.png', (23.8, 92.3, 234.7, 72.4)),
}
EXCLUDE = ('UI-guide', 'UI-spec', 'proofs', 'sources', 'claude-review', 'Terrain', 'icon', 'orb', 'membrane',
           'contour', 'emblem', 'B_', 'mask', 'density', 'mist_tile', 'panel_edge', 'grid', 'stars', 'flow',
           'node_frame', 'ellipsoid', 'purple_flow', '_reference', 'panel_edge', 'UE-tested')


SPEC = 'asset/inbox/gpt/UI-spec-v9/'


def spec_item(iid):
    """ID 形如 A17-79：從 v9 規格 specs/A17.md 第 79 項取示意圖與區域。"""
    import re
    page, num = iid.rsplit('-', 1)
    txt = open(SPEC + 'specs/%s.md' % page, encoding='utf-8').read()
    ref = re.search(r'\(\.\./references/([^)]+)\)', txt).group(1)
    m = re.search(r'^\| %s \|[^|]*\| \[([\d.]+), ([\d.]+), ([\d.]+), ([\d.]+)\]' % num, txt, re.M)
    return SPEC + 'references/' + ref, tuple(float(v) for v in m.groups())


def warm(rgb):
    """暖色亮像素（橘、粉）。rgb: HxWx3 float 0-1。回傳 0/1 float。"""
    mx = rgb.max(-1); mn = rgb.min(-1)
    s = np.where(mx > 0, (mx - mn) / np.maximum(mx, 1e-6), 0)
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    hot = (r >= g) & (r >= b * 0.9)       # 偏紅橘粉，排除藍紫
    return ((mx > 0.55) & (s > 0.28) & hot).astype(np.float32)


def load_candidates():
    seen, out = set(), []
    for p in sorted(glob.glob('asset/inbox/gpt/**/*.png', recursive=True)):
        q = p.replace('\\', '/')
        if any(k in q for k in EXCLUDE):
            continue
        try:
            im = Image.open(p)
        except Exception:
            continue
        if im.mode != 'RGBA' or im.width < 50 or im.height < 20:
            continue
        h = hashlib.sha1(im.tobytes()).hexdigest()
        if h in seen:
            continue
        seen.add(h)
        d = max(1.0, im.width / 640)
        sm = im.resize((max(1, int(im.width / d)), max(1, int(im.height / d))), Image.LANCZOS)
        a = np.asarray(sm).astype(np.float32) / 255
        m = warm(a[..., :3]) * (a[..., 3] > 0.35)
        if m.sum() < 80:
            continue
        out.append(dict(path=q.split('asset/inbox/gpt/')[-1], native=im.size, d=d, rgba=sm, mask=m))
    return out



STRICT = (0.7, 0.85, 1.0, 1.15, 1.3)
LOOSE = (0.4, 0.55, 0.7, 0.85, 1.0, 1.15, 1.3, 1.6, 2.0)
ROTS = (-10, 0, 10)
PAD = 220   # 工作解析度下的外擴格數（候選可超出頁面邊緣）


def natural_w(native_w):
    return native_w * (0.47 if native_w > 1200 else 1.0)


def transform(c, width_page, flip, rot):
    w = max(2, int(round(width_page * Q)))
    h = max(2, int(round(w * c['rgba'].height / c['rgba'].width)))
    im = c['rgba'].resize((w, h), Image.LANCZOS)
    if flip:
        im = im.transpose(Image.FLIP_LEFT_RIGHT)
    if rot:
        im = im.rotate(rot, resample=Image.BICUBIC, expand=True)
    a = np.asarray(im).astype(np.float32) / 255
    m = warm(a[..., :3]) * (a[..., 3] > 0.35)
    return m, im


def build_bank(cands, scales):
    bank = []
    for ci, c in enumerate(cands):
        nat = natural_w(c['native'][0])
        for sc in scales:
            wp = nat * sc
            if wp < 30 or wp > 1500:
                continue
            for flip in (0, 1):
                for rot in ROTS:
                    m, im = transform(c, wp, flip, rot)
                    if m.sum() < 25 or m.shape[0] > 2 * PAD - 20 or m.shape[1] > 2 * PAD - 20:
                        continue
                    bank.append(dict(ci=ci, m=m, wp=float(wp), flip=flip, rot=rot, sc=sc, area=float(m.sum())))
    return bank


def pad(a):
    return cv2.copyMakeBorder(a, PAD, PAD, PAD, PAD, cv2.BORDER_CONSTANT, value=0)


def run_item(iid, cands, bank):
    fn, (x, y, w, h) = ITEMS[iid]
    page = Image.open(fn if os.path.exists(fn) else REF + fn).convert('RGB')   # 用原圖自己的尺寸，不強制縮到 1586×992
    small = page.resize((int(page.width * Q), int(page.height * Q)), Image.LANCZOS)
    t = warm(np.asarray(small).astype(np.float32) / 255)
    H, W = t.shape
    x0, y0 = max(0, int(round(x * Q))), max(0, int(round(y * Q)))
    x1, y1 = min(W, int(round((x + w) * Q))), min(H, int(round((y + h) * Q)))
    reg = np.zeros_like(t); reg[y0:y1, x0:x1] = 1
    rem = t * reg
    treg = float(rem.sum())
    nt = pad(1 - t)
    pieces = []
    for step in range(6):
        remp = pad(rem)
        best = None
        for b in bank:
            m = b['m']; th, tw = m.shape
            g = cv2.matchTemplate(remp, m, cv2.TM_CCORR) - 0.7 * cv2.matchTemplate(nt, m, cv2.TM_CCORR)
            ys = np.arange(g.shape[0]) - PAD + th / 2; xs = np.arange(g.shape[1]) - PAD + tw / 2
            ok = ((ys[:, None] >= y0) & (ys[:, None] <= y1) & (xs[None, :] >= x0) & (xs[None, :] <= x1))
            g = np.where(ok, g, -1e9)
            j, i = np.unravel_index(np.argmax(g), g.shape)
            if best is None or g[j, i] > best['gain']:
                best = dict(gain=float(g[j, i]), b=b, ox=int(i - PAD), oy=int(j - PAD))
        if best is None or best['gain'] < 0.015 * max(treg, 1):
            break
        m = best['b']['m']; th, tw = m.shape
        yy0, xx0 = max(0, best['oy']), max(0, best['ox'])
        yy1, xx1 = min(H, best['oy'] + th), min(W, best['ox'] + tw)
        sub = m[yy0 - best['oy']:yy1 - best['oy'], xx0 - best['ox']:xx1 - best['ox']]
        rem[yy0:yy1, xx0:xx1] *= (1 - (sub > 0.5))
        best['placed'] = (xx0, yy0, sub)
        pieces.append(best)
    covered = 1 - float(rem.sum()) / max(treg, 1)
    tot = sum(p['b']['area'] for p in pieces)
    inside = 0.0
    for p in pieces:
        xx0, yy0, sub = p['placed']
        inside += float((sub * t[yy0:yy0 + sub.shape[0], xx0:xx0 + sub.shape[1]]).sum())
    prec = inside / tot if tot else 0.0
    return page, t, pieces, (x0, y0, x1, y1), covered, prec


def render(iid, tag, page, t, pieces, rect, cands):
    x0, y0, x1, y1 = rect
    X0, Y0, X1, Y1 = [int(v / Q) for v in rect]
    crop = page.crop((X0, Y0, X1, Y1))
    canvas = Image.new('RGBA', page.size, (10, 8, 40, 255))
    cc = np.zeros(t.shape, bool)
    for p in pieces:
        b = p['b']; c = cands[b['ci']]
        _, im = transform(c, b['wp'], b['flip'], b['rot'])
        big = im.resize((int(im.width / Q), int(im.height / Q)), Image.LANCZOS)
        layer = Image.new('RGBA', page.size, (0, 0, 0, 0))
        layer.paste(big, (int(p['ox'] / Q), int(p['oy'] / Q)), big)
        canvas.alpha_composite(layer)
        xx0, yy0, sub = p['placed']
        cc[yy0:yy0 + sub.shape[0], xx0:xx0 + sub.shape[1]] |= sub > 0.5
    ov = np.zeros(t.shape + (3,), np.uint8)
    tb = t > 0.5
    ov[tb & ~cc] = (255, 60, 60); ov[cc & ~tb] = (60, 255, 60); ov[tb & cc] = (255, 255, 60)
    ovi = Image.fromarray(ov).resize(page.size, Image.NEAREST).crop((X0, Y0, X1, Y1))
    panels = [crop, canvas.convert('RGB').crop((X0, Y0, X1, Y1)), ovi]
    sc = min(1.0, 700 / crop.width)
    ims = [p.resize((max(1, int(p.width * sc)), max(1, int(p.height * sc)))) for p in panels]
    Ht = sum(i.height for i in ims) + 4 * len(ims)
    out = Image.new('RGB', (ims[0].width, Ht), (0, 0, 0)); yy = 0
    for i in ims:
        out.paste(i, (0, yy)); yy += i.height + 4
    out.save(f'shots_all/reuse/{iid}_{tag}.png')


if __name__ == '__main__':
    os.makedirs('shots_all/reuse', exist_ok=True)
    ids = sys.argv[1:] or list(ITEMS)
    for _i in ids:
        if _i not in ITEMS:
            ITEMS[_i] = spec_item(_i)
    cands = load_candidates()
    print(len(cands), '個候選素材', flush=True)
    banks = {'strict': build_bank(cands, STRICT), 'loose': build_bank(cands, LOOSE)}
    print({k: len(v) for k, v in banks.items()}, '個變換', flush=True)
    res = {}
    for iid in ids:
        res[iid] = {}
        for tag, bank in banks.items():
            page, t, pieces, rect, cov, prec = run_item(iid, cands, bank)
            render(iid, tag, page, t, pieces, rect, cands)
            res[iid][tag] = dict(coverage=round(cov, 3), precision=round(prec, 3), pieces=[
                dict(cand=cands[p['b']['ci']]['path'], width=round(p['b']['wp']), flip=p['b']['flip'], rot=p['b']['rot'],
                     scale=p['b']['sc'], gain=round(p['gain'], 1)) for p in pieces])
            print(iid, tag, '蓋到 %.0f%%' % (cov * 100), '精準 %.0f%%' % (prec * 100), len(pieces), '件：',
                  [os.path.basename(cands[p['b']['ci']]['path']) for p in pieces], flush=True)
        json.dump(res, open('shots_all/reuse/result_' + '_'.join(ids) + '.json', 'w', encoding='utf-8'), ensure_ascii=False, indent=1)
