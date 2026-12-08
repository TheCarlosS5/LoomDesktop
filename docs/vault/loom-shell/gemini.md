---
tipo: modulo
capa: shell
fuente: [apps/shell/src/gemini.h, apps/shell/src/gemini.cpp]
aliases: [Gemini, GeminiClient]
tags: [loom/shell]
---

# gemini

Cliente de la API de Google Gemini: `streamGenerateContent` por SSE sobre [[http]].
- `ListModels` elige por defecto el «flash» estable más nuevo.
- **Callbacks:** siempre en el hilo de UI de la ventana dueña ([[sidebar_left]]).
- **Clave:** cifrada con DPAPI ([[secrets]]).
- **Ajustes:** modelo, temperatura y prompt de sistema en `ai.json`.
