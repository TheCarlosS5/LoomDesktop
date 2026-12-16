---
tipo: concepto
tags: [loom/trampas]
---

# Trampas conocidas

Cosas que ya fallaron. Léelo antes de tocar ventanas o hablar con Windows.

1. **Una ventana topmost del tamaño exacto del monitor cuenta como «app a pantalla completa».**
   - Explorer envía `ABN_FULLSCREENAPP` y Loom esconde la barra y el dock: parpadeo.
   - La capa de nieve mide 1 px menos ([[snow]]).
2. **Cambiar el tamaño o la posición de una ventana DComp enseña un fotograma viejo.**
   - `SetWindowPos` actúa al momento; el dibujo nuevo llega un fotograma después.
   - El dock ya no cambia de tamaño al pasar el ratón: usa `SetWindowRgn` para el área de clic
     ([[dock]]).
3. **La bandeja de Explorer se pone delante de la de Loom cada pocos segundos.**
   - Los iconos van a la primera `Shell_TrayWnd` del orden en pantalla.
   - Un `SetWinEventHook` sobre Explorer devuelve la ventana de Loom al frente al instante
     ([[tray_host]]).
4. **Iconos de tamaños distintos.**
   - Algunos iconos traen mucho margen transparente: se recortan.
   - Las apps antiguas sin versión de 256 px salen como un icono pequeño enmarcado: se usa la de 48 px
     ([[window_tracker]]).
5. **Búsqueda del elemento bajo el ratón (hit-test) en orden inverso.** En [[sidebar_left]], el
   último `AddHot` gana. Registra primero el área grande y después el botón que va encima.
6. **WinRT puede devolver S_OK con un puntero nulo.** Usa `TryWinRtCall` ([[winrt_safe]]).
7. **Foco tras cerrar un panel.** Si no se devuelve el foco, el primer Alt+Tab «no agarra»
   ([[dcomp_window]], [[activity]]).
8. **DDC/CI y WMI de brillo pueden colgarse.** Por eso [[brightness]] tiene su propio hilo y solo
   aplica el último valor.
9. **Git Bash convierte `/mode` en una ruta** al pasarlo a PowerShell. Usa `MSYS_NO_PATHCONV=1` en
   las pruebas.
10. **Enlazar con Loom abierto falla** con «permission denied». Ciérralo antes.
11. **Ahorro de CPU.** Las animaciones continuas (como la nieve) van con un temporizador de 33 ms, no
    al ritmo del monitor (12,8 % → 6,6 % de un núcleo).
12. **`SHAppBarMessage` + `TrayHost` (`Shell_TrayWnd`).** `shell32` pide memoria compartida
    (`SHAllocShared`) para el PID de la primera ventana `Shell_TrayWnd`. Si la de [[tray_host]] está
    delante de Explorer, reenviar el `WM_COPYDATA` falla en silencio (`ABM_NEW` o `ABM_SETPOS` no
    reservan el área de trabajo y el dock fijado tapa las ventanas). Solución: `TrayHost::ScopedYield`
    cede el z-order a Explorer durante cada llamada a `SHAppBarMessage` en [[appbar]] y [[taskbar]].
13. **UIPI y las ventanas elevadas** (Administrador de tareas, apps «como administrador»).
    - Fallan en silencio: `ShowWindow(Async)` y `SetForegroundWindow` desde Loom, y también `SendInput`
      mientras una de ellas está en primer plano.
    - Funcionan: `SwitchToThisWindow` y `PostMessage(WM_SYSCOMMAND)` ([[window_utils]]).
    - En pruebas en vivo, minimiza antes la ventana elevada o los clics simulados no llegan.
14. **Chromium crea ventanas por pestaña.** Son hijas o no son raíz. Filtra con `WS_CHILD` y
    `GetAncestor(GA_ROOT) == hwnd` o se animan como si fueran apps.
15. **`PrintWindow` incluye los bordes invisibles** (unos 7 px a cada lado en Windows 11). Recorta hasta
    `DWMWA_EXTENDED_FRAME_BOUNDS` o la imagen queda desplazada ([[window_fx]]).
16. **El job object de [[loom-host]] mata a los hijos.** Sin `SILENT_BREAKAWAY_OK`, todo lo que el shell
    abre (apps, el instalador de una actualización) muere cuando el shell se reinicia.
17. **El runner `windows-latest` de GitHub cambió a VS 18**, cuyo STL exige Clang 22. La CI usa
    `windows-2022`.
18. **Escapes en scripts de edición.** Al editar C++ con Python desde una heredoc de Bash, `\n` y `\\` se
    pueden convertir en saltos reales y romper literales. Escribe el script en un archivo con cadenas
    crudas de Python (`r"..."`), o usa la herramienta de edición.
19. **Quitar el auto-ocultar con la barra de tareas oculta** deja reservada su franja en el área de
    trabajo: el dock flota encima de un hueco vacío. Explorer lo hace al iniciar sesión, después de que
    Loom arranque. [[taskbar]] lo vigila y lo reaplica.
20. **Explorer olvida todas las AppBars al reiniciarse.** Hay que volver a registrarlas en
    `TaskbarCreated` ([[appbar]]).
21. **Winlogon reinicia Explorer en ~2 s** si se mata, así que «Loom antes que Explorer» casi no se puede
    reproducir a mano. Un Explorer matado tampoco guarda un cambio de auto-ocultar recién hecho.
22. **`ABN_FULLSCREENAPP` solo avisa de cambios.** Si Loom arranca con un juego ya a pantalla completa,
    nunca llega: [[ii_bar]] lo revisa al arrancar.
23. **Un proceso recién lanzado no puede pasar al frente.** Antes de reiniciarse, el proceso que tiene
    el clic del usuario debe llamar `AllowSetForegroundWindow` ([[settings_window]]).
24. **`SpringValue::Snap()` también mueve el objetivo.** Para que algo entre animado desde otra
    posición: guarda `target`, llama `Snap(inicio)` y luego `SetTarget(target)`. Sin eso, las
    notificaciones se quedaban 26 DIP más arriba y el borde de la ventana las cortaba (#51, [[notifications]]).
25. **`near` y `far` son macros de `windows.h`** (vacías). Una variable `int near` no compila con un
    error confuso («expected unqualified-id»). Usa otros nombres ([[wallpaper_depth]]).
26. **Las fuentes variables solapan contornos.** Al trazar un glifo (no al rellenarlo) se ven las
    piezas internas. Une el contorno con `ID2D1Geometry::Outline` antes de `DrawGeometry`
    ([[widgets]]).
27. **`towupper` no conoce los acentos** en la configuración regional «C»: «mié» → «MIé». Usa
    `LCMapStringEx(LCMAP_UPPERCASE)`.
28. **En PowerShell las variables no distinguen mayúsculas:** `$h` pisa al parámetro `$H`. Cuidado en
    los scripts de prueba.
29. **`Get-Content` de PowerShell 5.1 lee UTF-8 sin BOM como ANSI.** Un `Get-Content | Set-Content`
    sobre código fuente con acentos lo deja doble codificado («elecciÃ³n»). Edita con Python o con la
    herramienta de edición. Si ya pasó: `texto.encode('cp1252').decode('utf-8')`.
30. **El área de trabajo cambia tarde.** Después de mover una AppBar (la barra o el dock a otro borde),
    Explorer actualiza `rcWork` un momento después. Algo que se coloque en ese instante usa el área
    vieja: los widgets de un perfil importado quedaban 60 px más abajo. Espera un poco (temporizador
    de 900 ms en [[widgets]] `ReplaceAll`) o reacciona a `SPI_SETWORKAREA`.
