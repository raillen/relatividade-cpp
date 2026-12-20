# Relatividade (C++)

Esqueleto do metroidvania inspirado em *Relatividade*, de M. C. Escher.

Abre uma janela SDL3, desenha a casa-colmeia do PolyCraft com **SDL_GPU** (ou com
**OpenGL 3.3**, se o SDL_GPU não abrir), mostra uma interface **RmlUi** por cima e
toca um sino com **áudio espacial** ao lado da casa. A tecla **G** (ou o botão) gira
a "gravidade" entre chão, parede oeste, teto e parede leste; o som gira junto e um
script **Luau** responde a cada troca.

![Cena com gravidade no chão](docs/imagens/chao.png)

![Mesma cena na reserva OpenGL](docs/imagens/opengl.png)

As escolhas da stack, com as alternativas comparadas, estão no documento
"Stack C++ com SDL3 e RmlUi para o metroidvania Relatividade".

## Stack

| Peça | Biblioteca | Versão |
| --- | --- | --- |
| Janela, entrada, GPU | SDL3 (SDL_GPU) | 3.4.22 |
| Reserva gráfica | OpenGL 3.3 core (carregador glad do RmlUi) | 3.3 |
| Imagens da interface | SDL3_image (backend stb) | 3.4.10 |
| Interface | RmlUi + renderizador SDL_GPU ou GL3 oficial | 6.3 |
| Modelos glTF/GLB | fastgltf | 1.0.2 |
| Matemática | GLM | 1.0.3 |
| Áudio espacial | miniaudio | 0.11.26 |
| Scripts | Luau (VM + compilador, com sandbox) | 0.751 |
| Testes | doctest + CTest | 2.5.3 |

Tudo é baixado e compilado pelo CMake (`cmake/Dependencies.cmake`), com versão fixa.

## Jeito rápido: scripts de execução

Os scripts conferem as dependências, compilam (só o que mudou) e rodam o jogo.
Eles **não instalam nada**: se faltar algo, dizem o que falta e o comando para instalar.

### Linux (Zorin OS, Ubuntu, Debian)

```sh
./run.sh                    # confere, compila e roda
./run.sh --opengl           # roda com a reserva OpenGL
./run.sh --gpu              # só SDL_GPU, sem cair para OpenGL
./run.sh --no-audio         # sem som
./run.sh --test             # compila e roda os testes
./run.sh --check            # só confere as dependências
./run.sh --debug            # build Debug com AddressSanitizer e UBSan
./run.sh --clean            # apaga a pasta build antes
./run.sh -- --gravity 2     # o que vem depois de -- vai direto para o jogo
```

A primeira vez baixa as bibliotecas e compila tudo: alguns minutos. Depois fica rápido.

### Windows (PowerShell, ainda não testado)

```powershell
.\run.ps1
.\run.ps1 -Renderer opengl
.\run.ps1 -NoAudio
.\run.ps1 -Test
.\run.ps1 -Check
.\run.ps1 -GameArgs '--gravity','2'
```

Precisa do Visual Studio 2022 (ou Build Tools) com "Desenvolvimento para desktop
com C++", do Vulkan SDK e do vcpkg com a variável `VCPKG_ROOT`. O script carrega o
ambiente do Visual Studio sozinho, e o `vcpkg.json` do projeto faz o vcpkg baixar a
FreeType. Se o PowerShell bloquear o script, rode uma vez
`Set-ExecutionPolicy -Scope CurrentUser RemoteSigned`.

## Compilar à mão

Precisa de: CMake 3.24+, Ninja, um compilador C++20 (testado com GCC 13; Clang e MSVC devem servir, mas não foram testados),
`glslangValidator` e FreeType.

### Linux (Ubuntu/Debian)

```sh
sudo apt install cmake ninja-build g++ glslang-tools libfreetype-dev \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxi-dev libxss-dev \
  libxfixes-dev libxtst-dev libwayland-dev libxkbcommon-dev libdecor-0-dev \
  libasound2-dev libpulse-dev
cmake --preset dev
cmake --build --preset dev
./build/relatividade
```

### Windows (não testado ainda)

1. Instale o Vulkan SDK (traz o `glslangValidator`) e o vcpkg.
2. Num "Developer PowerShell for VS 2022":
   `cmake --preset dev -DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake`
   (o `vcpkg.json` do projeto faz ele baixar a FreeType).
3. `cmake --build --preset dev`.

### macOS (não testado)

O SDL_GPU no Mac usa Metal, que pede shaders MSL; isso espera o SDL_shadercross.
Até lá, `--renderer auto` deve cair para o OpenGL (o macOS vai até o 4.1).

## Rodar

| Controle | Ação |
| --- | --- |
| arrastar com o mouse | gira a câmera |
| roda do mouse | aproxima e afasta |
| G ou botão "Girar gravidade" | gira o "cima" 90 graus |
| Espaço ou botão "Pausar giro" | pausa o giro automático |
| Esc | sai |

Opções de linha de comando:

```sh
./build/relatividade --renderer opengl                    # força a reserva OpenGL (auto | gpu | opengl)
./build/relatividade --no-audio                           # sem som
./build/relatividade --frames 60 --screenshot print.png   # desenha 60 quadros e salva PNG
./build/relatividade --gravity 2                          # começa de cabeça para baixo (teto)
./build/relatividade --model caminho/para/modelo.glb      # abre outro GLB dos geradores
```

