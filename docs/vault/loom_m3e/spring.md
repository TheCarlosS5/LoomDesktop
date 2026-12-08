---
tipo: modulo
capa: m3e
fuente: [libs/m3e/include/loom/m3e/motion/spring.h]
aliases: [SpringValue, muelles]
tags: [loom/m3e]
---

# spring

Muelles de M3E: `SpringSpec{stiffness, damping}` con presets `springs::kFast/Default/SlowSpatial` y
`…Effects`.
- **`SpringValue`:** `SetTarget` conserva la velocidad, así que la animación es interrumpible.
- **`Step(dt)`:** subpasos de 2 ms; devuelve si sigue animando.
- **Uso:** todas las animaciones de Loom; el `OnTick` de cada ventana los avanza.
- **Pruebas:** `spring_test` ([[Pruebas]]).
