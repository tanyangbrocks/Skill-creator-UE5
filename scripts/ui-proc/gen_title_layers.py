# 從 GPT 標題包 layout.json 產生 Source/SkillCreatorRuntime/Private/TitleArtLayers.inc（22 個圖層實例）。
# 用法：python -I scripts/ui-proc/gen_title_layers.py
import json
P='asset/inbox/gpt/SkillCreator_Title_Animation_Complete_v2/Title-Layers-v2/'
d=json.load(open(P+'layout.json'))
out=['// 由 scripts/ui-proc/gen_title_layers.py 從 GPT 標題包 layout.json 產生，請勿手改。畫布 2048x1024。',
'// { 貼圖鍵, 左, 上, 寬, 高, 錨點X, 錨點Y, Z, UV左, UV上, UV寬, UV高(像素，0=整張), 圖層ID }']
for l in sorted(d['layers'],key=lambda x:x['z']):
    f=l['file'].split('/')[-1][:-4]; key='A_title_'+f
    r=l['draw_rect']; a=l['anchor_canvas']; c=l.get('source_crop',[0,0,0,0])
    F=lambda v:(('%.4f'%v).rstrip('0')+'0' if ('%.4f'%v).rstrip('0').endswith('.') else ('%.4f'%v).rstrip('0'))+'f'
    out.append('{TEXT("%s"),%s,%s,%s,%s,%s,%s,%d,%s,%s,%s,%s,TEXT("%s")},'%((key,)+tuple(F(x) for x in r)+(F(a[0]),F(a[1]),l['z'])+tuple(F(x) for x in c)+(l['id'],)))
open('Source/SkillCreatorRuntime/Private/TitleArtLayers.inc','w',encoding='utf-8').write('\n'.join(out)+'\n')
print(len(out)-2)
