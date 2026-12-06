// Shared Uber-Uniforms (Slot 0) compatible with Sokol GLSL glUniform4fv upload
uniform vec4 UberBlock[43];

#define u_model          mat4(UberBlock[0],  UberBlock[1],  UberBlock[2],  UberBlock[3])
#define u_view           mat4(UberBlock[4],  UberBlock[5],  UberBlock[6],  UberBlock[7])
#define u_proj           mat4(UberBlock[8],  UberBlock[9],  UberBlock[10], UberBlock[11])
#define u_view_proj      mat4(UberBlock[12], UberBlock[13], UberBlock[14], UberBlock[15])
#define u_inv_view_proj  mat4(UberBlock[16], UberBlock[17], UberBlock[18], UberBlock[19])
#define u_light_space    mat4(UberBlock[20], UberBlock[21], UberBlock[22], UberBlock[23])

#define u_camera_pos     UberBlock[24]
#define u_viewport       UberBlock[25]
#define u_time_params    UberBlock[26]

#define u_light_dir      UberBlock[27]
#define u_light_color    UberBlock[28]
#define u_shadow_tint    UberBlock[29]
#define u_shadow_params  UberBlock[30]

#define u_toon_params    UberBlock[31]
#define u_outline_params UberBlock[32]
#define u_outline_color  UberBlock[33]
#define u_debug_params   UberBlock[34]
#define u_play(i)        UberBlock[35 + (i)]
