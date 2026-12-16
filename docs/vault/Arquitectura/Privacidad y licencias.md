---
tipo: concepto
tags: [loom/reglas]
---

# Privacidad y licencias

- **Licencia de Loom:** propia (`LICENSE`).
- **Proyectos GPL/AGPL de los que solo se toman ideas:**
  - dots-hyprland / ii
  - Caelestia
  - Ambxst
  - xsnow
  - RainProject: inspiró la nieve, ver [[snow]].
- **Sí se usan:**
  - material-color-utilities (Apache-2.0)
  - Yoga (MIT)
  - Google Sans Flex (OFL)
  - Material Symbols (Apache-2.0)
  - Logos de Simple Icons (CC0, en `start_icon_paths.inc`)
  - Depth Anything V2 Small (Apache-2.0), descarga opcional; la profundidad se calcula en el equipo
    y el fondo de pantalla nunca sale de él ([[wallpaper_depth]])

  Ver [[Dependencias externas]].
- **Contenido de terceros:** los GIF de stickers ([[stickers]]) y las imágenes de boorus no se
  guardan en el repositorio, solo en la carpeta del usuario. Los sonidos de Pixel no se descargan;
  los tonos de Loom se sintetizan ([[tones]]).
- **Datos que salen del equipo:**
  - Gemini: el texto del chat y la clave del usuario.
  - Open-Meteo: las coordenadas de la ciudad.
  - LRCLIB: título y artista, solo si se activan las letras.
  - Sitios de imágenes: las etiquetas.

  Todo va con el agente HTTP genérico `LoomDesktop/0.1` ([[http]]).
- **Claves:** siempre cifradas con DPAPI ([[secrets]]); nunca en texto plano ni en el registro.
