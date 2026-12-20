# Relatividade (C++)

Metroidvania inspirado em *Relatividade*, de M. C. Escher.

Hoje o jogo é a sala do protótipo web "Relatividade", agora em C++: chão, parede
oeste, parede norte e teto servem de chão. Quatro escadas de 45 graus ligam as
superfícies e, no meio de cada uma, a gravidade troca. O personagem é um
`CharacterVirtual` do **Jolt** com o "cima" trocável. A câmera pode ser de
**primeira ou terceira pessoa** e gira de quatro jeitos (**Giro**, **Contínuo**,
**Corte** e **Queda**). A troca pode ser automática no meio da escada ou pela
tecla **G**. Depois de cada giro o jogo pergunta quanto ele deixou tonto, e o painel
mostra as médias. O desenho usa **SDL_GPU** (ou **OpenGL 3.3**, se o SDL_GPU não
abrir), a interface é **RmlUi**, o som é **espacial** e um script **Luau** responde
a cada troca de gravidade. Também roda no **navegador** (WebGL2, ver abaixo).

![Primeira pessoa, no chão, com o painel da câmera](docs/imagens/inicio.png)

![Terceira pessoa, logo depois de subir para a parede oeste](docs/imagens/terceira-pessoa.png)

![Modo Contínuo, no teto](docs/imagens/continuo.png)

![Parede norte, na reserva OpenGL](docs/imagens/norte-opengl.png)

![Modo Queda: a borda na cor da parede oeste avisa a troca que vem aí](docs/imagens/queda.png)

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
| Física e personagem | Jolt Physics (só a biblioteca, SSE4.2) | 5.7.0 |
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
./run.sh -- --camera 3      # o que vem depois de -- vai direto para o jogo
```

A primeira vez baixa as bibliotecas e compila tudo: alguns minutos. Depois fica rápido.

### Windows (PowerShell, ainda não testado)

```powershell
.\run.ps1
.\run.ps1 -Renderer opengl
.\run.ps1 -NoAudio
.\run.ps1 -Test
.\run.ps1 -Check
.\run.ps1 -GameArgs '--camera','3'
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
| clique na cena | prende o mouse para olhar (Esc solta) |
| W A S D ou setas | anda |
| Shift | corre |
| Espaço | pula |
| G | troca a gravidade: no meio de uma escada, para o outro lado; fora dela, para a superfície que você está olhando |
| V | troca entre primeira e terceira pessoa |
| P | liga e desliga o passeio automático (sobe as quatro escadas sozinho) |
| R | volta ao início |
| H | mostra e esconde o painel |
| 1 a 5 | respondem "quanto esse giro te deixou tonto?" |
| Esc | solta o mouse; com o mouse solto, sai (só no desktop) |

O painel tem as mesmas abas do protótipo web:

- **Câmera:** primeira ou terceira pessoa, campo de visão, distância da câmera na
  terceira pessoa, sensibilidade e eixo do mouse, balanço da cabeça, ponto
  central, nariz virtual e cor por gravidade.
- **Giro:** o modo (Giro, Contínuo, Corte ou Queda), se a troca é sozinha na
  escada ou só pela tecla G, duração e curva do giro (ou os ajustes do modo
  Queda), suavização do horizonte, vinheta e sete combinações prontas.
- **Notas:** média das notas de tontura por câmera e por câmera + modo, e o botão
  "Copiar notas" (uma nota por linha, para colar na conversa).
- **Controles:** as teclas, o passeio automático e o driver gráfico em uso.

### Modo Queda (Prey, 2006)

Em vez de girar a câmera no meio da escada, a troca vira uma queda de verdade,
como no capítulo "Center of Gravity" do Prey de 2006:

1. **Aviso** (`fall_cue`, 0,4 s): um som que sobe e uma borda na cor da nova gravidade.
2. **Sem peso** (`fall_zero_velocity`): a gravidade parte de zero e a velocidade na
   direção da gravidade velha é zerada (o `zeroGravOnChange` do Prey).
3. **A gravidade muda aos poucos** (`fall_gravity`, 1 s): vai em linha reta até o
   vetor novo (o `interpTime` do Prey). Você flutua um instante e cai.
