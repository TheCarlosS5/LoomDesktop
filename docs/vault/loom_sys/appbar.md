---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/appbar.h, libs/sys/src/appbar.cpp]
aliases: [AppBar]
tags: [loom/sys]
---

# appbar

`AppBar`: la forma documentada (`SHAppBarMessage`) de reservar un borde de la pantalla. Las ventanas
maximizadas se paran ahí.
- **Reservas:** `ReserveTop` ([[ii_bar]]) y `ReserveBottom` ([[dock]] fijo).
- **Avisos:** `ABN_POSCHANGED` y `ABN_FULLSCREENAPP` llegan por `kCallbackMessage`.
- **Si Loom muere:** Explorer suelta la reserva.
