# LoomDesktop Architecture

## 1. Three-Process Model

1. **`loom-host.exe` (~2 MB RAM, 0 GPU)**
   - Owns the Windows **Job Object** (`JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`) so no orphan shell processes survive if the host exits.
   - Registers the global panic hotkey (`Ctrl+Alt+Shift+R`) to terminate the shell immediately.
   - Applies crash-loop backoff (max 3 restarts in 60s) and, in later phases, manages `explorer.exe` taskbar/AppBar coordination.
2. **`loom-shell.exe` (~25–45 MB RAM, single GPU process)**
   - **UI Thread (STA):** Win32 message loop, `Yoga` flexbox layout, M3E damped springs, Direct2D 1.3 + DirectWrite + DirectComposition. **Never performs blocking I/O or COM queries.**
   - **System Thread (MTA):** WinRT/COM event subscriptions (media, notifications, virtual desktops, audio) wrapped with strict null-checks and `auto_revoke` tokens.
   - **Compute Pool:** WIC wallpaper decoding, `material-color-utilities` HCT quantization, app indexing.
   - **Cross-thread bridge:** Workers publish immutable state snapshots into lock-protected `StateMailbox<T>` instances and notify the UI thread via `PostMessageW(hwnd, WM_APP + 1, 0, 0)`.
3. **`loom-settings.exe` (0 MB when closed)**
   - Separate on-demand process for settings UI so configuration never bloats the resident shell.

## 2. Lazy GPU Surfaces & 0% Idle CPU

- Only always-visible surfaces (top bar, optional dock) keep a `IDXGISwapChain1` alive.
- Transient overlays (Quick Settings, Launcher, Overview, OSD) create their DirectComposition swapchains on demand and call `ReleaseGpuSurface()` shortly after hiding.
- `DCompWindow::RunMessageLoop()` sleeps via `GetMessageW` when `OnTick(dt)` reports no active springs, waking only on input, system state dirty messages, or timers.

## 3. WinRT Null-Safety & Crash Containment

- Every WinRT projection call is guarded against null return values (`loom::core::IsNotNull`) and wrapped against C++ exceptions (`TryWinRtCall`).
- `InstallCrashHandler()` registers `SetUnhandledExceptionFilter` to write `.dmp` minidumps into `%LOCALAPPDATA%\LoomDesktop\crashes\` alongside Release PDBs (`/Zi` + `/DEBUG:FULL`).
- No `CreateProcess` in runtime hot paths: all system helpers are statically linked via `loom_sys`.

## 4. Roadmap

- **Phase 0 (Done):** Repository scaffold, CMake/Ninja/CI, `loom_core`, `loom-host` Job Object supervisor.
- **Phase 1 (Done):** DirectComposition + Direct2D 1.3 + DirectWrite + Yoga + M3E spring/palette engine + interactive Pixel M3E status bar prototype.
- **Phase 2:** Multi-monitor `SHAppBarMessage` top bar, audio/brightness/virtual-desktops/keyrouter migrated from `ii-windows` `host/src/` into `loom_sys`.
- **Phase 3:** Lazy Quick Settings (morphing tiles, sliders, safe SMTC media card, WinRT notifications) + OSD.
- **Phase 4:** Floating Dock with cached DWM thumbnails + instant Pixel Search Launcher.
- **Phase 5:** Desktop M3E widgets (`WorkerW` layer), `loom-settings.exe`, and 2-hour SMTC churn / RAM-VRAM stress suite.
