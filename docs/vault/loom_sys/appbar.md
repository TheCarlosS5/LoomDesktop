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
- **Ceder a Explorer:** cada llamada a `SHAppBarMessage` usa `TrayHost::ScopedYield` ([[tray_host]])
  para no interceptar sus propios mensajes de AppBar.
- **Re-registro automático:** recuerda el `HWND` de Explorer; si Explorer se reinicia, vuelve a
  registrar la AppBar al reposicionar.
- **Avisos:** `ABN_POSCHANGED` y `ABN_FULLSCREENAPP` llegan por `kCallbackMessage`.
- **Si Loom muere:** Explorer suelta la reserva.
- **Explorer reiniciado (v1.7.1):** [[ii_bar]] y [[dock]] escuchan `TaskbarCreated` y se reposicionan;
  sin eso las reservas se perdían y las ventanas maximizadas quedaban debajo.
