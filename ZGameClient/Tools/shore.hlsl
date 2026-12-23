// The atlas contains signed distances from the joined silhouettes, in board units.
// All material detail is in world space, independent of the camera and grid ownership.
float2 origin = float2(.41,.54);
// The sand and courtyard use different UVs. The mask follows the board in both.
float2 p = float2(BoardPosition.y, -BoardPosition.x);
float4 sdf = (Texture2DSample(Distances,DistancesSampler, p / max(1.0, WorldSize) + .5) - .5)*96.0;
float3 stone = Texture2DSample(Art,ArtSampler,UV).rgb * Tint.rgb;
if (max(max(sdf.x,sdf.y),max(sdf.z,sdf.w)) < -27.0) return stone;
float3 ice = Texture2DSample(FrostMap,FrostMapSampler,p/282.0+origin).rgb;
float3 lava = Texture2DSample(CoalMap,CoalMapSampler,p/216.0+origin).rgb;
float3 mire = Texture2DSample(MireMap,MireMapSampler,p/282.0+origin).rgb;
// Different sizes of chipped or damp stone. Smooth variation is baked into the atlas.
float2 q = p + 2.4*sin(p.yx*.157);
float2 h = frac((q + float2(41.7,13.2))/float2(10.,8.))-.5;
float chip = length(h);
float rough = sin(p.x*.56+p.y*.16) * sin(p.y*.53-p.x*.21) + .55*sin(p.x*.77-p.y*.81);
// Small irregularities follow the original frost, basalt and algae textures.
float3 relief = clamp(float3(ice.g - .32, lava.r - .06, mire.g - .065)*float3(15.,24.,36.),-2.,3.);
float3 d = sdf.xyz + rough*float3(1.85,1.4,2.1) + relief;
float3 floorColor = stone;
// Damp edges around the sunken pool, kept translucent enough to show paving joints.
float wet = smoothstep(-24.,-3.,sdf.w);
floorColor = lerp(floorColor,floorColor*float3(.48,.71,.83)+float3(.003,.009,.014),wet*.8);
// Frost fades out onto paving and forms a narrow broken pale salt rim on the ice.
float f = d.x;
float3 frozen = ice*float3(.58,.77,.92);
float crust = smoothstep(-17.,2.,f);
float facet = .5+.5*sin(.113*p.x+.14*p.y+1.5*sin(.29*p.y));
float rim = (1.-smoothstep(0.,3.2,abs(f-1.)))*smoothstep(.27,.94,facet);
float fleck = (1.-smoothstep(.045,.21,chip)) * smoothstep(-18.,-8.,f)*(1.-smoothstep(-6.,0.,f));
float3 rime = stone*.78 + float3(.036,.116,.185);
floorColor = lerp(floorColor, rime, crust*.82);
floorColor = lerp(floorColor, frozen, smoothstep(-4.,12.,f));
floorColor += float3(.117,.175,.192)*(rim+.69*fleck);
floorColor *= 1.-.14*(1.-smoothstep(1.,4.5,abs(f+3.5)));
// A thin cooling front of scoria interrupts the hot rock. Fissures end inside the char.
float v = d.y;
float heat = smoothstep(-19.,1.,v);
float3 charred = stone*float3(.53,.34,.35)+float3(.009,.003,.007);
floorColor = lerp(floorColor, charred, heat);
float hot = smoothstep(-1.,13.,v);
float3 basalt = lava * float3(1.,.76,.6);
floorColor = lerp(floorColor,basalt,hot);
float glowLine = 1.-smoothstep(.4,2.8,abs(v-4.));
floorColor += float3(.078,.013,.002)*glowLine*facet;
// At the mire, leave a visible dark wet silt bank between poison and hot stone.
float b = d.z - max(0.,d.y+8.)*.39;
float darkBank = smoothstep(-14.,1.,b) * (1.-smoothstep(7.,19.,b));
float3 mud = stone*float3(.36,.46,.23)+float3(.012,.015,.003);
floorColor = lerp(floorColor,mud,darkBank*.94);
float3 pool = mire * float3(.73,.94,.67);
floorColor = lerp(floorColor,pool,smoothstep(-1.,14.,b));
float moss = (1.-smoothstep(.0,4.,abs(b-4.))) * smoothstep(.32,.94,facet);
floorColor += moss*float3(.028,.05,.004);
return floorColor;
