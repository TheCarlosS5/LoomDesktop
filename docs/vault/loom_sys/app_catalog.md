---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/app_catalog.h, libs/sys/src/app_catalog.cpp]
aliases: [AppCatalog, Todas las aplicaciones]
tags: [loom/sys]
---

# app_catalog

`AppCatalog`: la lista «Todas las aplicaciones» (`shell:AppsFolder`): accesos directos y apps de
paquete.
- **Hilo:** se carga y decodifica los iconos en su propio hilo STA.
- **Búsqueda:** sin acentos ni mayúsculas.
- **Compartido:** entre el [[launcher]] y el [[start_menu]].

Si una extensión tarda en responder al cerrar, el hilo conserva sus datos y descarta resultados tardíos.
