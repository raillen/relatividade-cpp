#!/usr/bin/env bash
# Relatividade: confere dependencias, compila e roda o jogo (Linux e macOS).
#
# Uso:
#   ./run.sh                     compila (se precisar) e roda
#   ./run.sh --opengl            roda com o backend OpenGL (reserva)
#   ./run.sh --gpu               roda so com SDL_GPU (sem cair para OpenGL)
#   ./run.sh --no-audio          roda sem som
#   ./run.sh --debug             compila em Debug com AddressSanitizer/UBSan
#   ./run.sh --test              compila e roda os testes (ctest) em vez do jogo
#   ./run.sh --check             so confere as dependencias
#   ./run.sh --clean             apaga a pasta de build antes de compilar
#   ./run.sh -- --camera 3       tudo depois de -- vai direto para o jogo
#
# Este script NAO instala nada: se faltar algo, ele diz o que falta e o comando
# para instalar.

set -euo pipefail

cd "$(dirname "$0")"

preset="dev"
build_dir="build"
renderer="auto"
mode="run"
clean=0
game_args=()

while [[ $# -gt 0 ]]; do
    case "$1" in
        --opengl) renderer="opengl" ;;
        --gpu) renderer="gpu" ;;
        --no-audio) game_args+=("--no-audio") ;;
        --debug) preset="debug"; build_dir="build-debug" ;;
        --test) mode="test" ;;
        --check) mode="check" ;;
        --clean) clean=1 ;;
        -h|--help) sed -n '2,17p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        --) shift; game_args+=("$@"); break ;;
        *) echo "Opcao desconhecida: $1 (veja ./run.sh --help)" >&2; exit 2 ;;
    esac
    shift
done

# ---------------------------------------------------------------------------
# Conferencia de dependencias
# ---------------------------------------------------------------------------
missing=()      # pacotes obrigatorios que faltam (nome do pacote Ubuntu/Debian)
problems=()     # mensagens para o usuario
warnings=()

have() { command -v "$1" >/dev/null 2>&1; }

version_ge() {  # version_ge 3.28.3 3.24  -> verdadeiro se $1 >= $2
    [[ "$(printf '%s\n%s\n' "$2" "$1" | sort -V | head -n1)" == "$2" ]]
}

check_tools() {
    if have cmake; then
        local v
        v="$(cmake --version | head -n1 | awk '{print $3}')"
        version_ge "$v" "3.24" || problems+=("CMake $v e antigo; precisa de 3.24 ou mais novo.")
    else
        missing+=("cmake"); problems+=("CMake nao encontrado.")
    fi
    have ninja || { missing+=("ninja-build"); problems+=("Ninja nao encontrado."); }
    have git || { missing+=("git"); problems+=("git nao encontrado (o CMake baixa as bibliotecas com ele)."); }

    local cxx="${CXX:-}"
    if [[ -z "$cxx" ]]; then
        if have g++; then cxx="g++"; elif have clang++; then cxx="clang++"; fi
    fi
    if [[ -z "$cxx" ]]; then
        missing+=("g++"); problems+=("Nenhum compilador C++ encontrado (g++ ou clang++).")
    else
        # C++20 com <span> e designated initializers: GCC 11+ ou Clang 14+.
        if ! echo '#include <span>
int main(){ struct A{int x;}; A a{.x=1}; return a.x - 1; }' | "$cxx" -std=c++20 -x c++ - -o /dev/null >/dev/null 2>&1; then
            problems+=("$cxx nao conseguiu compilar um teste em C++20. Use GCC 11+ ou Clang 14+.")
        fi
    fi

    if ! have glslangValidator && ! have glslang; then
        missing+=("glslang-tools"); problems+=("glslangValidator nao encontrado (compila os shaders do SDL_GPU).")
    fi
}

