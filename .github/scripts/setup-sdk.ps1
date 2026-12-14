# Run from the repository root on Windows. The same layout is used by plugins/build.py.
$ErrorActionPreference = 'Stop'
$cache = Join-Path $PWD '.cache/sdk'
$null = New-Item -ItemType Directory -Force -Path $cache

function Install-VerifiedArchive([string]$Name, [string]$Url, [string]$Digest) {
    $file = Join-Path $cache $Name
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) {
        curl.exe --proto '=https' --proto-redir '=https' --location --fail --silent --show-error --retry 3 --output "$file.part" $Url
        if ($LASTEXITCODE) { throw "Download failed for $Name" }
        Move-Item -LiteralPath "$file.part" -Destination $file
    }
    if ((Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash -ne $Digest) {
        throw "SHA-256 mismatch for $file"
    }
    python -B -m zipfile -e $file $cache
    if ($LASTEXITCODE) { throw "Cannot extract $Name" }
}

Install-VerifiedArchive 'zig.whl' `
    'https://files.pythonhosted.org/packages/9d/53/b15661c6f4442c0e1ec1223c17f7a47e5cc108cb171bbdadbc675479582d/ziglang-0.14.1-py3-none-win_amd64.whl' `
    'e4f7e089a44d5ce34181853a90cdb8456e63c6640f5d44b844a117055326c375'
Install-VerifiedArchive 'apple-sign.zip' `
    'https://github.com/indygreg/apple-platform-rs/releases/download/apple-codesign/0.29.0/apple-codesign-0.29.0-x86_64-pc-windows-msvc.zip' `
    '54bb500e2da7a8de02fcae0f331d1cac6e6d7173b4281042ff9c528ba3159aaa'
