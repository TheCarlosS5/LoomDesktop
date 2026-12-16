---
tipo: modulo
capa: shell
fuente: [apps/shell/src/welcome_wizard.h, apps/shell/src/welcome_wizard.cpp, apps/shell/src/presets.h, apps/shell/src/presets.cpp]
aliases: [Asistente de bienvenida, presets, Windows Glass]
tags: [loom/shell]
---

# welcome_wizard: asistente de bienvenida (#53)

Ventana a pantalla completa (1 px menos de alto para que Windows no la tome por una app a pantalla
completa) con una tarjeta de 4 pasos: estilo, tema y colores, extras, listo.
- **Cuándo aparece:** `setupDone` falso ([[settings]]). Una instalación nueva no tiene
  `settings.json`; un archivo anterior sin la clave cuenta como hecho. También con
  `loom-shell --welcome` (mensaje `LoomDesktop.OpenSettings` con `wParam = 1` a [[ii_bar]]) y desde
  [[settings_window]] → Estilo.
- **Aplicar:** cada clic llama `on_apply(draft)`, que pasa por el `on_change` de [[settings_window]].
  Así se aplica en vivo y se guarda. «Saltar» vuelve a aplicar los ajustes con los que se abrió.
- **Extras:** el reloj HyperOS se añade al terminar, solo si no hay uno ([[widgets]]
  `HasBigClock`).
- **`presets`:** `ApplyLookPreset` y `DetectLookPreset`. Los usan el asistente y Configuración →
  Estilo.
  - **M3E:** barra continua arriba, dock abajo.
  - **macOS:** `ui_preset macos`, transparencia 38, zoom, logo de Apple.
  - **Windows Glass:** `ui_preset macos` (cristal), `layout flipped`, barra en islas al 50 %, logo de
    Windows.
  - **Minimalista:** barra flotante, sin dock ni botones extra.
- **Windows Glass:** ver [[shell_layout]] (`g_flipped`).
