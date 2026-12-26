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
    # 平坦度：下半部相鄰像素差很小的比例。空洞（只剩天空或霧）很平滑，有地形則稜線多
    flat = 0; tot = 0
    for y in range(h * 6 // 10, h - 1):
        for x in range(w - 1):
            a, b, c2 = px[x, y], px[x + 1, y], px[x, y + 1]
            tot += 1
            if sum(abs(i - j) for i, j in zip(a, b)) + sum(abs(i - j) for i, j in zip(a, c2)) < 12: flat += 1
    flat_ratio = flat / max(1, tot)
    if flat_ratio > 0.8: sky_ratio = max(sky_ratio, flat_ratio)   # 幾乎全平滑也視為缺面
    verdict = '疑似缺面（下方大片天空色）' if sky_ratio > 0.25 else ('疑似單色畫面' if uniq < 6 else '正常')
    return sky_ratio, uniq, s, verdict
def compare(root):
    """分層比較：root 底下每個子資料夾＝一個條件（default/unlit/wire/nopost/...），各放同位置同視角的截圖。
    以 default 為基準，列出每個條件的下半部天空色比例、非天空像素比例、平均亮度與判定，
    並把「相對 default 恢復了多少」寫成報告 <root>/compare_report.txt。只讀圖，不刪不改。"""
    conds = sorted(d for d in os.listdir(root) if os.path.isdir(os.path.join(root, d)))
    rows = {}
    for c in conds:
        imgs = sorted(glob.glob(os.path.join(root, c, '*.png')))
        for f in imgs:
            im = Image.open(f).convert('RGB'); w, h = im.size
            im = im.resize((max(1, w // 8), max(1, h // 8))); w, h = im.size; px = im.load()
            r, u, sk, v = analyze(f, None)
            lum = sum(sum(px[x, y]) / 3 for y in range(h) for x in range(w)) / (w * h)
            rows.setdefault(c, []).append((os.path.basename(f), r, u, lum, v))
    out = ['條件\t截圖\t天空色比例\t色種\t平均亮度\t判定\t相對default']
    base = {n: r for n, r, *_ in rows.get('default', [])}
    for c in conds:
        for n, r, u, lum, v in rows.get(c, []):
            d = ''
            if c != 'default' and n in base:
                d = f'天空色比例 {r - base[n]:+.2f}' + ('（改善）' if r < base[n] - 0.15 else '（無明顯差異）')
            out.append(f'{c}\t{n}\t{r:.2f}\t{u}\t{lum:.0f}\t{v}\t{d}')
    out.append('')
    out.append('判讀：某條件使「下半部天空色比例」明顯下降，代表該條件關掉的功能就是畫面缺面的原因；全部條件都沒改善，才懷疑網格真的沒建（再看線框圖與 [NearMesh]）。')
    open(os.path.join(root, 'compare_report.txt'), 'w', encoding='utf-8').write('\n'.join(out))
    print('\n'.join(out))

if __name__ == '__main__':
    if '--compare' in sys.argv:
        compare(sys.argv[sys.argv.index('--compare') + 1]); sys.exit(0)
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
