---
tipo: modulo
capa: shell
fuente: [apps/shell/src/settings_window.h, apps/shell/src/settings_window.cpp]
aliases: [Configuración de Loom, Ajustes, SettingsWindow]
tags: [loom/shell]
---

# settings_window: Configuración de Loom

Ventana de ajustes con el diseño de la app de ajustes de ii: un riel de navegación y páginas con
secciones, interruptores, opciones segmentadas y muestras de color.
- **Comportamiento:**
  - Todo se aplica al momento (`on_change` → [[shell-main]]).
  - Los controles se reparten en filas y la página se desplaza.
- **Páginas:**
  - **Estilo:** tema, color, esquema, contraste y **Tamaño de Loom** (`on_restart`).
  - **Barra:** reloj, esquinas, bandeja, bordes, ancho de los paneles y letras.
  - **Dock:** mostrar, monocromo, fijar, inicio a la izquierda, ampliar, tamaño e icono
    ([[start_icons]]).
  - **Extras:**
    - Sticker ([[stickers]]) y sonido de notificaciones ([[tones]]).
    - Tema de temporada ([[seasonal]]) y nieve ([[snow]]).
    - Editor de widgets ([[widgets]]).
    - Efectos de ventanas ([[window_fx]]): estilo y tres interruptores (abrir/cerrar, minimizar,
      ampliar; `kSwFxOpen/Min/Max`). Se desactivan si el estilo es «ninguno».
  - **Sistema:** barra de tareas, Inicio, atajos ([[hotkeys]]) y enlaces a Windows.
  - **Actualizar** (índice `kUpdatesPage`), conectada a [[update_manager]]:
    - tarjeta de estado con icono, título, detalle, versión y barra de progreso;
    - botones según el estado (`UpdateAction`): buscar, descargar, instalar, novedades, omitir,
      cancelar, todas las versiones;
    - novedades de la versión nueva y tres interruptores (`kSwUpdAuto/Install/Beta`);
    - `OpenUpdates()` abre directamente esta página (desde el toast).
  - **Acerca de:** versión de `loom_version.h`.
- **Selector de archivos:** para el sticker propio, el WAV y la foto.
- **Claves de las opciones:** las identifican constantes `kChoice*` y `kSw*`.
- **Ocultar la barra de tareas:** se aplica al momento ([[taskbar]]).
- **Escala de interfaz:** el shell llama `AllowSetForegroundWindow(ASFW_ANY)` antes de reiniciarse,
  para que la Configuración reabierta aparezca delante.
