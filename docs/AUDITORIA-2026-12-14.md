# Auditoría de estabilidad de LoomDesktop · 14 de diciembre de 2026

**Resultado** · Compilación local sobre la rama dev, base d7babdd, versión interna 1.7.2.
Los dos procesos arrancaron con las correcciones. Se mantuvieron intactos los archivos de
configuración, widgets, accesos rápidos y anclajes. No se publicaron binarios ni se sustituyeron
los paquetes de distribución anteriores.

## Hallazgos y correcciones

| Área | Evidencia y corrección | Verificación |
| --- | --- | --- |
| Preferencias | El lector conocía 57 campos y el escritor omitía ocho. Se conservan los tres interruptores de efectos, su lista de exclusiones, consulta e instalación automáticas, betas y versión omitida. | Coinciden las 57 claves. Prueba de ida y vuelta con valores no predeterminados y caracteres Unicode. |
| Datos del usuario | La escritura truncaba el destino antes de conocer el resultado. Los archivos de texto y los anclajes del Dock pasan por un temporal del mismo directorio. | 100 reemplazos por ejecución y fallo simulado con destino bloqueado. El contenido previo se conservó. |
| Inicio, búsqueda e idioma | La recuperación de Inicio dependía de que el gancho estuviera activo incluso si solo atendía Alt+Tab. Se separaron ambos estados y se verifican los registros de los atajos secundarios. | Prueba del estado de Inicio con Alt+Tab activo. El parpadeo desde ventanas elevadas queda pendiente. |
| Selector | La versión anterior enumeraba solo 10 de 24 ventanas. La lista conserva todos los candidatos y usa hasta diez miniaturas por página. El cierre de una sesión antigua no borra la siguiente. | 24 de 24 ventanas, 200 sesiones y 4.800 pasos en la última ejecución gráfica. Se registró una miniatura en cada paso. |
| Hilos y comunicación | Publicaciones repetidas generaban avisos redundantes. El buzón sincroniza el dato con su aviso. El hilo descarta observadores inválidos y libera los registros al salir. | 50.000 publicaciones pendientes generaron un aviso. Cuatro productores, 100.000 tareas y 25 ciclos por ejecución. |
| Cierre de ventanas | Las tareas pendientes podían perder su propietario al destruirse la ventana. Ahora se liberan al cerrar. | Se descartaron 1.000 tareas de una ventana destruida y se ejecutaron 100 en orden en otra. |
| Catálogo y brillo | Si un controlador tardaba más de tres segundos, un hilo separado podía seguir accediendo al objeto destruido. Cada hilo conserva su estado y deja de publicar al cerrar. | Cinco ciclos con dispositivos reales. No se forzó el bloqueo de un controlador. |
| Multimedia y escritorios | Se añadieron comprobaciones para resultados WinRT nulos y posiciones negativas, retirada de suscripciones y liberación de recursos COM y del registro. | Cinco ciclos con estado recibido. No se inyectaron fallos de Windows. |
| Notificaciones | Se cierra la conexión parcial al fallar la apertura de la base de datos y se conservan los avisos aún sin consumir. | Revisión de código y arranque del observador. Sin enviar ni leer el contenido de notificaciones personales durante la prueba. |
| Actualizador | Aceptaba etiquetas con basura al final y comparaba identificadores numéricos muy largos con desbordamiento. Ahora valida la etiqueta completa y compara los dígitos. | Pruebas de versiones, números largos, etiquetas incompletas y notas. |
| Web | Si faltaba un adjunto, podía combinar una versión nueva con enlaces de la 1.7.1. Ahora dirige al detalle de esa publicación. | Compilación TypeScript y Vite, 14 recursos presentes y cuatro escenarios con respuestas simuladas. |
| Compilación | Yoga descargaba GoogleTest sin usarlo. Ahora se compila directamente yogacore. Dos suites usaban comprobaciones desactivadas en Release. | Se compilaron las 73 unidades C++ de apps y libs. Pasaron las pruebas en el preset y en otro directorio con /W4. Quedan advertencias de inicialización parcial y elementos sin usar. |

## Resultados medidos en esta PC

- CTest completó 20 repeticiones de siete pruebas, 140 de 140 correctas. Incluyen 20.000
  sesiones sintéticas del controlador de teclado y dos millones de tareas de servicio.
