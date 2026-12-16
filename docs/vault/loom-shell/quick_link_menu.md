---
tipo: modulo
capa: shell
fuente:
  - apps/shell/src/quick_link_menu.h
  - apps/shell/src/quick_link_menu.cpp
aliases: [QuickLinkMenu, Win+X, menú de enlaces rápidos]
tags: [loom/shell]
---

# `quick_link_menu`: menú de enlaces rápidos (`Win+X`)

El menú de `Win+X` de Windows, hecho por Loom (#61, v1.9.0). [[start_blocker]] convierte `Win+X` en
0x3B, que [[hotkeys]] recibe y llama a `Toggle()`.

- **Filas de Windows:**
  - abren `ms-settings:`: Aplicaciones instaladas, Opciones de energía, Sistema, Conexiones de red,
    Configuración;
  - abren `.msc`: Visor de eventos, Administrador de dispositivos, Administración de discos,
    Administración de equipos;
  - Terminal y Terminal (administrador, con `runas`): `wt.exe`, o `powershell.exe` si
    `SearchPathW` no lo encuentra;
  - Administrador de tareas y Explorador.
- **Filas de Loom** (callbacks de `main`; una fila sin callback no aparece):
  - Buscar y Ejecutar: [[launcher]], esta última con `$`;
  - Apagar: [[power_overlay]];
  - Escritorio: `CornerPill::ToggleShowDesktop`;
  - Configuración de Loom: [[settings_window]].
- **Teclado:** flechas, Inicio, Fin, Enter, Espacio y Esc. Cada fila lleva su letra en una pastilla,
  las mismas que subraya Windows (F, O, V, Y, M, W, K, G, I, A, T, N, E, S, R, U, D; L para Loom).
- **Posición:** alineado con el extremo izquierdo del dock (`g_dock_bar`, donde está su Inicio). Con
  [[shell_layout]] `g_flipped` cuelga bajo el dock de arriba.
- **Estilo:** M3E (sombra, `SurfaceFill`) o cristal macOS, igual que el menú del [[dock]]. Se cierra al
  perder el foco.
