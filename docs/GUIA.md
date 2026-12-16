# Guía de uso de LoomDesktop

LoomDesktop (Loom) es un escritorio para Windows 11 con el aspecto de *illogical-impulse* (ii, de
end-4) sobre un motor propio en C++ (Direct2D + DirectComposition). Convive con Windows y puede encargarse del Inicio, de Alt+Tab y de las notificaciones.

Esta guía describe lo que hay **hoy**. El historial de cambios, con el porqué de cada decisión, está en
[BITACORA.md](BITACORA.md); los detalles técnicos, en [ARCHITECTURE.md](ARCHITECTURE.md).

## Cambiar de ventana

Mantén pulsada **Alt** y pulsa **Tab** para recorrer las ventanas. Usa **Shift+Tab** para
retroceder. Al llegar al borde de una página, Loom muestra el siguiente grupo de miniaturas.
El contador indica la posición en la lista completa, incluidas las ventanas minimizadas.
Suelta **Alt** para cambiar o pulsa **Esc** para cancelar. El ratón solo cambia la selección al
hacer clic en una miniatura. Puedes desactivar **Usar selector Alt+Tab de Loom** en Configuración.

## Arrancar y salir

| Acción | Cómo |
| --- | --- |
| Arrancar | `build\clang-release\loom-shell.exe` (o `loom-host.exe`, que lo supervisa y lo reinicia si se cae) |
| Salir | `Ctrl+Alt+Shift+Q` |
| Matar Loom de emergencia (con `loom-host`) | `Ctrl+Alt+Shift+R` |
| Mantener la barra de tareas de Windows | desactivar «Ocultar la barra de tareas de Windows» en Configuración de Loom → Sistema, o arrancar con `--keep-taskbar` |
| Recuperar la barra de tareas si alguna vez no vuelve | `loom-shell --restore-taskbar` |

