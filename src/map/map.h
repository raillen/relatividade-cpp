// O mapa: entidades com chaves e brushes, como num .map do Quake/TrenchBroom.
//
// Entidades usadas pelo Relatividade (fase 1 do estudo de mapas):
//   worldspawn        brushes solidos do mundo
//   func_ilusao       brushes so de enfeite: aparecem e nao colidem (o func_illusionary do Quake)
//   func_grupo        brushes solidos de uma peca reaproveitavel. Toda entidade com a chave
//                     "_peca" (nome da peca) faz parte da definicao: e montada em pe, em
//                     coordenadas locais, e nao aparece sozinha.
//   func_instancia    copia de uma peca: "peca", "origin", "cima" (chao, oeste, norte, teto)
//                     e "angle" (graus em torno do cima). Mudou a peca, mudam todas as copias
//                     (a ideia dos grupos ligados do TrenchBroom).
//   gravidade_escada  brush: a escada que troca da superficie "de" para a "para" no meio
//   gravidade_volume  brush: dentro dele, o "cima" e o da superficie "cima"
//   info_inicio       ponto: onde o jogador nasce ("origin", "cima", "angle")
//
// Em memoria tudo e em metros, Y para cima. Chaves com posicao ("origin") tambem.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "map/brush.h"

namespace rel::map {

struct Entity {
    std::vector<std::pair<std::string, std::string>> keys;  // na ordem em que foram escritas
    std::vector<Brush> brushes;

    // Valor da chave, ou `fallback`.
    std::string get(std::string_view key, std::string_view fallback = {}) const;
    bool has(std::string_view key) const;
    // Cria ou troca a chave.
    Entity& set(std::string_view key, std::string_view value);
    std::string classname() const { return get("classname"); }

    // "origin" como vetor (metros), se existir.
    std::optional<glm::vec3> origin() const;
    Entity& set_origin(const glm::vec3& p);
};

Entity make_entity(std::string_view classname);

struct Map {
    std::vector<Entity> entities;

    // O worldspawn (cria se nao existir).
    Entity& world();
    const Entity* find(std::string_view classname) const;
    // Entidades que definem a peca com esse nome (chave "_peca").
    std::vector<const Entity*> piece(std::string_view name) const;
};

// Texto do vetor, com ate 3 casas e sem zeros sobrando ("1.5 0 -12").
std::string format_vec(const glm::vec3& v);
std::optional<glm::vec3> parse_vec(std::string_view text);
std::string format_number(double v);

// Troca cada func_instancia pelas entidades da peca, ja giradas e posicionadas:
// os brushes da func_grupo vao para o worldspawn, as outras entidades entram como
// copias. As definicoes de peca somem do resultado. Pecas ainda nao levam entidades
// de gravidade (o "cima" delas teria de girar junto). `rotation_of(cima)` da o giro de
// cada "cima" (o jogo sabe quais sao as quatro superficies; o mapa nao).
// Devolve std::nullopt e escreve em `error` se uma instancia apontar para peca que nao existe.
using RotationFor = glm::mat3 (*)(std::string_view cima, bool* ok);
std::optional<Map> expand_instances(const Map& map, RotationFor rotation_of, std::string* error = nullptr);

// ---------------------------------------------------------------------------
// API de montagem (blocagem): o que o editor faria com o mouse.
// Todas recebem a colocacao `at`: a peca e pensada no espaco local (X ao longo,
// Y para cima, Z na largura) e o giro leva para qualquer um dos "cimas".
// ---------------------------------------------------------------------------

// Caixa local de `mn` a `mx`.
Brush box(const Transform& at, const glm::vec3& mn, const glm::vec3& mx, const std::string& material);

// Rampa: sobe `rise` ao longo de `run` (X local), largura `width` (Z local),
// a partir da origem local. Cinco faces: e um casco convexo, nao uma caixa.
Brush ramp(const Transform& at, float run, float rise, float width, const std::string& material);

// Escada: `steps` degraus de `run` por `rise`, largura `width`. Cada degrau e uma
// caixa do chao ate a pisada (como as escadas da sala).
std::vector<Brush> stairs(const Transform& at, int steps, float run, float rise, float width,
                          const std::string& material);

// Laje com um buraco retangular (para escada, poco de luz): a laje de `mn` a `mx`
// menos o buraco de `hole_mn` a `hole_mx` (no plano XZ local), feita por subtracao.
std::vector<Brush> hollow_slab(const Transform& at, const glm::vec3& mn, const glm::vec3& mx,
                               const glm::vec2& hole_mn, const glm::vec2& hole_mx, const std::string& material);

}  // namespace rel::map
