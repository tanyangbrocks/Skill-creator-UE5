# 在編輯器內執行：科技幾何轉動材質（2D 自轉多邊形、3D 經緯線球、3D 正二十面體線框）。純 HLSL，無貼圖。
BUILD_HUD = False
import ast
_src = open('C:/SkillCreatorUE5/_main59/scripts/ui-proc/mcp_make_materials.py', encoding='utf-8').read()
await eval(compile(_src, 'lib', 'exec', flags=ast.PyCF_ALLOW_TOP_LEVEL_AWAIT), globals())

SPIN2D = r'''
float2 p = (UV - 0.5) * 2.0;
float r = length(p);
float rot = T * Speed;
float nS = clamp(floor(Sides + 0.5), 3.0, 8.0);
float an = 6.2831853 / nS;
float3 col = 0;
float al = 0;
// 外多邊形（順轉）與內多邊形（逆轉），逐邊用線段距離
for (int k = 0; k < 2; k++)
{
  float dir = (k == 0) ? 1.0 : -1.0;
  float R = (k == 0) ? 0.80 : 0.50;
  float a0 = rot * dir * (1.0 + k * 0.6);
  for (int i = 0; i < 8; i++)
  {
    if (float(i) < nS)
    {
      float t0 = a0 + i * an, t1 = a0 + (i + 1) * an;
      float2 A = float2(sin(t0), cos(t0)) * R;
      float2 B = float2(sin(t1), cos(t1)) * R;
      float2 BA = B - A;
      float h = saturate(dot(p - A, BA) / dot(BA, BA));
      float d = length(p - A - BA * h);
      float ln = exp(-pow(d / 0.012, 2.0));
      float glow = exp(-pow(d / 0.05, 2.0)) * 0.25;
      col += (ln + glow) * Tint.rgb * (1.0 - k * 0.3);
      al += ln + glow;
      float dv = length(p - A);
      float vd = exp(-pow(dv / 0.025, 2.0));
      col += vd * float3(1.0, 0.72, 0.5) * 1.2;
      al += vd;
    }
  }
}
float dr = abs(r - 0.97);
float ring = exp(-pow(dr / 0.008, 2.0)) * 0.7;
col += ring * Tint.rgb;
al += ring;
for (int j = 0; j < 3; j++)
{
  float ang = rot * (1.5 + j * 0.4) + j * 2.0944;
  float2 c = float2(sin(ang), cos(ang)) * 0.97;
  float dd = length(p - c);
  float dot_ = exp(-pow(dd / 0.03, 2.0));
  col += dot_ * float3(1.0, 0.7, 0.45) * 1.4;
  al += dot_;
}
float cross_ = exp(-pow(p.x / 0.006, 2.0)) * step(abs(p.y), 0.08) + exp(-pow(p.y / 0.006, 2.0)) * step(abs(p.x), 0.08);
col += cross_ * Tint.rgb * 0.8;
al += cross_ * 0.8;
return float4(col, saturate(al));
'''

