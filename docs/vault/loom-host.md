---
tipo: modulo
capa: host
fuente: [apps/host/src/main.cpp]
aliases: [supervisor]
tags: [loom/host]
---

# loom-host.exe

Supervisor pequeño (~2 MB):
- **Job Object:** lanza `loom-shell.exe` dentro de uno con `KILL_ON_JOB_CLOSE`. También usa
  `SILENT_BREAKAWAY_OK`: las apps abiertas desde Loom y el instalador de actualizaciones quedan fuera
  del job y no mueren con el shell.
- **Reinicios:** lo reinicia si se cae. Si se cae 3 veces en 60 s, primero intenta una
  **actualización de rescate** ([[updater]]) y, si no hay, se rinde y lo registra.
- **Vigilante de cuelgues:** cada 5 s sondea la barra del shell con
  `SendMessageTimeout(WM_NULL, 3 s)`. Tras ~35 s sin respuesta, lo termina y lo cuenta como caída.
- **Actualizaciones:**
  - código de salida `0x4C55` del shell, o un `pending.json` al arrancar: aplica la actualización
    (instalador silencioso o cambio de archivos portable) y vuelve a abrir Loom;
  - `--after-update`: espera a que el host anterior suelte su mutex;
  - código `0x4C52`: reinicia el shell y abre los ajustes.
- **Tras cada salida del shell:** restaura las ventanas que [[window_fx]] dejó ocultas
  (`RestoreFxGuard`).
- **Pánico:** registra `Ctrl+Alt+Shift+R` para matarlo.
- **Barra de tareas:** tras una caída o un cierre forzado, la restaura con
  `TaskbarHider::RestorePending()` ([[taskbar]]).

Ver [[Modelo de procesos]].
