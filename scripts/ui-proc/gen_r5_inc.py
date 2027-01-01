# 重新產生 SkEdR5Parts.inc（第五輪素材的畫布與可見範圍表）。用法：python -I scripts/ui-proc/gen_r5_inc.py
import json, glob
p = 'asset/inbox/gpt/UI-StyleA-R5-SourceSeparated/StyleA_R5/assets/'
rows = []
for f in sorted(glob.glob(p + 'R5_*.json')):
    a = json.load(open(f, encoding='utf-8'))
    c = a['canvas']; b = a['alpha_bbox']
    rows.append('\t{ TEXT("%s"), %d, %d, %d, %d, %d, %d },' % ('A_R5_' + a['id'][3:], c[0], c[1], b[0], b[1], b[2], b[3]))
hdr = '// 由 scripts/ui-proc/gen_r5_inc.py 產生（資料來源：GPT 第五輪包的各件 JSON 的 canvas 與 alpha_bbox，單位＝貼圖像素）。不要手改。\n// 欄位：名稱、畫布寬、畫布高、可見範圍 x0、y0、x1、y1（用來裁切 UV，讓圖不帶透明邊地貼進版面）\n'
open('Plugins/SkillEditorUI/Source/SkillEditorUI/Private/UI/SkEdR5Parts.inc', 'w', encoding='utf-8').write(hdr + '\n'.join(rows) + '\n')
print(len(rows))
