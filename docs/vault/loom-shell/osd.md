---
tipo: modulo
capa: shell
fuente: [apps/shell/src/osd.h, apps/shell/src/osd.cpp]
aliases: [OSD]
tags: [loom/shell]
---

# osd

Píldora M3E estilo Dynamic Island / notificación iOS centrada justo debajo de [[ii_bar]].

- **Animación:** emerge desde el borde inferior de la barra superior con muelle M3E y se recoge
  suavemente hacia arriba dentro de la barra al cerrarse (`PushAxisAlignedClip` en `y = 0` + muelle
  críticamente amortiguado + escala sutil desde arriba-centro).
- **Modo valor (barra de progreso):** volumen y brillo cuando se cambian desde Loom (`Expect*`),
  evitando duplicar el flyout de Windows para teclas de volumen.
- **Modo aviso de estado OEM (píldoras con insignia tonal + cápsula ON/OFF):**
  - Energía conectada / usando batería (con %) y ahorro de batería (`WM_POWERBROADCAST`).
  - Wi-Fi activado/desactivado, conexión/desconexión con SSID, y Ethernet.
  - Bluetooth activado/desactivado (`RadioService`).
  - Bloq Mayús, Bloq Num y Bloq Despl: recibidos pasivamente desde [[start_blocker]] (`kWmLockKey`)
    mientras el gancho está activo, o por Raw Input (`RIDEV_INPUTSINK`) solo cuando el gancho está apagado
    (evita el conflicto de Windows donde Raw Input de teclado en el mismo proceso omite `WH_KEYBOARD_LL` en foco).
  - Silencio de sonido / micrófono y cambio de modo oscuro/claro.

Lo alimentan [[ii_bar]] y [[sidebar_right]] a través de [[shell-main]] (sembrando el estado inicial
al arrancar para no disparar avisos falsos).
