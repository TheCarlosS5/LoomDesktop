---
tipo: concepto
tags: [loom/arquitectura, loom/m3e]
---

# Motor de ventanas

Cada cosa visible de Loom es una **ventana Win32 sin bordes** que hereda de `m3e::DCompWindow`
([[dcomp_window]]):
- `WS_EX_NOREDIRECTIONBITMAP` y un swapchain de composición con alfa premultiplicado.
- Direct2D dibuja sobre ella.

**Recursos compartidos:** un dispositivo D3D11, uno D2D y uno DComp para todo el proceso ([[gpu]]).

**Ciclo de una ventana:**
1. `Create`.
2. `Show` o `ShowActivated`.
3. `RequestFrame()` en cada cambio.
4. `OnTick(dt)` avanza los [[spring]] y devuelve si sigue animando.
5. `OnRender(ctx, w, h)` dibuja con [[painter]] en DIP.
6. `Hide()`.
7. `ReleaseGpuSurface()` libera el swapchain de los paneles cerrados.

**Entrada:** `OnPointerMove/Down/Up/Leave/Wheel` en DIP, más `OnKey` y `OnChar`.

**Opciones** (`WindowOptions`):
- `topmost`
- `no_activate`: un clic no roba el foco; es lo que usa la barra.
- `click_through`: el ratón atraviesa la ventana; es lo que usan las esquinas y la nieve.

**Foco:** `ShowActivated` recuerda la ventana que estaba delante y se la devuelve al ocultarse. No lo
hace si Loom acaba de abrir una app ([[activity]]).

**Texto:** [[type_engine]] (fuentes propias más las del sistema) y [[rich_text]] (Markdown).

**Diseño:** [[ii_theme]] (medidas de ii) y [[palette]] (colores).

Ver también: [[Trampas conocidas]]. Cambiar el tamaño de una ventana muestra un fotograma viejo.
