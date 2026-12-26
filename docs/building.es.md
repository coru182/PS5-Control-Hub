# Compilar PS5 Control Hub

[English](building.md) · **Español** · [Volver al README](../README.es.md)

## Necesitás

- **Para compilar:** Linux o WSL (Ubuntu) con `git`, `python3`, `make`, `gcc` y el [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) en `/opt/ps5-payload-sdk` (de diciembre de 2026 o más nuevo para firmware 14.xx; el build avisa si el tuyo es más viejo). Para las pruebas de la página, Node y Playwright (opcional).

## Compilar

```bash
git clone https://github.com/coru182/PS5-Control-Hub.git
cd PS5-Control-Hub
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk
./build_wsl.sh
```

El script hace todo:

1. Genera los perfiles, la base de títulos y la página embebida.
2. Corre las pruebas.
3. Clona Ghostcontrol y le aplica el patch.
4. Compila los dos ELF.
5. Arma la app del ícono. La primera vez baja sus dependencias a `~/.cache/ps5-kbm/`.
6. Empaqueta `out/release/PS5-Control-Hub-vX.Y.zip` para un Release de GitHub.

La versión sale de `KBM_VERSION` en `src/kbm_bridge.c`. Los releases los compila y publica GitHub Actions: subí un tag como `v0.21`, o corré **Actions → Release → Run workflow** con el tag.

Resultado en `out/`:

| Archivo | Para qué |
|---|---|
| `ps5-control-hub-v021.elf` | PS5 Control Hub |
| `ps5-control-hub-diag-v021.elf` | Diagnóstico: solo lee y mide, **nunca** crea el mando virtual, se cierra a los 5 min |
| `homebrew/PPSA51258/` | Ícono para el home (ShadowMountPlus) |
| `etaHEN/payloads/` | Arranque automático, solo si usás etaHEN |

`KBM_SKIP_LAUNCHER=1 ./build_wsl.sh` compila sin el ícono.

## Agregar o corregir un perfil

Para usar tus propias teclas en tu consola no hace falta nada de esto: exportá el perfil desde la página de ajustes, cambialo e importalo ([`docs/custom-profiles.es.md`](custom-profiles.es.md)). Para agregar un perfil a Control Hub mismo:

1. Creá o editá `data/profiles/<id>.json`, con las teclas de PC por defecto y el botón de PS5 de cada acción. Mirá los existentes como ejemplo.
   - No incluyas movimiento ni cámara: WASD, flechas, mouse y la tecla Windows (botón PS) se agregan solos.
   - Para juegos con vehículos, agregá `"layer": "vehicle"` (o `"bike"`, `"air"`) a las acciones de adentro del vehículo y `"layer": "both"` a las que valen siempre; la acción de subir/bajar lleva `"ps5": "TRIANGLE+MODE_TOGGLE"` y una tecla de modo `"ps5": "MODE_CYCLE"` (ver `data/profiles/gta5.json`).
2. Agregá el nombre del juego en `data/games.json`. Es una expresión regular sobre el nombre normalizado: minúsculas, sin acentos ni ™.
3. Agregá la traducción al inglés de cada acción nueva en `data/i18n/en.json`.
4. Corré `./build_wsl.sh`. `tools/gen_builtin.py` revisa cada tecla y botón (y que haya traducción), y frena si algo no es válido. También regenera `data/PROFILES.md` y `data/PROFILES.es.md`.

Perfiles de otros jugadores son bienvenidos (issues o pull requests), mejor con fuentes. Los que tienen investigación incompleta están en `data/unverified/` y no se incluyen.

## Estructura

| Carpeta | Contenido |
|---|---|
| `src/` | Control Hub en C: lectura USB (`kbm_usbfs`), motor teclado/mouse → mando (`kbm_engine`), perfiles y base de títulos (`kbm_config`), perfiles propios (`kbm_custom`, `kbm_profiles_io`), servidor HTTP y API (`kbm_http`, `kbm_api`), hilos y ciclo de vida (`kbm_bridge`) |
| `web/` | La página de ajustes, embebida en el ELF por `tools/embed_web.py` |
| `data/` | Perfiles, plantillas, patrones de nombres, juegos con teclado/mouse nativo y la base de títulos |
| `launcher/` | La app del ícono (PPSA51258): le manda el ELF a elfldr y abre los ajustes |
| `tools/` | Generadores, el patch para Ghostcontrol y el empaquetador del release |
| `tests/` | Pruebas en PC: motor, configuración, USB simulado, API HTTP real y la página en Chromium |
