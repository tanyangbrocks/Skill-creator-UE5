"""流帶系統試作（A07 創世畫面下緣）：用現有「雲身條」沿路徑彎曲、接現有捲頭，看能不能做出接近示意圖的連續流帶。
輸出 shots_all/ribbon_trial/A07_trial.png（上：示意圖下緣；下：試作）。
路徑是人工從示意圖讀的控制點（之後正式版改成每頁一份路徑資料）。
"""
import numpy as np, cv2
from PIL import Image, ImageFilter
from scipy.interpolate import splprep, splev
from scipy.spatial import cKDTree

B = 'asset/inbox/gpt/'
REF = Image.open(B + 'UI-guide/styles/A/A_07_world-create.png').convert('RGB')
W, H = 1586, 992
REF = REF.resize((W, H), Image.LANCZOS)
Y0 = 600                                   # 取下緣 600～992
body = Image.open(B + 'UI-A-UE-revision-02/assets/A01_cloud_body_v2.png').convert('RGBA')
head = Image.open(B + 'UI-A-representatives-01/assets/A02_cloud_head_left.png').convert('RGBA').transpose(Image.FLIP_LEFT_RIGHT)

# 路徑控制點（示意圖座標，y 已加 Y0）
pts = np.array([(0, 668), (50, 697), (98, 750), (86, 792), (125, 828), (205, 846), (268, 905), (340, 944), (450, 952),
                (560, 935), (650, 940), (730, 938)], float)
tck, _ = splprep([pts[:, 0], pts[:, 1]], s=300, k=3)
u = np.linspace(0, 1, 2000)
px, py = splev(u, tck)
P = np.stack([px, py], 1)
seg = np.r_[0, np.cumsum(np.hypot(np.diff(px), np.diff(py)))]
tree = cKDTree(P)

# 沿路徑彎曲雲身條：條的高 272 對應流帶寬度 THICK
THICK = 120
tex = np.asarray(body).astype(np.float32) / 255
th, tw = tex.shape[:2]
scale = THICK / th
yy, xx = np.mgrid[0:H, 0:W]
d, idx = tree.query(np.stack([xx.ravel(), yy.ravel()], 1))
d = d.reshape(H, W); idx = idx.reshape(H, W)
# 法線方向的有號距離
tan = np.gradient(P, axis=0); tan /= np.linalg.norm(tan, axis=1, keepdims=True) + 1e-9
nor = np.stack([-tan[:, 1], tan[:, 0]], 1)
rel = np.stack([xx, yy], -1) - P[idx]
sd = (rel * nor[idx]).sum(-1)
s = seg[idx]
# 寬度沿路徑變化：左端細、中段粗、接頭處收細
t = s / seg[-1]
width = THICK * (0.45 + 0.55 * np.sin(np.clip(t * 1.2, 0, 1) * np.pi * 0.9) ** 0.7)
width = np.clip(width, 40, THICK)
v = 0.5 + sd / width                      # 0..1 across
mapx = ((s / scale) % tw).astype(np.float32)
mapy = np.clip(v * th, 0, th - 1).astype(np.float32)
samp = cv2.remap(tex, mapx, mapy, cv2.INTER_LINEAR, borderMode=cv2.BORDER_WRAP)
inside = ((v >= 0) & (v <= 1)).astype(np.float32)
edge = np.clip(np.minimum(v, 1 - v) * 6, 0, 1)
fade_start = np.clip(s / 60, 0, 1)        # 起點淡入
fade_end = np.clip((seg[-1] - s) / 120, 0, 1)   # 與捲頭相接處淡出
alpha = samp[..., 3] * inside * edge * fade_start * fade_end
layer_body = np.dstack([samp[..., :3], alpha])

# 捲頭：鏡像後捲在右、尾在左；縮放到寬 620，尾端對到路徑終點
hw = 620; hh = int(head.height * hw / head.width)
hd = head.resize((hw, hh), Image.LANCZOS)
canvas = Image.new('RGBA', (W, H), (0, 0, 0, 0))
bl = Image.fromarray((layer_body * 255).astype(np.uint8), 'RGBA')
canvas.alpha_composite(bl)
hx = int(P[-1][0] - 210); hy = int(P[-1][1] - hh * 0.70)
layer = Image.new('RGBA', (W, H), (0, 0, 0, 0)); layer.paste(hd, (hx, hy), hd)
canvas.alpha_composite(layer)

# 簡單紫霧底（程式，不用素材）
bg = Image.new('RGBA', (W, H), (14, 10, 58, 255))
fog = np.zeros((H, W), np.float32)
for cx, cy, r, a in [(200, 960, 260, .55), (700, 985, 330, .5), (1250, 960, 300, .55), (60, 760, 160, .35)]:
    fog += a * np.exp(-(((xx - cx) / r) ** 2 + ((yy - cy) / (r * .45)) ** 2))
fogimg = np.dstack([np.full((H, W), 120), np.full((H, W), 70), np.full((H, W), 190), np.clip(fog, 0, .75) * 255]).astype(np.uint8)
bg.alpha_composite(Image.fromarray(fogimg, 'RGBA'))
bg.alpha_composite(canvas)
trial = bg.convert('RGB')
out = Image.new('RGB', (W, (H - Y0) * 2 + 6), (0, 0, 0))
out.paste(REF.crop((0, Y0, W, H)), (0, 0)); out.paste(trial.crop((0, Y0, W, H)), (0, H - Y0 + 6))
out.save('shots_all/ribbon_trial/A07_trial.png'); print(out.size)
