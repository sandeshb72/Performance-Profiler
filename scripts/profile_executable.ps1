param(
    [Parameter(Mandatory = $true)]
    [string]$Executable,

    [string]$PinRoot = $env:PIN_ROOT,

    [string]$OutDir = (Join-Path $PSScriptRoot "..\output"),

    [UInt64]$TraceLimit = 200000,

    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$AppArgs
)

$ErrorActionPreference = "Stop"

if (-not $PinRoot) {
    throw "PIN_ROOT is not set. Pass -PinRoot C:\path\to\pin or set the PIN_ROOT environment variable."
}

if (-not (Test-Path -LiteralPath $Executable)) {
    throw "Executable not found: $Executable"
}

$RootDir = Resolve-Path (Join-Path $PSScriptRoot "..")
$PinToolDir = Join-Path $RootDir "pin_tool"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

$isWindowsHost = $env:OS -eq "Windows_NT"
$toolExt = if ($isWindowsHost) { ".dll" } else { ".so" }
$pinExe = if ($isWindowsHost) { Join-Path $PinRoot "pin.exe" } else { Join-Path $PinRoot "pin" }

if (-not (Test-Path -LiteralPath $pinExe)) {
    throw "Pin launcher not found at $pinExe"
}

$make = Get-Command make -ErrorAction SilentlyContinue
if (-not $make) {
    $make = Get-Command mingw32-make -ErrorAction SilentlyContinue
}
if (-not $make) {
    throw "Could not find make or mingw32-make in PATH."
}

& $make.Source -C $PinToolDir "PIN_ROOT=$PinRoot" "obj-intel64/perf_profiler$toolExt"
if ($LASTEXITCODE -ne 0) {
    throw "Pin tool build failed."
}

$tool = Join-Path $PinToolDir "obj-intel64\perf_profiler$toolExt"

& $pinExe `
    -t $tool `
    -o (Join-Path $OutDir "flat_profile.txt") `
    -csv (Join-Path $OutDir "function_profile.csv") `
    -trace (Join-Path $OutDir "bb_func_trace.csv") `
    -trace_limit $TraceLimit `
    -- $Executable @AppArgs

if ($LASTEXITCODE -ne 0) {
    throw "Profiling run failed."
}

Write-Host "Wrote:"
Write-Host "  $(Join-Path $OutDir "flat_profile.txt")"
Write-Host "  $(Join-Path $OutDir "function_profile.csv")"
Write-Host "  $(Join-Path $OutDir "bb_func_trace.csv")"

