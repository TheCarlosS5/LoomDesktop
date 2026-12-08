# LoomDesktop

Native **Material 3 Expressive (M3E)** desktop environment for Windows 11, written from scratch in **C++20 + Direct2D 1.3 + DirectWrite + DirectComposition**.

> Born from the lessons of `ii-windows`. The visual design follows end-4's
> [illogical-impulse](https://github.com/end-4/dots-hyprland) (ii); the engine and code are LoomDesktop's own,
> written from scratch for Windows. LoomDesktop is not affiliated with end-4 or dots-hyprland.
>
> LoomDesktop **coexists** with Windows: Alt+Tab and notifications stay, and the bar reserves its
> space through the official AppBar API. While it runs, the Windows taskbar is hidden and the ii dock
> replaces it (start with `--keep-taskbar` to keep it); the taskbar comes back on exit, even after a
> crash. Quit the shell with `Ctrl+Alt+Shift+Q`; if the taskbar is ever missing, run
> `loom-shell --restore-taskbar`. `Alt+Space` opens Loom's search; while Loom runs, the Win key and Ctrl+Esc open Loom's own Start
> instead of Windows' (Win+key shortcuts keep working; turn it off in Loom settings). Background apps'
> tray icons show in the bar (Loom's own notification area; Explorer's keeps a full copy).

## Documentation

- [docs/GUIA.md](docs/GUIA.md): user guide (Spanish): shortcuts, panels, launcher prefixes, files.
- [docs/BITACORA.md](docs/BITACORA.md): development log (Spanish): what changed, why, how it was verified.
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): engine, services and roadmap.
- [docs/vault/](docs/vault/00%20Inicio.md): Obsidian vault (Spanish), one linked note per module plus
  architecture, rules for agents and known pitfalls. Open the folder as a vault; start at `00 Inicio`.

## Architecture Targets

- **Memory:** ~25–50 MB resident RAM, < 30 MB VRAM in idle (lazy GPU surfaces freed when panels close).
- **Startup:** < 400 ms cold start (native binary, zero QML/JS runtime or shader precompilation).
- **Idle CPU:** 0.0% (message-loop sleep via `MsgWaitForMultipleObjects` / `GetMessageW` whenever all M3E springs settle).
- **Motion & Color:** Interruptible M3E damped harmonic springs (`Spatial` & `Effects`), variable fonts via DirectWrite, and live wallpaper-driven HCT palettes via Google's `material-color-utilities`.

## Repository Layout

```text
LoomDesktop/
├── third_party/
│   ├── compat/                   # Minimal Abseil stand-ins for material-color-utilities
│   ├── material-color-utilities/ # Fetched by tools/dev/fetch-deps.ps1 (Apache-2.0)
│   └── yoga/                     # Fetched by tools/dev/fetch-deps.ps1 (MIT)
├── libs/
│   ├── core/                     # Structured logging, minidumps, StateMailbox, WinRT guards
│   ├── sys/                      # Native Windows services (monitors, DPI, WIC wallpaper + MCU)
│   └── m3e/                      # DirectComposition window, M3E springs, palette, Yoga, widgets
├── apps/
│   ├── host/                     # loom-host.exe (Job Object supervisor, panic hotkey)
│   └── shell/                    # loom-shell.exe (Pixel M3E status bar & desktop surfaces)
├── tests/                        # CTest unit tests (springs, M3E palette, calculator)
└── tools/dev/                    # Dependency fetcher & toolchain installer
```

## Building on Windows

1. **Install the C++20 toolchain** (Visual Studio 2022 Build Tools, LLVM/clang-cl, CMake, Ninja):
   ```powershell
   powershell -ExecutionPolicy Bypass -File tools\dev\setup-toolchain.ps1
   ```
2. **Fetch pinned third-party dependencies** (`material-color-utilities`, `yoga`, and the fonts
   Google Sans Flex (OFL) and Material Symbols Rounded (Apache-2.0); the dock's optional brand logos
   come from Simple Icons (CC0) and are vendored in `apps/shell/src/start_icon_paths.inc`):
   ```powershell
   powershell -ExecutionPolicy Bypass -File tools\dev\fetch-deps.ps1
   ```
3. **Configure, build, and test:**
   ```powershell
   cmake --preset clang-release
   cmake --build --preset clang-release
   ctest --preset clang-release --output-on-failure
   ```
   Or push to GitHub to build automatically via `.github/workflows/build.yml`.
