"""把 shots_all/crops/<卡>/ 裡指定編號的並排裁圖疊成一張總覽。用法: python -I crop_sheet.py A14 3,11,13 out.png"""
import sys
from PIL import Image
card, ids, out = sys.argv[1], [int(x) for x in sys.argv[2].split(',')], sys.argv[3]
ims = []
for i in ids:
    im = Image.open(f'shots_all/crops/{card}/{i:02d}.png')
    if im.width > 1100: im = im.resize((1100, int(im.height * 1100 / im.width)))
    ims.append(im)
o = Image.new('RGB', (max(i.width for i in ims), sum(i.height + 4 for i in ims)), (25, 25, 25)); y = 0
for im in ims: o.paste(im, (0, y)); y += im.height + 4
o.save(out); print(out, o.size)
