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
  - Brillo ([[brightness]]).
  - Volumen, con el mezclador por app debajo ([[audio]]).
  - Micrófono.
- **Botones rápidos:** [[sidebar_right_quick]].
- **Notificaciones:** marcador de posición, porque las de Windows necesitan identidad de paquete.
  Muestra el sticker ([[stickers]]).
- **Grupo inferior:** calendario y tareas (`todo.json`).

**Detalles:**
- **Alturas medidas, nunca supuestas:** si la pantalla es baja, el grupo inferior se pliega en una
  fila y luego la columna se desplaza.
- **Ancho:** `width_ = 460 × right_panel%`. Usa `SidePanelArea` ([[shell_layout]]).
- **Brillo compartido:** el `BrightnessService` es el único del shell. [[edge_sliders]] lo usa a
  través de `BrightnessValue`/`SetBrightness`.
