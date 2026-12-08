#version 430 core
in vec4 v_col;
in float v_glow;
out vec4 frag_color;
void main() {
    vec2 d   = gl_PointCoord * 2.0 - 1.0;
    float r2 = dot(d, d);
    if (r2 > 1.0) discard;

    float halo  = exp(-r2 * 4.5) * (1.0 - r2);
    float core  = smoothstep(0.22, 0.03, r2);
    vec3 col    = mix(v_col.rgb * 1.15, vec3(1.35, 1.32, 1.02), core);
    float alpha = clamp((halo * 0.75 + core * 1.1) * v_glow * v_col.a, 0.0, 1.0);
    frag_color  = vec4(col, alpha);
}