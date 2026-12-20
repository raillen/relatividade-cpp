#include "game/world.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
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

// Gerador pseudoaleatorio fixo: a sala sai igual em toda maquina e em todo teste.
struct Lcg {
    uint32_t state = 7;
    float next() {
        state = static_cast<uint32_t>((static_cast<uint64_t>(state) * 16807u) % 2147483647u);
        return static_cast<float>(state) / 2147483647.0f;
    }
};

struct RoomBuilder {
    Room room;
    Lcg rng;

    void box(glm::vec3 mn, glm::vec3 mx, BoxKind kind = BoxKind::Stone, bool collide = true) {
        const glm::vec3 size = mx - mn;
        if (size.x <= 0 || size.y <= 0 || size.z <= 0) return;
        Box b;
        b.min = mn;
        b.max = mx;
        b.kind = kind;
        b.collide = collide;
        b.tint = 0.93f + rng.next() * 0.1f;
        room.boxes.push_back(b);
    }

    // Caixa no referencial de uma superficie: a ao longo de t1, b ao longo de t2, h0..h1 acima do plano.
    void surf_box(SurfaceId g, float a, float b, float h0, float h1, float sa, float sb,
                  BoxKind kind = BoxKind::Stone, bool collide = true) {
        const glm::vec3 p0 = surface_point(g, a - sa / 2, h0, b - sb / 2);
        const glm::vec3 p1 = surface_point(g, a + sa / 2, h1, b + sb / 2);
        box(glm::min(p0, p1), glm::max(p0, p1), kind, collide);
    }

    void house(SurfaceId g, float a, float b, float w, float d, float h) {
        surf_box(g, a, b, 0, h, w, d);
        surf_box(g, a, b, h, h + 0.3f, w + 0.5f, d + 0.5f);
        surf_box(g, a, b + d / 2 + 0.03f, 0, 1.9f, 0.9f, 0.06f, BoxKind::Dark, false);  // porta
        for (float s : {-1.0f, 1.0f}) {  // janelas
            surf_box(g, a + s * w / 4 + s * 0.2f, b + d / 2 + 0.03f, h * 0.55f, h * 0.55f + 0.8f, 0.6f, 0.06f,
                     BoxKind::Dark, false);
            surf_box(g, a + s * (w / 2 + 0.03f), b, h * 0.55f, h * 0.55f + 0.8f, 0.06f, 0.7f, BoxKind::Dark, false);
        }
    }

    static std::pair<float, float> range_on(SurfaceId g, float d0, float d1) {
        const Surface& s = surface(g);
        const float a = s.sign * (d0 + s.offset), b = s.sign * (d1 + s.offset);
        return {std::min(a, b), std::max(a, b)};
    }

    void stair(SurfaceId p, SurfaceId q, float w0, float w1) {
        const Surface& sp = surface(p);
        const Surface& sq = surface(q);
        const int lat = 3 - sp.axis - sq.axis;
        for (int i = 0; i < kStepsPerStair; ++i) {
            glm::vec3 mn(0.0f), mx(0.0f);
            const auto rq = range_on(q, kRoomSize - kStepRun * static_cast<float>(i + 1),
                                     kRoomSize - kStepRun * static_cast<float>(i));
            const auto rp = range_on(p, 0.0f, kStepRun * static_cast<float>(i + 1));
            mn[sq.axis] = rq.first;
            mx[sq.axis] = rq.second;
            mn[sp.axis] = rp.first;
            mx[sp.axis] = rp.second;
            mn[lat] = w0;
            mx[lat] = w1;
            box(mn, mx);
        }
        room.stairs.push_back({p, q, lat, w0, w1});
    }
};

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

