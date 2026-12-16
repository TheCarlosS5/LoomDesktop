---
tipo: modulo
capa: shell
fuente: [apps/shell/src/widgets.h, apps/shell/src/widgets.cpp, apps/shell/src/widget_draw.cpp]
aliases: [Widgets del escritorio, DesktopWidgets, WidgetEditor]
tags: [loom/shell]
---

# widgets: widgets del escritorio

Cada widget es su propia ventana (`WidgetWindow`), justo encima de la capa de iconos del escritorio:
queda por debajo de todas las apps.
- **Tipos:** `Clock` (13 estilos: digital, Pixel apilado, cookie M3, analógico minimal, 6 estilos
  inspirados en crDroid / LMOSystemUIClock con Doto, Albert Sans, Audiowide, Cabin Sketch, Playfair
  Display y Special Elite, y 3 HyperOS gigantes), `Photo`, `Resources`, `Music`, `Weather`, `Calendar`, `Profile` y `Timer`
  (pomodoro). Cada uno tiene estilos y escala (0,6–2×).
- **Primer arranque:** reloj de ii arriba a la derecha.
- **Datos:**
  - Configuración en `widgets.json`.
  - Clima: Open-Meteo, sin clave, solo con coordenadas.
  - Multimedia: [[media]]; letras: [[lyrics]].
  - Recursos: [[system_info]].
- **Dibujo:** cada tipo se dibuja en `widget_draw.cpp`. El perfil lleva gorrito en Navidad
  ([[seasonal]]).
- **Reloj con profundidad (#50):**
  - `DesktopWidgets` construye la escena de [[wallpaper_depth]] en un hilo. Una ventana solo de
    mensajes (`LoomDesktop.DepthSink`) la recibe y avisa a los relojes.
  - Se reconstruye con `SPI_SETDESKWALLPAPER`, al cambiar la resolución o el sello (revisado cada
    30 s, para presentaciones de fondos).
  - `WidgetWindow::DrawDepthLayer` corta la capa delantera para su rectángulo en pantalla. La guarda
    como bitmap hasta que cambie la escena, el sitio, la cobertura o el dispositivo de GPU.
  - Mientras se arrastra no se dibuja.
  - Solo en estilos sin tarjeta (`DepthStyle()`: 0, 1 y 10–12).
  - Los estilos HyperOS se dibujan en dos pasadas: dígitos, capa, y luego la fecha (`labels`), para
    que el paisaje nunca la tape.
  - Los dígitos son contornos de glifo de Bahnschrift Bold Condensed (`GetGlyphRunOutline`), unidos
    con `Outline()`.
  - Ajustes: `clockDepth`, `depthCover`, `clockTone` y `clockFont` ([[settings]]).
  - Las fuentes (`ClockFace`):
    - de Windows: Bahnschrift Bold Condensed, Bahnschrift Light y Segoe UI Variable Display Bold;
    - de Loom (v1.9.0, por [[type_engine]] `FontFace`): Google Sans Flex, Doto, Playfair Display,
      Audiowide, Syne y Space Grotesk.
  - La caché de contornos se invalida con el texto o la fuente.
- **Paralaje** (v1.9.0, #65, `SetParallax`, `TickParallax`):
  - un temporizador en la ventana de mensajes (250 ms; 33 ms mientras el cursor se mueve) calcula
    `parallax_`, de hasta 9 DIP en contra del puntero y suavizado;
  - solo cuando el primer plano es el escritorio (`Progman`/`WorkerW`) o Loom;
  - `OnRender` traslada el reloj (las dos pasadas) pero no `DrawDepthLayer`.
- **`FileText()` / `ReplaceAll(json)`** (v1.9.0, [[profiles]]):
  - `FileText()` es el `widgets.json` que escribe `Save()`.
  - `ReplaceAll(json)` cierra el editor, quita todos los widgets y guarda el JSON en `replacement_`.
    Un temporizador de 900 ms en la ventana de mensajes lo escribe y lo carga
    (`LoadReplacement`), cuando Explorer ya movió el área de trabajo. Mientras hay reemplazo
    pendiente, `Save()` no escribe.
- **`WidgetEditor`:** modo para colocarlos. Mientras dura, los widgets van al frente y se arrastran.
  Se abre desde [[settings_window]].
