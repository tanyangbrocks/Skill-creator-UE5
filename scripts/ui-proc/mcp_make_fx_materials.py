# 在編輯器內執行：動態特效材質（粒子場、網格閃動、脈衝環、火花迸發、選取光暈、暈邊閃紅、進度環、光掃、展開閃框、圓章呼吸、血液細節）。
# 純 HLSL，無貼圖。避免 HLSL 保留字：line、point、linear、triangle、half、sample 等不可當變數名。
BUILD_HUD = False
import ast
_src = open('C:/SkillCreatorUE5/_main59/scripts/ui-proc/mcp_make_materials.py', encoding='utf-8').read()
await eval(compile(_src, 'lib', 'exec', flags=ast.PyCF_ALLOW_TOP_LEVEL_AWAIT), globals())

PARTICLES = r'''
float3 col = 0;
float al = 0;
for (int k = 0; k < 3; k++)
{
  float sc = 9.0 + 7.0 * k;
  float2 g = float2(UV.x * Aspect, UV.y) * sc;
  g += float2(T * Speed * 0.35 * (k + 1), -T * Speed * 0.55 * (k + 1)) * 0.18;
  float2 id = floor(g);
  float2 f = frac(g);
  float r1 = frac(sin(dot(id, float2(12.9898, 78.233)) + k * 17.0) * 43758.5453);
  float r2 = frac(sin(dot(id, float2(39.346, 11.135)) + k * 5.0) * 24634.6345);
  float r3 = frac(sin(dot(id, float2(73.156, 52.235)) + k * 9.0) * 12345.6789);
  float on = step(1.0 - Density * 0.30, r1);
  float2 pos = float2(0.2 + 0.6 * r2, 0.2 + 0.6 * r3);
  float d = length(f - pos);
  float size = 0.05 + 0.025 * (2 - k) + 0.02 * r2;
  float tw = 0.45 + 0.55 * sin(T * (0.8 + 2.0 * r3) + r2 * 40.0);
  float p = exp(-pow(d / size, 2.0)) * tw * on;
  float3 c = lerp(Tint.rgb, float3(1.0, 0.72, 0.5), r2);
  col += p * c * (1.4 - k * 0.25);
  al += p * (1.0 - k * 0.18);
}
return float4(col, saturate(al));
'''

GRID = r'''
float2 p = float2(UV.x * Aspect, UV.y) * Cells;
float2 f = frac(p);
float2 dl = abs(f - 0.5);
float lx = exp(-pow((0.5 - dl.x) / 0.035, 2.0));
float ly = exp(-pow((0.5 - dl.y) / 0.035, 2.0));
float gl = max(lx, ly);
float nodes = lx * ly;
float wave = 0.30 + 0.70 * pow(0.5 + 0.5 * sin(dot(UV, float2(3.0, 2.0)) * 6.2831853 - T * Speed), 3.0);
float2 c = (UV - 0.5) * 2.0;
float fade = 1.0 - smoothstep(0.55, 1.15, length(c * float2(0.8, 1.0)));
float a = (gl * 0.55 + nodes * 0.9) * wave * fade * Intensity;
return float4(Tint.rgb * (1.0 + nodes * 1.2), saturate(a));
'''

PULSE = r'''
float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float prog = (Loop > 0.0) ? frac(T * Loop) : saturate(Progress);
float al = 0;
float3 col = 0;
for (int k = 0; k < 2; k++)
{
  float pk = saturate(prog - 0.22 * k) / (1.0 - 0.22 * k);
  float rad = pk * 0.92;
  float w = (0.035 + 0.05 * pk) * Thick;
  float rg = exp(-pow((r - rad) / w, 2.0)) * (1.0 - pk) * (1.0 - 0.4 * k);
  col += rg * Tint.rgb * 1.5;
  al += rg;
}
float fl = exp(-pow(r / 0.18, 2.0)) * pow(1.0 - prog, 3.0);
col += fl * float3(1.0, 0.9, 0.8) * 2.0;
al += fl;
return float4(col, saturate(al));
'''

