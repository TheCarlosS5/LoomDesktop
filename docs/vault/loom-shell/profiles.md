---
tipo: modulo
capa: shell
fuente:
  - apps/shell/src/profiles.h
  - apps/shell/src/profiles.cpp
  - apps/shell/src/profile_files.h
  - apps/shell/src/profile_files.cpp
aliases: [Perfiles, .loomprofile, ExportProfile, ImportProfile]
tags: [loom/shell, loom/personalizacion]
---

# `profiles`: perfiles `.loomprofile` (#62, v1.9.0)

Toda la apariencia en un archivo para guardarla, compartirla y cargarla. Formato:

```json
{"loomProfile": 1, "name": "...", "screen": [1920, 1080], "settings": {...}, "widgets": [...]}
```

- **`profiles.*`** (sin ventanas, probado en `loom_settings_test`):
  - **`IsProfileKey(key)`:** la lista de claves privadas, que nunca salen ni entran:
    - `setupDone`, `wallpaperDir`, `gameMode`, `lyrics`;
    - `notifySound*` (es un ajuste de Windows);
    - `hideTaskbar`, `launcherHotkey`, `replaceStart`, `replaceAltTab`, `winShellKeys`,
      `notificationsEnabled`;
    - `fxExclude`, `update*`;
    - `uiScale` (depende de la pantalla y cambiarla reinicia Loom).
    - El sticker `custom` (un archivo) tampoco se exporta.
  - **`ExportProfile(settings, widgets_json, name, w, h)`:** los ajustes salen de
    `SerializeSettings` filtrados. Los widgets se exportan con la ruta vacía.
  - **`ImportProfile(text, current, w, h, out)`:**
    - recorre los ajustes actuales y, en cada clave permitida que el perfil trae, toma la del perfil;
    - lo vuelve a leer con `ParseSettings` (valida y acota);
    - escala x/y de los widgets por pantalla actual ÷ pantalla del perfil (`INT_MIN` = «sin
      colocar» se respeta);
    - rechaza lo que no tiene `loomProfile` 1..`kProfileVersion` ni `settings`.
- **`profile_files.*`:**
  - diálogos de Windows para guardar y abrir, en `%LOCALAPPDATA%\LoomDesktop\profiles`;
  - lee como máximo 1 MiB y quita el BOM si el Bloc de notas lo añadió.
- **En `main`** ([[settings_window]] `on_export_profile` / `on_import_profile`):
  1. antes de importar, guarda «Mi estilo anterior.loomprofile»;
  2. aplica con `on_change` (el mismo camino que la ventana) y luego `Sync`;
  3. cambia los widgets con `ReplaceAll` ([[widgets]]);
  4. avisa con [[osd]].
