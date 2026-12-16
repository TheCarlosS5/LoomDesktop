---
tipo: modulo
capa: third_party
fuente: [third_party/, tools/dev/fetch-deps.ps1]
tags: [loom/build]
---

# Dependencias externas

Se bajan con `tools/dev/fetch-deps.ps1`; las versiones están fijadas.
- **material-color-utilities** (Apache-2.0): paleta y semilla ([[palette]], [[wallpaper]]).
  `third_party/compat` tiene sustitutos mínimos de Abseil.
- **Yoga** (MIT): Flexbox ([[yoga_node]]).
- **Fuentes:** Google Sans Flex (OFL) y Material Symbols Rounded (Apache-2.0) ([[type_engine]]).
- **Depth Anything V2 Small** (Apache-2.0, ONNX int8 de onnx-community): opcional, el usuario lo
  descarga desde Configuración, fijado por revisión y SHA-256 ([[wallpaper_depth]]). Corre con WinML,
  que viene con Windows.
- **Simple Icons** (CC0): logos del botón de inicio, incluidos en `start_icon_paths.inc`
  ([[start_icons]]).

Ver [[Privacidad y licencias]].
