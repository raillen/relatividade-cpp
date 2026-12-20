#version 450
// Fragment shader da malha: luz direcional simples + neblina.
// Convencao do SDL_GPU para SPIR-V: uniform buffers do fragment shader ficam no set 3.

layout(location = 0) in vec3 in_normal;
layout(location = 1) in vec4 in_color;
layout(location = 2) in float in_view_depth;

layout(set = 3, binding = 0) uniform LightUniforms {
    vec4 light_dir;   // xyz: direcao PARA a luz (mundo), w: luz ambiente
    vec4 fog_color;   // rgb: cor da neblina, a: distancia em que a neblina fecha
};

layout(location = 0) out vec4 out_color;

void main() {
    vec3 n = normalize(in_normal);
    float diffuse = max(dot(n, normalize(light_dir.xyz)), 0.0);
    // Luz de baixo (meia-esfera), para as faces viradas para "baixo" nao ficarem pretas:
    // num jogo com gravidade em varias direcoes, "baixo" muda o tempo todo.
    float bounce = max(dot(n, -normalize(light_dir.xyz)), 0.0) * 0.25;
    vec3 lit = in_color.rgb * (light_dir.w + diffuse * 0.85 + bounce);
    float fog = clamp(in_view_depth / fog_color.a, 0.0, 1.0);
    fog = fog * fog;
    out_color = vec4(mix(lit, fog_color.rgb, fog), in_color.a);
}
