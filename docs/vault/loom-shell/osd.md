---
tipo: modulo
capa: shell
fuente: [apps/shell/src/osd.h, apps/shell/src/osd.cpp]
aliases: [OSD]
tags: [loom/shell]
---

# osd

`OsdValueIndicator` de ii: una píldora bajo la barra con icono, nombre, valor y barra de progreso.

**Cuándo sale:** solo ante cambios que hace Loom (`Expect*`), como la rueda en la barra. Para las
teclas de hardware ya está el aviso de Windows, y así no sale doble.

Lo alimentan [[ii_bar]] y [[sidebar_right]] a través de [[shell-main]].
