---
tipo: modulo
capa: shell
fuente: [apps/shell/src/launcher.h, apps/shell/src/launcher.cpp]
aliases: [Buscador, Launcher, Alt+Espacio]
tags: [loom/shell]
---

# launcher: buscador

El buscador de ii («Search, calculate or run»). Se abre con Alt+Espacio ([[hotkeys]]) o escribiendo
en el [[start_menu]].

**Qué encuentra:**
- Apps de «Todas las aplicaciones» ([[app_catalog]]), ordenadas por uso (`launcher-usage.tsv`).
- La calculadora ([[calc]]).
- Comandos y búsquedas web.

**Prefijos de ii:**
| Prefijo | Busca |
| --- | --- |
| `>` | apps |
| `=` | cálculo |
| `$` | comando |
| `?` | web |
| `/` | acciones |

**Acciones `/`** (en inglés o en español):
- `dark/oscuro`, `light/claro`
- `wallpaper/fondo`
- `personalize/personalizar`: ajustes de Loom.
- `settings/ajustes`: Configuración de Windows.
- `todo/tareas`
- `lock/bloquear`
- `snow/nieve`: activa o apaga [[snow]].

Comparte el catálogo de apps con [[start_menu]].
