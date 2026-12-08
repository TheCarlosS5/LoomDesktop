---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/wallpaper.h, libs/sys/src/wallpaper.cpp]
aliases: [semilla del fondo]
tags: [loom/sys]
---

# wallpaper

Lee la ruta del fondo de pantalla y lo decodifica con WIC, reducido a 128 px. Con MCU
(`QuantizeCelebi` + `RankedSuggestions`) saca el color semilla.

Es el primer paso de [[Tema y colores]] y lo llama la [[ii_bar]].
