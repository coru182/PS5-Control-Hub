<p align="center">
  <img src="docs/images/banner.es.jpg" alt="PS5 Control Hub: teclado y mouse, mandos y volantes en tu PS5" width="100%">
</p>

<p align="center">
  <a href="https://github.com/coru182/PS5-Control-Hub/releases/latest"><img src="https://img.shields.io/github/v/release/coru182/PS5-Control-Hub?include_prereleases&label=descargar&color=3b82f6" alt="Última versión"></a>
  <a href="https://github.com/coru182/PS5-Control-Hub/releases"><img src="https://img.shields.io/github/downloads/coru182/PS5-Control-Hub/total?label=descargas&color=3b82f6" alt="Descargas"></a>
  <img src="https://img.shields.io/badge/PS5-con%20jailbreak-1f2a4d" alt="Para PS5 con jailbreak">
  <a href="LICENSE"><img src="https://img.shields.io/badge/licencia-GPL--3.0-1f2a4d" alt="Licencia: GPL-3.0"></a>
</p>

<p align="center"><a href="README.md">English</a> · <b>Español</b></p>

**Conectá un teclado y mouse, un mando de Xbox o un volante a una PS5 con jailbreak y jugá, también juegos que no los soportan.** Sin adaptador y sin PC. PS5 Control Hub los convierte en un DualSense virtual, elige la configuración de cada juego y todo se ajusta desde una página en el navegador.

> [!WARNING]
> **Homebrew experimental para consolas con jailbreak. Usalo bajo tu responsabilidad.** Traduce entradas; lo único que escribe dentro de un juego es la puntería 1:1 opcional de GTA VI. Algunos juegos online banean los adaptadores de teclado y mouse: está pensado para jugar offline.

## Qué podés conectar

| | Dispositivo | Qué obtenés | Probado en una PS5 |
|:-:|---|---|:-:|
| ⌨️ 🖱️ | **Teclado y mouse**: casi cualquier par USB, o un receptor inalámbrico para los dos | Puntería con el mouse que se siente igual a 30, 60 o 120 fps, teclas de PC en cada juego | ✅ |
| 💻 | **El teclado y mouse de una PC, por tu red**: abrí `http://IP-DE-LA-PS5:8099/play` en un navegador de la PC | Lo mismo que un par USB, sin enchufar nada a la PS5. Antes activalo en General | 🧪 |
| 🎮 | **Mandos de Xbox**: Xbox One, Series, Elite y Xbox 360, por cable USB | Solos o junto con el teclado y el mouse | 🧪 |
| 🏎️ | **Volantes**: Thrustmaster T300 RS / T-GT II, Logitech G29 / G923 (versiones PlayStation), Hori Racing Wheel Apex | Dirección, pedales y botones; el giro del volante sigue al vehículo. Soporte básico: todavía sin force feedback del juego | ✅ T300 RS<br>🧪 los otros |

✅ probado en una consola · 🧪 pasa las pruebas en PC, todavía sin probar en una consola · detalles en [qué está probado](docs/tested.es.md)

## Lo destacado

