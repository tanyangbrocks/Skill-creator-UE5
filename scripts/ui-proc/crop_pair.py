"""同一正規化區域把遊戲截圖與示意圖並排放大。用法: python -I crop_pair.py <遊戲截圖> <示意圖> x0,y0,x1,y1(0~1) out.png [倍率]"""
import sys
from PIL import Image
g, r, box, out = sys.argv[1], sys.argv[2], [float(v) for v in sys.argv[3].split(',')], sys.argv[4]
k = float(sys.argv[5]) if len(sys.argv) > 5 else 2
ims = []
for p in (g, r):
    im = Image.open(p).convert('RGB'); w, h = im.size
    c = im.crop((int(box[0]*w), int(box[1]*h), int(box[2]*w), int(box[3]*h)))
    c = c.resize((int(c.width*k*1586/w), int(c.height*k*1586/w))) if p == g else c.resize((int(c.width*k), int(c.height*k)))
    ims.append(c)
H = max(i.height for i in ims); o = Image.new('RGB', (ims[0].width + ims[1].width + 6, H), (25, 25, 25))
o.paste(ims[0], (0, 0)); o.paste(ims[1], (ims[0].width + 6, 0)); o.save(out); print(out, o.size)
