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
- **Pruebas:** compila todo y ejecuta `ctest` (3 pruebas; ver [[Pruebas]]).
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

## Documentar (obligatorio en cada hito)
- `docs/BITACORA.md`: una entrada nueva arriba, en español (pedido, qué se hizo, causa de cada fallo,
  cómo se comprobó).
- `docs/GUIA.md`: lo que cambia para quien usa Loom.
- `docs/ARCHITECTURE.md` (inglés): si cambia la arquitectura.
- Esta bóveda: actualiza la nota del módulo y [[Historia del proyecto]].

## Commits
- Mensaje en inglés que explica qué y por qué.
- Termina con la línea `Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>`.

## Límites
- **Código de terceros:** no copies código GPL/AGPL (dots-hyprland, Caelestia, Ambxst, xsnow,
  RainProject…). Solo ideas de diseño. Ver [[Privacidad y licencias]].
- **Peticiones HTTP:** agente genérico `LoomDesktop/0.1`, sin datos personales. Las claves de API
  solo se guardan cifradas ([[secrets]]).
