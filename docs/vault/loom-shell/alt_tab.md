---
tipo: modulo
capa: loom-shell
fuente:
  - apps/shell/src/alt_tab.h
  - apps/shell/src/alt_tab.cpp
aliases:
  - AltTabSwitcher
  - Selector Alt+Tab
tags:
  - shell
  - dcomp
  - dwm
  - alttab
---

# `alt_tab` (`AltTabSwitcher`)

Selector nativo de ventanas para `Alt + Tab` y `Alt + Shift + Tab` con miniaturas GPU en vivo (`DwmRegisterThumbnail`) y estilos **Material 3 Expressive** y **macOS / iOS Liquid Glass**.

## Flujo de interacción

1. `[[start_blocker]]` intercepta `Alt + Tab` sin tragar nunca la liberación de `Alt`.
2. En la primera pulsación emite `kAltTabTriggerVk` (`0x9A`) vía `[[hotkeys]]`, lo que otorga a `loom-shell.exe` permiso de primer plano del núcleo de Windows (`WM_HOTKEY`).
3. Pulsaciones posteriores (`Tab`, `Shift+Tab`, `Left`, `Right`, `Esc`, `Alt UP`) se envían con `PostMessageW` (`kWmAltTabStep`, `kWmAltTabCommit`, `kWmAltTabCancel`) sin bloquear el gancho de teclado.
4. `CollectWindows()` filtra ventanas con `sys::IsAppWindow`, coloca la ventana activa en el índice `0` y ordena ventanas normales antes que utilidades `WS_EX_TOPMOST`.
5. Al soltar `Alt` (o hacer clic en una miniatura), `Commit()` activa la ventana seleccionada con `SetForegroundWindow` + `SwitchToThisWindow` antes de ocultar el selector.

## Configuración

Activado por defecto (`replaceAltTab` en `[[settings]]`, configurable en `Configuración → Sistema`).