4. **O corpo gira na hora**; com o **pivô no olho** (`fall_pivot_eye`) ele é posto em
   volta do olho, que não sai do lugar.
5. **A câmera gira separada**, depois de um atraso (`fall_delay`, 0,1 s), em
   `fall_duration` (0,77 s), com a curva do Prey (sin de 0 a 60 a 90 graus).
   Com **guardar o olhar** (`fall_keep_look`) ela só gira em volta da direção do
   olhar: você continua olhando para o mesmo ponto.
6. **Pouso**: um baque e a câmera desce 3 a 5 cm e volta. A nota de tontura só é
   pedida depois do pouso.

A combinação pronta **Queda (Prey)** liga tudo isso com os valores iniciais do
estudo, troca pela tecla G e FOV 60. As notas do modo Queda guardam todos esses
ajustes e se a troca foi pela tecla ou automática.

Ajustes e notas ficam na pasta de dados do jogo (`SDL_GetPrefPath`, no Linux
`~/.local/share/Raillen/Relatividade/`): `ajustes.txt` e `notas-tontura.tsv`.

Opções de linha de comando:

```sh
./build/relatividade --renderer opengl                    # força a reserva OpenGL (auto | gpu | opengl)
./build/relatividade --no-audio                           # sem som
./build/relatividade --camera 3 --mode continuo           # 3ª pessoa, modo Contínuo (giro | continuo | corte | queda)
./build/relatividade --mode queda --trigger tecla         # modo Queda, troca só pela tecla G (escada | tecla)
./build/relatividade --tab giro                           # abre o painel na aba Giro (camera | giro | notas | controles)
./build/relatividade --tour                               # começa no passeio automático
./build/relatividade --tour --dt 0.0166 --frames 700 --screenshot print.png
                                                          # passo fixo: o mesmo print sempre
./build/relatividade --no-panel --no-save                 # sem painel; não lê nem grava ajustes e notas
./build/relatividade --map assets/maps/sala.map           # outro mapa; relê sozinho quando o arquivo muda
```

## Mapas com brushes (fase 1 do estudo de mapas)

A sala agora é um mapa de **brushes**, a ideia do TrenchBroom e do Hammer, feita em
C++ puro (o TrenchBroom não roda no ambiente onde o código é escrito). Um brush é um
bloco convexo definido por planos; cada face tem material e eixos U e V de textura,
como no formato Valve 220.

- **`src/map/brush.*`:** planos, faces, polígonos de cada face, volume, caixa alinhada,
  transformação (giro + posição, com a textura indo junto) e **subtração** (CSG) para
  abrir porta, janela ou buraco na laje.
- **`src/map/map.*`:** entidades, chaves e a **API de montagem**: `box`, `ramp`
  (rampa, um casco convexo de 5 faces), `stairs` e `hollow_slab` (laje oca). Toda
  peça é montada "em pé" (Y para cima) e o giro leva para qualquer um dos quatro "cimas".
- **`src/map/map_file.*`:** lê e grava o `.map` em texto Valve 220, com 32 unidades
  por metro e Z para cima, como o TrenchBroom. Jogo (x, y, z) = editor (X, Z, −Y) / 32.
- **`build_room_map()` (`src/game/world.cpp`):** o gerador da sala. `compile_room()`
  transforma qualquer mapa no `Room` que o jogo usa.
- **`assets/maps/sala.map`:** a sala gravada pelo gerador. Não edite à mão: mude o
  gerador e rode `cmake --build build --target mapas`. Um teste confere que o arquivo
  do repositório é igual ao que o gerador grava.

Entidades usadas:

| Entidade | Tipo | Para quê |
| --- | --- | --- |
| `worldspawn` | brushes | estrutura sólida |
| `func_ilusao` | brushes | enfeite que aparece e não colide (portas e janelas) |
| `func_grupo` + chave `_peca` | brushes | definição de uma peça reaproveitável |
| `func_instancia` | ponto | cópia da peça: `peca`, `origin`, `cima`, `angle`. Mudou a peça, mudam todas as cópias |
| `gravidade_escada` | brush | escada que troca de `de` para `para` no meio |
| `gravidade_volume` | brush | dentro dele, o "cima" é o de `cima` |
| `info_inicio` | ponto | onde o jogador nasce (`origin`, `cima`, `angle`) |