SPHERE = r'''
float2 p = (UV - 0.5) * 2.0 / 0.94;
float r2 = dot(p, p);
float3 col = 0;
float al = 0;
if (r2 < 1.0)
{
  float z = sqrt(1.0 - r2);
  float tilt = 0.40;
  float th = T * Speed;
  for (int side = 0; side < 2; side++)
  {
    float3 n = float3(p.x, p.y, side == 0 ? z : -z);
    // 先繞 X 軸傾斜，再繞 Y 軸自轉（對座標做逆旋轉）
    float ct = cos(tilt), st = sin(tilt);
    n = float3(n.x, n.y * ct - n.z * st, n.y * st + n.z * ct);
    float cy = cos(-th), sy = sin(-th);
    n = float3(n.x * cy + n.z * sy, n.y, -n.x * sy + n.z * cy);
    float lon = atan2(n.x, n.z);
    float lat = asin(clamp(n.y, -1.0, 1.0));
    float nl = 12.0, na = 8.0;
    float dlon = abs(frac(lon / 6.2831853 * nl + 0.5) - 0.5) / nl * 6.2831853 * max(cos(lat), 0.15);
    float dlat = abs(frac(lat / 3.1415927 * na * 2.0 + 0.5) - 0.5) / (na * 2.0) * 3.1415927;
    float w = 0.012;
    float lines = exp(-pow(dlon / w, 2.0)) + exp(-pow(dlat / w, 2.0));
    float nodes = exp(-pow(dlon / 0.028, 2.0)) * exp(-pow(dlat / 0.028, 2.0));
    float eq = exp(-pow(lat / 0.012, 2.0));
    float k = (side == 0) ? 1.0 : 0.28;
    float3 c = lines * Tint.rgb * 0.75 + nodes * float3(1.0, 0.72, 0.5) * 2.2 + eq * float3(1.0, 0.8, 0.6);
    col += c * k;
    al += (lines * 0.8 + nodes + eq) * k;
  }
  float limb = pow(1.0 - z, 3.0);
  col += limb * Tint.rgb * 0.8;
  al += limb * 0.55 + 0.05;
  col += Tint.rgb * 0.05;
}
float rimd = abs(sqrt(r2) - 1.0);
float rim = exp(-pow(rimd / 0.012, 2.0)) * 0.9;
col += rim * Tint.rgb;
al += rim;
return float4(col, saturate(al));
'''

ICOSA = r'''
float2 p = (UV - 0.5) * 2.0 / 0.82;
float ph = 1.6180339;
float3 V[12] = { float3(0, 1, ph), float3(0, -1, ph), float3(0, 1, -ph), float3(0, -1, -ph),
                 float3(1, ph, 0), float3(-1, ph, 0), float3(1, -ph, 0), float3(-1, -ph, 0),
                 float3(ph, 0, 1), float3(ph, 0, -1), float3(-ph, 0, 1), float3(-ph, 0, -1) };
float ax = T * Speed * 0.6 + 0.5, ay = T * Speed;
float cx = cos(ax), sx = sin(ax), cy = cos(ay), sy = sin(ay);
float3 P[12];
for (int i = 0; i < 12; i++)
{
  float3 v = normalize(V[i]);
  v = float3(v.x * cy + v.z * sy, v.y, -v.x * sy + v.z * cy);
  v = float3(v.x, v.y * cx - v.z * sx, v.y * sx + v.z * cx);
  P[i] = v;
}
float3 col = 0;
float al = 0;
for (int a = 0; a < 12; a++)
{
  for (int b = a + 1; b < 12; b++)
  {
    if (dot(normalize(V[a]), normalize(V[b])) > 0.44)
    {
      float2 pa = P[a].xy, pb = P[b].xy;
      float2 ba = pb - pa;
      float h = saturate(dot(p - pa, ba) / dot(ba, ba));
      float d = length(p - pa - ba * h);
      float z = lerp(P[a].z, P[b].z, h);
      float k = lerp(0.22, 1.0, z * 0.5 + 0.5);
      float ln = exp(-pow(d / 0.012, 2.0)) * k;
      float glow = exp(-pow(d / 0.045, 2.0)) * 0.18 * k;
      col += (ln + glow) * Tint.rgb;
      al += ln + glow;
    }
  }
}
for (int c = 0; c < 12; c++)
{
  float d = length(p - P[c].xy);
  float k = lerp(0.3, 1.0, P[c].z * 0.5 + 0.5);
  float dot_ = exp(-pow(d / 0.03, 2.0)) * k;
  col += dot_ * float3(1.0, 0.72, 0.5) * 1.8;
  al += dot_;
}
return float4(col, saturate(al));
'''
out = {}
out['s2'] = await mk('M_UI_GeoSpin2D', SPIN2D, [('Sides', 6.0), ('Speed', 0.3)], [('Tint', (0.55, 0.62, 1.0))])
out['sp'] = await mk('M_UI_GeoSphere3D', SPHERE, [('Speed', 0.35)], [('Tint', (0.5, 0.58, 1.0))])
out['ic'] = await mk('M_UI_GeoPoly3D', ICOSA, [('Speed', 0.4)], [('Tint', (0.55, 0.62, 1.0))])
out