Room build_room() {
    RoomBuilder r;
    using S = SurfaceId;
    // Casca: chao, parede oeste, parede norte, teto (o leste e o sul ficam abertos).
    r.box({-13, -1, -13}, {13, 0, 13});
    r.box({-13, -1, -13}, {-12, 25, 13});
    r.box({-13, -1, -13}, {13, 25, -12});
    r.box({-13, 24, -13}, {13, 25, 13});
    // Guarda-corpos nas bordas abertas de cada superficie.
    r.box({11.6f, 0, -12}, {12, 1.4f, 12}, BoxKind::Rail);
    r.box({-12, 0, 11.6f}, {12, 1.4f, 12}, BoxKind::Rail);
    r.box({-12, 0, 11.6f}, {-10.6f, 24, 12}, BoxKind::Rail);
    r.box({11.6f, 0, -12}, {12, 24, -10.6f}, BoxKind::Rail);
    r.box({11.6f, 22.6f, -12}, {12, 24, 12}, BoxKind::Rail);
    r.box({-12, 22.6f, 11.6f}, {12, 24, 12}, BoxKind::Rail);
    // Escadas: chao -> oeste, chao -> norte, oeste -> teto, norte -> teto.
    r.stair(S::Floor, S::West, 2, 5);
    r.stair(S::Floor, S::North, 4, 7);
    r.stair(S::West, S::Ceiling, -6, -3);
    r.stair(S::North, S::Ceiling, 8, 11);
    // Casas em cada superficie.
    r.house(S::Floor, -6, 8.5f, 3, 3, 3.5f);
    r.house(S::Floor, -8, -7, 3, 4, 5);
    r.house(S::Floor, 9, -9, 3, 3, 3);
    r.house(S::West, 6, -7, 3, 3, 3);
    r.house(S::West, 19, 6.5f, 4, 3, 3.5f);
    r.house(S::West, 20, -10, 3, 2.5f, 2.5f);
    r.house(S::North, -6, 6, 3, 3, 3);
    r.house(S::North, -3, 18, 3, 3, 4);
    r.house(S::North, -9, 20, 2.5f, 3, 2.5f);
    r.house(S::Ceiling, -6, 6, 3, 3, 3);
    r.house(S::Ceiling, 4.5f, 6.5f, 3, 3, 3);
    r.house(S::Ceiling, -9, -9.5f, 2.5f, 2.5f, 2.5f);
    return std::move(r.room);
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

ModelData room_mesh(const Room& room, bool color_by_gravity) {
    ModelData out;
    out.bounds_min = glm::vec3(std::numeric_limits<float>::max());
    out.bounds_max = glm::vec3(std::numeric_limits<float>::lowest());
    // Seis faces: normal e os dois eixos do plano da face.
    struct Face {
        glm::vec3 n, u, v;
    };
    const Face faces[6] = {
        {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}},  {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
        {{0, 1, 0}, {0, 0, 1}, {1, 0, 0}},  {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},
        {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  {{0, 0, -1}, {0, 1, 0}, {1, 0, 0}},
    };
    for (const Box& b : room.boxes) {
        if (!b.visible) continue;
        const glm::vec3 c = (b.min + b.max) * 0.5f, h = (b.max - b.min) * 0.5f;
        out.bounds_min = glm::min(out.bounds_min, b.min);
        out.bounds_max = glm::max(out.bounds_max, b.max);
        for (const Face& f : faces) {
            glm::vec3 color = b.kind == BoxKind::Dark ? kDark : (b.kind == BoxKind::Rail ? kRail : kStone) * b.tint;
            if (color_by_gravity && b.kind != BoxKind::Dark) {
                for (int g = 0; g < kSurfaceCount; ++g) {
                    if (glm::dot(f.n, surface(g).up) > 0.9f) {
                        color = glm::mix(kStone, surface(g).color, 0.6f) * b.tint;
                        break;
                    }
                }
            }
            const auto base = static_cast<uint32_t>(out.vertices.size());
            const glm::vec3 fc = c + f.n * h;
            const glm::vec3 du = f.u * h, dv = f.v * h;
            for (const glm::vec2 k : {glm::vec2(-1, -1), glm::vec2(1, -1), glm::vec2(1, 1), glm::vec2(-1, 1)})
                out.vertices.push_back({fc + du * k.x + dv * k.y, f.n, glm::vec4(color, 1.0f)});
            for (uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u}) out.indices.push_back(base + i);
        }
    }
    out.primitive_count = 1;
    return out;
}

float ray_distance(const Room& room, const glm::vec3& origin, const glm::vec3& dir, float max_distance) {
    float best = max_distance;
    for (const Box& b : room.boxes) {
        if (!b.collide) continue;
        float t0 = 0.0f, t1 = best;
        bool hit = true;
        for (int k = 0; k < 3 && hit; ++k) {
            if (std::abs(dir[k]) < 1e-9f) {
                if (origin[k] < b.min[k] || origin[k] > b.max[k]) hit = false;
                continue;
            }
            float a = (b.min[k] - origin[k]) / dir[k], c = (b.max[k] - origin[k]) / dir[k];
            if (a > c) std::swap(a, c);
            t0 = std::max(t0, a);
            t1 = std::min(t1, c);
            if (t0 > t1) hit = false;
        }
        if (hit && t0 > 0.01f && t0 < best) best = t0;
    }
    return best;
}

bool overlaps_any(const Room& room, const glm::vec3& mn, const glm::vec3& mx) {
    constexpr float e = 1e-6f;
    for (const Box& b : room.boxes) {
        if (!b.collide) continue;
        if (mn.x < b.max.x - e && mx.x > b.min.x + e && mn.y < b.max.y - e && mx.y > b.min.y + e &&
            mn.z < b.max.z - e && mx.z > b.min.z + e)
            return true;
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
    b.visible = false;
    return b;
}

ModelData unit_cube() {
    Room r;
    Box b;
    b.min = glm::vec3(-0.5f);
    b.max = glm::vec3(0.5f);
    r.boxes.push_back(b);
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
