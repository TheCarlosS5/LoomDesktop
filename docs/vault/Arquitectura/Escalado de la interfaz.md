---
tipo: concepto
tags: [loom/arquitectura]
---

# Escalado de la interfaz

- Todo se dibuja en **DIP**. Cada ventana tiene su DPI (`DpiScale() = dpi/96`).
- **Tamaño de Loom** (`ui_scale`, 70–175 %, en Ajustes → Estilo):
  - `m3e::SetUiScale` se llama en [[shell-main]] antes de crear ventanas.
  - Todas las ventanas piden su DPI a `m3e::LoomDpiForMonitor`, nunca a `GetDpiForMonitor`.
  - `WM_DPICHANGED` pasa por `m3e::LoomDpi`.
  - Cambiarlo reinicia el shell ([[Modelo de procesos]]).
- **Tamaño del dock:** una transformación D2D aparte, por `size_` ([[dock]]).
- **Ancho de los paneles:** porcentaje del ancho de ii, 460 DIP ([[sidebar_left]],
  [[sidebar_right]]).
- **Al escribir código nuevo:** una ventana nueva debe usar `LoomDpiForMonitor` o no respetará el
  tamaño de Loom. Está en [[dcomp_window]].
