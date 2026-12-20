#include "game/world.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace rel::game {

glm::vec3 hex_color(unsigned rgb) {
    return {static_cast<float>((rgb >> 16) & 0xff) / 255.0f, static_cast<float>((rgb >> 8) & 0xff) / 255.0f,
            static_cast<float>(rgb & 0xff) / 255.0f};
}

namespace {

constexpr int axis_of(glm::vec3 up) { return std::abs(up.x) > 0.5f ? 0 : std::abs(up.y) > 0.5f ? 1 : 2; }

const std::array<Surface, kSurfaceCount> kSurfaces = [] {
    std::array<Surface, kSurfaceCount> s{{
        {"Chão", {0, 1, 0}, 0.0f, {1, 0, 0}, {0, 0, 1}, hex_color(0xc4623f), "#c4623f", 0, 0},
        {"Parede oeste", {1, 0, 0}, -12.0f, {0, 1, 0}, {0, 0, 1}, hex_color(0x3f8f86), "#3f8f86", 0, 0},
        {"Parede norte", {0, 0, 1}, -12.0f, {1, 0, 0}, {0, 1, 0}, hex_color(0xd0a53e), "#d0a53e", 0, 0},
        {"Teto", {0, -1, 0}, -24.0f, {1, 0, 0}, {0, 0, 1}, hex_color(0x7a68a6), "#7a68a6", 0, 0},
    }};
    for (auto& g : s) {
        g.axis = axis_of(g.up);
        g.sign = g.up[g.axis];
    }
    return s;
}();

const glm::vec3 kStone = hex_color(0xcfc6b4);
const glm::vec3 kDark = hex_color(0x3a342b);
const glm::vec3 kRail = hex_color(0xb9ae99);

// Materiais da blocagem. "ferramenta/..." nunca aparece na malha.
constexpr const char* kMatStone = "pedra";
constexpr const char* kMatDark = "escuro";
constexpr const char* kMatRail = "corrimao";
constexpr const char* kMatBlock = "ferramenta/bloqueio";  // so colisao
constexpr const char* kMatTrigger = "ferramenta/gatilho";  // volumes (gravidade)

bool is_tool(const std::string& material) { return material.rfind("ferramenta/", 0) == 0; }

// Gerador pseudoaleatorio fixo: a sala sai igual em toda maquina e em todo teste.
struct Lcg {
    uint32_t state = 7;
    float next() {
        state = static_cast<uint32_t>((static_cast<uint64_t>(state) * 16807u) % 2147483647u);
        return static_cast<float>(state) / 2147483647.0f;
    }
};

constexpr const char* kSurfaceKeys[kSurfaceCount] = {"chao", "oeste", "norte", "teto"};

// Casa: corpo, laje do telhado, porta e quatro janelas. Em coordenadas locais da
// superficie (X = a, Y = altura, Z = b), centrada na origem. Porta e janelas sao
// enfeites (func_ilusao): aparecem e nao colidem.
void house(const map::Transform& at, float w, float d, float h, std::vector<map::Brush>& solid,
           std::vector<map::Brush>& decor) {
    auto local = [&](float a, float b, float h0, float h1, float sa, float sb, const char* mat,
                     std::vector<map::Brush>& to) {
        to.push_back(map::box(at, {a - sa / 2, h0, b - sb / 2}, {a + sa / 2, h1, b + sb / 2}, mat));
    };
    local(0, 0, 0, h, w, d, kMatStone, solid);
    local(0, 0, h, h + 0.3f, w + 0.5f, d + 0.5f, kMatStone, solid);
    local(0, d / 2 + 0.03f, 0, 1.9f, 0.9f, 0.06f, kMatDark, decor);  // porta
    for (float s : {-1.0f, 1.0f}) {                                   // janelas
        local(s * w / 4 + s * 0.2f, d / 2 + 0.03f, h * 0.55f, h * 0.55f + 0.8f, 0.6f, 0.06f, kMatDark, decor);
        local(s * (w / 2 + 0.03f), 0, h * 0.55f, h * 0.55f + 0.8f, 0.06f, 0.7f, kMatDark, decor);
    }
}

std::pair<float, float> range_on(SurfaceId g, float d0, float d1) {
    const Surface& s = surface(g);
    const float a = s.sign * (d0 + s.offset), b = s.sign * (d1 + s.offset);
    return {std::min(a, b), std::max(a, b)};
}

// Escada de 45 graus de p para q, montada com a API de montagem: a peca local
// (X ao longo, Y para cima, Z na largura) e girada para o cima de p.
void stair(map::Map& m, SurfaceId p, SurfaceId q, float w0, float w1) {
    const Surface& sp = surface(p);
    const Surface& sq = surface(q);
    const int lat = 3 - sp.axis - sq.axis;
    glm::vec3 side(0.0f);
    side[lat] = 1.0f;
    const glm::vec3 along = -sq.up;  // anda na direcao da superficie q
    map::Transform at;
    at.rotation = glm::mat3(along, sp.up, side);
    float z0 = w0;
    if (glm::determinant(at.rotation) < 0.0f) {  // giro de verdade, sem espelho
        at.rotation[2] = -side;
        z0 = w1;
    }
    // Origem: no plano de p, a kRoomSize do plano de q, na borda da largura.
    glm::vec3 origin = sp.up * sp.offset + sq.up * (sq.offset + kRoomSize);
    origin[lat] = z0;
    at.offset = origin;
    for (map::Brush& b : map::stairs(at, kStepsPerStair, kStepRun, kStepRun, w1 - w0, kMatStone))
        m.world().brushes.push_back(std::move(b));

    // O volume da troca: a regiao da escada entre as duas superficies.
    glm::vec3 mn(0.0f), mx(0.0f);
    const auto rp = range_on(p, 0.0f, kRoomSize), rq = range_on(q, 0.0f, kRoomSize);
    mn[sp.axis] = rp.first;
    mx[sp.axis] = rp.second;
    mn[sq.axis] = rq.first;
    mx[sq.axis] = rq.second;
    mn[lat] = w0;
    mx[lat] = w1;
    map::Entity e = map::make_entity("gravidade_escada");
    e.set("de", surface_key(p)).set("para", surface_key(q));
    e.brushes.push_back(map::make_box(mn, mx, kMatTrigger));
    m.entities.push_back(std::move(e));
}

void fill_solid(Solid& s) {
    s.polygons = map::face_polygons(s.brush);
    s.bounds = map::bounds(s.brush);
    s.is_box = map::axis_box(s.brush).has_value();
}

void assign_chunks(Room& room) {
    // Pedacos numa grade de kChunkSize metros, pelo centro de cada brush solido.
    std::vector<glm::ivec3> keys;
    room.bounds = {glm::vec3(std::numeric_limits<float>::max()), glm::vec3(std::numeric_limits<float>::lowest())};
    for (Solid& s : room.solids) {
        if (!s.collide) continue;
        room.bounds.min = glm::min(room.bounds.min, s.bounds.min);
        room.bounds.max = glm::max(room.bounds.max, s.bounds.max);
        const glm::ivec3 key(glm::floor((s.bounds.min + s.bounds.max) * 0.5f / kChunkSize));
        auto it = std::find(keys.begin(), keys.end(), key);
        if (it == keys.end()) {
            keys.push_back(key);
            it = keys.end() - 1;
        }
        s.chunk = static_cast<int>(it - keys.begin());
    }
    if (keys.empty()) room.bounds = {};
    room.chunk_count = static_cast<int>(keys.size());
}

}  // namespace

