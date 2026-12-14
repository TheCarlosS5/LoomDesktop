---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/secrets.h, libs/sys/src/secrets.cpp]
aliases: [SaveSecret, LoomDataPath, DPAPI]
tags: [loom/sys]
---

# secrets

- **Secretos:** `SaveSecret`, `LoadSecret` y `DeleteSecret`, cifrados con DPAPI para el usuario
  actual en `secrets\<nombre>.bin`. Solo los lee ese usuario en ese equipo.
- **Archivos de datos:** `LoomDataPath`, `ReadTextFile` y `WriteTextFile` para la carpeta de Loom
  ([[Datos del usuario]]).
- **Secretos actuales:** la clave de [[gemini]] e `images-<sitio>` de [[booru]].

WriteTextFile escribe un temporal junto al destino y comprueba la escritura y el cierre antes de reemplazarlo. Se aplica a archivos de texto.
