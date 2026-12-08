---
tipo: modulo
capa: sys
fuente: [libs/sys/include/loom/sys/wifi.h, libs/sys/src/wifi.cpp]
aliases: [WifiService]
tags: [loom/sys]
---

# wifi

`WifiService`: redes cercanas con la API Native Wifi.
- **Acciones:** escanear, unirse (con un perfil guardado o uno nuevo con contraseña) y desconectar.
- **Escaneo:** cada 10 s, solo mientras la lista está visible ([[sidebar_right_quick]]).
- **En pruebas no se enciende ni se apaga la radio** ([[Para agentes]]).
