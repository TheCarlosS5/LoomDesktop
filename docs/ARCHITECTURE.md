# LoomDesktop Architecture

## 1. Three-Process Model

1. **`loom-host.exe` (~2 MB RAM, 0 GPU)**
   - Owns the Windows **Job Object** (`JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE`) so no orphan shell processes survive if the host exits. The job also sets `JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK`: apps the user opens from Loom (and the update installer) are **not** in the job and survive a shell restart.
   - Registers the global panic hotkey (`Ctrl+Alt+Shift+R`) to terminate the shell immediately.
   - Applies crash-loop backoff (max 3 restarts in 60s). On the third crash it first tries a **rescue update** (see §6).
   - **Hang watchdog:** every 5 s it probes the shell's bar window with `SendMessageTimeout(WM_NULL, SMTO_ABORTIFHUNG, 3 s)`; after ~35 s without an answer it terminates the shell (`0xDEAD0001`) and treats it as a crash. After any shell exit it restores the taskbar (`TaskbarHider::RestorePending`) and windows WindowFX had hidden (`RestoreFxGuard`).
   - Exit codes from the shell: `0x4C55` ("LU") = apply the pending update; `0x4C52` ("LR") = restart and reopen settings.
2. **`loom-shell.exe` (~25–45 MB RAM, single GPU process)**
   - **UI Thread (STA):** Win32 message loop, `Yoga` flexbox layout, M3E damped springs, Direct2D 1.3 + DirectWrite + DirectComposition. **Never performs blocking I/O or COM queries.**
   - **System Thread (MTA):** WinRT/COM event subscriptions (media, notifications, virtual desktops, audio) wrapped with strict null-checks and `auto_revoke` tokens.
   - **Compute Pool:** WIC wallpaper decoding, `material-color-utilities` HCT quantization, app indexing.
   - **Cross-thread bridge:** Workers publish immutable state snapshots into lock-protected `StateMailbox<T>` instances and notify the UI thread via `PostMessageW(hwnd, WM_APP + 1, 0, 0)`.
3. **`loom-settings.exe` (0 MB when closed)**
   - Separate on-demand process for settings UI so configuration never bloats the resident shell.

## 2. Lazy GPU Surfaces, Universal Personalization & 0% Idle CPU

- **Mandatory Universal Personalization Rule:** Every surface, panel, popup, context menu, widget, pill, or overlay added to `loom-shell` MUST hook into the full personalization pipeline:
  1. Dynamic HCT palette (`iis::Colors`) and dark/light updates (`bar.on_theme`).
  2. Visual preset (`M3E` vs `macOS Liquid Glass` via `SetMacOsMode` / `Painter::GlassPanel`).
  3. Global surface transparency (`m3e::SetSurfaceTransparency` / `SurfaceFill` / `SurfaceOpacity()`), keeping foreground text/icons crisp at 100% opacity.
  4. Dynamic font family (`fonts::kMain` / `ui_font`) and UI scale (`LoomDpiForMonitor` / `LoomDpi`).
  5. Reduced-motion Game Mode (`m3e::SetReducedMotion`), seasonal accents where applicable, and fullscreen suppression (both exclusive and borderless fullscreen; full-monitor click-through overlays must use `monitor_h - 1` to avoid false `ABN_FULLSCREENAPP`).
- Only always-visible surfaces (top bar, optional dock) keep a `IDXGISwapChain1` alive.
- Transient overlays (Quick Settings, Launcher, Overview, OSD) create their DirectComposition swapchains on demand and call `ReleaseGpuSurface()` shortly after hiding.
- `DCompWindow::RunMessageLoop()` sleeps via `GetMessageW` when `OnTick(dt)` reports no active springs, waking only on input, system state dirty messages, or timers.

## 3. WinRT Null-Safety & Crash Containment