const Surface& surface(SurfaceId id) { return kSurfaces[static_cast<std::size_t>(id)]; }

glm::vec3 surface_point(SurfaceId id, float a, float h, float b) {
    const Surface& s = surface(id);
    return s.up * (s.offset + h) + s.t1 * a + s.t2 * b;
}

glm::mat3 surface_basis(SurfaceId id) {
    const Surface& s = surface(id);
    glm::mat3 m(s.t1, s.up, s.t2);
    if (glm::determinant(m) < 0.0f) m[0] = -s.t1;
    return m;
}

glm::quat rotation_between(const glm::vec3& from, const glm::vec3& to) {
    const float d = glm::dot(from, to);
    if (d < -0.999999f) {
        // Opostos: qualquer eixo perpendicular serve. Escolhemos um fixo.
        glm::vec3 axis = glm::cross(glm::vec3(1, 0, 0), from);
        if (glm::length(axis) < 1e-6f) axis = glm::cross(glm::vec3(0, 0, 1), from);
        return glm::angleAxis(glm::pi<float>(), glm::normalize(axis));
    }
    return glm::rotation(from, to);
}

const char* surface_key(SurfaceId id) { return kSurfaceKeys[static_cast<int>(id)]; }

std::optional<SurfaceId> surface_from_key(std::string_view key) {
    for (int i = 0; i < kSurfaceCount; ++i)
        if (key == kSurfaceKeys[i]) return static_cast<SurfaceId>(i);
    return std::nullopt;
}

