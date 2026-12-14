---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/updater.h, libs/sys/src/updater.cpp, cmake/loom_version.h.in]
aliases: [Actualizador, loom::sys::update]
tags: [loom/sys, loom/updates]
---

# updater: lógica de actualizaciones

Lógica pura del actualizador automático, sin interfaz. La usan [[update_manager]] (en el shell) y
[[loom-host]] (que aplica la actualización).

- **Versión:** `loom_version.h` se genera desde `project(LoomDesktop VERSION …)` en `CMakeLists.txt`.
  `ParseVersion` y `CompareVersions` siguen semver, con pre-release (`1.8.0-beta.2 < 1.8.0`).
- **Tipo de copia:** `DetectInstallKind()` devuelve *Installer* si hay `unins*.exe` junto al `.exe`;
  si no, *Portable*.
- **Buscar:** `CheckForUpdate(beta, kind, cancel)` usa la API de GitHub (`/releases/latest`, o
  `/releases?per_page=15` con beta) por [[http]], con el agente genérico `LoomDesktop/0.1`. 404
  significa que no hay nada nuevo; 403/429 indican límite de la API.
- **Descargar:** `DownloadRelease` escribe en `%LOCALAPPDATA%\LoomDesktop\updates\<asset>.part` y
  calcula el SHA-256 (BCrypt) mientras escribe. Comprueba tamaño y hash, y solo entonces renombra.
- **Confianza:**
  - solo URLs `https://github.com/TheCarlosS5/LoomDesktop/releases/download/`;
  - el `digest` del asset y `SHA256SUMS.txt` deben coincidir si existen los dos;
  - sin suma no se instala nada.
- **Estado en disco:**
  - `updates\pending.json`: versión, tipo, archivo, sha256, versión de origen e intentos;
  - `updates\result.json`: resultado para el aviso de después.
- **Aplicar:**
  - `LaunchInstaller`: vuelve a verificar y lanza el instalador con
    `/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /SP- /NOCANCEL /LOOMUPDATE=1`, fuera del job object;
  - `ApplyPortable`: `tar -xf` en `updates\stage`, renombra cada archivo vivo a `*.old`, copia el nuevo
    y deshace todo si algo falla;
  - `CleanupAfterUpdate` borra los `*.old` y las descargas viejas.
- **Pruebas:** `tests/update_test.cpp` ([[Pruebas]]).

Ver [[Compilar, probar y empaquetar]] para las reglas de publicación que este módulo exige.

La lectura de versiones admite el formato corto 2.0 y rechaza componentes incompletos o texto sobrante.