Superfícies nas chaves: `chao`, `oeste`, `norte`, `teto`. Materiais `ferramenta/...`
não aparecem: `ferramenta/bloqueio` só colide e `ferramenta/gatilho` marca volumes.

A colisão vira um **corpo estático do Jolt por pedaço** de 32 m: cada brush é uma
`BoxShape` se for caixa alinhada, ou um `ConvexHullShape` nos outros casos.

As escadas agora têm **32 degraus de 0,375 m** (12 unidades do editor), na grade
decidida no estudo; antes eram 30 de 0,4 m. A sala tem o mesmo tamanho.

O jogo lê `assets/maps/sala.map` (ou `--map ARQ.map`). No desktop, ele **relê o mapa
quando o arquivo muda** e continua de onde você estava: rode o jogo, mude o gerador,
rode `cmake --build build --target mapas` e veja a mudança sem fechar. Se o mapa
tiver erro ao abrir, o jogo usa a sala do gerador; ao reler, fica com o mapa anterior
e escreve o erro no log, com a linha.

## Versão web (navegador)

O mesmo código compila com o Emscripten para WebAssembly. No navegador não existe
SDL_GPU (o SDL 3.4 não tem backend WebGPU), então o jogo usa o caminho OpenGL,
que vira **WebGL2**. Os shaders GLSL 330 viram GLSL ES 3.00 ao carregar.

```sh
# Uma vez: instalar o emsdk (https://emscripten.org/docs/getting_started/downloads.html)
source /caminho/do/emsdk/emsdk_env.sh
cmake --preset web
cmake --build --preset web
# Sai em build-web/: relatividade.html, relatividade.js e relatividade.wasm
python3 -m http.server -d build-web 8000   # abra http://localhost:8000/relatividade.html
```

O que muda em relação ao desktop:

- Só WebGL2 (sem SDL_GPU, sem escolha de `--renderer`).
- Os assets e os shaders vão embutidos no `.wasm` (cerca de 6 MB).
- A FreeType é compilada junto (no desktop vem do sistema ou do vcpkg).
- O mouse só fica preso depois de um clique, e o som só começa depois de um
  clique: o navegador exige. O botão "Entrar" da página serve para isso.
- Esc é do navegador: solta o mouse, mas não fecha o jogo.
- Ajustes e notas ficam só na memória da aba: recarregar a página apaga.
- Sem opções de linha de comando.

## Testes

```sh
ctest --preset dev
```

- `unidade`, mapas: caixa e rampa viram faces certas; escada da API girada para a
  parede oeste; laje oca e porta por subtração (volume certo, buraco vazio); textura
  que acompanha o brush; conversão de eixos; leitura de um cubo escrito como o
  TrenchBroom escreve; erro com número da linha; escrever e ler de volta dá o mesmo
  mapa (e o mesmo texto); `assets/maps/sala.map` igual ao gerador; peças ligadas
  (mudou a peça, mudam as cópias); escadas, casas e início da sala; malha; raio e
  sobreposição em brush inclinado; personagem sobe uma rampa (casco convexo no Jolt);
  colisão em pedaços; volume de gravidade troca o "cima" (e só avisa uma vez no modo
  que só avisa); mapas com erro.
- `unidade`: carrega a casa-colmeia e confere índices e tamanho; confere que um som
  à direita passa para a esquerda quando a gravidade vira de cabeça para baixo;
  roda Luau, passa a gravidade como `vector` e confere que a sandbox bloqueia
  `io`, `os.execute` e mudanças nas bibliotecas. Física: o personagem cai e para
  no chão, anda para onde olha, a troca de gravidade mantém o centro do corpo e
  gira o referencial, e o passeio automático sobe as quatro escadas e volta ao
  chão sem cair (cerca de 20 s de jogo). Câmera: altura dos olhos e "cima" na
  primeira pessoa, câmera atrás da cabeça na terceira, os modos Giro (gira no tempo
  certo e pede a nota uma vez), Corte (escurece, troca de uma vez, clareia) e
  Contínuo (no meio da escada o "cima" fica na diagonal), ajustes que viram texto e
  voltam, e as médias das notas. Modo Queda: curva do Prey, gravidade interpolada
  (com e sem começar sem peso), olho parado na troca, olhar guardado, queda até a
  parede oeste e até o teto com pouso, câmera sem pulo na troca (1ª e 3ª pessoa),
  atraso e nota só depois do pouso, tecla G (superfície olhada e escada), aviso
  antes da troca, escada só pela tecla, passeio automático completo no modo Queda,
  notas e ajustes com os parâmetros novos (e arquivos de notas antigos abrindo).
  Som: aviso e baque do pouso.
