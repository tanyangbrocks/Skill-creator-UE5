"""動作預覽器：把動作規格畫成火柴人連拍圖（正面＋側面）與軌跡圖。用法：
  python3 scripts/anim/preview.py scripts/anim/specs/wave.json --out /tmp/wave.png [--frames 10]
輸出一張 PNG：上排側視（看前後與高度）、中排正視（看左右）、下排各關鍵關節的軌跡（側視）。同時列出自動檢查的警告。"""
import argparse, sys, os
sys.path.insert(0, os.path.dirname(__file__))
import numpy as np
from PIL import Image, ImageDraw, ImageFont
import skeleton as sk
import motion as mo

BONE_LINES = [(c, p) for c, p, _ in sk.BONES if p and not any(x in c for x in ("Thumb", "Index", "Middle", "Ring", "Pinky"))]
COL_L, COL_R, COL_C = (60, 130, 230), (230, 90, 70), (60, 60, 60)

def _col(name):
    return COL_L if name.startswith("Left") else COL_R if name.startswith("Right") else COL_C

def _font(size):
    for path in ("C:/Windows/Fonts/msjh.ttc", "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc", "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc", "/Library/Fonts/Arial Unicode.ttf"):
        if os.path.exists(path):
            return ImageFont.truetype(path, size)
    return ImageFont.load_default()

def draw_frame(d, world, view, origin, scale, tip=None, alpha=255):
    def P(v):
        x = v[0] if view == "front" else v[2]
        return (origin[0] + x * scale, origin[1] - v[1] * scale)   # 正視：角色的左邊在畫面右邊
    for c, p in BONE_LINES:
        d.line([P(world[c]), P(world[p])], fill=_col(c) + (alpha,), width=3)
    hx, hy = P(world["Head"]); r = 7 * scale
    d.ellipse([hx - r, hy - r, hx + r, hy + r], outline=COL_C + (alpha,), width=2)
    if tip is not None:
        d.line([P(world["RightHand"]), P(tip)], fill=(30, 160, 60, alpha), width=4)

def render(spec, out, nframes=10, cell=(190, 260)):
    frames = mo.sample(spec)
    warns, metrics = mo.check(spec, frames)
    n = min(nframes, len(frames))
    idx = [round(i * (len(frames) - 1) / max(1, n - 1)) for i in range(n)]
    W = cell[0] * n; H = cell[1] * 2 + 330
    img = Image.new("RGBA", (W, H), (250, 250, 252, 255)); d = ImageDraw.Draw(img, "RGBA")
    font = _font(13)
    scale = (cell[1] - 40) / 200.0
    for row, view in enumerate(("side", "front")):
        for c, fi in enumerate(idx):
            fr = frames[fi]
            ox = c * cell[0] + cell[0] / 2; oy = row * cell[1] + cell[1] - 20
            d.line([(c * cell[0] + 5, oy), (c * cell[0] + cell[0] - 5, oy)], fill=(180, 180, 180, 255), width=1)   # 地面線
            shift = np.array([-fr["root_pos"][0] if view == "front" else -fr["root_pos"][2], 0, 0]) * 0   # 位移直接畫出來，不扣掉
            wd = {k: v for k, v in fr["world"].items()}
            draw_frame(d, wd, view, (ox, oy), scale, mo.prop_tip(fr, spec))
            d.text((c * cell[0] + 6, row * cell[1] + 4), f"{'側' if view == 'side' else '正'} t={fr['t']:.2f}s", fill=(80, 80, 80, 255), font=font)
    # 軌跡（側視；自動縮放到版面）
    oy0 = cell[1] * 2; trw = W // 2
    d.text((6, oy0 + 4), "軌跡（側視：橫＝前後、縱＝高度；紅＝右手、藍＝左手、綠＝手持物尖端、灰＝腳；圓圈＝起點）", fill=(80, 80, 80, 255), font=font)
    series = [("RightHand", (230, 90, 70, 255), None), ("LeftHand", (60, 130, 230, 255), None), ("LeftFoot", (150, 150, 150, 255), None), ("RightFoot", (150, 150, 150, 255), None)]
    if spec.get("prop"):
        series.append((None, (30, 160, 60, 255), lambda fr: mo.prop_tip(fr, spec)))
    data = [[(g(fr) if g else fr["world"][nm]) for fr in frames] for nm, _, g in series]
    allp = np.array([[v[2], v[1]] for ser in data for v in ser])
    lo, hi = allp.min(axis=0) - 8, allp.max(axis=0) + 8
    sc = min((trw - 40) / max(1.0, hi[0] - lo[0]), 280 / max(1.0, hi[1] - lo[1]))
    def tp(v): return (20 + (v[2] - lo[0]) * sc, oy0 + 24 + (hi[1] - v[1]) * sc)
    for (nm, col, g), ser in zip(series, data):
        pts = [tp(v) for v in ser]
        d.line(pts, fill=col, width=2)
        d.ellipse([pts[0][0] - 4, pts[0][1] - 4, pts[0][0] + 4, pts[0][1] + 4], outline=col)
    gy = oy0 + 24 + (hi[1] - 0) * sc
    if oy0 < gy < oy0 + 330: d.line([(10, gy), (trw - 10, gy)], fill=(180, 180, 180, 255))
    # 檢查結果
    y = oy0 + 20
    d.text((trw + 10, oy0 + 4), f"動作 {spec['id']}　{spec['duration']}s　{spec.get('fps', 30)}fps　{len(frames)} 格", fill=(30, 30, 30, 255), font=font)
    for w in (warns or ["（沒有警告）"]):
        d.text((trw + 10, y), w, fill=(200, 60, 40, 255) if warns else (40, 140, 60, 255), font=font); y += 14
    img.convert("RGB").save(out)
    return warns, metrics

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("spec"); ap.add_argument("--out", required=True); ap.add_argument("--frames", type=int, default=10)
    a = ap.parse_args()
    w, m = render(mo.load(a.spec), a.out, a.frames)
    print("警告：", *w, sep="\n  ") if w else print("沒有警告")
    print("指標：", {k: (round(v, 2) if isinstance(v, float) else v) for k, v in m.items()})
