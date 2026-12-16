---
tipo: indice
capa: sys
tags: [loom/sys]
---

# loom_sys: servicios de Windows

Biblioteca en `libs/sys/`. Habla con Windows (Win32, COM, WinRT, WMI, registro) y publica el estado
con [[Hilos y StateMailbox]]. Por norma, todo lo que puede bloquear corre en un [[service_thread]].

| Área | Módulos |
| --- | --- |
| Infraestructura | [[service_thread]], [[http]], [[secrets]], [[image_decode]], [[updater]] |
| Convivencia con Explorer | [[appbar]], [[taskbar]], [[start_blocker]], [[tray_host]] |
| Ventanas y apps | [[window_tracker]], [[window_utils]], [[foreground]], [[app_catalog]], [[vdesk]] |
| Hardware y estado | [[audio]], [[brightness]], [[network]], [[wifi]], [[bluetooth]], [[radios]], [[system_info]], [[power]], [[display]] |
| Multimedia y tema | [[media]], [[wallpaper]], [[wallpaper_depth]] |