glm::mat3 rotation_for_key(std::string_view key, bool* ok) {
    const auto id = surface_from_key(key);
    if (ok) *ok = id.has_value();
    return id ? surface_basis(*id) : glm::mat3(1.0f);
}

map::Transform surface_transform(SurfaceId id, float a, float h, float b) {
    map::Transform t;
    t.rotation = surface_basis(id);
    t.offset = surface_point(id, a, h, b);
    return t;
}

void Room::add_blocker(const Box& box) {
    Solid s;
    s.brush = map::make_box(box.min, box.max, kMatBlock);
    s.visible = false;
    fill_solid(s);
    solids.push_back(std::move(s));
    assign_chunks(*this);
}

map::Map build_room_map() {
    using S = SurfaceId;
    map::Map m;
    map::Entity& world = m.world();
    world.set("_unidades_por_metro", "32");
    world.set("_gerador", "build_room_map (src/game/world.cpp)");
    auto box = [&](glm::vec3 mn, glm::vec3 mx, const char* mat = kMatStone) {
        m.world().brushes.push_back(map::make_box(mn, mx, mat));
    };
    // Casca: chao, parede oeste, parede norte, teto (o leste e o sul ficam abertos).
    box({-13, -1, -13}, {13, 0, 13});
    box({-13, -1, -13}, {-12, 25, 13});
    box({-13, -1, -13}, {13, 25, -12});
    box({-13, 24, -13}, {13, 25, 13});
    // Guarda-corpos nas bordas abertas de cada superficie.
    box({11.6f, 0, -12}, {12, 1.4f, 12}, kMatRail);
    box({-12, 0, 11.6f}, {12, 1.4f, 12}, kMatRail);
    box({-12, 0, 11.6f}, {-10.6f, 24, 12}, kMatRail);
    box({11.6f, 0, -12}, {12, 24, -10.6f}, kMatRail);
    box({11.6f, 22.6f, -12}, {12, 24, 12}, kMatRail);
    box({-12, 22.6f, 11.6f}, {12, 24, 12}, kMatRail);
    // Escadas: chao -> oeste, chao -> norte, oeste -> teto, norte -> teto.
    stair(m, S::Floor, S::West, 2, 5);
    stair(m, S::Floor, S::North, 4, 7);
    stair(m, S::West, S::Ceiling, -6, -3);
    stair(m, S::North, S::Ceiling, 8, 11);

    // A peca "casa-3x3x3", definida uma vez em pe e copiada em tres superficies.
    {
        std::vector<map::Brush> solid, decor;
        house(map::Transform{}, 3, 3, 3, solid, decor);
        map::Entity body = map::make_entity("func_grupo");
        body.set("_peca", "casa-3x3x3");
        body.brushes = std::move(solid);
        map::Entity trim = map::make_entity("func_ilusao");
        trim.set("_peca", "casa-3x3x3");
        trim.brushes = std::move(decor);
        m.entities.push_back(std::move(body));
        m.entities.push_back(std::move(trim));
    }
    map::Entity decor = map::make_entity("func_ilusao");
    struct House {
        S g;
        float a, b, w, d, h;
    };
    const House houses[] = {
        {S::Floor, -6, 8.5f, 3, 3, 3.5f}, {S::Floor, -8, -7, 3, 4, 5},      {S::Floor, 9, -9, 3, 3, 3},
        {S::West, 6, -7, 3, 3, 3},        {S::West, 19, 6.5f, 4, 3, 3.5f},  {S::West, 20, -10, 3, 2.5f, 2.5f},
        {S::North, -6, 6, 3, 3, 3},       {S::North, -3, 18, 3, 3, 4},      {S::North, -9, 20, 2.5f, 3, 2.5f},
        {S::Ceiling, -6, 6, 3, 3, 3},     {S::Ceiling, 4.5f, 6.5f, 3, 3, 3}, {S::Ceiling, -9, -9.5f, 2.5f, 2.5f, 2.5f},
    };
    for (const House& h : houses) {
        if (h.w == 3 && h.d == 3 && h.h == 3) {
            map::Entity inst = map::make_entity("func_instancia");
            inst.set("peca", "casa-3x3x3").set_origin(surface_point(h.g, h.a, 0, h.b));
            inst.set("cima", surface_key(h.g)).set("angle", "0");
            m.entities.push_back(std::move(inst));
            continue;
        }
        house(surface_transform(h.g, h.a, 0, h.b), h.w, h.d, h.h, m.world().brushes, decor.brushes);
    }
    m.entities.push_back(std::move(decor));

    map::Entity start = map::make_entity("info_inicio");
    start.set_origin({3, 0, 3.5f}).set("cima", "chao").set("angle", "90");
    m.entities.push_back(std::move(start));
    return m;
}

