---
tipo: modulo
capa: shell
fuente: [apps/shell/src/sidebar_right.h, apps/shell/src/sidebar_right.cpp]
aliases: [Panel derecho, SidebarRight]
tags: [loom/shell]
---

# sidebar_right: panel derecho

Ajustes rápidos de ii. Se abre con un clic en el lado derecho de la barra o en el reloj, o con
Win+Alt+N.

**Contenido, de arriba abajo:**
- **Cabecera:** tiempo encendido, editar botones (lápiz), ajustes de Loom, bloquear y apagar
  ([[power]]).
- **Deslizadores:**
  - Volumen, con el mezclador por app debajo ([[audio]]).
  - Brillo ([[brightness]]).
  - Micrófono.

  El botón ☰ (`SlidersToggle`) los **pliega en una sola fila**. `sliders_reveal_` anima la altura y las
  filas plegadas se desvanecen y dejan de recibir clics. Se guarda como `@sliders collapsed` en
  `quick-tiles.txt` (issue #28).
- **Botones rápidos:** [[sidebar_right_quick]] (en páginas de dos filas).
- **Notificaciones** ([[notifications]]): historial real de Windows, estilo Pixel (issue #28).
  - Cada tarjeta se **arrastra de lado para descartarla**. `NotifAnim` lleva un resorte `dx` que sigue
    al puntero y un resorte `height` que cierra el hueco. Si se suelta antes de un 30 % del ancho,
    vuelve.
  - `×` al pasar el ratón; «Limpiar» las barre todas con la misma animación.
  - Rueda y barra de desplazamiento (`notif_scroll_`).
  - Descartadas: `notifications-hidden.txt` (primera línea: «limpiado hasta el id»; luego un id por
    línea).
  - Sin notificaciones muestra el sticker ([[stickers]]).
- **Grupo inferior:** calendario y tareas (`todo.json`).

**Detalles:**
- **Alturas medidas, nunca supuestas:** si la pantalla es baja, el grupo inferior se pliega en una
  fila y luego la columna se desplaza.
- **Ancho:** `width_ = 460 × right_panel%`. Usa `SidePanelArea` ([[shell_layout]]).
- **Brillo compartido:** el `BrightnessService` es el único del shell. [[edge_sliders]] lo usa a
  través de `BrightnessValue`/`SetBrightness`.
