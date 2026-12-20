#include <doctest/doctest.h>

#include "model.h"

TEST_CASE("casa-colmeia do PolyCraft carrega com malha valida") {
    std::string error;
    const auto model = rel::load_gltf(std::filesystem::path(RELATIVIDADE_ASSETS_DIR) / "models" / "casa-colmeia.gltf", &error);
    REQUIRE_MESSAGE(model.has_value(), error);

    CHECK(model->triangle_count() > 0);
    CHECK(model->indices.size() % 3 == 0);
    for (uint32_t index : model->indices) REQUIRE(index < model->vertices.size());

    // A casa tem tamanho de predio, nao de grao de areia nem de cidade.
    const float radius = model->radius();
    CHECK(radius > 1.0f);
    CHECK(radius < 500.0f);
}

TEST_CASE("arquivo inexistente devolve erro em vez de travar") {
    std::string error;
    const auto model = rel::load_gltf("nao-existe.glb", &error);
    CHECK_FALSE(model.has_value());
    CHECK_FALSE(error.empty());
}
