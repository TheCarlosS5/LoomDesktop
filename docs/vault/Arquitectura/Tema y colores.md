---
tipo: concepto
tags: [loom/arquitectura]
---

# Tema y colores

1. [[wallpaper]] lee el fondo de pantalla, lo reduce a 128 px y saca la semilla con
   `QuantizeCelebi` + `RankedSuggestions` de MCU.
2. [[palette]] genera el esquema M3: nueve variantes (TonalSpot, Expressive, Vibrant…), modo
   oscuro o claro y contraste.
3. [[ii_bar]] guarda los colores actuales y los anima al cambiar. Llama a `on_theme`, y
   [[shell-main]] reparte los colores a todas las ventanas (`SetColors`).
4. Los tokens de ii ([[ii_theme]]) convierten el esquema en los colores de cada elemento: capas,
   texto, botones.

**Opciones** (en [[settings]] y [[settings_window]]): color del fondo o uno fijo (`accent`), variante,
contraste y modo oscuro. El modo oscuro también se cambia con `Ctrl+Win+Shift+D` o con el botón de la
barra.

**Tema de temporada:** gorritos y lucecitas de Navidad ([[seasonal]]). En una instalación nueva viene
en `"none"`.
