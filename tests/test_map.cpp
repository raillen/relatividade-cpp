// Fase 1 do estudo de mapas: brushes, API de montagem, arquivo .map (Valve 220),
// pecas ligadas, sala montada com brushes, colisao por pedacos e volumes de gravidade.
#include <doctest/doctest.h>

#include <cmath>
#include <fstream>
#include <sstream>

#include "game/player.h"
#include "game/world.h"
#include "map/map_file.h"

using namespace rel;
using namespace rel::game;

namespace {

bool near(const glm::vec3& a, const glm::vec3& b, float eps = 1e-3f) { return glm::length(a - b) < eps; }

float total_volume(const std::vector<map::Brush>& list) {
    float v = 0.0f;
    for (const auto& b : list) v += map::volume(b);
    return v;
}

// Mapa minimo: um chao de 40 x 40 m e o info_inicio.
map::Map flat_map() {
    map::Map m;
    m.world().brushes.push_back(map::make_box({-20, -1, -20}, {20, 0, 20}, "pedra"));
    map::Entity start = map::make_entity("info_inicio");
    start.set_origin({0, 0, 0}).set("cima", "chao").set("angle", "90");
    m.entities.push_back(start);
    return m;
}

Room compile_or_fail(const map::Map& m) {
    std::string error;
    auto room = compile_room(m, &error);
    INFO(error);
    REQUIRE(room.has_value());
    return std::move(*room);
}

std::string read_text(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

}  // namespace

TEST_CASE("caixa vira 6 faces de 4 vertices, com volume e caixa alinhada") {
    const map::Brush b = map::make_box({0, 0, 0}, {2, 3, 4}, "pedra");
    const auto polys = map::face_polygons(b);
    REQUIRE(polys.size() == 6);
    for (const auto& p : polys) CHECK(p.size() == 4);
    CHECK(map::volume(b) == doctest::Approx(24.0f));
    const auto box = map::axis_box(b);
    REQUIRE(box.has_value());
    CHECK(near(box->min, {0, 0, 0}));
    CHECK(near(box->max, {2, 3, 4}));
    CHECK(map::contains(b, {1, 1, 1}));
    CHECK_FALSE(map::contains(b, {3, 1, 1}));
    // Os vertices de cada face ficam no sentido anti-horario visto de fora.
    for (std::size_t i = 0; i < polys.size(); ++i) {
        const auto& p = polys[i];
        const glm::vec3 n = glm::cross(p[1] - p[0], p[2] - p[0]);
        CHECK(glm::dot(n, b.faces[i].plane.normal) > 0.0f);
    }
}

TEST_CASE("rampa e um casco de 5 faces que nao e caixa") {
    const map::Brush r = map::ramp(map::Transform{}, 4.0f, 2.0f, 3.0f, "pedra");
    CHECK(map::is_valid(r));
    CHECK(r.faces.size() == 5);
    CHECK_FALSE(map::axis_box(r).has_value());
    CHECK(map::volume(r) == doctest::Approx(4.0f * 2.0f / 2.0f * 3.0f));
    CHECK(map::vertices(r).size() == 6);
    CHECK(map::contains(r, {3.5f, 0.5f, 1.5f}));
    CHECK_FALSE(map::contains(r, {0.5f, 1.5f, 1.5f}));  // acima da rampa
}

TEST_CASE("escada da API: degraus empilhados na peca girada") {
    // Peca girada para a parede oeste: o "cima" local vira +X do mundo.
    const map::Transform at = surface_transform(SurfaceId::West, 0, 0, 0);
    const auto steps = map::stairs(at, 4, 0.375f, 0.375f, 2.0f, "pedra");
    REQUIRE(steps.size() == 4);
    const map::Bounds last = map::bounds(steps.back());
    // O degrau mais alto sobe 4 * 0,375 = 1,5 m a partir do plano da parede (x = -12).
    CHECK(last.max.x == doctest::Approx(-12.0f + 1.5f));
    CHECK(last.min.x == doctest::Approx(-12.0f));
}

TEST_CASE("subtrair abre um buraco: laje oca sem sobreposicao") {
    const auto pieces =
        map::hollow_slab(map::Transform{}, {0, 0, 0}, {4, 0.3f, 4}, {1, 1}, {3, 3}, "pedra");
    CHECK(pieces.size() == 4);
    CHECK(total_volume(pieces) == doctest::Approx(4 * 4 * 0.3f - 2 * 2 * 0.3f).epsilon(1e-4));
    for (const auto& p : pieces) {
        CHECK(map::is_valid(p));
        CHECK_FALSE(map::contains(p, {2, 0.15f, 2}, -1e-4f));  // o buraco ficou vazio
    }
    // Sem encostar, a subtracao devolve o brush inteiro.
    const map::Brush a = map::make_box({0, 0, 0}, {1, 1, 1}, "pedra");
    const auto same = map::subtract(a, map::make_box({5, 5, 5}, {6, 6, 6}, "pedra"));
    REQUIRE(same.size() == 1);
    CHECK(map::volume(same[0]) == doctest::Approx(1.0f));
    // Dentro de tudo: nada sobra.
    CHECK(map::subtract(a, map::make_box({-1, -1, -1}, {2, 2, 2}, "pedra")).empty());
}

TEST_CASE("porta na parede por subtracao: material do corte vem do brush que corta") {
    const map::Brush wall = map::make_box({0, 0, 0}, {4, 3, 0.2f}, "pedra");
    const map::Brush door = map::make_box({1.5f, 0, -1}, {2.5f, 2.1f, 1}, "batente");
    const auto pieces = map::subtract(wall, door);
    CHECK(total_volume(pieces) == doctest::Approx(4 * 3 * 0.2f - 1 * 2.1f * 0.2f).epsilon(1e-4));
    bool cut_face = false;
    for (const auto& p : pieces)
        for (const auto& f : p.faces) cut_face = cut_face || f.material == "batente";
    CHECK(cut_face);
}

TEST_CASE("transformar leva a textura junto (texture lock)") {
    map::Brush b = map::make_box({0, 0, 0}, {1, 1, 1}, "pedra");
    const glm::vec3 p(0.25f, 1.0f, 0.75f);  // um ponto da face de cima
    const glm::vec2 before = b.faces[2].uv(p);  // face +Y
    map::Transform t = map::yaw_transform(glm::half_pi<float>());
    t.offset = {10, 2, -3};
    const map::Brush moved = map::transformed(b, t);
    CHECK(moved.faces[2].plane.normal.y == doctest::Approx(1.0f));
    const glm::vec2 after = moved.faces[2].uv(t.point(p));
    CHECK(after.x == doctest::Approx(before.x).epsilon(1e-4));
    CHECK(after.y == doctest::Approx(before.y).epsilon(1e-4));
}

TEST_CASE("conversao de eixos e unidades do editor") {
    // jogo (x, y, z) em metros -> editor (x, -z, y) * 32
    CHECK(near(map::to_editor({1, 2, 3}), {32, -96, 64}));
    CHECK(near(map::from_editor({32, -96, 64}), {1, 2, 3}));
}

TEST_CASE("le um brush escrito como o TrenchBroom escreve") {
    // Cubo de 64 unidades (2 m) do TrenchBroom no formato Valve 220.
    const char* text = R"(// Game: Generic
// Format: Valve
// entity 0
{
"classname" "worldspawn"
"mapversion" "220"
// brush 0
{
( -32 -32 -16 ) ( -32 -31 -16 ) ( -32 -32 -15 ) __TB_empty [ 0 -1 0 0 ] [ 0 0 -1 0 ] 0 1 1
( -32 -32 -16 ) ( -32 -32 -15 ) ( -31 -32 -16 ) __TB_empty [ 1 0 0 0 ] [ 0 0 -1 0 ] 0 1 1
( -32 -32 -16 ) ( -31 -32 -16 ) ( -32 -31 -16 ) __TB_empty [ -1 0 0 0 ] [ 0 -1 0 0 ] 0 1 1
( 32 32 48 ) ( 32 33 48 ) ( 33 32 48 ) __TB_empty [ 1 0 0 0 ] [ 0 -1 0 0 ] 0 1 1
( 32 32 16 ) ( 33 32 16 ) ( 32 32 17 ) __TB_empty [ -1 0 0 0 ] [ 0 0 -1 0 ] 0 1 1
( 32 32 16 ) ( 32 32 17 ) ( 32 33 16 ) __TB_empty [ 0 1 0 0 ] [ 0 0 -1 0 ] 0 1 1
}
}
{
"classname" "info_inicio"
"origin" "0 0 16"
}
)";
    std::string error;
    const auto m = map::read_map(text, &error);
    INFO(error);
    REQUIRE(m.has_value());
    REQUIRE(m->entities.size() == 2);
    const map::Brush& b = m->entities[0].brushes.at(0);
    REQUIRE(map::is_valid(b));
    const map::Bounds bb = map::bounds(b);
    // Editor: x -32..32, y -32..32, z -16..48 -> jogo: x -1..1, y -0,5..1,5, z -1..1.
    CHECK(near(bb.min, {-1, -0.5f, -1}));
    CHECK(near(bb.max, {1, 1.5f, 1}));
    CHECK(near(*m->entities[1].origin(), {0, 0.5f, 0}));
}

