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
