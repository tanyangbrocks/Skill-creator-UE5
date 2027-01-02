# -*- coding: utf-8 -*-
"""
scan_fab_vfx.py — 不開 Editor，掃 Content/ 內所有 Niagara System，輸出 docs/設定-特效包內容.json。
判斷方式：.uasset 開頭的名稱表含 NiagaraSystem（系統）且不含 NiagaraEmitter 為主要類別的檔案，
並排除檔名明顯是子系統／發射器的（Emitter、_Sub、NE_ 開頭）。只是名稱表線索，沒有在 Editor 內驗證。
每筆：資料夾（包）、名稱、/Game 路徑（給登記表用）、名稱表內出現的「User.」參數名。
用法：python -I scripts/scan_fab_vfx.py
"""
import json, os, re, sys, time
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
CONTENT = os.path.join(ROOT, 'Content')
OUT = os.path.join(ROOT, 'docs', '設定-特效包內容.json')
SKIP_TOP = {'Celestial', 'Data', 'UI', 'Icons', 'Items', 'Characters', 'Mobs', 'Decorations', 'Audio', 'Terrain', 'VoxelMaterials', 'Weapons', 'Placed', '__ExternalActors__', '__ExternalObjects__', 'Abilities', 'SkEdAssets', 'SkEdIcons', 'SkEdUiBases'}

def main():
    items = []
    for dp, dn, fn in os.walk(CONTENT):
        rel = os.path.relpath(dp, CONTENT).replace('\\', '/')
        top = rel.split('/')[0]
        if top in SKIP_TOP: continue
        for f in fn:
            if not f.endswith('.uasset'): continue
            name = f[:-7]
            if re.search(r'Emitter|^NE_|_Emitter', name): continue
            p = os.path.join(dp, f)
            isNS = name.startswith('NS_') or '_NS_' in name
            if not isNS and not re.search(r'^(VFX_|P_|FX_|N_)', name) and not re.search(r'Niagara|_FX$|Effect', name):
                with open(p, 'rb') as h: head0 = h.read(12000)
                if b'NiagaraSystem' not in head0: continue
            with open(p, 'rb') as h: head = h.read(200000)
            if not isNS and (b'NiagaraSystem' not in head or b'/Script/Niagara' not in head): continue
            users = sorted({m.decode() for m in re.findall(rb'User\.[A-Za-z0-9_ ]{1,40}', head)})
            rp = ('' if rel == '.' else rel + '/')
            items.append({'pack': top, 'name': name, 'path': '/Game/%s%s.%s' % (rp, name, name), 'userParams': users})
    items.sort(key=lambda x: (x['pack'], x['name']))
    packs = {}
    for i in items: packs[i['pack']] = packs.get(i['pack'], 0) + 1
    json.dump({'scanned': time.strftime('%F'), 'note': '名稱表線索，未在 Editor 內驗證', 'packs': packs, 'systems': items}, open(OUT, 'w', encoding='utf-8', newline='\n'), ensure_ascii=False, indent=1)
    print('Niagara 系統 %d 個，分布在 %d 個資料夾' % (len(items), len(packs)))
    for k, v in sorted(packs.items()): print(' ', k, v)
main()
