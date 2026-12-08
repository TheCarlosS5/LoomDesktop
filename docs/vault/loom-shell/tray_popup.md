---
tipo: modulo
capa: shell
fuente: [apps/shell/src/tray_popup.h, apps/shell/src/tray_popup.cpp]
aliases: [Bandeja (UI), TrayTooltip]
tags: [loom/shell]
---

# tray_popup

Parte visible de la bandeja: los iconos de [[tray_host]] en la [[ii_bar]] y en un desplegable.
- **Organización:** se ordenan arrastrando (`tray-pins.tsv`: barra o desplegable).
- **`TrayIconCache`:** bitmaps de GPU de los iconos.
- **Aspecto:** el de `SysTrayItem` de ii, con iconos en gris opcionales (`tray_monochrome`).
- **Clics:** se reenvían a la app (`TrayHost::Send`).
- **`TrayTooltip`:** el tooltip de ii bajo la barra.
