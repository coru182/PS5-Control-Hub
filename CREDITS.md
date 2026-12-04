# Credits and third-party code

**English** · [Español](CREDITS.es.md)

PS5 Control Hub (formerly PS5 KBM Bridge) relies on other people's work. This is the full list of what is used, where it comes from and under which license.

## Code used to build

| Project | Author | What is used | How | License |
|---|---|---|---|---|
| [Ghostcontrol – PS5 USB Controller Patcher](https://github.com/srbraboo/Ghostcontrol-PS5-USB-Controller-Patcher) | StonedModder ([srbraboo](https://github.com/srbraboo)) | The payload's base: the virtual DualSense (`scePadVirtualDeviceAddDevice` / `InsertData`), user assignment (`force_bind`), logging to `/data/ghostpad/`, notifications, and (since v0.14) the Xbox One controller support from `controller_xbox.c` (GIP handshake and button mapping), called by Control Hub. | **Not included in this repo.** `build_wsl.sh` clones the original repo and `tools/apply_to_ghostcontrol.py` adds the files from `src/` and replaces the main loop of `gc_main.c` and the source list of the `Makefile`. The patch keeps `.kbm-backup` copies of the originals. | GPL-3.0-or-later |
| [ps5-native-app-boilerplate](https://github.com/blackbearreloaded/ps5-native-app-boilerplate) | BlackBearReloaded | The tools that build, convert and sign the icon app: `launcher/tooling/`, `launcher/tools/`, `launcher/runtime/` and the base of `launcher/Makefile`. | Copied as-is, with their copyright headers, from the copy vendored in [ScreenTester5](https://github.com/Marice/ScreenTester5) (Marice). See [`launcher/THIRD_PARTY_NOTICES.md`](launcher/THIRD_PARTY_NOTICES.md). | GPL-3.0-or-later |
| [ps5-gta6-rawaim](https://github.com/soldsawn/ps5-gta6-rawaim) | [soldsawn](https://github.com/soldsawn) | GTA VI (v01.002.001) reverse engineering: the `camLookAroundHelper::Update` hook site, the raw-aim code cave (`tools/gta6/cave.s`, shipped as bytes in `src/kbm_gta6.c`), the state layout, the in-vehicle flag `g_camGameplayDirector+0xC1C` and vehicle pointer `+0x298`, the 2.5 s vehicle look-around hold, F7 stick mode, the Focus mode binding, and (v0.18) the F6 pause: deleting / re-creating the virtual DualSense and draining stale ids first. | Ported into `src/kbm_gta6.c` (v0.16) with changes: collision checks, closed-game guard, vehicle classes. | GPL-3.0-or-later |
| [VI-Patch](https://github.com/ZiZc3/VI-Patch) | ZiZc3 | The `proc_cr3` / page-walk physical read-write approach (by way of ps5-gta6-rawaim). Its patch list was read to find which addresses it uses, so the bridge can avoid them. | Approach only, no code copied directly. | — |
| [Linux hid-lg4ff](https://github.com/torvalds/linux/blob/master/drivers/hid/hid-lg4ff.c) and [new-lg4ff](https://github.com/berarma/new-lg4ff) | Simon Wood, Michal Malý, Bernat Arlandis and contributors | Logitech wheel commands: rotation range (`F8 81`), centering spring (`FE 0D` + `14`, off `F5`), native-mode switch (`F8 0A` / `F8 09`), report ID `0x30` in PlayStation mode, G29/G923 identification by bcdDevice. | Byte values reimplemented in `src/kbm_wheel.c` (v0.17). | GPL-2.0 (facts only, no code copied) |
| [hid-tmff2](https://github.com/Kimplul/hid-tmff2) | Kimplul and contributors | Thrustmaster T300 RS / T-GT II: product ids, the PS4-mode report layout, and the 0x60 commands (open `01 05`, gain `02`, autocenter `08 04` + `08 03`, range `08 11` x 0x3c). | Byte values reimplemented in `src/kbm_wheel.c` (v0.19). | GPL-2.0 (facts only, no code copied) |
| [GIMX](https://github.com/matlo/GIMX) | Mathieu Laurendeau | The G29's 64-byte PS4-mode report layout (`g29_ps4.h`) and the note that PS4 mode takes the classic commands behind one extra byte. | Layout reimplemented in `src/kbm_wheel.c`. | GPL-3.0 |
| [lib-g29](https://docs.rs/crate/lib-g29) | — | The G29's 12-byte native report layout. | Layout reimplemented in `src/kbm_wheel.c`. | facts only |
| [GTAVManualTransmission](https://github.com/ikt32/GTAVManualTransmission) | ikt32 | Ideas and defaults for the wheel: rotation per vehicle (720° car, 180° bike, 360° boat), steering/pedal anti-deadzone, H-shifter selecting reverse. | Ideas only, no code. | — (no license file; nothing copied) |
| [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) | John Törnblom and the ps5-payload-dev contributors | Compiler, headers (including FreeBSD's USB headers) and libraries for both ELFs and the icon. | Installed separately (`/opt/ps5-payload-sdk`); the launcher's `make deps` downloads a pinned version. Not included. | GPL-3.0-or-later |

## Included data

| Data | Author | Where | License |
|---|---|---|---|
| [PlayStation-Titles](https://github.com/andshrew/PlayStation-Titles): PS4/PS5 Title IDs and names | andshrew | `data/titledb/*.tsv`, compiled into the ELF by `tools/gen_builtin.py` | MIT, © 2022 andshrew ([`data/titledb/LICENSE-andshrew-PlayStation-Titles`](data/titledb/LICENSE-andshrew-PlayStation-Titles)) |
| Default PC and PS5 controls of each game | Public guides and wikis (PCGamingWiki, official manuals, game8, magicgameworld, shacknews, primagames, gamepressure, StrategyWiki and others) | `data/profiles/*.json`: each file lists its sources under `sources`. Summary in [`data/PROFILES.md`](data/PROFILES.md). | Only the facts (which key does what) are used, not text from the guides |
| Which PS5 games support keyboard and mouse | Push Square, Orzly, official pages (Epic, Blizzard, Ubisoft, EA), mp1st, Destructoid | `data/native.json`, with the source for each game | Facts only |

## References (read, not copied)

Read to confirm function signatures and conventions. No code was copied from them.

- **FreeBSD** `sys/dev/usb/usb_generic.c` and `usb_ioctl.h` (stable/11): how `USB_FS_COMPLETE`, `USB_FS_START` and `USB_DEVICEENUMERATE` work. `tests/fake_usb_ioctl.h` repeats the shape of the `usb_fs_*` structures so the code can be tested on a PC; the ioctl values are made up. FreeBSD is BSD-2-Clause licensed.
- **websrv**, **presence5**, **CheatRunner** and **RommPS**: signatures of `sceSystemServiceGetAppIdOfRunningBigApp`, `sceSystemServiceGetAppTitleId` and `sceSystemServiceLaunchWebBrowser`.
- **etaHEN** (`PluginManager` in a fork): the `/data/etaHEN/payloads/*.elf` + `.auto_start` convention for automatic start.
- **elfldr** (John Törnblom): the icon sends the ELF to port 9021.
- **ShadowMountPlus**: registers the apps in `/data/homebrew/<TITLEID>/` on the home screen.

## Project

Idea, console testing and direction: [coru182](https://github.com/coru182). Code written with help from Claude (Anthropic).

If you wrote something used here and it's missing or wrongly credited, please open an issue and I'll fix it.
