#include "map/brush.h"

#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace rel::map {

namespace {

using dvec3 = glm::dvec3;

// Tamanho do poligono inicial de cada plano, antes do corte pelos outros: maior
// que qualquer mapa (o open bairro tem cerca de 120 m).
constexpr double kHuge = 8192.0;
constexpr double kClipEps = 1e-6;
constexpr float kMergeEps = 1e-4f;

// Corta o poligono pelo plano e fica com a parte de tras (dentro do brush).
std::vector<dvec3> clip_back(const std::vector<dvec3>& poly, const dvec3& n, double d) {
    std::vector<dvec3> out;
    if (poly.empty()) return out;
    out.reserve(poly.size() + 1);
    for (std::size_t i = 0; i < poly.size(); ++i) {
        const dvec3& a = poly[i];
        const dvec3& b = poly[(i + 1) % poly.size()];
        const double da = glm::dot(n, a) - d, db = glm::dot(n, b) - d;
        if (da <= kClipEps) out.push_back(a);
        if ((da < -kClipEps && db > kClipEps) || (da > kClipEps && db < -kClipEps)) {
            const double t = da / (da - db);
            out.push_back(a + (b - a) * t);
        }
    }
    return out;
}

// Dois eixos perpendiculares a n, com cross(t1, t2) == n.
void tangents(const dvec3& n, dvec3& t1, dvec3& t2) {
    const dvec3 ref = std::abs(n.y) < 0.9 ? dvec3(0, 1, 0) : dvec3(1, 0, 0);
    t1 = glm::normalize(glm::cross(ref, n));
    t2 = glm::cross(n, t1);
}

std::vector<glm::vec3> polygon_of(const Brush& brush, std::size_t index) {
    const Face& f = brush.faces[index];
    const dvec3 n = glm::normalize(dvec3(f.plane.normal));
    const dvec3 c = n * static_cast<double>(f.plane.dist);
    dvec3 t1, t2;
    tangents(n, t1, t2);
    // Anti-horario visto de fora (de +n): t1, t2 com cross(t1, t2) = n.
    std::vector<dvec3> poly{c - t1 * kHuge - t2 * kHuge, c + t1 * kHuge - t2 * kHuge, c + t1 * kHuge + t2 * kHuge,
                            c - t1 * kHuge + t2 * kHuge};
    for (std::size_t j = 0; j < brush.faces.size() && !poly.empty(); ++j) {
        if (j == index) continue;
        const Plane& p = brush.faces[j].plane;
        const dvec3 pn(p.normal);
        // Plano igual ao desta face: so o primeiro dos repetidos fica com o poligono.
        if (glm::dot(pn, n) > 1.0 - 1e-9 && std::abs(static_cast<double>(p.dist) - f.plane.dist) < 1e-6) {
            if (j < index) poly.clear();
            continue;
        }
        poly = clip_back(poly, pn, static_cast<double>(p.dist));
    }
    // Junta vertices quase iguais e descarta poligonos sem area.
    std::vector<glm::vec3> out;
    for (const dvec3& v : poly) {
        const glm::vec3 fv(v);
        if (!out.empty() && glm::length(out.back() - fv) < kMergeEps) continue;
        out.push_back(fv);
    }
    while (out.size() > 1 && glm::length(out.front() - out.back()) < kMergeEps) out.pop_back();
    if (out.size() < 3) return {};
    double area = 0.0;
    for (std::size_t i = 1; i + 1 < out.size(); ++i)
        area += glm::length(glm::cross(dvec3(out[i] - out[0]), dvec3(out[i + 1] - out[0])));
    if (area < 1e-8) return {};
    return out;
}

}  // namespace

glm::vec2 Face::uv(const glm::vec3& p) const {
    return {glm::dot(p, u.axis) / u.scale + u.offset, glm::dot(p, v.axis) / v.scale + v.offset};
}

void default_tex_axes(const glm::vec3& normal, TexAxis& u, TexAxis& v) {
    const glm::vec3 a = glm::abs(normal);
    if (a.y >= a.x && a.y >= a.z) {
        u.axis = {1, 0, 0};
        v.axis = {0, 0, -1};
    } else if (a.x >= a.z) {
        u.axis = {0, 0, -1};
        v.axis = {0, -1, 0};
    } else {
        u.axis = {1, 0, 0};
        v.axis = {0, -1, 0};
    }
    u.offset = v.offset = 0.0f;
    u.scale = v.scale = 1.0f;
}

Face make_face(const Plane& plane, const std::string& material) {
    Face f;
    f.plane = plane;
    f.material = material;
    default_tex_axes(plane.normal, f.u, f.v);
    return f;
}

Brush make_box(const glm::vec3& mn, const glm::vec3& mx, const std::string& material) {
    Brush b;
    for (int k = 0; k < 3; ++k) {
        glm::vec3 n(0.0f);
        n[k] = 1.0f;
        b.faces.push_back(make_face({n, mx[k]}, material));
        b.faces.push_back(make_face({-n, -mn[k]}, material));
    }
    return b;
}

Brush make_hull(const std::vector<glm::vec3>& points, const std::vector<glm::vec3>& normals,
                const std::string& material) {
    Brush b;
    for (const glm::vec3& raw : normals) {
        const glm::vec3 n = glm::normalize(raw);
        float d = -std::numeric_limits<float>::max();
        for (const glm::vec3& p : points) d = std::max(d, glm::dot(n, p));
        b.faces.push_back(make_face({n, d}, material));
    }
    return b;
}

std::vector<std::vector<glm::vec3>> face_polygons(const Brush& brush) {
    std::vector<std::vector<glm::vec3>> out;
    out.reserve(brush.faces.size());
    for (std::size_t i = 0; i < brush.faces.size(); ++i) out.push_back(polygon_of(brush, i));
    return out;
}

