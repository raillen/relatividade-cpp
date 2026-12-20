#version 330 core
// Mesmo shader de shaders/spirv/mesh.vert, em GLSL 330 para o fallback OpenGL.
// Na versao web vira GLSL ES 3.00 (o jogo troca a primeira linha ao carregar).

in vec3 in_position;
in vec3 in_normal;
in vec4 in_color;

uniform mat4 view_proj;
uniform mat4 model;
uniform vec4 tint;

out vec3 v_normal;
out vec4 v_color;
out float v_view_depth;

void main() {
    vec4 world = model * vec4(in_position, 1.0);
    gl_Position = view_proj * world;
    v_normal = transpose(inverse(mat3(model))) * in_normal;
    v_color = in_color * tint;
    v_view_depth = gl_Position.w;
}
