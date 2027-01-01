# 編輯器內執行：飄散幾何（大量、位移）、標題雲漂移、地圖玩家標記脈衝。
BUILD_HUD = False
import ast
_src = open('C:/SkillCreatorUE5/_main59/scripts/ui-proc/mcp_make_materials.py', encoding='utf-8').read()
await eval(compile(_src, 'lib', 'exec', flags=ast.PyCF_ALLOW_TOP_LEVEL_AWAIT), globals())

DRIFT = r'''
float3 col = 0; float al = 0;
for (int k = 0; k < 3; k++)
{
  float sc = 3.0 + 2.2 * k;
  float2 g = float2(UV.x * Aspect, UV.y) * sc;
  g += float2(T * Speed * (0.05 + 0.04 * k), -T * Speed * (0.03 + 0.03 * k));
  float2 id = floor(g); float2 f = frac(g) - 0.5;
  float r1 = frac(sin(dot(id, float2(12.9898, 78.233)) + k * 31.0) * 43758.5453);
  // 效能（2027-01-01，log 實測此材質每幀 10～20 ms GPU）：這格沒有圖形就整格跳過（約 45% 的格子）
  if (r1 < 1.0 - Density * 0.55) continue;
  float r2 = frac(sin(dot(id, float2(39.346, 11.135)) + k * 7.0) * 24634.6345);
  float r3 = frac(sin(dot(id, float2(73.156, 52.235)) + k * 3.0) * 12345.6789);
  float2 off = float2(r2 - 0.5, r3 - 0.5) * 0.45;
  float2 p = f - off;
  p += 0.06 * float2(sin(T * Speed * 0.6 + r2 * 20.0), cos(T * Speed * 0.5 + r3 * 20.0));
  float rad = (0.10 + 0.08 * r3) * (1.0 - 0.12 * k);
  // 離圖形中心比「半徑＋0.06」遠的像素，邊線與頂點的高斯光暈已小於 e^-100，整段（旋轉＋最多 7 段距離）跳過；旋轉不改變到中心的距離，所以可先判斷
  float lim = rad + 0.06;
  if (dot(p, p) > lim * lim) continue;
  float ang = T * Speed * (0.3 + r3) * (r1 > 0.5 ? 1.0 : -1.0) + r2 * 6.28;
  float c = cos(ang), s = sin(ang);
  p = float2(p.x * c - p.y * s, p.x * s + p.y * c);
  int sides = 3 + (int)floor(r2 * 4.0);
  float dmin = 100.0;
  for (int i = 0; i < 7; i++)
  {
    if (i >= sides) break;
    float a0 = 6.2831853 * i / sides; float a1 = 6.2831853 * (i + 1) / sides;
    float2 A = float2(cos(a0), sin(a0)) * rad; float2 B = float2(cos(a1), sin(a1)) * rad;
    float2 pa = p - A; float2 ba = B - A;
    float h = saturate(dot(pa, ba) / dot(ba, ba));
    dmin = min(dmin, length(pa - ba * h));
  }
  float edge = exp(-pow(dmin / 0.006, 2.0));
  float vtx = exp(-pow(length(p - float2(cos(0.0), sin(0.0)) * rad) / 0.014, 2.0));
  float tw = 0.5 + 0.5 * sin(T * Speed * (0.7 + r3) + r1 * 30.0);
  float fade = (0.55 - 0.12 * k) * (0.5 + 0.5 * tw);
  col += (edge + vtx * 1.5) * lerp(Tint.rgb, float3(1.0, 0.75, 0.55), r2) * fade;
  al += (edge + vtx) * fade;
}
return float4(col * 1.4, saturate(al));
'''

CLOUD = r'''
float2 uv = UV;
float sway = sin(T * Speed * 0.35) * 0.02;
uv.x = frac(uv.x * 0.5 + T * Speed * 0.012 + 0.25);
uv.y = saturate(uv.y * 0.9 + 0.05 + sway);
float4 c = CloudTex.Sample(CloudTexSampler, uv);
float edgeFade = smoothstep(0.0, 0.08, UV.x) * smoothstep(1.0, 0.92, UV.x);
float pulse = 0.85 + 0.15 * sin(T * Speed * 0.8 + UV.x * 5.0);
float3 col = c.rgb * Tint.rgb * pulse * Glow;
return float4(col, saturate(c.a * Opacity) * edgeFade);
'''

MARKER = r'''
float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float prog = frac(T * Speed);
float core = exp(-pow(r / 0.16, 2.0));
float ring1 = exp(-pow((r - prog * 0.95) / 0.05, 2.0)) * (1.0 - prog);
float prog2 = frac(T * Speed + 0.5);
float ring2 = exp(-pow((r - prog2 * 0.95) / 0.05, 2.0)) * (1.0 - prog2) * 0.7;
float ang = atan2(p.x, -p.y);
float dirAng = Heading * 0.0174533;
float da = abs(atan2(sin(ang - dirAng), cos(ang - dirAng)));
float wedge = smoothstep(0.55, 0.0, da) * smoothstep(0.1, 0.35, r) * smoothstep(0.95, 0.6, r) * Wedge;
float3 col = Tint.rgb * (core * 1.6 + ring1 * 1.3 + ring2) + float3(1.0, 0.95, 0.85) * exp(-pow(r / 0.07, 2.0)) * 1.2 + Tint.rgb * wedge * 0.8;
float a = core + ring1 + ring2 + exp(-pow(r / 0.07, 2.0)) + wedge * 0.6;
return float4(col, saturate(a));
'''

results = {}
async def safe(name, code, sc, vc, tx=()):
    try:
        results[name] = await mk(name, code, sc, vc, tx)
    except Exception as e:
        results[name] = 'ERR: ' + str(e)[:600]

await safe('M_UI_GeoDrift', DRIFT, [('Aspect', 1.78), ('Density', 1.0), ('Speed', 1.0)], [('Tint', (0.75, 0.7, 1.0))])
await safe('M_UI_CloudDrift', CLOUD, [('Speed', 1.0), ('Glow', 1.0), ('Opacity', 1.0)], [('Tint', (1.0, 0.95, 1.0))], [('CloudTex', '/Game/UI/StyleA/A_ruyi_ink_v3.A_ruyi_ink_v3')])
await safe('M_UI_MarkerPulse', MARKER, [('Speed', 0.6), ('Heading', 0.0), ('Wedge', 1.0)], [('Tint', (1.0, 0.8, 0.4))])
out = results