- `fumaca_sdl_gpu` e `fumaca_opengl`: abrem o jogo em cada backend, desenham 30
  quadros e salvam `build/fumaca-gpu.png` e `build/fumaca-opengl.png`.
- `fumaca_passeio`: 700 quadros do passeio automático com passo fixo, em terceira
  pessoa, e salva `build/fumaca-passeio.png`.
- `fumaca_queda`: o mesmo passeio no modo Queda, salva `build/fumaca-queda.png`.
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
src/main.cpp            janela, escolha do backend, laço do jogo (callbacks do SDL3)
src/map/brush.*         brushes: planos, faces, polígonos, transformação, subtração (CSG)
src/map/map.*           entidades, peças ligadas (func_instancia) e API de montagem
src/map/map_file.*      leitura e escrita do .map (Valve 220, 32 unidades por metro)
src/game/world.*        superfícies, gerador da sala (build_room_map), compile_room, malha, raio
tools/gerar_mapas.cpp   relatividade_mapas: grava assets/maps/sala.map (alvo `mapas`)
src/game/player.*       personagem com Jolt CharacterVirtual e troca de gravidade
src/game/view.*         câmera em 1ª e 3ª pessoa, modos Giro, Contínuo e Corte, vinheta
src/game/tour.*         passeio automático (mesma rota do protótipo)
src/game/ratings.*      notas de tontura: médias, texto para copiar, arquivo TSV
web/shell.html          página da versão web
tools/gerar_imagens_ui.py  gera assets/ui/vinheta.png e nariz.png
src/render/backend.h    RenderBackend: o que o jogo pede a qualquer API gráfica
src/render/gpu_backend.cpp  SDL_GPU: pipeline, alvo de render, cópia para a tela, print
src/render/gl_backend.cpp   OpenGL 3.3: mesma cena, print
src/audio.*             miniaudio: ouvinte preso à câmera, sino de exemplo
src/script.*            Luau: VM com sandbox, tabela `relatividade`, eventos
src/model.*             leitura de glTF/GLB com fastgltf
src/ui.*                RmlUi: contexto, data binding
shaders/spirv/          mesh.vert e mesh.frag (GLSL 450 -> SPIR-V)
shaders/gl/             mesh.vert e mesh.frag (GLSL 330, OpenGL)
assets/maps/            sala.map (gerado; não editar à mão)
assets/models/          casa-colmeia.gltf (PolyCraft)
assets/ui/              hud.rml e hud.rcss (painel, pergunta de tontura, vinheta, mira, nariz)
assets/scripts/         main.luau (exemplo: responde à troca de gravidade)
assets/fonts/           Lato (licença OFL em LICENSE-Lato-OFL.txt)
tests/                  doctest
.github/workflows/ci.yml  CI: Linux (testes e prints) e versão web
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
que a função devolver aparece no topo da tela. A troca vem das escadas: os nomes
são "Chão", "Parede oeste", "Parede norte" e "Teto".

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
- Os mapas ainda não têm texturas (só a cor do material), luz própria nem modelos
  glTF como entidade: isso é a fase 2 do estudo de mapas. Peças (`func_instancia`)
  ainda não levam entidades de gravidade dentro delas.
- Steam Audio e streaming de mapa ainda não entraram. A cidade vertical ao fundo,
  os outros modelos dos geradores (poste, ipê, jacarandá) e o efeito PS1 do
  protótipo web também ainda não.
- O personagem da terceira pessoa ainda são caixas.
- Os scripts ainda não recarregam sem fechar o jogo, e a API `relatividade` tem só `log`.
- Testado só no Linux, com GPU de software e sem placa de som. Não foi visto numa
  placa de vídeo real e o som não foi ouvido.
- A versão web compila, mas não foi aberta num navegador de verdade aqui (o
  ambiente não tem navegador com WebGL).
