---
tipo: modulo
capa: m3e
fuente: [libs/m3e/include/loom/m3e/render/dcomp_window.h, libs/m3e/src/render/dcomp_window.cpp]
aliases: [DCompWindow]
tags: [loom/m3e]
---

# dcomp_window

`DCompWindow`: la base de todas las ventanas de Loom. Ver [[Motor de ventanas]].

**Ventana:**
- `Create(title, x, y, w, h, dpi, WindowOptions)`, con `topmost`, `no_activate` y `click_through`.
- `SetBounds` (mueve la ventana y cambia el tamaño del swapchain), `Show`, `ShowActivated`, `Hide`.
- `SetDpi`, `DpiScale`, `LogicalWidth/Height`.

**Fotogramas:**
- `RequestFrame()`; `OnTick(dt)` → bool; `OnRender(ctx, w, h)`.
- `RunMessageLoop()` (estático): duerme sin animaciones; con ellas, `DwmFlush()` en cada fotograma.

**Entrada y mensajes:**
- Ratón: `OnPointerMove/Down/Up/Leave/Wheel`.
- Teclado: `OnKey`, `OnChar`.
- `OnTimer`.
- `OnMessage(msg, wp, lp, result)` para cualquier otro mensaje.

**GPU:** `ReleaseGpuSurface()` al ocultar. Recupera la pérdida de dispositivo con `HandleDeviceLoss`.

**Foco:** devuelve el foco a la ventana anterior al ocultarse ([[activity]]).

**Escalado:** `SetUiScale/UiScale/LoomDpiForMonitor/LoomDpi` ([[Escalado de la interfaz]]).

**Cuidado:** `SetBounds` muestra un fotograma viejo hasta el siguiente dibujo ([[Trampas conocidas]]).

PostUiTask mantiene una cola por ventana. Al destruirla se liberan las tareas sin ejecutar y se rechazan envíos a esa ventana.
