---
tipo: modulo
capa: shell
fuente: [apps/shell/src/sidebar_left.h, apps/shell/src/sidebar_left.cpp]
aliases: [Panel izquierdo, SidebarLeft]
tags: [loom/shell]
---

# sidebar_left: panel izquierdo

Panel de ii con dos pestañas. Se abre con un clic en el lado izquierdo de la barra o con Win+Alt+A.
- `Ctrl+O` lo ensancha.
- `Ctrl+RePág/AvPág` cambia de pestaña.

## Inteligencia
- Chat con Gemini en streaming ([[gemini]]) y respuestas en Markdown ([[rich_text]]).
- Comandos: `/key`, `/model`, `/temp`, `/prompt`, `/clear`.

## Anime y fondos
- Navegador de imágenes por etiquetas ([[booru]]).
- **Sitios:** yande.re, Konachan, Danbooru, Safebooru, Gelbooru, Wallhaven, Unsplash y Pexels.
- **Comandos:**
  - `/mode <sitio>`
  - `/key <clave> [id]` o `/key clear`
  - `/nsfw on|off`
  - Un número cambia de página.
- **Chips bajo la caja de texto:** sitio y Apto/NSFW.
- Un botón sobre cada imagen la pone de fondo: `SetAsWallpaper` guarda en `wallpapers\`.

## Detalles
- **Ancho:** `base_width_ = 460 × left_panel%`; ancho extendido = base + 290.
- **Posición:** `SidePanelArea` ([[shell_layout]]) baja hasta el borde si el dock fijo no está
  debajo.
- **Hit-test:** gana el último `AddHot` ([[Trampas conocidas]]).
- **Texto:** [[text_field]].