TEST_CASE("erros de leitura dizem a linha") {
    std::string error;
    CHECK_FALSE(map::read_map("{\n\"classname\" \"worldspawn\"\n{\n( 0 0 0 ) ( 1 0 0 )\n}\n}\n", &error));
    INFO(error);
    CHECK(error.find("linha 5") != std::string::npos);  // o terceiro ponto faltou: achou o '}'
    CHECK_FALSE(map::read_map("{\n\"classname\" \"worldspawn\"\n{\n( 0 0 0 ) ( 1 0 0 ) ( 2 0 0 ) x 0 0 0 1 1\n", &error));
    CHECK(error.find("linha 4") != std::string::npos);  // pontos alinhados
}

TEST_CASE("escrever e ler de volta da o mesmo mapa") {
    map::Map m = build_room_map();
    const std::string text = map::write_map(m, "teste");
    std::string error;
    const auto back = map::read_map(text, &error);
    INFO(error);
    REQUIRE(back.has_value());
    REQUIRE(back->entities.size() == m.entities.size());
    for (std::size_t e = 0; e < m.entities.size(); ++e) {
        const map::Entity& a = m.entities[e];
        const map::Entity& b = back->entities[e];
        CHECK(a.classname() == b.classname());
        REQUIRE(a.brushes.size() == b.brushes.size());
        if (auto o = a.origin()) CHECK(near(*o, *b.origin(), 1e-4f));
        for (std::size_t i = 0; i < a.brushes.size(); ++i) {
            REQUIRE(a.brushes[i].faces.size() == b.brushes[i].faces.size());
            for (std::size_t f = 0; f < a.brushes[i].faces.size(); ++f) {
                const map::Face& fa = a.brushes[i].faces[f];
                const map::Face& fb = b.brushes[i].faces[f];
                CHECK(near(fa.plane.normal, fb.plane.normal, 1e-4f));
                CHECK(fa.plane.dist == doctest::Approx(fb.plane.dist).epsilon(1e-4));
                CHECK(fa.material == fb.material);
                CHECK(near(fa.u.axis, fb.u.axis, 1e-4f));
                CHECK(fa.u.scale == doctest::Approx(fb.u.scale));
            }
        }
    }
    // E escrever de novo da o mesmo texto: o arquivo e estavel no git.
    CHECK(map::write_map(*back, "teste") == text);
}

