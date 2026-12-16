---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/wallpaper_depth.h, libs/sys/src/wallpaper_depth.cpp]
aliases: [profundidad, reloj HyperOS, Depth Anything]
tags: [loom/sys]
---

# wallpaper_depth: profundidad del fondo (reloj HyperOS)

Da lo que necesita el reloj con profundidad de [[widgets]] (#50).
- **`BuildScene` / `BuildSceneFor`:**
  - Dibuja el fondo como lo muestra Windows, al tamaño del monitor principal. Lee la ruta de
    [[wallpaper]], `WallpaperStyle`/`TileWallpaper` y el color de fondo.
  - Calcula un mapa de profundidad (0 lejos … 1 cerca).
- **Con IA:** Depth Anything V2 Small, ONNX int8.
  - Apache-2.0, 27 MB, revisión `4472b73…`, SHA-256 fijado.
  - Corre con **WinML** (`Windows.AI.MachineLearning`, viene con Windows): primero la GPU
    (`DirectXHighPerformance`), luego la CPU.
  - Entrada 518 × (múltiplo de 14), normalización ImageNet. Salida: profundidad inversa relativa,
    normalizada con los percentiles 1 y 99.
- **Sin IA:** segmentación del cielo.
  - Gradiente Lab a 320 px y relleno desde el borde superior.
  - Lo que no es cielo y toca el borde inferior es «cerca».
  - Va bien con montañas, mal con personas u objetos.
- **Caché:** `cache\depth-<sello>-1.bin` (uint16). El sello es ruta + fecha + tamaño + ajuste +
  resolución.
- **`ForegroundLayer(scene, area, cover)`:**
  - Plano = lo más cercano del `cover` del área, nunca por debajo del cielo (Otsu + 0,04).
  - Máscara: smoothstep → filtro guiado (bordes finos, radio = alto/180) → smoothstep(0,25, 0,75).
  - Devuelve BGRA premultiplicado del área.
- **`SuggestPlace`:** busca dónde el reloj queda tapado cerca de `cover` y con la mitad de arriba
  libre. Prueba centro, izquierda y derecha, y todas las alturas. Falla si nada sirve.
- **`DownloadModel`:** descarga en streaming a `.part` con [[http]], comprueba tamaño y SHA-256 (de
  [[updater]]) y renombra.
- **Pruebas:**
  - `loom_depth_test` (CI): paisaje sintético, sin modelo.
  - `loom_depth_smoke` (manual): `--download`, o `<imagen> <carpeta>`, que escribe `depth.pgm` y
    `layer.ppm`.

Ver [[Privacidad y licencias]] y [[Trampas conocidas]] (macro `near`).
