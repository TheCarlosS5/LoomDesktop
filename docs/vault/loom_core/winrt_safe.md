---
tipo: modulo
capa: core
fuente: [libs/core/include/loom/core/winrt_safe.h]
aliases: [TryWinRtCall]
tags: [loom/core]
---

# winrt_safe

- **`IsNotNull`:** las proyecciones de C++/WinRT pueden devolver S_OK con un puntero nulo.
- **`TryWinRtCall`:** atrapa `hresult_error` y demás excepciones, para que un fallo de un proveedor
  del sistema no tumbe la UI.

Lo usan [[media]], [[bluetooth]] y [[radios]].
