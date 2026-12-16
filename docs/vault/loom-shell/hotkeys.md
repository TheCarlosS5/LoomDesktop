---
tipo: modulo
capa: shell
fuente: [apps/shell/src/hotkeys.h, apps/shell/src/hotkeys.cpp]
aliases: [Atajos, Hotkeys]
tags: [loom/shell]
---

# hotkeys

Atajos globales con `RegisterHotKey`, sobre una ventana solo de mensajes.

| Atajo | Acción |
| --- | --- |
| Alt+Espacio | [[launcher]] |
| Win+Alt+A | [[sidebar_left]] |
| Win+Alt+N | [[sidebar_right]] |
| Win+Alt+I | [[settings_window]] |
| Ctrl+Win+Shift+W | [[wallpaper_carousel]] |
| Ctrl+Win+Shift+D | modo oscuro |
| Win+0x97 / Ctrl+0x97 | [[start_menu]]; los genera [[start_blocker]] |

- **Pantalla completa:** se liberan mientras hay una app a pantalla completa, para que el juego
  reciba esas teclas.
- **Conflictos:** si otra app ya usa una combinación, no se fuerza. Los ajustes muestran qué app la
  tiene.
- Windows conserva sus Win+letra.
- **`kHotkeyPanelWin` / `kHotkeyWidgetsWin` / `kHotkeyAiWin` (#52):** reciben los toques 0x9D/0x9E/0x9F
  de [[start_blocker]] y abren [[sidebar_right]], [[top_hub]] (Resumen) y [[sidebar_left]]. Se activan
  con `replaceStart` y `winShellKeys` ([[settings]]).