- Every WinRT projection call is guarded against null return values (`loom::core::IsNotNull`) and wrapped against C++ exceptions (`TryWinRtCall`).
- `InstallCrashHandler()` registers `SetUnhandledExceptionFilter` to write `.dmp` minidumps into `%LOCALAPPDATA%\LoomDesktop\crashes\` alongside Release PDBs (`/Zi` + `/DEBUG:FULL`).
- No `CreateProcess` in runtime hot paths: all system helpers are statically linked via `loom_sys`.

## 4. Coexisting with Windows

LoomDesktop takes the *look* of end-4's illogical-impulse (ii) and draws it with its own engine; it
does not replace or patch Windows' shell:

- The optional Loom Alt+Tab switcher receives session IDs from the keyboard hook. UI cleanup
  clears only the matching ID. The switcher keeps a full window list and registers DWM thumbnails
  for one page at a time. A timer checks for a missed Alt release while the panel is open.
- The bar reserves its edge with the documented AppBar API
  (`SHAppBarMessage`), so maximized windows end below it.
- The one exception: while Loom runs, Explorer's primary taskbar is hidden so the ii dock takes its place
  (`TaskbarHider`: taskbar auto-hide on, `Shell_TrayWnd` hidden, re-hidden on `TaskbarCreated` and when
  Explorer shows it; secondary-monitor taskbars stay, auto-hidden). A helper window keeps watching:
  `WM_SETTINGCHANGE(SPI_SETWORKAREA)` plus a 2 s timer for the first 2 minutes re-apply auto-hide if
  Explorer (at sign-in) or the user turns it off. Otherwise the work area reserves the taskbar strip again
  and the dock floats above an empty band. The new choice is written to `taskbar-restore`. If Explorer is
  not up yet, hiding waits for `TaskbarCreated`. After an Explorer restart the bar and dock re-register
  their AppBars on `TaskbarCreated`, because Explorer forgets them. The setting applies live from
  Settings. The user's original setting is saved to `%LOCALAPPDATA%\LoomDesktop\taskbar-restore`
  before anything changes and restored on exit, from the crash handler, by `loom-host` when the shell
  dies, on the next start, or with `loom-shell --restore-taskbar`. `--keep-taskbar` opts out. Tray icons
  are not visible meanwhile (Loom has no tray yet).
- The dock starts with the apps pinned to Windows' taskbar (their shortcuts in `User Pinned\TaskBar`,
  in taskbar order) until its pins are changed.
- No Explorer internals: virtual desktops are read from Explorer's registry values (watched with
  `RegNotifyChangeKeyValue`) plus `IVirtualDesktopManager`; switching sends Windows' own Ctrl+Win+Arrow.
- No system hotkey is intercepted. Loom's own shortcut: `Ctrl+Alt+Shift+Q` quits the shell.
- Until Loom has its own panels, the bar opens Windows' equivalents (quick settings, notification
  center, Task View, Snipping Tool).
- Desktop widgets are ordinary tool windows kept just above the window that hosts the desktop icons
  (Progman, or the WorkerW holding `SHELLDLL_DefView`): re-pinned in `WM_WINDOWPOSCHANGING` and when
  the desktop takes the foreground; topmost only while the editor is open. The desktop menu entry
  "Personalizar Loom" is a plain `HKCU\Software\Classes\DesktopBackground\Shell` verb, written at
  start and deleted on exit; it runs `loom-shell --customize`, which posts to the running shell.
- Depth clock (HyperOS-style, `loom::sys::depth`): the wallpaper is rendered as Windows shows it (WIC,
  `WallpaperStyle`/`TileWallpaper`, background color), depth comes from Depth Anything V2 Small (int8
  ONNX, Apache-2.0, optional 27 MB download pinned by revision and SHA-256) run through in-box WinML
  (`Windows.AI.MachineLearning`, DirectX device first, CPU fallback), or from a sky segmentation when
  the model is absent. Depth maps are cached per wallpaper stamp. For a clock's screen rectangle a
  depth plane is chosen (the nearest `cover` fraction, never below the Otsu sky level) and the
  foreground is cut with a guided filter, then drawn over the digits and under the date labels.
  A worker thread builds the scene; a message-only window hands it back and rebuilds on
  `SPI_SETDESKWALLPAPER` or a stamp change (30 s check).
- Windows Glass layout (`layout: "flipped"`, `g_flipped` in `shell_layout.h`): the bar reserves the
  bottom edge (`AppBar::ReserveBottom`) with bottom screen corners, and the dock reserves and slides
  from the top (zoom off). Popups anchored to either (Start, hub, dock previews and menus, tray
  tooltips and overflow, the corner pill) open towards the work area. Switching is live
  (`ApplyLayout()` on the bar, dock and pill).
- Welcome wizard (`welcome_wizard.*`): a topmost full-screen overlay shown when `setupDone` is false
  (new installs; an older settings file counts as set up) or on `loom-shell --welcome`. Every choice
  goes through Settings' `on_change` path, so it is applied live and saved; "Skip" re-applies the
  settings it opened with. Whole-desktop looks live in `presets.*`, shared with Settings › Style.
- Panels that take the focus (Start, launcher, sidebars, settings) remember the foreground window
  of the other process they were opened over (`DCompWindow::ShowActivated`) and hand the focus back
  in `Hide()` while still in front, so the first Alt+Tab after `Esc` switches apps instead of only
  re-focusing the one behind. Skipped for 4 s after Loom launched something
  (`core::NoteLaunch`/`LaunchedRecently`, `loom/core/activity.h`), so a just-opened app keeps it.
- The notification sound option writes `HKCU\AppEvents\Schemes\Apps\.Default\Notification.Default\.Current`
  (default value, `REG_SZ` unless the path has `%variables%`). The user's value is read with
  `RRF_NOEXPAND` and saved in `settings.json` before the first change; "Windows" writes it back.
  Loom's tones are synthesized at runtime into `sounds\` (`apps/shell/src/tones.*`).
- Sticker gallery GIFs (`apps/shell/src/stickers.*`) are third-party fan art: downloaded at runtime
  from GIPHY/Tenor into `stickers\`, checked for a `GIF8` header and decoded before use, never
  shipped in the repository.
- The color picker is a fullscreen topmost window excluded from capture
  (`SetWindowDisplayAffinity(WDA_EXCLUDEFROMCAPTURE)`), so its `BitBlt` of the screen never sees its
  own magnifier.
- **UI scale** (`m3e::SetUiScale`, Settings → Style): every window asks `m3e::LoomDpiForMonitor`
  instead of `GetDpiForMonitor`, and `WM_DPICHANGED` goes through `m3e::LoomDpi`, so one factor
  (70–175 %) multiplies Windows' own scaling. Changing it restarts the shell
  (`PostQuitMessage`, then `CreateProcess` with `--open-settings` after the single-instance mutex is
  released).
- **Dock band** (`apps/shell/src/shell_layout.h`): while the dock is pinned it publishes the AppBar
  band it reserved (`g_dock_reserve`) and its visible pill (`g_dock_bar`). `SidePanelArea()` lets a
  side panel whose card does not overlap the pill extend down over that band.
- **Snow** (`apps/shell/src/snow.*`): one click-through topmost layer, one pixel shorter than the
  monitor (a topmost window of exactly the monitor's size makes Explorer send `ABN_FULLSCREENAPP`,
  which would hide the bar and the dock). It runs on a 33 ms timer, not the compositor clock, and
  scans `EnumWindows` every 0.35 s for window top edges. Snow heaps per 3 px column with a slope rule.
  Design ideas from RainProject (GPLv3); none of its code is used.
- **Image sites** (`apps/shell/src/booru.*`): one table of providers. Keys are DPAPI secrets
  `images-<id>`; a missing required key short-circuits the request, and a 401/403 asks for one.
- If the shell exits or crashes, nothing stays hidden or broken: Explorer drops the AppBar
  reservation with the window, and the taskbar is restored as described above.

## 5. Event-driven services (`loom_sys`)

| Service | Source | Wakes on |
| --- | --- | --- |
| Active window | `SetWinEventHook` (foreground, restore, title of the focused process) | events |
| Virtual desktops | registry + `IVirtualDesktopManager` | registry change, focus change |
| Media | WinRT `GlobalSystemMediaTransportControlsSessionManager` | session/property events |
| Audio | Core Audio `IAudioEndpointVolumeCallback`, `IMMNotificationClient` | volume/mute/device events |
| Volume mixer | `IAudioSessionManager2` sessions on the default speaker | re-read every 2 s only while the right sidebar shows it |
| Brightness | WMI `WmiMonitorBrightness(Methods)` (built-in panel), DDC/CI VCP 0x10 (external monitor) | own thread, newest value wins; read when the sidebar opens |
| Radios | `Windows.Devices.Radios` (Wi-Fi, Bluetooth switches) | `StateChanged` events |
| App catalog | `shell:AppsFolder` via `IEnumShellItems`, icons via `IShellItemImageFactory` | own STA thread; refreshed when the launcher opens (at most every 10 min), icons on demand |
| Start replacement | `WH_KEYBOARD_LL` hook thread (`sys::StartBlocker`) + 0x97 / Ctrl+0x97 and recovery 0x9C; Win+Q/S (0x99), Win+A/N (0x9D), Win+W (0x9E), Win+C (0x9F), Win+R (0x3A), Win+X (0x3B, Loom's `QuickLinkMenu`) and Win+V (0x3C, Loom's clipboard history, which pastes into the app in front) become taps of unassigned keys that Loom registers | unhooked on exit, crash (dies with the process) or when turned off in settings; other Win+key combinations are replayed untouched |
| System tray | `sys::TrayHost`: a hidden top-most window of class `Shell_TrayWnd` above Explorer's receives `Shell_NotifyIcon`'s `WM_COPYDATA` (`NOTIFYICONDATA` with 32-bit handles), then the `TaskbarCreated` broadcast makes apps re-add their icons | every message is also forwarded to Explorer's tray (it stays complete if Loom exits or crashes); app-bar and private taskbar messages go to Explorer unchanged; icons adopted from `NIM_MODIFY` when an app ignores `TaskbarCreated`; z-order re-checked every 10 s and after Explorer restarts |
| Global shortcuts | `RegisterHotKey` on a message-only window (`apps/shell/src/hotkeys.*`): Alt+Space, Win+Alt+A/N/I, Ctrl+Win+Shift+D | unregistered while `ABN_FULLSCREENAPP` says a full-screen app is in front, and on exit; never forced if another app owns a combination; Alt+Space can be turned off in settings |
| Settings | `%LOCALAPPDATA%\LoomDesktop\settings.json` (`LoomSettings`) | written on every change; applied live by `main.cpp` |
| Network | `NotifyNetworkConnectivityHintChange`, WLAN notifications | connectivity/signal events |
| Wi-Fi networks | Native Wifi (`WlanScan`, `WlanGetAvailableNetworkList`, `WlanSetProfile`, `WlanConnect`) | ACM notifications; rescans every 10 s only while the list is shown |
| Bluetooth devices | `DeviceWatcher` on paired classic + LE association endpoints; audio connect/disconnect via `KSPROPSETID_BtAudio` one-shot properties on the endpoint's KS filter | watcher events, started when the right sidebar first opens |
| Cover art | the media session's `Thumbnail()` stream decoded with WIC (512 px) | once per song (up to 4 tries) |
| Weather | Open-Meteo geocoding (city typed by the user) + forecast by coordinates, keyless | when a weather widget is added, then every 30 min |
| Lyrics | LRCLIB (`/api/get`, then `/api/search`) through `HttpStart`; opt-in (`lyrics` setting) | once per song, cached for the session |
| Battery | `RegisterPowerSettingNotification` | power events |
| CPU / RAM / page file | `GetSystemTimes`, `GlobalMemoryStatusEx`, PDH | 3 s coalescable timer (as ii) |
| App windows (dock) | `RegisterShellHookWindow` (`HSHELL_*`), shell item icons via `IShellItemImageFactory` | shell notifications, 80 ms debounce |

The shared MTA service thread handles background work. Snapshots reach the UI
thread through StateMailbox and PostMessageW(kWmStateDirty). Each mailbox posts one wakeup
until the UI consumes the snapshot. DCompWindow owns queued UI callbacks until dispatch or
window destruction. The catalog and brightness workers retain their own state if shutdown
reaches the three-second timeout while waiting for an external component.

## 6. Automatic updates

Version source of truth: `project(LoomDesktop VERSION x.y.z)` in `CMakeLists.txt` → generated `loom_version.h` (`cmake/loom_version.h.in`) → code, both `.rc` files, About page. `build-release.ps1` refuses a build whose `ProductVersion` differs; CI checks that `LoomDesktop.iss` matches.

| Piece | Where | Role |
| --- | --- | --- |
| `loom::sys::update` | `libs/sys/.../updater.*` | Pure logic, no UI: semver parse/compare (with pre-release), GitHub releases API over WinHTTP (generic `LoomDesktop/0.1` user agent), asset choice by install kind (`unins*.exe` next to the exe = installer; otherwise portable), streamed download to `%LOCALAPPDATA%\LoomDesktop\updates\*.part` with BCrypt SHA-256 while writing, `pending.json` / `result.json`, `LaunchInstaller`, `ApplyPortable` |
| `UpdateManager` | `apps/shell/src/update_manager.*` | Shell-side state machine (Idle, Checking, UpToDate, Available, Downloading, Ready, Applying, Error). Worker thread (COM MTA) with cancel flag; results marshalled to the UI thread through a message-only window. Timers: first check 40 s after start, then every 4 h; idle install after 20 min idle when no fullscreen, game mode or media |
| Settings → Updates | `settings_window.cpp` | Status card, progress, notes, actions, preferences (`updateAuto`, `updateAutoInstall`, `updateBeta`, `updateSkip`) |
| Apply | `apps/host/src/main.cpp` | On exit code `0x4C55` (or at host start when `pending.json` exists) re-verifies the hash, then installer: silent per-user Inno Setup run outside the job (`CREATE_BREAKAWAY_FROM_JOB`) with `/LOOMUPDATE=1`, whose `[Run]` entry relaunches `loom-host --after-update`; portable: `tar -xf` into a stage folder, rename each live file to `*.old`, copy in, roll back on any failure, relaunch. Max 3 attempts per version |

Trust rules: only `https://github.com/TheCarlosS5/LoomDesktop/releases/download/` URLs; the asset's API `digest` and `SHA256SUMS.txt` must agree when both exist; a release without any checksum is never installed. Releases must therefore keep the asset names `LoomDesktop-Setup-X.Y.Z.exe`, `LoomDesktop-Portable-X.Y.Z.zip` and ship `SHA256SUMS.txt`.

