---
tipo: modulo
capa: core
fuente: [libs/core/include/loom/core/event_bus.h]
aliases: [StateMailbox, kWmStateDirty]
tags: [loom/core]
---

# event_bus

- **`StateMailbox<T>`:** buzón de una sola plaza, seguro entre hilos. El servicio hace `Publish`; la
  UI hace `Consume`.
- **`kWmStateDirty`:** `WM_APP + 1`, el aviso al hilo de UI.

Ver [[Hilos y StateMailbox]].

Cada buzón envía un aviso por ventana hasta consumir la instantánea. La entrega y el vaciado comparten el mismo bloqueo.
