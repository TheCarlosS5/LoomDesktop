---
tipo: modulo
capa: shell
fuente: [libs/sys/include/loom/sys/notifications.h, libs/sys/src/notifications.cpp, apps/shell/src/notification_toasts.h, apps/shell/src/notification_toasts.cpp]
aliases: [NotificationToasts, NotificationService]
tags: [loom/shell, loom/sys]
---

# notifications

Sistema nativo de notificaciones flotantes estilo Pixel y centro de notificaciones en vivo de LoomDesktop.

## Servicio (`NotificationService` — `libs/sys`)
- **Fuente real de Windows 11:** lee `%LOCALAPPDATA%\Microsoft\Windows\Notifications\wpndatabase.db` en modo solo lectura (`SQLITE_OPEN_READONLY`) cargando dinámicamente `C:\Windows\System32\winsqlite3.dll`, sin empaquetado MSIX ni privilegios elevados.
- **0% CPU en reposo:** vigila la carpeta con `FindFirstChangeNotificationW` + temporizador de debounce de 90 ms dentro de `ServiceThread`.
- **Resolución y seguridad:** siembra `last_id_` al arrancar para no re-disparar notificaciones antiguas, parsea nodos `<text>` del payload XML con decodificación de entidades, resuelve el nombre legible desde `HandlerAssets` y el icono real vía `ShellItemIcon`, y publica `NotificationUpdate{incoming, history}` en `StateMailbox`.

## Superficie flotante (`NotificationToasts` — `apps/shell`)
- **Supresión reversible de banners nativos de Windows 11:** `SetWinEventHook` detecta exclusivamente la `Windows.UI.Core.CoreWindow` de banner de `ShellExperienceHost.exe` (`"Notificación nueva"` / `"New notification"`), la oculta mediante `ShowWindowAsync(SW_HIDE)` mientras Loom cubre las notificaciones y dispara `NotificationService::TriggerPoll()` al instante (con reintentos WAL). Se restaura automáticamente al salir, entrar en pantalla completa o desactivar la opción.
- `DCompWindow` `WS_EX_NOACTIVATE` + `topmost` con región táctil `SetWindowRgn` exacta por tarjeta y `ReleaseGpuSurface()` al vaciarse (0% CPU / 0 MB VRAM en reposo).
- **Texto sin cortes (#51):** título en hasta 2 líneas y cuerpo en hasta 4, siempre líneas enteras
  (`TypeEngine::ClampedLayout`); lo que no cabe termina en «…». La tarjeta mide lo que mide su texto.
  En el panel derecho ([[sidebar_right]]) el cuerpo usa hasta 3 líneas.
- **Física e interacción:** muelles a 60/120 fps para entrada, reacomodo vertical de pila (`y`) y gesto 1:1 de deslizar horizontalmente o hacia arriba (en `TopCenter`) para descartar; pausa de cuenta regresiva (5.4 s) al pasar el ratón con botón `×`; clic derecho descarta; clic izquierdo abre el centro de notificaciones (`[[sidebar_right]]`) o Ajustes de actualización.
- **Regla universal de personalización:** responde a paleta HCT (`[[ii_bar]]`), modo oscuro/claro, preset **M3E** (píldora de 28 DIP con lavado tonal e insignia circular) o **macOS Liquid Glass** (vidrio con squircle), transparencia global (`SurfaceFill` con suelo mínimo de legibilidad), `fonts::kMain`, escala UI, Modo Juego (`SetReducedMotion`) y pausa en pantalla completa.
- **Ajustes (`[[settings_window]]` → Extras):** activar/desactivar (`notifications_enabled`), 3 posiciones (`Arriba centro (Pixel)` por defecto, `Arriba derecha` y `Abajo derecha` en `notifications_pos`) y botón `Probar notificación`.

Si llegan varias tandas antes del siguiente dibujo, se conservan los avisos pendientes y la instantánea más reciente del historial.
