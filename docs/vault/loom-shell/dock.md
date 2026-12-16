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
  - Publica la banda reservada en [[shell_layout]] y avisa por `on_layout_changed` a [[sidebar_left]]
    y [[sidebar_right]] para que se recoloquen si cambian el ancho o el estado fijado.
  - Mientras está fijado, oculta la franja de borde inferior (`edge_`).
- **Aparece y se esconde:**
  - Aparece al pasar por el borde inferior (`DockEdgeTrigger`) o con el escritorio vacío.
  - Se aparta ante una app a pantalla completa y ante el Inicio, la búsqueda o el centro de
    notificaciones de Windows.
- **Ampliación como en macOS y ajuste automático:**
  - Curva cos² hasta 1,6× en 140 DIP; cada icono tiene su muelle `mag`.
  - Si hay muchas apps y el ancho superaría el monitor, `UpdateFitScale` reduce automáticamente la
    escala efectiva (`eff_scale_ <= size_`, hasta 0,25×) y atenúa la ampliación (`mag_gain_`) según el
    espacio libre, evitando que los extremos se salgan de la pantalla.
  - **La ventana mide siempre lo de la ampliación (acotada al monitor).** Fuera del hover,
    `SetWindowRgn` limita el clic a la barra (`ApplyHitRegion`). Antes cambiaba de tamaño y dejaba un
    dock fantasma ([[Trampas conocidas]]).
- **Tamaño** (`dock_size`): transformación D2D. `U() = DpiScale()*eff_scale_`; las coordenadas del
  ratón se dividen entre `eff_scale_`.
- **Iconos iguales:** se recorta el margen transparente si el contenido ocupa menos del 88 %. Se piden
  a 2,4× de resolución.
- **`DockPreview`:** miniaturas DWM en vivo de las ventanas de una app, con botón de cerrar.
- **Navidad:** gorrito de Santa en el botón de inicio ([[seasonal]]).
- **Explorer reiniciado (v1.7.1):** en `TaskbarCreated` vuelve a reservar el borde inferior ([[appbar]]).

SavePins guarda los anclajes con WriteTextFile para conservar la copia anterior si falla la escritura.
- **Forma de los iconos** (v1.9.0, #63, `SetIconShape`): original, círculo, squircle o cuadrado
  redondeado. `DrawIconPlate` pinta la placa (tonal en M3E, blanca en macOS) y el icono va dentro, al
  62–68 %.
  - El squircle es una superelipse unitaria (n = 5) en una `ID2D1PathGeometry` en caché por
    generación de GPU, escalada con la transformación.
