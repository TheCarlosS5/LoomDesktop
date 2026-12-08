---
tipo: modulo
capa: m3e
fuente: [libs/m3e/include/loom/m3e/widgets/text_field.h, libs/m3e/src/widgets/text_field.cpp]
aliases: [TextField]
tags: [loom/m3e]
---

# text_field

`TextField`: área de texto multilínea (el `StyledTextArea` de ii).
- **Edición:** cursor, selección, portapapeles, saltos por palabra y modo contraseña.
- **No es una ventana:** la ventana dueña le reenvía el teclado y el ratón.
- **Rendimiento:** el cursor no parpadea, así que un campo quieto no gasta fotogramas.
- **Uso:** [[sidebar_left]], [[launcher]] y [[sidebar_right]] (tareas, contraseña Wi-Fi).
