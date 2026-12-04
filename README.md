# PS5 KBM Bridge

**English** · [Español](README.es.md)

Keyboard and mouse in any PS5 game, with no adapter and no PC. A payload for jailbroken PS5 consoles that reads a USB keyboard and mouse and turns them into a virtual DualSense, with profiles that mirror each game's PC keybindings.

> [!WARNING]
> **Experimental.** Requires a jailbroken PS5. Use at your own risk.
> - It only translates input: it does not modify games or inject cheats.
> - Some online games ban or penalise keyboard/mouse adapters (Marvel Rivals, Rainbow Six Siege, among others). Meant for offline play.

## What it does

- **Virtual DualSense** from any USB keyboard and mouse (one wireless receiver or two separate devices), built on Ghostcontrol's virtual DualSense. The mouse drives the right stick by speed, so it feels the same at 30, 60 or 120 fps. Injects at 250 Hz.
- **Recognises the game** you open by its Title ID. Ships a database of about 24,600 PS5 and PS4 titles, so it knows the game's name.
- **Per-game profiles:** 52 games (counting the three GTA Trilogy games as one profile) use their PC version's default keys, mapped to the button that does the same thing on PS5. About 280 more games use a genre template (shooter, third-person, souls-like, racing). Full list with sources: [`data/PROFILES.md`](data/PROFILES.md).
- **Settings page** at `http://PS5-IP:8099`, from your phone, a PC or the PS5's own browser:
  - sensitivity, aiming (ADS) sensitivity and key binding with capture;
  - which profile each game uses, and marking a game as "native".
- **From the PS5, no phone needed:**
  - a home screen icon (through ShadowMountPlus) opens the settings;
  - **F11** opens them in the middle of a game.
  - On that page the mouse drives the cursor.
