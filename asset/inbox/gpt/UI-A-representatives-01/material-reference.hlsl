// Reference math only: adapt to the existing UE material/Slate pipeline.
// Not a compiled UE shader. Input texture is the cropped assets/*.png.
float Mirror01(float u) { return 1.0 - abs(frac(u * 0.5) * 2.0 - 1.0); }
float2 StripUV(float2 uv, float repeatCount, float phase, float2 textureSize)
{
    float u = Mirror01(uv.x * repeatCount + phase);
    // Texel-center range avoids reading outside a cropped strip.
    u = lerp(0.5 / textureSize.x, 1.0 - 0.5 / textureSize.x, u);
    float v = clamp(uv.y, 0.5 / textureSize.y, 1.0 - 0.5 / textureSize.y);
    return float2(u, v);
}
// Color material: RGB from sampled color PNG; opacity from sampled alpha.
// Density material: import A04_density_R8.png as linear data, read R once.
// Do NOT multiply density R by source alpha again.
// Suggested optional alpha noise floor (not applied to the delivered files):
float OptionalCleanAlpha(float a) { return smoothstep(8.0/255.0, 24.0/255.0, a); }
// Mirror is a fallback, NOT proof of true repeat-X or visually seamless motion.
