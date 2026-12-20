#include "map/map_file.h"

#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>

namespace rel::map {

glm::vec3 to_editor(const glm::vec3& g) { return glm::vec3(g.x, -g.z, g.y) * kUnitsPerMeter; }
glm::vec3 from_editor(const glm::vec3& e) { return glm::vec3(e.x, e.z, -e.y) / kUnitsPerMeter; }

namespace {

glm::vec3 axis_to_editor(const glm::vec3& g) { return {g.x, -g.z, g.y}; }
glm::vec3 axis_from_editor(const glm::vec3& e) { return {e.x, e.z, -e.y}; }

constexpr float kOffsetPixels = 128.0f;  // offset no arquivo em pixels da textura nominal

void write_face(std::string& out, const Face& f, const std::vector<glm::vec3>& poly) {
    // Tres pontos sobre o plano. Do poligono, os tres que formam o maior triangulo
    // (pontos de grade quando o brush esta na grade).
    glm::vec3 a(0.0f), b(0.0f), c(0.0f);
    if (poly.size() >= 3) {
        float best = -1.0f;
        for (std::size_t i = 0; i < poly.size(); ++i)
            for (std::size_t j = i + 1; j < poly.size(); ++j)
                for (std::size_t k = j + 1; k < poly.size(); ++k) {
                    const float area = glm::length(glm::cross(poly[j] - poly[i], poly[k] - poly[i]));
                    if (area > best + 1e-6f) {
                        best = area;
                        a = poly[i];
                        b = poly[j];
                        c = poly[k];
                    }
                }
    } else {
        const glm::vec3 n = f.plane.normal;
        const glm::vec3 ref = std::abs(n.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        const glm::vec3 t1 = glm::normalize(glm::cross(ref, n)), t2 = glm::cross(n, t1);
        a = n * f.plane.dist;
        b = a + t1;
        c = a + t2;
    }
    glm::vec3 pa = to_editor(a), pb = to_editor(b), pc = to_editor(c);
    // Convencao do Quake: normal = (p0 - p1) x (p2 - p1), para fora do brush.
    if (glm::dot(glm::cross(pa - pb, pc - pb), axis_to_editor(f.plane.normal)) < 0.0f) std::swap(pa, pc);
    for (const glm::vec3& p : {pa, pb, pc}) out += "( " + format_vec(p) + " ) ";
    out += f.material.empty() ? std::string("__vazio") : f.material;
    for (const TexAxis* ax : {&f.u, &f.v}) {
        out += " [ " + format_vec(axis_to_editor(ax->axis)) + " " + format_number(ax->offset * kOffsetPixels) + " ]";
    }
    out += " " + format_number(f.rotation) + " " + format_number(f.u.scale / kNominalTextureMeters) + " " +
           format_number(f.v.scale / kNominalTextureMeters) + "\n";
}

std::string kv_quote(std::string_view s) {
    std::string out = "\"";
    for (char ch : s) out += ch == '"' ? '\'' : ch;  // o formato nao tem escape
    return out + "\"";
}

// ---------------------------------------------------------------------------
// Leitura
// ---------------------------------------------------------------------------
struct Token {
    enum Kind { End, Symbol, String, Word } kind = End;
    std::string text;
    int line = 1;
};

class Lexer {
public:
    explicit Lexer(std::string_view text) : s_(text) {}

    Token next() {
        skip();
        Token t;
        t.line = line_;
        if (i_ >= s_.size()) return t;
        const char ch = s_[i_];
        if (std::string_view("{}()[]").find(ch) != std::string_view::npos) {
            ++i_;
            t.kind = Token::Symbol;
            t.text = std::string(1, ch);
            return t;
        }
        if (ch == '"') {
            ++i_;
            t.kind = Token::String;
            while (i_ < s_.size() && s_[i_] != '"') {
                if (s_[i_] == '\n') ++line_;
                t.text += s_[i_++];
            }
            if (i_ < s_.size()) ++i_;
            return t;
        }
        t.kind = Token::Word;
        while (i_ < s_.size() && !std::isspace(static_cast<unsigned char>(s_[i_])) &&
               std::string_view("{}()[]\"").find(s_[i_]) == std::string_view::npos)
            t.text += s_[i_++];
        return t;
    }

    Token peek() {
        const std::size_t i = i_;
        const int line = line_;
        Token t = next();
        i_ = i;
        line_ = line;
        return t;
    }

private:
    void skip() {
        while (i_ < s_.size()) {
            const char ch = s_[i_];
            if (ch == '\n') {
                ++line_;
                ++i_;
            } else if (std::isspace(static_cast<unsigned char>(ch))) {
                ++i_;
            } else if (ch == '/' && i_ + 1 < s_.size() && s_[i_ + 1] == '/') {
                while (i_ < s_.size() && s_[i_] != '\n') ++i_;
            } else {
                break;
            }
        }
    }

    std::string_view s_;
    std::size_t i_ = 0;
    int line_ = 1;
};

class Parser {
public:
    explicit Parser(std::string_view text) : lex_(text) {}

    // Sem excecoes (o Emscripten as desliga por padrao): o primeiro erro fica em error_
    // e todo o resto vira nada.
    std::optional<Map> parse(std::string* error) {
        Map map;
        for (;;) {
            Token t = lex_.next();
            if (t.kind == Token::End) break;
            if (!expect_symbol(t, "{")) break;
            Entity e = entity();
            if (!ok()) break;
            map.entities.push_back(std::move(e));
        }
        if (!ok()) {
            if (error) *error = error_;
            return std::nullopt;
        }
        return map;
    }

private:
    bool ok() const { return error_.empty(); }

    void fail(const Token& t, const std::string& what) {
        if (!ok()) return;
        error_ = "linha " + std::to_string(t.line) + ": " + what + (t.text.empty() ? "" : " (achei \"" + t.text + "\")");
    }

    bool expect_symbol(const Token& t, const char* sym) {
        if (t.kind == Token::Symbol && t.text == sym) return true;
        fail(t, std::string("esperava '") + sym + "'");
        return false;
    }

    float number() {
        const Token t = lex_.next();
        if (t.kind != Token::Word) {
            fail(t, "esperava um numero");
            return 0.0f;
        }
        char* end = nullptr;
        const float v = std::strtof(t.text.c_str(), &end);
        if (end == t.text.c_str() || *end != '\0') fail(t, "numero invalido");
        return v;
    }

    glm::vec3 point() {
        glm::vec3 p(0.0f);
        if (!expect_symbol(lex_.next(), "(")) return p;
        for (int k = 0; k < 3; ++k) p[k] = number();
        expect_symbol(lex_.next(), ")");
        return p;
    }

    Entity entity() {
        Entity e;
        while (ok()) {
            Token t = lex_.next();
            if (t.kind == Token::Symbol && t.text == "}") break;
            if (t.kind == Token::String) {
                const Token v = lex_.next();
                if (v.kind != Token::String) {
                    fail(v, "esperava o valor da chave \"" + t.text + "\"");
                    break;
                }
                if (t.text == "origin") {
                    const auto p = parse_vec(v.text);
                    if (!p) fail(v, "origin invalido");
                    else e.set_origin(from_editor(*p));
                } else {
                    e.set(t.text, v.text);
                }
                continue;
            }
            if (!expect_symbol(t, "{")) break;
            Brush b = brush();
            if (ok()) e.brushes.push_back(std::move(b));
        }
        return e;
    }

    Brush brush() {
        Brush b;
        Token start = lex_.peek();
        while (ok()) {
            Token t = lex_.peek();
            if (t.kind == Token::Symbol && t.text == "}") {
                lex_.next();
                break;
            }
            if (t.kind != Token::Symbol || t.text != "(") {
                fail(t, "esperava uma face '(' ou o fim do brush '}'");
                break;
            }
            b.faces.push_back(face());
        }
        if (ok() && b.faces.size() < 4) fail(start, "brush com menos de 4 faces");
        return b;
    }

    Face face() {
        const glm::vec3 p0 = from_editor(point()), p1 = from_editor(point()), p2 = from_editor(point());
        Face f;
        const glm::vec3 n = glm::cross(p0 - p1, p2 - p1);
        const Token name = lex_.next();
        if (!ok()) return f;
        if (glm::length(n) < 1e-9f) {
            fail(name, "face com tres pontos alinhados");
            return f;
        }
        f.plane.normal = glm::normalize(n);
        f.plane.dist = glm::dot(f.plane.normal, p1);
        if (name.kind != Token::Word && name.kind != Token::String) {
            fail(name, "esperava o nome do material");
            return f;
        }
        f.material = name.text;
        const Token next = lex_.peek();
        if (next.kind == Token::Symbol && next.text == "[") {
            // Valve 220: [ ux uy uz offset ] [ vx vy vz offset ] rotacao escala_u escala_v
            for (TexAxis* ax : {&f.u, &f.v}) {
                expect_symbol(lex_.next(), "[");
                glm::vec3 a;
                for (int k = 0; k < 3; ++k) a[k] = number();
                ax->axis = axis_from_editor(a);
                ax->offset = number() / kOffsetPixels;
                expect_symbol(lex_.next(), "]");
            }
        } else {
            // Formato antigo do Quake: offset_u offset_v rotacao escala_u escala_v (eixos padrao).
            default_tex_axes(f.plane.normal, f.u, f.v);
            f.u.offset = number() / kOffsetPixels;
            f.v.offset = number() / kOffsetPixels;
        }
        f.rotation = number();
        f.u.scale = number() * kNominalTextureMeters;
        f.v.scale = number() * kNominalTextureMeters;
        if (f.u.scale == 0.0f) f.u.scale = 1.0f;
        if (f.v.scale == 0.0f) f.v.scale = 1.0f;
        return f;
    }

    Lexer lex_;
    std::string error_;
};

}  // namespace

std::string write_map(const Map& map, std::string_view header) {
    std::string out;
    if (!header.empty()) {
        std::istringstream lines{std::string(header)};
        for (std::string line; std::getline(lines, line);) out += "// " + line + "\n";
    }
    for (std::size_t ei = 0; ei < map.entities.size(); ++ei) {
        const Entity& e = map.entities[ei];
        out += "// entidade " + std::to_string(ei) + "\n{\n";
        for (const auto& [k, v] : e.keys) {
            if (k == "origin") {
                const auto p = parse_vec(v);
                out += kv_quote(k) + " " + kv_quote(p ? format_vec(to_editor(*p)) : v) + "\n";
            } else {
                out += kv_quote(k) + " " + kv_quote(v) + "\n";
            }
        }
        if (e.classname() == "worldspawn" && !e.has("mapversion")) out += "\"mapversion\" \"220\"\n";
        for (std::size_t bi = 0; bi < e.brushes.size(); ++bi) {
            const Brush& b = e.brushes[bi];
            out += "// brush " + std::to_string(bi) + "\n{\n";
            const auto polys = face_polygons(b);
            for (std::size_t fi = 0; fi < b.faces.size(); ++fi) write_face(out, b.faces[fi], polys[fi]);
            out += "}\n";
        }
        out += "}\n";
    }
    return out;
}

std::optional<Map> read_map(std::string_view text, std::string* error) { return Parser(text).parse(error); }

std::optional<Map> load_map(const std::filesystem::path& path, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "nao abri " + path.string();
        return std::nullopt;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    std::string err;
    auto map = read_map(ss.str(), &err);
    if (!map && error) *error = path.filename().string() + ", " + err;
    return map;
}

bool save_map(const std::filesystem::path& path, const Map& map, std::string_view header, std::string* error) {
    std::ofstream out(path, std::ios::binary);
    if (!out) {
        if (error) *error = "nao consegui gravar " + path.string();
        return false;
    }
    out << write_map(map, header);
    return static_cast<bool>(out);
}

}  // namespace rel::map
