---
tipo: modulo
capa: m3e
fuente: [libs/m3e/include/loom/m3e/render/gpu.h, libs/m3e/src/render/gpu.cpp]
aliases: [GpuContext]
tags: [loom/m3e]
---

# gpu

`GpuContext`: un único D3D11, D2D y DComp por proceso, más DirectWrite.
- **Pérdida de dispositivo:** `Recreate()` y `Generation()` cuando el dispositivo se pierde. Cada
  [[dcomp_window]] lo nota y reconstruye su superficie.
- **Hilos:** solo desde el hilo de UI.