- En el último ensayo local de servicios se obtuvo estado de audio, reproducción, red, recursos,
  escritorios virtuales, ventanas del Dock, catálogo y brillo en los cinco ciclos. Los handles al
  cierre de cada ciclo fueron 543, 547, 550, 550 y 550. Un servicio que publica estado puede
  indicar que el dispositivo no está disponible.
- Antes de esta ronda, con la corrección de Alt+Tab ya activa, la barra contestó 361 de 361
  sondas en 360 segundos. La memoria privada pasó de 63,45 a 66,98 MiB, los handles de
  1.130 a 1.106 y el consumo medio fue de 1,93 % de un núcleo. Hubo compilaciones simultáneas.
- Tras instalar la nueva compilación se enviaron mensajes WM_NULL a 36 ventanas durante
  60 segundos. Hubo 3.636 respuestas y cero tiempos de espera agotados. El percentil 95
  fue de 0,079 ms y el máximo de 0,447 ms. La memoria privada pasó de 61,98 a 62,66 MiB,
  los handles de 975 a 1.131 y los objetos GDI se mantuvieron en 67. Otra lectura posterior
  dio 1.129 handles. Estos intervalos difieren en carga y duración. No demuestran una mejora
  de rendimiento ni descartan fugas lentas. WM_NULL mide respuesta del hilo, no latencia de dibujo.
- Los dos paquetes locales previos de la versión 1.7.2 coincidieron con SHA256SUMS.txt. Los
  28 elementos del ZIP pasaron la comprobación de integridad. CMake e Inno Setup coincidieron.
  Estos paquetes aún contienen el código anterior.

## Incidentes históricos y pendientes

Los dos volcados del 7 de diciembre registran accesos de lectura no válidos (0xC0000005)
en loom-shell tras iniciar la salida. El registro sitúa las excepciones 650 y 172 ms después
del mensaje de salida. Los desplazamientos fueron 0x2AB10 y 0x57390 en compilaciones distintas.
Los ejecutables archivados y los símbolos actuales no permiten resolver esas dos compilaciones.
El supervisor registró además un reinicio por fallo el 9 de diciembre. No se atribuyen estos
incidentes a los riesgos de cierre corregidos sin una traza coincidente.

Los registros históricos contienen 63 avisos de aparición breve de Inicio y cuatro de apertura
fuera del gancho. Incluyen versiones anteriores. No hay un recuento de pulsaciones que permita
calcular su frecuencia actual.

### Antes de publicar

1. Probar con teclado físico, aplicaciones elevadas, varios monitores con distinto DPI, vídeo
   a pantalla completa, cambio real de escritorio y desconexión de un monitor. Confirmar que
   Inicio y Alt+Tab respetan su ajuste y que el foco termina en la ventana elegida.
2. En una sesión desechable, comprobar suspensión y reanudación, reinicio de Explorer, caída
   del shell y restauración de la barra, instalación, actualización y reversión. No se forzaron
   esas acciones en la sesión activa.
3. Hacer una prueba de varias horas con aperturas repetidas de paneles, widgets, bandeja y Dock.
   Registrar memoria privada, GPU, GDI, USER y handles tras cada periodo de reposo.
4. Verificar interactivamente el audio y el brillo, la conexión y desconexión de dispositivos,
   la recepción de notificaciones, los servicios externos y los flujos que requieren cuentas.
   La auditoría no modificó esos dispositivos, no envió datos de prueba a usuarios y no usó
   credenciales personales.

## Repetición

Desde una consola de desarrollo x64 con clang-cl disponible, en la raíz del repositorio y con las
dependencias locales instaladas, ejecutar estos comandos.

    cmake --preset clang-release
    cmake --build --preset clang-release --target all loom_windows_services_smoke loom_alt_tab_stress
    ctest --preset clang-release --repeat until-fail:20 --timeout 30 --output-on-failure
    .\build\clang-release\loom_windows_services_smoke.exe
    .\build\clang-release\loom_alt_tab_stress.exe
    npm.cmd --prefix web run build

Las dos pruebas de escritorio son opcionales para CI. La prueba gráfica crea un escritorio
privado sin cambiar la sesión de entrada. La prueba de servicios usa los dispositivos del equipo.
