# Qué está probado

[English](tested.md) · **Español** · [Volver al README](../README.es.md)

PS5 Control Hub se llamaba PS5 KBM Bridge hasta la v0.20; las versiones de abajo son en las que apareció cada parte.

| | Estado |
|---|---|
| Lectura USB, motor, mouse independiente de la frecuencia | Probado en consola (v0.6–v0.7.7) con RE2 Remake y RE Requiem |
| Ícono, página de ajustes en la PS5, F11 en medio del juego, botón PS con la tecla Windows | Probado en consola (v0.7.x) |
| Detección del juego por Title ID | Probado en consola (v0.7) |
| Elección automática del perfil y base de títulos (v0.8) | Pruebas en PC. **Sin probar en consola** |
| Idioma de la PS5 (v0.9) | Se lee con `sceSystemServiceParamGetInt` y queda en el log (`system language: ...`). **Sin probar en consola**; si falla, la página usa el idioma del navegador y las notificaciones salen en inglés. Se puede fijar en General |
| Teclas de los perfiles por juego | Validadas contra sus fuentes, **no probadas jugando**. Las de confianza "media" tienen partes deducidas |
| Devolver el teclado/mouse a la PS5 y retomarlos (juegos "nativos") | Devolverlo funciona. Al retomarlos una vez el mouse quedó sin responder; v0.13 espera a los drivers de la PS5, verifica el protocolo, recupera las interfaces y F8 reconecta. **Todavía no probado en consola** |
| Cambio juego ↔ menú de la PS5 según el foco (v0.11) | La función de foco se verificó con el ELF de diagnóstico en 11.60 (líneas `FOCUS` del log); el cambio automático en sí todavía no se probó en consola |
| Cualquier teclado/mouse USB, dos dispositivos separados (v0.12, v0.15) | Logitech `046d:c52b` y teclado + mouse Corsair tomados en consola por un tester (FW 5.02); con v0.14 el segundo dispositivo Corsair se ignoraba, arreglado en v0.15 (**v0.15 todavía no probado en consola**) |
| Otros firmwares | Un tester corrió Control Hub en **5.02** (dispositivos tomados, DualSense virtual creado) y el ELF de diagnóstico en **5.50**; otro lo corrió en **10.60** con un volante T300 RS en GTA VI. **14.00–14.42** soportados desde v0.29 (SDK nuevo); en la 14.40 de un tester la build de prueba v0.28 no arrancó (issue #12), la causa todavía no se sabe: `ps5-control-hub-fwprobe.elf` la revisa |
| Perfiles propios: exportar / importar / borrar (v0.12) | Pruebas en PC (motor, servidor HTTP real, página en Chromium). Guardar en `/data/ps5-control-hub/profiles/` no se probó en consola |
| Mandos de Xbox por cable (v0.14) | Pruebas en PC de la detección, el lector de Xbox 360 y la combinación; el arranque y el mapeo del Xbox One son de Ghostcontrol (confirmados por ellos en PS5). **No probado en consola con Control Hub** |
| Modos bici y avión (v0.12) | Pruebas en PC. En GTA V, el botón de disparo de los aviones y el freno de la bici no coinciden entre las fuentes (notas en `data/profiles/gta5.json`) |
| Puntería 1:1 y detección de vehículos en GTA VI (v0.16) | Gancho, código y marca de vehículo probados en GTA VI 01.002.001 por soldsawn en su fork. Nuestra versión (controles de choque, protección de juego cerrado, clases de vehículo) probada en PC contra un proceso de juego simulado. **Todavía no la probamos en consola** |
| Modo F12 sí/no, arranque en espera desde un lanzador (v0.20) | Pruebas en PC (opción, lector del aviso de arranque, página, API). El camino de borrar / volver a crear de F6 que usa es de v0.18. **Todavía no probado en consola** |
| Thrustmaster T300 RS GT / T-GT II (v0.19) | **Probado en consola** por un tester (v0.19 y v0.20.1, firmware 10.60): con un T300 RS con el interruptor de la base en PS4 (`044f:b66d`) y su DualSense apagado, la dirección y los pedales funcionan en GTA VI; el force feedback del juego no le llega. Sus comandos de giro y resorte de centrado (de hid-tmff2) todavía no están confirmados; el T-GT II por el mismo camino viene de reportes de usuarios. Los otros modos de Thrustmaster graban 30 s de reportes en el log para poder agregarlos |
| Hori Racing Wheel Apex (v0.19) | Pruebas en PC de ids y reportes (del manual de Hori). **Todavía no probado en consola** |
| Volante Logitech G29 / G923 (v0.17) | Pruebas en PC de la detección, lectura de reportes, forma de dirección/pedales y los comandos (del driver de Linux, GIMX y lib-g29). **Todavía no probado en consola**; G29 en posición PS4: los comandos de giro y resorte son la parte menos segura |
| Teclado y mouse desde una PC por la red (v0.23, opcional) | Pruebas en PC: SHA-1/handshake del WebSocket (ejemplo de la RFC 6455), lectura de frames y mensajes, punta a punta contra el servidor real. **Todavía no probado en consola** |
| Apagar el DualSense solo para un volante o mando (v0.22, opcional) | Pruebas en PC del seguimiento por el log del kernel (ignora el dispositivo virtual y los volantes, cada control como mucho una vez, no lo toca si el usuario lo vuelve a prender). **Todavía no probado en consola** |
| Mudanza de la carpeta de ajustes a `/data/ps5-control-hub` (v0.21) | Pruebas en PC: se copia una sola vez, no se pisa ni se borra nada, `launch.ini` se queda donde lo escribió el launcher. **Todavía no probado en consola** |
| Arranque automático con etaHEN | Sin probar |

**Seguridad:** la página en el puerto 8099 no tiene contraseña. Cualquiera en tu red local puede cambiar ajustes o detener Control Hub. Bien para una red de casa, no para una red pública.
