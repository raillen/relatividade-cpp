#version 330 core
// Mesmo shader de shaders/spirv/mesh.vert, em GLSL 330 para o fallback OpenGL.

in vec3 in_position;
in vec3 in_normal;
in vec4 in_color;

uniform mat4 view_proj;
uniform mat4 model;

out vec3 v_normal;
out vec4 v_color;
out float v_view_depth;

void main() {
    vec4 world = model * vec4(in_position, 1.0);
    gl_Position = view_proj * world;
    v_normal = mat3(model) * in_normal;
    v_color = in_color;
    v_view_depth = gl_Position.w;
}
