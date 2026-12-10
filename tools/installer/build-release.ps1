param(
    # Defaults to the version in CMakeLists.txt (the one compiled into the .exe files and
    # compared by Loom's updater): keep them identical.
    [string]$Version = "",
    [string]$BuildDir = (Join-Path $PSScriptRoot "..\..\build\clang-release")
)

$ErrorActionPreference = "Stop"
$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..\..")).Path
if (-not $Version) {
    $m = Select-String -Path (Join-Path $RepoRoot "CMakeLists.txt") -Pattern 'project\(LoomDesktop VERSION ([0-9.]+)'
    $Version = $m.Matches[0].Groups[1].Value
}
$BuiltVersion = (Get-Item (Join-Path $BuildDir "loom-shell.exe")).VersionInfo.ProductVersion
if ($BuiltVersion -and $BuiltVersion -ne $Version) {
    throw "loom-shell.exe is version $BuiltVersion but the release is ${Version}: rebuild after bumping CMakeLists.txt."
}
$BuildDir = (Resolve-Path $BuildDir).Path
$OutDir = Join-Path $RepoRoot "out"
$StageDir = Join-Path $OutDir "release-stage"

if (-not (Test-Path (Join-Path $BuildDir "loom-shell.exe"))) {
    throw "Missing loom-shell.exe in $BuildDir. Build with cmake --build --preset clang-release first."
}
if (-not (Test-Path (Join-Path $BuildDir "loom-host.exe"))) {
    throw "Missing loom-host.exe in $BuildDir. Build with cmake --build --preset clang-release first."
}
if (-not (Test-Path (Join-Path $BuildDir "assets\fonts\GoogleSansFlex.ttf"))) {
    throw "Missing bundled fonts in $BuildDir\assets\fonts."
}

New-Item -ItemType Directory -Path $OutDir -Force | Out-Null
if (Test-Path $StageDir) { Remove-Item $StageDir -Recurse -Force }
New-Item -ItemType Directory -Path $StageDir -Force | Out-Null
New-Item -ItemType Directory -Path (Join-Path $StageDir "docs") -Force | Out-Null

Copy-Item (Join-Path $BuildDir "loom-host.exe") $StageDir -Force
Copy-Item (Join-Path $BuildDir "loom-shell.exe") $StageDir -Force
Copy-Item (Join-Path $BuildDir "assets") $StageDir -Recurse -Force
Copy-Item (Join-Path $RepoRoot "LICENSE") $StageDir -Force
Copy-Item (Join-Path $RepoRoot "docs\GUIA.md") (Join-Path $StageDir "docs\GUIA.md") -Force

$Leeme = @"
LoomDesktop $Version — Material 3 Expressive Desktop Shell para Windows 11
==========================================================================

Inicio rápido:
  - Ejecuta loom-host.exe (recomendado: supervisa el shell y restaura la
    barra de tareas automáticamente si ocurre algún problema).
  - O ejecuta loom-shell.exe directamente.

Atajos esenciales:
  - Alt + Space              : Buscador y calculadora
  - Ctrl + Win + Shift + W   : Carrusel de fondos de pantalla (local + Konachan + Wallhaven)
  - Win + Alt + A / N        : Panel izquierdo (IA + Imágenes) / Panel derecho (ajustes rápidos)
  - Win + Alt + I            : Configuración y personalización de LoomDesktop
  - Ctrl + Win + Shift + D   : Cambiar modo oscuro / claro
  - Clic en reloj / música   : Hub superior M3E (Resumen, Música, Rendimiento)
  - Ctrl + Alt + Shift + Q   : Salir limpiamente y restaurar la barra de tareas de Windows
  - Ctrl + Alt + Shift + R   : Pánico (desde loom-host)

Recuperación:
  - Si alguna vez desaparece la barra de tareas de Windows, ejecuta:
      loom-shell.exe --restore-taskbar

Más información en docs\GUIA.md o https://github.com/TheCarlosS5/LoomDesktop
"@
Set-Content -Path (Join-Path $StageDir "LEEME.txt") -Value $Leeme -Encoding UTF8

# 1. Portable ZIP
$PortableZip = Join-Path $OutDir "LoomDesktop-Portable-$Version.zip"
if (Test-Path $PortableZip) { Remove-Item $PortableZip -Force }
Compress-Archive -Path (Join-Path $StageDir "*") -DestinationPath $PortableZip -CompressionLevel Optimal
Write-Host "Created portable zip: $PortableZip"

# 2. Inno Setup Installer
$IsccCandidates = @(
    (Join-Path $env:LOCALAPPDATA "Programs\Inno Setup 6\ISCC.exe"),
    "C:\Program Files (x86)\Inno Setup 6\ISCC.exe",
    "C:\Program Files\Inno Setup 6\ISCC.exe"
)
$Iscc = $IsccCandidates | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $Iscc) {
    throw "Inno Setup 6 (ISCC.exe) not found. Install via: winget install JRSoftware.InnoSetup"
}

$IssPath = Join-Path $PSScriptRoot "LoomDesktop.iss"
& $Iscc "/DAppVersion=$Version" "/DStageDir=$StageDir" "/DOutputDir=$OutDir" $IssPath
if ($LASTEXITCODE -ne 0) {
    throw "ISCC.exe failed with exit code $LASTEXITCODE"
}

$InstallerExe = Join-Path $OutDir "LoomDesktop-Setup-$Version.exe"
if (-not (Test-Path $InstallerExe)) {
    throw "Expected installer was not produced: $InstallerExe"
}
Write-Host "Created installer: $InstallerExe"

# 3. SHA-256 checksums
$SumsPath = Join-Path $OutDir "SHA256SUMS.txt"
$Lines = foreach ($f in @($InstallerExe, $PortableZip)) {
    $h = (Get-FileHash -Path $f -Algorithm SHA256).Hash.ToLowerInvariant()
    "$h  $(Split-Path $f -Leaf)"
}
Set-Content -Path $SumsPath -Value $Lines -Encoding ASCII
Write-Host "Created checksums: $SumsPath"
Get-Content $SumsPath
