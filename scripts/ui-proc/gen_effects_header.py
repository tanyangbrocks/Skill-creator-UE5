# -*- coding: utf-8 -*-
"""把 GPT「A14／A15 效果數值補訂 v1」的 parameters.json 轉成 C++ 資料表（UiEffectsParams.h）。
輸出：Source/SkillCreatorRuntime/Private/UiEffectsParams.h
用法：python scripts/ui-proc/gen_effects_header.py
資料來源只有 parameters.json；改數值請重新跑本腳本，不要手改產生檔。
"""
import json, os
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
PK = os.path.join(ROOT, 'asset', 'inbox', 'gpt', 'StyleA-A14-A15-effects-v1', 'parameters.json')
OUT = os.path.join(ROOT, 'Source', 'SkillCreatorRuntime', 'Private', 'UiEffectsParams.h')
P = json.load(open(PK, encoding='utf-8'))


def hexc(s):
    s = s.lstrip('#'); return tuple(int(s[i:i+2], 16) for i in (0, 2, 4))


def f(x): return repr(float(x)) + 'f'
def arr(a): return '{' + ', '.join(f(x) for x in a) + '}'
L = []
L.append('// 由 scripts/ui-proc/gen_effects_header.py 從 GPT parameters.json 產生，請勿手改。')
L.append('#pragma once\n#include "CoreMinimal.h"\n\nnamespace UiFx\n{')
L.append('''struct FPoly
{
    int32 Page; // 14 或 15
    int32 Kind; // 0 雙錐 1 四面體 2 菱片
    float Rect[4];
    int32 NV; float V[8][3];
    int32 NE; int32 E[12][2];
    int32 NF; int32 F[8][3];
    uint8 R, G, B; float Width, AMin, AMax, Fill;
    float SpinDegS, RollAmpDeg, RollPeriod;
};
struct FRing
{
    float Rect[4]; float Major, Ratio, RollDeg, RollAmp, RollPeriod; uint8 R, G, B; float Width, ABack, AFront, OrbitDegS;
    uint8 PR, PG, PB; float PCore, PRad, PHalo, PHaloRad;
};
struct FMesh
{
    int32 Page; int32 Kind; // 0 科恩斯曲帶 1 橢球
    float Rect[4]; int32 HLines, VLines; uint8 R, G, B; float Width, AMin, AMax, AInter, AFill;
    float H[4]; float Bulge, WaveAmp, WavePeriod, WavePhase, RollAmp, RollPeriod;
    float Top[4][2], Bottom[4][2], Left[4][2], Right[4][2]; float ThetaMaxDeg, PhiMaxDeg;
};
struct FStar { float X, Y, Radius, Period, Phase; uint8 R, G, B; };
''')
# polys
polys = []
for g in P['geometry']:
    k = {'bipyramid': 0, 'tetrahedron': 1, 'diamond': 2}[g['kind']]
    c = hexc(g['color_srgb'])
    spin = g.get('spin_deg_s') or 0
    polys.append((int(g['page'][1:]), k, g, c, spin))
L.append('static const FPoly GPolys[] = {')
for pg, k, g, c, spin in polys:
    v = g['vertices01']; e = g['edges']; fc = g.get('faces', [])
    vs = ', '.join('{' + ', '.join(f(x) for x in p) + '}' for p in v)
    es = ', '.join('{%d, %d}' % tuple(x) for x in e)
    fs = ', '.join('{%d, %d, %d}' % tuple(x) for x in fc) if fc else ''
    L.append('  { %d, %d, %s, %d, {%s}, %d, {%s}, %d, {%s}, %d, %d, %d, %s, %s, %s, %s, %s, %s, %s },' % (
        pg, k, arr(g['rect']), len(v), vs, len(e), es, len(fc), fs, c[0], c[1], c[2],
        f(g['line_width_source_px']), f(g['alpha_min']), f(g['alpha_max']), f(g.get('fill_alpha', 0)),
        f(spin), f(g.get('roll_amplitude_deg', 0)), f(g.get('roll_period_s') or 1)))
