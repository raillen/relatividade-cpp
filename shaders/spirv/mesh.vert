#version 450
// Vertex shader da malha. Convencao do SDL_GPU para SPIR-V:
// uniform buffers do vertex shader ficam no set 1.

layout(location = 0) in vec3 in_position;
layout(location = 1) in vec3 in_normal;
layout(location = 2) in vec4 in_color;

layout(set = 1, binding = 0) uniform SceneUniforms {
    mat4 view_proj;
    mat4 model;
    vec4 tint;  // multiplica a cor dos vertices
};

layout(location = 0) out vec3 out_normal;
layout(location = 1) out vec4 out_color;
layout(location = 2) out float out_view_depth;

void main() {
    vec4 world = model * vec4(in_position, 1.0);
    gl_Position = view_proj * world;
    // Matriz das normais: certa mesmo com escala diferente em cada eixo (caixas do personagem).
    out_normal = transpose(inverse(mat3(model))) * in_normal;
    out_color = in_color * tint;
    out_view_depth = gl_Position.w;
}
