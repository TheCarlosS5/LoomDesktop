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
- **`LoadFontsFrom(dir)`:** carga `assets\fonts` junto al exe.
- **Familias:** `fonts::kMain` (Google Sans Flex), `fonts::kIcons` (Material Symbols Rounded: cada
  icono se escribe por su nombre, p. ej. `L"music_note"`) y `kFallback` (Segoe UI Variable).
- **Formatos:** de una línea, en caché.
