param(
    [Parameter(Mandatory = $true)]
    [string]$Source,

    [string]$PinRoot = $env:PIN_ROOT,

    [string]$OutDir = (Join-Path $PSScriptRoot "..\output"),

    [UInt64]$TraceLimit = 200000,

    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$AppArgs
)

$ErrorActionPreference = "Stop"

if (-not (Test-Path -LiteralPath $Source)) {
    throw "Source file not found: $Source"
}

$RootDir = Resolve-Path (Join-Path $PSScriptRoot "..")
$BuildDir = Join-Path $RootDir "build\profiler"
New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null

$resolvedSource = Resolve-Path -LiteralPath $Source
$extension = [System.IO.Path]::GetExtension($resolvedSource.Path).ToLowerInvariant()
$baseName = [System.IO.Path]::GetFileNameWithoutExtension($resolvedSource.Path)
$exeSuffix = if ($env:OS -eq "Windows_NT") { ".exe" } else { "" }
$exe = Join-Path $BuildDir "$baseName$exeSuffix"

switch ($extension) {
    ".c" {
        $compiler = if ($env:CC) { $env:CC } else { "gcc" }
        & $compiler -std=c11 -g -O0 -fno-inline -fno-omit-frame-pointer $resolvedSource.Path -o $exe
    }
    ".cc" {
        $compiler = if ($env:CXX) { $env:CXX } else { "g++" }
        & $compiler -std=c++17 -g -O0 -fno-inline -fno-omit-frame-pointer $resolvedSource.Path -o $exe
    }
    ".cpp" {
        $compiler = if ($env:CXX) { $env:CXX } else { "g++" }
        & $compiler -std=c++17 -g -O0 -fno-inline -fno-omit-frame-pointer $resolvedSource.Path -o $exe
    }
    ".cxx" {
        $compiler = if ($env:CXX) { $env:CXX } else { "g++" }
        & $compiler -std=c++17 -g -O0 -fno-inline -fno-omit-frame-pointer $resolvedSource.Path -o $exe
    }
    default {
        throw "Unsupported source extension: $extension"
    }
}

if ($LASTEXITCODE -ne 0) {
    throw "Compilation failed."
}

& (Join-Path $PSScriptRoot "profile_executable.ps1") `
    -Executable $exe `
    -PinRoot $PinRoot `
    -OutDir $OutDir `
    -TraceLimit $TraceLimit `
    -- @AppArgs

