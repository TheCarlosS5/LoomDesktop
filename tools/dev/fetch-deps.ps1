# Fetches pinned third-party C++ dependencies into third_party/ (Windows PowerShell 5.1+ compatible).
$ErrorActionPreference = 'Stop'

$root = Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
$thirdParty = Join-Path $root 'third_party'
New-Item -ItemType Directory -Force $thirdParty | Out-Null

function Invoke-GitChecked {
    param([string[]]$GitArgs)
    & git @GitArgs
    if ($LASTEXITCODE -ne 0) {
        throw "git $($GitArgs -join ' ') failed with exit code $LASTEXITCODE"
    }
}

# 1. Google material-color-utilities (Apache-2.0) — sparse checkout of /cpp/ and /LICENSE
$mcuDest = Join-Path $thirdParty 'material-color-utilities'
$mcuUrl = 'https://github.com/material-foundation/material-color-utilities.git'
$mcuCommit = '5b3618b16fdc3825e21d5679bafd144662088ea1'

$mcuHave = ''
if (Test-Path (Join-Path $mcuDest '.git')) {
    $mcuHave = (& git -C $mcuDest rev-parse HEAD 2>$null)
    if ($mcuHave) { $mcuHave = $mcuHave.Trim() }
}

if ($mcuHave -eq $mcuCommit) {
    Write-Output "material-color-utilities already at $mcuCommit"
} else {
    if (-not (Test-Path (Join-Path $mcuDest '.git'))) {
        New-Item -ItemType Directory -Force $mcuDest | Out-Null
        Invoke-GitChecked @('-C', $mcuDest, 'init', '-q')
        Invoke-GitChecked @('-C', $mcuDest, 'remote', 'add', 'origin', $mcuUrl)
    }
    Invoke-GitChecked @('-C', $mcuDest, 'sparse-checkout', 'set', '--no-cone', '/cpp/', '/LICENSE')
    Invoke-GitChecked @('-C', $mcuDest, 'fetch', '-q', '--depth', '1', '--filter=blob:none', 'origin', $mcuCommit)
    Invoke-GitChecked @('-C', $mcuDest, 'checkout', '-q', '--detach', $mcuCommit)
    $mcuHave = (& git -C $mcuDest rev-parse HEAD).Trim()
    if ($mcuHave -ne $mcuCommit) {
        throw "Unexpected material-color-utilities commit: $mcuHave"
    }
    Write-Output "Fetched material-color-utilities ($mcuCommit) -> $mcuDest"
}

# 2. Meta Yoga Flexbox engine (MIT) — pinned tag v3.2.1
$yogaDest = Join-Path $thirdParty 'yoga'
$yogaUrl = 'https://github.com/facebook/yoga.git'
$yogaTag = 'v3.2.1'

$yogaHave = ''
if (Test-Path (Join-Path $yogaDest '.git')) {
    $yogaHave = (& git -C $yogaDest describe --tags --exact-match 2>$null)
    if ($yogaHave) { $yogaHave = $yogaHave.Trim() }
}

if ($yogaHave -eq $yogaTag) {
    Write-Output "yoga already at $yogaTag"
} else {
    if (Test-Path $yogaDest) {
        Remove-Item -Recurse -Force $yogaDest
    }
    Invoke-GitChecked @('clone', '-q', '--depth', '1', '--branch', $yogaTag, $yogaUrl, $yogaDest)
    Write-Output "Fetched yoga ($yogaTag) -> $yogaDest"
}

# 3. Fonts used by the ii-style UI, pinned by commit and SHA-256:
#    Google Sans Flex (SIL OFL 1.1) and Material Symbols Rounded (Apache-2.0).
$fontsDest = Join-Path $thirdParty 'fonts'
New-Item -ItemType Directory -Force $fontsDest | Out-Null
$mdiCommit = '10ecc14790612ca8fd164e3f4ffe9c16fc50d5b7'
$gfCommit = '4662aa00aa3cbe69de11428b65ead922c2ab9683'
$fonts = @(
    @{ Name = 'MaterialSymbolsRounded.ttf'; Sha = '7E74E36533CCEE12C2B81E75BFCF3CCF123D3BB7E7E46D65D94445F23DB0C97C'
       Url = "https://raw.githubusercontent.com/google/material-design-icons/$mdiCommit/variablefont/MaterialSymbolsRounded%5BFILL,GRAD,opsz,wght%5D.ttf" },
    @{ Name = 'MaterialSymbols-LICENSE.txt'; Sha = '58D1E17FFE5109A7AE296CAAFCADFDBE6A7D176F0BC4AB01E12A689B0499D8BD'
       Url = "https://raw.githubusercontent.com/google/material-design-icons/$mdiCommit/LICENSE" },
    @{ Name = 'GoogleSansFlex.ttf'; Sha = 'A9AC770798857D5E8AC593CED42B22E40A7C08CEC98319F92B0ECCC2783A77BA'
       Url = "https://raw.githubusercontent.com/google/fonts/$gfCommit/ofl/googlesansflex/GoogleSansFlex%5BROND,opsz,slnt,wdth,wght%5D.ttf" },
    @{ Name = 'GoogleSansFlex-OFL.txt'; Sha = 'FC13D69F63E36D284B6E383D4D1463D8AD404F0AA065E57CF961252D51063137'
       Url = "https://raw.githubusercontent.com/google/fonts/$gfCommit/ofl/googlesansflex/OFL.txt" }
)
$ProgressPreference = 'SilentlyContinue'
foreach ($f in $fonts) {
    $out = Join-Path $fontsDest $f.Name
    if ((Test-Path $out) -and ((Get-FileHash $out -Algorithm SHA256).Hash -eq $f.Sha)) {
        Write-Output "$($f.Name) already present"
        continue
    }
    Invoke-WebRequest -UseBasicParsing $f.Url -OutFile $out
    $have = (Get-FileHash $out -Algorithm SHA256).Hash
    if ($have -ne $f.Sha) {
        Remove-Item $out -Force
        throw "Hash mismatch for $($f.Name): $have"
    }
    Write-Output "Fetched $($f.Name)"
}