TEST_CASE("o assets/maps/sala.map do repositorio e o que o gerador grava") {
    const std::string committed = read_text(RELATIVIDADE_ASSETS_DIR "/maps/sala.map");
    REQUIRE_FALSE(committed.empty());
    const std::string generated = map::write_map(build_room_map(), kRoomMapHeader);
    // Se falhar: rode `cmake --build build --target mapas` e faca o commit do arquivo.
    CHECK(committed == generated);
}

TEST_CASE("pecas ligadas: mudou a peca, mudam todas as copias") {
    map::Map m = flat_map();
    map::Entity piece = map::make_entity("func_grupo");
    piece.set("_peca", "bloco");
    piece.brushes.push_back(map::make_box({-0.5f, 0, -0.5f}, {0.5f, 1, 0.5f}, "pedra"));
    m.entities.push_back(piece);
    for (const auto& [x, cima] : {std::pair{5.0f, "chao"}, std::pair{-5.0f, "chao"}}) {
        map::Entity inst = map::make_entity("func_instancia");
        inst.set("peca", "bloco").set_origin({x, 0, 0}).set("cima", cima);
        m.entities.push_back(inst);
    }
    Room room = compile_or_fail(m);
    REQUIRE(room.solids.size() == 3);  // chao + duas copias
    CHECK(room.solids[1].bounds.max.y == doctest::Approx(1.0f));
    CHECK(room.solids[2].bounds.max.y == doctest::Approx(1.0f));

    // A peca cresce: as duas copias crescem.
    for (auto& e : m.entities)
        if (e.get("_peca") == "bloco") e.brushes[0] = map::make_box({-0.5f, 0, -0.5f}, {0.5f, 2, 0.5f}, "pedra");
    room = compile_or_fail(m);
    CHECK(room.solids[1].bounds.max.y == doctest::Approx(2.0f));
    CHECK(room.solids[2].bounds.max.y == doctest::Approx(2.0f));

    // Peca que nao existe: erro claro.
    m.entities.back().set("peca", "nao-existe");
    std::string error;
    CHECK_FALSE(compile_room(m, &error));
    CHECK(error.find("nao-existe") != std::string::npos);
}

