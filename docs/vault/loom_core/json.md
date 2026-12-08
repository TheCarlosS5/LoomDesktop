---
tipo: modulo
capa: core
fuente: [libs/core/include/loom/core/json.h, libs/core/src/json.cpp]
aliases: [Json]
tags: [loom/core]
---

# json

JSON mínimo para las APIs web. El análisis nunca lanza excepciones: lo inválido da null, y una
clave que falta devuelve un null compartido.
- **Funciones:** `JsonQuote`, `ToUtf8` y `FromUtf8`.
- **Usado por:** [[settings]], [[booru]], [[gemini]], [[lyrics]] y [[widgets]].
