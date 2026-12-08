---
tipo: modulo
capa: m3e
fuente: [libs/m3e/include/loom/m3e/text/type_engine.h, libs/m3e/src/text/type_engine.cpp]
aliases: [TypeEngine, fuentes]
tags: [loom/m3e]
---

# type_engine

`TypeEngine`: formatos de DirectWrite sobre una colección con las fuentes incluidas y todas las del
sistema.
- **`LoadFontsFrom(dir)`:** carga todos los `.ttf`/`.otf` de `assets\fonts` junto al exe (incluye
  Google Sans Flex, Material Symbols Rounded y el paquete OFL/Apache inspirado en crDroid y
  LMOSystemUIClock: Poppins, Nunito, Rubik, Comfortaa, Exo 2, Quicksand, Plus Jakarta Sans, Space
  Grotesk, JetBrains Mono, Albert Sans, Doto, Audiowide, Cabin Sketch, Special Elite, Playfair Display
  y Syne).
- **`SetMainFamily(family)`:** cambia en vivo la fuente global de la interfaz (guardada en `uiFont` de
  [[settings]]) limpiando la caché de formatos sin reiniciar.
- **Familias:** `fonts::kMain` (resuelta a la fuente activa), `fonts::kIcons` (Material Symbols
  Rounded) y `kFallback` (Segoe UI Variable).
- **Formatos:** de una línea, en caché.
