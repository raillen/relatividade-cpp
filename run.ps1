<#
.SYNOPSIS
    Relatividade: confere dependencias, compila e roda o jogo (Windows).

.DESCRIPTION
    Este script NAO instala nada: se faltar algo, ele diz o que falta e como instalar.

    Precisa de:
      - Visual Studio 2022 (ou Build Tools) com "Desenvolvimento para desktop com C++"
        (traz o compilador MSVC, o CMake e o Ninja)
      - Vulkan SDK (traz o glslangValidator, que compila os shaders)
      - vcpkg (para a FreeType, usada pelas fontes do RmlUi), com VCPKG_ROOT definido

.EXAMPLE
    .\run.ps1                       # compila (se precisar) e roda
    .\run.ps1 -Renderer opengl      # roda com o backend OpenGL (reserva)
    .\run.ps1 -NoAudio              # roda sem som
    .\run.ps1 -Test                 # compila e roda os testes
    .\run.ps1 -Check                # so confere as dependencias
    .\run.ps1 -Clean                # apaga a pasta de build antes
    .\run.ps1 -GameArgs '--gravity','2'
#>
[CmdletBinding()]
param(
    [ValidateSet('auto', 'gpu', 'opengl')]
    [string]$Renderer = 'auto',
    [switch]$NoAudio,
    [switch]$Test,
    [switch]$Check,
    [switch]$Clean,
    [string[]]$GameArgs = @()
)

$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot

$problems = New-Object System.Collections.Generic.List[string]
$warnings = New-Object System.Collections.Generic.List[string]

function Test-Command([string]$Name) {
    return [bool](Get-Command $Name -ErrorAction SilentlyContinue)
}

# ---------------------------------------------------------------------------
# Ambiente do Visual Studio (cl.exe, cmake, ninja no PATH)
# ---------------------------------------------------------------------------
if (-not (Test-Command 'cl.exe')) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vsPath = $null
    if (Test-Path -LiteralPath $vswhere) {
        $vsPath = & $vswhere -latest -products * `
            -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    }
    if ($vsPath) {
        $devShell = Join-Path $vsPath 'Common7\Tools\Microsoft.VisualStudio.DevShell.dll'
        Import-Module $devShell
        Enter-VsDevShell -VsInstallPath $vsPath -SkipAutomaticLocation -DevCmdArguments '-arch=x64 -host_arch=x64' | Out-Null
        Write-Host "Ambiente do Visual Studio carregado: $vsPath"
    } else {
        $problems.Add('Visual Studio 2022 (ou Build Tools) com "Desenvolvimento para desktop com C++" nao encontrado. Baixe em https://visualstudio.microsoft.com/downloads/')
    }
}

# ---------------------------------------------------------------------------
# Ferramentas
# ---------------------------------------------------------------------------
if (Test-Command 'cmake') {
    $cmakeVersion = [version]((cmake --version | Select-Object -First 1) -replace '[^0-9.]', '')
    if ($cmakeVersion -lt [version]'3.24') { $problems.Add("CMake $cmakeVersion e antigo; precisa de 3.24 ou mais novo.") }
} else {
    $problems.Add('CMake nao encontrado (vem com o Visual Studio ou em https://cmake.org/download/).')
}
if (-not (Test-Command 'ninja')) { $problems.Add('Ninja nao encontrado (vem com o Visual Studio, componente C++ CMake tools).') }
if (-not (Test-Command 'git')) { $problems.Add('git nao encontrado (https://git-scm.com/download/win).') }

$glslang = $null
if ($env:VULKAN_SDK) {
    foreach ($dir in 'Bin', 'bin') {
        $candidate = Join-Path $env:VULKAN_SDK "$dir\glslangValidator.exe"
        if (Test-Path -LiteralPath $candidate) { $glslang = $candidate; break }
    }
}
if (-not $glslang -and (Test-Command 'glslangValidator')) { $glslang = (Get-Command 'glslangValidator').Source }
if (-not $glslang) { $problems.Add('glslangValidator nao encontrado. Instale o Vulkan SDK: https://vulkan.lunarg.com/sdk/home#windows') }

$toolchain = $null
if ($env:VCPKG_ROOT) {
    $toolchain = Join-Path $env:VCPKG_ROOT 'scripts\buildsystems\vcpkg.cmake'
    if (-not (Test-Path -LiteralPath $toolchain)) { $toolchain = $null }
}
if (-not $toolchain) {
    $problems.Add('vcpkg nao encontrado (VCPKG_ROOT). Ele baixa a FreeType sozinho pelo vcpkg.json do projeto. Instale: git clone https://github.com/microsoft/vcpkg; .\vcpkg\bootstrap-vcpkg.bat; depois defina VCPKG_ROOT com o caminho.')
}

foreach ($w in $warnings) { Write-Warning $w }
if ($problems.Count -gt 0) {
    Write-Host ''
    Write-Host 'Faltam dependencias para compilar o Relatividade:' -ForegroundColor Yellow
    foreach ($p in $problems) { Write-Host "  - $p" }
    exit 1
}
Write-Host 'Dependencias OK.'
if ($Check) { exit 0 }

# ---------------------------------------------------------------------------
# Build
# ---------------------------------------------------------------------------
$buildDir = Join-Path $PSScriptRoot 'build'
if ($Clean -and (Test-Path -LiteralPath $buildDir)) {
    Write-Host 'Apagando build\'
    Remove-Item -LiteralPath $buildDir -Recurse -Force
}

if (-not (Test-Path -LiteralPath (Join-Path $buildDir 'build.ninja'))) {
    Write-Host 'Configurando (a primeira vez baixa as bibliotecas e leva alguns minutos)...'
    cmake --preset dev "-DCMAKE_TOOLCHAIN_FILE=$toolchain" "-DGLSLANG_VALIDATOR=$glslang"
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}
cmake --build --preset dev
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# ---------------------------------------------------------------------------
# Testes ou jogo
# ---------------------------------------------------------------------------
if ($Test) {
    ctest --preset dev
    exit $LASTEXITCODE
}

$exe = Join-Path $buildDir 'relatividade.exe'
$argsList = @('--renderer', $Renderer)
if ($NoAudio) { $argsList += '--no-audio' }
$argsList += $GameArgs
Write-Host "Rodando: build\relatividade.exe $($argsList -join ' ')"
& $exe @argsList
exit $LASTEXITCODE