SPARK = r'''
float2 p = (UV - 0.5) * 2.0;
float prog = (Loop > 0.0) ? frac(T * Loop) : saturate(Progress);
float3 col = 0;
float al = 0;
for (int i = 0; i < 14; i++)
{
  float rn = frac(sin(i * 91.345 + 7.0) * 43758.5453);
  float rn2 = frac(sin(i * 37.17 + 3.0) * 24634.6345);
  float a = i * 2.39996 + rn * 0.6;
  float2 dir = float2(cos(a), sin(a));
  float2 per = float2(-dir.y, dir.x);
  float dist = pow(prog, 0.55) * (0.45 + 0.45 * rn2);
  float2 v = p - dir * dist;
  float along = dot(v, dir);
  float perp = dot(v, per);
  float len = 0.02 + 0.10 * (1.0 - prog) * (0.5 + rn);
  float sp = exp(-pow(along / len, 2.0) - pow(perp / 0.012, 2.0));
  float fade = pow(1.0 - prog, 1.4);
  col += sp * fade * lerp(Tint.rgb, float3(1.0, 0.95, 0.85), 0.5) * 1.8;
  al += sp * fade;
}
float fl = exp(-pow(length(p) / 0.12, 2.0)) * pow(1.0 - prog, 3.0);
col += fl * float3(1.0, 0.95, 0.9) * 1.6;
al += fl;
return float4(col, saturate(al));
'''

SELECT = r'''
float2 p = (UV - 0.5) * float2(Aspect, 1.0);
float2 hs = float2(Aspect, 1.0) * (0.5 - Inset);
float rad = Radius;
float2 q = abs(p) - (hs - rad);
float sd = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - rad;
float edge = exp(-pow(sd / 0.012, 2.0));
float glow = exp(-pow(max(sd, 0.0) / 0.10, 2.0)) * step(0.0, sd) * 0.5 + exp(-pow(abs(sd) / 0.05, 2.0)) * 0.35;
float ang = atan2(p.y, p.x);
float sweep = pow(0.5 + 0.5 * cos(ang - T * Speed * 1.6), 5.0);
float breathe = 0.75 + 0.25 * sin(T * 2.4);
float3 col = Tint.rgb * (edge * (0.55 + sweep * 1.8) + glow) * breathe;
col += float3(1.0, 0.85, 0.7) * edge * sweep * 0.9;
float al = (edge * (0.5 + sweep) + glow * 0.8) * breathe * Intensity;
return float4(col * Intensity, saturate(al));
'''

VIGNETTE = r'''
float2 c = (UV - 0.5) * 2.0;
float v = pow(saturate(length(c * float2(0.9, 1.0))), 2.3);
float vein = 0.7 + 0.3 * sin(atan2(c.y, c.x) * 13.0 + T * 1.5) * sin(atan2(c.y, c.x) * 5.0 - T);
float pulse = (PulseSpeed > 0.0) ? (0.65 + 0.35 * sin(T * PulseSpeed * 6.2831853)) : 1.0;
float a = v * vein * Intensity * pulse;
return float4(Tint.rgb * (0.6 + v), saturate(a));
'''

RING = r'''
float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float ang = frac(atan2(p.x, -p.y) / 6.2831853 + 1.0);
float band = exp(-pow((r - 0.86) / 0.07, 2.0));
float track = band * 0.18;
float f = step(ang, saturate(Fill));
float body = band * f;
float head = exp(-pow(length(p - float2(sin(saturate(Fill) * 6.2831853), -cos(saturate(Fill) * 6.2831853)) * 0.86) / 0.07, 2.0));
float shimmer = 0.75 + 0.25 * sin(ang * 60.0 - T * 4.0);
float3 col = Tint.rgb * (track + body * shimmer * 1.1) + head * float3(1.0, 0.85, 0.6) * 1.6 * step(0.001, Fill);
float al = track + body * 0.9 + head * 0.9;
return float4(col, saturate(al));
'''

SHINE = r'''
float2 p = (UV - 0.5) * float2(Aspect, 1.0);
float2 hs = float2(Aspect, 1.0) * 0.5 - 0.02;
float2 q = abs(p) - (hs - Radius);
float sd = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - Radius;
float inside = 1.0 - smoothstep(-0.02, 0.0, sd);
float pos = Progress * (Aspect + 1.2) - 0.6 - Aspect * 0.5;
float diag = p.x + p.y * 0.45;
float band = exp(-pow((diag - pos) / Width, 2.0));
float core = exp(-pow((diag - pos) / (Width * 0.35), 2.0));
float3 col = Tint.rgb * band * 1.2 + float3(1.0, 0.95, 0.9) * core * 1.2;
return float4(col, saturate((band * 0.55 + core * 0.6) * inside * Intensity));
'''

