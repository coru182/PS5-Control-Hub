# Build PS5 Control Hub

**English** · [Español](building.es.md) · [Back to the README](../README.md)

## You need

- **To build:** Linux or WSL (Ubuntu) with `git`, `python3`, `make`, `gcc` and the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) in `/opt/ps5-payload-sdk` (December 2026 or newer for firmware 14.xx; the build warns if yours is older). Node and Playwright for the page tests (optional).

## Build

```bash
git clone https://github.com/coru182/PS5-Control-Hub.git
cd PS5-Control-Hub
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk
./build_wsl.sh
```

The script does everything:

1. Generates the profiles, the title database and the embedded page.
2. Runs the tests.
3. Clones Ghostcontrol and applies the patch.
4. Builds both ELFs.
5. Builds the icon app. The first time it downloads its dependencies to `~/.cache/ps5-kbm/`.
6. Packs `out/release/PS5-Control-Hub-vX.Y.zip` for a GitHub Release.

The version comes from `KBM_VERSION` in `src/kbm_bridge.c`. Releases are built and published by GitHub Actions: push a tag like `v0.21`, or run **Actions → Release → Run workflow** with the tag.

Output in `out/`:

| File | Purpose |
|---|---|
| `ps5-control-hub-v021.elf` | PS5 Control Hub |
| `ps5-control-hub-diag-v021.elf` | Diagnostics: only reads and measures, **never** creates the virtual controller, exits after 5 min |
| `homebrew/PPSA51258/` | Home screen icon (ShadowMountPlus) |
| `etaHEN/payloads/` | Automatic start, only if you use etaHEN |

`KBM_SKIP_LAUNCHER=1 ./build_wsl.sh` builds without the icon.

## Add or fix a profile

To use your own keys on your console you don't need any of this: export the profile from the settings page, change it and import it ([`docs/custom-profiles.md`](custom-profiles.md)). To add a profile to Control Hub itself:

1. Create or edit `data/profiles/<id>.json` with the PC default keys and the PS5 button for each action. Use the existing ones as examples.
   - Don't include movement or camera: WASD, arrows, mouse and the Windows key (PS button) are added automatically.
   - For games with vehicles, add `"layer": "vehicle"` (or `"bike"`, `"air"`) to the in-vehicle actions and `"layer": "both"` to the ones that apply everywhere; give the enter/exit action `"ps5": "TRIANGLE+MODE_TOGGLE"` and a mode key `"ps5": "MODE_CYCLE"` (see `data/profiles/gta5.json`).
2. Add the game's name to `data/games.json`. It's a regular expression on the normalised name: lowercase, no accents, no ™.
3. Add the English text of each new action to `data/i18n/en.json` (action labels in the profiles are written in Spanish).
4. Run `./build_wsl.sh`. `tools/gen_builtin.py` checks every key, button and translation, and stops if anything is invalid. It also regenerates `data/PROFILES.md` and `data/PROFILES.es.md`.

Profiles from other players are welcome (issues or pull requests), ideally with sources. Profiles with incomplete research are in `data/unverified/` and are not built in.

## Layout

| Folder | Contents |
|---|---|
| `src/` | Control Hub in C: USB reading (`kbm_usbfs`), keyboard/mouse → controller engine (`kbm_engine`), profiles and title database (`kbm_config`), custom profiles (`kbm_custom`, `kbm_profiles_io`), HTTP server and API (`kbm_http`, `kbm_api`), threads and lifecycle (`kbm_bridge`) |
| `web/` | The settings page, embedded in the ELF by `tools/embed_web.py` |
| `data/` | Profiles, templates, name patterns, games with native keyboard/mouse, translations and the title database |
| `launcher/` | The icon app (PPSA51258): sends the ELF to elfldr and opens the settings |
| `tools/` | Generators, the Ghostcontrol patch and the release packer |
| `tests/` | PC tests: engine, configuration, simulated USB, the real HTTP API and the page in Chromium |
