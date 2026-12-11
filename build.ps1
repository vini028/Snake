<#
.SYNOPSIS
    Compila, testa, roda e limpa o Snake no Windows (PowerShell).

.DESCRIPTION
    Alvos:
      .\build.ps1          compila o jogo (mesmo que ".\build.ps1 build")
      .\build.ps1 test     compila e roda o teste automatico da logica
      .\build.ps1 run      compila (se precisar) e abre o jogo
      .\build.ps1 clean    apaga os executaveis gerados

    So recompila o que mudou: se nenhum .c/.h foi alterado desde a ultima
    compilacao, o executavel existente e reaproveitado.

    Para trocar o compilador, defina a variavel de ambiente CC
    (por exemplo: $env:CC = "clang").

.EXAMPLE
    .\build.ps1 test
#>
param(
    [ValidateSet('build', 'test', 'run', 'clean')]
    [string]$Target = 'build'
)

$ErrorActionPreference = 'Stop'

$Compiler    = if ($env:CC) { $env:CC } else { 'gcc' }
$CFlags      = @('-std=c11', '-Wall', '-Wextra', '-Werror', '-pedantic')
$Headers     = @('snake.h', 'platform.h', 'storage.h', 'audio.h')

$GameExe     = 'snake.exe'
$GameSources = @('main.c', 'snake.c', 'platform.c', 'storage.c', 'audio.c')
$GameLibs    = @('-lwinmm')   # waveOut (som), parte do Windows

$TestExe     = 'tests\fuzz.exe'
$TestSources = @('tests\fuzz.c', 'snake.c')

function Assert-Compiler {
    if (-not (Get-Command $Compiler -ErrorAction SilentlyContinue)) {
        throw "Compilador '$Compiler' nao encontrado. Instale o gcc (MinGW) e coloque-o no PATH."
    }
}

# True se o executavel existe e e mais novo que todos os arquivos de entrada.
function Test-UpToDate([string]$Output, [string[]]$Inputs) {
    if (-not (Test-Path $Output)) {
        return $false
    }
    $built = (Get-Item $Output).LastWriteTime
    foreach ($file in $Inputs) {
        if ((Get-Item $file).LastWriteTime -gt $built) {
            return $false
        }
    }
    return $true
}

# O Windows nao deixa sobrescrever um executavel em uso; avisa com clareza
# em vez de deixar o linker falhar com "Permission denied".
function Assert-NotRunning([string]$Exe) {
    $fullPath = Join-Path $PSScriptRoot $Exe
    $name = [System.IO.Path]::GetFileNameWithoutExtension($Exe)
    $running = Get-Process -Name $name -ErrorAction SilentlyContinue |
        Where-Object { $_.Path -eq $fullPath }
    if ($running) {
        throw "$Exe esta aberto (processo $($running[0].Id)). Feche-o antes de compilar."
    }
}

function Invoke-Compile([string]$Output, [string[]]$Sources, [string[]]$ExtraFlags, [string[]]$Libs = @()) {
    if (Test-UpToDate $Output ($Sources + $Headers)) {
        Write-Host "$Output ja esta atualizado."
        return
    }
    Assert-Compiler
    Assert-NotRunning $Output
    Write-Host "Compilando $Output..."
    & $Compiler @CFlags @ExtraFlags @Sources -o $Output @Libs
    if ($LASTEXITCODE -ne 0) {
        throw "Falha ao compilar $Output."
    }
}

function Build-Game {
    Invoke-Compile $GameExe $GameSources @() $GameLibs
}

function Build-Test {
    Invoke-Compile $TestExe $TestSources @('-I.')
}

Push-Location $PSScriptRoot
try {
    switch ($Target) {
        'build' {
            Build-Game
        }
        'test' {
            Build-Test
            & ".\$TestExe"
            exit $LASTEXITCODE
        }
        'run' {
            Build-Game
            & ".\$GameExe"
        }
        'clean' {
            foreach ($exe in @($GameExe, $TestExe)) {
                if (Test-Path $exe) {
                    Assert-NotRunning $exe
                    Remove-Item $exe
                    Write-Host "Removido: $exe"
                }
            }
        }
    }
}
catch {
    Write-Host "Erro: $($_.Exception.Message)" -ForegroundColor Red
    exit 1
}
finally {
    Pop-Location
}