- 🔎 **Reconoce tu juego** entre unos 9.800 de PS5 y PS4. 52 usan sus teclas de PC, llevadas al botón equivalente de PS5, y unos 280 más usan una plantilla por género ([lista completa](data/PROFILES.es.md)).
- 📱 **Página de ajustes** en `http://IP-DE-LA-PS5:8099`, desde el celular, la PC o la misma PS5 (**F11** en medio del juego).
- 🚗 **A pie, en auto, en moto y en avión.** Los perfiles pueden usar teclas distintas en cada modo; en GTA VI los controles cambian solos al subir o bajar.
- 🎯 **Puntería 1:1 con el mouse en GTA VI** (v01.002.001): el mouse gira la cámara directo, sin zona muerta ni aceleración del stick. Basado en [ps5-gta6-rawaim](https://github.com/soldsawn/ps5-gta6-rawaim) de soldsawn.
- 🧭 **Menús de la PS5** con el teclado y el mouse.
- 🧩 **Tus propios perfiles:** exportalos, editalos, importalos y compartilos ([cómo](docs/custom-profiles.es.md)).
- 🤝 **Juegos con soporte propio de teclado y mouse** (Fortnite, Call of Duty…): te ofrece devolverle el teclado y el mouse a la PS5.
- 🌐 **Español e inglés**, según el idioma de tu PS5.

<p align="center">
  <img src="docs/images/settings.es.png" alt="La página de ajustes con GTA VI y un volante conectado" width="720">
</p>

## Ponerlo en marcha

**Necesitás** una PS5 con jailbreak con **elfldr** y **kstuff** (hecho en 11.60; testers lo usaron en 5.02 y 10.60; 14.00–14.42 desde v0.29, confirmado funcionando en 14.42), y **ShadowMountPlus** si querés el ícono en el inicio.

1. **Descargá** `PS5-Control-Hub-vX.Y.zip` de [Releases](https://github.com/coru182/PS5-Control-Hub/releases/latest) y descomprimilo.
2. **Copiá** la carpeta `homebrew/PPSA51258` a `/data/homebrew/PPSA51258` en la PS5 por FTP (ps5upload u otro).
3. **Reiniciá la PS5 y cargá tus payloads.** Aparece el ícono **PS5 Control Hub** en el inicio.
   - ¿Sin ShadowMountPlus? Mandá `ps5-control-hub-vXXX.elf` a elfldr (puerto 9021).
   - ¿Usás etaHEN? Copiá `etaHEN/payloads/*` a `/data/etaHEN/payloads/` y arranca solo.
4. **Apagá tu DualSense** (botón PS → Accesorios → tu control → Apagar). Mientras está prendido, los juegos le hacen caso a él y no a Control Hub.
5. **Conectá tus dispositivos y abrí el ícono.** Mové el mouse y tocá una tecla, o apretá un botón del mando o del volante. Aparece el DualSense virtual.
6. **Abrí un juego.** Una notificación dice qué juego y qué perfil eligió. **F11** para cambiar cosas en medio del juego; el **botón PS** (o la tecla Windows) para volver.

> [!TIP]
> **¿Venís de PS5 KBM Bridge?** Copiá la carpeta nueva `homebrew/PPSA51258` encima de la vieja (podés borrar el `ps5-kbm-bridge.elf` viejo que queda adentro). Tus ajustes se pasan solos la primera vez. Con etaHEN, borrá los dos archivos `ps5-kbm-bridge.elf…` de `/data/etaHEN/payloads/` y copiá los nuevos.

<details>
<summary><b>Cómo elige el perfil</b></summary>

Para cada juego, en este orden:

1. lo que elegiste para ese juego en la página de ajustes;
2. el perfil propio del juego;
3. su plantilla de género;
4. el perfil por defecto (para juegos que no reconoce).

Sin juego abierto usa el perfil del menú de la PS5. Si el juego soporta teclado y mouse por su cuenta, sugiere "nativo" y se los pasa al juego; solo lo hace sin preguntar si activás esa opción.

</details>

## Atajos de teclado

| Tecla | Qué hace |
|---|---|
| Windows | Botón PS |
| F6 | Pausa: quita el DualSense virtual para que juegues con uno real. F6 de nuevo lo trae |
| Create + Options (volante / mando), 1 s | Lo mismo que F6, sin teclado |
| F7 | GTA VI: modo stick para minijuegos |
| F8 | Activar a mano, o reconectar el teclado y el mouse |
| F9 | Mouse como cursor ↔ como cámara |
| F10 | Medir la zona muerta del stick derecho del juego |
| F11 | Ajustes en la PS5 |
| F12 | Detener Control Hub. En el modo *F12 sí/no*: prende y apaga teclado y mouse, y **Shift+F12** lo detiene |

## ¿Algo no anda?

- **La página muestra tu dispositivo funcionando pero el juego no responde** → apagá tu DualSense (paso 4), o probá *Cambiar solo entre el volante o mando y mi DualSense* en General (todavía en prueba): el botón PS del DualSense vuelve a él, un botón del volante o el acelerador vuelve al volante.
- **El teclado o el mouse dejaron de responder** → **F8**, o *Reconectar teclado y mouse* en la página.
- **Primera vez en una consola nueva** → probá primero `ps5-control-hub-diag-vXXX.elf`. Solo lee y registra en `/data/ghostpad/gc_status.log`, nunca crea el mando virtual y se cierra a los 5 minutos.
- **Cualquier otra cosa** → *Exportar diagnóstico* en la página de ajustes y adjuntalo en un [reporte en GitHub](https://github.com/coru182/PS5-Control-Hub/issues/new/choose).

Los ajustes quedan en `/data/ps5-control-hub/`. La página de ajustes no tiene contraseña: cualquiera en tu red puede cambiar ajustes, lo que está bien en casa pero no en una red pública.

## Más

- [Qué está probado en una consola](docs/tested.es.md)
- [Compilarlo, agregar un perfil](docs/building.es.md)
- [Perfiles propios](docs/custom-profiles.es.md) · [Perfiles incluidos](data/PROFILES.es.md)
- [Historial de versiones](CHANGELOG.es.md) · [Créditos](CREDITS.es.md)

## Créditos y licencia

GPL-3.0-or-later ([LICENSE](LICENSE)). PS5 Control Hub se llamaba **PS5 KBM Bridge** hasta la v0.20.

- [**Ghostcontrol**](https://github.com/srbraboo/Ghostcontrol-PS5-USB-Controller-Patcher) de StonedModder (srbraboo): el DualSense virtual sobre el que está construido todo. La compilación lo baja del repo original.
- [**ps5-gta6-rawaim**](https://github.com/soldsawn/ps5-gta6-rawaim) de soldsawn: la puntería 1:1 de GTA VI.
- [**ps5-native-app-boilerplate**](https://github.com/blackbearreloaded/ps5-native-app-boilerplate) de BlackBearReloaded (vía [ScreenTester5](https://github.com/Marice/ScreenTester5)): la app del ícono.
- [**PS5 Payload SDK**](https://github.com/ps5-payload-dev/sdk) de ps5-payload-dev, y [**PlayStation-Titles**](https://github.com/andshrew/PlayStation-Titles) de andshrew (la base de títulos).

La lista completa, con las fuentes de cada perfil, está en [CREDITS.es.md](CREDITS.es.md).
