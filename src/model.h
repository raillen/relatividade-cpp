// Leitura de modelos glTF/GLB (formato que PropCraft, PolyCraft, flora-gen,
// VehicleCraft e CharCraft exportam) para uma malha simples na CPU.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace rel {

// Um vertice como o shader mesh.vert espera (posicao, normal, cor).
struct MeshVertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec4 color;
};

// Todas as primitivas do arquivo, ja com a transformacao de cada no aplicada,
// juntadas em um unico buffer de vertices e um de indices.
struct ModelData {
    std::vector<MeshVertex> vertices;
    std::vector<uint32_t> indices;
    glm::vec3 bounds_min{0.0f};
    glm::vec3 bounds_max{0.0f};
    std::size_t primitive_count = 0;

    std::size_t triangle_count() const { return indices.size() / 3; }
    glm::vec3 center() const { return (bounds_min + bounds_max) * 0.5f; }
    float radius() const { return glm::length(bounds_max - bounds_min) * 0.5f; }
};

// Le um .gltf ou .glb. Por enquanto usa so a cor base do material
// (baseColorFactor); texturas ficam para o proximo passo.
// Em caso de erro devolve std::nullopt e escreve o motivo em `error`.
std::optional<ModelData> load_gltf(const std::filesystem::path& path, std::string* error = nullptr);

}  // namespace rel
