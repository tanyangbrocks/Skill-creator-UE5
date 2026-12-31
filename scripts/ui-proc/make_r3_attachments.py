"""產生「給 GPT 第三輪」附件：每項各一張示意圖裁圖（3 倍）＋一張遊戲與示意圖同位置並排圖。
用法：python -I scripts/ui-proc/make_r3_attachments.py
座標＝示意圖原生 1586×992（v9 規格元件矩形）；遊戲截圖取 shots_all/ 內最近一次打包拍的圖。"""
import subprocess, sys
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
REF = ROOT / 'asset/inbox/gpt/UI-guide/styles/A'
SHOTS = ROOT / 'shots_all'
OUT = ROOT / 'docs/給GPT附件/R3'
OUT.mkdir(parents=True, exist_ok=True)
W, H = 1586, 992

# (編號, 示意圖, 遊戲截圖, 區域 x,y,w,h, 說明)
ITEMS = [
    ('R3-1_A07_confirm', 'A_07_world-create.png', 'worldcreate.png', (1170, 830, 440, 150)),
    ('R3-2_A15_title_frame', 'A_15_skill-space.png', 'panel2.png', (0, 60, 380, 130)),
    ('R3-3_A14_fog_full', 'A_14_personal-panel.png', 'panel0.png', (0, 0, W, H)),
    ('R3-3_A15_fog_full', 'A_15_skill-space.png', 'panel2.png', (0, 0, W, H)),
    ('R3-4_A01_enter', 'A_01_title.png', 'title.png', (620, 480, 340, 220)),
    ('R3-5_A07_inputs', 'A_07_world-create.png', 'worldcreate.png', (150, 110, 480, 190)),
]

for name, ref, shot, (x, y, w, h) in ITEMS:
    im = Image.open(REF / ref).convert('RGBA')
    sc = 1 if w >= W else 3
    im.crop((x, y, x + w, y + h)).resize((w * sc, h * sc), Image.LANCZOS).save(OUT / f'{name}_ref_x{sc}.png')
    region = f'{x / W:.5f},{y / H:.5f},{(x + w) / W:.5f},{(y + h) / H:.5f}'
    subprocess.run([sys.executable, '-I', str(ROOT / 'scripts/ui-proc/crop_pair.py'), str(SHOTS / shot), str(REF / ref), region,
                    str(OUT / f'{name}_cmp.png'), '1' if sc == 1 else '2'], check=True)
print('done', OUT)
