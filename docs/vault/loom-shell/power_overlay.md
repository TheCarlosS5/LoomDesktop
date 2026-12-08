---
tipo: modulo
capa: shell
fuente:
  - apps/shell/src/power_overlay.h
  - apps/shell/src/power_overlay.cpp
aliases: [PowerOverlay, pantalla de apagado, Alt+F4]
tags: [loom/shell, loom/energia]
---

# `power_overlay`: pantalla centrada de opciones de energía

Superficie modal centrada tipo GNOME / Material 3 Expressive (`DCompWindow` con `height = monitor_h - 1`
para no activar detección de pantalla completa de Windows) que reemplaza el menú pequeño de apagado
del [[start_menu]] y el diálogo clásico de apagado al pulsar **`Alt + F4` sobre el escritorio**.

## Activación
- Botón de apagado en el pie del [[start_menu]] (`on_power_overlay`).
- **`Alt + F4` en el escritorio**: [[start_blocker]] intercepta `VK_F4` con `Alt` **únicamente** cuando la
  ventana activa raíz es `Progman` o `WorkerW` (las apps normales cierran con `Alt+F4` sin cambios) y
  inyecta el disparador `0x98`, registrado en [[hotkeys]] como `kHotkeyPowerOverlay` y `kHotkeyPowerOverlayAlt`.

## Interacción
- 5 tarjetas táctiles con muelles de hover independientes (`tile_hover_[5]`): **Bloquear (`L`)**,
  **Suspender (`S`)**, **Reiniciar (`R`)**, **Apagar (`P`, acento `error`)** y **Cerrar sesión (`O`)**.
- Navegación con flechas `Izquierda / Derecha / Tab` + `Enter`, atajos directos `L/S/R/P/O`, y cierre con
  `Esc`, clic fuera de la tarjeta o `WM_ACTIVATE (WA_INACTIVE)`.
- Adapta su material visual al preset `macOS / iOS Glass` (`SetMacOsMode`).
