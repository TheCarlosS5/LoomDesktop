---
tipo: modulo
capa: shell
fuente: [apps/shell/src/snow.h, apps/shell/src/snow.cpp]
aliases: [Nieve, Snowfall, easter egg]
tags: [loom/shell]
---

# snow: nieve sobre las ventanas

Easter egg. Se activa en Ajustes → Extras o con `/nieve` en el [[launcher]].

**Ventana:** una capa topmost que el ratón atraviesa, **1 px más baja que el monitor**
([[Trampas conocidas]] n.º 1).

**Bucle:** temporizador de 33 ms (30 fps), no el reloj del monitor. Gasta ~6,6 % de un núcleo
mientras nieva y 0 % apagada.

**Repisas:** cada 0,35 s, `EnumWindows` (desde la ventana de delante hacia atrás) da los bordes
superiores de las ventanas, más la píldora visible del [[dock]] (`dock_ledge` → `Dock::PillScreenRect`,
con centinela propio para que el dock siga siendo overlay ligero y no una ventana normal). Cuando el
dock se oculta o cambia de tamaño, su nieve cae (`Shake`); además el suelo se refresca al fijar o
desfijar el dock y deja caer los copos a ambos lados hasta el borde inferior del monitor.

**Montones (`Cap`):**
- Una altura por cada columna de 3 px.
- Una regla de pendiente reparte la nieve (pequeños aludes).
- Si la ventana se mueve, se cierra o la tapa otra, la nieve vuelve a caer (`Shake`).
- El suelo es el borde inferior del área de trabajo.

**Copos:**
- Los grandes son cristales de seis brazos que giran.
- La deriva sigue un campo de flujo de senos.
- Se derriten despacio.

**Pantalla completa:** se pausa.

**Licencia:** ideas de RainProject (GPLv3); el código es propio ([[Privacidad y licencias]]).