Rescue: when the shell crash-loops (3 crashes in 60 s) and `updateAuto` is not off, the host checks for a newer release itself and applies it before giving up.

## 7. Roadmap

- **Phase 0 (Done):** Repository scaffold, CMake/Ninja/CI, `loom_core`, `loom-host` Job Object supervisor.
- **Phase 1 (Done):** DirectComposition + Direct2D + DirectWrite engine, springs, M3 palette.
- **Phase 2 (In progress):** ii top bar on the primary monitor: AppBar, screen corners, active window,
  resources, media, virtual desktops, clock, utility buttons, battery, audio/network indicators,
  wallpaper-driven theme with animated transitions; scrolling the left side changes brightness. Next:
  multi-monitor, popups/tooltips, Bluetooth indicator, workspace app icons.
- **Phase 3 (in progress):** Left sidebar done (from the bar's left side): Gemini chat (streaming SSE over
  WinHTTP, key stored with DPAPI, `/key /model /temp /prompt /clear`, Markdown replies) and an anime booru
  browser (yande.re, Konachan, Danbooru; safe-rated posts only; justified image rows). Right sidebar done
  (from the bar's right side and clock; it replaces the links to Windows' flyouts, which stayed stuck open
  with the taskbar hidden): uptime, settings/lock/power actions, brightness/volume/mic sliders, Wi-Fi,
  Bluetooth, mute, mic, keep-awake and dark-mode toggles, per-app volume mixer, calendar and to-do list
  (`todo.json`). Layout is measured: on short screens the bottom group folds into one row, and when the
  user expands it anyway the column scrolls; sections never overlap. Windows notifications need package
  identity (`UserNotificationListener`), so that tab is a placeholder for now. ii's OSD (volume and
  brightness pill under the bar) shows for changes Loom makes with the bar's wheel. Loom settings
  panel (ii settings app layout): theme source/accent, all nine MCU scheme variants, contrast, clock
  format, screen corners, utility buttons, dock visibility/monochrome/pin, taskbar hiding, launcher
  hotkey.
