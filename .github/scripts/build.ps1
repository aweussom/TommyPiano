# Run from the repository root with the release toolchain on PATH.
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$env:TMP = $env:TEMP = $env:TMPDIR = Join-Path $PWD '.tmp'
$env:OPENBLAS_NUM_THREADS = '5'
$env:CXX = 'g++'
$env:RC = 'windres'
$null = New-Item -ItemType Directory -Force -Path $env:TEMP

foreach ($tool in 'g++','windres','objdump','ninja','cmake','python') {
    Get-Command $tool -CommandType Application | Select-Object -First 1 -ExpandProperty Source
}
if ((g++ -dumpmachine) -notmatch '^x86_64-w64-mingw32') { throw 'Expected MinGW-w64 x64' }

Write-Output '::group::Cross-compilation tools'
& "$PSScriptRoot/setup-sdk.ps1"
Write-Output '::endgroup::'

Write-Output '::group::Windows Studio, VST3, CLAP and universal macOS binaries'
python -B plugins/build.py win studio mac
python -B tests/check_win64.py
& '.\build-plugins\test.exe'
Write-Output '::endgroup::'

Write-Output '::group::Acoustic checks and engine tests'
python -B tests/check_cavity.py
python -B tests/mobility.py build-plugins/studio/generated/instrument_hd.inc
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON "-DPython3_EXECUTABLE=$((Get-Command python).Source)"
cmake --build build --parallel 3
ctest --test-dir build --output-on-failure --parallel 2
Write-Output '::endgroup::'

python -B -m plugins.package
python -B -m plugins.verify
python -B -m plugins.archive
