---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/media.h, libs/sys/src/media.cpp]
aliases: [MediaService, SMTC]
tags: [loom/sys]
---

# media

`MediaService`: System Media Transport Controls (la tarjeta de multimedia de Windows) por eventos
WinRT en el hilo de servicio.
- **Datos:** título, artista, posición extrapolada y portada de hasta 512 px ([[image_decode]]).
- **Usado por:** la [[ii_bar]] y el widget de música ([[widgets]], con [[lyrics]]).
- **Seguridad:** llamadas WinRT protegidas ([[winrt_safe]]).

Se comprueban las respuestas nulas de WinRT y se retiran las suscripciones de la sesión si falla su actualización.
