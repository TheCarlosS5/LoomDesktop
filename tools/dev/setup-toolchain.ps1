# Installs the C++20 Windows toolchain for LoomDesktop via winget.
# Run in an elevated PowerShell prompt if UAC prompts are required.
$ErrorActionPreference = 'Stop'

if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
    throw "winget is required to install the toolchain automatically."
}

$packages = @(
    @{
        Id       = 'Microsoft.VisualStudio.2022.BuildTools'
        Args     = @('--override', '--wait --passive --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended')
        Desc     = 'Visual Studio 2022 Build Tools (MSVC + Windows 11 SDK)'
    },
    @{
        Id       = 'LLVM.LLVM'
        Args     = @()
        Desc     = 'LLVM / clang-cl'
    },
    @{
        Id       = 'Kitware.CMake'
        Args     = @()
        Desc     = 'CMake'
    },
    @{
        Id       = 'Ninja-build.Ninja'
        Args     = @()
        Desc     = 'Ninja build system'
    }
)

foreach ($pkg in $packages) {
    Write-Output "Installing $($pkg.Desc) ($($pkg.Id))..."
    $wingetArgs = @(
        'install', '--id', $pkg.Id,
        '--exact', '--accept-source-agreements', '--accept-package-agreements'
    ) + $pkg.Args
    & winget @wingetArgs
    if ($LASTEXITCODE -ne 0) {
        Write-Warning "winget exited with code $LASTEXITCODE for $($pkg.Id). If already installed, you can ignore this."
    }
}

Write-Output ""
Write-Output "Toolchain setup complete. Open a new terminal (or VS Developer PowerShell) and run:"
Write-Output "  powershell -ExecutionPolicy Bypass -File tools\dev\fetch-deps.ps1"
Write-Output "  cmake --preset clang-release"
Write-Output "  cmake --build --preset clang-release"
