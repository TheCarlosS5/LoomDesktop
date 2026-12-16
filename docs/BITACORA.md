# Bitácora de desarrollo

Qué se hizo en cada etapa, por qué y cómo se comprobó. Lo más reciente va arriba. La guía de uso está en
[GUIA.md](GUIA.md); la arquitectura, en [ARCHITECTURE.md](ARCHITECTURE.md).

Las cifras de consumo se miden con Loom en reposo (paneles cerrados): memoria privada del proceso
`loom-shell` y CPU de un núcleo durante 10 s.

---

## 2026-12-16 · LoomDesktop v1.9.0 (en curso): Win+R y Win+X, perfiles, iconos del dock y más reloj HyperOS

**Pedido:** «sigue con las ideas, no pares»: las ideas siguientes de `docs/PERSONALIZACION.md` y seguir
tapando a Windows con Loom. Una issue por tema (#61–#65), una rama y un PR por cambio.

- **Win+R y Win+X abren Loom (#61) (`start_blocker.*`, `hotkeys.h`, `quick_link_menu.*`, `main.cpp`):**
  - Mismo mecanismo que `Win+A`: el gancho traga la combinación y emite un toque de una tecla virtual
    sin asignar.
    - `Win+R` → 0x3A: el buscador de Loom en modo comando (`$`). Lo escrito se ejecuta como en el
      cuadro Ejecutar.
    - `Win+X` → 0x3B: el menú nuevo de enlaces rápidos de Loom.
    - Se usan 0x3A–0x3B («sin definir») porque de 0x97 a 0x9F ya están usadas y 0xA0–0xA5 son las
      teclas Mayús, Ctrl y Alt izquierdas y derechas.
  - **Menú de enlaces rápidos (`QuickLinkMenu`), los mismos de Windows:**
    - Aplicaciones instaladas, Opciones de energía, Visor de eventos, Sistema, Administrador de
      dispositivos, Conexiones de red, Administración de discos, Administración de equipos.
    - Terminal y Terminal (administrador): Windows Terminal, o PowerShell si no está.
    - Administrador de tareas, Configuración, Explorador.
    - Las filas de Loom: Buscar, Ejecutar, Apagar (la pantalla de energía de Loom), Escritorio y
      Configuración de Loom.
    - Estilo M3E o Glass, como el menú del dock. Sale junto al Inicio del dock (arriba con Windows
      Glass).
    - Se maneja con flechas, Enter y Esc. Cada fila muestra su letra en una pastilla (Windows la
      subraya) y pulsarla la abre.
  - Los controla el mismo interruptor «Los paneles de Windows abren los de Loom».
  - **Verificado (combinaciones simuladas con `SendInput`):**
    - `Win+X` abrió el menú sobre el Inicio del dock, y su letra `L` abrió la Configuración de Loom;
    - `Win+R` abrió el buscador con `$`, y al escribir «notepad» ofreció «Ejecutar comando»;
    - ningún menú de Windows apareció;
    - la primera versión cortaba «Administrador de dispositivos»: el menú pasó de 280 a 308 DIP.
- **Win+V abre el portapapeles de Loom y pega como Windows (#71) (`sidebar_left.*`, `start_blocker.*`,
  `hotkeys.h`, `main.cpp`):**
  - `Win+V` → 0x3C → el panel izquierdo se abre en la pestaña Portapapeles, en «modo pegar».
  - Al elegir una entrada (clic, o su número 1–9) se copia, el panel se cierra y se pega en la app
    que estaba delante, como hace el `Win+V` de Windows. Abierto de otra forma, el panel solo copia,
    como antes.
  - **Causas de dos fallos encontrados:**
    - Al ocultarse, el panel devolvía el foco al escritorio y no a la app. Ahora guarda la ventana
      que estaba delante al pulsar `Win+V` y se lo devuelve con `SetForegroundWindow`, que puede
      porque todavía está en primer plano.
    - `SetForegroundWindow` es asíncrono: justo después `GetForegroundWindow()` aún no es la app y el
      `Ctrl+V` se descartaba. Ahora se envía 80 ms después, con un temporizador, y solo si esa app
      ya está delante.
  - **Verificado:** con un formulario de prueba (no se tocaron apps del usuario), dos textos copiados,
    `Win+V` y luego `2`: el formulario recibió «Primero desde Loom». El portapapeles del usuario se
    guardó antes y se restauró al final.
- **Fuentes de Loom en el reloj HyperOS (#64) (`widget_draw.cpp`, `type_engine.*`, `settings.*`):**
  - **Números:** de 3 tipos a 9. Se suman Google Sans (Pixel), Puntos (Doto, matriz de puntos como
    Nothing OS), Con serifa (Playfair Display), Futuristas (Audiowide), Artísticos (Syne) y
    Grotescos (Space Grotesk). El número del día también los usa.
  - Son fuentes que Loom ya trae en `assetsonts`, así que no se descarga nada.
  - **`TypeEngine::FontFace(familia, peso, ancho)`:** pide la cara a la colección privada de Loom
    (sus fuentes más las del sistema) con `IDWriteFontCollection2::GetMatchingFonts`. La referencia
    lleva los valores de los ejes, así que en una fuente variable da la instancia pedida (Doto al
    900, Syne al 800).
  - Si una fuente faltara, el reloj usa la condensada.
  - **Verificado:** las 6 fuentes nuevas, una por una en el reloj gigante sobre el fondo de pinos; en
    todas, los árboles tapan parte de los números.
- **Forma de los iconos del dock (#63) (`dock.*`, `settings.*`):**
  - Como los packs de iconos de Android: original, círculo, squircle o cuadrado redondeado
    (Configuración → Dock → Forma de los iconos).
  - Cada icono va sobre una placa de esa forma, al 62 % (círculo) o 68 % de su tamaño, para que
    quepa incluso en el cuadrado inscrito del círculo. Así no hace falta recortarlo.
  - **Color de la placa:**
    - M3E: el contenedor tonal del tema (`secondary_container`; `primary_container` con iconos
      monocromos), como los iconos temáticos de Android;
    - macOS: blanca, como los iconos de Big Sur.
  - El squircle es una superelipse de verdad (n = 5), no un rectángulo redondeado: una geometría
    unitaria en caché (se rehace si cambia el dispositivo de la GPU) que se escala a cada icono.
  - **Verificado:** las 4 formas en el dock con iconos a color, en M3E y en macOS (placas blancas).
- **Perfiles: exportar e importar toda la apariencia (#62) (`profiles.*`, `profile_files.*`,
  `widgets.*`, `settings_window.*`, `main.cpp`):**
  - Configuración → Estilo → **Perfiles**: «Exportar mi estilo…» guarda un `.loomprofile` (JSON) con
    los ajustes de apariencia y los widgets del escritorio. «Importar un estilo…» carga el de otra
    persona.
  - **Nunca viajan:**
    - carpetas y archivos: fondo, sonido propio, sticker propio, rutas de fotos de widgets;
    - actualizaciones, `setupDone` y el modo juego;
    - las partes de Windows que Loom sustituye: Inicio, Alt+Tab, atajos, ocultar la barra de tareas,
      notificaciones;
    - el sonido de notificación, porque es un ajuste de Windows;
    - la escala de la interfaz, porque depende de la pantalla y cambiarla reinicia Loom;
    - las letras de canciones, que envían datos a internet.
  - **Importar:**
    - aplica solo las claves permitidas sobre los ajustes actuales y los vuelve a leer con
      `ParseSettings`, así que todo valor queda validado y acotado;
    - escala la posición de los widgets de la pantalla del perfil a la actual;
    - antes guarda el estilo actual en `profiles\Mi estilo anterior.loomprofile`, para poder volver.
  - **Causa de un fallo encontrado:** al importar un perfil con otra disposición, los widgets se
    cargaban mientras Explorer aún no había movido el área de trabajo: el dock todavía reservaba
    arriba y los widgets quedaban empujados unos 60 px hacia abajo. Ahora `ReplaceAll` guarda el JSON
    en memoria y lo carga 900 ms después, con un temporizador en la ventana de mensajes de los
    widgets. Mientras tanto, `Save()` no escribe.
  - **Verificado:**
    - exportar desde la interfaz (diálogo en español, en la carpeta de perfiles);
    - importar un perfil de prueba (macOS + Windows Glass + squircles + reloj Doto, «hecho» en
      2560×1440): todo aplicado, `uiScale` y `replaceStart` intactos, widgets escalados;
    - volver a importar «Mi estilo anterior»: widgets idénticos al original y ajustes iguales.
  - `loom_settings_test` comprueba qué se exporta, la importación sobre otro PC, el escalado y que
    se rechace lo que no es un perfil.
- **Paralaje del reloj con profundidad (#65) (`widgets.*`, `settings.*`):**
  - Como los fondos 3D de HyperOS: mientras el escritorio está delante, el reloj (números y fecha) se
    desplaza hasta 9 DIP en sentido contrario al ratón (en vertical, el 60 %), y la capa del paisaje
    de delante se queda quieta. Así se nota que el reloj está detrás.
  - Se suaviza con un 22 % por paso.
  - **Coste:**
    - un temporizador en la ventana de mensajes de los widgets mira el cursor cada 250 ms, y cada
      33 ms solo mientras se mueve;
    - si hay una app delante (el primer plano no es `Progman`/`WorkerW` ni Loom), no hace nada;
    - no hay ganchos de ratón.
  - Opción «Paralaje 3D» en Extras → Reloj con profundidad (`clockParallax`, activada por defecto).
    En modo edición de widgets no se mueve.
  - **Verificado:**
    - con el ratón a la izquierda y luego a la derecha, los números se desplazan unos 22 px (a 125 %)
      y los pinos siguen en su sitio, tapando otra parte de los números;
    - CPU en reposo con una app delante: 1,56 % de un núcleo con paralaje y 1,64 % sin él, es decir,
      sin diferencia.

---

## 2026-12-16 · LoomDesktop v1.8.0: notificaciones sin cortes, atajos de Windows, reloj con profundidad y asistente

**Pedido:** seguir tapando a Windows con Loom (las notificaciones salían cortadas, Win+Q y similares),
reloj con efecto profundidad como Xiaomi HyperOS (investigado con capturas), más personalización y un
asistente de bienvenida para elegir estilo (M3E, macOS, Windows mejorado…). Con buenas prácticas en
GitHub: una issue por tema (#50–#54), una rama y un PR por cambio.

- **Notificaciones cortadas (#51) (`notification_toasts.*`, `type_engine.*`, `sidebar_right.cpp`):**
  - **Causa 1 (borde superior cortado):** al entrar, la tarjeta hacía `y.Snap(objetivo - 26)`, pero
    `SpringValue::Snap()` también cambia el objetivo, así que la tarjeta se quedaba 26 DIP más arriba
    (y = −12) y el borde de la ventana le cortaba la parte de arriba. Ahora se restaura el objetivo
    después del `Snap`, y la tarjeta baja suavemente a su sitio.
  - **Causa 2 (texto cortado a media línea):** el cuerpo tenía un tope fijo de 58 DIP (unas 3,5 líneas)
    y el título una sola línea. Nuevo `TypeEngine::ClampedLayout`: muestra N líneas enteras y pone «…»
    en la última si sobra texto. Toast: título 2 líneas, cuerpo 4. Panel derecho: cuerpo 3 líneas. La
    ventana de toasts crece a 680 DIP para que quepan 4 tarjetas altas.
  - **Verificado:** toast real de Windows (PowerShell, WinRT) con título y cuerpo largos y uno corto, a
    125 % de escala: tarjeta completa con esquinas redondeadas, título en 2 líneas con «…», cuerpo en 4
    líneas enteras con «…»; en el panel derecho, 3 líneas con «…».
- **Atajos de Windows que abren Loom (#52) (`start_blocker.*`, `hotkeys.h`, `main.cpp`, `settings.*`):**
  - `Win+Q`/`Win+S` ya abrían el buscador de Loom (v1.7.3). Ahora, con el mismo mecanismo (el gancho
    traga la combinación y emite un toque de una tecla virtual sin asignar que Loom recibe por
    `RegisterHotKey`, para tener derecho a pasar al frente): `Win+A`/`Win+N` → panel derecho (0x9D),
    `Win+W` → tablero (0x9E), `Win+C` → panel de IA (0x9F).
  - Nueva opción `winShellKeys` (Configuración → Sistema, por defecto activada) y filas en la lista de
    atajos. Todo vuelve a Windows al salir de Loom (el gancho se detiene).
  - **Verificado:** combinaciones simuladas con `SendInput` (el gancho solo ignora las suyas, marcadas
    con `dwExtraInfo`). Cada una abrió su panel de Loom y ningún panel de Windows apareció. Ninguna
    minimiza otras ventanas.
- **Reloj con profundidad, estilo HyperOS (#50) (`wallpaper_depth.*`, `widgets.*`, `widget_draw.cpp`):**
  - **Qué hace:** lo que está cerca en el fondo (montañas, árboles, personas) se vuelve a dibujar
    encima de los dígitos del reloj, como en la pantalla de bloqueo de Xiaomi HyperOS. La fecha
    queda siempre encima y legible.
  - **Investigación:** HyperOS lo hace con segmentación del sujeto en el teléfono. En Windows se
    probaron 3 caminos en Python antes de escribir C++:
    - segmentación del cielo (gradiente Lab + relleno desde el borde superior): rápida y sin modelo,
      buena con montañas y lagos, mala con personas u objetos;
    - u2netp (objetos destacados): descartado, solo encuentra «el sujeto» y no el paisaje;
    - **Depth Anything V2 Small** (Apache-2.0, ONNX int8 de 27 MB): acierta con niebla, árboles,
      piedras, auroras y animales. Elegido.
  - **Cómo:**
    - `loom::sys::depth` dibuja el fondo tal como lo muestra Windows (Rellenar, Ajustar, Mosaico, color
      de fondo).
    - Calcula la profundidad con **WinML** (incluido en Windows, sin DLL extra): primero la GPU
      (DirectX), si falla la CPU. Tarda 6–8 s una sola vez por fondo y queda en caché en disco.
    - Sin el modelo usa la segmentación del cielo.
    - Para el rectángulo del reloj elige un plano: lo más cercano del `cover` % de ese rectángulo,
      nunca menos que el cielo (Otsu + 0,04).
    - Recorta la capa delantera con bordes suaves (filtro guiado) y la dibuja sobre los dígitos.
  - **El modelo es opcional.** No viene en el instalador: se descarga desde Configuración, fijado por
    revisión de Hugging Face y SHA-256.
  - **Tres estilos nuevos de reloj (10–12):** gigante (con pastilla del día), apilado (horas rellenas
    sobre minutos con contorno) y contorno. Usan contornos de glifo de Bahnschrift Bold Condensed, que
    viene con Windows.
  - **Configuración → Extras → Reloj con profundidad:**
    - activar o desactivar;
    - cuánto puede tapar (15/30/50 %);
    - estado;
    - «Añadir reloj HyperOS» (lo crea y lo coloca solo);
    - «Colocar el reloj en el cielo»;
    - descargar la IA.
  - **Causas de fallos encontrados por el camino:**
    - `near` es una macro de `windows.h`: el nombre rompió la compilación. Renombrado a `front`.
    - Las fuentes variables solapan contornos (un «4» es palo más barra): el trazo mostraba
      rectángulos internos. Se unen con `ID2D1Geometry::Outline` antes de dibujar.
    - `towupper` no pasa «é» a mayúscula («MIé»). Se usa `LCMapStringEx(LCMAP_UPPERCASE)`.
    - Colocar en el cielo movía todos los relojes al mismo sitio. Ahora coloca solo uno: el nuevo o
      el más grande.
  - **Verificado:**
    - `loom_depth_test` (CI, sin modelo): Otsu, filtro guiado, cielo, capa y colocación sobre un
      paisaje sintético.
    - `loom_depth_smoke` (manual): descarga real con SHA-256 correcto; WinML ejecuta el modelo int8
      en este equipo (`ai=1`, 518×294) en 6–8 s; capa en 40–50 ms.
    - En vivo, con el fondo de niebla y pinos, a 125 %: los pinos tapan la parte baja de «4:47» y la
      fecha queda encima. `ctest` 9/9.
- **Asistente de bienvenida y disposición Windows Glass (#53) (`welcome_wizard.*`, `presets.*`,
  `shell_layout.h`, barra, dock, Inicio, centro, bandeja, píldora de la esquina):**
  - **Qué hace:** al instalar Loom por primera vez aparece un asistente de 4 pasos:
    1. estilo completo;
    2. oscuro/claro y colores (del fondo o fijo);
    3. extras (reloj HyperOS, Inicio de Loom en la tecla Win, ocultar la barra de tareas,
       notificaciones, animaciones);
    4. listo, con atajos útiles.
  - Cada elección se aplica al momento detrás del asistente. «Saltar, dejar el mío» devuelve todo
    como estaba.
  - **Estilos (módulo `presets`, compartido con Configuración → Estilo, que pasa de 2 a 4):**
    Material 3 Expressive (ii), macOS / iOS Glass, **Windows Glass** y Minimalista.
  - **Windows Glass (`layout: "flipped"`), lo que pidió el usuario: «el de Windows mejorado, con música
    abajo y el dock arriba, con transparencia glass»:**
    - la barra de Loom (con la música) pasa abajo y reserva el borde inferior, y sus esquinas
      redondeadas se dan la vuelta;
    - el dock pasa arriba: reserva y se esconde hacia arriba, y el zoom se apaga porque no hay sitio
      sobre el borde;
    - lo siguen al otro borde:
      - el Inicio (cuelga bajo el dock);
      - el centro (sobre la barra);
      - las vistas previas y menús del dock;
      - los avisos y el desbordamiento de la bandeja;
      - la píldora de la esquina;
      - el suelo de la nieve.
    - El cambio es **en vivo**, sin reiniciar: `g_flipped` y `ApplyLayout()` en la barra, el dock y la
      píldora.
  - **Cuándo aparece:**
    - en una instalación nueva (`setupDone` es falso);
    - un `settings.json` anterior cuenta como ya configurado, así que las actualizaciones no lo
      muestran;
    - se reabre desde Configuración → Estilo o con `loom-shell --welcome`.
  - **Causas de fallos encontrados por el camino:**
    - `PowerShell 5.1 Get-Content` leyó un `.cpp` UTF-8 sin BOM como ANSI y lo reescribió doble
      codificado («elecciÃ³n»). Se reparó con Python (`cp1252 → utf-8`).
    - El Inicio dibujaba su tarjeta pegada al fondo de su ventana: con el dock arriba quedaba en medio
      de la pantalla. Ahora cuelga desde arriba.
    - El asistente añadía otro reloj HyperOS aunque ya hubiera uno. Ahora solo lo añade si falta.
    - La barra de cristal mostraba siempre la manzana. Ahora muestra el logo elegido para el Inicio
      (Windows en Windows Glass).
  - **Verificado, en vivo a 125 %:**
    - elegir Windows Glass mueve dock y barra al instante;
    - «Saltar» devuelve `layout: classic` y el preset anterior;
    - «Empezar» guarda `setupDone: true` y añade el reloj una sola vez;
    - Inicio bajo el dock, centro sobre la barra, píldora sobre la barra.
    - `loom_settings_test` comprueba los valores por defecto de `setupDone` y la ida y vuelta de
      `layout`.
- **Más personalización (#54) (`widget_draw.cpp`, `settings_window.cpp`, `docs/PERSONALIZACION.md`):**
  - Investigación de HyperOS, One UI, iOS y Pixel en [PERSONALIZACION.md](PERSONALIZACION.md), con
    fuentes:
    - HyperOS deja cambiar el color, la fuente y el tipo de reloj, y no combina profundidad con
      filtros;
    - One UI 8 rodea el objeto central con los números.
  - Nuevo, para los relojes HyperOS:
    - **colores:** dos tonos, blanco o acento;
    - **números:** condensados (HyperOS), finos (iOS) o redondos (One UI). Todos usan fuentes de
      Windows (Bahnschrift, Segoe UI Variable), así que no se descarga nada.
  - **Verificado:** reloj blanco con números finos, con los pinos tapándolo y la fecha encima.

---

## 2026-12-14 · Causa raíz de la fuga de tecla Win y menú Inicio completo

**Pedido:** corregir el fallo persistente donde al pulsar la tecla Windows rápidamente (o con paneles de Loom en foco) aparecía el Inicio/Buscador nativo de Windows en lugar del de Loom, y completar el menú Inicio de Loom para no depender del de Windows.

- **Causa raíz (`osd.*`, `start_blocker.*`, `main.cpp`):**
  - `Osd::OnCreated()` registraba Raw Input de teclado (`HID_USAGE_GENERIC_KEYBOARD` con `RIDEV_INPUTSINK`) dentro de `loom-shell.exe` solo para detectar Bloq Mayús / Bloq Num / Bloq Despl.
  - En Windows 10/11, cuando el proceso en primer plano tiene registrado Raw Input de teclado **y** además es el titular del gancho `WH_KEYBOARD_LL`, el kernel omite entregar eventos de teclado al gancho `WH_KEYBOARD_LL` de ese mismo proceso.
  - Al pulsar `Win` rápidamente dos veces, la primera pulsación abría `LoomDesktop Start` (poniendo `loom-shell.exe` en primer plano) y la segunda pulsación —o cualquier pulsación con `Start`/`Settings` en foco— se saltaba `StartBlocker::Proc` por completo y abría `SearchHost.exe` / Inicio nativo.
  - **Solución:** se eliminó el registro incondicional de Raw Input en `Osd::OnCreated()`. Mientras `StartBlocker` está activo, `StartBlocker::Proc` reenvía de forma pasiva (sin tragar la tecla) los eventos de `VK_CAPITAL`, `VK_NUMLOCK` y `VK_SCROLL` al OSD mediante `kWmLockKey`. `Osd::SetRawKeyboardWatch(bool)` solo activa Raw Input (y lo retira con `RIDEV_REMOVE`) cuando el gancho de teclado está apagado. Se retiró el gancho temporal de diagnóstico `ChainTest`.
- **Inicio de Loom más completo (`start_content.*`, `start_menu.*`):**
  - Búsqueda integrada con `TextField` (incluyendo pegar directo con `Ctrl+V` desde Anclados), secciones **Anclados**, **Archivos** (carpetas + hasta 12 documentos recientes locales), **Sistema** (ampliado a 22 accesos directos: Ajustes de Loom, Sistema e información, Pantalla, Sonido, Bluetooth, Impresoras, Red, Personalización, Apps instaladas, Apps de inicio, Almacenamiento, Energía, Cuentas, Fecha y hora, Idioma, Accesibilidad, Privacidad, Seguridad de Windows, Windows Update, Administrador de tareas, Administrador de dispositivos y Panel de control) y **Todas las apps**.
- **Verificación:**
  - Compilación `clang-release` limpia (0 errores), `ctest` **8/8** (incluyendo comprobación de reenvío pasivo de teclas de bloqueo en `loom_alt_tab_hook_test` y búsqueda/secciones en `loom_start_content_test`) y bucle de estrés de 20 repeticiones.
  - Despliegue local con respaldo y verificación SHA-256 de los 6 archivos de configuración.
  - Prueba en vivo en el escritorio real sin ganchos externos: 12/12 escenarios aprobados (pulsaciones desde ventana externa, desde `LoomDesktop Start`, desde `LoomDesktop Settings`, `LWin` y `RWin`, y ráfagas rápidas de 2 a 10 pulsaciones con pausas de 0–20 ms): **0 fugas de tecla Win**, **0 apariciones de `SearchHost`/`StartMenuExperienceHost`**, **0 eventos de `Start recovery`** en el registro.

---

## 2026-12-14 · Auditoría del escritorio y los servicios

La [auditoría de estabilidad](AUDITORIA-2026-12-14.md) incluye hallazgos, alcance y reproducción.
Se corrigieron ocho preferencias que se perdían al guardar, interferencias de Inicio con Alt+Tab,
el cierre de hilos y ventanas, la escritura de archivos, el procesamiento de JSON y versiones,
y enlaces de descarga de la web. Pasaron 140 ejecuciones de CTest, cinco ciclos locales de
servicios y la prueba gráfica. La instalación respondió a las 3.636 sondas tras el reinicio.

---

## 2026-12-14 · Estabilidad de Alt+Tab bajo carga

- Al mantener Alt y pulsar Tab repetidamente faltaban ventanas. La prueba original encontró 10 de
  24 porque el selector recortaba la lista antes de navegar. Ahora conserva todas las ventanas
  elegibles, incluidas las que usan WS_EX_APPWINDOW con propietario. Registra miniaturas DWM solo
  para la página visible, con un máximo de diez. El Dock mantiene su filtro anterior.
- Una sesión que terminaba en el hilo de interfaz podía borrar la siguiente en el hilo de teclado.
  El cierre compara el identificador y los pasos tardíos se descartan. El puntero puede resaltar
  una tarjeta sin cambiar la selección del teclado. Un temporizador detecta si se soltó Alt
  aunque haya acabado la animación. La activación usa la misma rutina que el Dock.
- Compilación clang-release. Se recuperaron las comprobaciones de muelles y paleta que Release
  omitía. Pasaron las cinco pruebas de CTest en 20 repeticiones, incluidas 20.000 sesiones
  sintéticas de teclado. En tres ejecuciones de loom_alt_tab_stress se recorrieron 24 de 24
  ventanas y 14.400 pasos con miniaturas registradas. El número de handles entre el calentamiento
  y el final varió entre 0 y +3 por ejecución. La prueba también cubre escalas 100 % y 250 %,
  cancelación, confirmación y recuperación si se pierde el evento de soltar Alt.
- Tras el reinicio local, 36 ventanas de Loom respondieron a 3.600 mensajes WM_NULL sin agotar
  el tiempo de espera. Se comprobaron los archivos de ajustes, widgets y anclajes por hash.
  La prueba aislada valida el destino solicitado. Queda por comprobar el foco real con teclado
  físico y aplicaciones elevadas.

---

## 2026-12-10 · LoomDesktop v1.7.2: notificaciones nativas cubiertas (#35), Explorador en el Dock y cierre de personalización

**Pedido:** analizar y corregir sin romper nada de `v1.7.0`/`v1.7.1` ni de la web: la issue abierta `#35` (seguían saliendo banners de Windows abajo a la derecha en vez de Loom arriba), el fallo del Dock con el Explorador de archivos abierto y las superficies que aún no estaban 100% conectadas a la personalización.

- **Notificaciones cubiertas de verdad (`notification_toasts.*`, `notifications.*`, `settings.h` — cierra #35):**
  - Verificado en vivo que Windows 11 muestra sus toasts en una `Windows.UI.Core.CoreWindow` de `ShellExperienceHost.exe` (`"Notificación nueva"` / `"New notification"`), y que `FindFirstChangeNotificationW` podía perder escrituras en `wpndatabase.db-wal`.
  - Añadido `SetWinEventHook(EVENT_OBJECT_SHOW..EVENT_OBJECT_UNCLOAKED)` que identifica exclusivamente esa ventana de banner nativo (excluyendo Centro de notificaciones, Configuración rápida, Calendario y host raíz), la oculta con `ShowWindowAsync(SW_HIDE)` de forma 100% reversible (restaurándola al salir, en pantalla completa o si se apagan las notificaciones de Loom) y llama al instante a `NotificationService::TriggerPoll()` con reintentos breves para esperar el commit WAL.
  - Posición por defecto cambiada a **Arriba centro (Pixel)** (`notifications_pos = 1`), deslizar hacia arriba o a los lados, y pulido visual M3E/macOS Glass.
- **Dock + Explorador de archivos (`window_tracker.cpp`):**
  - `explorer.exe` fijado por ruta (`c:\windows\explorer.exe`) no emparejaba con la ventana abierta porque `IdentityOf` devuelve `Microsoft.Windows.Explorer`. Ahora todas las ventanas de Explorer se agrupan bajo su clave canónica y el emparejamiento de pins compara también `exe_path` normalizado (excluyendo hosts compartidos como `ApplicationFrameHost.exe`), eliminando duplicados en el Dock.
- **Personalización universal en superficies restantes (`tray_popup.*`, `color_picker.*`, `edge_sliders.*`, `osd.*`, `sidebar_right_quick.cpp`, `wallpaper_carousel.cpp`, `start_menu.cpp`, `ii_bar.cpp`, `main.cpp`):**
  - Añadido soporte de `SurfaceFill` y `SetMacOsMode(on, dark)` (vidrio en claro y oscuro) a `TrayOverflow`, `TrayTooltip`, `ColorPicker`, `EdgeSliders`, `Osd`, tarjetas de `SidebarRight` (tiles + Wi-Fi/Bluetooth), escenario de `WallpaperCarousel` y buscador de `StartMenu`, además de completar el refresco de `ui_font` en vivo en todas las ventanas.
- **Verificación en vivo:** `clang-release` 0 warnings, `ctest` **4/4** (`loom_spring_test`, `loom_palette_test`, `loom_calc_test`, `loom_update_test`). Sobre `v1.7.2` instalado:
  - Toast real de Windows 11 disparado vía WinRT: `ShellExperienceHost` `0x30528` permaneció `vis=False`, mientras `LoomDesktop Notifications` apareció al instante arriba al centro (`480,46,1056,506`) con paleta bosque esmeralda, `JetBrains Mono`, transparencia y registro en el panel derecho.
  - Explorador de archivos abierto aparece una sola vez en su icono fijado con punto indicador; clic izquierdo restaura/enfoca y segundo clic minimiza.
  - Panel derecho verificado con transparencia uniforme en los tiles paginados y tarjetas.

---

## 2026-12-09 · LoomDesktop v1.7.1: casos de uso diario (barra de tareas, pantalla completa, arranque)

**Pedido:** en la 1.6.1, con la barra de tareas de Windows **fijada** y Loom detenido, al iniciar Loom el
dock salía **encima** de la barra de tareas. Probar todos los casos que un usuario puede hacer en su día a
día, y corregir y documentar todo lo que aparezca.

Se probó con la build de desarrollo, mirando el estado real con un script: auto-ocultar, área de trabajo,
ventanas de la barra de tareas, rectángulos de la barra y el dock de Loom, archivo `taskbar-restore` y
capturas de pantalla.

| Caso | Resultado antes | Ahora |
| --- | --- | --- |
| Barra fijada → iniciar Loom (también `--startup`, varios ciclos) | bien en 1.6.1 y 1.7.0 | bien |
| Se quita el auto-ocultar mientras Loom corre (Explorer al iniciar sesión, o el usuario) | **fallo** (el reportado) | corregido |
| Reiniciar el Explorador con Loom abierto | **fallo** | corregido |
| Loom arranca antes que Explorer | reintento ausente | corregido |
| Loom arranca durante pantalla completa | **fallo** | corregido |
| Mantener la barra de Windows | **fallo** (píldora sobre el reloj) | corregido |
| Activar/desactivar «Ocultar la barra de tareas» | solo al reiniciar | al momento |
| Varios monitores | barra secundaria oculta sin reemplazo | corregido (revisado en código) |
| Cambiar la escala de interfaz | Configuración se reabría detrás | corregido |
| Actualización sin internet al arrancar | reintento a las 4 h | reintento a los 10 min |
| Ventana maximizada | respeta barra y dock | sin cambios |
| Pantalla completa (entrar y salir) | barra, dock y píldora se apartan y vuelven | sin cambios |
| Doble arranque | una sola instancia | sin cambios |
| Matar `loom-shell` | `loom-host` lo reinicia y reserva otra vez | sin cambios |
| Matar `loom-host` desde el Administrador de tareas | la barra queda en auto-ocultar (usable) hasta el próximo inicio | documentado en Límites |
| Desinstalar | cierra Loom (que restaura la barra) y borra el inicio automático | revisado en el `.iss` |

- **Dock encima de una franja vacía (el reporte) (`libs/sys/src/taskbar.cpp`):**
  - **Causa:** `TaskbarHider` activaba el auto-ocultar una sola vez, al arrancar. Si después alguien lo
    quitaba, Windows volvía a reservar la franja de la barra de tareas en el área de trabajo, aunque la
    barra siguiera oculta. El dock, que se coloca sobre el área de trabajo, quedaba flotando encima de
    una franja vacía. Pasa sobre todo al iniciar sesión: Loom arranca (`--startup`) y Explorer aplica
    después su propio estado guardado, «fijada».
  - **Arreglo:** vigilancia continua desde una ventana auxiliar. Reacciona a
    `WM_SETTINGCHANGE` (`SPI_SETWORKAREA`) y, además, a un temporizador de 2 s durante los primeros
    2 min (luego se apaga: 0 % de CPU en reposo). Si el auto-ocultar desapareció, lo vuelve a aplicar y
    escribe `0` en `taskbar-restore`, para que al salir la barra quede fijada, como la quiere el usuario.
  - **Verificado:** con Loom corriendo se quitó el auto-ocultar. Antes, el área de trabajo reservaba la
    franja de la barra y el dock quedaba sobre un hueco vacío. Ahora, en ~2 s vuelve a `0,50,1920,1011`
    y el dock queda abajo.
- **Explorador reiniciado (`ii_bar.cpp`, `dock.cpp`):**
  - **Causa:** al reiniciarse, Explorer olvida todas las AppBars, y el área de trabajo vuelve a ser la
    pantalla entera.
  - **Arreglo:** la barra y el dock escuchan `TaskbarCreated` y se reposicionan; `EnsureRegistered()`
    detecta el Explorer nuevo y registra la AppBar otra vez.
  - **Verificado:** tras `Stop-Process explorer`, el área de trabajo sigue en `0,50,1920,1011`.
- **Loom antes que Explorer (`taskbar.cpp`):** `Hide()` ya no se rinde si aún no existe `Shell_TrayWnd`. Lo
  intenta de nuevo con `TaskbarCreated` y con el temporizador, y guarda `taskbar-restore` solo cuando lee
  el estado real. No se pudo forzar en vivo, porque Winlogon reinicia Explorer en ~2 s, antes de que Loom
  arranque; se comprobó el camino de `TaskbarCreated`.
- **Arrancar durante pantalla completa (`ii_bar.cpp`, `main.cpp`):**
  - **Causa:** Windows solo envía `ABN_FULLSCREENAPP` cuando una app *entra* o *sale* de pantalla
    completa. Si Loom arranca con un juego ya abierto, nunca se entera, y la barra y el dock quedan encima.
  - **Arreglo:** `IiBar::CheckFullscreenNow()` mira una vez al arrancar si la ventana activa cubre el
    monitor. Como Windows tampoco avisará cuando termine, un temporizador de 1 s lo vigila solo en ese caso
    y se apaga al salir.
  - **Verificado:** con una ventana sin bordes a pantalla completa abierta, se arrancó Loom: barra y dock
    ocultos. Al cerrarla, volvieron. Una primera versión del arreglo, sin el temporizador, los dejaba
    ocultos para siempre.
- **Píldora sobre el reloj de Windows (`corner_pill.cpp`):** con la barra de Windows visible, la píldora de
  la esquina la tapaba. Ahora se oculta mientras la barra de Windows está a la vista (y escucha
  `WM_SETTINGCHANGE`).
- **Opción en vivo (`main.cpp`, `settings_window.cpp`):** «Ocultar la barra de tareas de Windows» llama a
  `Hide()` o `Restore()` al instante y actualiza la limpieza ante caídas. Verificado en los dos sentidos.
- **Varios monitores (`taskbar.cpp`):** solo se oculta `Shell_TrayWnd`, la barra principal. Las barras de
  los otros monitores (`Shell_SecondaryTrayWnd`) quedan en auto-ocultar: suben al tocar el borde de abajo.
  Antes desaparecían sin nada que las reemplazara (la barra y el dock de Loom viven en el monitor
  principal). Revisado en código; este PC tiene un solo monitor.
- **Configuración detrás tras cambiar la escala (`main.cpp`):**
  - **Causa:** el shell reiniciado es un proceso nuevo sin derecho a pasar al frente, y Windows dejaba la
    ventana detrás de las demás.
  - **Arreglo:** antes de salir, el shell, que sí tiene el clic del usuario, llama
    `AllowSetForegroundWindow(ASFW_ANY)`.
  - **Verificado:** 100 % → 110 % → 100 %, y la Configuración reaparece delante las dos veces.
- **Actualizador sin internet (`update_manager.cpp`):** una comprobación automática o una descarga fallida
  programa un reintento único a los 10 min (`kTimerRetry`). Las comprobaciones pedidas por el usuario
  siguen mostrando el error al momento.
- **Pruebas:** `loom_calc_test`, `loom_palette_test`, `loom_spring_test` y `loom_update_test` pasan.

---

## 2026-12-09 · LoomDesktop v1.7.0: actualizaciones automáticas, issues #23–#30 y CI en verde

**Pedido:** resolver las issues abiertas (#23–#30) puliendo todo lo que piden, y dejar lo mejor posible
las **actualizaciones automáticas** (#26), para que quien use Loom no tenga que volver a GitHub a
descargar cada versión. También: por qué GitHub enviaba correos de «Build failed».

- **Motor de actualizaciones (#26) (`libs/sys/.../updater.*`, `apps/shell/src/update_manager.*`, `apps/host/src/main.cpp`, `settings_window.*`, `LoomDesktop.iss`):**
  - **Una sola versión para todo:** `project(LoomDesktop VERSION 1.7.0)` en CMake genera `loom_version.h`
    (`cmake/loom_version.h.in`), que usan el código, los `.rc` de los dos ejecutables y la página Acerca de.
    `build-release.ps1` toma la versión de CMake y falla si el `.exe` dice otra; la CI comprueba que el
    `.iss` y CMake coinciden.
  - **Buscar:** API de GitHub (`/releases/latest`, o `/releases` con beta) por WinHTTP con el agente genérico
    `LoomDesktop/0.1`. Comparación semver con pre-release. 404 = nada nuevo; 403/429 = límite de la API.
  - **Descargar y verificar:** escoge `LoomDesktop-Setup-X.exe` (copia instalada, detectada por `unins*.exe`)
    o `LoomDesktop-Portable-X.zip`; solo acepta URLs de `github.com/TheCarlosS5/LoomDesktop/releases/download/`.
    Descarga a `.part`, calcula SHA-256 (BCrypt) mientras escribe, comprueba tamaño y hash contra el
    `digest` del asset **y** `SHA256SUMS.txt` (si ambos existen deben coincidir). Una versión sin suma no se
    instala nunca.
  - **Shell (`UpdateManager`):** hilo de trabajo con cancelación; comprobación a los 40 s y cada 4 h; aviso
    con toast de Loom; instalación al pulsar el botón, al siguiente arranque, o tras 20 min de inactividad
    si no hay juego, pantalla completa ni música. Página **Configuración → Actualizar** con estado,
    progreso, novedades (Markdown simplificado), omitir versión y canal beta, conectada a colores,
    oscuro/claro, preset macOS, transparencia y fuente.
  - **Aplicar (`loom-host`):** el shell guarda `updates\pending.json` y sale con el código `0x4C55`. El host
    vuelve a verificar el hash y:
    - **instalada:** lanza el instalador con `/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /LOOMUPDATE=1`
      fuera del job object (`CREATE_BREAKAWAY_FROM_JOB`) y suelta su mutex; el `.iss` vuelve a abrir
      `loom-host --after-update` al terminar;
    - **portable:** extrae con `tar.exe`, renombra cada archivo en uso a `*.old`, copia el nuevo y, si algo
      falla, deshace todo.

    `result.json` hace que el shell muestre «Loom se actualizó a X» al volver. Como mucho 3 intentos por
    versión.
  - **Rescate:** si el shell se cae 3 veces en 60 s, el host busca e instala una versión más nueva antes de
    rendirse (si `updateAuto` no está apagado).
  - **Fallo encontrado por el camino:** el job object del host (`KILL_ON_JOB_CLOSE`) mataba **también las
    apps abiertas desde Loom** al reiniciar (se comprobó PowerToys dentro del job) y habría matado al
    instalador. Ahora el job tiene `SILENT_BREAKAWAY_OK`. El `taskkill` del instalador ya no usa `/T`
    (habría matado al propio instalador, hijo del host).
- **Dock no mostraba CMD ni el Administrador de tareas (#23, #25):** se reprodujo en vivo. El
  Administrador de tareas corre **elevado** y UIPI hace que `ShowWindowAsync`/`SetForegroundWindow` desde un
  proceso normal fallen en silencio. Por eso solo respondía al clic central, que pasa por otro camino.
  `ActivateWindow` ahora cae a `SwitchToThisWindow`, y el nuevo `MinimizeWindow` a
  `WM_SYSCOMMAND/SC_MINIMIZE`, que sí cruzan UIPI. Lo mismo en `Alt+Tab`. Además, las consolas
  (`ConsoleWindowClass`, `PseudoConsoleWindow`) ya no se ocultan durante el efecto.
- **La animación saltaba con cada pestaña nueva de Brave (#27, #29):** Chromium crea ventanas hijas y
  emergentes por pestaña que pasaban el filtro. `IsAppWindow` descarta `WS_CHILD` y toda ventana que no sea
  su propia raíz (`GA_ROOT`). Además, interruptores separados en **Extras** (abrir/cerrar, minimizar,
  ampliar) y lista `fxExclude` por `.exe`.
- **La ventana acababa ~0,2 cm a la izquierda tras animar (#30):** `PrintWindow` captura el rectángulo de
  `GetWindowRect`, que incluye los bordes invisibles de redimensionado (7 px), pero el dibujo usaba
  `DWMWA_EXTENDED_FRAME_BOUNDS`. La imagen quedaba desplazada y el último fotograma no coincidía con la
  ventana real. Ahora se captura entero y se recorta el desplazamiento exacto.
- **«No responde» / congelaciones (#24):**
  - WindowFX ya no oculta ni captura ventanas que no responden (`IsHungAppWindow` +
    `SendMessageTimeout(WM_NULL, 80 ms)`). Antes, capturar con `PrintWindow` una app colgada bloqueaba el hilo
    de la interfaz.
  - Las ventanas que el efecto oculta con alfa 0 y la animación de minimizar de Windows se apuntan en
    `fx-guard.txt`, y se restauran al arrancar si Loom se cerró de golpe.
  - El host ahora vigila al shell: si su barra no responde durante ~35 s, lo reinicia (cuenta como caída).
  - El renderizado ya caía a WARP sin GPU, y no se usan instrucciones específicas de CPU.
- **Panel derecho (#28, #30):**
  - **Notificaciones estilo Pixel:** arrastrar una tarjeta para descartarla (sigue al puntero, se
    desvanece, el hueco se cierra con resorte; si no pasa de un tercio del ancho, vuelve). También hay `×`
    al pasar el ratón, «Limpiar» que barre todas, desplazamiento con rueda y barra. Las descartadas se
    recuerdan en `notifications-hidden.txt`.
  - **Deslizadores plegables:** el botón ☰ pliega volumen, brillo y micrófono en una sola fila (el volumen
    va primero, como en Pixel), con animación de altura y persistente.
  - **Botones rápidos en páginas** como Android: dos filas por página, puntos (el actual en píldora), cambio
    con arrastre lateral con resistencia en los extremos, rueda o clic en el punto. El modo lápiz sigue
    mostrando todos.

  Todo usa los colores del tema y respeta el preset macOS y la transparencia.
- **CI roja («Build or run failed»):** el runner `windows-latest` pasó a Visual Studio 18, cuyo STL exige
  Clang 22 (`STL1000`), y el LLVM del runner es más viejo. Se fija `windows-2022`. Se añade el paso que
  comprueba la versión.
- **Verificación:**
  - `clang-release` compila; pruebas 4/4 en verde (`loom_update_test` nuevo: semver, pre-release, notas).
  - Arnés en vivo contra GitHub: búsqueda (instalada y portable), descarga de la 1.6.1 con su `digest`,
    `ApplyPortable` en una carpeta de prueba (con `*.old`) y rechazo de una suma alterada.
  - En vivo, con el Administrador de tareas elevado: `ShowWindowAsync` falla y `SwitchToThisWindow` /
    `WM_SYSCOMMAND` funcionan.
  - Panel derecho en el escritorio real (compilación de prueba en lugar de la 1.6.1 instalada, que luego se
    restauró):
    - el botón ☰ pliega y despliega los deslizadores, y el estado sobrevive a un reinicio. Una primera
      versión dejaba asomar 2 px del deslizador oculto; ahora las filas plegadas se desvanecen;
    - los puntos cambian a la página 2 de botones;
    - arrastrar una notificación la descarta, la siguiente sube, y sigue oculta tras reiniciar.

    Para inyectar clics hubo que minimizar antes el Administrador de tareas elevado: UIPI bloquea
    `SendInput` mientras una ventana elevada está en primer plano. Es la misma causa que las issues #23 y #25.
  - **Actualización de punta a punta en el PC real**, con una 1.7.1 compilada solo en local (nunca
    publicada) y `pending.json` como lo deja el actualizador tras descargar y verificar:
    - **instalada:** 1.6.1 → 1.7.0 con el instalador silencioso (Loom volvió solo por
      `--after-update`). Luego 1.7.0 → 1.7.1 aplicada por `loom-host` al arrancar: instalador en
      silencio, Loom de vuelta en unos 3 s y aviso de resultado consumido;
    - **portable:** copia 1.7.0 en una carpeta de prueba → 1.7.1 en menos de 0,5 s, con relanzamiento y
      limpieza de `*.old` y del `.zip`.

    Al final se reinstaló la 1.7.0 definitiva. Ajustes, widgets, apps fijadas y botones quedaron igual
    (comparados por hash con una copia previa).
  - **Fallo encontrado en esa prueba:** tras actualizar con el instalador, su `.exe` seguía en `updates\`.
    La limpieza corría justo cuando el instalador, aún abierto, lo tenía bloqueado. Ahora `loom-host`
    limpia otra vez 15 s después de arrancar, antes de la primera búsqueda del shell (40 s), para no
    tocar una descarga en curso.
  - Desde la 1.6.1 (sin actualizador) hay que instalar la 1.7.0 a mano una vez; desde ahí, solo.

---

## 2026-12-09 · LoomDesktop v1.6.1: recorte de hitboxes en scroll (ambos paneles) y vistas previas compactas del Dock

**Pedido:** corregir el fallo en el que al buscar imágenes (con o sin scroll) o al hacer scroll en el panel izquierdo/derecho, pulsar los botones superiores o `Página siguiente` abría una imagen o activaba elementos ocultos detrás; y reducir el tamaño de las vistas previas del Dock sin romperlas.

- **Causa raíz (`sidebar_left.*`, `sidebar_right.*`, `sidebar_right_quick.cpp`):** las vistas scrolleables recortaban el pintado con `PushRoundMask`, pero `AddHot()` registraba los rectángulos completos sin recortar contra el viewport visible y después de los controles fijos superiores/inferiores. Como `HitTest()` recorre `hots_` en orden inverso, cualquier imagen o fila parcialmente oculta fuera del viewport robaba el clic.
- **Solución:** pila `PushHotClip()` / `PopHotClip()` en `SidebarLeft` y `SidebarRight` que intersecta cada `AddHot()` contra el rectángulo del viewport activo y descarta hitboxes completamente fuera de vista. Cubre todas las páginas scrolleables de ambos paneles (`Imágenes`, `IA`, `Notas`, `Calc`, `Clips`, `Wi-Fi`, `Bluetooth`, `Mezclador`, `Tareas` y columna principal).
- **Vista previa del Dock compacta (`dock.cpp`):** `kPreviewMaxW = 212`, `kPreviewMaxH = 132`, `kPreviewControls = 26`, ancho mínimo `118`, título `11.5`, botón cerrar `15`.
- **Verificación en vivo:** `clang-release` 0 warnings, `ctest` 3/3 en verde; verificado visualmente en `v1.6.1` instalado: búsqueda en `Imágenes` → `Página siguiente` carga página 2 sin abrir navegador; clic en `Notas` con imagen recortada detrás de la barra superior cambia de pestaña sin abrir imagen; lista `Wi-Fi` scrolleada en el panel derecho → clic en `←` regresa limpiamente; vista previa del Dock medida en `459×170 px` para 2 ventanas nítidas lado a lado.

---

## 2026-12-09 · LoomDesktop v1.6.0: notificaciones nativas estilo Pixel y corrección completa de interacción del Dock

**Pedido:** integrar notificaciones propias de Loom estilo Pixel con animaciones fluidas, y corregir tres fallos del Dock detectados en `v1.5.0`: clic izquierdo no abría las apps (solo funcionaba desde la vista previa), arrastrar iconos no los reordenaba, y tras abrir el menú de clic derecho, hacer clic izquierdo en el Dock no cerraba dicho menú.

- **Diagnóstico y fix definitivo del Dock (`dock.cpp`, `window_tracker.*`):**
  - **Causa raíz de clic izquierdo y arrastre:** `DCompWindow::PointerEvent` (`dcomp_window.cpp`) llamaba a `ReleaseCapture()` *antes* de invocar `OnPointerUp()`. `ReleaseCapture()` disparaba sincrónicamente `WM_CAPTURECHANGED`, donde `dock.cpp` reiniciaba `pressed_hit_ = Hit::None` y `drag_index_ = -1` un instante antes de `OnPointerUp()`. Solución: quitar `SetCapture`/`ReleaseCapture` redundantes en `Dock`, cancelar arrastre en `WM_CAPTURECHANGED` solo si `VK_LBUTTON` sigue pulsado (robo externo real), intercambiar `rect` inmediatamente durante el arrastre y añadir `WindowTracker::SetOrder(pins, running_order)` para persistir el orden tanto de apps fijadas como abiertas.
  - **Causa raíz del menú contextual:** el Dock usa `WS_EX_NOACTIVATE`, por lo que clic izquierdo sobre el Dock no desactivaba `DockContextMenu`. Solución: `Dock::OnPointerDown` detecta si `menu_->IsOpen()` y lo cierra de inmediato consumiendo ese clic.
- **Motor de notificaciones nativas estilo Pixel (`libs/sys/.../notifications.*`, `apps/shell/src/notification_toasts.*`, `sidebar_right.*`, `settings_window.cpp`):**
  - `NotificationService` carga dinámicamente `winsqlite3.dll` (presente en Windows 11), vigila `%LOCALAPPDATA%\Microsoft\Windows\Notifications` vía `FindFirstChangeNotificationW` + temporizador de 90 ms en `ServiceThread` (0% CPU en reposo), parsea el XML del toast (`<text>` y entidades), resuelve nombre e icono de la app (`HandlerAssets` + `ShellItemIcon`), siembra `last_id_` al arrancar para no inundar con avisos antiguos y publica `NotificationUpdate{incoming, history}` en `StateMailbox`.
  - `NotificationToasts` renderiza en GPU (`DCompWindow`, `WS_EX_NOACTIVATE`, `SetWindowRgn` por tarjeta, `ReleaseGpuSurface()` al vaciarse) con muelles de entrada/reacomodo/deslizar 1:1 para descartar, pausa al pasar el ratón, barra de progreso y 3 posiciones (`Arriba derecha`, `Arriba centro (Pixel)`, `Abajo derecha`). Conectado al 100% con HCT, oscuro/claro, M3E/macOS Glass, transparencia global (con suelo mínimo de legibilidad de 0.82 sobre widgets), fuente, escala UI, Modo Juego y pantalla completa.
  - `SidebarRight` ahora muestra el historial vivo de Windows en su tarjeta `Notificaciones` con botón `Limpiar`.
- **Widgets siempre visibles en «Mostrar escritorio» (`widgets.*`, `corner_pill.*`, `main.cpp`):** reproducido y diagnosticado en vivo con dump de Z-order: al pulsar *Mostrar escritorio* ya estando en el escritorio (`Program Manager` activo), `Progman` saltaba al tope de las ventanas normales enterrando los widgets en `#102..#106` sin disparar `EVENT_SYSTEM_FOREGROUND`, y cuando `GW_HWNDPREV` era `WS_EX_TOPMOST` Win32 ignoraba `SetWindowPos`. Solución: `PinToDesktop` y `WM_WINDOWPOSCHANGING` usan `HWND_TOP` si `above` es topmost, `WM_SYSCOMMAND` bloquea `SC_MINIMIZE`, `DesktopWidgets::EnsureAboveDesktop()` se conecta a `CornerPill`, `ii_bar`, `OnForeground` y a un hook ligero `EVENT_OBJECT_REORDER` en el hilo de `Progman` (0% CPU en reposo).
- **Verificación en vivo:** `clang-release` 0 warnings, `ctest` 3/3 en verde; verificado en escritorio real sobre `v1.6.0` instalado:
  1. Clic derecho en Brave → `LoomDesktop Dock Menu` abre → clic izquierdo en el Dock → menú se cierra inmediatamente sin lanzar el icono pulsado.
  2. Clic izquierdo en Brave (minimizado) → restaura/enfoca → segundo clic → minimiza; clic izquierdo en Explorador (cerrado) → abre `Explorador de archivos`.
  3. Arrastrar Docker cruzando VS Code y Antigravity → intercambia posición y persiste; arrastrar de vuelta → restaura orden original.
  4. `Win + Alt + N` (`SidebarRight`) muestra notificaciones reales de Windows (`SecurityCenter`, `PowerToysWin32`) sin solapamientos; `Probar notificación` en `Configuración → Extras` muestra la tarjeta flotante estilo Pixel nítida sobre widgets traslúcidos (pulida en una segunda iteración para dar más aire al título y mayor contraste sobre widgets).

---

## 2026-12-09 · LoomDesktop v1.5.0: efectos Android + macOS Genie, rebote de iconos en el Dock y fix definitivo de Alt+Tab

**Pedido:** añadir un efecto de ventanas estilo **macOS** bien pulido y uno estilo **Android** donde al salir/minimizar una app se recoge en su icono del Dock y el icono salta físicamente; además resolver de raíz la fuga residual del `Alt + Tab` de Windows.

- **Causa raíz real de `Alt + Tab` (`start_blocker.cpp`, `alt_tab.cpp`):** mediante trazado con `QueryPerformanceCounter` dentro de `WH_KEYBOARD_LL` se comprobó que `ShowActivated()` / `SendInput(0x9A)` *mientras `Alt` seguía pulsado* disparaba una carrera de foco en DWM/Windows 11 que dejaba de invocar el hook durante ~250 ms y filtraba los siguientes `Tab` a `XamlExplorerHostIslandWindow` («Conmutación de tareas»). Solución: `AltTabSwitcher` pasó a `WS_EX_NOACTIVATE` (`Show()` + `SWP_NOACTIVATE`), y `AltTabTrigger (0x9A)` se dispara solo al soltar `Alt` para garantizar `SetForegroundWindow(target)`. También se quitó `GetWindowTextW` y el chequeo genérico de `XamlExplorerHostIslandWindow` en `IsWindowsAltTabForeground()`.
- **Efectos **Android** y **macOS** + animación de cierre (`window_fx.*`):** caché LRU ligera de snapshots para animar también el cierre (`AnimKind::Close`); `DrawAndroidMorph` (arco parabólico, morph a squircle con el icono real vía `Dock::IconPixelsFor`, onda M3E al aterrizar y apertura desde el icono); `DrawMacOsGenie` (72 tiras seno-cúbicas, brillo especular de cristal líquido y zoom Sequoia).
- **Rebote físico del Dock (`dock.*`):** resorte subamortiguado `bounce` (`SpringSpec{420, 0.44}`) con salto y *squash-and-stretch* en `Dock::BounceIconFor(hwnd, fallback_x, strength)`, más asomado breve de 780 ms cuando el Dock está en auto-ocultar.
- **Transparencia global de superficies (`dcomp_window.*`, `painter.*`, todas las vistas):** `m3e::SetSurfaceTransparency` + `SurfaceFill()` y `GlassPanel` escalado por `SurfaceOpacity()` con refresco automático a todas las `DCompWindow` visibles; ahora la transparencia aplica en vivo a barra, hub, dock, paneles, widgets, inicio, buscador, Alt+Tab, OSD, píldoras y ajustes.
- **Dock pulido (`dock.*`):** arrastre horizontal para reordenar iconos (y auto-fijar al soltar en la zona fijada) + `DockContextMenu` nativo M3E / macOS Glass con abrir/nueva ventana, fijar/desfijar, minimizar/traer al frente, abrir ubicación y cerrar ventanas.
- **`Win + Espacio` + `CornerPill` en pantalla completa sin bordes (`start_blocker.*`, `corner_pill.*`, `hotkeys.h`):** `Win + Espacio` interceptado vía `kLangTriggerVk = 0x9B` para alternar distribución de teclado con aviso OSD de Loom sin abrir el panel de Windows; `CornerPill` añade `IsBorderlessFullscreenOnPrimary` para ocultarse siempre en ventana sin bordes a pantalla completa.
- **Widgets con sombreado y rejilla (`widgets.*`, `widget_draw.cpp`):** 4 niveles de sombra (`widget_shadow`: 0..3) y `WidgetGridOverlay` (`monitor_h - 1`, click-through) de 24 DIP con ajuste magnético en vivo, ambos con píldoras instantáneas en el editor (`Sombra` y `Rejilla`) y en `Configuración → Extras`.
- **Panel izquierdo con 6 herramientas y orden editable (`sidebar_left.*`):** añadidas **Notas rápidas**, **Calculadora científica**, **Historial de portapapeles** (`WM_CLIPBOARDUPDATE`) y **Temporizador de enfoque**, más editor de orden de pestañas (`left_tabs`) persistido en `settings.json`.
- **Regla de arquitectura:** documentada en `docs/vault/Para agentes.md` y `docs/ARCHITECTURE.md` la obligación de conectar siempre toda nueva superficie con toda la personalización.
- **Verificación:** `clang-release` 0 warnings, `ctest` 3/3 en verde; prueba de estrés en vivo con 4 sesiones seguidas de `Alt + Tab` (**13/13 `Tab` capturados en 29–64 µs, 0 fugas de Windows**); verificados visualmente en escritorio real `Win + Espacio` (OSD `Español (Colombia) · ESO`), menú contextual del Dock, panel izquierdo al 80% con 6 herramientas + editor de orden + transparencia global, y editor de widgets con rejilla de 24 DIP, píldoras `Sombra`/`Rejilla` y widgets translúcidos.

---

## 2026-12-09 · LoomDesktop v1.4.2: WindowFX sin aparición prematura (Cloak + handoff en 2 frames)

**Pedido:** pulir las animaciones de `WindowFX` porque la ventana real aparecía antes de que terminara la animación.

- **Cloak + handoff sin parpadeo (`window_fx.*`):** ocultación visual inmediata (`WS_EX_LAYERED` + `LWA_ALPHA = 0`, preservando `GWL_EXSTYLE` y saltando ventanas con transparencia previa o elevadas) antes de capturar `PrintWindow(PW_RENDERFULLCONTENT)`, render GPU al 100% de opacidad (**64 tiras** en Lámpara Mágica, sombras proyectadas y curvas `EaseOutQuint` / `EaseOutExpo` / `EaseOutBack`) y revelación de la ventana real detrás del último frame opaco manteniendo el overlay 2 ticks para un intercambio DWM imperceptible. Incluye temporizador de seguridad de 650 ms y `UncloakAll()` en destructor/pausa.
- **Verificación:** ciclo completo en vivo `Open → Maximize → Restore → Minimize → Unminimize` sobre Bloc de notas sin aparición prematura, sin artefactos y con 0 avisos en `loom-shell.log`.

---

## 2026-12-09 · LoomDesktop v1.4.1: corrección de Alt+Tab con múltiples Tab y WindowFX sin ABN_FULLSCREENAPP

**Pedido:** corregir el bloqueo en que mantener `Alt` y pulsar `Tab` varias veces hacía aparecer el `Alt + Tab` de Windows congelado.

- **Causa 1 (`window_fx.cpp`):** el overlay a pantalla exacta (`1280×720`) disparaba `ABN_FULLSCREENAPP` en cada transición de ventana. Corregido a `monitor_h - 1` (igual que `Snowfall`), eliminado el falso positivo al 100%.
- **Causa 2 (`start_blocker.*`, `alt_tab.*`):** auto-recuperación de `combo_queuing`/`win_down`, `ResetAltTab()` atómico, manejo de `WM_ACTIVATE`/`SC_KEYMENU`, `last_step_at_` por paso y detección `IsWindowsAltTabForeground()` para nunca congelar el selector de Windows si se abrió desde una ventana elevada.
- **Verificación:** prueba de estrés en vivo con `Alt` mantenido + 7 `Tab` con auto-repeat de `Alt` + segunda sesión consecutiva de 3 `Tab` sin fugas ni `ABN_FULLSCREENAPP` en `loom-shell.log`.

---

## 2026-12-09 · LoomDesktop v1.4.0: motor de efectos de ventanas GPU (WindowFX) y Alt+Tab determinista

**Pedido:** corregir doble `Alt + Tab` (fallaba y dejaba salir el de Windows) e implementar efectos animados para abrir, minimizar, restaurar y maximizar/ampliar ventanas.

- **`Alt + Tab` determinista (`start_blocker.*`, `alt_tab.*`, `main.cpp`):** seguimiento explícito de `alt_held` y `tab_swallowed`, canal único FIFO con número de sesión (`kWmAltTabOpen/Step/Commit/Cancel`), `WM_HOTKEY (0x9A)` dedicado solo a otorgar derechos de primer plano (`GrantForeground()` sin doble paso), historial MRU real (`NoteForeground`) y `AttachThreadInput` + `SetForegroundWindow` sin `SwitchToThisWindow(..., TRUE)`.
- **Motor `WindowFX` (`window_fx.*`, `dock.*`, `settings*`):** superposición `DCompWindow` click-through de 0% CPU/VRAM en reposo con `SetWinEventHook` (`WINEVENT_OUTOFCONTEXT`), captura `PrintWindow(PW_RENDERFULLCONTENT)` escalada a ≤960 px y 4 presets (**Lámpara Mágica / Genie** de 44 tiras hacia `Dock::IconScreenRectFor(hwnd)`, **M3E Elástico**, **Hyprland** y **Suave**) cubriendo abrir, minimizar, restaurar y maximizar/ampliar. Gestiona y restaura `SPI_SETANIMATION` (`iMinAnimate`) de forma segura y se pausa en Modo Juego y pantalla completa.
- **Verificación:** `clang-release` sin avisos, `ctest` 3/3 en verde; prueba de estrés en vivo con doble `Alt + Tab` consecutivo en `batch` (`Notepad → Calculadora → Notepad`) sin fugas del selector de Windows; captura en vivo de expansión al maximizar y selector `Efectos de ventanas` verificado en `Configuración → Extras`.

---

## 2026-12-09 · LoomDesktop v1.3.0: ajustes rápidos Win11, CornerPill, Alt+Tab nativo, Win+Q/S y paneles estrechos

**Pedido:** traer los controles del menú de Wi-Fi/sonido/batería de Windows 11 al panel lateral; corregir textos solapados al bajar el ancho de los paneles; agregar píldora flotante en la esquina inferior derecha con idioma/teclado y Mostrar escritorio; mover «Fijar el dock» solo a Configuración; quitar los GIFs predefinidos y dejar solo el selector propio; cubrir `Win + Q` / `Win + S`; reemplazar el módulo central de escritorios virtuales por algo útil y cubrir `Alt + Tab`.

- **Panel derecho y responsividad (`sidebar_right.*`, `sidebar_right_quick.cpp`, `sidebar_left.cpp`):** añadidos mosaicos Win11 (`night_light` con rampa gamma cálida reversible y restaurada en destructor, `battery_saver`, `airplane`, `project`, `cast`, `hotspot`, `nearby`, `accessibility`), indicador de batería en cabecera y layout responsivo para anchos `80%–90%` (cabecera acotada contra el grupo de botones, fila de energía apilada verticalmente, tarjetas anchas compactas, rejilla de 3 columnas en modo edición, rail de calendario de 42 DIP y pestañas escalables en `SidebarLeft`).
- **Píldora de esquina (`corner_pill.*`) y Dock (`dock.cpp`):** nueva ventana `CornerPill` al ras de la esquina inferior derecha con selector de distribución de teclado (`GetKeyboardLayout` + `WM_INPUTLANGCHANGEREQUEST`) y disparador Mostrar escritorio (`IShellDispatch4::ToggleDesktop`). Retirado el botón `pin` del propio Dock.
- **Selector `Alt + Tab` (`alt_tab.*`) y `Win + Q` / `Win + S` (`start_blocker.*`, `hotkeys.h`):** `Win + Q` y `Win + S` se interceptan sin reenviar `Win` a Windows y abren `Launcher` (`kSearchTriggerVk = 0x99`). `Alt + Tab` usa disparador `WM_HOTKEY` (`0x9A`) en la primera pulsación para obtener permisos de primer plano del núcleo, ordena ventanas normales antes que `WS_EX_TOPMOST` y presenta miniaturas DWM en vivo (`DwmRegisterThumbnail`) en M3E o macOS Glass.
- **Barra superior (`ii_bar.*`) y Configuración (`settings_window.*`):** módulo central configurable (`bar_center_mode`: **Accesos rápidos** por defecto o **Escritorios virtuales**); eliminada la galería GIPHY/Tenor de `Extras` dejando solo «Elegir GIF / imagen…» y «Quitar»; añadidos interruptores para `corner_pill` y `replace_alt_tab`.
- **Verificación:** `clang-release` sin avisos, `ctest` 3/3 en verde, verificación en vivo en escritorio real: `Win + Q` abre `Launcher`, `SidebarRight` al 80% sin solapamientos en modo normal/edición/energía, `CornerPill` minimiza ventanas limpiamente, `Alt + Tab` alterna ventanas al instante y `Extras` muestra botones sin recortes.

---

## 2026-12-08 · LoomDesktop v1.2.0: modo macOS / iOS Liquid Glass integral y barra + dock sobre pantalla completa

**Pedido:** llevar el modo macOS / iOS a todas las superficies pendientes y asegurar que al pulsar `Win` durante juegos/apps en pantalla completa o ventana completa sin bordes aparezca también la barra superior junto al dock y el menú Inicio.

- **Primitivos de vidrio líquido (`loom_m3e/painter`):** añadidos `Painter::GlassPanel` (tinte ahumado, degradado especular vertical y doble borde luminoso) y `Painter::TrafficLights` (semáforos macOS con glifos en hover).
- **Cobertura macOS en todas las superficies:** Barra superior (logo Apple + `Finder` en línea única), Dock + DockPreview (vidrio líquido + punto circular luminoso en lugar de guiones M3E), Spotlight (`Launcher` con selección azul `#0A84FF`), Centro de Control (`SidebarRight` con sliders blancos en píldora, medallones azules e interruptores verdes `#34C759`), Ajustes del Sistema (`SettingsWindow` con semáforos funcionales en top-left), Menú Inicio, `SidebarLeft`, `TopHub`, `PowerOverlay`, `WallpaperCarousel` y Widgets de escritorio (`widget_draw.cpp`).
- **Pantalla completa + `Win` (`ii_bar`, `dock`, `main.cpp`):** `IiBar::SetStartOpen(bool)` y `Dock::SetStartOpen(bool)` levantan ambas barras a `HWND_TOPMOST` sobre apps/juegos en pantalla completa cuando `StartMenu` está abierto, y las ocultan de nuevo al cerrarlo.
- **Verificación:** compilación `clang-release` sin errores, `ctest` 3/3 en verde, verificación visual en vivo de todas las superficies macOS y calibración de opacidad (`0.89–0.92`) para legibilidad sobre fondos con texto.

---

## 2026-12-08 · LoomDesktop v1.1.0: barra editable, PowerOverlay, letras fluidas, preset macOS/iOS, Modo Juego e identidad visual

**Pedido:** barra superior editable con reordenamiento, separación en píldoras y transparencia; pantalla de energía centrada tipo GNOME para `Alt+F4` y Menú Inicio; letras sincronizadas fluidas en `TopHub`; Modo Juego para reducir animaciones; preset visual `macOS / iOS Glass`; detección de StartAllBack; logo minimalista embebido en procesos e instalador; y correcciones de pruebas de estrés.

- **Identidad visual (`apps/resources/`):** logo minimalista `docs/media/logo.png` + `loom.ico` multi-resolución (16–256 px) compilado vía `loom_embed_rc` en `loom-shell.exe`, `loom-host.exe`, `DCompWindow` y `LoomDesktop-Setup-1.1.0.exe`.
- **Barra superior editable (`ii_bar`):** modos `Continua`, `Flotante` y `Píldoras`, transparencia `0–70%` y modo edición interactivo (arrastrar módulos horizontalmente, clic derecho para ocultar/mostrar, botones `Restablecer` y `Listo`).
- **Pantalla de energía (`power_overlay` + `start_blocker`):** `PowerOverlay` modal centrado con 5 acciones táctiles (`L/S/R/P/O`, flechas, `Esc`) disparado desde el Menú Inicio y desde `Alt+F4` solo cuando el escritorio (`Progman`/`WorkerW`) tiene el foco.
- **Letras animadas (`top_hub`):** píldora activa deslizante con muelles, interpolación suave por línea a 60/120 fps y máscaras de fundido superior/inferior en la pestaña `Música`.
- **Preset `macOS / iOS Glass` + Modo Juego:** preset a 1 clic en `Configuración → Estilo` (barra y dock traslúcidos con borde especular, zoom de iconos, Dynamic Island en obsidiana) y `Modo juego` (`m3e::SetReducedMotion`, pausa nieve y ondas, botón rápido en el panel derecho + aviso OSD).
- **Compatibilidad y pruebas de estrés:** detección de StartAllBack en instalador Inno Setup y `Configuración → Sistema`; corrección de doble pulsación `Win` (cola FIFO en hilo emisor + `0x97` sin modificadores + `IsRestorableFocusTarget`), nieve aterrizando en la píldora del Dock (`PillScreenRect`) y `dock_magnify` desactivado por defecto.
- **Verificación:** `clang-release` sin errores, `ctest` 3/3 en verde, instalación silenciosa de `LoomDesktop-Setup-1.1.0.exe` y verificación visual en vivo en el Escritorio 2 (`PowerOverlay`, `macOS / iOS Glass`, `Píldoras` y arrastrar módulos en modo edición).

---

## 2026-12-07 · Grafo del proyecto para Obsidian

**Pedido:** organizar todo el proyecto como un grafo de Obsidian, para que otros agentes entiendan de
qué trata y qué hace cada módulo.

- **Ubicación:** `docs/vault/`. Se abre esa carpeta como bóveda en Obsidian.
- **Contenido:** 91 notas en español enlazadas con `[[...]]`:
  - `00 Inicio` (mapa), `Para agentes` (reglas, compilar, probar, documentar), `Glosario`.
  - `Arquitectura/`: procesos, hilos, motor de ventanas, convivencia con Windows, tema, escalado,
    datos, compilación, licencias, trampas conocidas e historia.
  - Una nota por módulo en `loom-shell/`, `loom_m3e/`, `loom_sys/` y `loom_core/`, más `loom-host`,
    `Pruebas` y `Dependencias externas`.
- **Formato:**
  - Cada nota de módulo se llama como su archivo de código, para encontrarla por nombre.
  - Lleva cabecera YAML con `tipo`, `capa`, `fuente` (archivos), `aliases` y `tags`.
- **Comprobado con un script:** ningún enlace roto, y todas las notas tienen al menos un enlace
  entrante. Los datos concretos (claves de registro, nombres de funciones, límites de `loom-host`) se
  verificaron en el código.
- **Mantenimiento:** a partir de ahora, cada hito actualiza también la nota del módulo y
  `Historia del proyecto`.

## 2026-12-07 · Dock sin parpadeo, iconos de la bandeja y paquete para otra PC

**Pedido:** al salir del dock y volver rápido, se veía un dock duplicado más arriba durante un
instante; en la bandeja faltaban apps en segundo plano; un `.exe` completo para probar en otra PC,
que en una instalación nueva no tenga tema y traiga un reloj.

- **Dock duplicado:**
  - Causa: al pasar el ratón, la ventana del dock crecía hacia arriba para dejar sitio a la
    ampliación. `SetWindowPos` la movía al momento, pero el dibujo nuevo llegaba un fotograma
    después. Mientras tanto se veía el dibujo viejo en la posición nueva: el dock subido.
  - Ahora la ventana tiene siempre el tamaño ampliado (si la ampliación está activa). Fuera del
    hover, `SetWindowRgn` limita la zona que recibe el ratón a la barra, así que el espacio de arriba
    no tapa clics.
  - Comprobado con 20 capturas seguidas entrando y saliendo rápido: ningún dock duplicado.
- **Iconos de la bandeja:**
  - Las apps entregan su icono a la primera ventana `Shell_TrayWnd` del orden en pantalla. Explorer
    vuelve a mostrar su barra cada pocos segundos, Loom la oculta, y en ese momento la ventana de
    Explorer queda delante de la de Loom.
  - Loom solo lo corregía cada 10 s. Lo que una app añadía mientras tanto, al arrancar o al responder
    al aviso «TaskbarCreated», se iba a Explorer. En una prueba, Loom recibió 1 icono de 7.
  - Ahora un `SetWinEventHook` sobre Explorer (mostrar, ocultar y reordenar) devuelve la ventana de
    Loom al frente en el acto. Explorer queda delante ~30 ms cada vez (0,5 % del tiempo, medido en
    40 s).
  - Además: un segundo aviso 3 s después de arrancar, comprobación cada 1 s, y un nuevo aviso (como
    mucho una vez por minuto) si alguna vez se escapó.
  - Resultado: llegan todos, incluido `zapfast.exe`, que faltaba.
  - El registro dice qué iconos van llegando («Tray: icon ...»).
- **Instalación nueva:** el tema de temporada viene en «Ninguno», y un archivo sin ese valor también
  lo toma así. El reloj del escritorio y los colores del fondo ya eran lo predeterminado. Tu
  `settings.json` guarda «auto», así que en este equipo no cambia nada.
- **Paquete portátil** en `out\LoomDesktop` y `out\LoomDesktop-2026-12-07.zip` (9,3 MB):
  - Contiene los dos `.exe`, las fuentes, la licencia, la guía y un `LEEME.txt`.
  - El runtime de C++ va enlazado estático, así que solo usa DLL de Windows (comprobado con
    `llvm-objdump`).
  - Probado arrancando desde esa carpeta.
- **Comprobación:** compilación completa y 3/3 pruebas.

## 2026-12-07 · Dock como en macOS, tamaño de Loom, fondos, NSFW, Navidad y nieve

**Pedido:** que el dock se amplíe como en macOS; un escalado propio para pantallas grandes y
pequeñas; el volumen solo a la derecha y el brillo solo a la izquierda, sin micrófono; más sitios de
fondos normales (pidiendo la API key si hace falta) y una opción para ver NSFW; iconos del dock del
mismo tamaño; tamaño del dock y ancho de los paneles en los ajustes; que los paneles usen el hueco junto
al dock fijo; un tema navideño con gorritos y nieve que caiga sobre las ventanas.

- **Dock:**
  - Ampliación con caída coseno² (hasta 1,6× a 140 dip). Cada icono tiene su resorte.
  - La ventana crece solo mientras el ratón está encima. Al irse y asentarse el zoom, vuelve a su
    tamaño, así que nunca tapa clics ni quita espacio de trabajo.
  - El tamaño (70–150 %) es una transformación de todo el dibujo.
- **Iconos del mismo tamaño:**
  - Se recortan los márgenes transparentes cuando el contenido ocupa menos del 88 %.
  - El logo de inicio se dibuja más grande.
  - Había un fallo: la comprobación de «app antigua sin icono de 256 px» solo se hacía para iconos de
    hasta 96 px. Como ahora se piden a 2,4×, el elefante de Laragon salía diminuto dentro de un marco.
    Se hace siempre.
- **Tamaño de Loom:** un factor sobre el DPI de Windows, aplicado en el punto donde todas las
  ventanas piden su DPI. Al cambiarlo, Loom se reinicia y abre de nuevo la configuración.
  - Comprobado: 110 % → nuevo proceso, todo más grande y la configuración abierta. Luego se volvió a
    100 %.
- **Deslizadores de los bordes:** el volumen va a la derecha y el brillo a la izquierda, cada uno solo,
  más alto (210 dip). El micrófono ya no sale.
  - El brillo marca 0 en este equipo porque es lo que informa el monitor; el panel derecho dice lo
    mismo.
- **Paneles:**
  - Ancho del izquierdo y del derecho (80–130 %).
  - Con el dock fijo, bajan hasta el borde si su tarjeta no pisa el dock.
  - Primero no bajaban: la comprobación contaba las sombras y un margen de 12 px. Con 8 apps a 1,25×,
    el panel izquierdo y el dock quedaban a pocos píxeles. Ahora solo cuenta lo visible.
- **Sitios de imágenes:**
  - Se añadieron Safebooru, Gelbooru, Wallhaven, Unsplash y Pexels.
  - Fondos normales: Wallhaven (sin etiquetas, lo más popular), Unsplash y Pexels.
  - Claves: `/key` y un mensaje que dice dónde sacarla. Con una clave obligatoria que falta, no se hace
    la petición; un 401/403 también la pide.
  - Chip «Apto/NSFW» y `/nsfw`, según cada sitio:
    - Konachan pasa a `.com`.
    - Danbooru y Gelbooru usan su filtro de *rating*.
    - Wallhaven cambia su *purity* (el +18 requiere clave).
  - Botón «poner de fondo»: se valida la cabecera JPEG/PNG/WebP y la imagen se guarda en
    `wallpapers\`.
  - Comprobado con curl: Wallhaven y Safebooru responden sin clave, y Gelbooru, Unsplash y Pexels dan
    401. En vivo: Wallhaven «mountains» trajo fondos, y Unsplash sin clave mostró la ayuda.
- **Navidad:**
  - Gorrito dibujado (cono de béziers, borde de piel y pompón) en el inicio del dock, el botón
    izquierdo de la barra, el avatar del Inicio y el widget de perfil.
  - Lucecitas sobre el dock.
  - «Automático» lo activa del 1 de diciembre al 6 de enero.
- **Nieve:**
  - Primera versión, dos fallos:
    - La capa medía lo mismo que el monitor. Windows la tomó por una app a pantalla completa y
      escondió la barra y el dock, que parpadeaban. Ahora mide 1 px menos.
    - Gastaba 12,8 % de un núcleo dibujando al ritmo del monitor. Ahora va a 30 fps con un
      temporizador.
  - Segunda versión, con ideas de [RainProject](https://github.com/riyasy/RainProject):
    - La nieve se amontona por columnas de 3 px con regla de pendiente (pequeños aludes).
    - Copos grandes con forma de cristal que giran.
    - Deriva por un campo de flujo.
    - Al mover, cerrar o tapar una ventana, su nieve vuelve a caer.
  - RainProject es GPLv3, así que no se copió código; se escribió desde cero. ~6,6 % de un núcleo
    mientras nieva y 0 % apagada.
- **Comprobación:** compilación completa y 3/3 pruebas. Los ajustes del usuario se restauraron desde la
  copia, y el fondo de pantalla no se tocó.

## 2026-12-07 · Alt+Tab, widgets más fieles, perfil, stickers, tonos y herramientas

**Pedido:** que Alt+Tab no falle; widgets más parecidos a los diseños vistos (Ambxst, Noctalia);
un widget con la foto de la cuenta; una galería de chibis para el panel; el botón de inicio del dock a
la izquierda y el dock visible al pulsar Windows; widgets que se puedan agrandar y achicar; tonos de
notificación al estilo Pixel; más herramientas.

- **Alt+Tab «que no agarra».** Todas las ventanas de Loom son de herramienta y no se activan, así que
  ninguna entra en la lista de Alt+Tab. El fallo estaba en otro lado: al cerrar el Inicio, el buscador
  o un panel con `Esc`, la app de atrás se quedaba sin foco y el primer Alt+Tab solo se lo devolvía.
  Ahora `DCompWindow` recuerda qué ventana estaba delante al abrirse y le devuelve el foco al
  ocultarse. No lo hace si Loom acaba de abrir una app (`core::NoteLaunch`, 4 s), para no quitarle el
  foco a lo recién abierto. Comprobado: tras `Esc` en el Inicio, el foco vuelve a la terminal.
  Alt+Tab inyectado no hace nada ni sin Loom, así que no sirve como prueba automática.
- **Dock:** el botón de inicio va a la izquierda, como en Windows (opción «Botón de inicio a la
  izquierda» en la página Dock); el alfiler queda a la derecha. Con el Inicio abierto (tecla Windows) el
  dock aparece y se queda visible hasta que el Inicio se cierra.
- **Widgets nuevos:**
  - **Calendario** (Ambxst): píldora del mes (clic, vuelve a hoy), flechas, iniciales de los días
    según tu idioma, semanas que empiezan en lunes, hoy en un círculo y la semana actual resaltada.
  - **Perfil** (Noctalia): foto de la cuenta de Windows (`AccountPicture` del registro; si no hay,
    la de Windows por defecto), nombre, `usuario@equipo`, saludo según la hora y tiempo encendido. El
    estilo grande lleva tu fondo de pantalla de banner. Si cambias la foto o el fondo, se actualiza en
    menos de un minuto.
  - **Pomodoro** (Ambxst): fase («Sesión de trabajo»/«Descanso» y rondas), reiniciar, tiempo grande con
    barra, −1m / EMPEZAR-PAUSAR / +1m, «Auto» (la siguiente fase empieza sola) y «Pausar música»
    (pausa en los descansos y reanuda al trabajar). Suena un tono de Loom al terminar cada fase.
- **Estilos nuevos:**
  - **Clima «cielo»** (Ambxst): cielo en degradado (día, noche, nublado), nubes suaves, el sol o la
    luna en su arco según la hora de salida y puesta, y una fila con 5 días (Hoy, +máx, mín).
  - **Música «redonda»** (Ambxst): portada circular dentro de un anillo de progreso ondulado de 270°,
    título, artista, álbum, letra opcional, controles y tiempo.
- **Tamaño de los widgets:** en el editor, el asa de la esquina inferior derecha los agranda o achica
  del 60 % al 200 % (muestra el porcentaje mientras arrastras). Se guarda como `scale`.
- **Configuración de Loom → Extras** (página nueva):
  - **Sticker del panel:** galería de 10 GIF (Padoru, Bad Apple!!, Reimu, Reimu fumo, Cirno, Chen,
    Remilia, Aya, Momiji, Miku) o tu propio archivo. Son fan art de GIPHY y Tenor: Loom los descarga
    a `stickers\` en este equipo la primera vez que abres la página y **no están en el repositorio**.
    Se valida que sean GIF de verdad antes de usarlos.
  - **Sonido de notificaciones:** los tonos de Pixel son de Google y no se pueden redistribuir, así
    que Loom genera los suyos (síntesis aditiva tipo marimba, campana y cristal, WAV de 0,5 s):
    Gota, Burbuja, Campanita, Cristal, Arpegio y Suave. También acepta un WAV tuyo. Se aplican a
    todas las notificaciones de Windows (`HKCU\AppEvents\...\Notification.Default`); el sonido que
    tenías se guarda antes del primer cambio y «Windows» lo devuelve tal cual (mismo tipo de valor).
  - Acceso directo a «Personalizar widgets».
- **Herramientas nuevas** en los botones rápidos del panel derecho (lápiz → Añadir botones):
  - **Selector de color** (idea de hyprpicker): una lupa sigue al ratón por toda la pantalla; clic
    copia el color como `#RRGGBB` y lo confirma con una píldora. `Esc` o clic derecho cancelan. La
    ventana se excluye de las capturas, así que la lupa nunca se muestrea a sí misma.
  - **Portapapeles:** abre el historial del portapapeles de Windows (Win+V) sobre la app activa.

**Comprobado en vivo:** los 8 tipos en el editor; calendario reducido al 84 % (guardado); clima
«cielo» de Bogotá con 5 días; música redonda; Pomodoro empieza, cuenta y se reinicia; la galería
descargó los 10 GIF y «Bad Apple!!» cambió el panel al momento; el tono «Gota» se aplicó y se
devolvió el sonido original; el selector copió `#4A4458`, igual al píxel real. Se arregló en el
camino que el sonido restaurado quedaba como `REG_EXPAND_SZ` en vez de `REG_SZ`. Todo lo que se tocó
para probar (widgets, sticker, sonido, portapapeles, ajustes) se dejó como estaba.

## 2026-12-07 · Ideas de otros shells: widget de clima

**Pedido:** mirar cómo se ven otros dotfiles y sacar lo mejor de su diseño.

Revisados: [Noctalia](https://github.com/noctalia-dev/noctalia-shell) (MIT),
[Caelestia](https://github.com/caelestia-dots/shell) (GPL),
[DankMaterialShell](https://github.com/AvengeMedia/DankMaterialShell) (MIT) y
[Ambxst](https://github.com/Axenide/Ambxst) (AGPL), sucesor de Ax-Shell. Solo se tomaron ideas de
diseño, nada de código.

- Lo que Loom ya tenía en común con ellos: panel de control con mosaicos, deslizadores en los bordes
  (Caelestia), widgets de escritorio, Material 3 con colores del fondo.
- Lo que faltaba y tienen todos: **clima**. Nuevo widget con dos estilos. El compacto se inspira en la
  tarjeta de Noctalia y el grande en la de Ambxst: icono en círculo tonal, píldoras de
  sensación/humedad/viento y pronóstico de 4 días.
- El editor de widgets tiene ahora un quinto botón, «Clima», que pide la ciudad en un campo de texto;
  se busca con la geocodificación de Open-Meteo y se guarda como `lat;lon;Ciudad, País`.

**Fallo encontrado y arreglado en el cliente HTTP:** con la descompresión automática de WinHTTP para
todos los formatos, Open-Meteo responde con `deflate` en formato zlib. El decodificador de WinHTTP
espera deflate sin cabecera, así que toda lectura fallaba con `E_ABORT` («Operación anulada») y la
respuesta llegaba vacía con estado 200. Ahora solo se acepta gzip. Las letras (LRCLIB) se comprobaron
de nuevo con ese ajuste.

Otro fallo, del propio widget: se leía el resultado de un JSON temporal ya destruido. Ahora el
documento se guarda en una variable mientras se lee.

Comprobado en vivo con Bogotá: 14°, llovizna, sensación 15°, humedad 85 %, viento 3 km/h y 4 días de
pronóstico. Luego se quitó el widget de prueba.

Ideas que quedan para más adelante:
- panel tipo tablero de Ambxst (música, calendario y notificaciones en una sola tarjeta);
- lista de procesos de DMS;
- fondo difuminado bajo los paneles (Noctalia).

---

## 2026-12-07 · Widgets de escritorio

**Pedido:** widgets en el escritorio que se añadan y muevan desde «Personalizar Loom» en el menú del
escritorio: una foto, consumo de CPU y RAM, un reloj con varios estilos como los de las ROM
personalizadas y uno de música con la portada y, de fondo, la portada como banner; opción de letras.

- **Ventanas** (`widgets.*`, `widget_draw.cpp`): una ventana pequeña por widget, sin barra de tareas ni
  Alt+Tab, colocada justo encima de la ventana que tiene los iconos del escritorio. Si algo intenta
  subirla, `WM_WINDOWPOSCHANGING` la devuelve a su sitio; al mostrar el escritorio se vuelve a colocar.
  Comprobado con la lista de ventanas: quedan justo encima de `Progman` y debajo de todas las apps.
- **Editor:** tarjeta abajo con los cuatro tipos y «Listo». Mientras está abierto, los widgets son
  `topmost` y muestran paleta (estilo), imagen (foto) y `×`. Se guardan en `widgets.json`. La primera
  vez aparece el reloj «cookie» de ii arriba a la derecha (lejos de los iconos).
- **Menú del escritorio:** verbo de `DesktopBackground` en `HKCU`, escrito al arrancar y borrado al
  salir. Lanza `loom-shell --customize`; si Loom ya corre, esa segunda instancia busca el editor por su
  título, le da permiso de primer plano y le envía un mensaje registrado, y termina.
- **Reloj:** cuatro estilos; la forma «cookie» de 9 lados se genera una vez como trazado SVG; las
  manecillas son píldoras giradas. Los analógicos redibujan una vez por segundo; los digitales, una vez
  por minuto.
- **Foto:** `DecodeAnimation` (GIF animados incluidos), recortada al centro para llenar la forma.
- **Música:** el servicio multimedia ahora lee la portada de la sesión (una vez por canción). El fondo es
  la portada reducida a 10×10 píxeles y dibujada en grande con interpolación cúbica: un difuminado suave
  sin efectos de GPU. Se refresca cada 250 ms solo mientras suena algo.
- **Letras** (`lyrics.*`): LRCLIB, primero la búsqueda exacta (título, artista, álbum, duración) y si
  falla una búsqueda más laxa; títulos de vídeo limpiados de «(Official Video)». Se interpretan las
  marcas `[mm:ss.xx]`; las letras sin marcas avanzan según la parte de la canción ya sonada. Caché por
  sesión. Desactivado por defecto (envía datos de la canción a un servicio externo).

Comprobado:
- el editor se abre desde la segunda instancia y desde el menú del escritorio, que aparece junto a
  «Personalizar»;
- añadir Música y CPU/RAM, arrastrar (posición guardada), los cuatro estilos de reloj y quitar
  funcionan;
- el estilo digital, más ancho, se salía por la derecha: ahora cada widget se mantiene entero dentro de
  la pantalla;
- al salir, la entrada del registro desaparece;
- el formato de LRCLIB se verificó con una consulta de ejemplo.

No probado: la portada, el banner y las letras con música sonando (no se reprodujo audio en el equipo
del usuario).

Consumo en reposo con el reloj «cookie»: 0,31 % de un núcleo (el segundero), 42 MB privados.

---

## 2026-12-07 · Deslizadores en los bordes, como en Caelestia

**Pedido:** que al tocar la mitad de los bordes laterales aparezcan los controles de volumen (como en
Caelestia), porque las barras del panel ocupan mucho.

`edge_sliders.*`: dos franjas invisibles de 1 px en los bordes izquierdo y derecho del monitor (el
tercio central, donde se detiene el ratón). Al tocarlas entra deslizándose una columna con deslizadores
altos rellenos desde abajo (volumen, micrófono y brillo; solo los que existen), al estilo del
`FilledSlider` de Caelestia. El brillo se comparte con el panel derecho (un solo servicio). Se cierra
cuando el ratón lleva ~1/3 s fuera; no se cierra mientras se arrastra. Se oculta con las apps a
pantalla completa y tiene su interruptor en Configuración → Barra.

Ajustes nuevos en `settings.json`: `edgeSliders` (activado) y `lyrics` (desactivado; para el widget de
música, más abajo).

Comprobado: aparece en el borde derecho y en el izquierdo y desaparece al apartar el ratón.

---

## 2026-12-07 · Panel derecho pulido: listas de Wi-Fi y Bluetooth, volumen estilo Pixel, lápiz, sticker

**Pedido:** que el clic derecho en Wi-Fi y Bluetooth muestre las redes y dispositivos sin mandar a
Configuración; volumen general recogido que al desplegarse muestre las apps (como en Pixel); un lápiz
para organizar los botones como en un celular; deslizadores que ocupen menos; una Padoru pequeñita.

- **Wi-Fi** (`libs/sys/wifi.*`): API Native Wifi. Busca redes (`WlanScan`), las agrupa por nombre y
  conecta con el perfil guardado o creando uno con la contraseña (WPA2/WPA3/WPA, conexión automática,
  como lo hace Windows). Si la conexión falla, el perfil recién creado se borra para no guardar una
  contraseña mala. La contraseña se escribe en un campo con puntos que no deja copiar, y se borra de
  memoria al enviarla.
- **Bluetooth** (`libs/sys/bluetooth.*`): dispositivos vinculados (clásicos y LE) vigilados en vivo con
  `DeviceWatcher`. Para conectar auriculares se usa lo mismo que los ajustes rápidos de Windows: la
  petición «reconectar/desconectar» del controlador de audio Bluetooth (`KSPROPSETID_BtAudio`), buscando
  su filtro desde el punto de audio. Los que no son de audio (ratón, teclado) solo muestran su estado.
- **Volumen estilo Pixel:** un solo deslizador; el mezclador por app se despliega debajo y solo se
  consulta mientras está abierto. La pestaña «Mezclador» desaparece; el centro queda para notificaciones.
- **Deslizadores** de 44 a 36 px de alto.
- **Lápiz:** botones en una rejilla de 4 columnas (los grandes ocupan 2); arrastrar ordena (cambia
  cuando el puntero llega al centro de otro botón, para que uno grande y uno pequeño no se
  intercambien sin parar), tocar cambia el tamaño, `−` quita, `+` añade. Se guarda en `quick-tiles.txt`.
  Nuevo botón: Captura (abre el recorte de Windows después de que el panel se haya ido).
- **Sticker:** GIF animado decodificado con WIC componiendo cada cuadro (posición, transparencia y
  borrado), animado con un temporizador al ritmo del GIF (no a 60 fps) y solo con el panel abierto.
  El GIF de Padoru se descargó de GIPHY a `%LOCALAPPDATA%\LoomDesktop\sticker.gif`; **no** se incluye en
  el repositorio porque es fan-art con derechos de terceros.

Comprobado: el mezclador se despliega y repliega; la lista Wi-Fi muestra las redes cercanas con la
conectada arriba; Bluetooth apagado muestra su mensaje y el interruptor (no se encendió en la prueba
para no conectar los auriculares del usuario); arrastrar «Modo oscuro» al principio lo guarda (el orden
se restauró después); la Padoru se anima en el hueco de notificaciones.

---

## 2026-12-07 · El botón del dock abre el Inicio de Loom

**Pedido:** que el botón de inicio del dock abra el Inicio de Loom en vez del buscador (los widgets de
escritorio quedan para más adelante). Si el Inicio de Loom no pudo crearse, el botón sigue abriendo el
buscador. Comprobado: clic abre el Inicio encima del dock y otro clic lo cierra.

---

## 2026-12-07 · Arrastrar iconos de la bandeja; icono del botón de inicio del dock

**Pedido:** mover los iconos de la bandeja entre la barra y el desplegable arrastrando, como en
Windows 11, y poder cambiar el icono del botón de inicio del dock (Windows, Mac, Linux, Chromebook...).

**Arrastrar** (`ii_bar.*`, `tray_popup.*`): la barra dirige el arrastre aunque empiece en el
desplegable (este le pasa la posición en pantalla). Mientras se arrastra, la barra recoloca las listas
como quedarían al soltar, de modo que el hueco sigue al ratón y lo que se ve es lo que pasará. La
flecha del desplegable aparece siempre durante el arrastre; al pasar por encima se abre el desplegable
debajo, como en Windows 11. El orden se guarda por app (ejecutable + id del icono) en
`tray-pins.tsv`; las apps nuevas van a la barra.
- Primer intento: la flecha que aparecía al arrastrar ocupaba un hueco de la barra, los iconos se
  corrían y la flecha quedaba bajo el ratón (el icono acababa en el desplegable). Ahora esa flecha se
  coloca en el margen sin mover los iconos.
- Comprobado con un guion que arrastra con el ratón: reordenar en la barra, de la barra al desplegable
  por la flecha y del desplegable a la barra; el archivo queda bien. Se borró el orden de prueba.

**Botón de inicio** (`start_icons.*`): 18 opciones en **Configuración → Dock → Botón de inicio**: el
de ii, logos de Windows, macOS, Linux, ChromeOS, Android, Ubuntu, Arch, Fedora, Debian y Mint, y siete
símbolos de Material. Los logos son de Simple Icons (dominio público, CC0); los de ii no se usaron
porque dots-hyprland es GPL y Loom es MIT. Para dibujarlos, el motor ganó un intérprete de trazos SVG
(`svg_path.*`: M, L, H, V, C, S, Q, T, A y Z, absolutos y relativos) que crea geometrías de Direct2D,
guardadas en caché. Comprobado en vivo: el dock cambia al elegir; se dejó el ajuste original.

---

## 2026-12-07 · Bandeja del sistema propia y los iconos dentados, otra vez

**Pedido:** la bandeja del sistema de Loom (los iconos de las apps en segundo plano) y arreglar los
iconos de apps, que volvían a verse «como sierras».

**Iconos dentados (regresión):** el arreglo de los iconos diminutos pedía al Shell su imagen de 48 px
para los tamaños pequeños, y para muchas apps esa imagen sale de reescalar barato la suya: bordes en
escalera. Ahora `DecodeIcon` pide las dos (256 y 48 px), encoge la de 256 a 48 con filtro cúbico y
compara el canal alfa con la de 48. Si se parecen, usa la de 256 (bordes suaves); si no, es un programa
antiguo cuyo icono pequeño el Shell dibuja enmarcado a 256, y se usa la de 48. Umbral calibrado con un
registro temporal sobre 146 apps: las modernas difieren ≤ 0,08 y las antiguas (psql, Laragon,
Spreadsheet Compare, PowerToys Preview, Ubuntu...) entre 0,4 y 0,93; se fijó en 0,2. Comprobado con
capturas ampliadas del buscador frente a la versión buena.

**Bandeja** (`libs/sys/.../tray_host.*`): Windows entrega los iconos de bandeja (`Shell_NotifyIcon`) a la
primera ventana de clase `Shell_TrayWnd`. Loom crea una oculta, siempre encima de la del Explorador, y
manda el aviso `TaskbarCreated` (el mismo que tras reiniciar el Explorador) para que cada app vuelva a
registrar sus iconos, ahora en Loom.
- Todo lo que llega se reenvía también al Explorador: su bandeja sigue completa y, si Loom se cierra o
  falla, no se pierde nada. Los mensajes de AppBar y los privados de la barra de tareas van al Explorador
  tal cual (comprobado: estado y posición de la barra de tareas, y el dock fijado reserva su espacio con
  la bandeja activa).
- Las funciones de Loom que buscaban `Shell_TrayWnd` (ocultar la barra de tareas) ahora saltan la
  ventana propia (`FindExplorerTrayWindow`).
- Algunas apps no responden a `TaskbarCreated` (Seguridad de Windows, iconos del propio Explorador) y
  solo mandan «modificar»: Loom adopta el icono en ese momento. El de Seguridad de Windows no dice cómo
  avisar a su app, así que su clic abre `windowsdefender:`. Los de volumen, red y batería del Explorador
  se ocultan porque la barra ya los muestra.
- Si el Explorador se reinicia con Loom abierto, Loom vuelve a ponerse delante y repite el aviso.
- Clics como los da el Explorador: versión 4 (posición en `wParam`, evento e id en `lParam`) o antigua,
  con `NIN_SELECT` / `WM_CONTEXTMENU`, doble clic propio, y `AllowSetForegroundWindow` para que los menús
  de las apps tomen el foco. Probado: clic derecho en ZoomIt abre su menú junto al icono; clic en
  PowerToys abre su acceso rápido.

**Interfaz** (`apps/shell/src/tray_popup.*` y la barra): copia el `SysTray` de ii: iconos de 20 px con
15 de separación a la izquierda de los indicadores, separador «•», grises (desaturados al 80 % con un
velo del 10 %) o a color, desplegable con la flecha `expand_more` (cuadrícula de `ceil(√n)` columnas)
cuando no caben, y tooltips con el estilo de ii (superficie inversa). Ajustes nuevos en **Barra**:
bandeja de Loom (sí/no, en vivo) e iconos monocromos.

**Consumo:** reposo 0,07 % de CPU, 37 MB privados (antes 32 MB; dos ventanas nuevas y los iconos).

---

## 2026-12-07 · Inicio propio de Loom (el de Windows, bloqueado)

**Pedido:** como el Inicio de Windows no se puede mover ni achicar sin inyectar código, el usuario
eligió «lo peor»: que no se abra nunca mientras Loom corre (tecla Windows, `Ctrl+Esc`...) y hacer un
Inicio propio de Loom. Cambia la decisión anterior de dejar la tecla Win al Inicio de Windows.

**Bloqueo** (`libs/sys/.../start_blocker.*`): gancho de teclado de bajo nivel (`WH_KEYBOARD_LL`) en un
hilo propio de prioridad alta, para que Windows nunca lo descarte por lento. Windows abre su Inicio al
soltar Win si no se pulsó otra tecla entremedias; el gancho se traga ese «soltar» y lo reinyecta
precedido de la tecla virtual 0x97: Windows ve la combinación Win+0x97 (no abre nada) y Loom la tiene
registrada con `RegisterHotKey`, que además le da permiso para ponerse delante (con una simple
notificación entre hilos el Inicio de Loom se habría abierto sin foco). `Ctrl+Esc` se convierte igual en
`Ctrl+0x97`; `Ctrl+Shift+Esc` (Administrador de tareas) no se toca. Las teclas que inyecta Loom llevan
una marca para que el gancho las ignore; si Windows rechazara la inyección, la tecla pasa tal cual en
vez de quedarse pegada. Todas las combinaciones `Win+tecla` pasan intactas.
- Primer intento con `F24`: Windows reserva `Win+F21…F24` (la tecla Copilot usa `Win+Shift+F23`), y la
  protección hizo su trabajo: como el atajo no se pudo registrar, el gancho no se activó y el Inicio de
  Windows siguió funcionando. Se probaron otras teclas y se eligió 0x97 (sin asignar; 0xE8 está libre
  pero AutoHotkey la usa como tecla de máscara).
- **Plan B:** Windows oculta a un gancho normal las teclas que van a ventanas de administrador. Si el
  Inicio de Windows aparece sin que el gancho haya visto un `Win+tecla` reciente, Loom inyecta Win+0x97,
  abre el suyo y el de Windows se cierra al perder el foco. Sin probar: requiere una ventana elevada.

**Inicio de Loom** (`apps/shell/src/start_menu.*`): centrado encima del dock, con el estilo de ii:
búsqueda (al escribir pasa al buscador con la letra tecleada), cuadrícula de anclados (hasta 24, con
altura que se adapta a las filas), «Todas las apps» por letras con desplazamiento, usuario y botones de
Configuración de Loom, Explorador, Configuración de Windows y Energía. Clic derecho: anclar/desanclar y
ejecutar como administrador. Los anclados se siembran con las apps fijadas en la barra de tareas de
Windows, las más usadas del buscador y algunas de Windows. Comparte catálogo e iconos con el buscador
(no duplica memoria). Las acciones de energía pasaron a `libs/sys/.../power.*`, compartidas con la barra
derecha. Ajuste nuevo: «Usar el Inicio de Loom en lugar del de Windows» (se aplica al momento).

**Comprobado:** con una ventana de prueba delante, Win y `Ctrl+Esc` abren el Inicio de Loom y la ventana
solo recibe Win/Ctrl; `Win+S` sigue abriendo la búsqueda de Windows sin que el plan B salte; Win no queda
pegada; escribir «calc» en el Inicio abre el buscador con la Calculadora; con una app en pantalla
completa, Win abre el Inicio de Loom; el interruptor de ajustes devuelve el Inicio de Windows al
momento y lo vuelve a sustituir. Se vieron «Todas las apps», el menú contextual y el de energía (sin
ejecutar ninguna acción).

---

## 2026-12-07 · Atajos globales, iconos diminutos y el Inicio de Windows

**Pedido:** que los atajos del entorno funcionen en cualquier app salvo en pantalla completa (exclusiva
o ventana sin bordes); algunos iconos se veían «re chiquitos»; achicar o subir el Inicio de Windows
«como lo hace Windhawk».

**Atajos globales** (`apps/shell/src/hotkeys.*`): un módulo registra todos los atajos con
`RegisterHotKey` en una ventana solo de mensajes. Los de ii usan `Super`, pero Windows se reserva casi
todos los `Win+letra` (y la decisión del proyecto es no quitárselos), así que se mapearon a `Win+Alt`:
`Win+Alt+A` barra izquierda, `Win+Alt+N` barra derecha, `Win+Alt+I` Configuración de Loom; además
`Ctrl+Win+Shift+D` (oscuro/claro, igual que ii) y `Alt+Espacio`, que pasó del buscador a este módulo.
Cuando la barra recibe `ABN_FULLSCREENAPP` (la misma señal que la esconde ante juegos y vídeos a pantalla
completa) se desregistran todos y las teclas llegan a la app; al salir se vuelven a registrar. La
Configuración → Sistema lista los atajos y marca los que otra app ya usa.

**Iconos diminutos:** se midió el contenido de cada icono decodificado (registro temporal). Ningún
icono «moderno» venía pequeño; el problema eran los programas sin icono de 256 px (psql, Spreadsheet
Compare, pgAdmin en el dock): a 256 px Windows devuelve su icono pequeño dentro de un marco. Ahora, para
tamaños hasta 64 px, se pide el icono estándar de 48 px (dibujado a mano en casi todos los programas) y
se reescala en cúbico; si aun así el contenido ocupa menos del 60 % del lienzo, se recorta a él. Se
corrigió también un fallo del cambio anterior: el reintento de los iconos sin canal alfa comparaba con
un modo que ya no se usaba y nunca se hacía.

**Inicio de Windows:** se probó moverlo desde fuera con `SetWindowPos` sobre su ventana (`SearchHost`).
Windows acepta el cambio de rectángulo pero el contenido se sigue dibujando en el mismo sitio, así que
sin inyectar código no se puede (Windhawk inyecta en el proceso del Inicio). La ventana se devolvió a su
posición original. Queda pendiente de que el usuario decida.

**Comprobado:** con una ventana de prueba delante, `Win+Alt+N`, `Win+Alt+A` y `Win+Alt+I` abren sus
paneles y la app solo recibe Win/Alt; con la misma ventana en pantalla completa sin bordes, la app
recibe `Alt+N` y `Alt+Espacio`, Loom no abre nada, y el registro muestra la pausa y la reactivación.
Los iconos de psql, Spreadsheet Compare y pgAdmin tienen ahora el tamaño de los demás, con bordes
suaves. Consumo en reposo: 47 MB y 0,2 % de un núcleo con una ventana quieta delante (con la terminal de
desarrollo delante sube a ~1 %, porque su título animado hace redibujar el título de la barra).

---

## 2026-12-07 · Iconos con bordes dentados

**Reporte:** los iconos de todas las apps (dock, buscador, mezclador) se veían «como sierras» en los
bordes.

**Investigación:** primero se sospechó de la transparencia (alfa premultiplicado o no). Medir los
píxeles del borde antes y después del cambio lo descartó: la mezcla ya era correcta, y el halo rosa
visible en la captura era el fondo de la fila seleccionada. La causa real era el tamaño pedido a
Windows: Loom pedía iconos de 44, 66 o 40 px, que no son tamaños estándar de icono, y el shell los
reescala con un filtro barato que deja escalones. Además el dock pedía 1,5× y el motor volvía a
reducirlo al dibujar, y los iconos caían en posiciones de medio píxel.

**Hecho:**
- `ShellItemIcon`/`DecodeIcon` piden siempre el icono de 256 px y lo reducen con WIC en cúbico de
  alta calidad, sobre píxeles premultiplicados (sin halos). Los iconos antiguos sin canal alfa se
  reintentan como opacos en vez de quedar invisibles.
- El dock pide el icono al tamaño exacto en pantalla (35 DIP × escala).
- `Painter::DrawBitmap` y `TintBitmap` alinean el destino a la cuadrícula de píxeles; si el mapa de
  bits ya tiene ese tamaño se copia 1:1 sin remuestrear.

**Comprobado:** comparación ampliada antes/después en el buscador y el dock: contornos suaves en
círculos y esquinas redondeadas. Consumo: 51,6 MB, 0,6 % de un núcleo en la medición (la variación
entre mediciones es de unas décimas).

---

## 2026-12-07 · Configuración de Loom y pulido de los paneles

**Pedido:** seguir puliendo lo hecho (paneles laterales) y un panel de Configuración solo para el
entorno (personalización).

**Hecho:**
- **Configuración de Loom** (`apps/shell/src/settings_window.*`, `settings.*`): ventana al estilo de
  la app de ajustes de ii, con riel de navegación (Estilo, Barra, Dock, Sistema, Acerca de),
  interruptores M3 animados, botones de selección y muestras de color. Los controles se reparten en
  filas según el ancho y la página se desplaza, así que no se superponen. Todo se aplica en vivo y se
  guarda en `settings.json`. Se arrastra por la cabecera (`WM_NCHITTEST` → `HTCAPTION`).
- **Tema configurable:** color del fondo o fijo, nueve esquemas de Material (se añadieron al motor
  Contenido, Fidelidad, Macedonia, Monocromo y Arcoíris) y nivel de contraste. El modo oscuro, el
  dock fijado y el color se recuerdan entre sesiones (antes el modo oscuro se perdía al reiniciar).
- **Barra:** reloj de 12/24 h, esquinas y botones de utilidad opcionales.
- **Dock:** se puede ocultar, mostrar iconos a color y recordar si está fijado.
- **Buscador:** Alt+Espacio activable desde ajustes; acción `/personalizar`.
- **OSD de ii** (`apps/shell/src/osd.*`): píldora bajo la barra de 180 px durante 1 s al cambiar
  volumen o brillo con la rueda. Solo responde a cambios que pide Loom, para no duplicar el indicador
  de Windows de las teclas de volumen.
- **Barra derecha:** el engranaje abre la Configuración de Loom (clic derecho: la de Windows), el
  mezclador muestra el icono de cada app, y los controles desplazados fuera del panel ya no reciben
  clics.
- **Fallo corregido:** `Alt+F4` sobre una barra lateral o el buscador destruía la ventana y el panel ya
  no volvía a abrirse hasta reiniciar Loom. Ahora `Alt+F4` solo cierra el panel.

**Comprobado:** todas las páginas se dibujan sin solaparse; cambiar a azul fijo + Expresivo recolorea
la barra y el panel al momento y queda en `settings.json`; el reloj pasa a «3:06 p. m.» y vuelve;
`/personalizar` abre la ventana; tras `Alt+F4` la barra derecha se reabre; aparecen los OSD de
volumen y brillo. Los valores de prueba se devolvieron a los originales (color del fondo, Tonal, audio
silenciado). Consumo: 49,6 MB, 0,2–0,4 % de un núcleo (hubo un pico pasajero de ~1,2 % unos
segundos después de cerrar paneles).

---

## 2026-12-07 · Buscador con Alt+Espacio; el dock se aparta del Inicio

**Pedido:** un menú propio con otro atajo (Alt+Espacio, como Spotlight en Mac) en lugar de quitarle la
tecla Windows al Inicio; que el Inicio de Windows no quede encima del dock; documentar todo.

**Hecho:**
- **Buscador** (`apps/shell/src/launcher.*`), copia del buscador del *overview* de ii: barra en forma de
  píldora que se ensancha al escribir (210 → 360 px, como `searchWidthCollapsed/searchWidth` de ii),
  lista de hasta 15 resultados con el seleccionado en `primaryContainer`, prefijos de ii
  (`> = $ ? /`).
- **Atajo** con `RegisterHotKey(Alt+Espacio)`: es la vía documentada, no intercepta el teclado y se
  libera al salir. Si otra app lo tiene registrado, Loom no lo fuerza.
- **Catálogo de apps** (`libs/sys/app_catalog.*`): enumera `shell:AppsFolder` (las mismas apps que
  «Todas las apps» de Inicio) en un hilo STA propio; los iconos se decodifican bajo demanda solo para
  los resultados visibles, con un tope de caché para no crecer en memoria.
- **Calculadora** (`libs/core/calc.*`) con prueba unitaria `loom_calc_test` (32 comprobaciones).
- **Dock e Inicio:** el Inicio de Windows se abre donde iría la barra de tareas y no se puede mover con
  APIs documentadas. En su lugar, `ForegroundWatcher` marca como `shell_overlay` cuando el foco lo
  tienen Inicio, la búsqueda o el centro de notificaciones (`StartMenuExperienceHost`, `SearchHost`,
  `ShellExperienceHost`), y el dock se desliza fuera hasta que se cierran. La barra superior mantiene el
  título de la ventana anterior.
- El botón de apps del dock abre el buscador en vez del Inicio.
- Documentación en español: esta bitácora y [GUIA.md](GUIA.md).

**Comprobado:** Alt+Espacio abre y cierra; «code» y «vsc» encuentran Visual Studio Code; `(2+3)*4^2`
da 50; `/` lista las acciones y `/todo` abre la lista de tareas; el dock visible desaparece al pulsar
Win y vuelve al cerrar Inicio. Consumo: 49 MB, 0,16 % de un núcleo.

**Ajuste durante la prueba:** la coincidencia difusa inicial aceptaba letras sueltas en orden, y
«code» encontraba «**Co**nfiguración **de**l sistema». Ahora solo acepta iniciales de palabras.

**Pendiente:** el color del Inicio de Windows según el fondo (se puede hacer con el ajuste de Windows
«color de énfasis automático»; queda para más adelante); vista de ventanas y escritorios del overview.

---

## 2026-12-07 · Barra lateral derecha (`75e4997`)

**Pedido:** la barra derecha de ii cuidando que los elementos no se amontonen; además, los paneles de
Wi-Fi y sonido de Windows se quedaban abiertos («atravesados») al abrirlos desde la barra.

**Causa del fallo:** la barra abría `ms-actioncenter:`; esos paneles se cierran con la barra de tareas
real, que Loom oculta, así que no había forma de cerrarlos.

**Hecho:** el reloj y el lado derecho abren la barra derecha propia: tiempo encendido, energía,
deslizadores (brillo por WMI o DDC/CI en su propio hilo; volumen y micrófono directos), interruptores
(Wi-Fi y Bluetooth con `Windows.Devices.Radios`), mezclador por app, calendario y tareas.
Diseño medido: alturas calculadas en cada fotograma; si falta sitio el grupo inferior se pliega y, si se
fuerza a desplegar, la columna se desplaza.

**Comprobado:** Bluetooth encendido y apagado de vuelta; tareas guardadas; plegado automático al abrir
el menú de energía; cierre con Escape y al hacer clic fuera. Consumo: 48 MB, 0,31 %.

---

## 2026-12-07 · Barra lateral izquierda: IA y anime (`70d9e88`)

Chat con Gemini (respuestas en vivo por SSE sobre WinHTTP, clave cifrada con DPAPI, comandos `/key
/model /temp /prompt /clear`, Markdown) y buscador de imágenes de boorus solo con contenido apto.
Piezas nuevas del motor: JSON, cliente HTTP, almacén de secretos, decodificación WIC, campo de texto
multilínea y texto enriquecido. También se corrigió un cierre con error al salir (servicios que
liberaban COM después de desinicializarlo).

---

## 2026-12-07 · Ocultar la barra de tareas; el dock copia sus anclajes (`71fd0e8`)

**Decisión del usuario:** ocultar del todo la barra de tareas mientras Loom corre, siempre
restaurándola. Se guarda el estado original antes de tocar nada y se restaura al salir, desde el
manejador de fallos, desde `loom-host`, en el siguiente arranque o con `--restore-taskbar`. El dock lee
las apps ancladas a la barra de tareas en su mismo orden.

---

## 2026-12-07 · Dock de ii (`57ca8f4`)

Apps fijadas y abiertas agrupadas por AppUserModelID, iconos monocromos, puntos por ventana, vistas
previas en vivo con DWM y modo fijado que reserva espacio con la API AppBar.

---

## 2026-12-07 · Barra superior de ii sobre motor propio (`8124f5d`)

Motor compartido (un dispositivo D3D11/D2D/DComp para todas las ventanas), fuentes variables incluidas,
servicios del sistema por eventos en un único hilo (ventana activa, escritorios virtuales, multimedia,
audio, red, batería, recursos) y tema derivado del fondo de pantalla.

---

## 2026-12-07 · Inicio del proyecto (`c6cf6a4`, `88238f5`)

Estructura del repositorio, bibliotecas `loom_core`, `loom_sys`, `loom_m3e`, supervisor `loom-host`,
pruebas y CI.
