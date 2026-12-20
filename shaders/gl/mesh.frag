#version 330 core
// Mesmo shader de shaders/spirv/mesh.frag, em GLSL 330 para o fallback OpenGL.
// Na versao web vira GLSL ES 3.00 (o jogo troca a primeira linha ao carregar).

in vec3 v_normal;
in vec4 v_color;
in float v_view_depth;

uniform vec4 sun;
uniform vec4 fill;
uniform vec4 hemi_sky;
uniform vec4 hemi_ground;
uniform vec4 fog_color;
uniform vec4 fog_range;

out vec4 out_color;

void main() {
    vec3 n = normalize(v_normal);
    vec3 hemi = mix(hemi_ground.rgb, hemi_sky.rgb, 0.5 + 0.5 * n.y) * hemi_sky.a;
    vec3 light = hemi + vec3(1.0, 0.965, 0.91) * sun.w * max(dot(n, sun.xyz), 0.0)
                      + vec3(0.91, 0.925, 1.0) * fill.w * max(dot(n, fill.xyz), 0.0);
    vec3 lit = v_color.rgb * light;
    float fog = smoothstep(fog_range.x, fog_range.y, v_view_depth);
    out_color = vec4(mix(lit, fog_color.rgb, fog), v_color.a);
}
