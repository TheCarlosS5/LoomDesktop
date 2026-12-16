---
tipo: concepto
tags: [loom/historia]
---

# Historia del proyecto

Resumen de los hitos de `docs/BITACORA.md`; los detalles están allí.

1. **Fase 0–1:**
   - Andamiaje, `loom_core` y [[loom-host]].
   - Motor DComp + D2D ([[Motor de ventanas]]), [[spring]] y paleta M3 ([[palette]]).
2. **Barra ii** ([[ii_bar]]): AppBar, esquinas, ventana activa, recursos, multimedia, escritorios,
   reloj, batería, tema animado desde el fondo.
3. **Panel izquierdo** ([[sidebar_left]]): chat con Gemini ([[gemini]]) y navegador de boorus
   ([[booru]]).
4. **Panel derecho** ([[sidebar_right]]): deslizadores, mezclador, botones rápidos, Wi-Fi y
   Bluetooth en el sitio, calendario, tareas.
5. **Dock** ([[dock]]): apps fijadas y abiertas, miniaturas DWM, modo fijo.
6. **Ocultar la barra de tareas** ([[taskbar]]), **Inicio propio** ([[start_menu]],
   [[start_blocker]]) y **bandeja propia** ([[tray_host]]).
7. **Buscador** ([[launcher]]), **ajustes** ([[settings_window]]), **OSD** ([[osd]]).
8. **Widgets de escritorio** ([[widgets]]): reloj, foto, recursos, música (con [[lyrics]]), clima,
   calendario, perfil y temporizador.
9. **2026-12-07 (1):**
   - Alt+Tab y foco.
   - Widgets más fieles, perfil y stickers ([[stickers]]).
   - Tonos ([[tones]]) y cuentagotas ([[color_picker]]).
10. **2026-12-07 (2):**
    - Dock como en macOS.
    - Tamaño de Loom ([[Escalado de la interfaz]]).
    - Deslizadores de borde separados ([[edge_sliders]]).
    - Sitios de fondos, claves y NSFW.
    - Navidad ([[seasonal]]) y nieve ([[snow]]).
11. **2026-12-07 (3):**
    - Dock sin fantasma.
    - Bandeja que no pierde iconos.
    - Tema de temporada apagado en instalaciones nuevas.
    - Paquete portátil.
    - Esta bóveda.
12. **2026-12-08:**
    - Arreglada la reserva de AppBar del [[dock]] fijado cuando [[tray_host]] está activo
      (`TrayHost::ScopedYield` + reenvío síncrono de `WM_COPYDATA` + re-registro si Explorer reinicia).
    - Ajuste automático del [[dock]] cuando tiene muchas apps (se encoge suavemente dentro del monitor
      y atenúa el zoom para no desbordarse).
    - Sincronización dock ↔ paneles laterales (`on_layout_changed`), recolocación al ensanchar
      [[sidebar_left]] con `Ctrl+O` y recorte `SetWindowRgn` para que su zona transparente no tape el
      dock.
    - Paquete de 19 fuentes OFL/Apache de crDroid y LMOSystemUIClock con selector en vivo en
      [[type_engine]] y [[settings_window]].
    - 10 estilos de reloj en [[widgets]] (incluyendo Nothing Dot Matrix, LMO Albert Split, Audiowide,
      Cabin Sketch, Editorial Serif y Typewriter).
    - Rediseño compacto de [[settings_window]] con cuadrícula visual de fuentes y selector de carpeta
      de fondos.
    - Nuevo [[top_hub]] centrado bajo la barra (Resumen, Música, Rendimiento) al hacer clic en reloj,
      fecha, música o recursos; controles de música solo en su pestaña + tarjeta personalizable de GIF
      transparente animado en Resumen.
    - Nuevo [[wallpaper_carousel]] horizontal M3E con `Ctrl+Win+Shift+W`, carpeta configurable y
      botones aleatorios online (**Konachan** anime + **Aleatorio serio** vía Wallhaven).
    - [[osd]] mejorado con avisos de estado tipo OEM (energía, batería, Wi-Fi, Bluetooth, Ethernet,
      Bloq Mayús/Num/Despl por Raw Input, silencio de audio/mic y tema oscuro) con retracción suave
      hacia arriba estilo iOS dentro de la barra.
    - Pestaña "Anime" de [[sidebar_left]] renombrada a **Imágenes**; tema navideño del dock dejado solo
      con gorritos (sin luces).

    - Pruebas de estrés y pulido v1.0.1:
      - Arreglada doble pulsación rápida de la tecla Win en [[start_blocker]] (`0xE8` + guarda
        `releasing`/`deferred_win_vk` + sin `MOD_NOREPEAT` + `RecentlyDismissed`).
      - [[snow]] ahora se posa, apila y se sacude sobre la píldora del [[dock]] (`Dock::PillScreenRect`)
        sin convertir el dock en ventana normal.
      - Efecto de zoom estilo macOS del [[dock]] desactivado por defecto (`dock_magnify = false`).
      - Pestaña **Música** de [[top_hub]] rediseñada en dos columnas: reproductor compacto + **letra
        sincronizada en vivo** (LRCLIB) con ecualizador M3E de respaldo.

