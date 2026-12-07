#version 430 core
in vec4 v_col;
in float v_life;
out vec4 frag_color;
void main() {
    vec2 d = gl_PointCoord * 2.0 - 1.0;
    float r2 = dot(d, d);
    if (r2 > 1.0) discard;
    /* Crisp cel-shaded spark with bright white-hot core */
    float core = step(r2, 0.32);
    vec3 col = mix(v_col.rgb, vec3(1.0, 0.98, 0.92), core * 0.85);
    float fade = sin(clamp(v_life, 0.0, 1.0) * 3.14159265);
    frag_color = vec4(col, fade * v_col.a);
}