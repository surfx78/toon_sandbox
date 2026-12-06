#version 430 core
in vec3 v_view_normal;
in float v_linear_depth;
out vec4 out_aux; /* RGB = encoded view normal, A = linear depth */
void main() {
    out_aux = vec4(normalize(v_view_normal) * 0.5 + 0.5, v_linear_depth);
}