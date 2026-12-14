param(
    [switch]$Portable,
    [switch]$Detailed,
    [switch]$Studio,
    [switch]$SkipTests
)
$ErrorActionPreference = 'Stop'
Push-Location -LiteralPath $PSScriptRoot
$vars = @('TEMP','TMP','TMPDIR','APPDATA','LOCALAPPDATA','XDG_CACHE_HOME','CCACHE_DIR','PYTHONUSERBASE')
$previous = @{}
foreach ($name in $vars) { $previous[$name] = [Environment]::GetEnvironmentVariable($name,'Process') }
try {
    $tmp = Join-Path $PSScriptRoot '.tmp'
    $cache = Join-Path $PSScriptRoot '.cache'
    $env:TMP = $env:TEMP = $env:TMPDIR = $tmp
    $env:XDG_CACHE_HOME = $cache
    $env:CCACHE_DIR = Join-Path $cache 'ccache'
    if ($env:APPDATA -and -not $env:PYTHONUSERBASE) {
        $env:PYTHONUSERBASE = Join-Path $env:APPDATA 'Python'
    }
    $env:LOCALAPPDATA = Join-Path $cache 'local'
    $env:APPDATA = Join-Path $cache 'roaming'
    $null = New-Item -ItemType Directory -Force -Path $tmp,$cache,$env:APPDATA,$env:LOCALAPPDATA
    if ($Studio) { $Detailed = $true }
    $native = if ($Portable) { 'OFF' } else { 'ON' }
    $dir = if ($Detailed) { 'build-hd' } else { 'build' }
    $hd = if ($Detailed) { 'ON' } else { 'OFF' }
    cmake -S . -B $dir -G Ninja "-DGRAND_DETAILED=$hd" -DCMAKE_BUILD_TYPE=Release "-DGRAND_NATIVE=$native" -DBUILD_TESTING=ON
    if ($LASTEXITCODE) { throw 'Configuration failed' }
    if ($Studio) {
        cmake --build $dir --target grand_studio --parallel
        if ($LASTEXITCODE) { throw 'Studio build failed' }
        $app = Join-Path $dir 'Resonant Grand.exe'
        if (-not $SkipTests) {
            $checkDir = Join-Path $tmp ('studio/check-' + [guid]::NewGuid().ToString('N'))
            & $app --selftest $checkDir | Out-Null
            if ($LASTEXITCODE) { throw "Studio checks failed. See $checkDir" }
        }
        Copy-Item -LiteralPath $app -Destination (Join-Path $PSScriptRoot 'Resonant Grand.exe') -Force
        Write-Output (Join-Path $PSScriptRoot 'Resonant Grand.exe')
        return
    }
    cmake --build $dir --parallel
    if ($LASTEXITCODE) { throw 'Build failed' }
    if (-not $SkipTests) {
        ctest --test-dir $dir --output-on-failure
        if ($LASTEXITCODE) { throw 'Tests failed' }
    }
} finally {
    foreach ($name in $vars) { [Environment]::SetEnvironmentVariable($name,$previous[$name],'Process') }
    Pop-Location
}
