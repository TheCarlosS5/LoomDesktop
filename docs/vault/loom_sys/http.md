---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/http.h, libs/sys/src/http.cpp]
aliases: [HttpStart, WinHTTP]
tags: [loom/sys]
---

# http

WinHTTP en un hilo propio por petición (COM MTA, para poder usar WIC en el callback).
- **Streaming:** `on_chunk` para SSE ([[gemini]]).
- **Cancelación:** `HttpCall::Cancel()`.
- **Agente:** genérico `LoomDesktop/0.1`, sin datos personales ([[Privacidad y licencias]]).
- **Usado por:** [[gemini]], [[booru]], [[lyrics]], [[widgets]] (clima) y [[stickers]].
