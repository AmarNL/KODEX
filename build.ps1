# build.ps1 — Windows MSVC build & test script for KODEX
$ErrorActionPreference = "Stop"

New-Item -ItemType Directory -Force -Path build | Out-Null

$vcvars = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    if (Test-Path $vcvars) {
        $envOut = cmd.exe /c "`"$vcvars`" >nul 2>&1 && set"
        foreach ($line in $envOut) {
            if ($line -match "^([^=]+)=(.*)$") {
                [System.Environment]::SetEnvironmentVariable($matches[1], $matches[2], "Process")
            }
        }
    } else {
        throw "cl.exe not found in PATH and vcvars64.bat not found."
    }
}

Write-Host "Building kodexc.exe..."
cl.exe /nologo /O2 /std:c++20 /EHsc src\kodexc.cpp /Fe:build\kodexc.exe /Fo:build\kodexc.obj
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "Compiling examples\ultra_archive.kdx -> build\generated_codec.hpp..."
.\build\kodexc.exe examples\ultra_archive.kdx build\generated_codec.hpp
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "Building kodex_tests.exe..."
cl.exe /nologo /O2 /std:c++20 /EHsc /arch:AVX2 /I build tests\test_kodex.cpp /Fe:build\kodex_tests.exe /Fo:build\test_kodex.obj
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host "Running kodex_tests.exe..."
.\build\kodex_tests.exe
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