## Testes

```sh
ctest --preset dev
```

- `unidade`: carrega a casa-colmeia e confere índices e tamanho; confere que um som
  à direita passa para a esquerda quando a gravidade vira de cabeça para baixo;
  roda Luau, passa a gravidade como `vector` e confere que a sandbox bloqueia
  `io`, `os.execute` e mudanças nas bibliotecas.
- `fumaca_sdl_gpu` e `fumaca_opengl`: abrem o jogo em cada backend, desenham 30
  quadros e salvam `build/fumaca-gpu.png` e `build/fumaca-opengl.png`.
  Precisam de vídeo. Sem placa de vídeo (CI), use Mesa lavapipe + Xvfb:

```sh
sudo apt install mesa-vulkan-drivers libgl1-mesa-dri xvfb
XDG_RUNTIME_DIR=$(mktemp -d) xvfb-run -a -s "-screen 0 1280x720x24" ctest --preset dev
```

## Estrutura

```
CMakeLists.txt          alvo do jogo, biblioteca do motor e testes
CMakePresets.json       presets dev e debug (sanitizers)
run.sh / run.ps1        conferem dependências, compilam e rodam (Linux / Windows)
vcpkg.json              FreeType pelo vcpkg (usado no Windows)
cmake/Dependencies.cmake  bibliotecas e versões
cmake/Shaders.cmake       GLSL -> SPIR-V no build
src/main.cpp            janela, escolha do backend, laço do jogo, câmera e gravidade
src/render/backend.h    RenderBackend: o que o jogo pede a qualquer API gráfica
src/render/gpu_backend.cpp  SDL_GPU: pipeline, alvo de render, cópia para a tela, print
src/render/gl_backend.cpp   OpenGL 3.3: mesma cena, print
src/audio.*             miniaudio: ouvinte preso à câmera, sino de exemplo
src/script.*            Luau: VM com sandbox, tabela `relatividade`, eventos
src/model.*             leitura de glTF/GLB com fastgltf
src/ui.*                RmlUi: contexto, data binding
shaders/spirv/          mesh.vert e mesh.frag (GLSL 450 -> SPIR-V)
shaders/gl/             mesh.vert e mesh.frag (GLSL 330, OpenGL)
assets/models/          casa-colmeia.gltf (PolyCraft)
assets/ui/              hud.rml e hud.rcss
assets/scripts/         main.luau (exemplo: responde à troca de gravidade)
assets/fonts/           Lato (licença OFL em LICENSE-Lato-OFL.txt)
tests/                  doctest
.github/workflows/ci.yml  CI proposto (ainda não executado)
```

## Como o quadro é montado

`--renderer auto` (padrão) tenta o SDL_GPU; se ele não abrir (sem Vulkan, driver
quebrado), recria a janela com OpenGL 3.3 e segue. No SDL_GPU:

1. A cena 3D é desenhada numa textura própria, com depth buffer.
2. O RmlUi desenha a interface por cima da mesma textura.
3. A textura é copiada para a tela com filtro *nearest*.

Assim dá para tirar print do quadro e, no futuro, desenhar em resolução baixa
(visual PS1) e ampliar sem borrar. No OpenGL a cena vai direto para a tela e o
RmlUi GL3 compõe a interface por cima.

## Scripts em Luau

`assets/scripts/main.luau` roda numa VM Luau com sandbox: sem acesso a arquivos,
rede ou sistema, e sem poder mudar as bibliotecas padrão. O C++ oferece a tabela
`relatividade` (hoje só `relatividade.log`) e chama `on_gravity_changed(nome, cima)`
quando a gravidade gira; `cima` chega como o tipo `vector` nativo do Luau. O texto
que a função devolver aparece no painel.

```luau
function on_gravity_changed(nome: string, cima: vector): string
	relatividade.log(`gravidade: {nome}`)
	return if cima.y < 0 then "Agora o teto é o chão." else nome
end
```

## Áudio espacial

O ouvinte do miniaudio recebe a posição, o olhar e o "cima" da câmera a cada
quadro. Quando a gravidade gira, o "cima" gira junto, então esquerda e direita do
som acompanham. O próximo passo proposto é o Steam Audio (HRTF e som abafado pelos
prédios), ligado ao miniaudio como um nó, como no exemplo `engine_steamaudio.c`.

## Limites conhecidos

- SDL_GPU só com shaders SPIR-V (Vulkan). Metal e Direct3D 12 dependem do SDL_shadercross.
- Os shaders da cena existem em duas versões (GLSL 450 e GLSL 330): mudar um exige mudar o outro.
- O renderizador SDL_GPU do RmlUi ainda não faz sombras de caixa, filtros,
  gradientes nem máscaras de recorte.
- Só a cor base dos materiais; texturas do glTF ainda não são usadas.
- Física (Jolt), Steam Audio e streaming de mapa ainda não entraram.
- Os scripts ainda não recarregam sem fechar o jogo, e a API `relatividade` tem só `log`.
- Testado só no Linux, com GPU de software e sem placa de som. Não foi visto numa
  placa de vídeo real e o som não foi ouvido.
