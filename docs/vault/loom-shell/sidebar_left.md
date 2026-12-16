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

## Imágenes
- Navegador de imágenes y fondos por etiquetas ([[booru]]).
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
  debajo. Al pulsar `Ctrl+O` o cambiar el dock (`OnDockLayoutChanged`), se recoloca al instante para
  no pisar el dock fijado.
- **Región de clic:** aunque la ventana mide el ancho extendido, `ApplyHitRegion` (`SetWindowRgn`) la
  recorta al ancho visible actual para que el espacio transparente de la derecha no bloquee el dock.
- **Hit-test:** gana el último `AddHot` ([[Trampas conocidas]]).
- **Texto:** [[text_field]].
- **Modo pegar (`ToggleClipboard`, `Win+V`, v1.9.0):**
  - abre la pestaña Portapapeles y guarda la ventana que estaba delante (`paste_target_`);
  - `PickClip` (clic o teclas 1–9) copia y cierra;
  - al ocultarse, el panel hace `SetForegroundWindow(paste_target_)` y, 80 ms después
    (`kPasteTimer`), envía `Ctrl+V` si esa ventana ya está delante. La activación es asíncrona.
