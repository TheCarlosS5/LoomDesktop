---
tipo: modulo
capa: loom-shell
fuente:
  - apps/shell/src/corner_pill.h
  - apps/shell/src/corner_pill.cpp
aliases:
  - CornerPill
  - Mostrar escritorio
tags:
  - shell
  - dcomp
  - dock
  - teclado
---

# `corner_pill` (`CornerPill`)

Píldora flotante ubicada al ras de la esquina inferior derecha de la pantalla, ofreciendo acceso rápido a dos funciones clásicas de la barra de tareas de Windows:

1. **Idioma / distribución de teclado:** lee la distribución activa de la ventana en primer plano (`GetKeyboardLayout` + `GetLocaleInfoW`), muestra su sigla (`ESP`, `ENG`, etc.) y permite alternar distribuciones instaladas (`GetKeyboardLayoutList` + `WM_INPUTLANGCHANGEREQUEST`).
2. **Mostrar escritorio:** zona derecha al borde exacto de la esquina inferior derecha que invoca `IShellDispatch4::ToggleDesktop()` para minimizar/restaurar todas las ventanas con un solo clic.

## Comportamiento y estilo

- Se adapta automáticamente a los temas dinámicos M3E y al modo **macOS / iOS Liquid Glass**.
- Se oculta automáticamente cuando una app o juego entra en pantalla completa (`on_fullscreen`).
- Activada por defecto (`cornerPill` en `[[settings]]`, configurable en `Configuración → Dock`).
- **Barra de Windows visible (v1.7.1):** con `--keep-taskbar` o la opción desactivada, se oculta
  mientras `Shell_TrayWnd` esté a la vista, para no tapar el reloj de Windows. Revisa en
  `WM_SETTINGCHANGE`.
