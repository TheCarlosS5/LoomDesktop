---
tipo: modulo
capa: shell
fuente: [apps/shell/src/wallpaper_carousel.h, apps/shell/src/wallpaper_carousel.cpp]
aliases: [WallpaperCarousel, carrusel de fondos]
tags: [loom/shell]
---

# wallpaper_carousel: carrusel de fondos de pantalla

Superposición centrada con carrusel horizontal M3E para previsualizar y aplicar fondos de pantalla.
- **Atajo:** `Ctrl+Win+Shift+W` ([[hotkeys]]). También accesible desde [[top_hub]] y
  [[settings_window]].
- **Carpeta configurable:** guardada en `wallpaperDir` de `settings.json` ([[settings]]). Por defecto
  busca en `wallpapers\` de Loom, `Imágenes\Wallpapers`, `Imágenes` o los fondos de Windows. Incluye
  selector nativo de carpetas (`IFileOpenDialog` con `FOS_PICKFOLDERS`).
- **Rendimiento:** decodifica miniaturas (520×300 vía [[image_decode]]) en segundo plano solo para los
  elementos cercanos al seleccionado y libera bitmaps GPU al cerrarse.
- **Fondos aleatorios online:** dos botones en la cabecera usan `BooruClient::FetchRandomWallpaper`
  ([[booru]]): **Konachan** (anime panorámico seguro) y **Aleatorio serio** (Wallhaven categoría
  general HD panorámico sin API key). Guardan la imagen en `wallpapers\` y la aplican al vuelo.
- **Controles:** rueda del ratón, flechas `←`/`→`, clic en tarjeta lateral para centrar, `Enter`/clic
  en la tarjeta central o «Aplicar» para ponerlo como fondo (`SPI_SETDESKWALLPAPER`, lo que dispara
  la transición animada de paleta HCT en [[ii_bar]]).
