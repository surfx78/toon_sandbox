#version 430 core
in vec4 v_col;
in float v_life;
out vec4 frag_color;
void main() {
    vec2 d = gl_PointCoord * 2.0 - 1.0;
    float mask = step(dot(d, d), 1.0); /* Crisp cel-shaded circular spark */
    if (mask < 0.5) discard;
    frag_color = vec4(v_col.rgb, (1.0 - v_life) * v_col.a);
}