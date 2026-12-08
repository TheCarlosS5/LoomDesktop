---
tipo: modulo
capa: shell
fuente: [apps/shell/src/top_hub.h, apps/shell/src/top_hub.cpp]
aliases: [TopHub, Hub superior]
tags: [loom/shell]
---

# top_hub: hub superior M3E

Desplegable centrado bajo la barra superior ([[ii_bar]]) con diseño propio Material 3 Expressive.
- **Se abre al hacer clic en:**
  - Reloj / fecha → pestaña **Resumen**.
  - Música / multimedia → pestaña **Música**.
  - Recursos (CPU / RAM) → pestaña **Rendimiento**.
- **Pestañas** (selector en píldora M3E con indicador animado por muelle):
  - **Resumen:** rejilla bento de 3 tarjetas: perfil de Windows + reloj grande auto-ajustable con
    segundos + tira de telemetría rápida, calendario mensual interactivo, y tarjeta personalizable
    para GIF transparente / imagen animada (`hub-art.gif`, con respaldo a `sticker.gif`) más enlace
    compacto a la pestaña de música (sin controles duplicados).
  - **Música:** diseño dividido en dos tarjetas M3E: reproductor compacto a la izquierda (carátula
    proporcional, progreso ondulado, controles y chip de volumen con rueda) y panel de **letra
    sincronizada en vivo** a la derecha ([[lyrics]] vía LRCLIB, auto-scroll por muelle, rueda manual,
    botón Activa/Apagada y ecualizador M3E cuando la pista no tiene letra).
  - **Rendimiento:** 3 anillos radiales (CPU, RAM, Swap) y gráfico de área en vivo con historial de
    60 muestras.
- **Accesos en cabecera:** abre [[wallpaper_carousel]] y [[settings_window]].
- Libera su superficie GPU y bitmaps al cerrarse.
