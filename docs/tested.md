# What's tested

**English** · [Español](tested.es.md) · [Back to the README](../README.md)

PS5 Control Hub was called PS5 KBM Bridge up to v0.20; the versions below are the ones each part first appeared in.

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
| Other firmwares | A tester ran Control Hub on **5.02** (devices taken, virtual DualSense created) and the diagnostics ELF on **5.50**; another ran it on **10.60** with a T300 RS wheel in GTA VI. **14.00–14.42** supported from v0.29 (new Payload SDK); a tester's 14.40 didn't start the v0.28 test build (issue #12), cause not known yet: `ps5-control-hub-fwprobe.elf` checks it |
| Custom profiles: export / import / delete (v0.12) | PC tests (engine, real HTTP server, page in Chromium). Saving to `/data/ps5-control-hub/profiles/` not tested on console |
| Wired Xbox controllers (v0.14) | PC tests of detection, Xbox 360 parsing and merging; the Xbox One handshake/mapping is Ghostcontrol's (confirmed by them on PS5). **Not tested on console with Control Hub** |
| Bike and aircraft modes (v0.12) | PC tests. GTA V aircraft fire button and bike brake are uncertain in the sources (notes in `data/profiles/gta5.json`) |
| GTA VI 1:1 aim and vehicle detection (v0.16) | Hook, cave and vehicle flag tested on GTA VI 01.002.001 by soldsawn in his fork. Our version (collision checks, closed-game guard, vehicle classes) tested on PC against a simulated game process. **Not tested on console by us yet** |
| F12 on/off mode, standby start from a launcher (v0.20) | PC tests (setting, launch hint parser, web page, API). The F6 delete / re-create path it uses is from v0.18. **Not tested on console yet** |
| Thrustmaster T300 RS GT / T-GT II (v0.19) | **Tested on console** by a tester (v0.19 and v0.20.1, firmware 10.60): with a T300 RS on the PS4 position of its base switch (`044f:b66d`) and his DualSense turned off, steering and pedals work in GTA VI; the game's force feedback doesn't reach it. Its rotation and centering spring commands (from hid-tmff2) are not confirmed yet; the T-GT II on the same path is from user reports. Other Thrustmaster modes record 30 s of reports to the log so they can be added |
| Hori Racing Wheel Apex (v0.19) | PC tests of ids and reports (from the Hori manual). **Not tested on console yet** |
| Logitech G29 / G923 wheel (v0.17) | PC tests of detection, report parsing, steering/pedal shaping and the commands (from the Linux driver, GIMX and lib-g29). **Not tested on console yet**; G29 in the PS4 position: rotation and spring commands are the least certain part |
| Keyboard and mouse from a PC over the network (v0.23, opt-in) | PC tests: SHA-1/WebSocket handshake (RFC 6455 example), frame and message parsing, end-to-end against the real server. **Not tested on console yet** |
| Turn the DualSense off by itself for a wheel or controller (v0.22, opt-in) | PC tests of the kernel-log tracker (virtual device and wheels ignored, each controller at most once, left alone after the user turns it back on). **Not tested on console yet** |
| Settings folder move to `/data/ps5-control-hub` (v0.21) | PC tests: copied once, nothing overwritten or deleted, `launch.ini` left where a launcher wrote it. **Not tested on console yet** |
| Automatic start with etaHEN | Not tested |

**Security:** the page on port 8099 has no password. Anyone on your local network can change settings or stop Control Hub. Fine for a home network, not for a public one.