13. **2026-12-09 (v1.3 → v1.6.1):**
    - Efectos de ventanas ([[window_fx]]): Android, macOS Genie y rebote del [[dock]].
    - Transparencia global, `Alt+Tab` definitivo y notificaciones nativas estilo Pixel
      ([[notifications]]).
    - Recorte de hitboxes con scroll.
14. **2026-12-09 (v1.7.0):**
    - **Actualizaciones automáticas** ([[updater]], [[update_manager]], [[loom-host]]): búsqueda,
      descarga verificada con SHA-256, instalación silenciosa o portable, rescate ante caídas.
    - Issues #23–#30: Dock y `Alt+Tab` con apps elevadas, animación fuera de las pestañas del navegador
      y configurable, desplazamiento de 7 px, vigilante de cuelgues.
    - Panel derecho estilo Pixel: notificaciones que se deslizan, deslizadores plegables, botones en
      páginas.
    - CI en `windows-2022`.
15. **2026-12-09 (v1.7.1):** casos de uso diario.
    - La barra de tareas fijada ya no deja el dock flotando ([[taskbar]]).
    - Reservas tras reiniciar Explorer ([[appbar]]), arranque durante pantalla completa ([[ii_bar]]).
    - Píldora con la barra de Windows visible ([[corner_pill]]), opción en vivo, varios monitores.
    - Configuración delante tras cambiar la escala, reintento del actualizador sin internet.

16. **2026-12-14** · [[alt_tab]] recorre todas las ventanas por páginas. [[Pruebas]] incluye sesiones de teclado solapadas y estrés gráfico en un escritorio aislado.

17. **2026-12-14** · Auditoría de estabilidad. Persistencia de efectos y actualizaciones,
    independencia de Inicio y Alt+Tab, cierre de servicios y pruebas de carga en [[Pruebas]].

18. **2026-12-16** · v1.8.0: notificaciones sin cortes ([[notifications]]); `Win+A/N/W/C` abren los
    paneles de Loom ([[start_blocker]]); reloj con profundidad estilo HyperOS ([[wallpaper_depth]],
    [[widgets]]); [[welcome_wizard]] con cuatro estilos, entre ellos Windows Glass (dock arriba y barra
    abajo, [[shell_layout]]); colores y números del reloj HyperOS. Investigación en
    `docs/PERSONALIZACION.md`.

19. **2026-12-16** · v1.9.0: `Win+X` ([[quick_link_menu]]), `Win+R` y `Win+V` abren Loom
    ([[start_blocker]], [[sidebar_left]]); perfiles `.loomprofile` ([[profiles]]); formas de iconos del
    [[dock]]; fuentes de Loom y paralaje en el reloj HyperOS ([[widgets]], [[type_engine]]).

**Meta a largo plazo (nivel crDroid):**
- Personalización profunda tipo Custom ROM: más relojes, más widgets, tonos de notificación, barra
  superior configurable (activar/reordenar elementos) y **pantalla de apagado centrada estilo
  GNOME/M3E** (`Alt+F4` en escritorio y botón de apagado del menú Inicio con botones grandes centrados).

**Pendiente** (según `ARCHITECTURE.md`):
- Varios monitores.
- Iconos de apps por espacio de trabajo.
