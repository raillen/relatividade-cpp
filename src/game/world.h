// O mundo do prototipo "Relatividade": a sala de quatro gravidades.
//
// Tudo aqui e dado puro (sem SDL, sem GPU, sem Jolt), para os testes poderem usar.
// Os numeros vem do prototipo web (prototipo-camera/main.js), para os dois se
// comportarem igual: sala de 24 m, escadas de 45 graus com 30 degraus de 0,4 m,
// personagem de 1,7 m com olhos a 1,6 m.
#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <array>
#include <vector>

#include "model.h"

namespace rel::game {

// ---------------------------------------------------------------------------
// Constantes do mundo e do personagem
// ---------------------------------------------------------------------------
inline constexpr float kRoomSize = 12.0f;      // meia largura da sala (L no prototipo)
inline constexpr float kStepRun = 0.4f;        // largura e altura de cada degrau
inline constexpr int kStepsPerStair = 30;
inline constexpr float kPlayerHeight = 1.7f;
inline constexpr float kPlayerRadius = 0.3f;
inline constexpr float kEyeHeight = 1.6f;
inline constexpr float kCenterHeight = 0.85f;  // centro do corpo, acima dos pes
inline constexpr float kGravity = 22.0f;       // m/s2 (mais forte que a real: pulo mais firme)
inline constexpr float kJumpSpeed = 7.6f;
inline constexpr float kWalkSpeed = 4.6f;
inline constexpr float kRunSpeed = 8.2f;
inline constexpr float kStepUp = 0.45f;        // degrau mais alto que o personagem sobe sem pular

// ---------------------------------------------------------------------------
// As quatro superficies que podem virar "chao"
// ---------------------------------------------------------------------------
enum class SurfaceId : int { Floor = 0, West = 1, North = 2, Ceiling = 3 };
inline constexpr int kSurfaceCount = 4;

struct Surface {
    const char* name;  // nome mostrado ao jogador
    glm::vec3 up;      // o "cima" que essa gravidade impoe
    float offset;      // distancia do plano da superficie ao longo de `up`
    glm::vec3 t1, t2;  // eixos da superficie (para montar casas e objetos sobre ela)
    glm::vec3 color;   // cor da superficie (opcao "cor por gravidade")
    const char* hex;   // a mesma cor em texto, para a interface
    int axis;          // eixo do mundo de `up` (0 x, 1 y, 2 z)
    float sign;        // sinal de `up` nesse eixo
};

const Surface& surface(SurfaceId id);
inline const Surface& surface(int index) { return surface(static_cast<SurfaceId>(index)); }

// Ponto sobre a superficie: `a` ao longo de t1, `b` ao longo de t2, `h` acima do plano.
glm::vec3 surface_point(SurfaceId id, float a, float h, float b);

// Base (t1, cima, t2) da superficie como rotacao, sempre com determinante +1.
glm::mat3 surface_basis(SurfaceId id);

// Menor rotacao que leva o vetor unitario `from` a `to` (como setFromUnitVectors do three.js).
glm::quat rotation_between(const glm::vec3& from, const glm::vec3& to);

// ---------------------------------------------------------------------------
// A sala
// ---------------------------------------------------------------------------
enum class BoxKind { Stone, Dark, Rail };

struct Box {
    glm::vec3 min{0.0f};
    glm::vec3 max{0.0f};
    BoxKind kind = BoxKind::Stone;
    bool collide = true;  // entra na fisica?
    bool visible = true;  // entra na malha?
    float tint = 1.0f;    // pequena variacao de tom entre pedras
};

// Escada de 45 graus entre a superficie `p` e a `q`: o degrau de uma e o espelho
// da outra. `lateral` e o eixo da largura da escada, de w0 a w1.
struct Stair {
    SurfaceId p, q;
    int lateral;
    float w0, w1;
};

struct Room {
    std::vector<Box> boxes;
    std::vector<Stair> stairs;
};

// Monta a sala do prototipo: casca (chao, parede oeste, parede norte, teto),
// guarda-corpos, quatro escadas e tres casas em cada superficie.
Room build_room();

// Quanto o ponto `feet` avancou na escada, de 0 (na superficie p) a 1 (na q).
// Devolve -1 fora da escada.
float stair_progress(const Stair& stair, const glm::vec3& feet);

// Malha da sala. Com `color_by_gravity`, cada face que pode servir de chao
// ganha a cor da gravidade correspondente.
ModelData room_mesh(const Room& room, bool color_by_gravity);

// Distancia ate a primeira caixa solida no raio (origin + dir * t), ou max_distance.
float ray_distance(const Room& room, const glm::vec3& origin, const glm::vec3& dir, float max_distance);

// Caixa do personagem (de pe, sem girar) para testes de sobreposicao.
bool overlaps_any(const Room& room, const glm::vec3& box_min, const glm::vec3& box_max);

// Transformacao para colocar um modelo de gerador sobre uma superficie, como place()
// do prototipo: `size` e a altura (by_height) ou a maior largura, `yaw` gira sobre o cima.
glm::mat4 placement(const ModelData& model, SurfaceId id, float a, float b, float size, float yaw, bool by_height);

// Caixa alinhada aos eixos que envolve o modelo depois da transformacao.
Box transformed_bounds(const ModelData& model, const glm::mat4& transform);

// Cubo unitario (de -0,5 a 0,5), branco, para o personagem provisorio.
ModelData unit_cube();

// Partes do personagem provisorio (caixas), no espaco dele: pes na origem,
// olhando para -Z. `swing` balanca pernas e bracos ao andar.
struct HeroPart {
    glm::mat4 transform;
    glm::vec4 color;
};
std::vector<HeroPart> hero_parts(float swing);

// Cores do prototipo.
glm::vec3 hex_color(unsigned rgb);

}  // namespace rel::game
