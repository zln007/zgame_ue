// One mesh, with separate triangles for the dry rock and the moving water.
// Keep the inked wet edge and the warm limestone cap separate from the foam.
if (IsBank > .5)
{
    float3 grain = Texture2DSample(Stone, StoneSampler, Coords).rgb;
    return Shore.rgb * (.85 + .26 * grain);
}

// Coords are continuous across the entire board.
// Shore.rgb stores distance / 28, far bank visibility and side bank visibility.
float2 p = Coords * 282.0;
float d = Shore.r * 28.0;
float turn = WaterPhase * 6.2831853;
float2 current = float2(sin(p.y*.061 + turn), cos(p.x*.043 - 2.0*turn));
float2 drift = float2(sin(p.y*.12 + p.x*.032 - 2.0*turn), sin(p.y*.075 + turn));
float3 bed = Texture2DSample(Art, ArtSampler, Coords + current*.014 + drift*.008).rgb;
// The painted ripples carry the small shapes. Give the whole pool one blue body
// and a separate turquoise shelf rather than shading each tile as a bowl.
float3 water = bed * float3(.75, 1.03, 1.18) + float3(.006, .118, .207);
float visible = saturate(Shore.g + Shore.b);
float ledge = d + 1.5 * sin(p.x*.11 + p.y*.07 + turn);
float shelf = (1.0 - smoothstep(11.0, 13.0, ledge)) * visible;
water += float3(.026, .192, .174) * shelf;
water *= lerp(.32, 1.0, smoothstep(1.0, 3.3, d));

// Two staggered fields of tapered brush strokes. A crest moves
// forward, widens and fades away before its cell starts a new cycle.
float2 wp = (p + float2(7.0*sin(p.y*.021)+3.0*sin(p.y*.063),6.0*sin(p.x*.019))) * .48;
float3 waves = 0;
[unroll] for (int layer = 0; layer < 2; ++layer)
{
    float2 size = layer ? float2(35,22) : float2(28,18);
    float2 q = wp + (layer ? float2(28,36) : float2(0,0));
    q.x += frac(floor(q.y/size.y)*.5)*size.x;
    float2 cell = floor(q/size);
    float3 hash = frac(cell.xyx * float3(.1031,.1030,.0973) + layer*.17);
    hash += dot(hash,hash.yzx+33.33);
    float seed = frac((hash.x+hash.y)*hash.z);
    float life = frac(WaterPhase*(layer ? 2.0 : 3.0) + seed);
    float swell = sin(3.14159265*life);
    float2 local = (frac(q/size)-.5)*size - (seed-.5)*float2(7.6,4.2);
    float halfWidth = (layer ? 3.5+seed*3.0 : 5.5+seed*4.0)*(.70+.30*swell);
    float s = (local.x - .65*sin(6.2831853*life))/halfWidth;
    float dy = local.y - (life-.5)*(layer ? 6.0 : 8.0) - (.6+seed)*s*s - .3*sin(s*5.0+seed*6.0);
    float taper = 1.0-smoothstep(.58,1.0,abs(s));
    float crest = 1.0-smoothstep(.48,1.34,abs(dy));
    float back = 1.0-smoothstep(.2,1.55,abs(dy+.52));
    float trough = 1.0-smoothstep(.30,1.25,abs(dy-2.6));
    waves += float3(trough,back,crest)*taper*swell*swell*(layer ? .46 : 1.0);
}
float openWater = smoothstep(4.0,19.0,d);
water *= 1.0-.32*saturate(waves.x);
water += (float3(.013,.058,.084)*waves.y + float3(.26,.46,.51)*waves.z)*openWater;

// One pulse passes across the joined edges. Near lips hide the contact foam.
float life = frac(WaterPhase*2.0 + dot(p,float2(.0017,.0011)));
float swell = sin(3.14159265*life);
float side = Shore.b/max(visible, .001);
float pos = 7.5-6.25*smoothstep(0.0,.45,life)+3.1*smoothstep(.45,1.0,life);
pos = lerp(pos, 1.65+.55*sin(6.2831853*life), side);
float along = dot(p,float2(.19,.115))+.35*sin(p.x*.042-p.y*.028)-turn;
float broken = .18+.82*smoothstep(-.28,.66,sin(along));
float head = 1.0-smoothstep(.75,1.85+.50*life,abs(d-pos));
float tail = 1.0-smoothstep(.1,.68,abs(d-pos-2.15));
float foam = (head+.22*tail)*broken*visible*lerp(swell*swell, .32+.68*swell, side);
return lerp(water, float3(.77,.93,.99), saturate(.90*foam));