std::optional<Room> compile_room(const map::Map& source, std::string* error) {
    const auto expanded = map::expand_instances(source, &rotation_for_key, error);
    if (!expanded) return std::nullopt;
    Room room;
    Lcg rng;
    bool has_start = false;
    auto fail = [&](const std::string& why) {
        if (error) *error = why;
        return std::nullopt;
    };
    for (const map::Entity& e : expanded->entities) {
        const std::string cls = e.classname();
        if (cls == "worldspawn" || cls == "func_ilusao" || cls == "func_grupo") {
            for (const map::Brush& b : e.brushes) {
                auto clean = map::cleaned(b);
                if (!clean) continue;  // brush sem volume: ignora, como o qbsp
                Solid s;
                s.brush = std::move(*clean);
                // So colide se for solido e tiver alguma face que nao seja gatilho.
                s.collide = cls != "func_ilusao" &&
                            std::any_of(s.brush.faces.begin(), s.brush.faces.end(),
                                        [](const map::Face& f) { return f.material != kMatTrigger; });
                s.visible = std::any_of(s.brush.faces.begin(), s.brush.faces.end(),
                                        [](const map::Face& f) { return !is_tool(f.material); });
                s.tint = 0.93f + rng.next() * 0.1f;
                fill_solid(s);
                room.solids.push_back(std::move(s));
            }
        } else if (cls == "gravidade_escada") {
            const auto p = surface_from_key(e.get("de")), q = surface_from_key(e.get("para"));
            if (!p || !q || *p == *q) return fail("gravidade_escada com \"de\"/\"para\" invalidos");
            if (surface(*p).axis == surface(*q).axis) return fail("gravidade_escada entre superficies paralelas");
            if (e.brushes.empty()) return fail("gravidade_escada sem brush");
            Stair st{*p, *q, 3 - surface(*p).axis - surface(*q).axis, 0, 0};
            const map::Bounds b = map::bounds(e.brushes.front());
            st.w0 = b.min[st.lateral];
            st.w1 = b.max[st.lateral];
            room.stairs.push_back(st);
        } else if (cls == "gravidade_volume") {
            const auto up = surface_from_key(e.get("cima"));
            if (!up) return fail("gravidade_volume com \"cima\" invalido: \"" + e.get("cima") + "\"");
            for (const map::Brush& b : e.brushes) {
                auto clean = map::cleaned(b);
                if (!clean) continue;
                room.volumes.push_back({*clean, map::bounds(*clean), *up});
            }
        } else if (cls == "info_inicio") {
            const auto up = surface_from_key(e.get("cima", "chao"));
            if (!up) return fail("info_inicio com \"cima\" invalido");
            room.start.feet = e.origin().value_or(glm::vec3(0.0f));
            room.start.surface = *up;
            room.start.yaw = glm::radians(std::strtof(e.get("angle", "0").c_str(), nullptr));
            has_start = true;
        }
        // Outras classes (luzes, notas do editor) ficam para as proximas fases.
    }
    if (!has_start) return fail("o mapa nao tem info_inicio");
    assign_chunks(room);
    return room;
}

Room build_room() {
    std::string error;
    auto room = compile_room(build_room_map(), &error);
    if (!room) {
        // O gerador e codigo nosso: se falhar, e um erro de programacao.
        std::fprintf(stderr, "build_room: %s\n", error.c_str());
        std::abort();
    }
    return std::move(*room);
}

