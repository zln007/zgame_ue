// U follows the beam. V is signed distance from its centre in units of the wake radius.
// The phase comes from the battle clock, never from material Time.
float edge = abs(Coords.y);
float envelope = smoothstep(.25, .44, edge) * (1.0 - smoothstep(.49, 1.0, edge));
float ends = min(Coords.x, 1.0 - Coords.x);
float span = State.b * 4096.0;
float taper = smoothstep(0, 34, ends * span);
float x = Coords.x * span;
float t = 6.2831853 * State.r;
float a = sin(x * .043 - 3.0*t + edge * 5.5);
float b = sin(x * .105 - 5.0*t + Coords.y * 8.0 + a);
float2 n = normalize(float2(ddx(Coords.y), -ddy(Coords.y)) + float2(1e-7, 0));
float2 flow = n * sign(Coords.y) * (.62*a + .38*b) + float2(-n.y, n.x) * (.24*b);
return flow * (envelope * taper * State.g * .00165);
