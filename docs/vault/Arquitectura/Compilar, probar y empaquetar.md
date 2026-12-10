---
tipo: concepto
tags: [loom/build]
---

# Compilar, probar y empaquetar

- **CMake + Ninja**, preset `clang-release` (clang-cl), en `build/clang-release/`.
- **Objetivos:**
  - Bibliotecas `loom_core`, `loom_mcu` (MCU), `loom_m3e` y `loom_sys`.
  - Ejecutables `loom-shell` y `loom-host`.
  - Pruebas ([[Pruebas]]).
- Cada `.cpp` nuevo del shell se añade a mano a la lista de `CMakeLists.txt`.
- **CRT estático** (`CMAKE_MSVC_RUNTIME_LIBRARY MultiThreaded`): los `.exe` solo dependen de DLL de
  Windows.
- **Fuentes:** `build/.../assets/fonts` (Google Sans Flex, Material Symbols Rounded). Se cargan desde
  `assets\fonts`, junto al `.exe` ([[type_engine]]).
- **Versión única:** `project(LoomDesktop VERSION x.y.z)` genera `build/.../generated/loom_version.h`
  (plantilla `cmake/loom_version.h.in`). Lo usan el código, los `.rc` y la página Acerca de.
- **Publicar:** `tools/installer/build-release.ps1` (toma la versión de CMake y falla si el `.exe` dice
  otra). Genera instalador, `.zip` portable y `SHA256SUMS.txt`, que [[updater]] necesita.
- **CI:** `windows-2022` fijo. El STL de VS 18 de `windows-latest` exige Clang 22 (`STL1000`).
- **Paquete portátil:** `out/LoomDesktop/` y su `.zip`. Contiene:
  - Los dos `.exe` y `assets\fonts`.
  - `LICENSE`, `docs/GUIA.md` y `LEEME.txt`.
  - `out/` está en `.gitignore`.
- **Depurar:**
  - Registro en `logs\loom-shell.log` ([[log]]).
  - Volcados en `crashes\` con los PDB de Release ([[crash]]).