- **Phase 4 (dock done):** ii dock floating above the Windows taskbar: pinned + running apps grouped by
  AppUserModelID (as the taskbar groups them), monochrome icons, window-count dots, live DWM thumbnail
  previews with close buttons, pin mode reserving its own AppBar, hover/empty-desktop reveal, pins in
  `%LOCALAPPDATA%\LoomDesktop\dock-pins.tsv`. The dock slides away while Windows' Start, search or
  notification center has the focus (`ActiveWindowInfo::shell_overlay`), since Windows places them where
  the taskbar would be. Launcher done: ii's overview search on Alt+Space (the dock's start button opens Loom's Start): All-apps entries, calculator (`loom_core` `calc`, unit
  tested), run command, web search and `/` actions, with ii's prefixes. Next: the overview's window and
  workspace grid, drag to reorder.
- Loom's Start shares the launcher's catalog, icons and asynchronous STA worker. StartRows builds
  the app, file, system and search views. Recent documents are read from Windows shortcuts without
  resolving links or using their arguments. Pins stay in start-pins.tsv.
  StartBlocker holds both Win edges until a shortcut is known. A bare tap triggers 0x97 on the
  emitter thread. Ctrl+Esc can also trigger Ctrl+0x97. Recovery uses a separate 0x9C foreground
  grant, checks the overlay handle and gesture sequence again and never toggles the panel.
