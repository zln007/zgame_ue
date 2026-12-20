// Positive Y is up. The distortion pass takes care of viewport aspect and UV orientation.
float age = State.r;
float exitGate = State.b;
float2 p = Coords;
float radius = length(p);
float wave = 1.0 + exitGate * age * .62;
float strength = smoothstep(.02, .26, age) * (1.0 - smoothstep(.48, .98, age));
float lens = exp2(-6.5 * (radius-wave) * (radius-wave)) * (1.0 - smoothstep(1.5, 1.96, radius));
float2 pull = p + float2(-p.y, p.x) * (.32 - .52 * exitGate);
// Clear the path for the emerging body before takeoff.
strength *= 1.0 - exitGate * smoothstep(.22, .4, age);
return pull * ((State.g > .5 ? .008 : -.012) * strength * lens * lerp(1.0, .21, exitGate));
