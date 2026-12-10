---
tipo: modulo
capa: tests
fuente: [tests/spring_test.cpp, tests/palette_test.cpp, tests/calc_test.cpp, tests/update_test.cpp]
tags: [loom/build]
---

# Pruebas (CTest)

| Prueba | Qué comprueba |
| --- | --- |
| `loom_spring_test` | [[spring]] |
| `loom_palette_test` | [[palette]] |
| `loom_calc_test` | [[calc]] |
| `loom_update_test` | [[updater]]: versiones semver y pre-release, notas en texto plano |

**La UI se prueba en vivo:** se lanza Loom, se mueve el ratón, se hacen capturas y se compara. Ver
[[Para agentes]] para las reglas.
