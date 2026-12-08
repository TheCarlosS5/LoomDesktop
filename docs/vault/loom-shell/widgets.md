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
- **Tipos:** `Clock` (10 estilos: digital, Pixel apilado, cookie M3, analógico minimal y 6 estilos
  inspirados en crDroid / LMOSystemUIClock con Doto, Albert Sans, Audiowide, Cabin Sketch, Playfair
  Display y Special Elite), `Photo`, `Resources`, `Music`, `Weather`, `Calendar`, `Profile` y `Timer`
  (pomodoro). Cada uno tiene estilos y escala (0,6–2×).
- **Primer arranque:** reloj de ii arriba a la derecha.
- **Datos:**
  - Configuración en `widgets.json`.
  - Clima: Open-Meteo, sin clave, solo con coordenadas.
  - Multimedia: [[media]]; letras: [[lyrics]].
  - Recursos: [[system_info]].
- **Dibujo:** cada tipo se dibuja en `widget_draw.cpp`. El perfil lleva gorrito en Navidad
  ([[seasonal]]).
- **`WidgetEditor`:** modo para colocarlos. Mientras dura, los widgets van al frente y se arrastran.
  Se abre desde [[settings_window]].
