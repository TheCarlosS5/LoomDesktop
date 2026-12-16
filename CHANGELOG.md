# Changelog

Todos los cambios relevantes de **LoomDesktop** se documentan en este archivo.

## [1.9.0] — 2026-12-16

**Más atajos de Windows cubiertos por Loom y más personalización.** Hay menú propio para `Win+X`, `Win+R` abre la ejecución en el buscador y `Win+V` el portapapeles que pega donde estabas. Llegan los perfiles para compartir tu estilo, las formas de iconos del dock, 6 fuentes nuevas para el reloj HyperOS y el paralaje 3D. Quien tenga `v1.7.0+` recibe esta actualización automáticamente.

### Novedades
- **`Win+X`: menú de enlaces rápidos de Loom (#61).**
  - Tiene los mismos accesos que el de Windows: aplicaciones, energía, Visor de eventos, Administrador de dispositivos, discos, Terminal (también como administrador), Administrador de tareas, Configuración y Explorador.
  - Añade los de Loom: buscar, ejecutar, apagar, escritorio y Configuración de Loom.
  - Se maneja con flechas o con la letra de cada fila.
- **`Win+R` (#61):** abre el buscador de Loom listo para ejecutar un comando.
- **`Win+V` (#71):** abre el historial del portapapeles de Loom. Al elegir una entrada (clic o su número 1–9) se pega en la app en la que estabas, como en Windows.
- **Perfiles `.loomprofile` (#62):**
  - exporta todo tu estilo (colores, barra, dock, relojes, widgets) e importa el de otros;
  - nunca incluye tus carpetas, archivos ni opciones del sistema;
  - antes de importar, Loom guarda tu estilo anterior;
  - están en Configuración → Estilo → Perfiles.
- **Forma de los iconos del dock (#63):** original, círculo, squircle o cuadrado redondeado, sobre una placa del color del tema (blanca en macOS).
- **6 fuentes nuevas para el reloj HyperOS (#64):** Google Sans (Pixel), puntos (estilo Nothing), con serifa, futuristas, artísticos y grotescos.
- **Paralaje 3D (#65):** mientras miras el escritorio, el reloj con profundidad se mueve un poco con el ratón y el paisaje de delante se queda quieto, como en los fondos 3D de HyperOS. No gasta CPU con una app delante.

## [1.8.0] — 2026-12-16

**Más personalización y más Loom en lugar de Windows.** Reloj con profundidad estilo HyperOS, asistente de bienvenida con cuatro estilos (entre ellos **Windows Glass**: dock arriba y barra con música abajo), notificaciones que ya no salen cortadas y los atajos de Windows abriendo los paneles de Loom. Quien tenga `v1.7.0+` recibe esta actualización automáticamente.

### Novedades
- **Reloj con profundidad (HyperOS) (#50):**
  - lo cercano del fondo (montañas, árboles, personas) tapa parte del reloj gigante, y la fecha queda siempre encima;
  - IA local opcional (Depth Anything V2 Small, Apache-2.0, 27 MB, se ejecuta con WinML en tu PC) o, sin descargas, detección del cielo;
  - colocación automática en el cielo y 3 estilos nuevos de reloj (gigante, apilado, contorno);
  - en **Configuración → Extras → Reloj con profundidad**.
- **Asistente de bienvenida (#53):**
  - al instalar eliges Material 3 Expressive, macOS / iOS Glass, Windows Glass o Minimalista, y luego el tema, los colores y los extras;
  - cada elección se ve al instante, y «Saltar» deja todo como estaba;
  - las actualizaciones no lo muestran; se reabre desde Configuración → Estilo.
- **Disposición Windows Glass:**
  - la barra de Loom (música, reloj, bandeja) baja y el dock sube, en cristal;
  - el Inicio, el centro, la bandeja y la píldora de la esquina se adaptan al nuevo borde;
  - el cambio es en vivo, sin reiniciar.
- **Más opciones para el reloj HyperOS (#54):**
  - colores: dos tonos, blanco o acento;
  - números: condensados (HyperOS), finos (iOS) o redondos (One UI).
- **Atajos de Windows que abren Loom (#52):** `Win + A` / `Win + N` (panel derecho), `Win + W` (tablero) y `Win + C` (IA), además de `Win + Q` / `Win + S`. Todo vuelve a Windows al salir.

### Correcciones
- **Notificaciones cortadas (#51):** la tarjeta entraba 26 DIP más arriba y el borde de la ventana le cortaba la parte de arriba. Además, el texto se cortaba a media línea. Ahora el título usa hasta 2 líneas y el cuerpo hasta 4 (3 en el panel derecho), con «…» si sobra texto.

## [1.7.2] — 2026-12-10

Notificaciones cubiertas de verdad por Loom (supresión limpia y reversible de los banners nativos de Windows 11, #35), corrección del Explorador de archivos duplicado en el Dock y cierre de todas las brechas de personalización pendientes. Quien tenga `v1.7.0+` recibe esta actualización automáticamente.

### Correcciones y mejoras
- **Notificaciones cubiertas al 100% por Loom (#35)** (`notification_toasts.*`, `notifications.*`, `settings.h`):
  - Supresión reversible y en tiempo real de la ventana nativa de notificaciones de Windows 11 (`ShellExperienceHost` `"Notificación nueva"` / `"New notification"`) mientras las notificaciones de Loom estén activas (y restauración automática al salir, en pantalla completa o al desactivar la opción).
  - Disparo inmediato (`TriggerPoll`) desde el hook nativo + reintentos breves de commit SQLite WAL para que ninguna notificación se pierda en disco.
  - Posición por defecto cambiada a **Arriba centro (Pixel Heads-Up)** justo debajo de la barra superior, con gesto de deslizar **hacia arriba o hacia los lados** para descartar, lavado tonal M3E y squircle en modo macOS Glass.
- **Dock sin duplicados con el Explorador de archivos y apps AUMID** (`window_tracker.cpp`):
  - Agrupación canónica de todas las ventanas de `explorer.exe` (`Microsoft.Windows.Explorer` y diálogos auxiliares) y emparejamiento de pins por `exe_path` normalizado además de AUMID, evitando que el Explorador (o apps Win32/Electron con AUMID en ejecución) aparezca duplicado en el Dock.
- **Personalización universal completa en superficies secundarias** (`tray_popup.*`, `color_picker.*`, `edge_sliders.*`, `osd.*`, `sidebar_right_quick.cpp`, `wallpaper_carousel.cpp`, `start_menu.cpp`, `ii_bar.cpp`, `main.cpp`):
  - `TrayOverflow`, `TrayTooltip`, `ColorPicker`, `EdgeSliders`, `SidebarRight` (contenedor de tiles y detalle Wi-Fi/Bluetooth), `WallpaperCarousel` y `StartMenu` ahora responden uniformemente a **transparencia global** (`SurfaceFill`), **modo macOS Liquid Glass** (claro y oscuro) y **cambio de fuente en vivo** en todas las ventanas.

## [1.7.1] — 2026-12-09

**Uso diario sin sorpresas**: la barra de tareas de Windows, la pantalla completa y el arranque se comportan bien en todos los casos probados. Quien tenga la 1.7.0 recibe esta versión sola.

### Correcciones
- **El dock ya no flota encima de una franja vacía** cuando la barra de tareas de Windows estaba fijada. Si Explorer (al iniciar sesión) o el usuario quitan el «ocultar automáticamente» mientras Loom corre, Loom lo vuelve a aplicar en unos 2 s. Al salir, la barra vuelve fijada, como la tenía el usuario.
- **Explorador reiniciado:** la barra y el dock vuelven a reservar su espacio. Antes, las ventanas maximizadas quedaban debajo de ellos.
- **Loom arranca antes que Explorer** (inicio de sesión rápido): oculta la barra de Windows en cuanto Explorer aparece.
- **Loom arranca con un juego o video a pantalla completa:** la barra y el dock se quedan apartados hasta que se cierre. Windows solo avisa cuando una app *entra* en pantalla completa.
- **Barra de tareas conservada** (`--keep-taskbar` u opción desactivada): la píldora de la esquina ya no tapa el reloj de Windows.
- **«Ocultar la barra de tareas de Windows»** se aplica al momento, en los dos sentidos, sin reiniciar Loom.
- **Varios monitores:** solo se oculta la barra del monitor principal. Las de los otros monitores siguen ahí, ocultas automáticamente.
- **Escala de interfaz:** tras reiniciarse, la Configuración vuelve a abrirse **delante** y no detrás de las demás ventanas.
- **Actualizaciones:** si la comprobación automática o la descarga fallan (sin internet al arrancar, Wi-Fi tardío), Loom reintenta a los 10 min en vez de esperar 4 h.

## [1.7.0] — 2026-12-09

**Actualizaciones automáticas**: Loom busca, descarga, verifica e instala sus versiones nuevas por sí mismo. Además se corrigen las issues #23–#30.

### Novedades principales
- **Motor de actualizaciones (#26)** (`updater.*`, `update_manager.*`, `loom-host`, Configuración → **Actualizar**):
  - Revisa GitHub 40 s después de arrancar y luego cada 4 h. Descarga en segundo plano el instalador o el `.zip` portable, según cómo esté instalado Loom.
  - **Verifica SHA-256** contra el `digest` del asset y `SHA256SUMS.txt`; si no coincide, se descarta.
  - Avisa con una notificación de Loom. Instala al pulsar **Reiniciar y actualizar ahora**, al siguiente inicio, o tras 20 min sin usar el PC (nunca en juegos, pantalla completa ni con música).
  - Copia instalada: instalador silencioso por usuario, sin pedir administrador, y Loom vuelve a abrirse solo. Copia portable: cambia sus archivos de sitio guardando `*.old` y deshace todo si algo falla.
  - Notificación de «Loom se actualizó a X». Canal **beta**, **Omitir esta versión** y novedades dentro de la app.
  - **Actualización de rescate:** si Loom se cae 3 veces en un minuto, `loom-host` busca una versión nueva y la instala.
- **Panel derecho estilo Android/Pixel (#28, #30):**
  - Deslizar las notificaciones para descartarlas, con resorte, `×` al pasar el ratón, «Limpiar» que las barre todas y desplazamiento con rueda.
  - **Deslizadores plegables** con el botón ☰.
  - **Botones rápidos en páginas** de dos filas, con puntos, arrastre lateral y rueda.
- **Efectos de ventanas configurables (#29):** interruptores para abrir/cerrar, minimizar y ampliar, más la lista `fxExclude` de `.exe` excluidos.

### Correcciones
- **#23 / #25:** el Dock y `Alt+Tab` ya muestran y minimizan apps **elevadas** (Administrador de tareas) y consolas. Usan `SwitchToThisWindow` y `WM_SYSCOMMAND` cuando UIPI bloquea `ShowWindow`.
- **#27:** las pestañas nuevas de Brave/Chrome ya no disparan la animación de ventana: se ignoran las ventanas hijas y las que no son raíz.
- **#30:** la ventana ya no acaba ~0,2 cm desplazada tras animar. Se descuentan los bordes invisibles que incluye `PrintWindow`.
- **#24:** menos riesgo de «No responde»:
  - WindowFX no captura ni oculta apps colgadas;
  - las ventanas ocultas por un efecto se recuperan si Loom se cierra de golpe;
  - `loom-host` reinicia el shell si deja de responder ~35 s.
- Las apps abiertas desde Loom ya no se cierran cuando `loom-host` reinicia el shell (escapan del job object).
- CI: compilación fijada a `windows-2022` (el STL de VS 18 exige Clang 22) y comprobación de que la versión coincide.

> Desde la 1.6.1 o anteriores hay que instalar la 1.7.0 a mano **una vez**; a partir de ahí Loom se actualiza solo.

## [1.6.1] — 2026-12-09

Corrección de hit-testing en áreas con scroll de ambos paneles laterales y vistas previas del Dock más compactas.

### Correcciones y mejoras
- **Recorte exacto de hitboxes con scroll en Panel Izquierdo y Panel Derecho (`sidebar_left.*`, `sidebar_right.*`, `sidebar_right_quick.cpp`)**:
  - Implementada pila de recorte de hitboxes (`PushHotClip` / `PopHotClip`) sincronizada con cada `PushRoundMask` scrolleable (`Imágenes`, `IA`, `Notas`, `Calculadora`, `Portapapeles` en el panel izquierdo; y listas `Wi-Fi`, `Bluetooth`, `Mezclador por app`, `Tareas` y columna principal en el panel derecho).
  - Las imágenes o filas recortadas visualmente por el scroll ya nunca pueden robar clics a los botones superiores (pestañas, editar orden, `← Atrás`, interruptores) ni a los controles inferiores (`Página siguiente`, entrada de texto, chips o pie de lista).
- **Vista previa del Dock más compacta (`dock.cpp`)**:
  - Reducido el tamaño máximo de cada miniatura DWM de `300×200` a `212×132` DIP (`kPreviewControls = 26`, fuente `11.5`, icono de cierre `15`), manteniendo la relación de aspecto exacta y legibilidad nítida sin ocupar de más la pantalla.

## [1.6.0] — 2026-12-09

Notificaciones flotantes nativas de **Loom estilo Pixel** conectadas al flujo real de Windows 11 y a toda la personalización del entorno, centro de notificaciones en vivo en el panel derecho, y corrección definitiva de los 3 fallos de interacción del Dock (clic izquierdo, arrastrar para reordenar y cierre del menú contextual).

### Novedades principales
- **Notificaciones flotantes de Loom estilo Pixel (`NotificationToasts` + `NotificationService`)**:
  - **Captura nativa de notificaciones de Windows 11** leyendo `%LOCALAPPDATA%\Microsoft\Windows\Notifications\wpndatabase.db` en modo solo lectura mediante `winsqlite3.dll` (sistema) + `FindFirstChangeNotificationW` en el hilo de servicios (0% CPU en reposo, sin MSIX ni privilegios elevados).
  - **Tarjetas GPU fluidas a 60/120 fps**: entrada/salida por resorte expresivo, reacomodo suave de pila vertical, **gesto de deslizar horizontal 1:1 para descartar**, **pausa automática al pasar el ratón** con botón `×` y barra de cuenta regresiva suave, clic para enfocar/abrir el panel de notificaciones y liberación automática de superficie GPU al vaciarse.
  - **3 posiciones configurables** en `Configuración → Extras`: **Arriba derecha**, **Arriba centro (Pixel)** y **Abajo derecha**, además de botón **`Probar notificación`** para previsualizar el estilo al instante.
  - **Conectado a toda la personalización**: paleta dinámica HCT, oscuro/claro, preset **M3E** (tarjeta píldora de 26 DIP con insignia circular tonal) y **macOS Liquid Glass**, transparencia global (con suelo de legibilidad sobre widgets), fuente seleccionada, escala de interfaz, Modo Juego (movimiento reducido) y pausa en pantalla completa.
- **Centro de notificaciones en vivo (`SidebarRight`)**:
  - La tarjeta `Notificaciones` del panel derecho (`Win + Alt + N`) ahora muestra el historial real de notificaciones recientes de Windows con nombre de app, título, resumen y botón **`Limpiar`** (conservando el sticker personalizado cuando está vacío).

### Correcciones del Dock y Widgets (`Dock` + `WindowTracker` + `DesktopWidgets`)
- **Widgets visibles siempre al pulsar «Mostrar escritorio» (`widgets.*`, `corner_pill.*`, `main.cpp`)**: al pulsar **Mostrar escritorio** estando ya en el escritorio (o mediante `Win + D` / `CornerPill` / barra superior), `Progman` subía al tope de las ventanas normales dejando los widgets detrás porque `OnForeground` no se disparaba y `SetWindowPos` contra `GW_HWNDPREV` topmost era ignorado por Win32. Ahora `PinToDesktop` maneja `WS_EX_TOPMOST` con `HWND_TOP`, `DesktopWidgets` bloquea `SC_MINIMIZE`, instala un hook ligero `EVENT_OBJECT_REORDER` en el hilo de `Progman` y re-ancla los widgets en cada `ToggleDesktop()`.
- **Clic izquierdo en apps del Dock corregido (`dock.cpp`)**: `DCompWindow::PointerEvent` liberaba la captura de ratón antes de disparar `OnPointerUp()`, provocando que `WM_CAPTURECHANGED` limpiara `pressed_hit_` y descartara `ClickApp()`. Ahora hacer clic izquierdo sobre cualquier app fijada o abierta **abre, restaura, enfoca o minimiza** la app de inmediato sin depender de la vista previa.
- **Arrastrar iconos para reordenar corregido y persistente (`dock.cpp`, `window_tracker.*`)**: corregida la misma carrera de `WM_CAPTURECHANGED` y añadido intercambio inmediato de `rect` durante el arrastre + `WindowTracker::SetOrder()` para que tanto los iconos fijados como las apps abiertas conserven su nuevo orden tras arrastrarlos.
- **Cierre inmediato del menú contextual del Dock al hacer clic izquierdo (`dock.cpp`)**: al ser el Dock una ventana `WS_EX_NOACTIVATE`, hacer clic izquierdo sobre el Dock no enviaba `WM_ACTIVATE(WA_INACTIVE)` a `DockContextMenu`. Ahora `Dock::OnPointerDown` cierra automáticamente `DockContextMenu` de inmediato y consume limpiamente ese primer clic.

## [1.5.0] — 2026-12-09

Nuevos efectos de ventanas **Android** (recogida y lanzamiento en squircle desde el icono del Dock) y **macOS** (Genie de 72 tiras con brillo de cristal), **rebote físico de los iconos del Dock** al llegar o abrir una app, animación al **cerrar apps** y solución definitiva de raíz al fallo de `Alt + Tab` en Windows 11.

### Novedades principales
- **Efecto de ventanas estilo Android (`WindowFX` — preset por defecto en M3E)**:
  - Al **cerrar** o **minimizar** una aplicación, la ventana se recoge con arco parabólico transformándose suavemente en un **squircle redondeado con el icono real de la app** directamente dentro de su posición en el Dock, con onda tonal M3E al aterrizar.
  - Al **abrir** o **restaurar**, la ventana nace expandiéndose desde el icono del Dock con transición continua icono → ventana real (handoff en 2 frames sin aparición prematura).
  - Caché ligera de capturas de ventanas recientes para animar también el **cierre** de apps (`EVENT_OBJECT_HIDE` / `EVENT_OBJECT_DESTROY`).
- **Efecto de ventanas estilo macOS pulido (`WindowFX`)**:
  - **Quartz Genie de 72 tiras** con embudo seno-cúbico, brillo especular de cristal líquido deslizándose por el embudo, resplandor suave sobre el icono del Dock y apertura/zoom estilo macOS Sequoia con reborde vítreo limpio (sin overshoot artificial).
  - Compatible con `settings.json` previos (`"genie"` se asigna automáticamente a `"macos"`).
- **Rebote físico de iconos en el Dock (`Dock::BounceIconFor`)**:
  - Resorte subamortiguado (`SpringSpec{420, 0.44}`) con salto vertical (~12 DIP) y *squash-and-stretch* cada vez que una app se recoge o se lanza desde su icono.
  - Si el Dock está en modo ocultable, se asoma brevemente (~780 ms) para mostrar el aterrizaje y el salto del icono antes de guardarse suavemente.
- **Solución definitiva de `Alt + Tab` en Windows 11 (`StartBlocker` + `AltTabSwitcher`)**:
  - `AltTabSwitcher` ahora opera como ventana `WS_EX_NOACTIVATE` mientras navegas con `Alt` mantenido, y el disparador `WM_HOTKEY (0x9A)` de permisos de foco se emite únicamente al soltar `Alt` (`CommitSession`). Esto elimina de raíz la carrera de foco de DWM/Windows 11 que pausaba `WH_KEYBOARD_LL` ~250 ms y dejaba escapar `Conmutación de tareas` (`XamlExplorerHostIslandWindow`).
  - Eliminado `GetWindowTextW` y el falso positivo sobre `XamlExplorerHostIslandWindow` en `IsWindowsAltTabForeground()`.
- **Transparencia global de superficies (`m3e::SetSurfaceTransparency` / `SurfaceFill`)**:
  - La transparencia (`0%–70%`) ahora se aplica en vivo a **todas** las superficies de Loom (barra superior, Hub superior, Dock, menús y miniaturas del Dock, paneles izquierdo y derecho, widgets de escritorio, editor de widgets, menú Inicio, buscador, `Alt + Tab`, píldora de esquina, OSD y ajustes) manteniendo texto e iconos al 100% de nitidez.
- **Dock pulido con arrastre y menú contextual nativo (`Dock` + `DockContextMenu`)**:
  - Arrastra cualquier icono horizontalmente en el Dock para reordenar apps fijadas y abiertas (arrastrar una app abierta hacia la zona fijada la fija automáticamente en esa posición).
  - Clic derecho sobre cualquier icono abre un menú contextual nativo M3E / macOS Glass con **Abrir / Nueva ventana**, **Fijar / Desfijar del dock**, **Minimizar / Traer al frente**, **Abrir ubicación** y **Cerrar ventana(s)**.
- **Selector de idioma de teclado `Win + Espacio` en Loom + ocultado en pantalla completa sin bordes (`CornerPill` + `StartBlocker`)**:
  - `Win + Espacio` ahora es interceptado por Loom (`kLangTriggerVk = 0x9B`) para alternar la distribución de teclado mostrando la píldora OSD animada de Loom (`Español (Colombia) · ESO`, `English · ENU`, etc.) sin abrir el panel de Windows.
  - `CornerPill` ahora detecta también apps y juegos en **modo ventana sin bordes a pantalla completa** para ocultarse siempre.
- **Widgets con sombreado personalizable y rejilla de alineación activable (`DesktopWidgets` + `WidgetGridOverlay`)**:
  - Sombreado configurable en 4 niveles (`Ninguno / Suave / Medio / Alto`) desde el editor de widgets y `Configuración → Extras`.
  - Nueva rejilla translúcida click-through de **24 DIP** activable/desactivable (`Rejilla: Sí / No`) con ajuste magnético en tiempo real al arrastrar widgets para alinearlos parejos.
- **Panel izquierdo ampliado con 6 herramientas y orden personalizable (`SidebarLeft`)**:
  - Nuevas herramientas nativas junto a **IA** e **Imágenes**: **Notas rápidas** (persistentes), **Calculadora científica** (con vista previa en vivo e historial copiable), **Historial de portapapeles** en vivo y **Temporizador de enfoque** con aviso sonoro.
  - Botón de edición en la barra superior del panel izquierdo para reordenar las herramientas a gusto (guardado en `settings.json`).
- **Documentación**: añadida la regla obligatoria de conectar cada nueva integración con todo el sistema de personalización en `docs/vault/Para agentes.md` y `docs/ARCHITECTURE.md`.

## [1.4.2] — 2026-12-09

Pulido de compositor para **`WindowFX`**: la ventana real ya no aparece antes de que termine la animación.

### Mejoras
- **Ocultación instantánea (`LWA_ALPHA = 0`) + handoff en 2 frames (`WindowFX`)**:
  - En **Abrir**, **Restaurar desde el Dock**, **Maximizar / Ampliar** y **Des-maximizar**, `WindowFX` oculta visualmente la ventana real en `<0.05 ms` antes de animar su textura en GPU a 100% opacidad, restaura exactamente su estilo `GWL_EXSTYLE` original detrás del último frame y retira el overlay 2 frames después (cero aparición prematura, cero parpadeo, cero doble ventana).
  - Temporizador de seguridad (`650 ms`) y `UncloakAll()` al salir, pausar o cambiar de estilo; respeta apps con transparencia personalizada o privilegios elevados.
  - **Lámpara Mágica (Genie)** mejorada a **64 tiras horizontales** con captura de hasta `1080 px`, sombras proyectadas suaves y curvas exponenciales/quínticas más fluidas en todos los presets.

## [1.4.1] — 2026-12-09

Correcciones de estabilidad para pulsaciones múltiples de `Tab` manteniendo `Alt` y falso positivo de pantalla completa en `WindowFX`.

### Correcciones
- **`Alt + Tab` manteniendo `Alt` con múltiples `Tab` (`StartBlocker` + `AltTabSwitcher`)**:
  - Auto-recuperación de `combo_queuing` / `win_down` para que nunca reenvíe `Alt + Tab` a Windows tras un `Win+tecla` con `Win UP` perdido.
  - Sincronización atómica `StartBlocker::ResetAltTab()` + manejo de `WM_ACTIVATE (WA_INACTIVE)` y `SC_KEYMENU` en `AltTabSwitcher`.
  - Detección de `IsWindowsAltTabForeground()` (`MultitaskingViewFrame` / `XamlExplorerHostIslandWindow`): si el selector nativo de Windows llegara a abrirse desde una ventana con privilegios de administrador, nunca se queda congelado ni compite con Loom.
  - Debounce actualizado por cada `Tab` (`last_step_at_`) comprobando `VK_MENU` / `VK_LMENU` / `VK_RMENU`.
- **`WindowFX` sin falso positivo de pantalla completa (`window_fx.cpp`)**:
  - La capa transparente ahora mide `monitor_h - 1` (igual que `Snowfall`), evitando que Windows dispare `ABN_FULLSCREENAPP` y oculte la barra/dock o libere atajos durante cada animación.

## [1.4.0] — 2026-12-09

Motor nativo de **efectos animados de ventanas (`WindowFX`)** acelerados por GPU para abrir, minimizar, restaurar y ampliar/maximizar ventanas, más reescritura robusta del selector **`Alt + Tab`** para doble pulsación rápida sin fugas del selector de Windows.

### Novedades principales
- **Efectos de ventanas nativos acelerados por GPU (`WindowFX`)**:
  - Superficie DirectComposition click-through que solo existe durante la transición (**0% CPU y 0 MB VRAM en reposo**, cero inyección de DLLs en otras apps).
  - Cubre **Abrir**, **Minimizar hacia el icono exacto de esa app en el Dock**, **Restaurar desde el Dock**, **Maximizar / Ampliar** y **Des-maximizar**.
  - **4 estilos seleccionables** en `Configuración → Extras` (`Efectos de ventanas`):
    - **Lámpara Mágica (macOS Genie):** deformación curva de 44 tiras horizontales siguiendo una sigmoide cúbica directamente hacia/desde el icono del Dock + pulso luminoso.
    - **M3E Elástico:** muelles con overshoot suave y halo tonal del color dinámico.
    - **Hyprland:** pop-in ágil con deslizamiento vertical y borde acentuado.
    - **Suave (Fade):** escala y opacidad minimalistas ultra rápidas.
  - Desactiva temporalmente la animación tiesa `iMinAnimate` de Windows mientras `WindowFX` está activo y la restaura automáticamente al salir, en Modo Juego o en pantalla completa.
- **Reescritura determinista de `Alt + Tab` (`StartBlocker` + `AltTabSwitcher`)**:
  - Seguimiento explícito del estado de `Alt` en el gancho (`alt_held` + `LLKHF_ALTDOWN`) y sesiones numeradas (`alt_tab_seq`) en un único canal ordenado (`Open / Step / Commit / Cancel`).
  - `WM_HOTKEY (0x9A)` solo otorga derechos de foco (`GrantForeground`) sin provocar dobles pasos ni carreras.
  - Historial **MRU real** (`NoteForeground`) que garantiza que un doble `Alt + Tab` rápido alterne `A → B → A` con precisión de milisegundos sin filtrar el `Alt + Tab` de Windows.

## [1.3.0] — 2026-12-09

Ajustes rápidos completos de Windows 11, píldora de idioma y Mostrar escritorio en la esquina inferior derecha, selector nativo `Alt + Tab` con miniaturas GPU en vivo, cobertura de `Win + Q` / `Win + S` y paneles responsivos en anchos estrechos.

### Novedades principales
- **Controles rápidos de Windows 11 en el panel derecho (`SidebarRight`)**:
  - Nuevos mosaicos integrados del panel de Wi-Fi, sonido y batería de Windows 11: **Luz nocturna** (filtro cálido reversible en vivo vía gamma), **Ahorro de batería** (con porcentaje/estado en tiempo real), **Modo avión**, **Proyectar** (`DisplaySwitch.exe`), **Transmitir**, **Zona Wi-Fi**, **Compartir cerca** y **Accesibilidad**, más indicador de batería en la cabecera.
- **Píldora flotante en la esquina inferior derecha (`CornerPill`) y Dock más limpio**:
  - Nueva píldora flotante al ras de la esquina inferior derecha con **selector de idioma/teclado** (`ESP`/`ENG` en vivo) y botón **Mostrar escritorio** (`IShellDispatch4::ToggleDesktop`), adaptada a M3E y macOS Liquid Glass y configurable en `Configuración → Dock`.
  - Se retiró el botón de fijar del propio Dock; **Fijar el dock** se gestiona limpiamente desde `Configuración → Dock`.
- **Selector nativo `Alt + Tab` (`AltTabSwitcher`)**:
  - Reemplazo nativo con miniaturas DWM en vivo (`DwmRegisterThumbnail`), cambio de foco fiable vía `WM_HOTKEY` + `SwitchToThisWindow`, soporte de ratón/teclado y estilos M3E y macOS Liquid Glass. Configurable en `Configuración → Sistema`.
- **Cobertura de `Win + Q` y `Win + S` (`StartBlocker` + `Hotkeys`)**:
  - `Win + Q` y `Win + S` abren directamente el Buscador/Spotlight de Loom en lugar de abrir la búsqueda de Windows.
- **Módulo central útil en la barra superior (`IiBar`)**:
  - Nuevo selector **Módulo central** en `Configuración → Barra`: **Accesos rápidos** por defecto (Buscar, Fondos, Ajustes y Mostrar escritorio) o **Escritorios virtuales** clásicos.
- **Paneles laterales responsivos sin solapamientos (`80%–90%`)**:
  - Corregido el solapamiento entre la píldora de tiempo encendido y los botones del sistema, botones de energía apilados en anchos estrechos, tarjetas Wi-Fi/Bluetooth compactas, rejilla de 3 columnas al editar mosaicos, calendario adaptado y pestañas ajustables en `SidebarLeft`.
- **GIF personalizado simplificado (`Configuración → Extras`)**:
  - Se eliminó la galería predefinida de GIFs externos y se dejó únicamente el selector directo para elegir tu propio GIF/imagen o quitarlo.

## [1.2.0] — 2026-12-08

Rediseño completo del modo **macOS / iOS Liquid Glass** en todas las superficies del escritorio y corrección de la tecla `Win` sobre juegos/apps en pantalla completa.

### Novedades principales
- **Modo `macOS / iOS Liquid Glass` integral (todas las superficies)**:
  - Nuevo primitivo nativo `Painter::GlassPanel` (vidrio líquido con brillo especular vertical y doble borde luminoso) y `Painter::TrafficLights` (semáforos rojo/amarillo/verde con glifos en hover).
  - **Barra de menú macOS (`IiBar`)**: logo Apple en la esquina superior izquierda, app activa en negrita (`Finder` en escritorio) en línea horizontal limpia y brillo vítreo continuo/flotante/píldoras.
  - **Dock macOS (`Dock` + `DockPreview`)**: bandeja en vidrio líquido, logo Apple por defecto con el preset, zoom con muelles suaves y punto indicador circular luminoso bajo las apps abiertas.
  - **Spotlight (`Launcher`)**: superficie en vidrio líquido, lupa limpia sin contenedor circular y barra de selección azul macOS (`#0A84FF`).
  - **Centro de Control (`SidebarRight`)**: deslizadores gruesos en píldora blanca estilo iOS/macOS, medallones circulares azules en tarjetas traslúcidas e interruptores verdes iOS (`#34C759`).
  - **Ajustes del Sistema (`SettingsWindow`)**: semáforos macOS en la esquina superior izquierda (el botón rojo cierra la ventana), controles segmentados azules e interruptores verdes iOS.
  - **Menú Inicio, `SidebarLeft`, `TopHub`, `PowerOverlay`, `WallpaperCarousel` y Widgets de escritorio**: todos adaptados con vidrio líquido y opacidad calibrada para máxima legibilidad sobre ventanas con texto.
- **Tecla `Win` en juegos / pantalla completa o ventana completa sin bordes**:
  - Ahora al abrir el Menú Inicio con `Win` mientras un juego o app está en pantalla completa (`ABN_FULLSCREENAPP`), **tanto la barra superior (`IiBar::SetStartOpen`) como el Dock (`Dock::SetStartOpen`)** emergen juntos por encima (`HWND_TOPMOST`) y vuelven a ocultarse automáticamente al cerrar el Menú Inicio.

## [1.1.0] — 2026-12-08

Actualización mayor de personalización, animaciones fluidas, identidad visual y pruebas de estrés.

### Novedades principales
- **Barra superior editable y modular (`IiBar`)**:
  - **Modo edición interactivo** (desde `Configuración → Barra` o clic derecho en la barra): arrastra los módulos horizontalmente para reordenarlos en vivo, haz clic derecho en un módulo para ocultarlo o mostrarlo, y guarda o restablece al instante.
  - **3 estilos visuales**: **Continua**, **Flotante** (píldora completa) y **Píldoras** (islas separadas por módulo).
  - **Transparencia configurable** (`0%`, `15%`, `30%`, `50%`, `70%`).
- **Pantalla de energía centrada tipo GNOME / M3E (`PowerOverlay`) + `Alt + F4` en el escritorio**:
  - Intercepta `Alt + F4` exclusivamente cuando el escritorio de Windows está enfocado (las ventanas de apps siguen cerrándose normalmente) y reemplaza el menú pequeño de apagado en el Menú Inicio.
  - 5 botones grandes centrados (**Bloquear · Suspender · Reiniciar · Apagar · Cerrar sesión**) con muelles por tarjeta y atajos de teclado (`L · S · R · P · O`, flechas + `Enter`, `Esc`).
- **Preset visual `macOS / iOS Glass` a 1 clic**:
  - Interruptor rápido en `Configuración → Estilo` entre **Material 3 Expressive** y **macOS / iOS Glass** (barra y dock traslúcidos con borde especular, zoom de iconos estilo macOS, resortes suaves tipo Apple y píldoras **Dynamic Island** en obsidiana).
- **Letras sincronizadas fluidas en `TopHub` (pestaña `Música`)**:
  - Reproductor compacto dividido + panel de letras LRCLIB con animaciones continuas a 60/120 fps: píldora activa deslizante con muelles, interpolación suave de tamaño/opacidad/desplazamiento por línea y fundido degradado en los bordes superior e inferior.
- **Modo Juego (reducir animaciones)**:
  - Disponible en `Configuración → Sistema` y como botón rápido (`Modo juego`) en el panel derecho, con notificación OSD. Reduce muelles globales (`SetReducedMotion`) y pausa nieve, ondas y ecualizadores para liberar CPU/GPU al jugar.
- **Identidad visual y logo minimalista propio**:
  - Nuevo icono minimalista embebido como recurso Win32 (`loom.ico`, 16–256 px) en `loom-shell.exe`, `loom-host.exe`, Menú Inicio, Administrador de tareas e instalador `LoomDesktop-Setup-1.1.0.exe`.
- **Compatibilidad con StartAllBack**:
  - Detección automática de StartAllBack en el instalador Inno Setup y en `Configuración → Sistema` recomendando deshabilitarlo o desinstalarlo para evitar conflictos con la barra y el Menú Inicio.
- **Mejoras de pruebas de estrés**:
  - Doble pulsación rápida de la tecla `Win` corregida (hilo emisor FIFO dedicado + disparador `0x97` sin modificadores + `IsRestorableFocusTarget` en `DCompWindow`), evitando aperturas accidentales del Inicio/Buscar de Windows.
  - La nieve ahora aterriza, se acumula y se sacude sobre la píldora del Dock (`Dock::PillScreenRect`) sin convertir el Dock en ventana de aplicación.
  - El zoom de iconos del Dock viene desactivado por defecto (`dock_magnify = false`, activable en Dock o con el preset macOS/iOS).

## [1.0.0] — 2026-12-08

Primera release pública con instalador nativo para Windows 11 x64 y paquete portátil.

### Novedades principales
- **Instalador nativo de Windows 11 (`LoomDesktop-Setup-1.0.0.exe`)** hecho con Inno Setup 6:
  - Instalación por usuario sin UAC en `%LOCALAPPDATA%\LoomDesktop\app`.
  - Inicio automático opcional en **prioridad alta** (`loom-host.exe --startup`) con espera segura a `explorer.exe`.
  - Cierre ordenado (`--quit`) en actualizaciones y restauración automática de la barra de tareas al desinstalar.
  - CRT estático sin dependencias externas (no requiere VC++ Redistributable).
- **Hub superior M3E (`TopHub`)**:
  - Desplegable centrado bajo la barra al pulsar el reloj, fecha, música o recursos (`Resumen`, `Música`, `Rendimiento`).
  - Reproductor de música consolidado en una sola pestaña (`Música`) con barra ondulada M3E.
  - Tarjeta de **GIF transparente / imagen animada personalizable** en `Resumen` (`hub-art.gif` con respaldo a `sticker.gif`).
- **Avisos de estado tipo OEM con retracción estilo iOS (`Osd`)**:
  - Píldoras M3E que emergen desde la barra superior y se recogen suavemente hacia arriba.
  - Eventos de cargador / batería, ahorro de batería, Wi-Fi (encendido/apagado + SSID), Ethernet, Bluetooth, Bloq Mayús / Bloq Num / Bloq Despl (vía Raw Input, 0% CPU en reposo), silencio de sonido / micrófono y modo oscuro / claro.
- **Carrusel de fondos de pantalla (`Ctrl + Win + Shift + W`)**:
  - Navegación horizontal fluida con carpeta local configurable.
  - Botones online integrados: **Konachan** (anime panorámico) y **Aleatorio serio** (Wallhaven HD).
- **Personalización tipo crDroid**:
  - 21 fuentes abiertas integradas con selector visual en vivo en `Configuración de Loom`.
  - 10 estilos de reloj en los widgets de escritorio (incluyendo *Nothing Dot Matrix*, *LMO Albert Split*, *Cyber*, *Sketch*, *Editorial Serif* y *Typewriter*).
- **Fiabilidad del Dock y paneles en cualquier PC**:
  - Solucionado el conflicto de reserva AppBar del dock fijado con `TrayHost` (`TrayHost::ScopedYield` + reenvío síncrono `WM_COPYDATA` + re-registro al reiniciar Explorer).
  - Auto-escalado del dock con muchas aplicaciones y sincronización con paneles laterales (`SetWindowRgn` + `on_layout_changed`).
  - Pestaña de galería renombrada a **Imágenes** y modo navideño del dock simplificado a gorritos.
