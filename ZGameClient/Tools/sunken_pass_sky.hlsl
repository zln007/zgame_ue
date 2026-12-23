// The 1672 x 941 lobby panorama supplies the three painted cloud shapes.
// All distances are measured in texels of the runtime vista.
const float2 size = float2(1672.0, 941.0);
float y = Coords.y * size.y;
float3 original = Texture2DSample(Art, ArtSampler, Coords).rgb;
// In linear colour the cream clouds have B ~= .83, sky ~= .98, while
// the sandstone and teal pennant are darker. Include the original clouds
// in this mask so their silhouettes disappear when the wind moves them.
float openSky = smoothstep(0.55, 0.76, original.b)
              * (1.0 - smoothstep(153.0, 163.0, y));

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
float4 band = (y < 81.0)  ? float4(870.5, 961.0, 1350.0, 1080.0)
            : (y < 121.0) ? float4(1017.5, 726.0, 956.0, 864.0)
                          : float4(1090.5, 855.0, 1020.0, 612.0);
float turns = (y < 81.0) ? 2.0 : 1.0;
float sourceX = band.y + frac((x - band.y) / band.w - CloudPhase * turns) * band.w;
float feather = smoothstep(0.0, 24.0, min(sourceX - band.y, band.z - sourceX));
float3 clearSky = Texture2DSampleGrad(Art, ArtSampler, float2(band.x, y) / size, dx, dy).rgb;
float3 moving = Texture2DSampleGrad(Art, ArtSampler, float2(min(sourceX, band.z), y) / size, dx, dy).rgb;
float3 sky = lerp(clearSky, moving, feather);
return lerp(original, sky, openSky * smoothstep(1.0, 9.0, y)) * Tint.rgb;
