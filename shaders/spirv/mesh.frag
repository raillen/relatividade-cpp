#version 450
// Fragment shader da malha: luz de ceu/chao (hemisferio), sol, luz de
// preenchimento e neblina. Convencao do SDL_GPU para SPIR-V: uniform buffers
// do fragment shader ficam no set 3.

layout(location = 0) in vec3 in_normal;
layout(location = 1) in vec4 in_color;
layout(location = 2) in float in_view_depth;

layout(set = 3, binding = 0) uniform LightUniforms {
    vec4 sun;          // xyz: direcao PARA o sol, w: forca
    vec4 fill;         // xyz: direcao da luz de preenchimento, w: forca
    vec4 hemi_sky;     // rgb: luz do ceu, a: forca da luz ambiente
    vec4 hemi_ground;  // rgb: luz que volta do chao
    vec4 fog_color;    // rgb: cor da neblina
    vec4 fog_range;    // x: comeco, y: fim
};

layout(location = 0) out vec4 out_color;

void main() {
    vec3 n = normalize(in_normal);
    // O hemisferio usa o "cima" do mundo (+Y), nao o da gravidade: a luz da sala nao gira.
    vec3 hemi = mix(hemi_ground.rgb, hemi_sky.rgb, 0.5 + 0.5 * n.y) * hemi_sky.a;
    vec3 light = hemi + vec3(1.0, 0.965, 0.91) * sun.w * max(dot(n, sun.xyz), 0.0)
                      + vec3(0.91, 0.925, 1.0) * fill.w * max(dot(n, fill.xyz), 0.0);
    vec3 lit = in_color.rgb * light;
    float fog = smoothstep(fog_range.x, fog_range.y, in_view_depth);
    out_color = vec4(mix(lit, fog_color.rgb, fog), in_color.a);
}
