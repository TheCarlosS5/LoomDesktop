---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/system_info.h, libs/sys/src/system_info.cpp]
aliases: [ResourceState, BatteryState]
tags: [loom/sys]
---

# system_info

- **Batería:** lectura instantánea más `RegisterPowerSettingNotification`.
- **Recursos** (CPU, RAM, archivo de paginación): muestra cada 3 s en el hilo de servicio y publica
  solo si cambia un porcentaje redondeado.
- **Usado por:** la [[ii_bar]] y el widget de recursos ([[widgets]]).
