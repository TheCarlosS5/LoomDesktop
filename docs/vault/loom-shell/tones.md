---
tipo: modulo
capa: shell
fuente: [apps/shell/src/tones.h, apps/shell/src/tones.cpp]
aliases: [Tonos, Sonido de notificaciones]
tags: [loom/shell]
---

# tones

Tonos cortos que Loom **sintetiza** al estilo de los de un teléfono, sin copiar ninguno.
- **Archivos:** `sounds\loom-*.wav`.
- **Uso:** se pueden poner como sonido de las notificaciones de Windows (valor del registro
  `HKCU\AppEvents\Schemes\Apps\.Default\Notification.Default\.Current`). El valor original se guarda en [[settings]] para que «Windows» lo
  restaure.
- **Configuración:** Ajustes → Extras ([[settings_window]]).