Mientras Loom corre, **la barra de tareas de Windows se oculta** y el dock la reemplaza. Al salir (o si
Loom se cae, o en el siguiente arranque) se restaura tal como estaba: fijada o con ocultar automático.
Si Windows o el usuario le quitan el «ocultar automáticamente» mientras Loom corre (por ejemplo, al
iniciar sesión), Loom lo vuelve a poner en unos segundos, y recuerda que al salir debe quedar fijada.
Con varios monitores solo se oculta la barra del principal; las demás quedan con ocultar automático. Los iconos de la bandeja del
sistema pasan a la [bandeja de Loom](#bandeja-del-sistema), en la barra.

### Perfiles: guardar y compartir tu estilo

Configuración de Loom → Estilo → **Perfiles**:
- **Exportar mi estilo…** guarda en un archivo `.loomprofile` todo tu estilo: colores, tema, barra,
  dock, relojes, efectos y los widgets del escritorio con sus posiciones.
- **Importar un estilo…** carga uno. Las posiciones de los widgets se adaptan a tu pantalla.

Un perfil nunca incluye:
- tus carpetas ni archivos (fondos, sonidos, fotos);
- las actualizaciones ni la escala de la interfaz;
- las opciones que cambian Windows: Inicio, Alt+Tab, atajos, barra de tareas, notificaciones.

Antes de importar, Loom guarda tu estilo actual como «Mi estilo anterior» en
`%LOCALAPPDATA%\LoomDesktop\profiles`: para volver, impórtalo.

### Forma de los iconos del dock

Configuración de Loom → Dock → **Forma de los iconos**: original, círculo, squircle o cuadrado
redondeado. Cada icono va sobre una placa de esa forma: del color del tema en Material 3 Expressive y
blanca en macOS / iOS Glass, como en Big Sur.

### Asistente de bienvenida

La primera vez que se abre Loom aparece un asistente:

1. **Elige tu estilo.** Cada uno se aplica al momento, así que se ve detrás de la ventana:
   - **Material 3 Expressive:** como illogical-impulse; barra sólida arriba y dock abajo.
   - **macOS / iOS Glass:** barra y dock esmerilados, y zoom en el dock.
   - **Windows Glass:** el dock arriba y la barra con la música, el reloj y la bandeja abajo, donde
     estaba la barra de tareas, todo en cristal.
   - **Minimalista:** solo una barra flotante.
2. **Tema y colores:** oscuro o claro; colores del fondo de pantalla o uno fijo.
3. **Extras:**
   - reloj HyperOS con profundidad;
   - el Inicio de Loom en la tecla Windows;
   - ocultar la barra de tareas de Windows;
   - notificaciones de Loom;
   - animaciones de ventanas.
4. **Listo.**

«Saltar, dejar el mío» deja todo como estaba. Se puede volver a abrir en Configuración de Loom →
Estilo → «Abrir el asistente de bienvenida», o con `loom-shell --welcome`. Las actualizaciones no lo
muestran.

**Llevarlo a otra PC:** basta la carpeta `out\LoomDesktop` (o su `.zip`): `loom-shell.exe`,
`loom-host.exe` y `assets\fonts`, siempre juntos. No necesita instalar nada (el runtime de C++ va
dentro). La primera vez arranca con los colores del fondo de pantalla, un reloj en el escritorio y sin
tema de temporada. Windows SmartScreen puede avisar porque no está firmado.

## Atajos de teclado

| Atajo | Qué hace |
| --- | --- |
| `Alt+Espacio` | Abre/cierra el buscador (lanzador de apps, calculadora, comandos) |
| `Win+Alt+A` | Abre/cierra la barra izquierda (IA y boorus) — en ii es `Super+A` |
| `Win+Alt+N` | Abre/cierra la barra derecha (ajustes rápidos) — en ii es `Super+N` |
| `Win+Alt+I` | Abre/cierra la Configuración de Loom (como `Win+I` abre la de Windows) |
| `Ctrl+Win+Shift+D` | Cambia entre modo oscuro y claro (el mismo atajo que ii) |
| `Win` o `Ctrl+Esc` | Abre/cierra el [Inicio de Loom](#inicio-de-loom) (el de Windows queda bloqueado mientras Loom corre) |
| `Win+Q` o `Win+S` | Abre el buscador de Loom en lugar de la búsqueda de Windows |
| `Win+A` o `Win+N` | Abre el panel derecho de Loom (ajustes rápidos y notificaciones) en lugar de los de Windows |
| `Win+W` | Abre el tablero de Loom (clima, calendario, música) en lugar de los Widgets de Windows |
| `Win+C` | Abre el panel de IA de Loom en lugar de Copilot |
| `Win+V` | Abre el historial del portapapeles de Loom: al elegir una entrada (clic o su número 1–9) se pega en la app en la que estabas, como en Windows |
| `Win+R` | Abre el buscador de Loom listo para ejecutar un comando (`$`), en lugar del cuadro Ejecutar |
| `Win+X` | Abre el menú de enlaces rápidos de Loom (Administrador de tareas, Terminal, Administrador de dispositivos, energía, Configuración…) en lugar del de Windows. Cada fila tiene su letra |
| `Win+tecla` | Los demás atajos de Windows (`Win+E`, `Win+D`, `Win+L`, `Win+V`...) siguen funcionando igual |
| `Escape` o `Alt+F4` | Cierra el panel abierto (buscador, barras laterales, configuración) |
| `Ctrl+O` | Barra izquierda: ensanchar / estrechar |
| `Ctrl+RePág` / `Ctrl+AvPág` | Barra izquierda y Configuración: cambiar de pestaña o página |
| `Ctrl+Alt+Shift+Q` | Salir de Loom |

> `Win+Q`, `Win+S`, `Win+A`, `Win+N`, `Win+W`, `Win+C`, `Win+R`, `Win+X` y `Win+V` abren Loom solo mientras se usa el Inicio de Loom
> (Configuración de Loom → Sistema). La opción «Los paneles de Windows abren los de Loom» los devuelve a
> Windows sin tocar lo demás. Al salir de Loom, todos vuelven a abrir lo de Windows.

> `Alt+Espacio` sustituye, mientras Loom corre, al menú de sistema de la ventana (Restaurar, Mover,
> Cerrar...) que Windows abre con ese atajo. Si otra app ya lo usa (por ejemplo PowerToys Run), Loom no
> se lo quita: lo anota en el registro y el buscador se abre desde el botón de apps del dock.

Los atajos de Loom funcionan sobre cualquier app. Mientras una app o un juego está en **pantalla
completa** (exclusiva o en ventana sin bordes) se pausan y esas teclas le llegan a la app; vuelven solos
al salir de ella. `Ctrl+Alt+Shift+Q` (salir) sigue activo siempre. Windows conserva sus atajos con `Win`
(`Win+A`, `Win+N`...), por eso los de Loom añaden `Alt`. Si otra app ya usa alguno, aparece como «Lo
usa otra app» en Configuración de Loom → Sistema → Atajos de teclado.

## Inicio de Loom

Mientras Loom corre, la tecla Windows, `Ctrl+Esc` y el botón de inicio del dock abren el Inicio de
Loom en lugar del de Windows. Al
cerrar Loom (o si falla) el de Windows vuelve solo. Se desactiva en Configuración de Loom → Sistema →
«Usar el Inicio de Loom en lugar del de Windows», al momento y sin reiniciar.

El panel se abre centrado sobre el dock. Puedes escribir en cuanto aparece.

- **Buscar** filtra aplicaciones, documentos recientes, carpetas y ajustes. Por ejemplo, «audio»
  lleva a Sonido y «imagenes» encuentra Imágenes. Al final de la lista puedes continuar en el
  [buscador](#buscador-altespacio). Los prefijos de calculadora, comandos, web, aplicaciones y
  acciones (`=`, `$`, `?`, `>`, `/`) abren ese buscador directamente.
- **Anclados** admite hasta 24 apps. Haz clic derecho en una app para anclarla, quitarla o, si es
  un programa de escritorio, ejecutarla como administrador.
- **Archivos** reúne ocho ubicaciones y hasta doce documentos y archivos multimedia locales
  recientes. Si has desactivado el historial de documentos en Windows, solo verás las ubicaciones.
- **Sistema** incluye 22 accesos directos: ajustes de Loom, información del sistema, pantalla,
  audio, dispositivos, impresoras, red, personalización, aplicaciones instaladas y de inicio,
  almacenamiento, batería, cuentas, fecha y hora, idioma, accesibilidad, privacidad, Seguridad de
  Windows, actualizaciones, Administrador de tareas, Administrador de dispositivos y Panel de
  control. Al elegir una opción se abre la herramienta correspondiente.
- **Todas las apps** agrupa las aplicaciones por letra. Usa la rueda para desplazarte.
- En la parte inferior están tu nombre, los ajustes de Loom, el Explorador, los ajustes de Windows
  y el menú de energía.
- Usa `Tab` o `Mayús+Tab` para cambiar de sección, las flechas para seleccionar y `Enter` para
  abrir. `Esc` cierra el menú contextual o vuelve a los anclados. Desde allí cierra Inicio.

El reemplazo depende de que Loom esté activo y Windows entregue las teclas. En un escritorio seguro
o con algunas ventanas elevadas puede intervenir la interfaz de Windows. Al cerrar Loom, Windows
recupera la tecla.

## Barra superior

| Zona | Clic izquierdo | Otros |
| --- | --- | --- |
| Lado izquierdo (ventana activa) | Barra lateral izquierda (IA y anime) | Rueda: brillo |
| Recursos / música | Pausa o reanuda | Clic derecho o botón «adelante»: siguiente; botón «atrás»: anterior |
| Escritorios (puntos) | Cambia al escritorio virtual | Rueda: escritorio anterior/siguiente; clic derecho: Vista de tareas |
| Botones de utilidad | Recorte de pantalla / modo claro-oscuro | |
| Reloj | Barra lateral derecha | |
| Bandeja del sistema (iconos de apps en segundo plano) | Lo que haga la app (abrir su ventana o panel) | Clic derecho: menú de la app; doble clic: lo mismo que en Windows; al pasar el ratón: su descripción |
| Flecha `⌄` de la bandeja | Muestra los iconos que no caben | |
| Lado derecho (sonido, Wi-Fi, batería) | Barra lateral derecha | Rueda: volumen |

Al cambiar el volumen o el brillo con la rueda aparece bajo la barra el indicador de ii (OSD) durante
un segundo. Con las teclas de volumen del teclado aparece el de Windows, como siempre.

### Bandeja del sistema

Como en ii, los iconos de las apps que corren en segundo plano (PowerToys, Discord, Seguridad de
Windows...) aparecen en la barra, a la izquierda del sonido y el Wi-Fi, separados por un «•». Por
defecto se ven en gris, como en ii; se pueden ver a color en **Configuración de Loom → Barra**. Los que
no caben pasan a un desplegable que se abre con la flecha.

Se ordenan arrastrando, como en Windows 11:

- **Reordenar:** arrastra un icono a otra posición de la barra (o del desplegable).
- **Esconder un icono:** arrástralo hasta la flecha `⌄`; el desplegable se abre y lo sueltas dentro.
  Mientras arrastras, la flecha aparece aunque el desplegable esté vacío.
- **Sacarlo a la barra:** abre el desplegable y arrastra el icono a la barra.
- Loom recuerda el sitio de cada app aunque la cierres (`tray-pins.tsv`). Las apps nuevas van a la
  barra; si no caben, las últimas pasan al desplegable.

- La bandeja de Windows sigue completa por detrás: al cerrar Loom (o si fallara), todos los iconos
  siguen en la barra de tareas de Windows.
- Los iconos de volumen, red y batería de Windows no se repiten: Loom ya los muestra a la derecha.
- Algunas apps abren su menú o panel donde estaría la barra de tareas de Windows (abajo a la derecha),
  porque así se lo dice Windows.

El color de todo Loom sale del fondo de pantalla (o de un color fijo) y cambia con animación; se elige
en [Configuración de Loom](#configuración-de-loom).

## Dock

- Muestra las apps fijadas y las abiertas, agrupadas como las agrupa la barra de tareas.
- Las apps fijadas vienen de la barra de tareas de Windows la primera vez; después se guardan en
  `dock-pins.tsv`.
- Aparece al pasar el ratón por el borde inferior o con el escritorio vacío; el botón del alfiler lo
  deja fijo (reserva su espacio en pantalla).
- Clic: abrir o enfocar la app. Clic central: nueva ventana. Clic derecho: fijar o quitar.
- Al pasar sobre una app abierta se ven miniaturas en vivo de sus ventanas (con botón de cerrar).
- El botón de inicio va a la izquierda, como en Windows (se puede pasar a la derecha en
  **Configuración de Loom → Dock → Botón de inicio a la izquierda**). Al pulsar la tecla Windows, el
  dock aparece junto con el Inicio.
- El botón de inicio (cuadrícula) abre el [Inicio de Loom](#inicio-de-loom); otro clic lo cierra. Su
  icono se cambia en **Configuración de
  Loom → Dock → Botón de inicio**: el de ii, logos de Windows, macOS, Linux, ChromeOS, Android, Ubuntu,
  Arch, Fedora, Debian o Mint, o símbolos como cuadrícula, destello, cohete, casa, huella, corazón o
  estrella.
- Se aparta solo cuando hay una app a pantalla completa y **mientras el Inicio, la búsqueda o el
  centro de notificaciones de Windows están abiertos** (Windows los dibuja justo donde está el dock).
- **Ampliación como en macOS:** al pasar el ratón, el icono de debajo crece y los vecinos un poco
  menos. Se apaga en **Configuración de Loom → Dock → Ampliar al pasar el ratón**.
- **Tamaño:** de 70 % a 150 % en **Configuración de Loom → Dock → Tamaño del dock**.
- Todos los iconos se ven del mismo tamaño: a los que traen mucho borde transparente se les recorta, y
  las apps antiguas sin icono grande usan su versión de 48 px en vez de una miniatura enmarcada.
- **Fijo y paneles:** con el dock fijo, los paneles laterales bajan hasta el borde de la pantalla
  cuando no tapan el dock. Si son tan anchos que lo pisarían, se quedan a la altura normal.

## Buscador (`Alt+Espacio`)

Escribe y pulsa `Enter` para ejecutar el resultado marcado; `↑`/`↓` cambian la selección, `Tab`
completa con el nombre de la primera app y `Escape` cierra.

Sin prefijo busca en todo a la vez: apps, calculadora, comando y búsqueda web. Con prefijo (los
mismos que ii) busca solo en una cosa:

| Prefijo | Busca | Ejemplo |
| --- | --- | --- |
| *(ninguno)* | Todo | `code`, `2+2` |
| `>` | Solo apps | `>vsc` |
| `=` | Calculadora | `=sqrt(2)*10` |
| `$` | Ejecutar un comando, como `Win+R` | `$cmd /k ipconfig` |
| `?` | Buscar en la web (Google, en tu navegador) | `?clima lima` |
| `/` | Acciones de Loom | `/dark`, `/todo` |

- **Apps:** las mismas que «Todas las apps» de Inicio. Coincide por inicio del nombre, por palabra,
  por texto contenido o por iniciales (`vsc` → *Visual Studio Code*); no distingue tildes
  (`camara` → *Cámara*). Las apps que más abres suben en la lista.
- **Calculadora:** `+ - * / % ^`, paréntesis, `2(3+4)`, `2pi`, `50%`, `sqrt`, `sin`, `cos`, `tan`,
  `log`, `ln`, `exp`, `abs`, `round`... Acepta `x`/`×`/`÷` y coma decimal (`1,5*2`). `Enter` copia el
  resultado.
- **Acciones:** `/dark` (`/oscuro`), `/light` (`/claro`), `/wallpaper` (`/fondo`), `/personalize`
  (`/personalizar`, abre la Configuración de Loom), `/settings` (`/ajustes`, la de Windows), `/todo`
  (`/tareas`, abre la lista de tareas), `/lock` (`/bloquear`).

## Barra lateral izquierda (IA y anime)

Se abre con clic en el lado izquierdo de la barra. Se cierra con `Escape` o al hacer clic fuera.

**Inteligencia (Gemini):**

| Comando | Qué hace |
| --- | --- |
| `/key TU_CLAVE` | Guarda la clave de la API de Google (cifrada con DPAPI, solo tu usuario puede leerla) |
| `/model` | Lista los modelos; `/model NOMBRE` elige uno |
| `/temp 0.7` | Temperatura de las respuestas |
| `/prompt TEXTO` | Instrucción de sistema |
| `/clear` | Borra la conversación |

Las respuestas llegan en vivo y se muestran con Markdown (código, listas, enlaces).

**Anime y fondos:** busca imágenes por etiquetas. Cambia de sitio con `/mode` o con el chip del sitio
debajo del cuadro de texto.

| Sitio | Qué tiene | Clave |
| --- | --- | --- |
| yande.re, Konachan, Danbooru, Safebooru | Ilustración anime | No |
| Gelbooru | Ilustración anime | Sí (gratis, en tu cuenta → Options) |
| Wallhaven | Fondos de pantalla de todo tipo | Opcional (solo para su contenido +18) |
| Unsplash | Fotografía libre | Sí (gratis, unsplash.com/oauth/applications) |
| Pexels | Fotografía libre | Sí (gratis, pexels.com/api) |

- Sin etiquetas, Wallhaven muestra lo más popular.
- Si un sitio pide clave, el panel dice dónde sacarla. Escribe `/key TU_CLAVE` (Gelbooru:
  `/key TU_CLAVE TU_ID`); `/key clear` la borra. Se guarda cifrada con DPAPI, una por sitio.
- **Apto / NSFW:** por defecto solo se piden imágenes aptas. El chip «Apto» (o `/nsfw on`, `/nsfw off`)
  activa el contenido para adultos en los sitios que lo tienen. Unsplash, Pexels y Safebooru no tienen.
- **Poner de fondo:** al pasar el ratón sobre una imagen aparece un botón que la descarga en
  `wallpapers\` y la pone de fondo de pantalla. Loom saca los colores del fondo nuevo, como siempre.

## Barra lateral derecha (ajustes rápidos)

Se abre con clic en el reloj o en el lado derecho de la barra. Sustituye a los paneles de Wi-Fi y
sonido de Windows, que con la barra de tareas oculta se quedaban abiertos sin poder cerrarse.

- **Arriba:** tiempo encendido; Configuración (clic: la de Loom; clic derecho: la de Windows),
  Bloquear y Energía (Suspender, Reiniciar, Apagar, Salir de la sesión).
- **Deslizadores (compactos):** volumen, brillo (pantalla del portátil por WMI, monitores externos por
  DDC/CI) y micrófono. Arrastrar o usar la rueda. Como en Pixel, el volumen es uno solo: la flecha a su
  derecha despliega debajo el volumen de cada app (con su icono, silencio y deslizador). El botón de
  **menú (☰)** al final de la primera fila **pliega los deslizadores en uno solo** (los otros se esconden
  debajo con animación) y los vuelve a desplegar; Loom recuerda la elección.
- **Botones rápidos (estilo Android):** Wi-Fi, Bluetooth, sonido, micrófono, mantener activo (impide
  que la pantalla se apague mientras Loom corre), modo oscuro y captura (recortar un área). Como en
  Android, se muestran **en páginas de dos filas**: si hay más botones, aparecen unos **puntos** debajo
  (el de la página actual se alarga). Cambia de página **arrastrando de lado**, con la **rueda** sobre los
  botones o con clic en un punto. Con el lápiz se ven todos a la vez para ordenarlos. Con el lápiz se
  pueden añadir dos herramientas más:
  - **Selector de color:** aparece una lupa que sigue al ratón; clic copia el color como `#RRGGBB`.
    `Esc` o clic derecho cancelan.
  - **Portapapeles:** abre el historial del portapapeles de Windows (lo mismo que Win+V).

  En Wi-Fi y
  Bluetooth, clic enciende o apaga; **clic derecho** o la flecha `>` abre su lista dentro del panel:
  - **Wi-Fi:** redes cercanas (se vuelven a buscar cada 10 s). Clic en una abierta o guardada conecta;
    en una segura nueva pide la contraseña (`Enter` o «Conectar»; si es incorrecta, no se guarda). En
    la conectada o en una guardada: Desconectar/Conectar y Olvidar. Las redes de empresa (802.1X)
    abren la página de Windows, que es la única que sabe iniciar sesión en ellas.
  - **Bluetooth:** dispositivos vinculados y cuál está conectado. Los de audio (auriculares,
    altavoces) se conectan y desconectan desde ahí, igual que en los ajustes rápidos de Windows.
    Vincular uno nuevo abre la página de Windows.
- **Lápiz (editar):** como en Android. Arrastra los botones para ordenarlos, tócalos para alternar
  entre grande y pequeño, quítalos con `−` y añade los que falten desde «Añadir botones». Ahí mismo se
  elige el **sticker del panel**: un GIF animado que acompaña el hueco de las notificaciones
  (Elegir GIF… / Quitar; la galería de chibis está en Configuración de Loom → Extras). `Esc` sale del modo de edición, luego de una lista y luego del panel.
- **Notificaciones:** las notificaciones recientes de Windows (app, título y texto). Como en Pixel,
  **arrastra una tarjeta hacia un lado para descartarla** (si la sueltas antes de un tercio del ancho,
  vuelve a su sitio); al pasar el ratón también aparece una `×`. Las demás suben a ocupar el hueco.
  **Limpiar** las barre todas. La lista se desplaza con la rueda si no cabe. Las descartadas siguen en
  Windows; Loom solo deja de mostrarlas (se recuerda entre reinicios).
- **Abajo:** calendario (flechas para cambiar de mes, clic en el título para volver a hoy) y lista
  de tareas (escribe y `Enter`; casilla para completar; papelera para borrar).

**Deslizadores en los bordes** (como en Caelestia): lleva el ratón a la mitad del borde derecho para
el **volumen**, o a la del izquierdo para el **brillo**. Arrastra hacia arriba o abajo, o usa la
rueda; clic en el icono de volumen lo silencia. Si tu pantalla no deja cambiar el brillo, el borde
izquierdo no muestra nada. Se va sola al apartar el
ratón. Se desactiva en Configuración de Loom → Barra → Bordes de la pantalla, y se aparta con las apps
a pantalla completa.

Si la pantalla es baja, el calendario se pliega a una fila («fecha • N tareas»); si lo despliegas
igualmente, la columna se desplaza con la rueda. Nada se superpone.

## Widgets de escritorio

Viven sobre el fondo de pantalla, debajo de todas las ventanas (como los iconos del escritorio). Para
añadirlos, moverlos o quitarlos: **clic derecho en el escritorio → Personalizar Loom**. Se abre el editor
abajo y los widgets flotan encima de todo mientras tanto:

- **Añadir:** Reloj, Foto, CPU y RAM, Música, Clima, Calendario, Perfil y Pomodoro (botones del
  editor).
- **Mover:** arrástralos; se alinean a una rejilla de 8 px.
- **Tamaño:** arrastra el asa de la esquina inferior derecha para agrandarlos o achicarlos, como una
  ventana (del 60 % al 200 %).
- **Estilo:** el botón de paleta de cada widget cambia su estilo.
  - Reloj: digital grande, apilado (horas sobre minutos, como en Pixel), «cookie» de ii (con el
    segundero como un punto que gira), analógico minimalista, 6 estilos de crDroid y 3 estilos
    **HyperOS** gigantes (ver abajo). Usa el formato de 12/24 h de la barra.
  - Foto: cuadrada, redonda o apaisada. El botón de imagen elige otra foto; los GIF se animan.
  - CPU y RAM: anillos o barras (CPU, memoria y archivo de paginación).
  - Música: tarjeta horizontal, cuadrada (con la portada difuminada de fondo) o redonda (portada en
    círculo dentro de un anillo de progreso ondulado). Título, artista, progreso y controles.
  - Clima: al añadirlo pide la ciudad. Compacto (temperatura, estado, sensación, máxima y mínima),
    cielo (el sol o la luna en su arco según la hora, y 5 días) o grande (humedad, viento y 4 días).
    Se actualiza cada 30 minutos. Datos de
    [Open-Meteo](https://open-meteo.com) (gratis, sin cuenta); solo se envían el nombre de la ciudad, al
    buscarla, y luego sus coordenadas.
  - Calendario: el mes, con hoy marcado y la semana actual resaltada. Flechas para cambiar de mes;
    clic en el nombre del mes para volver a hoy.
  - Perfil: la foto de tu cuenta de Windows, tu nombre, `usuario@equipo`, un saludo y el tiempo
    encendido; el estilo grande usa tu fondo de pantalla de banner. La foto se cambia en Configuración
    de Windows → Cuentas → Tu información, y el widget la recoge en menos de un minuto.
  - Pomodoro: 25 min de trabajo y 5 de descanso. EMPEZAR/PAUSAR, −1m y +1m, reiniciar. «Auto» empieza
    la siguiente fase sola; «Pausar música» pausa lo que suena en los descansos. Suena un tono al
    terminar cada fase.
- **Quitar:** la `×` roja.
- **Listo**, `Enter` o `Esc` cierran el editor y los widgets vuelven al escritorio.

### Reloj con profundidad (estilo HyperOS)

El reloj queda *dentro* del fondo de pantalla: lo que está cerca (montañas, árboles, personas, animales)
tapa parte de los números, como en la pantalla de bloqueo de los Xiaomi. La fecha siempre queda encima.

- **Configuración de Loom → Extras → Reloj con profundidad:**
  - **Añadir reloj HyperOS:** crea el reloj gigante y lo coloca solo donde el paisaje lo tapa un poco
    y la parte de arriba queda en el cielo.
  - **Colocar el reloj en el cielo:** recoloca tu reloj (el más grande) con el mismo criterio.
  - **Cuánto puede tapar:** poco (15 %), equilibrado (30 %) o mucho (50 %).
  - **Descargar la IA de profundidad (27 MB):** sin ella, Loom detecta el cielo y tapa con lo que hay
    debajo (va bien con montañas y paisajes). Con ella también entiende personas, animales y objetos.
    La IA corre en tu equipo (GPU o CPU); no envía nada. Se descarga una vez de Hugging Face y se
    comprueba su SHA-256.
- **Estilos HyperOS** (botón de paleta del reloj): gigante (hora condensada, pastilla del día, número
  y mes), apilado (horas rellenas sobre minutos con contorno) y contorno.
- **Paralaje 3D:** mientras miras el escritorio, el reloj se mueve un poco al contrario del ratón y el
  paisaje de delante se queda quieto, como en los fondos 3D de HyperOS. Se apaga en Extras.
- **Colores del reloj HyperOS:** dos tonos del tema, blanco o el color de acento.
- **Números del reloj HyperOS:**
  - condensados (HyperOS), finos (iOS) o redondos (One UI);
  - Google Sans (Pixel), puntos (como Nothing OS), con serifa, futuristas, artísticos o grotescos.
- El efecto se aplica a los relojes sin tarjeta (digital, apilado y HyperOS). Al cambiar el fondo se
  recalcula solo (unos segundos la primera vez; luego queda en caché).
- **Límites:** no funciona con fondos animados (Wallpaper Engine) ni en un segundo monitor (usa el
  principal). En fondos sin cielo (una cascada de cerca) puede no encontrar sitio: «Colocar el reloj
  en el cielo» no lo mueve.

**Letras:** en Configuración de Loom → Barra → Música, «Letras sincronizadas» hace que el widget de
música muestre la línea que suena y la siguiente. Está desactivado por defecto porque envía el título,
el artista, el álbum y la duración de la canción a [lrclib.net](https://lrclib.net) (gratis, sin
cuenta).

La opción del menú del escritorio solo existe mientras Loom corre (se quita al salir). En el menú nuevo
de Windows 11 aparece bajo «Mostrar más opciones».

## Configuración de Loom

Solo personaliza Loom; lo de Windows sigue en la Configuración de Windows. Se abre con el engranaje de
la barra derecha o con `/personalizar` en el buscador. Cada cambio se aplica al momento y se guarda.
La ventana se mueve arrastrando su cabecera.

| Página | Opciones |
| --- | --- |
| Estilo | Modo oscuro/claro; color del fondo de pantalla o uno de 12 colores fijos; esquema de colores de Material (Expresivo, Tonal, Vibrante, Neutro, Contenido, Fidelidad, Macedonia, Monocromo, Arcoíris); contraste (estándar, medio, alto); **tamaño de Loom** (80 % a 150 %, sobre el escalado de Windows; Loom se reinicia y vuelve a abrir esta ventana); vista previa de la paleta |
| Barra | Reloj de 24 h o de 12 h; esquinas de pantalla redondeadas; botones de utilidad junto al reloj; bandeja del sistema de Loom y sus iconos en gris o a color; deslizadores en los bordes; ancho de los paneles izquierdo y derecho (80 % a 130 %); letras sincronizadas en el widget de música |
| Dock | Mostrar el dock; iconos monocromos (como ii) o a color; dock fijado; botón de inicio a la izquierda; ampliar al pasar el ratón; tamaño del dock (70 % a 150 %); icono del botón de inicio |
| Extras | **Efectos de ventanas** (Android, macOS o ninguno) y cuándo se usan: **al abrir y cerrar apps**, **al minimizar y restaurar**, **al ampliar** (cada uno se puede apagar; las pestañas nuevas del navegador, los menús y las ventanas emergentes nunca se animan). Para excluir apps concretas, escribe sus `.exe` en `"fxExclude"` de `settings.json` (p. ej. `"brave.exe, juego.exe"`); sticker del panel derecho (galería de chibis: Padoru, Bad Apple!!, Reimu, Cirno, Remilia, Miku… o tu propio GIF); sonido de las notificaciones de Windows (tonos propios de Loom, tu WAV o el de Windows); **tema de temporada** (Automático, Navidad, Ninguno); **nieve sobre las ventanas**; acceso al editor de widgets |

**Tema de Navidad:** gorritos de Papá Noel en el botón de inicio del dock, en el botón izquierdo de la
barra, en el avatar del Inicio y en el widget de perfil, y lucecitas de colores sobre el dock. En
«Automático» sale del 1 de diciembre al 6 de enero. En una instalación nueva viene en «Ninguno».

**Nieve (easter egg):** caen copos sobre el escritorio y se amontonan en el borde de arriba de las
ventanas y sobre el dock. Si mueves o cierras la ventana, su nieve se cae. Los montones se derriten poco
a poco. También se activa y se apaga con `/nieve` en el buscador. Se pausa con las apps a pantalla
completa y gasta unos 7 % de un núcleo mientras nieva.
| Sistema | Ocultar la barra de tareas de Windows (se aplica al momento; con la barra de Windows visible, la píldora de la esquina se oculta para no tapar su reloj); usar el Inicio de Loom en lugar del de Windows; abrir el buscador con Alt+Espacio; lista de atajos de teclado y si alguno lo usa otra app; accesos a la Configuración de Windows, al fondo, a los colores y a la carpeta de datos |
| Actualizar | Estado de las actualizaciones (al día, descargando con barra de progreso, lista para instalar, error), botones **Buscar actualizaciones**, **Descargar e instalar**, **Reiniciar y actualizar ahora**, **Ver novedades** y **Omitir esta versión**, las novedades de la versión nueva y las preferencias: **Actualizar automáticamente**, **Instalar sola** y **Versiones beta**. Ver [Actualizaciones automáticas](#actualizaciones-automáticas) |
| Acerca de | Versión, créditos y enlaces a esta guía y a la bitácora |

## Actualizaciones automáticas

Las preferencias de actualizaciones, la versión omitida y los filtros de efectos se guardan
al cambiar la configuración. Si una compilación anterior perdió esos valores, revisa las opciones
en **Actualizar** y en **Efectos**. Puedes usar el Inicio de Windows y el selector Alt+Tab
de Loom de forma independiente.

Desde la **v1.7.0** Loom se actualiza solo; no hace falta volver a GitHub a descargar cada versión.
(La v1.6.1 y anteriores no traían el actualizador: desde ellas hay que instalar la 1.7.0 a mano una vez.)

1. **Busca** versiones nuevas 40 s después de arrancar y luego cada 4 horas (también con el botón
   **Buscar actualizaciones** en Configuración de Loom → Actualizar). Solo consulta la página de versiones
   publicadas de `TheCarlosS5/LoomDesktop` en GitHub; no envía nada tuyo.
2. **Descarga** en segundo plano el paquete adecuado: el instalador si Loom está instalado, o el `.zip`
   si es la copia portable. Lo guarda en `%LOCALAPPDATA%\LoomDesktop\updates\` y lo **compara con el
   SHA-256** publicado en GitHub (y con `SHA256SUMS.txt`). Si no coincide, o la versión no trae suma,
   se descarta y no se instala nada. Solo se aceptan descargas del propio repositorio.
3. **Avisa** con una notificación de Loom («Versión X lista para instalar»). Al tocarla se abre la página
   Actualizar.
4. **Instala**:
   - con **Reiniciar y actualizar ahora**, al momento;
   - con **Instalar sola** activado (por defecto), al **siguiente inicio de Loom**, o tras **20 minutos
     sin usar el PC**, nunca durante un juego, una app a pantalla completa ni mientras suena música.

   Loom se cierra, `loom-host` aplica la actualización y Loom vuelve a abrirse solo. En la copia
   **instalada**, el instalador nuevo corre en silencio y solo para tu usuario (sin pedir
   administrador). En la **portable**, Loom cambia sus archivos de sitio, guarda los viejos como `*.old`
   hasta el siguiente arranque y vuelve atrás si algo falla. **Se conservan siempre** tus ajustes,
   widgets, apps fijadas, tareas y fondos (viven en `%LOCALAPPDATA%\LoomDesktop`, fuera de la carpeta del
   programa).
5. Al volver, una notificación confirma «Loom se actualizó a la versión X» (o explica qué falló).

**Red de seguridad:** si Loom se cerrara con error tres veces seguidas en un minuto, `loom-host` busca
por sí mismo una versión más nueva y la instala (si «Actualizar automáticamente» está activado), así
que un fallo grave se arregla con la siguiente versión publicada sin que tengas que hacer nada. Cada
versión se intenta como mucho tres veces.

**Versiones beta:** con el interruptor activado también se reciben las versiones de prueba
(pre-releases). **Omitir esta versión** deja de avisar de esa versión concreta; la siguiente sí avisa.

## Archivos de Loom

Todo vive en `%LOCALAPPDATA%\LoomDesktop\`:

| Archivo | Contenido |
| --- | --- |
| `logs\` | Registro de cada sesión (útil si algo falla) |
| `settings.json` | Configuración de Loom (tema, barra, dock, sistema) |
| `dock-pins.tsv` | Apps fijadas en el dock |
| `start-pins.tsv` | Apps ancladas en el Inicio de Loom |
| `tray-pins.tsv` | Orden de los iconos de la bandeja y cuáles van en el desplegable |
| `taskbar-restore` | Estado original de la barra de tareas (existe solo mientras está oculta) |
| `secrets\*.bin` | Clave de Gemini, cifrada con DPAPI |
| `ai.json` | Modelo, temperatura e instrucción de sistema de la IA |
| `booru-provider.txt` | Último sitio de imágenes elegido |
| `booru-nsfw.txt` | `1` si el panel de imágenes muestra contenido para adultos |
| `secrets\images-*.bin` | Claves de Gelbooru, Wallhaven, Unsplash o Pexels, cifradas con DPAPI |
| `wallpapers\` | Fondos descargados con el botón «Poner de fondo» |
| `todo.json` | Lista de tareas |
| `quick-tiles.txt` | Botones rápidos del panel derecho, en orden (y si son grandes); también si los deslizadores están plegados |
| `notifications-hidden.txt` | Notificaciones descartadas en el panel derecho (Loom deja de mostrarlas) |
| `updates\` | Actualización descargada y verificada (`pending.json`, `result.json`); se vacía sola tras instalar |
| `fx-guard.txt` | Ventanas que un efecto tenía ocultas un instante; si Loom se cierra de golpe, se vuelven a mostrar al arrancar |
| `sticker.gif` | Sticker del panel derecho (copia del GIF elegido) |
| `stickers\*.gif` | Galería de stickers descargada de GIPHY y Tenor (no va en el repositorio) |
| `sounds\loom-*.wav` | Tonos de notificación generados por Loom |
| `widgets.json` | Widgets del escritorio: tipo, posición, estilo, tamaño y foto (o ciudad, o ajustes del Pomodoro) |
| `launcher-usage.tsv` | Cuántas veces abriste cada app desde el buscador (para ordenar) |

## Límites conocidos

- Un solo monitor (el principal).
- Si se **mata** Loom desde el Administrador de tareas (los dos procesos), la barra de tareas de Windows
  queda con «ocultar automáticamente» (sigue funcionando: sube al tocar el borde de abajo). Vuelve como
  estaba al abrir Loom otra vez o con el acceso **Restaurar barra de tareas** del menú Inicio.
- Bandeja: los iconos se piden a cada app al arrancar Loom (igual que cuando se reinicia el Explorador).
  Si una app no responde a ese aviso, su icono aparece la próxima vez que lo actualice; mientras tanto
  solo está en la bandeja de Windows.
- El Inicio de Windows no se puede mover ni achicar desde fuera (Windows acepta mover su ventana pero
  lo sigue dibujando en el mismo sitio); por eso Loom lo sustituye por el suyo. La búsqueda de Windows
  (`Win+S`) y el centro de notificaciones se siguen abriendo donde Windows quiere, y el dock se aparta.
- Con una ventana de administrador delante, el Inicio de Windows puede verse un instante antes de que
  Loom lo sustituya (sin probar todavía: requiere aceptar una ventana de UAC).
