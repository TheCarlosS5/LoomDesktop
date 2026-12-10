---
tipo: modulo
capa: shell
fuente: [apps/shell/src/ii_bar.h, apps/shell/src/ii_bar.cpp, apps/shell/src/strings.h]
aliases: [Barra, IiBar, barra superior]
tags: [loom/shell]
---

# ii_bar: barra superior

`IiBar`, la barra de ii.
- **Reserva el borde superior** con AppBar ([[appbar]]).
- **Contenido**, de izquierda a derecha:
  - Lado izquierdo: título de la ventana activa ([[foreground]]); un clic abre [[sidebar_left]].
  - Recursos ([[system_info]]).
  - Multimedia ([[media]]).
  - Escritorios virtuales ([[vdesk]]).
  - Reloj.
  - Botones de utilidad: captura, cuentagotas, tema.
  - Bandeja ([[tray_popup]] sobre [[tray_host]]).
  - Lado derecho: red ([[network]]), audio ([[audio]]), batería y brillo; un clic abre
    [[sidebar_right]].
- `ScreenCornerWindow`: esquinas redondeadas que el ratón atraviesa, debajo de la barra.
- **Dueña de los servicios** (`struct Services`): audio, red, multimedia, recursos, escritorios y
  ventana activa. Los publica con callbacks `on_*` que conecta [[shell-main]].
- **Tema:**
  - Lee el fondo de pantalla ([[wallpaper]]) y crea la paleta ([[palette]]).
  - Anima la transición de colores y avisa con `on_theme` ([[Tema y colores]]).
- **Pantalla completa:** `ABN_FULLSCREENAPP` → `SetFullscreenHidden` → `on_fullscreen`.
- **Rueda:** a la izquierda cambia el brillo; sobre el volumen, el volumen. Muestra el [[osd]].
- **Navidad:** gorrito en el botón izquierdo ([[seasonal]]).
- **Textos:** `strings.h` (es/en según el idioma de Windows).
- **Arrancar durante pantalla completa (v1.7.1):** `CheckFullscreenNow()` mira la ventana activa al
  arrancar. Como Windows tampoco avisará el final, un temporizador de 1 s (`kFullscreenWatchTimer`) vigila
  solo ese caso y se apaga.
- **Explorer reiniciado:** en `TaskbarCreated` vuelve a reservar el borde ([[appbar]]).
