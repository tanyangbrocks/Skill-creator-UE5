"""清理 GPT 透明背景圖的去背殘邊（黃、紅色鍵殘留）。不改原檔，輸出副本。
用法：python clean_matte.py 輸入.png 輸出.png
做法：半透明且顏色像色鍵（黃、純紅）的像素——離不透明主體 >R 像素就整個清掉；
      靠近主體的，顏色改成最近主體像素的顏色，保留透明度。
      另外把透明度 <40 的像素顏色統一換成最近主體色（外擴填色），防止雙線性取樣時滲黃、滲紅。"""
import sys, numpy as np
from PIL import Image
from scipy import ndimage as ndi
R = 4
def clean(src, dst):
    im = np.array(Image.open(src).convert('RGBA'))
    f = im.astype(np.int32)
    r, g, b, a = f[..., 0], f[..., 1], f[..., 2], f[..., 3]
    core = a >= 245
    dist, (iy, ix) = ndi.distance_transform_edt(~core, return_indices=True)
    yellow = (r > 150) & (g > 120) & (b < 110) & (r - b > 90) & (g - b > 60)
    red = (r > 130) & (g < 90) & (b < 90)
    key = (yellow | red) & (a > 0) & (a < 245)
    near_color = im[iy, ix, :3]
    out = im.copy()
    far = key & (dist > R)
    out[far] = (0, 0, 0, 0)
    near = key & (dist <= R)
    # 近邊：只在顏色與最近主體色差大時才換色
    diff = np.abs(f[..., :3] - near_color.astype(np.int32)).sum(-1)
    fix = near & (diff > 90)
    out[fix, :3] = near_color[fix]
    # 完全透明與極淡的像素，顏色改成最近主體色（邊緣外擴），避免縮放、雙線性取樣時滲出殘色
    pad = out[..., 3] < 40
    out[pad, :3] = near_color[pad]
    Image.fromarray(out).save(dst)
    return int(far.sum()), int(fix.sum()), int(key.sum())
if __name__ == '__main__':
    print(clean(sys.argv[1], sys.argv[2]))
