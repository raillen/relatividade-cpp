// Leitura e escrita de mapas no formato texto Valve 220 (o .map do Quake, do
// Half-Life e do TrenchBroom).
//
// O arquivo usa as unidades e os eixos do editor: 32 unidades por metro e Z para
// cima. O jogo usa metros e Y para cima. A conversao:
//   jogo (x, y, z) = editor (X, Z, -Y) / 32       editor (X, Y, Z) = (x, -z, y) * 32
// As chaves "origin" seguem a mesma conversao. A escala da textura no arquivo
// considera uma textura nominal de 128 pixels (4 m de editor):
//   escala no arquivo = metros por repeticao / 4
// assim o mapa abre com a mesma aparencia no TrenchBroom com texturas de 128 px.
#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "map/map.h"

namespace rel::map {

inline constexpr float kUnitsPerMeter = 32.0f;
inline constexpr float kNominalTextureMeters = 4.0f;  // 128 px a 32 unidades por metro

glm::vec3 to_editor(const glm::vec3& game);    // metros, Y cima -> unidades, Z cima
glm::vec3 from_editor(const glm::vec3& editor);  // unidades, Z cima -> metros, Y cima

// Texto do mapa. `header` (opcional) vai no topo como comentario, linha a linha.
std::string write_map(const Map& map, std::string_view header = {});

// Le o texto. Em caso de erro devolve std::nullopt e escreve linha e motivo em `error`.
std::optional<Map> read_map(std::string_view text, std::string* error = nullptr);

std::optional<Map> load_map(const std::filesystem::path& path, std::string* error = nullptr);
bool save_map(const std::filesystem::path& path, const Map& map, std::string_view header = {},
              std::string* error = nullptr);

}  // namespace rel::map
