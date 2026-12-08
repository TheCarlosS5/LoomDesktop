---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/audio.h, libs/sys/src/audio.cpp]
aliases: [AudioService, volumen, mezclador]
tags: [loom/sys]
---

# audio

`AudioService`: altavoz y micrófono por defecto con Core Audio y callbacks (sin sondeo).
- **Mezclador:** por app (`MixerState`).
- **Volumen:** cambiarlo aquí no hace saltar el aviso de Windows.
- **Usado por:** [[ii_bar]], [[sidebar_right]], [[edge_sliders]] y [[osd]].