check_linux_libs() {
    if ! have pkg-config; then
        missing+=("pkg-config"); problems+=("pkg-config nao encontrado.")
        return
    fi
    local pc pkg
    # pkg-config -> pacote Ubuntu/Debian
    local -a required=(
        "freetype2:libfreetype-dev"
        "x11:libx11-dev" "xext:libxext-dev" "xrandr:libxrandr-dev" "xcursor:libxcursor-dev"
        "xi:libxi-dev" "xscrnsaver:libxss-dev" "xfixes:libxfixes-dev" "xtst:libxtst-dev"
        "wayland-client:libwayland-dev" "xkbcommon:libxkbcommon-dev"
        "egl:libegl1-mesa-dev" "gl:libgl1-mesa-dev"
        "alsa:libasound2-dev" "libpulse:libpulse-dev"
    )
    for entry in "${required[@]}"; do
        pc="${entry%%:*}"; pkg="${entry##*:}"
        pkg-config --exists "$pc" || { missing+=("$pkg"); problems+=("Biblioteca de desenvolvimento '$pc' nao encontrada."); }
    done
    pkg-config --exists libdecor-0 || warnings+=("libdecor-0-dev ausente: no Wayland/GNOME a janela pode ficar sem borda (pacote libdecor-0-dev).")

    # Drivers: so avisa, porque o jogo cai para OpenGL se o Vulkan nao abrir.
    if have vulkaninfo; then
        vulkaninfo --summary >/dev/null 2>&1 || warnings+=("Vulkan nao respondeu (vulkaninfo falhou): o jogo deve cair para OpenGL.")
    else
        warnings+=("vulkaninfo nao instalado: nao conferi o Vulkan. Se ele faltar, o jogo cai para OpenGL (pacote vulkan-tools para conferir).")
    fi
}

check_tools
case "$(uname -s)" in
    Linux) check_linux_libs ;;
    Darwin) warnings+=("macOS ainda nao foi testado; o SDL_GPU no Mac pede shaders Metal, entao o jogo deve usar o OpenGL.") ;;
esac

for w in "${warnings[@]+"${warnings[@]}"}"; do echo "aviso: $w"; done

if [[ ${#problems[@]} -gt 0 ]]; then
    echo
    echo "Faltam dependencias para compilar o Relatividade:"
    for p in "${problems[@]}"; do echo "  - $p"; done
    if [[ ${#missing[@]} -gt 0 && "$(uname -s)" == "Linux" ]]; then
        # Remove repetidos e monta o comando de instalacao.
        mapfile -t uniq < <(printf '%s\n' "${missing[@]}" | sort -u)
        echo
        echo "No Zorin OS, Ubuntu ou Debian, instale com:"
        echo "  sudo apt install ${uniq[*]}"
        echo
        echo "Em outras distribuicoes, os nomes dos pacotes podem mudar (ex.: Fedora usa -devel no lugar de -dev)."
    fi
    exit 1
fi

echo "Dependencias OK."
[[ "$mode" == "check" ]] && exit 0

# ---------------------------------------------------------------------------
# Build
# ---------------------------------------------------------------------------
if [[ $clean -eq 1 ]]; then
    echo "Apagando $build_dir/"
    rm -rf -- "./$build_dir"
fi

if [[ ! -f "$build_dir/build.ninja" ]]; then
    echo "Configurando (a primeira vez baixa as bibliotecas e leva alguns minutos)..."
    cmake --preset "$preset"
fi
cmake --build --preset "$preset"

# ---------------------------------------------------------------------------
# Testes ou jogo
# ---------------------------------------------------------------------------
if [[ "$mode" == "test" ]]; then
    # Os testes de fumaca abrem uma janela: sem tela (ex.: SSH), usa o Xvfb se houver.
    if [[ -z "${DISPLAY:-}" && -z "${WAYLAND_DISPLAY:-}" ]] && have xvfb-run; then
        exec xvfb-run -a -s "-screen 0 1280x720x24" ctest --preset "$preset"
    fi
    exec ctest --preset "$preset"
fi

echo "Rodando: $build_dir/relatividade --renderer $renderer ${game_args[*]-}"
exec "./$build_dir/relatividade" --renderer "$renderer" "${game_args[@]+"${game_args[@]}"}"
