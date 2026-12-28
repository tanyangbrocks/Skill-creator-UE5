# 在編輯器內執行：霧流動、如意雲流光兩個貼圖驅動的材質。需先執行 import_proc_textures.py。
BUILD_HUD = False
import ast
_src = open('C:/SkillCreatorUE5/_main59/scripts/ui-proc/mcp_make_materials.py', encoding='utf-8').read()
await eval(compile(_src, 'lib', 'exec', flags=ast.PyCF_ALLOW_TOP_LEVEL_AWAIT), globals())

MIST = r'''
float2 u1 = UV * float2(Tile, Tile) + float2(T * Speed * 0.020, T * Speed * 0.006);
float2 u2 = UV * float2(Tile * 1.7, Tile * 1.3) + float2(-T * Speed * 0.013, T * Speed * 0.009) + 0.37;
float4 a = MistTex.Sample(MistTexSampler, u1);
float4 b = MistTex.Sample(MistTexSampler, u2);
float al = saturate(a.a * 0.75 + b.a * 0.55) * Opacity;
float3 col = lerp(a.rgb, b.rgb, 0.5) * Tint.rgb;
return float4(col, al);
'''
RUYI = r'''
float4 t = RuyiTex.Sample(RuyiTexSampler, UV);
float lum = dot(t.rgb, float3(0.3, 0.59, 0.11));
float pos = frac(T * Speed * 0.12);
float sweep = exp(-pow((UV.x + UV.y * 0.35 - pos * 1.6 + 0.2) / 0.09, 2.0));
float pulse = 0.85 + 0.15 * sin(T * 1.7);
float3 col = t.rgb * pulse + sweep * (0.35 + lum) * Tint.rgb * Glow;
return float4(col, t.a);
'''
out = {}
out['mist'] = await mk('M_UI_MistFlow', MIST, [('Tile', 1.0), ('Speed', 1.0), ('Opacity', 0.8)], [('Tint', (1.0, 1.0, 1.0))], [('MistTex', '/Game/UI/StyleA/A_mist_v2.A_mist_v2')])
out['ruyi'] = await mk('M_UI_RuyiFlow', RUYI, [('Speed', 1.0), ('Glow', 1.2)], [('Tint', (1.0, 0.8, 0.6))], [('RuyiTex', '/Game/UI/StyleA/A_ruyi_ink_v3.A_ruyi_ink_v3')])
out
