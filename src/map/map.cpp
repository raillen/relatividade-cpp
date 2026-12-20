#include "map/map.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace rel::map {

std::string Entity::get(std::string_view key, std::string_view fallback) const {
    for (const auto& [k, v] : keys)
        if (k == key) return v;
    return std::string(fallback);
}

bool Entity::has(std::string_view key) const {
    for (const auto& kv : keys)
        if (kv.first == key) return true;
    return false;
}

Entity& Entity::set(std::string_view key, std::string_view value) {
    for (auto& [k, v] : keys) {
        if (k == key) {
            v = std::string(value);
            return *this;
        }
    }
    keys.emplace_back(std::string(key), std::string(value));
    return *this;
}

std::optional<glm::vec3> Entity::origin() const {
    if (!has("origin")) return std::nullopt;
    return parse_vec(get("origin"));
}

Entity& Entity::set_origin(const glm::vec3& p) { return set("origin", format_vec(p)); }

Entity make_entity(std::string_view classname) {
    Entity e;
    e.set("classname", classname);
    return e;
}

Entity& Map::world() {
    for (Entity& e : entities)
        if (e.classname() == "worldspawn") return e;
    entities.insert(entities.begin(), make_entity("worldspawn"));
    return entities.front();
}

const Entity* Map::find(std::string_view classname) const {
    for (const Entity& e : entities)
        if (e.classname() == classname) return &e;
    return nullptr;
}

std::vector<const Entity*> Map::piece(std::string_view name) const {
    std::vector<const Entity*> out;
    for (const Entity& e : entities)
        if (e.has("_peca") && e.get("_peca") == name) out.push_back(&e);
    return out;
}

std::string format_number(double v) {
    if (std::abs(v) < 5e-4) v = 0.0;
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.3f", v);
    std::string s = buf;
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    if (s == "-0") s = "0";
    return s;
}

std::string format_vec(const glm::vec3& v) {
    return format_number(v.x) + " " + format_number(v.y) + " " + format_number(v.z);
}

std::optional<glm::vec3> parse_vec(std::string_view text) {
    const std::string s(text);
    const char* p = s.c_str();
    glm::vec3 out(0.0f);
    for (int k = 0; k < 3; ++k) {
        char* end = nullptr;
        out[k] = std::strtof(p, &end);
        if (end == p) return std::nullopt;
        p = end;
    }
    return out;
}

std::optional<Map> expand_instances(const Map& map, RotationFor rotation_of, std::string* error) {
    Map out;
    // Primeiro tudo que nao e peca nem instancia, na ordem.
    for (const Entity& e : map.entities) {
        if (e.has("_peca") || e.classname() == "func_instancia") continue;
        out.entities.push_back(e);
    }
    Entity& world = out.world();
    for (const Entity& inst : map.entities) {
        if (inst.classname() != "func_instancia") continue;
        const std::string name = inst.get("peca");
        const auto parts = map.piece(name);
        if (parts.empty()) {
            if (error) *error = "func_instancia aponta para a peca \"" + name + "\", que nao existe";
            return std::nullopt;
        }
        bool ok = true;
        const glm::mat3 up_rotation = rotation_of(inst.get("cima", "chao"), &ok);
        if (!ok) {
            if (error) *error = "func_instancia com cima desconhecido: \"" + inst.get("cima") + "\"";
            return std::nullopt;
        }
        const float angle = std::strtof(inst.get("angle", "0").c_str(), nullptr);
        Transform place;
        place.rotation = up_rotation;
        place.offset = inst.origin().value_or(glm::vec3(0.0f));
        const Transform t = yaw_transform(glm::radians(angle)).then(place);
        for (const Entity* part : parts) {
            if (part->classname() == "func_grupo") {
                for (const Brush& b : part->brushes) world.brushes.push_back(transformed(b, t));
                continue;
            }
            Entity copy;
            for (const auto& [k, v] : part->keys)
                if (k != "_peca") copy.keys.emplace_back(k, v);
            if (auto o = part->origin()) copy.set_origin(t.point(*o));
            for (const Brush& b : part->brushes) copy.brushes.push_back(transformed(b, t));
            copy.set("_de_peca", name);
            out.entities.push_back(std::move(copy));
        }
    }
    return out;
}

Brush box(const Transform& at, const glm::vec3& mn, const glm::vec3& mx, const std::string& material) {
    return transformed(make_box(glm::min(mn, mx), glm::max(mn, mx), material), at);
}

Brush ramp(const Transform& at, float run, float rise, float width, const std::string& material) {
    const std::vector<glm::vec3> pts{{0, 0, 0}, {run, 0, 0}, {run, rise, 0}, {0, 0, width}, {run, 0, width},
                                     {run, rise, width}};
    const std::vector<glm::vec3> normals{
        {0, -1, 0},          // chao
        {1, 0, 0},           // parede alta
        {0, 0, -1},          // lado
        {0, 0, 1},           // outro lado
        {-rise, run, 0},     // a rampa
    };
    return transformed(make_hull(pts, normals, material), at);
}

std::vector<Brush> stairs(const Transform& at, int steps, float run, float rise, float width,
                          const std::string& material) {
    std::vector<Brush> out;
    for (int i = 0; i < steps; ++i) {
        const float x0 = run * static_cast<float>(i), x1 = run * static_cast<float>(i + 1);
        out.push_back(box(at, {x0, 0, 0}, {x1, rise * static_cast<float>(i + 1), width}, material));
    }
    return out;
}

std::vector<Brush> hollow_slab(const Transform& at, const glm::vec3& mn, const glm::vec3& mx,
                               const glm::vec2& hole_mn, const glm::vec2& hole_mx, const std::string& material) {
    const Brush slab = make_box(glm::min(mn, mx), glm::max(mn, mx), material);
    const float lo = std::min(mn.y, mx.y) - 1.0f, hi = std::max(mn.y, mx.y) + 1.0f;
    const Brush hole = make_box({hole_mn.x, lo, hole_mn.y}, {hole_mx.x, hi, hole_mx.y}, material);
    std::vector<Brush> out;
    for (Brush& piece : subtract(slab, hole)) out.push_back(transformed(piece, at));
    return out;
}

}  // namespace rel::map
