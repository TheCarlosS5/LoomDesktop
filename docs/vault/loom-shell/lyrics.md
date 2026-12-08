---
tipo: modulo
capa: shell
fuente: [apps/shell/src/lyrics.h, apps/shell/src/lyrics.cpp]
aliases: [Letras, LRCLIB]
tags: [loom/shell]
---

# lyrics

Letras sincronizadas de LRCLIB (lrclib.net, gratis y sin clave).
- **Datos enviados:** título, artista, álbum y duración.
- **Caché:** de sesión; una petición a la vez.
- **Uso:** en el widget de música ([[widgets]]), solo si `lyrics` está activo ([[settings]]).
- **Red:** [[http]] y [[json]].
