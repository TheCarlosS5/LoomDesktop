---
tipo: concepto
tags: [loom/arquitectura]
---

# Modelo de procesos

1. **`loom-host.exe`** ([[loom-host]]):
   - Lanza `loom-shell.exe` dentro de un Job Object (`KILL_ON_JOB_CLOSE`), así que el shell nunca
     queda huérfano.
   - Lo reinicia si se cae, con un límite de reintentos.
   - Registra `Ctrl+Alt+Shift+R` para matarlo.
2. **`loom-shell.exe`** ([[loom-shell]]): un solo proceso con un hilo de UI y varios hilos de
   servicio ([[Hilos y StateMailbox]]).
3. Los ajustes **no** son un proceso aparte: `ARCHITECTURE.md` planeaba un `loom-settings.exe`, pero
   la ventana de ajustes vive dentro del shell ([[settings_window]]).

**Instancia única:**
- Un mutex en [[shell-main]] impide abrir dos shells.
- El cambio de [[Escalado de la interfaz]] reinicia el shell: libera el mutex y lanza otro
  `loom-shell.exe --open-settings`.

**Argumentos de `loom-shell.exe`:**
- `--keep-taskbar`: no ocultar la barra de tareas.
- `--restore-taskbar`: solo devolverla y salir.
- `--open-settings`: abrir los ajustes al arrancar.

**Salir:** `Ctrl+Alt+Shift+Q`.
