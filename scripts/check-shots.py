"""截圖自動檢查：偵測「畫面下半部出現大片天空色」（疑似地形缺面／透明）與「整張幾乎一色」。
用法：python scripts/check-shots.py <截圖資料夾或檔案> [--sky R,G,B]
輸出每張圖：下半部天空色比例、下半部顏色種類數、判定。只讀檔，不刪不改。"""
import sys, glob, os
from PIL import Image
def analyze(path, sky):
    im = Image.open(path).convert('RGB'); w, h = im.size
    im = im.resize((max(1, w // 8), max(1, h // 8)))
    w, h = im.size; px = im.load()
    def near(c, s, t=40): return sum(abs(a - b) for a, b in zip(c, s)) < t * 3 // 2
    lo = [px[x, y] for y in range(h * 6 // 10, h) for x in range(w)]
    # 天空色：未指定時取畫面最上緣中央的顏色
    s = sky or px[w // 2, 2]
    sky_ratio = sum(1 for c in lo if near(c, s)) / len(lo)
    uniq = len(set((c[0] // 16, c[1] // 16, c[2] // 16) for c in lo))
    verdict = '疑似缺面（下方大片天空色）' if sky_ratio > 0.25 else ('疑似單色畫面' if uniq < 6 else '正常')
    return sky_ratio, uniq, s, verdict
if __name__ == '__main__':
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    sky = None
    if '--sky' in sys.argv: sky = tuple(int(v) for v in sys.argv[sys.argv.index('--sky') + 1].split(','))
    args = [a for a in args if a != ','.join(map(str, sky or ()))]
    files = []
    for a in args or ['.']:
        files += sorted(glob.glob(os.path.join(a, '*.png'))) if os.path.isdir(a) else [a]
    for f in files:
        r, u, s, v = analyze(f, sky)
        print(f'{os.path.basename(f)}\t天空色比例={r:.2f}\t下半部色種={u}\t參考天空色={s}\t{v}')