float stair_progress(const Stair& stair, const glm::vec3& feet) {
    if (feet[stair.lateral] < stair.w0 - 0.4f || feet[stair.lateral] > stair.w1 + 0.4f) return -1.0f;
    const Surface& gp = surface(stair.p);
    const Surface& gq = surface(stair.q);
    const float dp = glm::dot(feet, gp.up) - gp.offset;
    const float dq = glm::dot(feet, gq.up) - gq.offset;
    if (dp < -0.5f || dq < -0.5f || dp + dq > kRoomSize + 3.0f) return -1.0f;
    return glm::clamp(dp / std::max(0.001f, dp + dq), 0.0f, 1.0f);
}

int volume_at(const Room& room, const glm::vec3& point) {
    for (std::size_t i = 0; i < room.volumes.size(); ++i)
        if (map::contains(room.volumes[i].brush, point)) return static_cast<int>(i);
    return -1;
}

ModelData room_mesh(const Room& room, bool color_by_gravity) {
    ModelData out;
    out.bounds_min = glm::vec3(std::numeric_limits<float>::max());
    out.bounds_max = glm::vec3(std::numeric_limits<float>::lowest());
    for (const Solid& s : room.solids) {
        if (!s.visible) continue;
        out.bounds_min = glm::min(out.bounds_min, s.bounds.min);
        out.bounds_max = glm::max(out.bounds_max, s.bounds.max);
        for (std::size_t fi = 0; fi < s.brush.faces.size(); ++fi) {
            const map::Face& f = s.brush.faces[fi];
            const auto& poly = s.polygons[fi];
            if (poly.size() < 3 || is_tool(f.material)) continue;
            const bool dark = f.material == kMatDark;
            glm::vec3 color = dark ? kDark : (f.material == kMatRail ? kRail : kStone) * s.tint;
            if (color_by_gravity && !dark) {
                for (int g = 0; g < kSurfaceCount; ++g) {
                    if (glm::dot(f.plane.normal, surface(g).up) > 0.9f) {
                        color = glm::mix(kStone, surface(g).color, 0.6f) * s.tint;
                        break;
                    }
                }
            }
            const auto base = static_cast<uint32_t>(out.vertices.size());
            for (const glm::vec3& v : poly) out.vertices.push_back({v, f.plane.normal, glm::vec4(color, 1.0f)});
            for (uint32_t k = 1; k + 1 < poly.size(); ++k) {
                out.indices.push_back(base);
                out.indices.push_back(base + k);
                out.indices.push_back(base + k + 1);
            }
        }
    }
    if (out.vertices.empty()) out.bounds_min = out.bounds_max = glm::vec3(0.0f);
    out.primitive_count = 1;
    return out;
}

float ray_distance(const Room& room, const glm::vec3& origin, const glm::vec3& dir, float max_distance) {
    float best = max_distance;
    for (const Solid& s : room.solids) {
        if (!s.collide) continue;
        float t0 = 0.0f, t1 = best;
        bool hit = true;
        for (const map::Face& f : s.brush.faces) {
            const float denom = glm::dot(f.plane.normal, dir);
            const float dist = f.plane.distance_to(origin);
            if (std::abs(denom) < 1e-9f) {
                if (dist > 0.0f) hit = false;
            } else {
                const float t = -dist / denom;
                if (denom < 0.0f) t0 = std::max(t0, t);  // entrando no brush
                else t1 = std::min(t1, t);               // saindo
            }
            if (!hit || t0 > t1) {
                hit = false;
                break;
            }
        }
        if (hit && t0 > 0.01f && t0 < best) best = t0;
    }
    return best;
}

bool overlaps_any(const Room& room, const glm::vec3& mn, const glm::vec3& mx) {
    constexpr float e = 1e-6f;
    for (const Solid& s : room.solids) {
        if (!s.collide) continue;
        const map::Bounds& b = s.bounds;
        if (!(mn.x < b.max.x - e && mx.x > b.min.x + e && mn.y < b.max.y - e && mx.y > b.min.y + e &&
              mn.z < b.max.z - e && mx.z > b.min.z + e))
            continue;
        if (s.is_box) return true;
        // Brush inclinado: separado se a caixa inteira estiver na frente de um plano dele.
        bool separated = false;
        for (const map::Face& f : s.brush.faces) {
            glm::vec3 nearest;
            for (int k = 0; k < 3; ++k) nearest[k] = f.plane.normal[k] > 0.0f ? mn[k] : mx[k];
            if (f.plane.distance_to(nearest) >= -e) {
                separated = true;
                break;
            }
        }
        if (!separated) return true;
    }
    return false;
}

