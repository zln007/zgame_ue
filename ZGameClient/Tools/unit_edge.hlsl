// Four rotated subpixel taps on the *current* frame, blended only outside
// the depth-writing core. Stay inside the atlas' one-texel transparent gutter.
float2 dx = ddx(Coords);
float2 dy = ddy(Coords);
float2 guard = AtlasStep.xy * 0.98;
float2 a = clamp(0.375 * dx + 0.125 * dy, -guard, guard);
float2 b = clamp(0.375 * dy - 0.125 * dx, -guard, guard);
float4 p = Texture2DSample(Art, ArtSampler, Coords + a);
float4 q = Texture2DSample(Art, ArtSampler, Coords - a);
float4 r = Texture2DSample(Art, ArtSampler, Coords + b);
float4 s = Texture2DSample(Art, ArtSampler, Coords - b);
float sum = p.a + q.a + r.a + s.a;
// Do not let transparent RGB or another atlas cell tint the outline.
float3 ink = (p.rgb*p.a + q.rgb*q.a + r.rgb*r.a + s.rgb*s.a) / max(sum, 1.e-4);
// Keep thin ink readable against bright ice without spreading it into
// untouched background. The two endpoints stay exactly 0 and 1.
float coverage = saturate(sum * 0.25);
coverage += 0.65 * coverage * (1.0 - coverage);
// Dark drawn contours need more coverage against HDR ice. Gate the
// correction by ink luminance so highlights and magic keep their softness.
float dark = 1.0 - smoothstep(0.02, 0.18, dot(ink, float3(0.213, 0.715, 0.072)));
coverage += 0.78 * dark * smoothstep(0.08, 0.50, coverage) * coverage * (1.0 - coverage);
return float4(ink * Tint.rgb, coverage);
