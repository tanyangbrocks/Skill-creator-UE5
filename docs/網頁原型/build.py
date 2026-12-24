# 產生 index.html：把設定集（docs/設定集/index.html 的 SK_ENGRAVES）與 C++ 圖騰庫的資料抽成 DATA 後塞進 template.html
import re, json, sys, io
root = '/home/user/skill-creator-ue5/'
s = open(root + 'docs/設定集/index.html', encoding='utf-8').read()
rows = json.loads(re.search(r'^const SK_ENGRAVES = (.*?);\n', s, re.M).group(1))
lib = open(root + 'Plugins/AbilitySystem/Source/AbilitySystem/Private/TotemLibrary.cpp', encoding='utf-8').read()
base = {m.group(1): (int(m.group(3)), int(m.group(4) or 1)) for m in re.finditer(r'Add\(TEXT\("([a-z_]+)"\),\s*TEXT\("([^"]+)"\),\s*ETotemType::\w+,\s*(\d+)(?:,\s*(\d+))?\)', lib)}
def ap(totem): return base[totem][0]
def lv(totem): return base[totem][1]
A = []   # 動作刻印：{id,name,ap,lv,opts:[{v,name,ap,lv}]}
def merged(i, name, fam, opts):
    A.append({'id': i, 'name': name, 'opts': [{'v': v, 'name': n, 'ap': ap(t), 'lv': lv(t)} for v, n, t in opts]})
merged('act_summon', '召喚', 'summon', [(k, n, 'summon_' + k) for k, n in [('minion','精靈'),('turret','砲台'),('guardian','護衛'),('weapon','武器'),('building','建築'),('vehicle','載具')]])
merged('act_area', '範圍衝擊', 'area', [('fan','扇形衝擊','area_fan'),('around','周身衝擊','area_around'),('distant','遠距圓形衝擊','area_distant'),('beam','射線衝擊','area_beam')])
merged('act_projectile', '投射物', 'projectile', [('energy','能量投射','projectile_energy'),('physical','實物投射','projectile_physical')])
merged('act_technique', '戰技發動', 'technique', [('sword','劍技（需持劍）','technique_sword'),('punch','打擊（原拳擊）','technique_punch')])
single = [('act_technique_shield','盾防發動','technique_shield'),('act_passive_continuous','持續偵測發動','passive_continuous'),('act_passive_switch','開關切換發動','passive_switch'),
 ('act_morph_speed','加速形態發動','morph_speed'),('act_morph_flight','飛行形態發動','morph_flight'),('act_morph_invisible','隱身形態發動','morph_invisible'),('act_morph_strengthen','強化形態發動','morph_strengthen'),('act_morph_possession','附體形態發動','morph_possession'),
 ('act_dash','衝刺','displace_dash'),('act_teleport','瞬移','displace_teleport'),('act_dodge','閃避翻滾','displace_dodge'),('act_portal','傳送門建立','displace_portal'),
 ('act_domain_barrier','結界領域發動','domain_barrier'),('act_domain_terrain','地形改造發動','domain_terrain'),('act_domain_weather','天候操控發動','domain_weather')]
for i, n, t in single: A.append({'id': i, 'name': n, 'ap': ap(t), 'lv': lv(t)})
M = []   # 修飾刻印
menus = {'attach_status': 'status', 'attach_element': 'element', 'attach_law': 'law'}
for r in rows:
    if not r[7].startswith('修飾'): continue
    m = {'id': r[0], 'name': r[1], 'group': r[2], 'ap': int(r[4]) if str(r[4]).isdigit() else 0, 'restr': r[0].startswith('yellow_')}
    if r[0] in menus:
        opts = []
        for mm in re.finditer(r'附加([^（、，。]+)（(\d+) 點', r[8]):
            lm = re.search(r'LV(\d+)', r[8][mm.end():mm.end()+40])
            opts.append({'v': mm.group(1), 'name': mm.group(1), 'ap': int(mm.group(2)), 'lv': int(lm.group(1)) if lm else 1})
        m['opts'] = opts; m['ap'] = 0
    M.append(m)
MANA = [(k, n) for k, n in re.findall(r'FName\("([a-z_]+)"\),\s*FText::FromString\(TEXT\("([^"]+)"\)\)', open(root + 'Source/SkillCreatorRuntime/Private/SkillCreatorSkillContent.cpp', encoding='utf-8').read())]
FLOW = [  # 流程刻印（2026-12-23 分類；能力點待定先放 0）
 {'id':'flow_setvar','name':'設定變數','ph':'變數名稱'},{'id':'flow_setprop','name':'設定實體屬性','opts':[{'v':'hp','name':'血量','ap':0,'lv':1},{'v':'x','name':'座標 X','ap':0,'lv':1},{'v':'y','name':'座標 Y','ap':0,'lv':1},{'v':'z','name':'座標 Z','ap':0,'lv':1}]},
 {'id':'flow_wait','name':'等待','ph':'秒數'},{'id':'flow_broadcast','name':'廣播','ph':'訊號名稱'},
 {'id':'flow_anchor','name':'設錨點','ph':'錨點名稱'},{'id':'flow_rewind','name':'回溯','ph':'錨點名稱'},
 {'id':'flow_end','name':'終止技能整構'},
 {'id':'flow_loopctl','name':'跳出／繼續','opts':[{'v':'break','name':'跳出','ap':0,'lv':1},{'v':'continue','name':'繼續','ap':0,'lv':1}]},
 {'id':'flow_call','name':'呼叫定義圖騰'},{'id':'flow_cast','name':'施放其他技能整構','ph':'技能名稱'}]
for f in FLOW: f['flow'] = True; f['ap'] = 0; f['lv'] = 1
data = {'actions': A, 'flow': FLOW, 'mods': M, 'mana': MANA}
t = open(root + 'docs/網頁原型/template.html', encoding='utf-8').read()
open(root + 'docs/網頁原型/index.html', 'w', encoding='utf-8').write(t.replace('/*DATA*/', 'const DATA = ' + json.dumps(data, ensure_ascii=False) + ';'))
print(len(A), len(M), len(MANA))
