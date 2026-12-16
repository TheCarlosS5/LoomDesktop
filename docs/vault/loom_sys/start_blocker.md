---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/start_blocker.h, libs/sys/src/start_blocker.cpp]
aliases: [StartBlocker]
tags: [loom/sys]
---

# start_blocker

Mantiene cerrado el Inicio de Windows mientras Loom corre.
- El hilo del gancho retiene Win izquierda y derecha, incluidas repeticiones. Una combinación
  con otra tecla se reproduce en orden desde el emisor. Los modificadores solos no promueven Win.
- Al soltar la última Win de una pulsación simple se activa 0x97. Ctrl+Esc usa el mismo código
  con Ctrl si sigue pulsado. Cada gesto incrementa la secuencia.
- Si Windows toma el foco, el observador diferencia Inicio de Buscar. La recuperación 0x9C verifica
  el HWND y la secuencia antes de recuperar [[start_menu]]. No envía Escape global.
- Reenvía de forma pasiva `VK_CAPITAL`, `VK_NUMLOCK` y `VK_SCROLL` al OSD (`kWmLockKey`) para evitar
  registrar Raw Input de teclado en `loom-shell.exe` mientras el gancho está activo (en Windows 10/11,
  Raw Input de teclado en el mismo proceso hace que el kernel omita su propio `WH_KEYBOARD_LL` cuando
  una ventana de Loom está en primer plano).
- **Se puede desactivar** en los ajustes ([[settings]]).

ReplacesStart comprueba tanto el estado del gancho como el del reemplazo de Inicio. Los atajos secundarios se interceptan si su registro tuvo éxito.
- **Paneles de Windows (#52):** con el Inicio sustituido, `Win+A`/`Win+N` (0x9D), `Win+W` (0x9E) y
  `Win+C` (0x9F) se tragan y se convierten en un toque de esa tecla sin asignar, que Loom recibe por
  `RegisterHotKey` (así gana el derecho a pasar al frente). `SetShellKeys(panel, widgets, ai)` los
  activa; la tecla se suelta también tragada (`search_swallowed_vk`). 0x9C ya era `kRecoverVk`.
- **Win+R y Win+X (#61, v1.9.0):** `Win+R` → 0x3A (`kRunTriggerVk`), `Win+X` → 0x3B
  (`kQuickLinkTriggerVk`), activados con los dos últimos argumentos de `SetShellKeys`.
  - 0x3A–0x3F están «sin definir» en Windows, y 0xA0–0xA5 son las teclas modificadoras izquierdas y
    derechas: no sirven.
  - Los reciben [[launcher]] (modo `$`) y [[quick_link_menu]].
- **Win+V (#71):** → 0x3C (`kClipboardTriggerVk`), sexto argumento de `SetShellKeys`. Abre
  [[sidebar_left]] en modo pegar.