OPEN = r'''
float2 p = (UV - 0.5) * float2(Aspect, 1.0) * 2.0;
float pr = saturate(Progress);
float e = 1.0 - pow(1.0 - pr, 3.0);
float2 hs = float2(Aspect, 1.0) * lerp(0.15, 0.98, e);
float2 q = abs(p) - (hs - 0.12);
float sd = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - 0.12;
float edge = exp(-pow(sd / 0.02, 2.0));
float glow = exp(-pow(sd / 0.12, 2.0)) * 0.35;
float fade = pow(1.0 - pr, 1.5);
float3 col = Tint.rgb * (edge * 1.4 + glow) + float3(1.0, 0.9, 0.8) * edge * 0.6;
return float4(col, saturate((edge + glow) * fade * Intensity));
'''

SEAL = r'''
float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float ang = atan2(p.y, p.x);
float br = 0.6 + 0.4 * sin(T * Speed * 1.8);
float ring = exp(-pow((r - 0.82) / 0.035, 2.0));
float ring2 = exp(-pow((r - 0.62) / 0.02, 2.0)) * 0.7;
float ticks = pow(0.5 + 0.5 * cos((ang - T * Speed * 0.6) * 12.0), 14.0) * exp(-pow((r - 0.72) / 0.06, 2.0));
float core = exp(-pow(r / 0.35, 2.0)) * br;
float3 col = Tint.rgb * (ring * (0.7 + 0.5 * br) + ring2 + ticks * 1.3) + float3(1.0, 0.8, 0.6) * core * 0.9;
float al = ring * 0.9 + ring2 + ticks + core * 0.8;
return float4(col, saturate(al));
'''

BLOOD2 = r'''
float2 p = UV * 2.0 - 1.0;
float r = length(p);
float inside = 1.0 - smoothstep(0.90, 0.97, r);
float wave = sin(p.x * 5.0 + T * 2.0) * 0.035 + sin(p.x * 9.0 - T * 1.3) * 0.02 + sin(p.x * 17.0 + T * 3.1) * 0.008;
float surf = 1.0 - 2.0 * saturate(Fill) + wave;
float liquid = smoothstep(surf - 0.012, surf + 0.012, p.y);
float depth = saturate((p.y - surf) / 1.2);
float3 deepC = float3(0.22, 0.0, 0.03);
float3 shalC = float3(0.90, 0.06, 0.09);
float3 col = lerp(shalC, deepC, depth);
// 內部漩渦：兩層相反方向旋轉的流紋
float ca = cos(T * 0.25), sa = sin(T * 0.25);
float2 rp = float2(p.x * ca - p.y * sa, p.x * sa + p.y * ca);
float sw = sin(rp.x * 7.0 + sin(rp.y * 5.0 + T) * 2.2) * 0.5 + 0.5;
float sw2 = sin(rp.y * 9.0 - sin(rp.x * 6.0 - T * 0.8) * 2.0 + 1.7) * 0.5 + 0.5;
col += (sw * 0.10 + sw2 * 0.07) * float3(1.0, 0.25, 0.2);
float ridge = pow(saturate(1.0 - abs(sw - sw2) * 3.0), 4.0);
col += ridge * 0.22 * float3(1.0, 0.35, 0.3) * liquid;
// 液面亮邊與反光
float rim = saturate(1.0 - abs(p.y - surf) / 0.035);
col += rim * float3(1.0, 0.65, 0.5) * 0.9;
float spec = smoothstep(0.38, 0.0, length(p - float2(-0.42, -0.45))) * 0.35;
col += spec;
float spec2 = smoothstep(0.16, 0.0, length(p - float2(0.35, 0.5))) * 0.12 * liquid;
col += spec2;
// 氣泡：兩層，往上飄
float bub = 0.0;
for (int k = 0; k < 2; k++)
{
  float sc = 7.0 + 5.0 * k;
  float2 g = p * sc;
  g.y += T * (0.9 + 0.5 * k);
  float2 id = floor(g);
  float2 f = frac(g);
  float rn = frac(sin(dot(id, float2(12.9898, 78.233)) + k * 7.0) * 43758.5453);
  float rn2 = frac(sin(dot(id, float2(39.346, 11.135)) + k * 3.0) * 24634.6345);
  float on = step(0.80, rn);
  float2 c = float2(0.25 + 0.5 * rn2, 0.3 + 0.4 * frac(rn * 7.0));
  float d = length(f - c);
  float rad = 0.10 + 0.08 * rn2;
  float ringb = exp(-pow((d - rad) / 0.03, 2.0));
  float hl = exp(-pow(length(f - c - float2(-0.04, -0.04)) / 0.03, 2.0));
  bub += (ringb * 0.6 + hl * 0.8) * on;
}
col += bub * liquid * float3(1.0, 0.7, 0.65) * 0.7;
float edge = smoothstep(0.78, 0.97, r);
col = lerp(col, float3(0.75, 0.2, 0.9), edge * 0.35);
float a = inside * lerp(0.14, 0.96, liquid);
return float4(col, a);
'''

