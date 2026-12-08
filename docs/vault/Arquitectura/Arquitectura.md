---
tipo: concepto
tags: [loom/arquitectura]
---

# Arquitectura

```
loom-host.exe ──(Job Object, reinicio)──► loom-shell.exe
                                              │
            ┌─────────────────────────────────┼──────────────────────────────┐
         hilo UI (STA)                    hilos de servicio (MTA)      Windows
   ventanas DCompWindow:            sys::*Service sobre ServiceThread   (AppBar, Shell_NotifyIcon,
   barra, dock, paneles, Inicio…    audio, red, media, ventanas…         hooks, WinRT, registro)
            ▲                                  │
            └──── StateMailbox + kWmStateDirty ┘
```

- **Procesos:** [[Modelo de procesos]].
- **Hilo de UI:**
  - Todas las superficies heredan de `DCompWindow` ([[Motor de ventanas]]).
  - Duermen al 0 % de CPU cuando nada se anima.
  - Nunca bloquean: no hacen E/S ni COM entre procesos.
- **Servicios:** cada uno vive en `loom_sys` ([[loom_sys]]) y publica instantáneas inmutables al hilo
  de UI ([[Hilos y StateMailbox]]).
- **Composición:** [[shell-main]] crea todas las ventanas y las conecta con callbacks `on_*` (no hay
  bus global).
  - La barra ([[ii_bar]]) es la dueña de los servicios compartidos (`Services`).
  - La barra reparte los cambios: tema, audio, pantalla completa, primer plano.
- **Tema:** el fondo de pantalla da un color semilla, de ahí sale la paleta M3, y de la paleta sale
  el color de cada ventana ([[Tema y colores]]).
- **Ajustes:** `LoomSettings` en `settings.json` ([[settings]]).
  - Se aplican en vivo desde `settings_window.on_change`, en [[shell-main]] (lambda `apply_look`).
- **Convivencia:** [[Convivencia con Windows]] explica cómo se oculta la barra de tareas, el Inicio
  y la bandeja sin romper Windows.
