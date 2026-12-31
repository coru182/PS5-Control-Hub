# Historial de versiones

[English](CHANGELOG.md) · **Español**

## v0.29.1 (solo la prueba)

- **v0.29 funciona en firmware 14.42** (issue #10: teclado, mouse y el control virtual).
- `ps5-control-hub-fwprobe.elf` decía que faltaban todas las librerías: las abría con flags que el SDK rechaza. Arreglado. Control Hub en sí no cambia.

## v0.29: arreglo del mouse Redragon, prueba de firmware 14.xx

- **Redragon K1NG M724 (`04d9:fc7a`) y mouses parecidos** (issue #9): mandan X/Y de 16 bits en los bytes 2-5, que Control Hub leía como X/Y de arranque (izquierda/derecha movía la cámara arriba/abajo) o con el formato de Razer, saltando entre los dos. Ahora ese formato está conocido para este mouse y se detecta en otros, así que los ejes quedan bien, los movimientos no se recortan y desaparecen los R3 falsos (el byte de X leído como la ruedita).
- **Firmware 14.xx:** el release v0.28 de GitHub lo armó el workflow de release con un SDK más viejo, así que nunca tuvo soporte para 14.xx. Ahora el workflow compila el Payload SDK desde el commit que agrega 14.23–14.42.
- **Nuevo `ps5-control-hub-fwprobe.elf`** (issue #12): un payload de prueba chiquito que no importa nada y verifica que cada función del sistema que usa Control Hub exista en tu firmware. Muestra una notificación y escribe `/data/ps5-control-hub-fwprobe.txt`. Si Control Hub no arranca en tu firmware, mandáselo a elfldr y subí ese archivo.

## v0.28: firmware 14.xx

- **Soporte para firmware 14.00 a 14.42** (issue #10). Hasta v0.27 Control Hub se compilaba con un Payload SDK que llegaba hasta 13.60, así que en 14.xx se cerraba antes de hacer nada y el ícono quedaba en pantalla negra. Ahora se compila con el SDK de diciembre de 2026, que agrega 14.00–14.42. **Todavía no probado en una consola 14.xx.**
- **El ícono del inicio ahora avisa si Control Hub no arrancó** en 20 segundos, en vez de una pantalla negra muda. Cerralo con el botón PS.
- Compilar: `build_wsl.sh` avisa si tu Payload SDK es muy viejo para 14.xx.
- Los requisitos siguen iguales: elfldr y kstuff para tu firmware. No hace falta etaHEN; sin él, `/data/etaHEN/payloads/` no hace nada, así que abrí el ícono o mandá el ELF a elfldr.

## v0.27: buscador de marchas de GTA VI (prueba, solo lectura)

- Nueva página **http://IP-DE-LA-PS5:8099/gearscan**: graba el auto de GTA VI que manejás (una captura cada 250 ms, con lo que mandó Control Hub: acelerador, freno, dirección y la marcha del cambio H del volante), para encontrar dónde guarda el juego la marcha, las revoluciones y el acelerador. Es el primer paso hacia una caja manual de verdad para cambios H como el TH8A.
- **Solo lectura:** no se escribe nada en el juego, y solo graba cuando estás en un vehículo en GTA VI v01.002.001. Botones Empezar, Parar y Descargar en la página; el archivo es `/data/ps5-control-hub/gearscan.bin` (hasta 64 MB, unos 16 minutos de manejo).
- `tools/gearscan_analyze.py` ordena los lugares más probables de marcha, rpm, acelerador, freno y dirección en una grabación.

## v0.26: la combinación también apaga el DualSense

- **Mantener Create + Options para volver al volante ahora también apaga el DualSense**, esté o no activado *Cambiar solo…*. Ya no hace falta mantener el botón PS del DualSense 10 segundos. Si Control Hub no conoce el DualSense (estaba prendido antes de que arrancara), una notificación dice que lo apagues a mano una vez; después ya lo conoce.

## v0.25: combinación para cambiar en el volante

- **Mantené Create (Share) + Options en el volante o mando 1 segundo** para cambiar entre Control Hub y tu DualSense real, para los dos lados. Funciona con o sin el ajuste de cambio automático, y esos dos botones no le llegan al juego mientras están los dos apretados (uno solo funciona como siempre).
  - Con Control Hub jugando → se pone en pausa (como F6); prendé el DualSense con su botón PS y jugá.
  - En pausa → Control Hub vuelve. Con *Cambiar solo…* activado, además apaga el DualSense; sin él, apagalo vos si el juego no responde.
- Pruebas en PC de los tiempos de la combinación. **Todavía sin probar en consola.**

## v0.24: cambiar entre el volante y el DualSense sin teclado

- El ajuste de General ahora es ***Cambiar solo entre el volante o mando y mi DualSense*** (sigue en prueba, apagado por defecto). Funciona para los dos lados:
  - **Usás el volante (o mando):** Control Hub apaga tu DualSense, como en la v0.22.
  - **Apretás el botón PS del DualSense:** se prende y Control Hub se pone en pausa solo (como F6), así el juego usa el DualSense. Sin teclado.
  - **Apretás un botón del volante o el acelerador:** Control Hub vuelve y apaga el DualSense otra vez. Girar el volante solo no cuenta, y durante 1,5 s después del cambio el volante se ignora, para que no rebote.
- Por qué no los dos a la vez: un juego de PS5 lee un solo control por jugador, y mientras el DualSense real está prendido es ese. Cambiar solo es lo que la PS5 permite.
- Pruebas en PC de las reglas del cambio. **Todavía sin probar en consola.**

## v0.23: teclado y mouse desde una PC, por la red

- **Jugá con el teclado y mouse de una PC, sin enchufar nada a la PS5.** Activá *Teclado y mouse desde una PC* en General, abrí `http://IP-DE-LA-PS5:8099/play` en Chrome o Edge en la PC y hacé clic. La página pasa a pantalla completa y manda cada tecla y movimiento del mouse a Control Hub por un WebSocket (puerto 8100), que los trata como un teclado y mouse USB: perfiles, teclas F, puntería 1:1 de GTA VI. Mantené Esc para recuperar el mouse. Viene apagado, porque cualquiera en tu red podría usarlo; una PC por vez. ([#8](https://github.com/coru182/PS5-Control-Hub/issues/8))
- **Se explica el aviso de la PS5 "teclado/mouse desconectado".** Cuando Control Hub los toma, la PS5 dice que se desconectaron; ahora Control Hub agrega un aviso de que es normal. Si la PS5 no suelta su propio driver, una notificación pide el log. ([#7](https://github.com/coru182/PS5-Control-Hub/issues/7))
- Pruebas en PC del handshake del WebSocket, los frames y los mensajes, y una prueba de punta a punta contra el servidor real. **Todavía sin probar en consola.**

## v0.22: apagar el DualSense solo (prueba)

- **Ajuste nuevo (apagado por defecto, en General): *Apagar mi DualSense cuando uso un volante o un mando*.** Mientras un DualSense real está prendido, los juegos le hacen caso a él y no al volante o mando. Con esto activado, cuando hay un volante o mando en uso y el DualSense virtual está listo, Control Hub le pide a la PS5 que desconecte el real, como hace el menú Accesorios. Cada control se apaga como mucho una vez por sesión: si apretás su botón PS para prenderlo, Control Hub no lo vuelve a tocar.
- Usa la llamada `sceMbusDisconnectDevice` de Ghostcontrol dentro de SceShellUI, y encuentra el DualSense en las líneas de "dispositivo agregado" que escribe la PS5. Si el DualSense ya estaba prendido cuando arrancó Control Hub, puede que no lo encuentre; en ese caso apagalo y prendelo una vez, o apagalo a mano como antes.
- El log (`/data/ghostpad/gc_status.log`) ahora muestra esas líneas (`DEV ...`), también en el ELF de diagnóstico, así se puede corregir con un log si tu PS5 las escribe distinto.
- **Todavía sin probar en consola.** Si algo sale mal, desactivá el ajuste: todo lo demás funciona como en la v0.21.1.

## v0.21.1: arreglos de reportes en GitHub

- **Se puede asignar Create (Share)** en todos los perfiles, con la acción nueva *Create (Share)* (sin tecla por defecto). ([#1](https://github.com/coru182/PS5-Control-Hub/issues/1))
- **Silla de ruedas en GTA VI:** dentro de un vehículo, la tecla de modo (B) ahora recorre auto → moto → avión → **a pie**, y se acuerda para ese vehículo, así lo que el juego trata como vehículo pero se maneja caminando usa las teclas de a pie. ([#2](https://github.com/coru182/PS5-Control-Hub/issues/2))
- Los consejos de GTA VI en la página de ajustes dicen qué teclas son L1/R1/L2/R2 para puentear autos en el modo stick (F7). ([#3](https://github.com/coru182/PS5-Control-Hub/issues/3))
- **Receptor Razer HyperSpeed (1532:00b9):** el mouse se mueve. Dice usar el protocolo boot pero manda X/Y de 16 bits; Control Hub ahora los lee, y detecta otros mouse que hagan lo mismo. Los movimientos rápidos no se cortan en 127: el resto se suma a los reportes siguientes. ([#4](https://github.com/coru182/PS5-Control-Hub/issues/4))
- **La interfaz de teclas macro de un receptor de mouse ya no bloquea el teclado real.** Los reportes de teclado que no miden 8 bytes (los más cortos, y los más largos de un dispositivo que también tiene mouse) se ignoran en vez de leerse como una tecla apretada. ([#5](https://github.com/coru182/PS5-Control-Hub/issues/5))
- **Una tecla para caminar y para un vehículo:** una tecla de auto, moto o avión ya no se la saca a una acción de todos los modos como avanzar (en ese vehículo manda la del vehículo). La página muestra un aviso corto cuando pasa. Los conflictos a pie siguen moviendo la tecla como antes. ([#6](https://github.com/coru182/PS5-Control-Hub/issues/6))
- Gracias a gloomandglow por los reportes detallados, logs y pruebas en consola de #4, #5 y #6. Los cambios están escritos a partir de esos reportes; los arreglos de Razer y Corsair **todavía no se probaron en consola en esta forma**.

## v0.21: PS5 KBM Bridge ahora es PS5 Control Hub

- **Nombre nuevo.** Ahora maneja teclados y mouse, mandos de Xbox y volantes, así que se llama **PS5 Control Hub**. El repo de GitHub pasó a [coru182/PS5-Control-Hub](https://github.com/coru182/PS5-Control-Hub); los links viejos redirigen.
- **Ícono nuevo:** teclado, mouse, mando y volante alrededor de un hub. Mismo Title ID (PPSA51258), así que la app nueva reemplaza a la vieja.
- **Tus ajustes vienen con vos:** la primera vez que arranca, Control Hub copia tus ajustes y perfiles de `/data/ps5-kbm` a `/data/ps5-control-hub`. No mueve, borra ni pisa nada; la carpeta vieja queda como respaldo. Un `launch.ini` que un lanzador deje en la carpeta vieja se sigue leyendo.
- **Nombres de archivo nuevos:** `ps5-control-hub-vXXX.elf`, `ps5-control-hub-diag-vXXX.elf`, `PS5-Control-Hub-vX.Y.zip`, y `ps5-control-hub.elf` para etaHEN. Si el `ps5-kbm-bridge.elf` viejo sigue en `/data/etaHEN/payloads/`, el log y el interruptor de autoarranque de la página de ajustes avisan que hay que reemplazarlo.
- Las notificaciones empiezan con *Control Hub*. La página de ajustes muestra el nombre nuevo y su recuadro de dispositivos dice *Mando o volante (USB)*.
- **README nuevo:** qué podés conectar, seis pasos para ponerlo en marcha y qué hacer si algo no anda. Cómo compilarlo, agregar un perfil y la lista completa de pruebas pasaron a [docs/building.es.md](docs/building.es.md) y [docs/tested.es.md](docs/tested.es.md).
- Prueba en PC de la copia de ajustes (instalación nueva, copia, `launch.ini` afuera, un segundo arranque no copia nada). **Todavía sin probar en consola.**

## v0.20.2: apagar el DualSense para usar un volante o un mando

- Un tester encontró por qué su volante no hacía nada en el juego, también en v0.19: su DualSense estaba prendido. Mientras está prendido, el juego le hace caso a él y no al DualSense virtual que lleva el volante. Con el DualSense apagado, el volante funciona.
- **El primer volante o mando de Xbox de cada sesión lo avisa:** su notificación de *conectado* agrega *Apaga tu DualSense (boton PS > Accesorios)*. Las conexiones siguientes muestran la notificación corta.
- **La página de ajustes también lo dice**, debajo de los valores del volante en vivo: si el volante se mueve ahí pero el juego no responde, apagá el DualSense.
- README: la nota del DualSense en la función de volantes, los pasos de instalación y la línea de problemas; la fila del T300 dice que se probó en v0.19 y v0.20.1 con el DualSense apagado. El paso *sin ShadowMountPlus* ya no nombra un ELF viejo.

## v0.20.1: diagnóstico del volante (log de un tester con Thrustmaster T300)

- El log de un tester (T300 RS en su posición PS4, firmware 10.60, v0.19) mostró que el bridge lee bien el volante: formato del reporte (volante en el byte 43, pedales invertidos en reposo), comandos de Thrustmaster aceptados, un botón del volante que activa el DualSense virtual, el modo auto de GTA VI al manejar. No podía mostrar qué mandaba el volante mientras manejaba ni qué recibía el juego. Esta versión registra las dos cosas; la forma de manejar el volante no cambia.
- **Línea WHEEL** al lado de cada línea INJECT mientras hay un volante conectado (cada 5 s los primeros 2 minutos, después cada 60 s): reportes y reportes por segundo, reportes que no pudo leer, rango del volante en grados, máximo de acelerador / freno / embrague, botones pulsados, modo de vehículo y lo que recibió el DualSense virtual (rango del stick izquierdo X, máximo de L2 / R2; 128 = centro).
- Los primeros 3 reportes del volante que no puede leer van al log en hex. Al conectarse se registran el intervalo de sondeo y el tamaño de paquete del endpoint IN del volante. Cuando GTA VI pasa de a pie a un vehículo y al revés se registra *steering + pedals on / off*. *Wheel gone* dice después de cuántos segundos y reportes.
- Prueba en PC con el reporte real del T300 de ese tester: pedales, volante, stick izquierdo y gatillos.
- **Probado en consola:** con esta versión el Thrustmaster T300 RS del tester (interruptor de la base en PS4, firmware 10.60) funciona en GTA VI: dirección y pedales. El README ahora presenta el soporte de volantes como básico y nombra el volante probado.

## v0.20: modo F12 sí/no y arranque en espera (para el paquete GTAVI 60 FPS Patch)

- **F12 puede prender y apagar teclado y mouse** en vez de cerrar el bridge (opción *F12 prende y apaga teclado y mouse* en General, apagada de fábrica). Con la opción activa: F12 crea el DualSense virtual, F12 otra vez lo borra para que juegue tu DualSense real (el mismo camino que F6) y **Shift+F12** cierra el bridge. El botón de pausa de la página de ajustes muestra F12 en este modo.
- **Arranque en espera para lanzadores:** un lanzador puede escribir un `/data/ps5-kbm/launch.ini` de un solo uso (`f12_toggle=1`, `standby=1`, `from=<nombre>`) justo antes de arrancar el bridge. El bridge lo lee, lo borra y lo ignora si tiene más de 3 minutos. Solo cambia esa sesión; tus ajustes quedan como estaban. En espera el bridge toma el teclado y el mouse pero no crea el mando virtual hasta que pulses F12 (o F8, o *Usar teclado y mouse* en la página de ajustes), así tu DualSense sigue jugando. Lo usa [GTAVI 60 FPS Patch](https://github.com/coru182/GTAVI-60-FPS-Patch).
- En el modo F12 sí/no, si el DualSense virtual no se puede crear la primera vez, el bridge ya no se cierra: queda en espera y te dice que apagues tu DualSense y pulses F12 otra vez.
- Nuevo estado *en espera* e *iniciado por …* en la página de ajustes; `/api/activate` (web) hace lo mismo que F12 en espera.
- **Todavía no probado en consola.** Lo que hay que mirar es crear el DualSense virtual en medio de un juego (con otros payloads ya cargados): la pausa F6 de v0.18 ya lo borra y lo vuelve a crear de la misma forma.

## v0.19: Thrustmaster T300 RS GT / T-GT y Hori Racing Wheel Apex

- **Thrustmaster T300 RS (GT Edition) y T-GT II**, con el selector de la base en **PS4** (`044f:b66d`; el modo PC del T-GT II usa el mismo id): se leen con el mismo reporte de volante PlayStation que el G29, y el giro por vehículo y el resorte de centrado usan los comandos propios de Thrustmaster (open, gain, autocenter, rango hasta 1080°) del driver de Linux hid-tmff2.
- **Hori Racing Wheel Apex**, selector en **PC**: habla como un mando de Xbox 360; el bridge ahora lo trata como volante (anti zona muerta, ajuste de pedales, giro por vehículo dentro de sus 270°). No tiene motor, así que la sección Volante oculta el resorte y lo avisa.
- **Los volantes que el bridge todavía no sabe leer se graban solos:** un Thrustmaster con otro id (T-GT II en modo GT `b681`, el T-GT original, un T300 en PS3/PC) o un Hori en posición PS5/PS4 recibe una notificación, el bridge guarda en el log su descriptor de reportes y 30 s de sus reportes (gira el volante, pisa los pedales y aprieta botones), y después se lo devuelve a la PS5. Con un log alcanza para agregarlo.
- El descriptor de reportes de cada volante va al log al conectarlo, y cualquier dispositivo USB que el bridge no usa se registra una vez con sus clases de interfaz.
- Los deslizadores de giro llegan a 1080° (cada volante queda limitado a lo que puede).
- **Todavía no probado en consola.** T300 en modo PS4: hid-tmff2 dice que ese modo está "menos probado"; que el T-GT II ande por el camino del T300 sale de reportes de usuarios. Hori: que su posición PC sea Xbox 360 sale del manual y reseñas.

## v0.18: teclas para menús de mods, F6 pausa para un DualSense real

- **Teclas de mods en GTA VI** (en el perfil de GTA VI; se pueden cambiar como cualquier tecla):
  - **F1 = R3 + Derecha:** abre el **menú de mods Leonida** (v0.3b1). Con VI-Patch es también su cambio a primera persona: mismos botones. Las notas de Leonida dicen que no se use junto con VI-Patch ni otros parches de GTA VI.
  - **F2 = R3 + Izquierda:** cámara libre de VI-Patch. Mientras está activa, la puntería 1:1 se hace a un lado y WASD / mouse manejan los sticks, que es lo que necesita la cámara libre.
  - **F3 / F4 = L3 + Derecha / Izquierda:** siguiente / anterior canción de la radio propia de VI-Patch.
  - **F5 = L3 + Cuadrado:** la otra combinación de menú de mods de GTA VI que publicó Insider Gaming (sin verificar).
  - En los menús: flechas = cruceta, Enter = Cruz, Retroceso = Círculo (ya estaban en el perfil).
  - Sin el mod estas teclas solo aprietan esos botones (R3 es agacharse), por eso llevan el nombre del mod.
- **F6 = pausa** (de ps5-gta6-rawaim de soldsawn, su arreglo del Issue #2): borra el DualSense virtual para que puedas agarrar un DualSense real (apretá su botón PS). F6 otra vez trae el virtual; apagá antes el DualSense. Si no puede volver, queda en pausa y te avisa, así el DualSense real sigue andando. El bridge olvida el id del mando virtual anterior antes de crear uno nuevo (el arreglo de soldsawn para la reconexión). También hay un botón en la página de ajustes. F6 pasa a ser tecla reservada en todos los juegos.
- Los perfiles importados/exportados pueden traer consejos y notas de hasta 2 KB (antes 1 KB).
- **Todavía no probado en consola.** El borrado / recreado del F6 es de soldsawn, probado en su fork.

## v0.17: volante Logitech G29 / G923

- **Logitech G29 y G923 (versiones PlayStation) por USB** manejan el mismo DualSense virtual, así funcionan en juegos sin soporte de volante, como GTA VI: dirección = stick izquierdo, acelerador = R2, freno = L2, y los botones del volante son los botones del DualSense que tienen impresos (levas = R1/L1). Enchufalo y apretá un botón.
- **Giro por vehículo (soft lock):** el bridge ajusta el giro del propio volante para cada vehículo, así el volante frena físicamente al final: 720° en autos, 180° en motos y bicis, 360° en aeronaves (los valores por defecto de GTAVManualTransmission). En GTA VI sigue a la detección automática de vehículos; los otros juegos usan el giro de autos. A pie en GTA la dirección y los pedales quedan en reposo, así el acelerador no dispara un arma.
- **Resorte de centrado** (el del propio volante, 40% por defecto) y **anti zona muerta** para la dirección (25%) y los pedales (10%): el stick salta justo después de la zona muerta del juego apenas girás, sin punto muerto en el centro.
- **Palanca H (Driving Force Shifter):** con la palanca en R, el acelerador va marcha atrás (L2). Las otras marchas no cambian nada: la caja de GTA es automática.
- Sección nueva **Volante** en la página de ajustes (aparece solo con un volante conectado): ángulo, pedales y marcha en vivo, y todos los ajustes de arriba.
- **Selector del G29:** funcionan las dos posiciones. En **PS4** (la normal en una PS5) el bridge lee sus reportes PlayStation y manda los comandos de giro/resorte como lo hace la consola (reporte 0x30); esta es la parte menos segura. En **PS3** pasa el volante a su modo nativo (documentado en el driver de Linux), se reconecta una vez, y después todo es el protocolo conocido. El G923 PS se pasa a modo nativo igual.
- **Todavía no probado en consola.** Los formatos de reporte y comandos vienen del driver de Linux (hid-lg4ff, new-lg4ff), GIMX y lib-g29, y están cubiertos por pruebas en PC. El log guarda los primeros 6 reportes en hex para verificar el formato en un volante real.

## v0.16: puntería 1:1 con el mouse en GTA VI y controles de vehículo automáticos

Traído de [ps5-gta6-rawaim](https://github.com/soldsawn/ps5-gta6-rawaim) de soldsawn (un fork GPL de este bridge), con controles de seguridad extra. Solo para **GTA VI `PPSA38500` v01.002.001**; con otra versión no cambia nada.

- **Puntería 1:1:** el mouse gira la cámara de GTA VI directo, en radianes, en vez de mover el stick derecho virtual. Sin zona muerta, rampa de aceleración ni tope de velocidad del stick, a pie, apuntando y en vehículos. Funciona con un pequeño gancho en el código de cámara del juego (`camLookAroundHelper::Update`) y 184 bytes de código escritos mientras el juego corre: ingeniería inversa de soldsawn. Sensibilidad, Vertical y Apuntando (ADS) siguen valiendo. En vehículos la cámara se queda donde mirás 2,5 s, como GTA V en PC. Se pausa sola en menús, el mapa, la rueda de armas (Tab) y el modo puntero.
- **El bridge sabe cuándo subís o bajás de un vehículo** (lee una marca de la cámara del juego; solo lectura, funciona aunque apagues la puntería 1:1) y cambia solo a las teclas de vehículo. F sigue subiendo y bajando; ya no hay que mantener el modo sincronizado. En pausa o en el mapa, WASD mueve el stick izquierdo.
- **Auto, moto o aeronave, recordado por tipo de vehículo:** el bridge lee en qué clase de vehículo estás. La primera vez en una moto o avión apretá **B** para elegir el modo; la próxima lo elige solo. Se guarda en `/data/ps5-kbm/gta6_vehicles.txt`.
- **F7 modo stick** para minijuegos (puentear autos, billar, pesca, la hidrolavadora): mouse = stick derecho, WASD = stick izquierdo. F7 otra vez vuelve. F7 pasa a ser tecla reservada.
- **V = Modo foco (L3+R3)** en el perfil de GTA VI. Pesca: Controles de pesca en Opción 2 en el juego.
- **Convive con otros parches de GTA VI:** antes de escribir, el bridge verifica que cada lugar esté libre (código original en el gancho, todo ceros en el espacio de código y en la memoria de estado). "No clothing" de VI-Patch 1.9 usa el mismo espacio; si está activo, la puntería 1:1 queda apagada y una notificación lo dice, la detección de vehículos sigue. Si otro parche pisa ese código después, el bridge saca su gancho. El desbloqueador de FPS / generación de cuadros de GTA VI y el resto de VI-Patch usan otras direcciones.
- **Más seguro que el port original:** no escribe nada cuando el juego ya se cerró (verifica antes el proceso y su tabla de páginas), y con F12 el gancho queda puesto pero inerte (corre exactamente las instrucciones del juego) en vez de reescribir código en vivo.
- **Ajustes → General:** "GTA VI 01.002.001: puntería 1:1" apaga el gancho; la detección de vehículos sigue. El estado muestra cómo está GTA VI y si estás en un vehículo, y una tarjeta nueva "Qué tecla es cada botón" muestra la tecla de cada botón en pantalla en el modo actual, para cualquier juego.
- **Todavía no lo probamos en consola.** soldsawn probó el gancho, el código y la marca de vehículo en GTA VI 01.002.001; el aprendizaje por clase, los controles de choque y la protección de juego cerrado son nuevos y están probados en PC contra un proceso de juego simulado (`tests/test_gta6_sim.c`).

## v0.15.1: GTA VI

- **Perfil de Grand Theft Auto VI.** Todavía no hay versión de PC, así que las teclas siguen a GTA V en PC y los botones siguen el esquema de control **Predeterminado** de GTA VI en PS5 (según tres guías de controles que coinciden a pie, en combate y manejando). Mismos modos que GTA V: F sube o baja, B rota a pie → auto → bici → aire. Autos, motos y lanchas comparten las teclas del auto (W/S gatillos, Espacio freno de mano, E bocina, H luces, Shift/Ctrl inclinarse en moto). Dudosos: freno de mano, bocina, tren de aterrizaje, botones de la bici; los helicópteros no aparecen en las guías. Poné el esquema de control del juego en Predeterminado, no Clásico.
- **Base de títulos actualizada** desde PlayStation-Titles: se reconocen los Title ID europeo y japoneses de GTA VI (`PPSA01547`, `PPSA38500`, `PPSA29660`), más unas 230 entradas nuevas de PS5.

## v0.15: teclado y mouse separados que dicen ser "teclado + mouse"

- **Arreglo para teclados y mouse gamer separados** (reportado con un teclado Corsair `1b1c:1bfd` y un mouse `1b1c:1b9e`): muchos teclados gamer también presentan una interfaz de mouse, y muchos mouse gamer una de teclado. Antes, el primero que se enchufaba se quedaba con los dos roles y el segundo se ignoraba. Ahora el bridge toma todos los teclados/mouse (hasta 3), y el que estás usando de verdad maneja el teclado o el mouse. Solo cambia de uno a otro cuando el otro no tiene nada apretado, así ninguna tecla ni botón queda trabado.
- **Retomar los dispositivos:** si la PS5 vuelve a conectar su propio driver justo después de que el bridge lo suelta (visto en el firmware 5.02 con la prueba de F10), el bridge ahora lo recupera en unas décimas de segundo en vez de hasta 5 s.
- Primeros reportes con otros firmwares: el bridge arrancó, tomó los dispositivos y creó el DualSense virtual en **5.02**; el ELF de diagnóstico corrió en **5.50**.
- **Resultado de la prueba del control remoto:** un puerto de mando de tipo 16 se abre para el usuario del sistema, pero no reporta nada al apretar los botones del remoto, ni en el menú de la PS5 ni en una app. Por este camino no se puede leer el remoto; la prueba queda en el ELF de diagnóstico por ahora.

## v0.14.1: prueba del control remoto (solo ELF de diagnóstico)

- El ELF de diagnóstico ahora prueba si un payload puede leer el **control remoto multimedia de la PS5**. A los ocho segundos de arrancar, busca los puertos de mando del usuario activo y del sistema, abre todos los tipos de puerto probables menos los del DualSense (esos solo los busca, nunca los abre), y durante 60 s anota cualquier cambio mientras apretás los botones del remoto (líneas `REMOTE` en el log). Nunca crea un mando, nunca empareja ni desempareja nada, y cierra todo lo que abrió. El ELF del bridge no cambia.

## v0.14: mandos de Xbox por cable

- **Mandos de Xbox por USB** manejan el mismo DualSense virtual, solos o junto con el teclado y el mouse (los botones se combinan; un stick que movés en el mando le gana al mouse/teclado):
  - **Xbox One / Series / Elite** y mandos compatibles por cable (protocolo GIP). El arranque del mando y el mapeo de botones son el código de Ghostcontrol, confirmado en PS5 con un Xbox One S (`045e:02ea`); el bridge encuentra el mando por su interfaz USB, así que otros mandos GIP deberían andar también.
  - Mandos **Xbox 360 por cable** (XInput), con su propio lector.
  - A ✕ B ○ X □ Y △, LB/RB = L1/R1, LT/RT = L2/R2 (analógicos), View/Back = Create, Menu/Start = Options, botón Xbox = PS.
- Lo enchufás y apretás un botón: el mando también arranca el DualSense virtual solo (como teclado + mouse). La página muestra "Mando Xbox (USB)" en el estado, y hay una notificación cuando se conecta o se desconecta.
- El ELF de diagnóstico lee el mando y anota sus primeros reportes, sin crear el mando virtual.
- **Todavía no probado en la consola.** Inalámbrico (Bluetooth o el adaptador inalámbrico de Xbox) no está soportado: solo por cable USB.

## v0.13: reconexión más firme, diagnóstico, releases automáticos

- **Reconectar teclado y mouse:** **F8** (con el mando ya activo) o un botón en la página de ajustes suelta el teclado y el mouse y los vuelve a tomar, sin devolvérselos a la PS5. Para cuando uno de los dos deja de responder.
- **Retomar más firme después de un juego "nativo"** (el bug en que una vez el mouse quedó sin responder). Causa probable: el bridge los retomaba mientras la PS5 todavía estaba conectando sus propios drivers. Ahora:
  - espera 5 s después de devolverlos antes de retomarlos;
  - después de pasarlos a protocolo boot verifica que de verdad lo estén, y reintenta;
  - cada 5 s revisa si un driver de la PS5 volvió a agarrar alguna de sus interfaces, y la recupera (`RECLAIM` en el log);
  - si el teclado se usa pero el mouse no manda nada durante 20 s, una notificación sugiere F8.

  La causa todavía no está confirmada en la consola; si vuelve a pasar, el diagnóstico de abajo va a decir por qué.
- **Exportar diagnóstico** (sección nueva "¿Algo no anda?"): un archivo de texto con la versión, el firmware, los dispositivos, los ajustes, los perfiles propios y el final del log, para adjuntar a un reporte en GitHub. Sin teclas apretadas. El log ahora también anota el firmware al arrancar.
- **Plantillas de reporte en GitHub** para problemas y perfiles de juegos.
- **Releases automáticos:** GitHub Actions corre las pruebas en cada cambio, y compila y publica un release (ELF, ícono, ZIP, changelog) a partir de un tag de versión. La versión ahora sale solo de `KBM_VERSION` en `src/kbm_bridge.c`.

## v0.12: cualquier teclado y mouse, perfiles propios, bicis y aviones

- **Cualquier teclado y mouse USB.** El bridge ya no busca solo el receptor Logitech `046d:c534`: toma cualquier dispositivo USB que hable el protocolo HID boot (prácticamente todos los teclados y mouse), sea un receptor con los dos o dos dispositivos separados (teclado en un puerto, mouse en otro). Los dispositivos de Sony no se tocan. El log dice qué encontró (`matched USB vvvv:pppp at ...: keyboard mouse`). **Todavía no se probó en la consola con dos dispositivos: probá primero el ELF de diagnóstico.**
- **Perfiles propios sin recompilar.** Sección nueva "Compartir e importar perfiles" en la página de ajustes:
  - **Exportar** cualquier perfil como JSON (descargar o copiar), con sus teclas y ajustes actuales y los juegos a los que se lo asignaste;
  - **Importar** uno (pegándolo o eligiendo un archivo `.json`). Se valida (teclas, botones, teclas repetidas en el mismo modo) y se guarda en la PS5 en `/data/ps5-kbm/profiles/`, y se carga en cada arranque;
  - un perfil con el id de uno de fábrica lo reemplaza (borralo para volver al de fábrica); un id nuevo agrega un perfil; `"title_ids"` hace que se aplique solo en esos juegos.
  - Formato: [`docs/custom-profiles.es.md`](docs/custom-profiles.es.md).
- **Modos bici y avión.** Los modos ahora rotan a pie → auto → bici → aire (B en GTA). F siempre te deja "a pie". Los botones de modo de la página muestran solo los modos que tiene el perfil.
  - **GTA V**: bici (W/Bloq Mayús pedalear, S/Q frenar, Shift/Ctrl inclinarse, Espacio freno de mano/salto, E timbre, disparar con el mouse) y aviones/helicópteros (W/S acelerador, A/D timón, teclado numérico 8/5/4/6 cabeceo y alabeo, 7/9 objetivos, Espacio o clic izquierdo disparar, G tren de aterrizaje, E contramedidas/VTOL, Insert cámara del arma). Las teclas del auto no cambian.
  - **GTA Trilogy** (Moderno y Clásico): también con capas de bici y avión.
- **8 perfiles de juegos nuevos**, con las teclas por defecto de PC: Stellar Blade, Monster Hunter Wilds, Star Wars Jedi: Survivor, Assassin's Creed Shadows, Kingdom Come: Deliverance II, Far Cry 6, Ratchet & Clank: Una dimensión aparte, Sniper Elite 5. Marvel Rivals sigue sin verificar (y NetEase penaliza los adaptadores de teclado/mouse en consola).
- **Descarga lista para usar**: `build_wsl.sh` también arma `out/release/PS5-KBM-Bridge-v0.12.zip` (los dos ELF, el icono, el autoarranque de etaHEN y las instrucciones) para la página de Releases de GitHub.

## v0.11: el cambio entre juego y menú de la PS5 es automático

- El bridge ahora le pregunta a la PS5 qué app tiene el foco (`sceSystemServiceGetAppFocusedAppStatus`, verificado con el ELF de diagnóstico en el firmware 11.60: el primer valor es el id de la app con foco). Cada 200 ms mientras hay un juego abierto:
  - **en pantalla está el menú de la PS5, el Centro de control o el navegador → perfil "Menú de la PS5"**;
  - **vuelve el juego a la pantalla → perfil del juego** (en GTA se conserva el modo a pie / vehículo), sin importar cómo volviste (tecla PS, la tarjeta del juego, Círculo…).
- Al volver al juego también se apaga el cursor del navegador (modo puntero) si había quedado prendido.
- Si esa función falla en otro firmware, el bridge lo anota en el log y vuelve al comportamiento de v0.10.3 (la tecla Windows cambia).

## v0.10.4: modo a pie / vehículo más estable

- Botones **A pie / En vehículo** en "Juego actual" (F11) para corregir el modo desde la página.
- Un parpadeo de un segundo en la detección del juego ya no devuelve el perfil y el modo a "a pie" (se mantiene el juego anterior hasta 3 s).
- F (y B) cambian de modo aunque haya quedado activo el cursor del navegador (modo puntero).
- Cada cambio de modo queda en el log con su motivo (`MODE -> vehicle (mode key)`, `(web UI)`, `(title changed ...)`), para diagnosticar cualquier desincronización.

## v0.10.3: la tecla PS cambia al perfil del menú

- Durante un juego, la tecla Windows (botón PS) ahora cambia al perfil **Menú de la PS5** (WASD/flechas/mouse mueven la selección, Enter selecciona, Esc vuelve), y al apretarla otra vez vuelve al perfil del juego. En GTA se conserva el modo a pie / vehículo. Cerrar o cambiar de juego también sale del perfil del menú.
- El bridge todavía no puede ver cuando volvés al juego de otra forma (por ejemplo, eligiendo la tarjeta del juego con Enter). Si pasa, apretá la tecla Windows dos veces.
- El ELF de diagnóstico ahora anota en el log lo que devuelven dos funciones de foco de la PS5 que no están documentadas (líneas `FOCUS ...`), para detectar la vuelta al juego con exactitud en una versión futura. El ELF del bridge no las usa.

## v0.10.2: GTA Trilogy con las teclas de PC de la Definitive Edition

- El perfil de GTA Trilogy ahora usa las **teclas por defecto de la versión de PC de la Definitive Edition** (sacadas de una lista de controles de GTA III DE): Shift correr, Espacio saltar, Ctrl sigilo, Tab rueda de armas; en el auto W/S acelerar/frenar, Espacio freno de mano, Q/E mirar a los costados, H bocina, Tab/rueda del mouse radio, R misión secundaria, Z o clic de la rueda mirar atrás. Antes usaba las teclas de la PC original de los 2000 (Espacio correr, Shift saltar).
- El perfil automático es para el esquema de control **Moderno** del juego (el que viene por defecto). Perfil nuevo para elegir a mano: **"GTA Trilogy DE (esquema Clásico)"**, para quien juegue con el esquema Clásico (acelerar = ✕, frenar = □).
- La página muestra qué esquema de control del juego espera cada perfil.

## v0.10.1: GTA V se maneja como en PC

- **GTA V** ahora tiene las capas de teclas a pie / en vehículo (como el perfil de GTA Trilogy), con las teclas de vehículo de PC: W/S acelerar/frenar, Espacio freno de mano, clic derecho apunta desde el vehículo (L1), clic izquierdo dispara (L1+R1), E bocina, H luces, Q rueda de radios, `.` siguiente radio, R cámara cinemática. **F** cambia de modo al subir o bajar; **B** lo cambia a mano.
- Opción nueva en General: notificación de la PS5 al cambiar de modo (apagada por defecto).
- Los perfiles ahora pueden tener hasta 48 acciones.
- El bridge **no** lee la memoria del juego para saber si estás manejando: haría falta conocer direcciones de memoria por juego y por actualización, y funcionaría como una herramienta de trucos. El cambio sigue a la tecla F.

## v0.10: más cerca de nativo en todos los juegos

Cada juego trata el stick derecho a su manera: algunos ignoran los movimientos chicos (zona muerta) y aceleran la cámara de a poco. Por eso RE2 Remake se sentía nativo y RE Requiem o GTA V pesados con los mismos ajustes del bridge.

- **Medidor de zona muerta (F10, adentro del juego):** la cámara gira despacio a la derecha; hacé clic apenas empiece a moverse. El valor (menos ~240 ms de tiempo de reacción) se guarda como zona muerta del perfil activo. Esc cancela. F10 pasa a ser tecla reservada.
- **Compensación radial de la zona muerta:** los movimientos chicos del mouse saltan directo por encima de la zona muerta del juego sin cambiar de dirección (antes se compensaba cada eje por separado, lo que podía agregar deriva vertical).
- **Impulso a movimientos chicos** (0–100 %, por perfil): sube los valores chicos del stick para juegos con curva de respuesta suave/exponencial.
- **Consejos de ajustes del juego** en la página: RE Requiem (zona muerta del stick derecho 5–7, aceleración de cámara al máximo, curva Lineal) y GTA V (zona muerta de apuntado/vista al mínimo, aceleración de apuntado/vista al máximo), más una guía general para todos los perfiles.
- Los perfiles con zona muerta 0 e impulso 0 (lo que viene por defecto, por ejemplo RE2 Remake) se comportan exactamente igual que antes.

## v0.9.2: perfil para el menú de la PS5

- Nuevo **perfil "Menú de la PS5"**, que se usa solo mientras no hay ningún juego abierto (home, biblioteca, tienda, ajustes):
  - WASD o flechas = cruceta; Enter, F, E o clic izquierdo = ✕; Esc, Borrar o clic derecho = ○; Espacio = Options; Tab = △; Q = □; Z/X o los botones laterales del mouse = L1/R1; C/V = L2/R2; rueda del mouse = arriba/abajo; tecla Windows = botón PS.
  - **Mover el mouse mueve la selección de a un paso** (cruceta), en vez de la cámara. La velocidad es el control "Velocidad del cursor y del mouse en el menú" en General.
- Se edita como cualquier otro perfil ("Editar el perfil del menú" en la página cuando no hay juego abierto).
- Con un juego abierto (aunque vuelvas al home con el juego en segundo plano) sigue el perfil del juego.

## v0.9.1: GTA Trilogy y modo vehículo

- **Perfil nuevo: GTA: The Trilogy – Definitive Edition** (GTA III, Vice City y San Andreas, versiones de PS5 y PS4). Los botones de PS5 siguen el esquema Moderno. Las teclas de PC son las de la versión original de PC más los cambios de la Definitive Edition que aparecen en las fuentes (Tab = rueda de armas); no encontré una lista completa de teclas de PC de la Definitive Edition, así que alguna puede diferir.
- **Modo vehículo:** un perfil ahora puede asignar teclas distintas a pie y en un vehículo. En el perfil de GTA, W acelera (R2) en el auto y camina a pie, Espacio es freno de mano en vez de correr, etc. **F** (subir/bajar) cambia de modo; **B** lo cambia a mano si se desincroniza (por ejemplo, si apretás F sin un auto cerca). La página muestra el modo actual y agrupa las teclas en Siempre / A pie / En vehículo.
- Bicis y aviones usan otros botones en estos juegos y el perfil no los cubre.
- Al reasignar una tecla, solo se saca de las acciones que están activas al mismo tiempo (mismo modo).

## v0.9: español e inglés

- La página de ajustes y las notificaciones de la PS5 están en **español e inglés**. Por defecto siguen el idioma de la PS5 (se lee con `sceSystemServiceParamGetInt`; el resultado queda en el log). Si no se puede leer, la página usa el idioma del navegador y las notificaciones salen en inglés.
- Nuevo selector **Idioma / Language** en General: Automático, Español o English. Se guarda en `config.ini` (`lang=`).
- Las 520 acciones de los perfiles tienen su texto en inglés (`data/i18n/en.json`). Los nombres de teclas también cambian: en inglés se muestran con el teclado de EE. UU.
- El repo está en inglés por defecto, con versión en español de cada documento.

## v0.8: reconoce el juego y le pone su perfil solo

- **Base de títulos integrada:** unos 24.600 Title IDs de PS5 y PS4 (andshrew/PlayStation-Titles, licencia MIT). Cuando abrís un juego, el bridge lee su Title ID, busca el nombre y aplica el perfil que le corresponde. La notificación muestra el nombre del juego y el perfil elegido.
- **Perfiles por juego**, investigados con fuentes: cada uno traduce las **teclas por defecto de la versión de PC** al botón del DualSense que hace lo mismo en PS5. La lista con nivel de confianza y fuentes está en [`data/PROFILES.es.md`](data/PROFILES.es.md).
- **Plantillas por género** (shooter en primera persona, tercera persona con armas, acción/souls-like, carreras) para unos 280 juegos más que todavía no tienen perfil propio.
- **Prioridad:** lo que elegiste para ese juego → perfil del juego → plantilla de su género → perfil por defecto ★ (para juegos que no reconozco).
- **Teclado/mouse nativo:** si la investigación dice que la versión de PS5 soporta teclado y mouse (Fortnite, Call of Duty, Battlefield 6, FFXIV…), la página te lo **sugiere**; no lo activa sola salvo que marques la opción en "General".
- **Página de ajustes:** en "Juego actual" ves el nombre del juego y botones: Automático, Nativo, plantillas y "Otro juego…" (lista A–Z). El editor de perfiles ahora es una lista agrupada (En uso / Plantillas / Juegos).
- **Config:** `config.ini` solo guarda lo que cambiaste. Tu config de v0.7 sigue funcionando: se conservan los cambios de teclas de RE2, Requiem y Genérico.
- **Ojo:** si en v0.7 pusiste Requiem como perfil por defecto, los juegos que el bridge no reconoce van a usar Requiem. Para volver a Genérico: Perfil → Editar otro perfil… → Genérico → "Usar como perfil por defecto".

**42 juegos con perfil propio.** Seis tienen investigación incompleta y **no** vienen incluidos: AC Shadows, Kingdom Come Deliverance II, Far Cry 6, Marvel Rivals, Ratchet & Clank y Sniper Elite 5 (están en `data/unverified/`). Stellar Blade, Monster Hunter Wilds y Star Wars Jedi: Survivor no se llegaron a investigar. Esos 9 usan la plantilla de su género.

Agregar o corregir un perfil: editá o creá `data/profiles/<id>.json` y su patrón de nombre en `data/games.json`. `build_wsl.sh` corre `tools/gen_builtin.py`, que valida teclas, botones y tamaños y genera `src/kbm_builtin_gen.c`.


## v0.7.7: elegir el perfil del juego desde la PS5

- En "Juego actual", el desplegable se reemplazó por **botones** (Por defecto / RE2-RE4 / Requiem / Genérico / Nativo). En el navegador de la PS5 el desplegable no funcionaba: la página se refrescaba cada segundo y reemplazaba el desplegable mientras estaba abierto.
- Las partes de la página con las que se interactúa solo se redibujan cuando cambian, y la página no se refresca mientras hay un desplegable abierto.
- Las pestañas de "Perfil" dicen que solo eligen qué perfil **editás**. Al lado hay un botón **"Usar este perfil en <juego>"**.

**v0.7.6.1 (solo compilación):** las dependencias del ícono ahora se guardan una sola vez en `~/.cache/ps5-kbm/launcher-deps` y todas las versiones las reutilizan. Ya no hay que copiar `.deps` a mano. Si la descarga quedó incompleta, el script lo detecta y la vuelve a bajar. El bridge es el mismo que en v0.7.6.


## v0.7.6: ajustes en medio del juego, sin celular

- **F11** abre la página de ajustes en el navegador de la PS5 desde cualquier lugar, incluso con un juego abierto, y activa el modo puntero. Volvés con el **botón PS** (o la tecla Windows), que también devuelve el mouse a la cámara. Los cambios se aplican al instante.
- **No abras el ícono con un juego abierto:** la PS5 te pediría cerrar el juego. Dentro del juego usá F11.
- F11 queda reservada, igual que F8, F9 y F12.
- **No verificado en consola:** que el navegador se abra encima de un juego dejándolo en pausa. Si no se abre, el log registra el código de retorno de `sceSystemServiceLaunchWebBrowser`.


## v0.7.5

- **Modo puntero para el navegador de la PS5:** el mouse mueve el cursor (stick izquierdo), clic izquierdo = ✕, clic derecho = ○ y la rueda hace scroll (stick derecho). El teclado sigue igual.
  - Se activa solo cuando el bridge abre la página de ajustes desde el ícono.
  - Se desactiva con el **botón PS** (o tecla Windows), cuando se abre un juego, o con **F9**, que lo alterna a mano. También hay un botón en la página.
  - La velocidad del cursor se ajusta en General. F9 queda reservada, igual que F8 y F12.
- **Sensibilidad al apuntar (ADS):** un nuevo control por perfil, de 25 a 400 %, que se aplica mientras está apretada cualquier tecla que mande L2 (por defecto, clic derecho). El perfil de RE Requiem arranca en 150 % y los otros en 100 %. Si al 400 % el juego sigue lento, es que el juego limita el giro con el stick al máximo; en ese caso subí también la sensibilidad de apuntado dentro del juego.


## v0.7.4: el ícono abre los ajustes en la PS5

Al abrir **PS5 KBM Bridge** desde el home:

1. Si el bridge no está corriendo, la mini app se lo pasa a elfldr y arranca.
2. El bridge cierra la mini app y abre el **navegador de la PS5 en `http://127.0.0.1:8099/`**, la misma página que ves desde el celular, con `sceSystemServiceLaunchWebBrowser`. Es la llamada que usa el ejemplo `samples/browser` del PS5 Payload SDK.
3. Configurás con el DualSense, o con el teclado y el mouse una vez que el mando virtual está activo, y salís con el **botón PS** (o la tecla Windows).

En la tele la página se ve más grande y muestra cómo salir. Si no querés que se abra la página, desactivá en **General** la opción "Al abrir el ícono, mostrar esta página en la PS5".

**Para actualizar:** volvé a correr `./build_wsl.sh` y copiá otra vez `out/homebrew/PPSA51258/` a `/data/homebrew/PPSA51258/`. El bridge nuevo viaja dentro de esa carpeta.

**No verificado en consola:** la apertura del navegador desde el bridge. Si no se abre, el log muestra `sceSystemServiceLaunchWebBrowser(...) rc=0x...`; mandámelo.


## v0.7.3: ícono en el home (ShadowMountPlus)

La carpeta `launcher/` es una mini app nativa de PS5 (**título `PPSA51258`, "PS5 KBM Bridge"**). Cuando la abrís desde el home:

1. Si el bridge ya está corriendo, avisa y se cierra.
2. Si no, lee `ps5-kbm-bridge.elf`, que viaja dentro de la app, y se lo pasa a tu **elfldr** en `127.0.0.1:9021`. Es lo mismo que hacés hoy desde la PC.
3. El bridge, apenas arranca, ve la app lanzadora abierta y la cierra con `sceSystemServiceKillApp`, la misma llamada que usa websrv. Volvés al home y ya podés abrir el juego.

Si elfldr no está cargado, la app lo avisa con una notificación y queda abierta; la cerrás con el botón PS.

**Compilar el ícono (en tu WSL):**

```bash
sudo apt install -y clang-18 lld-18 ninja-build python3
./build_wsl.sh            # al final arma out/homebrew/PPSA51258/
```

La primera vez, `make deps` descarga el PS5 Payload SDK fijado por las herramientas, unos 350 MB, en `launcher/.deps/`.

**Instalar:** copiá la carpeta `out/homebrew/PPSA51258/` completa a **`/data/homebrew/PPSA51258/`** por FTP (podés usar ps5upload). ShadowMountPlus la agrega al home.

**Para actualizar el bridge más adelante:** recompilá y volvé a copiar la carpeta; el ELF va adentro de la app.

Herramientas de compilación: [ps5-native-app-boilerplate](https://github.com/blackbearreloaded/ps5-native-app-boilerplate) (BlackBearReloaded), tomadas de [ScreenTester5](https://github.com/Marice/ScreenTester5). Ver `launcher/THIRD_PARTY_NOTICES.md`.

**Verificado:** `main.c` compila con el PS5 SDK sin warnings y solo importa funciones de libkernel (`socket`, `connect`, `send`, `open`, `read`, `close`, `nanosleep`, `sceKernelSendNotificationRequest`). `param.json` pasa las reglas del script de compilación y el ícono es un PNG de 512×512. El bridge importa `sceSystemServiceKillApp`. **No verificado:** la compilación completa del ícono (en este entorno no se pudo ejecutar el toolchain externo) y su funcionamiento en la PS5.


## v0.7.2

- **Tecla Windows (izquierda o derecha) = botón PS** en los tres perfiles (bit `0x00010000`, el mismo que usa Ghostcontrol para el botón Guide de Xbox). Se puede reasignar como cualquier otra acción.
- **Diagnóstico de retomado:** cada vez que el bridge toma el receptor registra `TAKE n` con el estado del driver de la PS5 después del detach y el protocolo HID real (`GET_PROTOCOL`, 0 = boot). También registra la forma de los primeros 12 reportes de teclado y los primeros 5 de mouse. Es para investigar lo que se vio en el log de v0.7: después de F10 → retomado, el mouse no mandó reportes y el teclado no mandó ningún reporte de "teclas sueltas".
- **Autoarranque solo con etaHEN:** si no existe `/data/etaHEN`, la página ya no muestra esa opción. Con elfldr + ShadowMountPlus no aplica; la carpeta `out/etaHEN/` es solo para quien usa etaHEN.


## v0.7.1: arranca solo con etaHEN (solo si usás etaHEN)

- **Autoarranque:** copiá `out/etaHEN/payloads/` a **`/data/etaHEN/payloads/`** en la PS5 por FTP (el FTP de etaHEN usa el puerto 1337). Tienen que quedar dos archivos: `ps5-kbm-bridge.elf` y `ps5-kbm-bridge.elf.auto_start`, este último vacío. etaHEN arranca cualquier ELF de esa carpeta que tenga su `.auto_start` al lado, y también lo lista en Toolbox → Plugins/Payloads para lanzarlo a mano. Desde la página web podés prenderlo o apagarlo: la casilla crea o borra el `.auto_start`.
- **Modo servicio:** por defecto ya no se apaga por inactividad. Se puede volver a activar en General ("Apagar si no se usa").
- **Una sola instancia:** si ya hay un bridge corriendo, el segundo avisa y sale sin tocar nada.
- **Se quitó la extensión de websrv.** En la PS5 daba `TypeError: Load failed`, y con el autoarranque ya no hace falta. Los ajustes siguen en `http://IP-de-la-PS5:8099`.
- **Un ícono propio en el home no se puede hacer con un ELF.** Hace falta una app nativa de PS5 (`eboot.bin`) registrada por un loader como ShadowMountPlus, que es como lo hace, por ejemplo, RommPS. Además esa app se suspende al abrir un juego, así que solo serviría para lanzar el bridge. Con el autoarranque ese paso desaparece.


## v0.7

Teclado + mouse inalámbricos (receptor Logitech `046d:c534`) en PS5 11.60 + etaHEN, traducidos a un DualSense virtual de Ghostcontrol. Incluye una app companion para ajustar sensibilidad y teclas por juego.

**EXPERIMENTAL.** Compilado con PS5 Payload SDK v0.45. Las funciones nuevas de v0.7 **no se probaron en una consola**: hay que pasar primero por el ELF de diagnóstico.

### Qué hay de nuevo

| Pedido | Cómo quedó |
|---|---|
| Arrancar sin F8 | Se activa solo cuando teclado **y** mouse mandan datos válidos. Es la misma condición de seguridad que antes, pero sin apretar nada. F8 sigue andando si desactivás el arranque automático. |
| 120 Hz / auto 60–120 | **Inyección a 250 Hz por defecto**, la misma frecuencia de un DualSense por USB y la que usa Ghostcontrol con mandos reales. El mouse se convierte por **velocidad** (cuentas por ms en una ventana fija), así que el stick da el mismo valor a 60, 120 o 250 Hz y con juegos a 30, 60 o 120 fps. Medido en los tests: 48 / 48 / 48. Por eso no hace falta detectar la frecuencia del juego. Se puede fijar en 60, 120 o 250 desde la app. |
| Teclas como la versión de PC de RE | Perfiles **RE2/RE3/RE4 Remake** y **RE Requiem** con las teclas de PC por defecto, más uno **Genérico** con todos los botones. Todo se puede reasignar. |
| App companion | **Desde el celular o la PC:** `http://IP-de-la-PS5:8099`, con todos los ajustes. La extensión de websrv que había en v0.7 se quitó en v0.7.1. |
| Detectar juego nativo | El bridge lee el juego abierto con `sceSystemServiceGetAppIdOfRunningBigApp` / `GetAppTitleId`, las mismas llamadas que usan websrv y otros payloads de PS5. Cada juego se puede marcar como **Nativo** o asignarle un perfil, y queda recordado. En un juego nativo el bridge **devuelve el receptor a la PS5** (reset USB con `USB_DEVICEENUMERATE`) y lo retoma al salir. |

Otras mejoras:
- **F12** ahora también devuelve el teclado y el mouse a la PS5. Si funciona, ya no haría falta reiniciar después de jugar; se confirma con el diagnóstico.
- El apagado por inactividad, si lo activás, **no cuenta** el tiempo que pasás en un juego nativo.
- Los ajustes se guardan en `/data/ps5-kbm/config.ini`.

#### Teclas por defecto

**RE2 / RE3 / RE4 Remake** (teclas de PC → botones del layout tipo A):

| | | | |
|---|---|---|---|
| WASD / flechas → stick izq. | Mouse → stick der. | Clic der. → L2 (apuntar) | Clic izq. → R2 (atacar) |
| F / Enter → ✕ | R → □ (recargar) | Espacio → L1 (cuchillo) | E → R1 (munición) |
| Q → giro 180° (↓ + ○) | Esc / Borrar → ○ | Tab / I → △ (inventario) | M / Ctrl → touchpad (mapa) |
| P → Options | Clic rueda / Alt → R3 | Shift → L3 (correr) | 1–4 → cruceta ↑ → ↓ ← |

**RE Requiem:** WASD, mouse, clic der. L2, clic izq. R2, Espacio L1 (parry), F ✕, R □, Esc ○, Shift L3, Ctrl R3 (agacharse), X giro 180°, Q R1 (curarse), Tab △, 1/2/3 o rueda → cruceta ← ↓ →, G cruceta ↑ (linterna), M touchpad, P Options.

Las correspondencias de PS para RE2R salen de guías de controles de PS4. Si alguna acción no coincide en tu juego, reasignala desde la app.

## v0.6

- Arreglado el retraso de entrada de v0.5: `USB_FS_COMPLETE` saca de **una sola cola por descriptor** y devuelve el índice del endpoint que terminó. v0.5 asumía una cola por endpoint y mezclaba los reportes del teclado y del mouse. Ahora se vacía la cola hasta `EBUSY` y cada reporte va a su endpoint.
- Probado en consola con RE2 Remake y RE Requiem.

## v0.5 y anteriores

- Primeras versiones: lectura del receptor Logitech como teclado y mouse de arranque (boot protocol) y traducción a un DualSense virtual de Ghostcontrol. Tenían retraso de entrada y un corte a los 10 minutos (watchdog), corregidos en v0.6 y v0.7.