- Loom's system tray (`libs/sys/.../tray_host.*`, `apps/shell/src/tray_popup.*`): ii's SysTray in the
  bar (20 px icons, desaturated with a 10% overlay when monochrome, "•" separator, `expand_more` overflow
  popup with a `ceil(sqrt(n))` grid, inverse-surface tooltips). Clicks are posted to the app's callback
  message as Explorer does (`NOTIFYICON_VERSION_4`: anchor in `wParam`, event + id in `lParam`; older:
  id/event), with `AllowSetForegroundWindow` so menus take focus; `Shell_NotifyIconGetRect` answers with
  the icon's place in the bar. Drag and drop (Windows 11 style) reorders icons and moves them between
  the bar and the popup: the bar owns the drag (the popup reports its own drags in screen
  coordinates), previews the drop by re-arranging the lists, and saves the order per app
  (`TrayItem::ident`, executable + icon id) in `tray-pins.tsv`. Loom's own `FindWindow("Shell_TrayWnd")` calls go through
  `FindExplorerTrayWindow()`, which skips its own window.
- The dock's start button can show a Material Symbols glyph or a brand logo (`apps/shell/src/start_icons.*`,
  Simple Icons paths, CC0) drawn with `m3e::BuildSvgPath` (SVG path data to a cached `ID2D1PathGeometry`,
  `Painter::SvgPath`).
- **Phase 5:** Desktop widgets, `loom-settings.exe`, long-run RAM/VRAM stress suite.
