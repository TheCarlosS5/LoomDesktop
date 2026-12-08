---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/tray_host.h, libs/sys/src/tray_host.cpp]
aliases: [TrayHost, bandeja, Shell_TrayWnd]
tags: [loom/sys]
---

# tray_host

El área de notificación propia de Loom.

**Cómo recibe los iconos:**
- `Shell_NotifyIcon` entrega los iconos a la primera ventana `Shell_TrayWnd` del orden en pantalla.
- Loom crea la suya delante de la de Explorer.
- Pide a todas las apps que vuelvan a añadir sus iconos (difusión `TaskbarCreated`).

**Se reenvía todo a Explorer**, así que su bandeja sigue completa y nada se pierde al salir. `WM_COPYDATA` siempre se reenvía de forma síncrona (`SendMessageTimeoutW`, nunca `PostMessageW`).

**Convivencia con AppBar (`ScopedYield`):**
- `SHAppBarMessage` crea memoria compartida (`SHAllocShared`) para el PID de la primera `Shell_TrayWnd`.
- Mientras Loom llama a `SHAppBarMessage` (en [[appbar]] y [[taskbar]]), `TrayHost::ScopedYield` baja momentáneamente la ventana de Loom detrás de la de Explorer y la vuelve a subir al terminar, para que Explorer procese `ABM_NEW` y `ABM_SETPOS` directamente ([[Trampas conocidas]] n.º 12).

**Mantenerse delante:**
- Un `SetWinEventHook` sobre Explorer (mostrar, ocultar y reordenar) devuelve la ventana de Loom al
  frente en el acto.
- Una comprobación cada 1 s.
- Una segunda difusión 3 s después de arrancar.
- Una nueva difusión, como mucho una vez por minuto, si algo se escapó ([[Trampas conocidas]] n.º 3).

**Mensajes que maneja:**
- `NIM_ADD`, `NIM_MODIFY`, `NIM_DELETE` y `NIM_SETVERSION`.
- `NIM_MODIFY` sobre un icono desconocido también lo añade.
- Los iconos propios de Explorer (volumen, red, batería) se omiten: la barra ya los muestra.

**Registro:** «Tray: icon …» por cada icono nuevo.

**UI:** [[tray_popup]].
