---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/service_thread.h, libs/sys/src/service_thread.cpp]
aliases: [ServiceThread]
tags: [loom/sys]
---

# service_thread

`ServiceThread`: un hilo COM MTA que duerme en `WaitForMultipleObjects`.
- **`Post(task)`:** ejecuta tareas en orden.
- **`Watch(handle, on_signal)`:** reacciona a handles (cambios de registro, eventos).
- **Uso:** casi todos los servicios de [[loom_sys]] viven sobre él ([[Hilos y StateMailbox]]).

Al parar se retiran los observadores y luego se ejecuta la limpieza en orden inverso. Un identificador inválido no debe impedir el cierre.
