---
tipo: modulo
capa: shell
fuente: [apps/shell/src/dock.h, apps/shell/src/dock.cpp]
aliases: [Dock, DockPreview]
tags: [loom/shell]
---

# dock

El dock de ii, abajo en el centro. Reemplaza a la barra de tareas mientras Loom corre.

- **Apps:** fijadas (`dock-pins.tsv`) y abiertas, agrupadas por AppUserModelID igual que la barra de
  tareas ([[window_tracker]], [[window_utils]]). Iconos monocromos o a color.
- **Botón de inicio:** a la izquierda o a la derecha; su icono sale de [[start_icons]].
  - Abre [[start_menu]] (`on_apps`).
- **Alfiler:** fija el dock reservando una AppBar inferior ([[appbar]]).
  - Publica la banda reservada en [[shell_layout]] para que los paneles usen el hueco de al lado.
- **Aparece y se esconde:**
  - Aparece al pasar por el borde inferior (`EdgeStrip`, en [[edge_sliders]]) o con el escritorio
    vacío.
  - Se aparta ante una app a pantalla completa y ante el Inicio, la búsqueda o el centro de
    notificaciones de Windows.
- **Ampliación como en macOS:**
  - Curva cos² hasta 1,6× en 140 DIP; cada icono tiene su muelle `mag`.
  - **La ventana mide siempre lo de la ampliación.** Fuera del hover, `SetWindowRgn` limita el clic a
    la barra (`ApplyHitRegion`). Antes cambiaba de tamaño y dejaba un dock fantasma
    ([[Trampas conocidas]]).
- **Tamaño** (`dock_size`): transformación D2D. `U() = DpiScale()*size_`; las coordenadas del ratón
  se dividen entre `size_`.
- **Iconos iguales:** se recorta el margen transparente si el contenido ocupa menos del 88 %. Se piden
  a 2,4× de resolución.
- **`DockPreview`:** miniaturas DWM en vivo de las ventanas de una app, con botón de cerrar.
- **Navidad:** gorrito en el inicio y lucecitas encima ([[seasonal]]).