L.append('};\nstatic const int32 GPolyCount = %d;' % len(polys))
r = P['ring']; rc = hexc(r['line_color_srgb']); pc = hexc(r['point_color_srgb'])
L.append('static const FRing GRing = { %s, %s, %s, %s, %s, %s, %d, %d, %d, %s, %s, %s, %s, %d, %d, %d, %s, %s, %s, %s };' % (
    arr(r['rect']), f(r['major_axis_source_px']), f(r['minor_major_ratio']), f(r['roll_deg']), f(r['roll_amplitude_deg']), f(r['roll_period_s']),
    rc[0], rc[1], rc[2], f(r['line_width_source_px']), f(r['alpha_back']), f(r['alpha_front']), f(r['orbit_deg_s']),
    pc[0], pc[1], pc[2], f(r['point_core_alpha']), f(r['point_radius_px']), f(r['point_halo_alpha']), f(r['point_halo_radius_px'])))
# meshes
L.append('static const FMesh GMeshes[] = {')
for m in P['meshes']:
    c = hexc(m['color_srgb']); pg = int(m['page'][1:]); a0, a1 = m['line_alpha_range']
    if m.get('kind') == 'ellipsoid-projection':
        L.append('  { %d, 1, %s, %d, %d, %d, %d, %d, %s, %s, %s, %s, %s, {0,0,0,0}, 0.0f, %s, %s, 0.0f, %s, %s, {{0,0},{0,0},{0,0},{0,0}}, {{0,0},{0,0},{0,0},{0,0}}, {{0,0},{0,0},{0,0},{0,0}}, {{0,0},{0,0},{0,0},{0,0}}, %s, %s },' % (
            pg, arr(m['rect']), m['horizontal_lines'], m['vertical_lines'], c[0], c[1], c[2], f(m['line_width_px']), f(a0), f(a1),
            f(m['intersection_alpha']), f(m['fill_alpha']), f(m['wave_amplitude_height_fraction']), f(m['wave_period_s']),
            f(m['roll_amplitude_deg']), f(m['roll_period_s']), f(m['theta_range_deg'][1]), f(m['phi_range_deg'][1])))
    else:
        B = m['coons_boundaries_cubic']
        def pts(k): return '{' + ', '.join('{%s, %s}' % (f(p[0]), f(p[1])) for p in B[k]) + '}'
        L.append(('  { %d, 0, %s, %d, %d, %d, %d, %d' + ', %s' * 16 + ', 0.0f, 0.0f },') % (
            pg, arr(m['rect']), m['horizontal_lines'], m['vertical_lines'], c[0], c[1], c[2], f(m['line_width_px']), f(a0), f(a1),
            f(m['intersection_alpha']), f(m['fill_alpha']), arr(m['height_corners_h00_h10_h01_h11']), f(m['static_bulge']),
            f(m['wave_amplitude_height_fraction']), f(m['wave_period_s']), f(m['wave_phase_rad']), f(m['roll_amplitude_deg']), f(m['roll_period_s']),
            pts('top'), pts('bottom'), pts('left'), pts('right')))
L.append('};\nstatic const int32 GMeshCount = %d;' % len(P['meshes']))
# stars
for pg in ('A14', 'A15'):
    tb = P['stars']['tables'][pg]
    L.append('static const FStar GStars%s[] = {' % pg)
    for s in tb:
        c = hexc(s['color'])
        L.append('  {%s, %s, %s, %s, %s, %d, %d, %d},' % (f(s['x']), f(s['y']), f(s['radius']), f(s['period_s']), f(s['phase_rad']), c[0], c[1], c[2]))
    L.append('};\nstatic const int32 GStars%sCount = %d;' % (pg, len(tb)))
ar = P['stars']['alpha_range']
L.append('static const float GStarAlphaMin = %s, GStarAlphaMax = %s;' % (f(ar[0]), f(ar[1])))
fo = P['fixed_orb_stars']
L.append('static const float GOrbStars[4][2] = {%s};' % ', '.join('{%s, %s}' % (f(c[0]), f(c[1])) for c in fo['centers_source']))
L.append('static const float GOrbStarCore = %s, GOrbStarCross = %s, GOrbStarRad = %s, GOrbStarLen = %s;' % (f(fo['core_alpha']), f(fo['cross_alpha']), f(fo['radius_px']), f(fo['cross_total_length_px'])))
L.append('static const float GPanelRect[4] = %s;' % arr(P['panel_rect']))
L.append('}  // namespace UiFx')
open(OUT, 'w', encoding='utf-8', newline='\n').write('\n'.join(L) + '\n')
print('wrote', OUT, os.path.getsize(OUT))
