---
tipo: modulo
capa: shell
fuente: [apps/shell/src/update_manager.h, apps/shell/src/update_manager.cpp]
aliases: [UpdateManager, Actualizaciones automáticas]
tags: [loom/shell, loom/updates]
---

# update_manager: actualizaciones en el shell

Máquina de estados del actualizador dentro de `loom-shell`. Usa [[updater]] para el trabajo real.

- **Estados:** Idle, Checking, UpToDate, Available, Downloading, Ready, Applying, Error.
- **Hilos:** el trabajo (red, disco, hash) va en un hilo propio con COM MTA y bandera de cancelación.
  Los resultados vuelven al hilo de la interfaz por una ventana solo de mensajes
  (`LoomDesktop.Updater`).
- **Cuándo:**
  - primera búsqueda a los 40 s;
  - luego cada 4 h;
  - cada 60 s mira si el PC lleva 20 min sin usarse y `quiet_now()` (sin pantalla completa, Modo
    Juego ni música): entonces instala.
- **Ajustes:** `updateAuto`, `updateAutoInstall`, `updateBeta`, `updateSkip` ([[settings]]).
- **Callbacks** (conectados en [[shell-main]]):
  - `on_ready`: toast de Loom (`loom.update`) que abre la página Actualizar ([[notifications]]);
  - `on_apply`: `PostQuitMessage(0x4C55)` para que [[loom-host]] aplique;
  - `on_changed`: refresca [[settings_window]].
- **Al arrancar:** si existe `pending.json`, queda como «lista para instalar». Si hay `result.json`,
  muestra «Loom se actualizó a X» o el error.
- **Reintento (v1.7.1):** una comprobación automática o una descarga fallida programa `kTimerRetry` a
  los 10 min (sin internet al arrancar, Wi-Fi tardío).
