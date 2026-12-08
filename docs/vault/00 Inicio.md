---
tipo: mapa
tags: [loom/mapa]
---

# LoomDesktop: mapa del proyecto

**LoomDesktop (Loom)** es un escritorio para **Windows 11** escrito desde cero en **C++20** con
Direct2D, DirectWrite y DirectComposition. Copia el *aspecto* de **illogical-impulse (ii)**, los
dotfiles de Hyprland de end-4 ([[Glosario]]), pero no su código: el motor es propio.

Loom **convive** con Windows en vez de reemplazarlo:
- Pone su propia barra superior, dock, paneles, Inicio, buscador y widgets de escritorio.
- Mientras corre, oculta la barra de tareas de Windows y la devuelve al salir, incluso si se cae.

Esta bóveda es un grafo para que una persona o un agente entienda el proyecto entero sin leer el
código primero. Cada nota de módulo lleva en su cabecera `fuente:` los archivos que describe.

## Empieza aquí
- [[Para agentes]]: reglas de trabajo, cómo compilar y probar, qué no hacer.
- [[Arquitectura]]: cómo encaja todo.
- [[Glosario]]: ii, M3E, DIP, AppBar, booru…
- [[Trampas conocidas]]: errores que ya costaron caro; léelo antes de tocar ventanas.

## Capas
| Capa | Qué es | Nota índice |
| --- | --- | --- |
| `loom-host.exe` | Supervisor: reinicia el shell, tecla de pánico | [[loom-host]] |
| `loom-shell.exe` | Todo lo visible | [[loom-shell]] |
| `loom_m3e` | Motor gráfico: ventanas, muelles, paleta, texto | [[loom_m3e]] |
| `loom_sys` | Servicios de Windows: audio, red, ventanas, bandeja… | [[loom_sys]] |
| `loom_core` | Registro, volcados, JSON, buzón entre hilos | [[loom_core]] |
| `third_party` | material-color-utilities, Yoga, fuentes | [[Dependencias externas]] |

## Conceptos transversales
- [[Modelo de procesos]] · [[Hilos y StateMailbox]] · [[Motor de ventanas]]
- [[Convivencia con Windows]] · [[Tema y colores]] · [[Escalado de la interfaz]]
- [[Datos del usuario]] · [[Compilar, probar y empaquetar]] · [[Privacidad y licencias]]
- [[Historia del proyecto]]

## Documentos del repositorio
- `docs/GUIA.md`: guía de uso en español; es lo que ve la persona usuaria.
- `docs/BITACORA.md`: qué se hizo, por qué y cómo se comprobó. Lo más reciente va arriba.
- `docs/ARCHITECTURE.md`: arquitectura en inglés: tablas de servicios y hoja de ruta.
