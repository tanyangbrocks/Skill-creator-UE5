# -*- coding: utf-8 -*-
"""把 GPT 點擊特效包 StyleA-click-v1 的 config.json 轉成 C++ 資料表（ClickFXConfig.h）。
輸出：Source/SkillCreatorRuntime/Private/ClickFXConfig.h
用法：python -I scripts/ui-proc/gen_clickfx_header.py
資料來源只有 config.json；改數值請重新跑本腳本，不要手改產生檔。
曲線與時間常數（ANIMATION.md）不在 config.json，寫在 UStyleAClickFXWidget.cpp，並以 runtime.js 的取樣值核對（見 verify_clickfx_curves.js）。
"""
import json, os
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
PK = os.path.join(ROOT, 'asset', 'inbox', 'gpt', 'StyleA-click-v1', 'config.json')
OUT = os.path.join(ROOT, 'Source', 'SkillCreatorRuntime', 'Private', 'ClickFXConfig.h')
C = json.load(open(PK, encoding='utf-8'))
def f(x): return repr(float(x)) + 'f'
L = ['// 由 scripts/ui-proc/gen_clickfx_header.py 從 GPT config.json 產生，請勿手改。',
     '#pragma once', '#include "CoreMinimal.h"', '', 'namespace ClickFX', '{']
L.append('constexpr float OriginX = %s, OriginY = %s;' % (f(C['origin'][0]), f(C['origin'][1])))
L.append('constexpr float ForegroundSpan = %s;   // 前景構圖跨度（原圖單位）' % f(C['foreground_design_span']))
L.append('constexpr float DefaultForegroundPx = %s;' % f(C['default_foreground_px']))
L.append('constexpr float LifeMs = %s;' % f(C['life_ms']))
L.append('constexpr int32 EventPoolCap = %d;' % C['repeat']['event_pool_cap'])
L.append('constexpr int32 WaterKeepNewest = %d;' % C['repeat']['water_keep_newest'])
L.append('constexpr float ForegroundOldFadeMs = %s;' % f(C['repeat']['foreground_old_fade_ms']))
L.append('constexpr float WaterOldFadeMs = %s;' % f(C['repeat']['water_old_fade_ms']))
w = C['water']
L.append('constexpr float WaterSpawnMs[3] = {%s};' % ', '.join(f(x) for x in w['spawn_ms']))
L.append('constexpr float WaterMaxRadiusPx[3] = {%s};' % ', '.join(f(x) for x in w['max_radii_px']))
L.append('constexpr float WaterRimHalfWidthPx = %s;' % f(w['rim_halfwidth_px']))
L.append('constexpr float WaterOpacity = %s;' % f(w['opacity']))
L.append('constexpr float WaterRefractionAmpPx = %s;' % f(w['refraction_amplitude_px']))
L.append('constexpr float WaterRefractionCapPx = %s;' % f(w['refraction_total_cap_px']))
L.append('constexpr uint8 WaterProfileAlpha[256] = {%s};' % ', '.join(str(int(x)) for x in w['profile_alpha']))
L.append('')
L.append('struct FArt { const TCHAR* Key; float Rect[4]; };   // Key＝貼圖名（/Game/UI/StyleA/Parts/<Key>）；Rect＝原圖 draw rect（x,y,w,h）')
arts = [a for a in C['art_assets'] if 'reference_rect' in a]
L.append('constexpr FArt Arts[] = {')
for a in arts:
    L.append('    { TEXT("A_clickfx_%s"), {%s} },   // %s' % (a['id'], ', '.join(f(x) for x in a['reference_rect']), a['id']))
L.append('};')
for i, a in enumerate(arts):
    L.append('constexpr int32 Art_%s = %d;' % (a['id'].split('_')[0], i))
L.append('}')
open(OUT, 'w', encoding='utf-8', newline='\n').write('\n'.join(L) + '\n')
print('寫出', OUT, '貼圖', len(arts))
