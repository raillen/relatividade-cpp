// O mundo do prototipo "Relatividade": a sala de quatro gravidades.
//
// Tudo aqui e dado puro (sem SDL, sem GPU, sem Jolt), para os testes poderem usar.
// Os numeros vem do prototipo web (prototipo-camera/main.js): sala de 24 m,
// personagem de 1,7 m com olhos a 1,6 m. As escadas de 45 graus agora tem 32
// degraus de 0,375 m (12 unidades do editor), na grade de 32 unidades por metro
// decidida no estudo de mapas.
//
// Desde a fase 1 do estudo de mapas a sala e um mapa de brushes (map/): o gerador
// build_room_map() monta o mapa com a API de montagem, e compile_room() transforma
// qualquer mapa (do gerador ou lido de um .map) no Room que o jogo usa.
#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "map/map.h"
#include "model.h"

namespace rel::game {

// ---------------------------------------------------------------------------
// Constantes do mundo e do personagem
// ---------------------------------------------------------------------------
inline constexpr float kRoomSize = 12.0f;      // meia largura da sala (L no prototipo)
inline constexpr float kStepRun = 0.375f;      // largura e altura de cada degrau (12 unidades)
inline constexpr int kStepsPerStair = 32;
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

// Chave da superficie nos mapas ("chao", "oeste", "norte", "teto").
const char* surface_key(SurfaceId id);
std::optional<SurfaceId> surface_from_key(std::string_view key);

// Giro que leva uma peca montada em pe (Y para cima) para o "cima" da superficie
// com essa chave. Serve para expandir as func_instancia.
glm::mat3 rotation_for_key(std::string_view key, bool* ok);

// Colocacao de uma peca sobre a superficie: origem local no ponto (a, h, b) da
// superficie, X local ao longo de t1 (ou -t1), Y local no cima, Z local em t2.
map::Transform surface_transform(SurfaceId id, float a, float h, float b);

// ---------------------------------------------------------------------------
// A sala, como o jogo usa: brushes ja cortados em poligonos
// ---------------------------------------------------------------------------
inline constexpr float kChunkSize = 32.0f;  // lado de um pedaco de colisao (m)

// Caixa simples (para a colisao de modelos glTF e testes).
struct Box {
    glm::vec3 min{0.0f};
    glm::vec3 max{0.0f};
};

struct Solid {
    map::Brush brush;
    std::vector<std::vector<glm::vec3>> polygons;  // um por face, na ordem das faces
    map::Bounds bounds;
    bool collide = true;  // entra na fisica?
    bool visible = true;  // entra na malha?
    bool is_box = false;  // caixa alinhada aos eixos (vira BoxShape no Jolt)
    float tint = 1.0f;    // pequena variacao de tom entre pedras
    int chunk = 0;        // pedaco de colisao
};

// Escada de 45 graus entre a superficie `p` e a `q`: o degrau de uma e o espelho
// da outra. `lateral` e o eixo da largura da escada, de w0 a w1.
struct Stair {
    SurfaceId p, q;
    int lateral;
    float w0, w1;
};

// Volume de gravidade: dentro dele, o "cima" e o da superficie `up`.
struct GravityVolume {
    map::Brush brush;
    map::Bounds bounds;
    SurfaceId up = SurfaceId::Floor;
};

struct Start {
    glm::vec3 feet{3.0f, 0.0f, 3.5f};
    SurfaceId surface = SurfaceId::Floor;
    float yaw = glm::half_pi<float>();
};

struct Room {
    std::vector<Solid> solids;
    std::vector<Stair> stairs;
    std::vector<GravityVolume> volumes;
    Start start;
    map::Bounds bounds;  // de tudo que colide
    int chunk_count = 0;

    // Bloqueio invisivel (colisao de um modelo, por exemplo).
    void add_blocker(const Box& box);
};

// O gerador da sala do prototipo, como mapa: casca (chao, parede oeste, parede
// norte, teto), guarda-corpos, quatro escadas com gravidade_escada, as casas
// (cinco delas sao copias da mesma peca "casa-3x3x3") e o info_inicio.
map::Map build_room_map();

// Comentario do topo de assets/maps/sala.map.
inline constexpr const char* kRoomMapHeader =
    "Relatividade: a sala de quatro gravidades (formato Valve 220, 32 unidades por metro, Z para cima).\n"
    "Gerado por relatividade_mapas a partir de build_room_map() (src/game/world.cpp).\n"
    "Nao edite a mao: mude o gerador e rode `cmake --build build --target mapas`.";

// Transforma um mapa no Room do jogo. Em caso de erro devolve std::nullopt e
// escreve o motivo em `error`.
std::optional<Room> compile_room(const map::Map& map, std::string* error = nullptr);

// compile_room(build_room_map()).
Room build_room();

// Quanto o ponto `feet` avancou na escada, de 0 (na superficie p) a 1 (na q).
// Devolve -1 fora da escada.
float stair_progress(const Stair& stair, const glm::vec3& feet);

// Volume de gravidade que contem o ponto, ou -1.
int volume_at(const Room& room, const glm::vec3& point);

// Malha da sala. Com `color_by_gravity`, cada face que pode servir de chao
// ganha a cor da gravidade correspondente.
ModelData room_mesh(const Room& room, bool color_by_gravity);

// Distancia ate o primeiro brush solido no raio (origin + dir * t), ou max_distance.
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
