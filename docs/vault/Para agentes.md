---
tipo: reglas
tags: [loom/agentes]
---

# Para agentes: cómo trabajar en Loom

## Antes de tocar nada
1. Lee [[00 Inicio]] y [[Arquitectura]].
2. Abre la nota del módulo que vas a cambiar; su `fuente:` dice qué archivos son.
3. Lee [[Trampas conocidas]].

## Compilar
- **Toolchain:** Visual Studio 2022 Build Tools + LLVM (clang-cl) + CMake + Ninja.
  `tools/dev/setup-toolchain.ps1` lo instala y `tools/dev/fetch-deps.ps1` baja las dependencias.
- **Entorno:** `vcvars64.bat`, y luego `C:\Program Files\LLVM\bin` al frente del PATH.
- **Configurar:** `cmake --preset clang-release`.
- **Compilar un objetivo:** `cmake --build --preset clang-release --target loom-shell`.
- **Pruebas:** compila todo y ejecuta `ctest` (4 pruebas; ver [[Pruebas]]).
- **Cierra Loom antes de enlazar.** Con `loom-shell.exe` abierto, el enlazado falla con «permission
  denied».

Más detalle en [[Compilar, probar y empaquetar]].

## Probar en vivo
- Loom corre en la sesión real de la persona. Ver: [[Convivencia con Windows]].
- **No cambies sus ajustes sin restaurarlos.** Antes de probar, copia `settings.json`,
  `widgets.json`, `quick-tiles.txt`, etc. (ver [[Datos del usuario]]); al terminar, déjalos como
  estaban.
- **Nada de pruebas con efectos fuertes:**
  - No apagues ni enciendas el Wi-Fi ni el Bluetooth.
  - No ejecutes apagar, reiniciar ni suspender.
  - No cambies el fondo de pantalla sin devolverlo.
- **No escribas en la terminal de la persona.** Antes de simular teclas, comprueba que la ventana
  delante es de `loom-shell`.
- Un clic simulado de verdad hace cosas: abre apps desde el dock, por ejemplo. Para solo mover el
  ratón, no hagas clic.

## Regla obligatoria: conectar toda integración con toda la personalización
Cada vez que se cree o modifique **cualquier** ventana, panel, widget, menú contextual, píldora, superposición o efecto en LoomDesktop, **debe conectarse obligatoriamente con todo el sistema de personalización**:
1. **Paleta dinámica HCT y modo oscuro/claro (`colors_`, `dark`):** usar siempre tokens `iis::Colors` (nunca colores fijos sin respetar modo claro/oscuro) y responder a `bar.on_theme`.
2. **Preset visual (`ui_preset`: M3E / `macOS Liquid Glass`):** soportar `SetMacOsMode(on, dark)` (superficie `Painter::GlassPanel`, radios y acentos macOS cuando corresponde).
3. **Transparencia global de superficies (`m3e::SetSurfaceTransparency` / `SurfaceFill` / `GlassPanel`):** usar `SurfaceFill(...)` en todos los fondos de superficie (`layer0` y tarjetas contenedoras `layer1`) y nunca desvanecer el texto o iconos; `GlassPanel` ya escala por `SurfaceOpacity()`.
4. **Tipografía (`ui_font` / `fonts::kMain`) y escala UI (`LoomDpiForMonitor` / `LoomDpi`):** usar siempre `fonts::kMain` y actualizarse cuando cambie `ui_font`.
5. **Modo Juego (`m3e::SetReducedMotion` / `game_mode`), temporada (`Christmas`) y pantalla completa:** pausar animaciones decorativas en Modo Juego y ocultar overlays/píldoras en pantalla completa (tanto exclusiva como ventana sin bordes). Las capas click-through a pantalla completa deben medir `monitor_h - 1` para no disparar `ABN_FULLSCREENAPP`.

## Documentar (obligatorio en cada hito)
- `docs/BITACORA.md`: una entrada nueva arriba, en español (pedido, qué se hizo, causa de cada fallo,
  cómo se comprobó).
- `docs/GUIA.md`: lo que cambia para quien usa Loom.
- `docs/ARCHITECTURE.md` (inglés): si cambia la arquitectura.
- Esta bóveda: actualiza la nota del módulo y [[Historia del proyecto]].

## Commits
- Mensaje en inglés que explica qué y por qué.

## Publicar una versión (el actualizador depende de esto)
- Sube la versión **solo** en `project(LoomDesktop VERSION …)` de `CMakeLists.txt` y en `AppVersion` de
  `tools/installer/LoomDesktop.iss`. La CI falla si no coinciden.
- `tools/installer/build-release.ps1` genera los artefactos. Publícalos con estos nombres exactos:
  `LoomDesktop-Setup-X.Y.Z.exe`, `LoomDesktop-Portable-X.Y.Z.zip` y `SHA256SUMS.txt`.
- Sin `SHA256SUMS.txt` (o sin el `digest` de GitHub), nadie recibe la versión: [[updater]] nunca
  instala algo sin suma.
- Una versión de prueba se marca como *pre-release*. Solo la reciben quienes activan «Versiones beta».

## Límites
- **Código de terceros:** no copies código GPL/AGPL (dots-hyprland, Caelestia, Ambxst, xsnow,
  RainProject…). Solo ideas de diseño. Ver [[Privacidad y licencias]].
- **Peticiones HTTP:** agente genérico `LoomDesktop/0.1`, sin datos personales. Las claves de API
  solo se guardan cifradas ([[secrets]]).
