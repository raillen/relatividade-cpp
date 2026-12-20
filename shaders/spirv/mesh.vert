#version 450
// Vertex shader da malha. Convencao do SDL_GPU para SPIR-V:
// uniform buffers do vertex shader ficam no set 1.

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec4 in_color;

layout(set = 1, binding = 0) uniform SceneUniforms {
    mat4 view_proj;
    mat4 model;
};

layout(location = 0) out vec3 out_normal;
layout(location = 1) out vec4 out_color;
layout(location = 2) out float out_view_depth;

void main() {
    vec4 world = model * vec4(in_position, 1.0);
    gl_Position = view_proj * world;
    out_normal = mat3(model) * in_normal;
    out_color = in_color;
    out_view_depth = gl_Position.w;
}