bool is_valid(const Brush& brush) {
    int faces = 0;
    for (const auto& poly : face_polygons(brush))
        if (!poly.empty()) ++faces;
    return faces >= 4 && volume(brush) > 1e-6f;
}

std::optional<Brush> cleaned(const Brush& brush) {
    const auto polys = face_polygons(brush);
    Brush out;
    for (std::size_t i = 0; i < brush.faces.size(); ++i)
        if (!polys[i].empty()) out.faces.push_back(brush.faces[i]);
    if (!is_valid(out)) return std::nullopt;
    return out;
}

bool contains(const Brush& brush, const glm::vec3& p, float eps) {
    for (const Face& f : brush.faces)
        if (f.plane.distance_to(p) > eps) return false;
    return !brush.faces.empty();
}

std::vector<glm::vec3> vertices(const Brush& brush) {
    std::vector<glm::vec3> out;
    for (const auto& poly : face_polygons(brush)) {
        for (const glm::vec3& v : poly) {
            const bool seen = std::any_of(out.begin(), out.end(),
                                          [&](const glm::vec3& o) { return glm::length(o - v) < 1e-3f; });
            if (!seen) out.push_back(v);
        }
    }
    return out;
}

Bounds bounds(const Brush& brush) {
    Bounds b{glm::vec3(std::numeric_limits<float>::max()), glm::vec3(std::numeric_limits<float>::lowest())};
    for (const auto& poly : face_polygons(brush)) {
        for (const glm::vec3& v : poly) {
            b.min = glm::min(b.min, v);
            b.max = glm::max(b.max, v);
        }
    }
    if (b.min.x > b.max.x) b.min = b.max = glm::vec3(0.0f);
    return b;
}

std::optional<Bounds> axis_box(const Brush& brush) {
    if (brush.faces.size() != 6) return std::nullopt;
    bool seen[6] = {};
    for (const Face& f : brush.faces) {
        const glm::vec3& n = f.plane.normal;
        int axis = -1;
        for (int k = 0; k < 3; ++k)
            if (std::abs(n[k]) > 1.0f - 1e-5f) axis = k;
        if (axis < 0) return std::nullopt;
        const int slot = axis * 2 + (n[axis] > 0.0f ? 0 : 1);
        if (seen[slot]) return std::nullopt;
        seen[slot] = true;
    }
    const Bounds b = bounds(brush);
    for (int k = 0; k < 3; ++k)
        if (b.max[k] - b.min[k] <= 0.0f) return std::nullopt;
    return b;
}

float volume(const Brush& brush) {
    // Divergencia: soma de (ponto da face . normal) * area / 3.
    double vol = 0.0;
    const auto polys = face_polygons(brush);
    for (std::size_t i = 0; i < polys.size(); ++i) {
        const auto& poly = polys[i];
        if (poly.size() < 3) continue;
        for (std::size_t k = 1; k + 1 < poly.size(); ++k) {
            const dvec3 a(poly[0]), b(poly[k]), c(poly[k + 1]);
            vol += glm::dot(a, glm::cross(b, c)) / 6.0;
        }
    }
    return static_cast<float>(std::abs(vol));
}

Transform Transform::then(const Transform& outer) const {
    return {outer.rotation * rotation, outer.rotation * offset + outer.offset};
}

Transform yaw_transform(float radians) {
    Transform t;
    t.rotation = glm::mat3(glm::rotate(glm::mat4(1.0f), radians, glm::vec3(0, 1, 0)));
    return t;
}

Plane transformed(const Plane& plane, const Transform& t) {
    Plane p;
    p.normal = glm::normalize(t.direction(plane.normal));
    p.dist = plane.dist + glm::dot(p.normal, t.offset);
    return p;
}

Brush transformed(const Brush& brush, const Transform& t) {
    Brush out = brush;
    for (Face& f : out.faces) {
        f.plane = transformed(f.plane, t);
        // A textura acompanha o brush: o mesmo ponto do brush mantem a mesma coordenada.
        for (TexAxis* ax : {&f.u, &f.v}) {
            ax->axis = t.direction(ax->axis);
            ax->offset -= glm::dot(ax->axis, t.offset) / ax->scale;
        }
    }
    return out;
}

std::vector<Brush> subtract(const Brush& a, const Brush& b) {
    // Teste rapido: caixas que nao se encostam.
    const Bounds ba = bounds(a), bb = bounds(b);
    for (int k = 0; k < 3; ++k)
        if (ba.max[k] <= bb.min[k] + 1e-5f || bb.max[k] <= ba.min[k] + 1e-5f) return {a};

    std::vector<Brush> out;
    Brush rest = a;  // o que ainda pode estar dentro de b
    for (const Face& cut : b.faces) {
        // Parte do resto na frente deste plano de b: fica fora de b.
        Brush front = rest;
        Face outside = cut;
        outside.plane = cut.plane.flipped();
        front.faces.push_back(outside);
        if (auto c = cleaned(front)) out.push_back(std::move(*c));
        // O resto continua atras do plano.
        rest.faces.push_back(cut);
        auto c = cleaned(rest);
        if (!c) return out;  // nada mais de a dentro de b
        rest = std::move(*c);
    }
    // `rest` agora e a parte de a dentro de b: descartada.
    if (out.empty()) return {};
    return out;
}

std::vector<Brush> subtract_all(const std::vector<Brush>& list, const Brush& b) {
    std::vector<Brush> out;
    for (const Brush& x : list)
        for (Brush& piece : subtract(x, b)) out.push_back(std::move(piece));
    return out;
}

}  // namespace rel::map
