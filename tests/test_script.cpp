#include <doctest/doctest.h>

#include "script.h"

TEST_CASE("Luau roda codigo e devolve numeros") {
    rel::Scripts scripts;
    REQUIRE(scripts.init());
    const auto value = scripts.eval_number("2 + 3 * 4");
    REQUIRE(value.has_value());
    CHECK(*value == doctest::Approx(14.0));
}

TEST_CASE("script recebe a gravidade como vector e responde") {
    rel::Scripts scripts;
    REQUIRE(scripts.init());
    std::string error;
    REQUIRE_MESSAGE(scripts.run_source("teste", R"(
        function on_gravity_changed(nome: string, cima: vector): string
            relatividade.log(nome)
            return if cima.y < 0 then "de cabeca para baixo" else "normal"
        end
    )", &error), error);
    CHECK(scripts.gravity_changed("Teto", {0, -1, 0}) == std::optional<std::string>("de cabeca para baixo"));
    CHECK(scripts.gravity_changed("Chao", {0, 1, 0}) == std::optional<std::string>("normal"));
    REQUIRE(scripts.log().size() == 2);
    CHECK(scripts.log()[0] == "Teto");
}

TEST_CASE("sandbox: scripts nao mexem nas bibliotecas nem no sistema") {
    rel::Scripts scripts;
    REQUIRE(scripts.init());
    std::string error;
    CHECK_FALSE(scripts.run_source("ataque", "string.upper = nil", &error));
    CHECK_FALSE(scripts.run_source("ataque", "io.open('x')", &error));
    CHECK_FALSE(scripts.run_source("ataque", "os.execute('ls')", &error));
}

TEST_CASE("erro de sintaxe volta com a linha") {
    rel::Scripts scripts;
    REQUIRE(scripts.init());
    std::string error;
    CHECK_FALSE(scripts.run_source("quebrado", "local x = = 1", &error));
    CHECK(error.find("quebrado:1") != std::string::npos);
}

TEST_CASE("script de exemplo do jogo carrega e responde") {
    rel::Scripts scripts;
    REQUIRE(scripts.init());
    std::string error;
    REQUIRE_MESSAGE(scripts.run_file(std::filesystem::path(RELATIVIDADE_ASSETS_DIR) / "scripts" / "main.luau", &error), error);
    const auto msg = scripts.gravity_changed("Teto", {0, -1, 0});
    REQUIRE(msg.has_value());
    CHECK(msg->find("teto") != std::string::npos);
}
