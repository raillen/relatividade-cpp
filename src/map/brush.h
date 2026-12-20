// Brushes: a ideia do TrenchBroom e do Hammer, em C++ puro.
//
// Um brush e um bloco convexo definido por planos. Cada face guarda o plano, o
// nome do material e os eixos U e V da textura (como no formato Valve 220). Os
// poligonos das faces saem do corte de cada plano pelos outros.
//
// Tudo aqui e em metros, com Y para cima (o mundo do jogo). A conversao para as
// unidades do editor (32 por metro, Z para cima) fica so na leitura e na escrita
// do arquivo .map (map_file.h).
//
// Convencao dos planos: um ponto p esta dentro do brush quando
// dot(normal, p) <= dist para todas as faces. A normal aponta para fora.
#pragma once

#include <glm/glm.hpp>

#include <optional>
#include <string>
#include <vector>

namespace rel::map {

struct Plane {
    glm::vec3 normal{0.0f, 1.0f, 0.0f};  // unitaria, para fora do brush
    float dist = 0.0f;                   // dot(normal, p) == dist sobre o plano

    float distance_to(const glm::vec3& p) const { return glm::dot(normal, p) - dist; }
    Plane flipped() const { return {-normal, -dist}; }
};

// Eixo de textura do Valve 220: coordenada = dot(p, axis) / scale + offset.
// Aqui `scale` e em metros por repeticao da textura.
struct TexAxis {
    glm::vec3 axis{1.0f, 0.0f, 0.0f};
    float offset = 0.0f;
    float scale = 1.0f;
};

struct Face {
    Plane plane;
    std::string material = "pedra";
    TexAxis u, v;
    float rotation = 0.0f;  // so guardado (o Valve 220 tem o campo); os eixos ja dizem tudo

    // Coordenada de textura de um ponto sobre a face.
    glm::vec2 uv(const glm::vec3& p) const;
};

struct Brush {
    std::vector<Face> faces;
};

// Eixos U e V padrao para uma face com essa normal (os dois eixos do mundo
// perpendiculares ao eixo mais proximo da normal, como o "paraxial" do Quake).
void default_tex_axes(const glm::vec3& normal, TexAxis& u, TexAxis& v);

// Face a partir de um plano, com os eixos de textura padrao.
Face make_face(const Plane& plane, const std::string& material);

// Caixa alinhada aos eixos, de `mn` a `mx`.
Brush make_box(const glm::vec3& mn, const glm::vec3& mx, const std::string& material);

// Brush a partir de uma lista de pontos sobre um casco convexo e das normais das
// faces (ajuda para rampas e cunhas): cada face e o plano com essa normal que
// encosta no ponto mais distante da lista.
Brush make_hull(const std::vector<glm::vec3>& points, const std::vector<glm::vec3>& normals,
                const std::string& material);

// Poligono de cada face (na ordem das faces), com os vertices em volta da normal
// no sentido anti-horario visto de fora. Face sem area: poligono vazio.
std::vector<std::vector<glm::vec3>> face_polygons(const Brush& brush);

// Brush fechado, com volume: pelo menos 4 faces com area.
bool is_valid(const Brush& brush);

// Tira as faces que nao encostam no brush (planos repetidos ou sobrando).
// Devolve o brush sem elas; se ele nao tiver volume, devolve std::nullopt.
std::optional<Brush> cleaned(const Brush& brush);

// Ponto dentro do brush (com folga `eps`, positiva = aceita um pouco por fora).
bool contains(const Brush& brush, const glm::vec3& p, float eps = 1e-4f);

struct Bounds {
    glm::vec3 min{0.0f};
    glm::vec3 max{0.0f};
};

// Caixa que envolve os vertices.
Bounds bounds(const Brush& brush);

// Se o brush for uma caixa alinhada aos eixos (6 faces nos eixos), a caixa.
std::optional<Bounds> axis_box(const Brush& brush);

// Volume em m3 (pelos poligonos das faces).
float volume(const Brush& brush);

// Todos os vertices do brush, sem repeticao.
std::vector<glm::vec3> vertices(const Brush& brush);

// ---------------------------------------------------------------------------
// Transformacao rigida (giro + translacao). Serve para montar uma peca "em pe"
// e coloca-la em qualquer um dos quatro "cimas".
// ---------------------------------------------------------------------------
struct Transform {
    glm::mat3 rotation{1.0f};  // ortonormal, determinante +1
    glm::vec3 offset{0.0f};

    glm::vec3 point(const glm::vec3& p) const { return rotation * p + offset; }
    glm::vec3 direction(const glm::vec3& d) const { return rotation * d; }
    Transform then(const Transform& outer) const;  // aplica *this e depois `outer`
};

// Giro em torno de Y (o "cima" local), em radianos.
Transform yaw_transform(float radians);

// Aplica a transformacao. A textura vai junto com o brush ("texture lock").
Brush transformed(const Brush& brush, const Transform& t);
Plane transformed(const Plane& plane, const Transform& t);

// ---------------------------------------------------------------------------
// CSG: subtrair um brush de outro (abrir porta, janela, buraco na laje).
// ---------------------------------------------------------------------------
// Pedacos de `a` que ficam fora de `b`. As faces novas (as do corte) levam o
// material e os eixos de textura das faces de `b`, como no Quake. Se `a` e `b`
// nao se encostam, devolve {a}.
std::vector<Brush> subtract(const Brush& a, const Brush& b);

// Subtrai `b` de todos os brushes da lista.
std::vector<Brush> subtract_all(const std::vector<Brush>& list, const Brush& b);

}  // namespace rel::map
