---
tipo: concepto
tags: [loom/arquitectura]
---

# Hilos y StateMailbox

- **Hilo de UI (STA):** bucle de mensajes `DCompWindow::RunMessageLoop` ([[dcomp_window]]).
  - Mientras algo se anima: pasos de `OnTick(dt)`, dibujo, `Commit()` de DComp y `DwmFlush()`.
  - Sin animaciones, duerme en `GetMessageW`.
- **Hilos de servicio (MTA):** [[service_thread]]: un hilo que espera tareas o handles (registro,
  eventos). Todo lo lento o con COM entre procesos va ahí.
- **Puente entre los dos:**
  1. El servicio escribe una instantánea en un `StateMailbox<T>` ([[event_bus]]).
  2. Avisa a la ventana dueña con `PostMessageW(kWmStateDirty)`.
  3. La UI hace `Consume()` y redibuja.
- **HTTP:** [[http]] lanza un hilo por petición y entrega el resultado al hilo de UI con un callback.
- **Ganchos de bajo nivel:** [[start_blocker]] tiene su propio hilo, para que un fotograma lento
  nunca bloquee el teclado.

**Regla:** el hilo de UI nunca bloquea. Ni WMI, ni DDC/CI, ni WinRT síncrono, ni red.
