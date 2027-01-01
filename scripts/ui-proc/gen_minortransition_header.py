# -*- coding: utf-8 -*-
"""把 GPT 小轉場包 StyleA-MinorTransition-v1 的 runtime/config.js 轉成 C++ 資料表（MinorTransitionConfig.h）。
輸出：Source/SkillCreatorRuntime/Private/MinorTransitionConfig.h
用法：python -I scripts/ui-proc/gen_minortransition_header.py
資料來源只有 config.js；改數值請重新跑本腳本，不要手改產生檔。
公式（距離、遮罩、粒子）寫在 UStyleAMinorTransitionWidget.cpp，對照 runtime/renderer.js 與 INTEGRATION.md。
"""
import json, os
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
PK = os.path.join(ROOT, 'asset', 'inbox', 'gpt', 'StyleA-MinorTransition-v1', 'runtime', 'config.js')
OUT = os.path.join(ROOT, 'Source', 'SkillCreatorRuntime', 'Private', 'MinorTransitionConfig.h')
s = open(PK, encoding='utf-8').read()
C = json.loads(s[s.index('=') + 1:s.rindex(';')])
def f(x): return repr(float(x)) + 'f'
L = ['// 由 scripts/ui-proc/gen_minortransition_header.py 從 GPT config.js 產生，請勿手改。', '#pragma once', '#include "CoreMinimal.h"', '', 'namespace MinorTransition', '{']
L.append('constexpr float CommonW = %s, CommonH = %s;   // 共同平面' % tuple(f(x) for x in C['common_canvas']))
L.append('constexpr float PivotX = 1024.f, PivotY = 512.f;')
L.append('constexpr float TangentX = %s, TangentY = %s;' % tuple(f(x) for x in C['motion']['tangent']))
L.append('constexpr float NormalX = %s, NormalY = %s;' % tuple(f(x) for x in C['motion']['normal_forward']))
L.append('constexpr uint32 RandSeed = %d;' % C['seed'])
L.append('struct FProfile { float DurationMs; float ClipFrac[4]; float Overscan; float ArtOpacity, InkOpacity, WhiteOpacity, RidgeOpacity; int32 ParticleCount; float ParticleCellPx[2]; float LagBlackMs, LagWhiteMs; float Softness; };')
for name, key in (('Content', 'content'), ('Full', 'full')):
    p = C['profiles'][key]
    L.append('constexpr FProfile %s = { %s, {%s}, %s, %s, %s, %s, %s, %d, {%s}, %s, %s, %s };' % (
        name, f(p['duration_ms']), ', '.join(f(x) for x in p['clip']), f(p['overscan']), f(p['art_opacity']), f(p['ink_opacity']),
        f(p['white_opacity']), f(p['ridge_opacity']), p['particle_count'], ', '.join(f(x) for x in p['particle_cell_px']),
        f(p['lag_ms']['black']), f(p['lag_ms']['white']), f(p['coverage_softness_fraction'])))
L.append('')
L.append('// 圖層由後到前（依 z）。Key＝貼圖名（/Game/UI/StyleA/Parts/<Key>）；Canvas＝PNG 尺寸；Offset＝在共同平面的位置；Id 供透明度與延遲分派')
L.append('enum class ELayer : uint8 { Black, White, Smoke, Ridge };')
L.append('struct FLayerDef { const TCHAR* Key; ELayer Id; float CanvasW, CanvasH; float OffX, OffY; };')
names = {'ST_03': ('Black', 'A_minor_ST_03_ink_wake_black'), 'ST_04': ('White', 'A_minor_ST_04_ink_flywhite'),
         'ST_01': ('Smoke', 'A_minor_ST_01_smoke_color'), 'ST_02': ('Ridge', 'A_minor_ST_02_front_ridge')}
L.append('constexpr FLayerDef Layers[] = {')
for a in sorted([a for a in C['assets'] if a['id'] != 'ST_05'], key=lambda a: a['z']):
    n, key = names[a['id']]
    L.append('    { TEXT("%s"), ELayer::%s, %s, %s, %s, %s },   // %s' % (key, n, f(a['canvas'][0]), f(a['canvas'][1]), f(a['offset_in_common'][0]), f(a['offset_in_common'][1]), a['id']))
L.append('};')
L.append('constexpr const TCHAR* AtlasKey = TEXT("A_minor_ST_05_geometry_atlas");   // 512×512，2×2 格，每格 256')
L.append('}')
open(OUT, 'w', encoding='utf-8', newline='\n').write('\n'.join(L) + '\n')
print('寫出', OUT)
