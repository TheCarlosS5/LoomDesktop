---
tipo: concepto
tags: [loom/arquitectura]
---

# Datos del usuario

Todo está en `%LOCALAPPDATA%\LoomDesktop\`. [[secrets]] tiene los helpers `LoomDataPath`,
`ReadTextFile` y `WriteTextFile`.

| Archivo | Contenido | Módulo |
| --- | --- | --- |
| `settings.json` | `LoomSettings` | [[settings]] |
| `widgets.json` | widgets del escritorio | [[widgets]] |
| `dock-pins.tsv` / `start-pins.tsv` | apps fijadas | [[dock]], [[start_menu]] |
| `tray-pins.tsv` | orden de la bandeja (barra o desplegable) | [[tray_popup]] |
| `quick-tiles.txt` | botones rápidos del panel derecho (y `@sliders collapsed`) | [[sidebar_right_quick]] |
| `notifications-hidden.txt` | notificaciones descartadas en el panel derecho | [[sidebar_right]] |
| `updates\` | descarga verificada, `pending.json`, `result.json` | [[updater]] |
| `fx-guard.txt` | ventanas ocultas por un efecto, para restaurarlas tras una caída | [[window_utils]] |
| `todo.json` | tareas | [[sidebar_right]] |
| `ai.json` | modelo, temperatura y prompt de Gemini | [[gemini]] |
| `booru-provider.txt`, `booru-nsfw.txt` | sitio de imágenes y modo NSFW | [[booru]] |
| `secrets\*.bin` | claves cifradas con DPAPI (`gemini`, `images-<sitio>`) | [[secrets]] |
| `wallpapers\` | fondos descargados | [[booru]] |
| `stickers\*.gif`, `sticker.gif` | stickers (de terceros, nunca en el repo) | [[stickers]] |
| `sounds\loom-*.wav` | tonos generados | [[tones]] |
| `launcher-usage.tsv` | frecuencia de apps en el buscador | [[launcher]] |
| `taskbar-restore` | estado original de la barra de tareas mientras está oculta | [[taskbar]] |
| `logs\loom-shell.log` | registro | [[log]] |
| `crashes\*.dmp` | volcados | [[crash]] |

Si se borra la carpeta, Loom arranca como recién instalado: reloj en el escritorio, colores del fondo
y sin tema de temporada.
