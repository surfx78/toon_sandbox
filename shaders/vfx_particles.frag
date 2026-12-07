#version 430 core
in vec4 v_col;
in float v_glow;
out vec4 frag_color;
void main() {
    vec2 d   = gl_PointCoord * 2.0 - 1.0;
    float r2 = dot(d, d);
    if (r2 > 1.0) discard;

    /* Soft bioluminescent aura + crisp bright firefly lantern core */
    float halo = exp(-r2 * 4.8) * (1.0 - r2);
    float core = smoothstep(0.24, 0.05, r2);
    vec3 col   = mix(v_col.rgb, vec3(1.0, 1.0, 0.88), core * 0.9);
    float alpha = clamp((halo * 0.85 + core) * v_glow * v_col.a, 0.0, 1.0);
    frag_color  = vec4(col, alpha);
}