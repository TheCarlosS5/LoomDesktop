---
tipo: modulo
capa: shell
fuente: [apps/shell/src/booru.h, apps/shell/src/booru.cpp]
aliases: [Sitios de imágenes, BooruProvider]
tags: [loom/shell]
---

# booru: sitios de imágenes

Tabla de proveedores (`BooruProvider`: id, nombre, descripción, si es de fondos, tipo de clave, URL
de la clave, si tiene NSFW) para [[sidebar_left]].

| id | Clave | NSFW |
| --- | --- | --- |
| yandere, konachan (`.net` apto / `.com` NSFW), danbooru | no | sí |
| safebooru | no | no |
| gelbooru | obligatoria (clave + user id) | sí |
| wallhaven | opcional (solo para su +18) | sí (*purity*) |
| unsplash, pexels | obligatoria | no |

- `Search(hwnd, provider, tags, page, nsfw, done)`:
  - Si falta una clave obligatoria, no hace la petición.
  - Un 401 o 403 marca `need_key`.
- **Claves:** `BooruKey` / `SaveBooruKey` / `DeleteBooruKey` → secreto `images-<id>` ([[secrets]]).
- `SetAsWallpaper`:
  1. Descarga la imagen ([[http]]) y valida la cabecera JPEG, PNG o WebP.
  2. La guarda en `wallpapers\`.
  3. Llama a `SPI_SETDESKWALLPAPER`. La barra detecta el fondo nuevo y regenera los colores
     ([[Tema y colores]]).
- JSON con [[json]]; imágenes con [[image_decode]].
