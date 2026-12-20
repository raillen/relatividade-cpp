// relatividade_mapas: grava os mapas dos geradores em arquivos .map (Valve 220).
//
//   relatividade_mapas PASTA     grava PASTA/sala.map
//
// O alvo `mapas` do CMake roda isto e grava em assets/maps/. Com o jogo aberto
// (no desktop), ele relê o mapa sozinho quando o arquivo muda.
#include <cstdio>
#include <filesystem>
#include <string>

#include "game/world.h"
#include "map/map_file.h"

int main(int argc, char** argv) {
    const std::filesystem::path dir = argc > 1 ? argv[1] : "assets/maps";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const std::filesystem::path out = dir / "sala.map";
    std::string error;
    if (!rel::map::save_map(out, rel::game::build_room_map(), rel::game::kRoomMapHeader, &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 1;
    }
    std::printf("gravado: %s\n", out.string().c_str());
    return 0;
}
