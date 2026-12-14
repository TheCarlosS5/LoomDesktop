---
tipo: modulo
capa: tests
fuente: [tests/spring_test.cpp, tests/palette_test.cpp, tests/calc_test.cpp, tests/update_test.cpp, tests/alt_tab_hook_test.cpp, tests/alt_tab_stress.cpp, tests/settings_test.cpp, tests/services_test.cpp, tests/windows_services_smoke.cpp]
tags: [loom/build]
---

# Pruebas (CTest)

| Prueba | Qué comprueba |
| --- | --- |
| `loom_spring_test` | [[spring]] |
| `loom_palette_test` | [[palette]] |
| `loom_calc_test` | [[calc]] |
| `loom_update_test` | [[updater]]: versiones semver y pre-release, notas en texto plano |
| `loom_alt_tab_hook_test` | 1.000 sesiones de [[start_blocker]] con 32 avances por sesión, retroceso, cierre previo, confirmación y cancelación |
| loom_settings_test | Lectura y escritura de [[settings]], Unicode, JSON inválido y fallo al reemplazar archivos |
| loom_services_test | Buzón, avisos, productores concurrentes y reinicios de [[service_thread]] |

### Prueba local de servicios

Ejecuta en una sesión de Windows con el escritorio disponible.

    cmake --build --preset clang-release --target loom_windows_services_smoke
    .\build\clang-release\loom_windows_services_smoke.exe

Hace cinco ciclos de lectura y cierre de audio, multimedia, red, recursos, escritorios, ventanas,
catálogo y brillo. La prueba registra si cada servicio publicó estado. No cambia dispositivos.

### Prueba gráfica local de [[alt_tab]]

En una sesión gráfica de Windows, ejecuta estos comandos desde la raíz del repositorio.

    cmake --build --preset clang-release --target loom_alt_tab_stress
    .\build\clang-release\loom_alt_tab_stress.exe

Se crean 24 ventanas y una herramienta excluida en un escritorio Win32 privado. La prueba recorre
200 sesiones en ambos sentidos, comprueba los límites de página, la selección con el puntero,
las escalas 100 % y 250 %, el recuento de handles y la recuperación al perder la liberación de Alt.
También se comprueba la entrega de 100 tareas en orden y el descarte de 1.000 al cerrar una ventana.
Se ejecuta por separado de CTest y no envía teclas al escritorio de la persona.

**La UI se prueba en vivo:** se lanza Loom, se mueve el ratón, se hacen capturas y se compara. Ver
[[Para agentes]] para las reglas.
