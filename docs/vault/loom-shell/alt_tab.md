---
tipo: modulo
capa: loom-shell
fuente:
  - apps/shell/src/alt_tab.h
  - apps/shell/src/alt_tab.cpp
aliases:
  - AltTabSwitcher
  - Selector Alt+Tab
tags:
  - shell
  - dcomp
  - dwm
  - alttab
---

# `alt_tab` (`AltTabSwitcher`)

Selector nativo de ventanas para `Alt + Tab` y `Alt + Shift + Tab` con miniaturas GPU en vivo (`DwmRegisterThumbnail`) y estilos **Material 3 Expressive** y **macOS / iOS Liquid Glass**.

## Flujo de interacción

1. [[start_blocker]] envía los mensajes de apertura, navegación, confirmación y cancelación con un identificador por sesión.
2. El selector ordena las ventanas por uso reciente, incluidas las minimizadas y las ventanas con propietario que declaran WS_EX_APPWINDOW.
3. ShowPage registra hasta diez miniaturas por página en el monitor activo. La selección y el contador usan el índice de la lista completa.
4. Tab y Shift+Tab avanzan y retroceden. Esc cancela. Mover el puntero solo resalta la tarjeta. Un clic confirma.
5. Al soltar Alt, Loom oculta el panel y llama a ActivateWindow. El atajo interno 0x9A permite reintentar si la ventana de origen conserva el foco. Un temporizador cubre la pérdida de la liberación de Alt incluso con la animación detenida.

## Configuración

Activado por defecto (`replaceAltTab` en `[[settings]]`, configurable en `Configuración → Sistema`).