TEST_CASE("a sala do gerador: quatro escadas, cinco copias da casa e o inicio") {
    const map::Map m = build_room_map();
    int instances = 0;
    for (const auto& e : m.entities) instances += e.classname() == "func_instancia";
    CHECK(instances == 5);

    const Room room = build_room();
    REQUIRE(room.stairs.size() == 4);
    // Mesmas escadas da sala antiga: superficies, eixo lateral e largura.
    CHECK(room.stairs[0].p == SurfaceId::Floor);
    CHECK(room.stairs[0].q == SurfaceId::West);
    CHECK(room.stairs[0].lateral == 2);
    CHECK(room.stairs[0].w0 == doctest::Approx(2.0f));
    CHECK(room.stairs[0].w1 == doctest::Approx(5.0f));
    CHECK(room.stairs[3].p == SurfaceId::North);
    CHECK(room.stairs[3].q == SurfaceId::Ceiling);
    CHECK(room.stairs[3].lateral == 0);
    CHECK(room.stairs[3].w0 == doctest::Approx(8.0f));
    CHECK(room.stairs[3].w1 == doctest::Approx(11.0f));
    CHECK(near(room.start.feet, {3, 0, 3.5f}));
    CHECK(room.start.surface == SurfaceId::Floor);
    CHECK(room.start.yaw == doctest::Approx(glm::half_pi<float>()));
    // O ultimo degrau de chao -> oeste encosta na parede oeste a 12 m de altura.
    bool top_step = false;
    for (const Solid& s : room.solids)
        top_step = top_step || (near(s.bounds.min, {-12, 0, 2}, 1e-3f) && near(s.bounds.max, {-11.625f, 12, 5}, 1e-3f));
    CHECK(top_step);
    // Porta e janelas nao colidem; o resto sim.
    int decor = 0;
    for (const Solid& s : room.solids) decor += !s.collide && s.visible;
    CHECK(decor == 12 * 5);
    CHECK(room.chunk_count >= 1);
}

TEST_CASE("malha da sala: so faces visiveis, triangulos em leque") {
    const Room room = build_room();
    const ModelData mesh = room_mesh(room, true);
    std::size_t faces = 0;
    for (const Solid& s : room.solids)
        if (s.visible)
            for (const auto& p : s.polygons) faces += p.size() >= 3 ? p.size() - 2 : 0;
    CHECK(mesh.triangle_count() == faces);
    CHECK(mesh.bounds_min.y == doctest::Approx(-1.0f));
    CHECK(mesh.bounds_max.y == doctest::Approx(25.0f));
}

TEST_CASE("raio acerta brush inclinado") {
    map::Map m = flat_map();
    m.world().brushes.push_back(map::ramp(map::Transform{}, 4.0f, 2.0f, 2.0f, "pedra"));
    const Room room = compile_or_fail(m);
    // De cima, em x = 2 a rampa esta a 1 m de altura.
    CHECK(ray_distance(room, {2, 5, 1}, {0, -1, 0}, 50.0f) == doctest::Approx(4.0f).epsilon(1e-3));
    // Ao lado da rampa, o raio vai ate o chao.
    CHECK(ray_distance(room, {2, 5, 3}, {0, -1, 0}, 50.0f) == doctest::Approx(5.0f).epsilon(1e-3));
    // Sobreposicao: acima da rampa nao encosta; dentro dela, sim.
    CHECK_FALSE(overlaps_any(room, {0.2f, 1.5f, 0.5f}, {0.6f, 3.0f, 1.0f}));
    CHECK(overlaps_any(room, {3.0f, 0.2f, 0.5f}, {3.5f, 1.0f, 1.0f}));
}

