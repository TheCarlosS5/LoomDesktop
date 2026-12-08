---
tipo: modulo
capa: shell
fuente: [apps/shell/src/color_picker.h, apps/shell/src/color_picker.cpp]
aliases: [Cuentagotas, ColorPicker]
tags: [loom/shell]
---

# color_picker

Cuentagotas de pantalla (idea de hyprpicker):
- **Uso:** una lupa sigue al ratón; un clic copia `#RRGGBB`; Esc o clic derecho cancela.
- **Ventana:** topmost a pantalla completa, excluida de la captura con
  `WDA_EXCLUDEFROMCAPTURE`. Por eso su `BitBlt` no se ve a sí mismo.
- **Se abre desde:** [[sidebar_right]] (botón rápido) o un botón de utilidad de la [[ii_bar]].
