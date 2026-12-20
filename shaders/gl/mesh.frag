#version 330 core
// Mesmo shader de shaders/spirv/mesh.frag, em GLSL 330 para o fallback OpenGL.

in vec3 v_normal;
in vec4 v_color;
in float v_view_depth;

uniform vec4 light_dir;   // xyz: direcao PARA a luz (mundo), w: luz ambiente
uniform vec4 fog_color;   // rgb: cor da neblina, a: distancia em que a neblina fecha

out vec4 out_color;

void main() {
    vec3 n = normalize(v_normal);
    float diffuse = max(dot(n, normalize(light_dir.xyz)), 0.0);
    float bounce = max(dot(n, -normalize(light_dir.xyz)), 0.0) * 0.25;
    vec3 lit = v_color.rgb * (light_dir.w + diffuse * 0.85 + bounce);
    float fog = clamp(v_view_depth / fog_color.a, 0.0, 1.0);
    fog = fog * fog;
    out_color = vec4(mix(lit, fog_color.rgb, fog), v_color.a);
}
