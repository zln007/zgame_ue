// Input is the original 1672 x 941 panorama. Reuse its painted wisps, not a
// panning copy of the landscape. All distances here are in source texels.
const float2 size = float2(1672.0, 941.0);
float y = Coords.y * size.y;
float3 original = Texture2DSample(Art, ArtSampler, Coords).rgb;
// The sandstone, blue cloth and distant hills are all less blue than the sky.
// Use the stationary sample for occlusion, even while a cloud crosses the arch.
float openSky = smoothstep(0.88, 0.97, original.b)
              * smoothstep(0.015, 0.08, original.b - original.r)
              * (1.0 - smoothstep(186.0, 194.0, y));

// The panorama edges mirror to fill very wide displays. WindU runs continuously
// through those panels, so the clouds continue to travel in the same direction.
float x = ((WindU * 255.0 - 128.0) / 50.0 + 0.5) * size.x;
float2 dx = ddx(float2(x, y)) / size;
float2 dy = ddy(float2(x, y)) / size;
if (openSky <= 0.0 || y < 1.0)
    return original * Tint.rgb;

// Each band uses a clear column at the same altitude to replace the old clouds.
// Read only unobstructed sky. The blank ends of every strip meet at the wrap.
// Parameters: clear column, left edge, right edge, repeat length.
float4 band = (y < 99.0) ? float4(835.5, 425.0, 1320.0, 1080.0)
            : (y < 154.0) ? float4(1017.5, 720.0, 1310.0, 864.0)
                          : float4(950.5, 709.0, 1090.0, 612.0);
float turns = (y < 99.0) ? 2.0 : 1.0;
float sourceX = band.y + frac((x - band.y) / band.w - CloudPhase * turns) * band.w;
float feather = smoothstep(0.0, 24.0, min(sourceX - band.y, band.z - sourceX));
// The tower starts below the small wisp at the left of the upper strip.
if (y < 99.0)
    feather *= 1.0 - smoothstep(42.0, 48.0, y) * (1.0 - smoothstep(640.0, 659.0, sourceX));
// Feather where the two lower stream speeds meet in a narrow gap in the art.
feather *= smoothstep(0.0, 5.0, abs(y - 154.0));
float3 clearSky = Texture2DSampleGrad(Art, ArtSampler, float2(band.x, y) / size, dx, dy).rgb;
float3 moving = Texture2DSampleGrad(Art, ArtSampler, float2(sourceX, y) / size, dx, dy).rgb;
// Exclude pixels mixed with the tower or pennant by the lower mip levels.
feather *= smoothstep(0.9, 0.97, moving.b);
float3 sky = lerp(clearSky, moving, feather);
return lerp(original, sky, openSky * smoothstep(1.0, 9.0, y)) * Tint.rgb;
