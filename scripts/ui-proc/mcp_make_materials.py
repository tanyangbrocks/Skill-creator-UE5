# 在編輯器的 PythonScriptingTools.execute_python 內執行（需 await call_tool）。
# 建立 HUD 用的 UI 材質：M_UI_MpArc、M_UI_SurvivalFill、M_UI_SurvivalTemp，並各畫預覽圖。
import json, os
P = '/Game/VFX/'
M = 'EditorToolset.MaterialToolset'
O = 'EditorToolset.ObjectToolset'

async def mk(name, code, scalars, vectors, textures=()):
    """scalars: [(名稱, 預設)], vectors: [(名稱, (r,g,b))]；Custom 輸入順序為 UV、T、再依序 scalars、vectors。"""
    path = P + name + '.' + name
    mat = {'refPath': path}
    if unreal.EditorAssetLibrary.does_asset_exist(P + name):
        await call_tool(O + '.SetProperties', instance={'refPath': path + ':MaterialExpressionCustom_0'}, values=json.dumps({'Code': code}))
        await call_tool(M + '.Recompile', materialOrFunction=mat)
        await call_tool('EditorToolset.AssetToolset.SaveAsset', assetPath=P + name)
        return name + ' (updated)'
    await call_tool(M + '.CreateMaterial', folderPath='/Game/VFX', assetName=name)
    async def add(cls, x, y):
        r = await call_tool(M + '.AddExpression', materialOrFunction=mat, expressionClass={'refPath': '/Script/Engine.' + cls}, x=x, y=y)
        return r['refPath'] if isinstance(r, dict) else r
    custom = await add('MaterialExpressionCustom', 0, 0)
    uv = await add('MaterialExpressionTextureCoordinate', -500, -100)
    tm = await add('MaterialExpressionTime', -500, 50)
    ins = [('UV', uv), ('T', tm)]
    y = 200
    for n, d in scalars:
        e = await add('MaterialExpressionScalarParameter', -500, y); y += 120
        await call_tool(O + '.SetProperties', instance={'refPath': e}, values=json.dumps({'ParameterName': n, 'DefaultValue': d}))
        ins.append((n, e))
    for n, c in vectors:
        e = await add('MaterialExpressionVectorParameter', -500, y); y += 120
        await call_tool(O + '.SetProperties', instance={'refPath': e}, values=json.dumps({'ParameterName': n, 'DefaultValue': {'R': c[0], 'G': c[1], 'B': c[2], 'A': 1.0}}))
        ins.append((n, e))
    for n, tp in textures:
        e = await add('MaterialExpressionTextureObjectParameter', -500, y); y += 120
        await call_tool(O + '.SetProperties', instance={'refPath': e}, values=json.dumps({'ParameterName': n, 'Texture': {'refPath': tp}}))
        ins.append((n, e))
    await call_tool(O + '.SetProperties', instance={'refPath': custom}, values=json.dumps({'Description': name, 'OutputType': 'CMOT_Float4', 'Code': code}))
    await call_tool(O + '.SetProperties', instance={'refPath': custom}, values='{"Inputs":[]}')
    arr = [{'inputName': n, 'input': {'expression': {'refPath': e}, 'outputIndex': 0}} for n, e in ins]
    await call_tool(O + '.SetProperties', instance={'refPath': custom}, values=json.dumps({'Inputs': arr}))
    m1 = await add('MaterialExpressionComponentMask', 400, -80)
    m2 = await add('MaterialExpressionComponentMask', 400, 120)
    await call_tool(O + '.SetProperties', instance={'refPath': m1}, values='{"R":true,"G":true,"B":true,"A":false}')
    await call_tool(O + '.SetProperties', instance={'refPath': m2}, values='{"R":false,"G":false,"B":false,"A":true}')
    await call_tool(M + '.ConnectExpressions', fromExpression={'refPath': custom}, fromOutputName='', toExpression={'refPath': m1}, toInputName='')
    await call_tool(M + '.ConnectExpressions', fromExpression={'refPath': custom}, fromOutputName='', toExpression={'refPath': m2}, toInputName='')
    await call_tool(M + '.ConnectToOutput', expression={'refPath': m1}, outputName='', materialProperty='MP_EmissiveColor')
    await call_tool(M + '.ConnectToOutput', expression={'refPath': m2}, outputName='', materialProperty='MP_Opacity')
    await call_tool(O + '.SetProperties', instance=mat, values='{"MaterialDomain":"MD_UI","BlendMode":"BLEND_Translucent"}')
    await call_tool(M + '.Recompile', materialOrFunction=mat)
    await call_tool('EditorToolset.AssetToolset.SaveAsset', assetPath=P + name)
    return name

