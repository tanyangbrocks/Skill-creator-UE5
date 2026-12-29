// Reference for a material graph / offline bake, NOT a compiled UE custom node.
// Source A10_orb_purple_flow_v1: sRGB enabled (sampler decodes to linear).
// If using the baked periodic512 asset, use ONE ordinary repeat texture sample instead.
float4 PeriodicFlow(Texture2D Tex, SamplerState Smp, float2 uv, float2 sourceSize)
{
    float2 p = frac(uv);
    float2 halfTexel = 0.5 / sourceSize;
    float2 pa = lerp(halfTexel, 1.0-halfTexel, p);
    float2 pb = lerp(halfTexel, 1.0-halfTexel, frac(p+float2(0.5,0.0)));
    float2 pc = lerp(halfTexel, 1.0-halfTexel, frac(p+float2(0.0,0.5)));
    float2 pd = lerp(halfTexel, 1.0-halfTexel, frac(p+float2(0.5,0.5)));
    float2 w = 0.5 + 0.5*cos(6.28318530718*p);
    return lerp(lerp(Tex.Sample(Smp,pa),Tex.Sample(Smp,pb),w.x),
                lerp(Tex.Sample(Smp,pc),Tex.Sample(Smp,pd),w.x),w.y);
}
// Apply phase/rotation/distortion to uv BEFORE PeriodicFlow so weights and sample positions agree.
// Clip the resulting field into the orb in a separate UI-local circular mask.
// Ring and plus do not share moving UVs.