TEST_CASE("personagem sobe a rampa (casco convexo no Jolt)") {
    map::Map m = flat_map();
    // Rampa de 6 m que sobe 2 m, para -X (a frente do personagem com yaw 90 graus).
    map::Transform at = map::yaw_transform(glm::pi<float>());
    at.offset = {-1, 0, 1};
    m.world().brushes.push_back(map::ramp(at, 6.0f, 2.0f, 2.0f, "pedra"));
    m.world().brushes.push_back(map::make_box({-11, 0, -1}, {-7, 2, 1}, "pedra"));  // patamar
    const Room room = compile_or_fail(m);
    Player player(room);
    player.respawn();
    float highest = 0.0f;
    for (int i = 0; i < 360; ++i) {
        player.step(kPhysicsStep, {0.0f, 1.0f, false, false});
        highest = std::max(highest, player.feet().y);
    }
    CHECK(highest > 1.5f);
    CHECK(player.feet().x < -6.0f);
    CHECK(player.respawn_count() == 0);
}

TEST_CASE("colisao por pedacos: um corpo estatico por regiao do mapa") {
    map::Map m = flat_map();
    m.world().brushes.push_back(map::make_box({100, -1, 100}, {110, 0, 110}, "pedra"));
    const Room room = compile_or_fail(m);
    CHECK(room.chunk_count >= 2);
    Player player(room);
    CHECK(player.static_body_count() == room.chunk_count);
    // O personagem para em pe no chao distante tambem.
    SpawnPoint sp;
    sp.feet = {105, 1, 105};
    player.respawn(sp);
    for (int i = 0; i < 240; ++i) player.step(kPhysicsStep, {});
    CHECK(player.grounded());
    CHECK(player.feet().y == doctest::Approx(0.0f).epsilon(0.05));
}

TEST_CASE("volume de gravidade troca o cima ao entrar") {
    map::Map m = build_room_map();
    // Um volume perto do inicio, antes da escada: entrar nele vira a gravidade para a parede norte.
    map::Entity vol = map::make_entity("gravidade_volume");
    vol.set("cima", "norte");
    vol.brushes.push_back(map::make_box({0.5f, 0, 2}, {1.5f, 3, 5}, "ferramenta/gatilho"));
    m.entities.push_back(vol);
    const Room room = compile_or_fail(m);
    REQUIRE(room.volumes.size() == 1);
    CHECK(volume_at(room, {1, 1, 3}) == 0);
    CHECK(volume_at(room, {5, 1, 3}) == -1);
    Player player(room);
    player.respawn();  // (3, 0, 3,5) olhando para -X
    bool switched = false;
    for (int i = 0; i < 360 && !switched; ++i)
        if (auto sw = player.step(kPhysicsStep, {0.0f, 1.0f, false, false})) switched = sw->to == SurfaceId::North;
    CHECK(switched);
    CHECK(player.surface_id() == SurfaceId::North);

    // Com o modo que so avisa, o volume avisa uma vez.
    Player quiet(room);
    quiet.stair_mode = StairMode::Report;
    quiet.respawn();
    int reports = 0;
    for (int i = 0; i < 360; ++i) {
        quiet.step(kPhysicsStep, {0.0f, 1.0f, false, false});
        if (auto to = quiet.take_stair_crossing()) reports += *to == SurfaceId::North;
    }
    CHECK(reports == 1);
}

TEST_CASE("mapa sem info_inicio ou com chave errada da erro") {
    map::Map m;
    m.world().brushes.push_back(map::make_box({0, 0, 0}, {1, 1, 1}, "pedra"));
    std::string error;
    CHECK_FALSE(compile_room(m, &error));
    CHECK(error.find("info_inicio") != std::string::npos);
    map::Map bad = flat_map();
    map::Entity vol = map::make_entity("gravidade_volume");
    vol.set("cima", "lado");
    vol.brushes.push_back(map::make_box({0, 0, 0}, {1, 1, 1}, "ferramenta/gatilho"));
    bad.entities.push_back(vol);
    CHECK_FALSE(compile_room(bad, &error));
    CHECK(error.find("lado") != std::string::npos);
}
