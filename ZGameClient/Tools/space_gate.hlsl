// Coordinates are measured in horizon radii, +Y up. The angular map is continuous
// around the seam. Inverting the flow makes the same field expand from a white hole.
struct GateNoise
{
    float hash(float2 p)
    {
        float3 v = frac(p.xyx * float3(.1031, .1030, .0973));
        v += dot(v, v.yzx + 33.33);
        return frac((v.x + v.y) * v.z);
    }
    float noise(float2 p)
    {
        float2 i = floor(p), f = frac(p);
        f = f * f * (3.0 - 2.0 * f);
        return lerp(lerp(hash(i), hash(i + float2(1,0)), f.x),
                    lerp(hash(i + float2(0,1)), hash(i + 1.0), f.x), f.y);
    }
    float cloud(float2 p)
    {
        float2x2 turn = float2x2(1.64, -1.21, 1.21, 1.64);
        float a = noise(p);
        p = mul(turn, p) + 17.2;
        a += .54 * noise(p);
        p = mul(turn, p) + 2.8;
        return a + .27 * noise(p);
    }
    // Wrap angular cell indices so grains never blink when crossing the polar seam.
    float dust(float angle, float distanceAlongFlow, float sectors, float width)
    {
        float2 uv = float2(angle * sectors, distanceAlongFlow);
        float2 id = floor(uv);
        id.x -= sectors * floor(id.x / sectors);
        float seed = hash(id + 3.42);
        float2 jitter = float2(hash(id), hash(id + 71.8));
        float2 q = frac(uv) - (.18 + .64 * jitter);
        q *= float2(width, 1.0);
        float hot = exp2(-dot(q,q) * 125.0);
        return seed * seed * (hot + .16 * exp2(-dot(q,q)*28.0));
    }
};
GateNoise g;
float t = State.r;
bool white = State.g > .5;
bool arrival = State.b > .5;
float flow = white ? -1.0 : 1.0;
float fade = smoothstep(.0,.16,t) * (1.0 - smoothstep(.54,1.0,t));
float2 p = Coords;
float r = max(.001, length(p));
float2 n = p / r;
float pixel = clamp(fwidth(r), .013, .16);
float rimDist = r - 1.0;
float outside = max(0.0, rimDist);
float travel = flow * t;
float twist = 1.12 * log(1.0 + 3.4 * outside) + travel * 1.45;
float si, co;
sincos(twist, si, co);
float2 dir = float2(co*n.x - si*n.y, si*n.x + co*n.y);
float radial = outside + travel * 1.7;
float fog = g.cloud(float2(dir.x * 3.6 + radial, dir.y * 4.2 - .6 * radial));
float filaments = g.cloud(12.0 * dir + float2(radial * 2.8, fog * 1.1));
float band = smoothstep(.56, 1.45, fog + .21 * (filaments - .9));
float threads = pow(saturate(filaments * .73), 4.0);
float veil = band * (.26 + 1.45 * threads);
float density = exp2(-.72 * outside) * (1.0 - smoothstep(1.60, 2.32, r));
float core = 1.0 - smoothstep(.96 - pixel, 1.01 + pixel, r);
float edge = exp2(-abs(rimDist) * 1.45 / pixel);
float haze = exp2(-14.0 * abs(rimDist));
float2 lobe = float2(-.89,.456);
float caustic = pow(abs(dot(n, lobe)), 16.0);
float blaze = .32 + .9 * caustic + .35 * band;
float3 ice = white ? float3(.46,.76,1.0) : float3(.025,.65,1.0);
float3 dust = white ? lerp(float3(.03,.19,.56), float3(.56,.78,1.0), band)
                    : lerp(float3(.016,.015,.17), float3(.30,.13,.72), band);
float3 spectral = lerp(dust, ice, saturate(.83 - outside * 1.6));
float ring = haze * (.24 + .58 * caustic) + edge * (.58 + .25 * band);
float3 glow = spectral * density * veil * (1.0 - core) * .74;
glow += ice * ring * blaze * 1.75 + float3(.8,.94,1.0) * edge * caustic * 2.8;
// Two different radial velocities give the distant grains and closer stars parallax.
float turns = (atan2(p.y, p.x + .00001) + twist - travel * 1.1) * .15915494;
float fine = g.dust(turns, 12.0 * (r + travel * .62), 76.0, .96);
float bright = g.dust(turns + travel * .06, 5.3 * (r + travel * 1.46), 37.0, 1.4);
float stars = (1.4 * fine + 2.9 * bright) * density * (1.0 - core) * (.30 + 1.65 * band);
glow += stars * (white ? float3(.63,.88,1.0) : float3(.91,.68,1.0));

// Keep a translucent skirt over the actual stone or ice. Only the center of
// the event horizon absorbs almost all incident light.
float alpha = density * ((white ? .08 : .32) + .42 * veil) + .36 * haze + .4 * edge;
// The two ends share a spherical horizon. Reduce the outgoing dust around the landing.
float axis = dot(dir, float2(.41, -.912));
float spiral = pow(abs(axis), 6.0) * density * (1.0 - core) * (arrival ? .65 : 1.0);
float gas = spiral * (.18 + .68 * band + .5 * threads);
glow += gas * (white ? float3(.21,.45,.80) : float3(.10,.09,.56));
glow += spiral * bright * float3(1.55,1.48,2.0);
alpha += gas * (white ? .26 : .54);
if (white)
{
    float pulse = exp2(-r*r * 3.8) * (.9 + .22 * sin(t * 16.0));
    float light = pulse + (.04 + .23 * veil) * core;
    glow += float3(.71,.88,1.0) * light * 1.25;
    alpha += light * .31;
}
else
{
    alpha = lerp(alpha, .998 - .018 * r * r, core);
    glow += float3(.002,.004,.012) * core * r;
}
// Compensate for standard alpha blending without flattening the wisps into opaque rings.
alpha = saturate(max(alpha, .18 * max(glow.b, glow.r)));
return float4(glow / max(.035, alpha), alpha * fade);
