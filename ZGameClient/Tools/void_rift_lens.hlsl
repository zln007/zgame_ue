// Subtle RM_2D_OFFSET radial spatial refraction for M_VoidRift (虚空裂缝).
// Smoothly tapers to zero at center and well inside the quad boundary so no edge seam ever appears.
float phase = saturate(State.r);
float flowDir = FlowDir > 0.5 ? 1.0 : -1.0;
float2 p = Coords;
float r = length(p);
float open = smoothstep(0.08, 0.34, phase) * (1.0 - smoothstep(0.68, 0.96, phase));
float waveR = 0.22 + 0.42 * phase;
float ring = exp2(-10.0 * (r - waveR) * (r - waveR)) * (1.0 - smoothstep(0.82, 1.12, r));
float2 swirl = p + float2(-p.y, p.x) * (0.38 * flowDir);
return swirl * (0.0065 * open * ring * flowDir);