- **PS5 menu profile:** with no game open, WASD/arrows and mouse movement move the selection, Enter/F/E/left click select, Esc/right click go back and Space opens Options.
- **On foot, car, bike and aircraft:** a profile can use different keys in each mode (GTA V and GTA Trilogy: W walks, accelerates in a car, pedals on a bike or opens the throttle in a plane, like on PC). F gets in or out; B cycles the modes by hand.
- **GTA VI (v01.002.001): 1:1 mouse aim and automatic vehicle controls.** The mouse turns the game's camera directly (no stick dead zone or acceleration) and the controls switch by themselves when you get in or out of a vehicle. Based on soldsawn's [ps5-gta6-rawaim](https://github.com/soldsawn/ps5-gta6-rawaim); it writes a small hook into the running game, after checking the memory is free. Can be turned off under General.
- **Steering wheels (basic support): Logitech G29 / G923 (PS versions), Thrustmaster T300 RS GT / T-GT II, Hori Racing Wheel Apex:** steering, pedals and buttons on the virtual DualSense, so they work in games without wheel support (GTA VI). The wheel's own rotation follows the vehicle (car / bike / aircraft) and it keeps its centering spring; the game's force feedback doesn't reach the wheel. **Tested on console with a Thrustmaster T300 RS** (base switch on PS4) in GTA VI; the other wheels are untested. **Turn your real DualSense off while you use a wheel** (PS button > Accessories > your controller > Turn Off): while it's on, the game listens to it and not to the wheel.
- **Wired Xbox controllers too:** Xbox One / Series / Elite and Xbox 360 pads over USB drive the same virtual DualSense, alone or together with the keyboard and mouse.
- **Your own profiles:** export any profile as JSON, edit it and import it back from the settings page, or share it. No rebuilding: see [`docs/custom-profiles.md`](docs/custom-profiles.md).
- **English or Spanish:** the settings page and notifications follow your PS5's language. You can set it by hand under General.
- **Games with their own keyboard/mouse support** (Fortnite, Call of Duty, Battlefield 6…): it suggests handing the keyboard and mouse back to the PS5 while you play.

### Reserved keys

| Key | What it does |
|---|---|
| Windows | PS button |
| F6 | Pause: the virtual DualSense goes away so you can play with a real one; F6 again brings it back |
| F7 | GTA VI: stick mode for minigames (mouse = right stick, WASD = left stick) |
| F8 | Start the controller by hand (if you turned off automatic start); once it's active, reconnect the keyboard and mouse |
| F9 | Mouse as cursor / as camera |
| F10 | In game: measure the game's right-stick dead zone (diagnostics ELF: keyboard/mouse release test) |
| F11 | Open the settings in the PS5 browser |
| F12 | Stop the bridge. With *F12 turns keyboard & mouse on and off* (General) or when started by [GTAVI 60 FPS Patch](https://github.com/coru182/GTAVI-60-FPS-Patch): F12 = keyboard & mouse on / off, **Shift+F12** = stop |

## Requirements

- **Jailbroken PS5.** Tested on firmware **11.60** with elfldr, kstuff, ShadowMountPlus and backpork. With etaHEN it can also start automatically.
- **A USB keyboard and mouse** that speak the HID boot protocol (nearly all do): one wireless receiver for both, or two devices on two ports. Tested on the console: Logitech receiver `046d:c534`. Other devices and the two-device setup are new in v0.12 and not tested on the console yet: try the diagnostics ELF first.
- **Optional: a wired Xbox controller** (Xbox One / Series / Elite or Xbox 360, USB cable). New in v0.14, not tested on the console yet.
- **To build:** Linux or WSL (Ubuntu) with `git`, `python3`, `make`, `gcc` and the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) in `/opt/ps5-payload-sdk`. Node and Playwright for the page tests (optional).

## Download

Ready-to-use ZIPs (both ELFs, the home screen icon, etaHEN autostart and install notes) are on the [Releases](https://github.com/coru182/PS5-KBM-Bridge/releases) page. Or build it yourself:

## Build

```bash
git clone https://github.com/coru182/PS5-KBM-Bridge.git
cd PS5-KBM-Bridge
export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk
./build_wsl.sh
```

The script does everything:

1. Generates the profiles, the title database and the embedded page.
2. Runs the tests.
3. Clones Ghostcontrol and applies the patch.
4. Builds both ELFs.
5. Builds the icon app. The first time it downloads its dependencies to `~/.cache/ps5-kbm/`.
6. Packs `out/release/PS5-KBM-Bridge-vX.Y.zip` for a GitHub Release.

The version comes from `KBM_VERSION` in `src/kbm_bridge.c`. Releases are built and published by GitHub Actions: push a tag like `v0.13`, or run **Actions → Release → Run workflow** with the tag.

Output in `out/`:

| File | Purpose |
|---|---|
| `ps5-kbm-bridge-v0151.elf` | The bridge |
| `ps5-kbm-diag-v0151.elf` | Diagnostics: only reads and measures, **never** creates the virtual controller, exits after 5 min |
| `homebrew/PPSA51258/` | Home screen icon (ShadowMountPlus) |
| `etaHEN/payloads/` | Automatic start, only if you use etaHEN |

`KBM_SKIP_LAUNCHER=1 ./build_wsl.sh` builds without the icon.

## Install and use

1. Copy `out/homebrew/PPSA51258/` to `/data/homebrew/PPSA51258/` on the PS5 over FTP (for example with ps5upload). Reboot and load your payloads; ShadowMountPlus adds the **PS5 KBM Bridge** icon to the home screen.
   - Without ShadowMountPlus: send the `ps5-kbm-bridge-v….elf` from the release to elfldr (port 9021).
2. Plug in the keyboard and mouse (or their receiver) and open the icon. The settings page opens. Move the mouse and press a key: the virtual DualSense appears.
   - With a steering wheel or a wired Xbox controller: plug it in, **turn your real DualSense off** (PS button > Accessories > your controller > Turn Off) and press one of its buttons.
3. Open a game. The notification says which game it recognised and which profile it applied. To change something mid-game: **F11**. Go back with the PS button (or the Windows key).

Settings are saved in `/data/ps5-kbm/config.ini` (only what you changed). The diagnostics log is `/data/ghostpad/gc_status.log`.

**If something stops responding:** F8 (or "Reconnect keyboard and mouse" on the page) takes the keyboard and mouse again. To report a problem, use **Export diagnostics** on the settings page and attach it to a [GitHub issue](https://github.com/coru182/PS5-KBM-Bridge/issues/new/choose).

**The page shows the wheel, controller or keys working but the game ignores them:** turn your real DualSense off (PS button > Accessories). While it's on, the game listens to it instead of the virtual one.

**First time on a new console:** try the diagnostics ELF first.
1. Move the mouse and press keys.
2. Open a game and go back home: the log should show `GAME PPSAxxxxx`.
3. Press F10: the keyboard and mouse go back to the PS5 for 20 s and are then taken back.
4. The log line `matched USB vvvv:pppp at ...: keyboard mouse` says which devices it took. With two devices you should see two lines (one `keyboard`, one `mouse`).

### How it picks the profile

For each game you open, in this order:

1. what you chose for that game on the page;
2. the game's own profile;
3. its genre template;
4. the default profile ★ (for games it doesn't recognise).

With no game open it uses the "PS5 menu" profile.

If the database says the game supports keyboard and mouse on PS5, it suggests "native". It only switches to native without asking if you turn that option on.

## Add or fix a profile

To use your own keys on your console you don't need any of this: export the profile from the settings page, change it and import it ([`docs/custom-profiles.md`](docs/custom-profiles.md)). To add a profile to the bridge itself:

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
| `src/` | The bridge in C: USB reading (`kbm_usbfs`), keyboard/mouse → controller engine (`kbm_engine`), profiles and title database (`kbm_config`), custom profiles (`kbm_custom`, `kbm_profiles_io`), HTTP server and API (`kbm_http`, `kbm_api`), threads and lifecycle (`kbm_bridge`) |
| `web/` | The settings page, embedded in the ELF by `tools/embed_web.py` |
| `data/` | Profiles, templates, name patterns, games with native keyboard/mouse, translations and the title database |
| `launcher/` | The icon app (PPSA51258): sends the ELF to elfldr and opens the settings |
| `tools/` | Generators, the Ghostcontrol patch and the release packer |
| `tests/` | PC tests: engine, configuration, simulated USB, the real HTTP API and the page in Chromium |

## What's tested

| | Status |
|---|---|
| USB reading, engine, rate-independent mouse | Tested on console (v0.6–v0.7.7) with RE2 Remake and RE Requiem |
| Icon, settings page on the PS5, F11 mid-game, PS button on the Windows key | Tested on console (v0.7.x) |
| Game detection by Title ID | Tested on console (v0.7) |
| Automatic profile choice and title database (v0.8) | PC tests. **Not tested on console** |
| PS5 system language (v0.9) | Read with `sceSystemServiceParamGetInt` and logged (`system language: ...`). **Not tested on console**; if it fails, the page uses the browser language and notifications are in English. Can be set under General |
| Per-game profile keys | Checked against their sources, **not tested in play**. "Medium" confidence profiles have inferred parts |
| Handing the keyboard/mouse to the PS5 and taking them back ("native" games) | Handing it back works. Taking them back once left the mouse unresponsive; v0.13 waits for the PS5 drivers, checks the protocol, reclaims the interfaces and F8 reconnects. **Not tested on console yet** |
| Game ↔ PS5 menu switch from the PS5 focus (v0.11) | Focus call verified with the diagnostics ELF on 11.60 (`FOCUS` log lines); the automatic switch itself not yet tested on console |
| Any USB keyboard/mouse, two separate devices (v0.12, v0.15) | Logitech `046d:c52b` and Corsair keyboard + mouse taken on console by a tester (FW 5.02); with v0.14 the second Corsair device was ignored, fixed in v0.15 (**v0.15 not tested on console yet**) |
| Other firmwares | A tester ran the bridge on **5.02** (devices taken, virtual DualSense created) and the diagnostics ELF on **5.50**; another ran it on **10.60** with a T300 RS wheel in GTA VI |
| Custom profiles: export / import / delete (v0.12) | PC tests (engine, real HTTP server, page in Chromium). Saving to `/data/ps5-kbm/profiles/` not tested on console |
| Wired Xbox controllers (v0.14) | PC tests of detection, Xbox 360 parsing and merging; the Xbox One handshake/mapping is Ghostcontrol's (confirmed by them on PS5). **Not tested on console with the bridge** |
| Bike and aircraft modes (v0.12) | PC tests. GTA V aircraft fire button and bike brake are uncertain in the sources (notes in `data/profiles/gta5.json`) |
| GTA VI 1:1 aim and vehicle detection (v0.16) | Hook, cave and vehicle flag tested on GTA VI 01.002.001 by soldsawn in his fork. Our version (collision checks, closed-game guard, vehicle classes) tested on PC against a simulated game process. **Not tested on console by us yet** |
| F12 on/off mode, standby start from a launcher (v0.20) | PC tests (setting, launch hint parser, web page, API). The F6 delete / re-create path it uses is from v0.18. **Not tested on console yet** |
| Thrustmaster T300 RS GT / T-GT II (v0.19) | **Tested on console** by a tester (v0.19 and v0.20.1, firmware 10.60): with a T300 RS on the PS4 position of its base switch (`044f:b66d`) and his DualSense turned off, steering and pedals work in GTA VI; the game's force feedback doesn't reach it. Its rotation and centering spring commands (from hid-tmff2) are not confirmed yet; the T-GT II on the same path is from user reports. Other Thrustmaster modes record 30 s of reports to the log so they can be added |
| Hori Racing Wheel Apex (v0.19) | PC tests of ids and reports (from the Hori manual). **Not tested on console yet** |
| Logitech G29 / G923 wheel (v0.17) | PC tests of detection, report parsing, steering/pedal shaping and the commands (from the Linux driver, GIMX and lib-g29). **Not tested on console yet**; G29 in the PS4 position: rotation and spring commands are the least certain part |
| Automatic start with etaHEN | Not tested |

**Security:** the page on port 8099 has no password. Anyone on your local network can change settings or stop the bridge. Fine for a home network, not for a public one.

## Credits and license

GPL-3.0-or-later (see [`LICENSE`](LICENSE)).

- [**Ghostcontrol**](https://github.com/srbraboo/Ghostcontrol-PS5-USB-Controller-Patcher) by StonedModder (srbraboo, GPL-3.0-or-later): this project is built on its virtual DualSense. Its code is not in this repo: the build downloads it from the original.
- [**ps5-native-app-boilerplate**](https://github.com/blackbearreloaded/ps5-native-app-boilerplate) by BlackBearReloaded (via [ScreenTester5](https://github.com/Marice/ScreenTester5)): icon app tooling.
- [**PS5 Payload SDK**](https://github.com/ps5-payload-dev/sdk) by ps5-payload-dev.
- [**PlayStation-Titles**](https://github.com/andshrew/PlayStation-Titles) by andshrew (MIT): title database.

Full details, with references and the sources of each profile, are in [`CREDITS.md`](CREDITS.md). Version history in [`CHANGELOG.md`](CHANGELOG.md).
