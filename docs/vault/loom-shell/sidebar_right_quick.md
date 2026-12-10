---
tipo: modulo
capa: shell
fuente: [apps/shell/src/sidebar_right_quick.cpp]
aliases: [Botones rápidos, Quick tiles]
tags: [loom/shell]
---

# sidebar_right_quick

Parte de [[sidebar_right]]: los botones rápidos al estilo Android.
- **Botones:** Wi-Fi, Bluetooth, silencio, micrófono, mantener despierto, modo oscuro, cuentagotas,
  etc.
- **Edición:** con el lápiz se ordenan y se cambian de tamaño; se guardan en `quick-tiles.txt`.
- **Páginas (Android QS, issue #30):**
  - fuera del modo lápiz se muestran **dos filas por página** (`kRowsPerPage`), con puntos debajo (el
    actual se alarga en píldora);
  - se pasa de página arrastrando de lado (con resistencia en los extremos), con la rueda sobre los
    botones o con clic en un punto;
  - `tile_page_pos_` es un resorte;
  - en modo lápiz se ven todos para poder ordenarlos.
- **Listas en el sitio:** las de Wi-Fi ([[wifi]]) y Bluetooth ([[bluetooth]]) se abren dentro del
  panel, con un clic derecho o con el chevrón.
- **Radios:** [[radios]].
