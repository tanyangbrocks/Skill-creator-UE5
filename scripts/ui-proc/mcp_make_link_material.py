# 在編輯器內執行：技能編輯器連線主幹材質 M_UI_LinkBeam。
# 貼在一個「長度×寬度」的矩形上：UV.x 沿連線，UV.y 垂直連線。Aspect = 長度 / (寬度/2)。
BUILD_HUD = False
import ast
_src = open('C:/SkillCreatorUE5/_main59/scripts/ui-proc/mcp_make_materials.py', encoding='utf-8').read()
await eval(compile(_src, 'lib', 'exec', flags=ast.PyCF_ALLOW_TOP_LEVEL_AWAIT), globals())

BEAM = r'''
float2 q = float2(UV.x * Aspect, (UV.y - 0.5) * 2.0);
float ay = abs(q.y);
float endFade = smoothstep(0.0, 1.2, q.x) * smoothstep(0.0, 1.2, Aspect - q.x);
// 主幹：筆直雷射
float core = exp(-pow(ay / 0.07, 2.0));
float mid = exp(-pow(ay / 0.16, 2.0));
float glow = exp(-pow(ay / 0.55, 2.0));
float tw = 0.9 + 0.1 * sin(T * 9.0 + q.x * 1.3);
float3 col = Tint.rgb * (glow * 0.55 + mid * 0.9) * tw + float3(1.0, 0.95, 0.9) * core * 1.2 * tw;
float al = glow * 0.45 + mid * 0.7 + core * 0.9;
// 沿線流動的脈衝
for (int i = 0; i < 3; i++)
{
  float s = frac(T * Speed * 0.22 + i / 3.0) * (Aspect + 4.0) - 2.0;
  float pu = exp(-pow((q.x - s) / 0.9, 2.0)) * exp(-pow(ay / 0.22, 2.0));
  col += pu * float3(1.0, 0.8, 0.6) * 1.6;
  al += pu * 0.9;
}
// 短小電弧：每格長 2.2，隨機亮起
float cellLen = 2.2;
float cell = floor(q.x / cellLen);
float tick = floor(T * 7.0);
float rn = frac(sin(dot(float2(cell, tick), float2(12.9898, 78.233))) * 43758.5453);
if (rn > 0.62)
{
  float lx = frac(q.x / cellLen);
  float env = sin(lx * 3.1415927);
  float side = (frac(rn * 17.3) > 0.5) ? 1.0 : -1.0;
  float jag = (frac(sin(floor(lx * 14.0) * 12.9898 + rn * 91.7) * 43758.5453) - 0.5) * 0.5;
  float ay2 = side * (0.12 + env * (0.45 + 0.35 * frac(rn * 5.7))) + jag * env;
  float d = abs(q.y - ay2);
  float arc = exp(-pow(d / 0.06, 2.0)) * env;
  col += arc * lerp(Tint.rgb, float3(1, 1, 1), 0.6) * 1.5;
  al += arc * 0.8;
}
// 端點亮點
float e0 = exp(-pow(length(float2(q.x, q.y)) / 0.35, 2.0));
float e1 = exp(-pow(length(float2(Aspect - q.x, q.y)) / 0.35, 2.0));
col += (e0 + e1) * float3(1.0, 0.75, 0.5) * 1.2;
al += (e0 + e1);
float edge = 1.0 - smoothstep(0.85, 1.0, ay);
return float4(col * Intensity, saturate(al * (endFade * 0.85 + 0.15)) * edge);
'''
out = {}
out['beam'] = await mk('M_UI_LinkBeam', BEAM, [('Aspect', 16.0), ('Speed', 1.0), ('Intensity', 1.0)], [('Tint', (0.45, 0.6, 1.0))])
out
