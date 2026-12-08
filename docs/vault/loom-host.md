---
tipo: modulo
capa: host
fuente: [apps/host/src/main.cpp]
aliases: [supervisor]
tags: [loom/host]
---

# loom-host.exe

Supervisor pequeño (~2 MB):
- **Job Object:** lanza `loom-shell.exe` dentro de uno con `KILL_ON_JOB_CLOSE`.
- **Reinicios:** lo reinicia si se cae. Si se cae 3 veces en 60 s, se rinde y lo registra.
- **Pánico:** registra `Ctrl+Alt+Shift+R` para matarlo.
- **Barra de tareas:** tras una caída o un cierre forzado, la restaura con
  `TaskbarHider::RestorePending()` ([[taskbar]]).

Ver [[Modelo de procesos]].