glm::mat4 placement(const ModelData& model, SurfaceId id, float a, float b, float size, float yaw, bool by_height) {
    const glm::vec3 sz = model.bounds_max - model.bounds_min;
    const float s = size / (by_height ? sz.y : std::max(sz.x, sz.z));
    // Centro da base do modelo na origem, escala, giro sobre o "cima", base da superficie, posicao.
    const glm::vec3 base(model.bounds_min.x + sz.x / 2, model.bounds_min.y, model.bounds_min.z + sz.z / 2);
    glm::mat4 m = glm::translate(glm::mat4(1.0f), surface_point(id, a, 0.0f, b));
    m *= glm::mat4(surface_basis(id));
    m = glm::rotate(m, yaw, glm::vec3(0, 1, 0));
    m = glm::scale(m, glm::vec3(s));
    m = glm::translate(m, -base);
    return m;
}

Box transformed_bounds(const ModelData& model, const glm::mat4& transform) {
    Box b;
    b.min = glm::vec3(std::numeric_limits<float>::max());
    b.max = glm::vec3(std::numeric_limits<float>::lowest());
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 corner((i & 1) ? model.bounds_max.x : model.bounds_min.x,
                               (i & 2) ? model.bounds_max.y : model.bounds_min.y,
                               (i & 4) ? model.bounds_max.z : model.bounds_min.z);
        const glm::vec3 p = glm::vec3(transform * glm::vec4(corner, 1.0f));
        b.min = glm::min(b.min, p);
        b.max = glm::max(b.max, p);
    }
    return b;
}

ModelData unit_cube() {
    Room r;
    Solid s;
    s.brush = map::make_box(glm::vec3(-0.5f), glm::vec3(0.5f), kMatStone);
    fill_solid(s);
    r.solids.push_back(std::move(s));
    ModelData m = room_mesh(r, false);
    for (auto& v : m.vertices) v.color = glm::vec4(1.0f);
    return m;
}

std::vector<HeroPart> hero_parts(float swing) {
    const glm::vec4 body(hex_color(0xece6d8), 1.0f), dark(hex_color(0x3a342b), 1.0f), accent(hex_color(0xc4532f), 1.0f);
    auto part = [](glm::vec3 pos, glm::vec3 size, const glm::vec4& color, float rot_x = 0.0f,
                   glm::vec3 pivot = glm::vec3(0.0f)) {
        // Gira em torno do pivo (quadril ou ombro) antes de posicionar a caixa.
        glm::mat4 m = glm::translate(glm::mat4(1.0f), pivot);
        m = glm::rotate(m, rot_x, glm::vec3(1, 0, 0));
        m = glm::translate(m, pos - pivot);
        m = glm::scale(m, size);
        return HeroPart{m, color};
    };
    return {
        part({-0.12f, 0.4f, 0}, {0.18f, 0.8f, 0.2f}, dark, swing, {-0.12f, 0.8f, 0}),   // perna esquerda
        part({0.12f, 0.4f, 0}, {0.18f, 0.8f, 0.2f}, dark, -swing, {0.12f, 0.8f, 0}),    // perna direita
        part({0, 1.12f, 0}, {0.5f, 0.62f, 0.3f}, body),                                  // tronco
        part({0, 1.38f, 0}, {0.52f, 0.12f, 0.32f}, accent),                              // faixa
        part({0, 1.62f, 0}, {0.32f, 0.32f, 0.32f}, body),                                // cabeca
        part({0, 1.62f, -0.2f}, {0.1f, 0.06f, 0.12f}, dark),                             // nariz: para onde olha
        part({-0.33f, 1.12f, 0}, {0.14f, 0.58f, 0.16f}, body, -swing * 0.8f, {-0.33f, 1.4f, 0}),
        part({0.33f, 1.12f, 0}, {0.14f, 0.58f, 0.16f}, body, swing * 0.8f, {0.33f, 1.4f, 0}),
    };
}

}  // namespace rel::game
