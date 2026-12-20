#include "model.h"

#include <fastgltf/core.hpp>
#include <fastgltf/tools.hpp>
#include <fastgltf/types.hpp>

#include <glm/gtc/type_ptr.hpp>

#include <limits>

namespace rel {

namespace {

void set_error(std::string* error, std::string message) {
    if (error) *error = std::move(message);
}

glm::mat4 to_glm(const fastgltf::math::fmat4x4& m) {
    glm::mat4 out;
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) out[c][r] = m[c][r];
    return out;
}

}  // namespace

std::optional<ModelData> load_gltf(const std::filesystem::path& path, std::string* error) {
    auto data = fastgltf::GltfDataBuffer::FromPath(path);
    if (data.error() != fastgltf::Error::None) {
        set_error(error, "nao consegui abrir " + path.string() + ": " +
                             std::string(fastgltf::getErrorMessage(data.error())));
        return std::nullopt;
    }

    fastgltf::Parser parser;
    auto asset = parser.loadGltf(data.get(), path.parent_path(), fastgltf::Options::LoadExternalBuffers);
    if (asset.error() != fastgltf::Error::None) {
        set_error(error, "glTF invalido em " + path.string() + ": " +
                             std::string(fastgltf::getErrorMessage(asset.error())));
        return std::nullopt;
    }

    ModelData model;
    model.bounds_min = glm::vec3(std::numeric_limits<float>::max());
    model.bounds_max = glm::vec3(std::numeric_limits<float>::lowest());

    const std::size_t scene_index = asset->defaultScene.value_or(0);
    if (asset->scenes.empty()) {
        set_error(error, "o arquivo nao tem cenas");
        return std::nullopt;
    }

    fastgltf::iterateSceneNodes(asset.get(), scene_index, fastgltf::math::fmat4x4(),
        [&](fastgltf::Node& node, fastgltf::math::fmat4x4 node_matrix) {
            if (!node.meshIndex) return;
            const glm::mat4 world = to_glm(node_matrix);
            const glm::mat3 normal_matrix = glm::transpose(glm::inverse(glm::mat3(world)));

            const fastgltf::Mesh& mesh = asset->meshes[*node.meshIndex];
            for (const fastgltf::Primitive& prim : mesh.primitives) {
                if (prim.type != fastgltf::PrimitiveType::Triangles) continue;
                auto pos_it = prim.findAttribute("POSITION");
                if (pos_it == prim.attributes.end()) continue;

                glm::vec4 color(1.0f);
                if (prim.materialIndex) {
                    const auto& f = asset->materials[*prim.materialIndex].pbrData.baseColorFactor;
                    color = glm::vec4(f[0], f[1], f[2], f[3]);
                }

                const auto base = static_cast<uint32_t>(model.vertices.size());
                const auto& pos_accessor = asset->accessors[pos_it->accessorIndex];
                model.vertices.resize(base + pos_accessor.count);

                fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(asset.get(), pos_accessor,
                    [&](fastgltf::math::fvec3 p, std::size_t i) {
                        const glm::vec3 wp = glm::vec3(world * glm::vec4(p.x(), p.y(), p.z(), 1.0f));
                        MeshVertex& v = model.vertices[base + i];
                        v.position = wp;
                        v.normal = glm::vec3(0.0f, 1.0f, 0.0f);
                        v.color = color;
                        model.bounds_min = glm::min(model.bounds_min, wp);
                        model.bounds_max = glm::max(model.bounds_max, wp);
                    });

                auto nrm_it = prim.findAttribute("NORMAL");
                if (nrm_it != prim.attributes.end()) {
                    fastgltf::iterateAccessorWithIndex<fastgltf::math::fvec3>(asset.get(),
                        asset->accessors[nrm_it->accessorIndex],
                        [&](fastgltf::math::fvec3 n, std::size_t i) {
                            model.vertices[base + i].normal =
                                glm::normalize(normal_matrix * glm::vec3(n.x(), n.y(), n.z()));
                        });
                }

                if (prim.indicesAccessor) {
                    const auto& idx_accessor = asset->accessors[*prim.indicesAccessor];
                    const std::size_t first = model.indices.size();
                    model.indices.resize(first + idx_accessor.count);
                    fastgltf::iterateAccessorWithIndex<uint32_t>(asset.get(), idx_accessor,
                        [&](uint32_t index, std::size_t i) { model.indices[first + i] = base + index; });
                } else {
                    for (uint32_t i = 0; i < pos_accessor.count; ++i) model.indices.push_back(base + i);
                }
                ++model.primitive_count;
            }
        });

    if (model.vertices.empty()) {
        set_error(error, "nenhuma malha de triangulos encontrada");
        return std::nullopt;
    }
    return model;
}

}  // namespace rel