MP = r'''
float2 p = UV * 2.0 - 1.0;
float r = length(p);
float ang = frac(atan2(p.x, -p.y) / 6.2831853 + 1.0);
float band = smoothstep(0.66, 0.72, r) * (1.0 - smoothstep(0.96, 1.0, r));
float f = step(ang, saturate(Fill));
float3 col = lerp(float3(0.05, 0.05, 0.14), float3(0.17, 0.2, 0.75), f);
float web = sin(ang * 140.0 + r * 30.0 + T * 0.8) * sin(ang * 90.0 - r * 22.0) * 0.5 + 0.5;
col += f * web * 0.12 * float3(0.5, 0.4, 1.0);
float bolts = 0.0;
for (int k = 0; k < 3; k++)
{
  float ph = k * 2.3;
  float off = (sin(ang * (97.0 + k * 31.0) + T * (6.0 + k) + ph) * 0.5 + sin(ang * (53.0 + k * 17.0) - T * (4.0 + k * 2.0) + ph * 1.7) * 0.32 + sin(ang * 181.0 + T * 11.0 + ph) * 0.18) + (frac(sin(floor(ang * (260.0 + k * 40.0) + T * 14.0 + ph) * 12.9898) * 43758.5453) - 0.5) * 0.55;
  float c = 0.845 + off * (0.07 - k * 0.012);
  float d = (r - c) / (0.006 + k * 0.002);
  bolts += exp(-d * d) * (1.0 - k * 0.25);
}
bolts *= f;
col += bolts * float3(0.65, 0.78, 1.0) * 1.6;
float tip = smoothstep(0.012, 0.0, abs(ang - saturate(Fill))) * band;
col += tip * float3(1.0, 0.7, 0.45) * 1.2;
float a = band * lerp(0.35, 0.95, f);
a = saturate(a + bolts * 0.5 * band);
return float4(col, a);
'''

SURV_COMMON = r'''
float2 q = float2(UV.x - 0.5, (UV.y - 0.5) * Aspect);
float2 hs = float2(0.5, 0.5 * Aspect) - 0.5;
float sd = length(max(abs(q) - hs, 0.0)) - 0.46;
float inside = 1.0 - smoothstep(-0.02, 0.0, sd);
float wave = sin(UV.x * 14.0 + T * 2.0) * 0.004 + sin(UV.x * 23.0 - T * 1.3) * 0.0025;
'''
SURV = SURV_COMMON + r'''
float surf = 1.0 - saturate(Fill) + wave;
float liquid = smoothstep(surf - 0.004, surf + 0.004, UV.y);
float rib = 0.0;
for (int k = 0; k < 3; k++)
{
  float x = 0.5 + (0.30 - k * 0.05) * sin(UV.y * (7.0 + k * 2.5) + k * 2.1 + T * (0.6 + k * 0.2));
  float d = (UV.x - x) / (0.018 + k * 0.004);
  rib += exp(-d * d) * (1.0 - k * 0.25);
}
float grad = saturate((UV.y - surf) / 0.6);
float3 col = Tint.rgb * (0.30 + 0.30 * (1.0 - grad)) + rib * Tint.rgb * 0.9;
col += smoothstep(0.012, 0.0, abs(UV.y - surf)) * Tint.rgb * 1.4;
float2 g = float2(UV.x * 8.0, UV.y * 8.0 * Aspect);
float2 id = floor(g) + floor(T * 0.6 + g.y * 0.0);
float rn = frac(sin(dot(floor(g), float2(12.9898, 78.233))) * 43758.5453);
float2 ctr = frac(g) - (0.3 + 0.4 * frac(rn * 7.1));
float dotm = smoothstep(0.16, 0.0, length(ctr)) * step(0.82, rn) * (0.5 + 0.5 * sin(T * 2.0 + rn * 30.0));
col += dotm * liquid * float3(0.9, 0.95, 1.0);
float a = inside * lerp(0.18, 0.92, liquid);
return float4(col, a);
'''
TEMP = SURV_COMMON + r'''
float t = clamp(Temp, -1.0, 1.0);
float surf = 0.5 - t * 0.5 + wave;
float up = step(0.0, t);
float lq = up > 0.5 ? (1.0 - smoothstep(0.498, 0.502, UV.y)) * smoothstep(surf - 0.004, surf + 0.004, UV.y)
                    : smoothstep(0.498, 0.502, UV.y) * (1.0 - smoothstep(surf - 0.004, surf + 0.004, UV.y));
float3 tint = up > 0.5 ? Hot.rgb : Cold.rgb;
float rib = 0.0;
for (int k = 0; k < 2; k++)
{
  float x = 0.5 + 0.25 * sin(UV.y * (9.0 + k * 3.0) + k * 2.4 + T * 0.8);
  float d = (UV.x - x) / 0.02;
  rib += exp(-d * d);
}
float3 col = tint * (0.45 + rib * 0.9) + smoothstep(0.01, 0.0, abs(UV.y - surf)) * tint * 1.4;
float mid = smoothstep(0.006, 0.0, abs(UV.y - 0.5));
col = lerp(col, float3(1.0, 0.75, 0.5), mid * 0.9);
float a = inside * lerp(0.22, 0.92, lq);
a = max(a, inside * mid * 0.95);
return float4(lerp(col * 0.35, col, saturate(lq + mid)), a);
'''

if globals().get('BUILD_HUD', True):
    out = {}
    out['mp'] = await mk('M_UI_MpArc', MP, [('Fill', 0.7)], [])
    out['surv'] = await mk('M_UI_SurvivalFill', SURV, [('Fill', 0.6), ('Aspect', 7.0)], [('Tint', (0.75, 0.9, 0.2))])
    out['temp'] = await mk('M_UI_SurvivalTemp', TEMP, [('Temp', 0.3), ('Aspect', 7.0)], [('Hot', (1.0, 0.55, 0.2)), ('Cold', (0.25, 0.55, 1.0))])