results = {}
async def safe(name, code, sc, vc):
    try:
        results[name] = await mk(name, code, sc, vc)
    except Exception as e:
        results[name] = 'ERR: ' + str(e)[:600]

await safe('M_UI_ParticleField', PARTICLES, [('Aspect', 1.78), ('Density', 1.0), ('Speed', 1.0)], [('Tint', (0.75, 0.7, 1.0))])
await safe('M_UI_GridShimmer', GRID, [('Aspect', 1.78), ('Cells', 22.0), ('Speed', 1.2), ('Intensity', 0.8)], [('Tint', (0.55, 0.6, 1.0))])
await safe('M_UI_PulseRing', PULSE, [('Progress', 0.4), ('Loop', 0.0), ('Thick', 1.0)], [('Tint', (1.0, 0.7, 0.45))])
await safe('M_UI_SparkBurst', SPARK, [('Progress', 0.35), ('Loop', 0.0)], [('Tint', (0.5, 1.0, 0.7))])
await safe('M_UI_SelectGlow', SELECT, [('Aspect', 2.0), ('Inset', 0.12), ('Radius', 0.18), ('Speed', 1.0), ('Intensity', 1.0)], [('Tint', (1.0, 0.65, 0.4))])
await safe('M_UI_Vignette', VIGNETTE, [('Intensity', 0.8), ('PulseSpeed', 0.0)], [('Tint', (0.95, 0.1, 0.1))])
await safe('M_UI_ProgressRing', RING, [('Fill', 0.6)], [('Tint', (1.0, 0.6, 0.55))])
await safe('M_UI_ShineSweep', SHINE, [('Progress', 0.5), ('Aspect', 4.0), ('Radius', 0.45), ('Width', 0.18), ('Intensity', 1.0)], [('Tint', (1.0, 0.75, 0.55))])
await safe('M_UI_OpenReveal', OPEN, [('Progress', 0.4), ('Aspect', 1.6), ('Intensity', 1.0)], [('Tint', (1.0, 0.7, 0.5))])
await safe('M_UI_SealGlow', SEAL, [('Speed', 1.0)], [('Tint', (1.0, 0.65, 0.4))])
# 血液細節：更新既有材質的 HLSL（輸入不變）
try:
    await call_tool(O + '.SetProperties', instance={'refPath': '/Game/VFX/M_UI_HpBlood.M_UI_HpBlood:MaterialExpressionCustom_0'}, values=json.dumps({'Code': BLOOD2}))
    await call_tool(M + '.Recompile', materialOrFunction={'refPath': '/Game/VFX/M_UI_HpBlood.M_UI_HpBlood'})
    await call_tool('EditorToolset.AssetToolset.SaveAsset', assetPath='/Game/VFX/M_UI_HpBlood')
    results['M_UI_HpBlood'] = 'updated'
except Exception as e:
    results['M_UI_HpBlood'] = 'ERR: ' + str(e)[:600]
out = results
